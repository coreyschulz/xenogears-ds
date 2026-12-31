#include "Menu/MenuName.h"

#include <algorithm>
#include <utility>

namespace Weltall
{
	namespace
	{
		constexpr int32 GridWindow = 2;
		constexpr uint8 PromptText = 0x1D;
		/** The letters' columns up to "End", the height of their rows, and how far beside them a finger still means one. */
		constexpr int32 LastColumn = 0x16;
		constexpr int32 LettersRowHeight = 0x10;
		constexpr int32 BesideLetter = 0x10;
		constexpr int32 BesideGrid = 8;
		/** Where the name is written, and how far beside it a finger still means it. */
		constexpr int32 NameX = 0x50;
		constexpr int32 NameY = 0xB6;
		constexpr int32 BesideName = 8;
		constexpr int32 AboveName = 4;
		constexpr int32 NameTouchHeight = 22;

		/** The glyphs that are no letters: not typed yet, deleted, and the name's end, at its tenth place before anything is typed. */
		constexpr uint16 Untyped = 0x1C;
		constexpr uint16 Deleted = 0x0F;
		constexpr uint16 NameEnd = 0x1F;
		constexpr std::size_t FirstEnd = 9;

		/** The grid's bytes that are no letters: its blanks, the space one becomes once the buttons typed it, "End", and the rows' end. */
		constexpr uint8 Blank = 0x0F;
		constexpr uint8 Wall = 0xCF;
		constexpr uint8 Space = 0xC3;
		constexpr uint8 EndCell = 0x1F;
		constexpr uint8 RowEnd = 0xFF;

		constexpr uint8 CursorEffect = 1;
		constexpr uint8 TypedEffect = 2;
		constexpr uint8 BuzzerEffect = 4;

		/** The glyph map's entries a letter's code is looked up in. */
		constexpr int32 SearchedGlyphs = 0x144;

		/** A glyph's code; none for one that is no letter, where a name's text ends. */
		std::optional<FMesCode> CodeOf(const FMesNameTables& Tables, uint16 Glyph)
		{
			const std::span<const uint8> Entry = Tables.GlyphMapEntry(Glyph);
			if (Entry.size() != 2 || (Entry[0] == 0 && Entry[1] == 0))
			{
				return std::nullopt;
			}
			return FMesCode{Entry[0], Entry[1]};
		}

		std::vector<FMesCode> CodesOf(std::span<const uint8> Text, uint8 LeadByte)
		{
			std::vector<FMesCode> Codes;
			for (std::size_t At = 0; At < Text.size() && Text[At] != 0; ++At)
			{
				const bool bTwoBytes = Text[At] >= LeadByte && At + 1 < Text.size();
				Codes.push_back(bTwoBytes ? FMesCode{Text[At], Text[At + 1]} : FMesCode{0, Text[At]});
				At += bTwoBytes ? 1 : 0;
			}
			return Codes;
		}

		/** Whether anything is seen of it: a blank is a letter without ink. */
		bool HasInk(const FMesFont& Font, FMesCode Code)
		{
			const std::optional<FMesFont::FGlyphRows> Rows = Font.Rows(Code);
			return Rows && std::ranges::any_of(*Rows, [](uint16 Row) { return Row != 0; });
		}

		/** The glyphs of these codes; none where the map lacks one. */
		std::vector<uint16> GlyphsOf(const FMesNameTables& Tables, std::span<const FMesCode> Codes)
		{
			std::vector<uint16> Glyphs;
			for (const FMesCode Code : Codes)
			{
				int32 Glyph = 0;
				while (Glyph < SearchedGlyphs && CodeOf(Tables, static_cast<uint16>(Glyph)) != Code)
				{
					++Glyph;
				}
				if (Glyph == SearchedGlyphs)
				{
					return {};
				}
				Glyphs.push_back(static_cast<uint16>(Glyph));
			}
			return Glyphs;
		}
	}

