#include "SecondScreen/TalkList.h"

#include "SecondScreen/TalkHistory.h"
#include "SecondScreen/TalkLetters.h"
#include "Text/MesCharacters.h"

#include <algorithm>
#include <cmath>

namespace Weltall
{
	namespace
	{
		/** The faces' column and the text's, from the list's left edge. */
		constexpr float FaceX = 7.0f;
		constexpr float TextX = 38.0f;
		constexpr float TextRight = 12.0f;
		/** Free below the newest message, where the mark that the game waits stands. */
		constexpr float Below = 16.0f;
		constexpr float Above = 6.0f;

		/** The text about as large as the first screen's on its larger display; the names are the font's own size. */
		constexpr float TextScale = 1.25f;
		constexpr float RowHeight = 18.0f;
		constexpr float NameHeight = 15.0f;
		constexpr float FaceHeight = 26.0f;

		/** Between two messages: of two speakers, of one, and of two conversations with their line in the middle. */
		constexpr float SpeechGap = 9.0f;
		constexpr float SameGap = 4.0f;
		constexpr float ConversationGap = 21.0f;

		constexpr FDrawColor PastInk{70, 74, 90};
		constexpr FDrawColor PastGold{82, 71, 48};
		constexpr FDrawColor RuleColour{74, 78, 98};
		constexpr FDrawColor RuleEnd{6, 7, 12};
		constexpr FDrawColor BarColour{112, 112, 120};
		constexpr int32 SmallFaces = 0x14E;
		/** The lists' red arrow, which stands before an answer given. */
		constexpr int32 ListArrow = 0x15B;

		/** How long the messages still to be laid out may take in a frame: so many beside those in view. */
		constexpr int32 BlocksAFrame = 6;

		constexpr double RunSeconds = 0.32;
		constexpr float LeastRun = 6.0f;
		constexpr double ReturnSeconds = 0.09;
		constexpr double RiseSeconds = 0.07;
		constexpr double ComeSeconds = 0.25;
		constexpr double BarSeconds = 0.2;

		FDrawColor Lit(FDrawColor Colour, float Light)
		{
			const auto Channel = [Light](uint8 Value) { return static_cast<uint8>(std::lround(static_cast<float>(Value) * std::clamp(Light, 0.0f, 1.0f))); };
			return {Channel(Colour.R), Channel(Colour.G), Channel(Colour.B)};
		}

		/** To the display's own pixels, on which the letters stay sharp. */
		float ToDisplay(float Value)
		{
			return std::floor(Value * 4.0f + 0.5f) * 0.25f;
		}

		float Eased(float Value, float To, double DeltaSeconds, double Seconds)
		{
			const float Gone = Value + (To - Value) * static_cast<float>(1.0 - std::exp(-DeltaSeconds / Seconds));
			return std::abs(To - Gone) < 0.1f ? To : Gone;
		}

		bool SpeaksOn(const FTalkEntry& Entry, const FTalkText& Text, const FTalkEntry& Before, const FTalkText& TextBefore)
		{
			return Entry.Conversation == Before.Conversation && !Text.Speaker.empty() && Text.Speaker == TextBefore.Speaker;
		}
	}

	void FTalkList::Open()
	{
		Back = 0.0f;
		Run = 0.0f;
		Rise = 0.0f;
		Bar = 0.0f;
		bHeld = false;
		bReturns = false;
		bOpened = true;
	}

	void FTalkList::Pull(float ByY)
	{
		Run = 0.0f;
		bReturns = false;
		Back = std::clamp(Back + ByY, 0.0f, MostBack);
	}

	void FTalkList::Update(bool bPulled, double DeltaSeconds)
	{
		bHeld = bPulled;
		if (!bPulled)
		{
			if (bReturns)
			{
				Run = 0.0f;
				Back = Eased(Back, 0.0f, DeltaSeconds, ReturnSeconds);
				bReturns = Back > 0.0f;
			}
			else if (Run != 0.0f)
			{
				Back += Run * static_cast<float>(DeltaSeconds);
				Run *= static_cast<float>(std::exp(-DeltaSeconds / RunSeconds));
				if (std::abs(Run) < LeastRun || Back <= 0.0f || Back >= MostBack)
				{
					Run = 0.0f;
				}
				Back = std::clamp(Back, 0.0f, MostBack);
			}
		}
		Rise = Eased(Rise, 0.0f, DeltaSeconds, RiseSeconds);
		const float Step = static_cast<float>(DeltaSeconds / BarSeconds);
		Bar = std::clamp(Bar + (Back > 0.5f ? Step : -Step), 0.0f, 1.0f);
	}

	FTalkList::FBlock& FTalkList::Read(const FTalkEntry& Entry, const FMesFont& Font, std::span<const std::string> Names)
	{
		FBlock& Block = Blocks[Entry.Number];
		if (Block.Read != Entry.State)
		{
			Block.Text = FTalkText::Of(Entry.Message, Entry.Shape, FMesCharacters::Of(Font.Encoding()), Names);
			Block.Words.clear();
			for (const FTalkText::FParagraph& Paragraph : Block.Text.Paragraphs)
			{
				Block.Words.push_back(FTalkWords::Of(Paragraph.Glyphs, Font));
			}
			Block.Read = Entry.State;
		}
		return Block;
	}

	const FTalkList::FBlock& FTalkList::LayOut(FPanelCanvas& Canvas, float Width, const FTalkEntry& Entry, const FTalkEntry* Before, std::span<const std::string> Names)
	{
		const FMesFont& Font = Canvas.Art().Letters();
		FBlock& Block = Read(Entry, Font, Names);
		if (Block.Laid == Entry.State)
		{
			return Block;
		}
		Block.bHeaded = !Block.Text.Speaker.empty() && (Before == nullptr || !SpeaksOn(Entry, Block.Text, *Before, Read(*Before, Font, Names).Text));
		// What was there when the page opened, and an older message only now laid out, has not come.
		const bool bNew = !bOpened && (Block.Laid >= 0 || Entry.Number > Newest);
		const std::size_t RowsBefore = Block.Laid < 0 ? 0 : Block.Rows.size();
		Block.Rows.clear();
		float Y = Block.bHeaded ? NameHeight : 0.0f;
		for (std::size_t Paragraph = 0; Paragraph < Block.Words.size(); ++Paragraph)
		{
			const FTalkWords& Words = Block.Words[Paragraph];
			const auto WidthOf = [&](std::span<const FMesCode> Run) { return TalkWidth(Canvas, Words, Run, TextScale); };
			for (const FTalkRow Row : BreakTalk(Words.Glyphs, FMesCharacters::Of(Font.Encoding()), Width - TextX - TextRight, WidthOf))
			{
				Block.Rows.push_back({static_cast<int32>(Paragraph), Row, Y});
				Y += RowHeight;
			}
		}
		Block.Height = Block.bHeaded ? std::max(Y, FaceHeight) : Y;
		Block.FirstNew = bNew ? std::min(RowsBefore, Block.Rows.size()) : Block.Rows.size();
		Block.Came = Canvas.Seconds();
		Block.Laid = Entry.State;
		return Block;
	}

	void FTalkList::Arrange(FPanelCanvas& Canvas, const FPanelRect& Area, const FTalkHistory& History, std::span<const std::string> Names)
	{
		const std::deque<FTalkEntry>& Entries = History.Entries();
		if (Blocks.size() > Entries.size())
		{
			std::erase_if(Blocks, [&](const auto& Block) { return Entries.empty() || Block.first < Entries.front().Number || Block.first > Entries.back().Number; });
		}
		Places.clear();
		float Depth = 0.0f;
		int32 Further = BlocksAFrame;
		for (std::size_t Index = Entries.size(); Index-- > 0;)
		{
			const FTalkEntry& Entry = Entries[Index];
			const FTalkEntry* const Before = Index > 0 ? &Entries[Index - 1] : nullptr;
			const auto Known = Blocks.find(Entry.Number);
			if ((Known == Blocks.end() || Known->second.Laid != Entry.State) && Depth > Area.Height + Back && Further-- <= 0)
			{
				break;
			}
			const FBlock& Block = LayOut(Canvas, Area.Width, Entry, Before, Names);
			Depth += Block.Height;
			const bool bBegins = Before != nullptr && Before->Conversation != Entry.Conversation;
			Places.push_back({&Entry, &Block, Depth, bBegins});
			Depth += bBegins ? ConversationGap : Block.bHeaded || Block.Text.Speaker.empty() ? SpeechGap : SameGap;
		}
		MostBack = Places.empty() ? 0.0f : std::max(Places.back().Depth + Above + Below - Area.Height, 0.0f);
	}