	void FMenuName::TakeFingers(int32& Column, int32& Row, bool& bGoesOn, bool& bRenders)
	{
		if (!Drawn.Name)
		{
			return;
		}
		TakeButtonsAtMark(Column, Row, bRenders);
		// As the player saw it: the frame just drawn.
		const FMenuNameEntry& Entry = *Drawn.Name;
		bool bTakes = false;
		if (Tapped)
		{
			const FMenuPoint At = *std::exchange(Tapped, std::nullopt);
			if (const FMenuNameCell* const Lifted = Entry.CellAt(At))
			{
				Column = Lifted->Column;
				Row = Lifted->Row;
				if (Lifted->Kind == FMenuNameCell::EKind::End)
				{
					bTakes = true;
				}
				else
				{
					TypeTouched(*Lifted);
				}
			}
			else if (const std::optional<int32> Place = Entry.PlaceAt(At))
			{
				MarkTouched(*Place);
			}
			bRenders = true;
		}
		if (bCodeAsked && Code == EMenuCode::Cancel)
		{
			EraseTouched();
			Code = EMenuCode::None;
			bRenders = true;
		}
		if (bTakes || (bCodeAsked && Code == EMenuCode::Start))
		{
			bGoesOn = !TakesTouched();
			Code = EMenuCode::None;
			bRenders = true;
		}
		const std::optional<FMenuPoint> Finger = Services.Touch->Finger();
		const FMenuNameCell* const Under = Finger ? Entry.CellAt(*Finger) : nullptr;
		if (Under == nullptr)
		{
			return;
		}
		if (Under->Column != Column || Under->Row != Row)
		{
			Column = Under->Column;
			Row = Under->Row;
			// The letter another finger just typed is what is heard.
			if (!bRenders)
			{
				PlaySound(CursorEffect);
			}
		}
		if (Code <= EMenuCode::Up)
		{
			// The cursor is the finger's.
			Code = EMenuCode::None;
		}
	}

	void FMenuName::TakeButtonsAtMark(int32 Column, int32 Row, bool& bRenders)
	{
		// The French translation's buttons always do; and where the name ends all of them do the same.
		if (bCodeAsked || Resources.IsFrench() || !IsMarkedBetween() || Position >= static_cast<int32>(SeenLetters().size()))
		{
			return;
		}
		if (Code == EMenuCode::Cancel)
		{
			EraseTouched();
		}
		else if (const auto Under = std::ranges::find_if(Drawn.Name->Cells, [Column, Row](const FMenuNameCell& Each) { return Each.Column == Column && Each.Row == Row; });
				 Code == EMenuCode::Confirm && Under != Drawn.Name->Cells.end() && Under->Kind != FMenuNameCell::EKind::End)
		{
			TypeTouched(*Under);
		}
		else
		{
			return;
		}
		Code = EMenuCode::None;
		bRenders = true;
	}

	void FMenuName::TypeTouched(const FMenuNameCell& Touched)
	{
		std::vector<uint16> Letters = SeenLetters();
		const int32 Count = static_cast<int32>(Letters.size());
		const int32 At = std::min(Position, Count);
		const bool bOver = At < Count && !IsMarkedBetween();
		if (!bOver && Count >= MostLetters())
		{
			PlaySound(BuzzerEffect);
			return;
		}
		// The Japanese release types an empty cell's own glyph.
		const bool bSpace = Touched.Kind == FMenuNameCell::EKind::Space && !Services.Text.Font->Encoding().IsJapanese();
		const uint16 Typed = bSpace ? Space : Cell(Touched.Row, Touched.Column);
		if (bOver)
		{
			Letters[static_cast<std::size_t>(At)] = Typed;
		}
		else
		{
			Letters.insert(Letters.begin() + At, Typed);
			TouchedPosition = At + 1;
		}
		SetLetters(Letters, At + 1);
		PlaySound(TypedEffect);
	}

	void FMenuName::EraseTouched()
	{
		std::vector<uint16> Letters = SeenLetters();
		const int32 At = std::max(std::min(Position, static_cast<int32>(Letters.size())) - 1, 0);
		if (!Letters.empty())
		{
			Letters.erase(Letters.begin() + At);
		}
		TouchedPosition = IsMarkedBetween() ? At : TouchedPosition;
		SetLetters(Letters, At);
	}

	void FMenuName::MarkTouched(int32 At)
	{
		std::vector<uint16> Letters = SeenLetters();
		if (Letters.empty() && Glyphs == OpenedGlyphs)
		{
			// Nothing is typed yet: the name the screen opened with, as if it had been.
			Letters = GlyphsOf(*Services.Text.Tables, CodesOf(Text, Services.Text.Font->LeadByte()));
		}
		if (static_cast<int32>(Letters.size()) > MostLetters())
		{
			return;
		}
		const int32 Place = std::min(At, static_cast<int32>(Letters.size()));
		if (Letters.empty() || (Place == Position && IsMarkedBetween()))
		{
			return;
		}
		TouchedPosition = Place;
		SetLetters(Letters, Place);
		PlaySound(CursorEffect);
	}

	bool FMenuName::TakesTouched()
	{
		const FMesFont& Font = *Services.Text.Font;
		if (std::ranges::any_of(CodesOf(Text, Font.LeadByte()), [&Font](FMesCode Seen) { return HasInk(Font, Seen); }))
		{
			return true;
		}
		PlaySound(BuzzerEffect);
		Glyphs = OpenedGlyphs;
		Text = OpenedText;
		Position = 0;
		TouchedPosition = -1;
		return false;
	}