	void FTalkList::DrawBlock(FPanelCanvas& Canvas, const FPanelRect& Area, const FPlace& Place, float Top, bool bLatest) const
	{
		const FBlock& Block = *Place.Block;
		// The list has no edge above but its first message: its rows go into the dark there, and below too where it is pulled back.
		const float Rest = std::clamp((MostBack - Back) / 20.0f, 0.0f, 1.0f);
		const auto LightAt = [&Area, Rest](float Y)
		{
			return std::min(1.0f - Rest * (1.0f - std::clamp((Y - Area.Y + 4.0f) / 26.0f, 0.0f, 1.0f)), (Area.Bottom() - Y - 2.0f) / 22.0f);
		};
		const float Come = std::clamp(static_cast<float>((Canvas.Seconds() - Block.Came) / ComeSeconds), 0.0f, 1.0f);
		if (Block.bHeaded)
		{
			const float Light = LightAt(Top) * (Block.FirstNew == 0 ? Come : 1.0f);
			if (Light > 0.0f)
			{
				Canvas.Glyphs(Area.X + TextX, Top, Block.Text.Speaker, Lit(bLatest ? PanelInk::Gold : PastGold, Light));
			}
		}
		const int32 Face = Place.Entry->Face != FTalkEntry::NoFace ? Place.Entry->Face : Block.Text.KnownName;
		if (Face != FTalkEntry::NoFace && (Block.bHeaded || Block.Text.Speaker.empty()))
		{
			const float Light = LightAt(Top) * (Block.FirstNew == 0 ? Come : 1.0f);
			if (Light > 0.0f)
			{
				Canvas.Picture(EPanelSheet::Menu, SmallFaces + Face, Area.X + FaceX, Top + 1.0f, {.Tint = Lit(bLatest ? PanelInk::Plain : PastInk, Light)});
			}
		}
		for (std::size_t Index = 0; Index < Block.Rows.size(); ++Index)
		{
			const FRow& Row = Block.Rows[Index];
			const float Light = LightAt(Top + Row.Y) * (Index >= Block.FirstNew ? Come : 1.0f);
			if (Light <= 0.0f)
			{
				continue;
			}
			const FTalkWords& Words = Block.Words[static_cast<std::size_t>(Row.Paragraph)];
			const bool bChosen = Block.Text.Paragraphs[static_cast<std::size_t>(Row.Paragraph)].bChosen;
			const std::array<uint8, 3>& Chosen = Place.Entry->Message.ChosenColor;
			const FDrawColor Plain = bLatest ? PanelInk::Plain : PastInk;
			const FDrawColor Ink = bChosen ? FDrawColor{Chosen[0], Chosen[1], Chosen[2]} : Plain;
			const float Past = bChosen && !bLatest ? 0.35f : 1.0f;
			if (bChosen && Row.Glyphs.First == 0)
			{
				const FPanelRect Arrow = Canvas.BoundsOf(EPanelSheet::Menu, ListArrow);
				Canvas.Picture(EPanelSheet::Menu, ListArrow, Area.X + TextX - Arrow.Width - 4.0f, Top + Row.Y + std::floor((TextScale * FPanelCanvas::TextHeight - Arrow.Height) * 0.5f),
					{.Tint = Lit(PanelInk::Plain, Light * Past)});
			}
			DrawTalk(Canvas, Words, std::span(Words.Glyphs).subspan(static_cast<std::size_t>(Row.Glyphs.First), static_cast<std::size_t>(Row.Glyphs.Count)), Area.X + TextX,
				Top + Row.Y, TextScale, Lit(Ink, Light * Past), Lit(Plain, Light));
		}
	}

	void FTalkList::Draw(FPanelCanvas& Canvas, const FPanelRect& Area, const FTalkHistory& History, std::span<const std::string> Names)
	{
		if (Buttons != Canvas.Art().ButtonsState())
		{
			// Those of a controller just taken up are not as wide as the last one's: everything is set anew, where it is.
			Buttons = Canvas.Art().ButtonsState();
			Blocks.clear();
			bOpened = true;
		}
		Arrange(Canvas, Area, History, Names);
		if (Places.empty())
		{
			return;
		}
		// What was there stays where it is as something is added below it, and then makes room.
		const auto Last = std::ranges::find(Places, Newest, [](const FPlace& Place) { return Place.Entry->Number; });
		const float Added = bOpened || Last == Places.end() ? 0.0f : Last->Depth - NewestDepth;
		if (Added != 0.0f)
		{
			(bHeld ? Back : Rise) += Added;
			bReturns = true;
		}
		Newest = Places.front().Entry->Number;
		NewestDepth = Places.front().Depth;
		bOpened = false;

		const FPanelCanvas::FClip Clip(Canvas, Area);
		const float End = Area.Bottom() - Below + ToDisplay(Back + Rise);
		for (const FPlace& Place : Places)
		{
			const float Top = End - Place.Depth;
			if (Top > Area.Bottom() + ConversationGap)
			{
				continue;
			}
			if (Top + Place.Block->Height < Area.Y)
			{
				break;
			}
			DrawBlock(Canvas, Area, Place, Top, Place.Entry->Conversation == History.Conversation());
			if (Place.bBegins)
			{
				const float Y = Top - ConversationGap * 0.5f;
				const float Middle = Area.X + Area.Width * 0.5f;
				Canvas.GradientAcross({Area.X + FaceX, Y, Middle - Area.X - FaceX, 1.0f}, RuleEnd, RuleColour);
				Canvas.GradientAcross({Middle, Y, Area.Right() - FaceX - Middle, 1.0f}, RuleColour, RuleEnd);
			}
		}
		if (Bar > 0.0f && MostBack > 0.0f)
		{
			const FPanelRect Track{Area.Right() - 5.0f, Area.Y + 6.0f, 2.0f, Area.Height - 12.0f};
			const float Knob = std::max(Track.Height * Area.Height / (Area.Height + MostBack), 12.0f);
			Canvas.Fill({Track.X, Track.Y + (Track.Height - Knob) * (1.0f - Back / MostBack), Track.Width, Knob}, Lit(BarColour, Bar));
		}
	}
}