	std::vector<uint16> FMenuName::SeenLetters() const
	{
		std::vector<uint16> Letters;
		std::vector<FMesCode> Codes;
		for (const uint16 Glyph : Glyphs)
		{
			const std::optional<FMesCode> Code = CodeOf(*Services.Text.Tables, Glyph);
			if (!Code)
			{
				break;
			}
			Letters.push_back(Glyph);
			Codes.push_back(*Code);
		}
		// Blanks past the mark are none that a finger typed: the Japanese release's buttons leave them where they delete.
		while (static_cast<int32>(Letters.size()) > Position && !HasInk(*Services.Text.Font, Codes.back()))
		{
			Letters.pop_back();
			Codes.pop_back();
		}
		return Letters;
	}

	void FMenuName::SetLetters(std::span<const uint16> Letters, int32 Place)
	{
		Glyphs.fill(Resources.IsFrench() ? Deleted : Untyped);
		if (!Resources.IsFrench())
		{
			Glyphs[FirstEnd] = NameEnd;
		}
		std::copy(Letters.begin(), Letters.end(), Glyphs.begin());
		if (Letters.empty())
		{
			// Emptied, and so not taken by the buttons either.
			Glyphs[0] = Deleted;
		}
		Position = Place;
		TypeText();
	}

	void FMenuName::DescribeEntry()
	{
		if (Services.Touch == nullptr || !Services.Touch->IsThere())
		{
			Drawn.Name.reset();
			return;
		}
		const FMesFont& Font = *Services.Text.Font;
		if (!Drawn.Name)
		{
			FMenuNameEntry& Entry = Drawn.Name.emplace();
			Entry.Rows = Places.LastRow + 1;
			Entry.RowHeight = LettersRowHeight;
			Entry.Reach = BesideLetter;
			Entry.Letters = {static_cast<int16>(Places.GridX - BesideGrid), static_cast<int16>(Places.GridY), static_cast<int16>(Places.WindowWidth),
				static_cast<int16>(Entry.Rows * LettersRowHeight)};
			for (int32 Row = 0; Row < Entry.Rows; ++Row)
			{
				for (int32 Column = 0; Column <= LastColumn && Cell(Row, Column) != RowEnd; ++Column)
				{
					if (Column % FMenuNameEntry::BlockColumns == FMenuNameEntry::BlockColumns - 1)
					{
						continue;
					}
					FMenuNameCell Placed{.Column = Column, .Row = Row};
					Placed.Middle = {Places.GridX + Column * Places.GlyphWidth + Places.GlyphWidth / 2, Places.GridY + Row * LettersRowHeight + LettersRowHeight / 2};
					const uint8 Byte = Cell(Row, Column);
					if (Byte == EndCell)
					{
						Placed.Kind = FMenuNameCell::EKind::End;
						Placed.Middle.X = Places.EndX + LettersRowHeight / 2;
					}
					else if (Byte == Blank || Byte == Wall)
					{
						Placed.Kind = FMenuNameCell::EKind::Space;
					}
					else if (const std::optional<FMesCode> Code = CodeOf(*Services.Text.Tables, Byte))
					{
						Placed.Code = *Code;
					}
					else
					{
						continue;
					}
					Entry.Cells.push_back(Placed);
				}
			}
			Entry.Prompt = PromptText;
			Entry.Most = MostLetters();
			Entry.Line = {NameX - BesideName, NameY - AboveName, static_cast<int16>(Entry.Most * Places.GlyphWidth + 2 * BesideName), NameTouchHeight};
		}
		FMenuNameEntry& Entry = *Drawn.Name;
		// Where the cursor's box is drawn.
		Entry.Column = (BoxTop.Corners[0].X - Places.GridX) / Places.GlyphWidth;
		Entry.Row = (BoxTop.Corners[0].Y - Places.GridY) / LettersRowHeight;
		Entry.Owner = Member(0);
		Entry.Name = CodesOf(Text, Font.LeadByte());
		Entry.Edges.assign(1, NameX);
		for (const FMesCode Code : Entry.Name)
		{
			Entry.Edges.push_back(Entry.Edges.back() + (Resources.IsFrench() ? Font.WidthUnits(Code) : Places.GlyphWidth));
		}
		Entry.Place = Position;
		Entry.bBetween = IsMarkedBetween();
		const FMenuWindowGrowth& Growth = Growths[GridWindow];
		const bool bOpen = Flags[MenuFlag::Windows + GridWindow] != 0 && Growth.Width > 0;
		Entry.Grown = bOpen ? static_cast<float>(Growth.GrownWidth) / static_cast<float>(Growth.Width) : 0.0f;
		Entry.bShown = bScreenShown;
		Entry.bTyping = bControlsShown;
	}
}
