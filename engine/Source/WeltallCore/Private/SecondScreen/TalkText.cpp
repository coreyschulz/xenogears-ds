#include "SecondScreen/TalkText.h"

#include "Text/MesButtonWords.h"
#include "Text/MesCharacters.h"
#include "Text/MessageLog.h"

#include <algorithm>
#include <array>
#include <string_view>

namespace Weltall
{
	namespace
	{
		/** The longest line that can be a speaker's name (FMessageLogScreen::IsSpeaker). */
		constexpr std::size_t LongestSpeaker = 24;
		/** The glyphs the authors filled a line with at least, where they did not end it on purpose. */
		constexpr std::size_t FilledLine = 24;

		constexpr std::array<std::string_view, 3> Quotes = {"\"", "「", "『"};
		/** A thought stands in these. */
		constexpr std::array<std::string_view, 2> Brackets = {"(", "（"};
		/** What no name has in it, a cry and the words before somebody else's do. */
		constexpr std::array<std::string_view, 4> NamesNever = {",", "!", "、", "！"};
		/** What the authors set before a point of a list. */
		constexpr std::array<std::string_view, 3> Points = {"・", "＞", "※"};
		constexpr std::array<std::string_view, 12> SentenceEnds = {".", "!", "?", "…", "\"", ")", ":", "。", "！", "？", "」", "』"};
		/** What a row does not begin with where a word has to be broken: marks that belong to the letter before them, the small kana among them. */
		constexpr std::string_view Bound = ".,!?)\":;…、。，．！？」』）ーぁぃぅぇぉっゃゅょァィゥェォッャュョ";

		/** Words that have a capital only where something begins: no name is one of them. */
		constexpr std::array<std::string_view, 57> Openings = {
			"All", "Although", "An", "And", "Are", "As", "At", "Because", "Become", "But", "By", "Did", "Do", "For", "From", "He", "Her", "His", "How", "If",
			"In", "Is", "It", "Let", "Like", "My", "No", "Not", "Now", "Of", "On", "Or", "Our", "She", "So", "That", "The", "Then", "There", "These", "They",
			"This", "Those", "To", "We", "What", "When", "Where", "Whether", "Which", "While", "Who", "Why", "With", "Without", "You", "Your"};

		template <std::size_t Count>
		bool IsAmong(const std::array<std::string_view, Count>& Characters, std::string_view Character)
		{
			return std::ranges::find(Characters, Character) != Characters.end();
		}

		bool IsSpace(std::string_view Character)
		{
			return Character == " " || Character == "　";
		}

		/** A small letter of the alphabets the game's scripts and their translations are written in: Latin with its accents, and Cyrillic. */
		bool IsSmallLetter(std::string_view Character)
		{
			if (Character.size() == 1)
			{
				return Character[0] >= 'a' && Character[0] <= 'z';
			}
			if (Character.size() != 2)
			{
				return false;
			}
			const uint32 Point = (static_cast<uint8>(Character[0]) & 0x1Fu) << 6 | (static_cast<uint8>(Character[1]) & 0x3Fu);
			return (Point >= 0xDF && Point <= 0xFF && Point != 0xF7) || (Point >= 0x430 && Point <= 0x45F);
		}

		bool IsLetter(std::string_view Character)
		{
			return IsSmallLetter(Character) || (Character.size() == 1 && Character[0] >= 'A' && Character[0] <= 'Z') || Character.size() == 2;
		}

		bool IsCapital(std::string_view Character)
		{
			return IsLetter(Character) && !IsSmallLetter(Character);
		}

		bool IsDigit(std::string_view Character)
		{
			return Character.size() == 1 && Character[0] >= '0' && Character[0] <= '9';
		}

		/** The text of glyphs, those that stand for no character left out. */
		std::string WordsOf(std::span<const FMesCode> Glyphs, const FMesCharacters& Characters)
		{
			std::string Words;
			for (const FMesCode Code : Glyphs)
			{
				Words += Characters.CharacterOf(Code);
			}
			return Words;
		}

		/** A line of a message as its author wrote it. */
		struct FWrittenLine
		{
			std::vector<FMesCode> Glyphs;
			bool bIndented = false;
			/** Its glyphs with the spaces before them. */
			std::size_t Length = 0;
		};

		FWrittenLine WrittenLine(std::span<const FMesPlacedGlyph> Line, const FMesCharacters& Characters)
		{
			FWrittenLine Written;
			Written.Glyphs = TalkLine(Line, Characters);
			if (!Written.Glyphs.empty())
			{
				const auto IsGlyph = [&Characters](const FMesPlacedGlyph& Glyph) { return !IsSpace(Characters.CharacterOf(Glyph.Code)); };
				const std::size_t Indent = static_cast<std::size_t>(std::ranges::find_if(Line, IsGlyph) - Line.begin());
				Written.bIndented = Indent != 0;
				Written.Length = Indent + Written.Glyphs.size();
			}
			return Written;
		}

		bool EndsSentence(std::span<const FMesCode> Glyphs, const FMesCharacters& Characters)
		{
			return !Glyphs.empty() && IsAmong(SentenceEnds, Characters.CharacterOf(Glyphs.back()));
		}

		/** How wide the author's lines were filled, as far as the message shows. */
		std::size_t WidestOf(std::span<const FWrittenLine> Lines)
		{
			std::size_t Widest = FilledLine;
			for (const FWrittenLine& Line : Lines)
			{
				Widest = std::max(Widest, Line.Length);
			}
			return Widest;
		}

		/** Whether a line had room for the first word of the next, which its author then set below on purpose. */
		bool HadRoom(const FWrittenLine& Line, const FWrittenLine& Next, std::size_t Widest, const FMesCharacters& Characters)
		{
			const auto IsWordEnd = [&Characters](FMesCode Code) { return IsSpace(Characters.CharacterOf(Code)); };
			const std::size_t Word = static_cast<std::size_t>(std::ranges::find_if(Next.Glyphs, IsWordEnd) - Next.Glyphs.begin());
			return Line.Length + 1 + Word <= Widest;
		}

		/** Whether a line is written as a name is: each of its words with a capital, and no mark at its end. */
		bool IsWrittenAsName(std::span<const FMesCode> Glyphs, const FMesCharacters& Characters)
		{
			bool bWordBegins = true;
			for (const FMesCode Code : Glyphs)
			{
				const std::string_view Character = Characters.CharacterOf(Code);
				if (bWordBegins && IsSmallLetter(Character))
				{
					return false;
				}
				bWordBegins = IsSpace(Character);
			}
			return !Glyphs.empty() && IsLetter(Characters.CharacterOf(Glyphs.back()));
		}

		/** Whether a message's first line names who says the others; bFace: somebody's face was beside them. */
		bool NamesSpeaker(const std::vector<FWrittenLine>& Lines, const FMesCharacters& Characters, bool bKnownName, bool bFace)
		{
			const FWrittenLine& First = Lines.front();
			if (Lines.size() < 2 || First.Glyphs.empty() || First.Glyphs.size() > LongestSpeaker)
			{
				return false;
			}
			const auto Has = [&](const auto& Marks) { return std::ranges::any_of(First.Glyphs, [&](FMesCode Code) { return IsAmong(Marks, Characters.CharacterOf(Code)); }); };
			if (Has(Quotes))
			{
				return false;
			}
			if (bKnownName)
			{
				return true;
			}
			const FWrittenLine& Second = Lines[1];
			if (Second.Glyphs.empty())
			{
				return false;
			}
			const std::string_view Opening = Characters.CharacterOf(Second.Glyphs.front());
			if (IsAmong(Quotes, Opening))
			{
				return !Has(NamesNever);
			}
			if (IsAmong(Brackets, Opening))
			{
				// Below a line of its own they may also hold what a sign or an animal's cry means.
				return !First.bIndented && !EndsSentence(First.Glyphs, Characters);
			}
			// Speech without its quotes: beside a face, a name on a line by itself. Most windows with one begin with what is said.
			const bool bWords = std::ranges::any_of(Second.Glyphs, [&Characters](FMesCode Code) { return IsSpace(Characters.CharacterOf(Code)); });
			return bFace && bWords && !IsSmallLetter(Opening) && IsWrittenAsName(First.Glyphs, Characters) && HadRoom(First, Second, WidestOf(Lines), Characters);
		}

		/** Whether a line opens with one of those words, which a point would make a short one (No.1). */
		bool OpensWithCapital(std::span<const FMesCode> Glyphs, const FMesCharacters& Characters)
		{
			const auto IsEnd = [&Characters](FMesCode Code) { return !IsLetter(Characters.CharacterOf(Code)); };
			const std::size_t Word = static_cast<std::size_t>(std::ranges::find_if(Glyphs, IsEnd) - Glyphs.begin());
			return (Word == Glyphs.size() || Characters.CharacterOf(Glyphs[Word]) != ".") && IsAmong(Openings, WordsOf(Glyphs.first(Word), Characters));
		}

		/** Whether a line is a row of a data sheet: what is measured, with a capital, the figure and its unit. */
		bool IsMeasured(std::span<const FMesCode> Glyphs, const FMesCharacters& Characters)
		{
			const auto IsFigure = [&Characters](FMesCode Code)
			{
				const std::string_view Character = Characters.CharacterOf(Code);
				return IsDigit(Character) || Character == "." || Character == ",";
			};
			const auto WordBefore = [&](std::size_t End)
			{
				std::size_t From = End;
				while (From > 0 && !IsSpace(Characters.CharacterOf(Glyphs[From - 1])))
				{
					--From;
				}
				return Glyphs.subspan(From, End - From);
			};
			const std::span<const FMesCode> Unit = WordBefore(Glyphs.size());
			if (Unit.size() + 1 >= Glyphs.size() || !IsCapital(Characters.CharacterOf(Glyphs.front())))
			{
				return false;
			}
			const std::span<const FMesCode> Figure = WordBefore(Glyphs.size() - Unit.size() - 1);
			return !Figure.empty() && std::ranges::all_of(Figure, IsFigure) && std::ranges::all_of(Unit, [&](FMesCode Code) { return IsSmallLetter(Characters.CharacterOf(Code)); });
		}

		/** Whether a text ends in a figure, with the letters of its unit or without (12G): a price, a table's or a code's, which no mark ends. */
		bool EndsInFigure(std::span<const FMesCode> Glyphs, const FMesCharacters& Characters)
		{
			constexpr std::size_t LongestUnit = 2;
			std::size_t Unit = 0;
			while (Unit < Glyphs.size() && Unit <= LongestUnit && IsCapital(Characters.CharacterOf(Glyphs[Glyphs.size() - 1 - Unit])))
			{
				++Unit;
			}
			return Unit <= LongestUnit && Unit < Glyphs.size() && IsDigit(Characters.CharacterOf(Glyphs[Glyphs.size() - 1 - Unit]));
		}

		/** Whether a line may begin what stands for itself after a figure or a quoted code: with a capital, a figure or a quote. */
		bool OpensAnew(std::span<const FMesCode> Glyphs, const FMesCharacters& Characters)
		{
			const std::string_view Opening = Characters.CharacterOf(Glyphs.front());
			return IsCapital(Opening) || IsDigit(Opening) || Opening == "'" || IsAmong(Quotes, Opening);
		}

		/** The pronoun, a capital wherever it stands. */
		bool OpensWithI(std::span<const FMesCode> Glyphs, const FMesCharacters& Characters)
		{
			const std::string_view Next = Glyphs.size() > 1 ? Characters.CharacterOf(Glyphs[1]) : std::string_view();
			return Characters.CharacterOf(Glyphs.front()) == "I" && (Next.empty() || IsSpace(Next) || Next == "'");
		}

		/**
		 * Which lines of a message that nobody speaks are verse. Where it is set in stanzas, an empty line standing between two
		 * others of its page, those of a stanza are if there are more than one and each of them begins with a capital.
		 */
		std::vector<bool> VerseIn(std::span<const FWrittenLine> Lines, const FLoggedMessage& Message, const FTalkShape& Shape, const FMesCharacters& Characters)
		{
			std::vector<bool> Verse(Lines.size(), false);
			const auto IsWritten = [&](std::size_t Index) { return Index < Lines.size() && !Lines[Index].Glyphs.empty(); };
			const auto OpensPage = [&Shape](std::size_t Index) { return std::ranges::find(Shape.Pages, static_cast<int32>(Index)) != Shape.Pages.end(); };
			bool bStanzas = false;
			for (std::size_t Index = 1; Index + 1 < Lines.size(); ++Index)
			{
				bStanzas = bStanzas || (!IsWritten(Index) && IsWritten(Index - 1) && IsWritten(Index + 1) && !OpensPage(Index) && !OpensPage(Index + 1));
			}
			const auto IsOfStanza = [&](std::size_t Index) { return IsWritten(Index) && !Shape.IsAnswer(static_cast<int32>(Index)) && static_cast<int32>(Index) != Message.Chosen; };
			const auto HasCapital = [&](std::size_t Index)
			{
				const std::vector<FMesCode>& Glyphs = Lines[Index].Glyphs;
				const std::string_view Opening = Characters.CharacterOf(Glyphs.front());
				const bool bQuoted = Glyphs.size() > 1 && (Opening == "'" || IsAmong(Quotes, Opening));
				return IsCapital(bQuoted ? Characters.CharacterOf(Glyphs[1]) : Opening);
			};
			for (std::size_t From = 0; bStanzas && From < Lines.size();)
			{
				std::size_t To = From;
				bool bCapitals = true;
				for (; IsOfStanza(To); ++To)
				{
					bCapitals = bCapitals && HasCapital(To);
				}
				for (std::size_t Index = From; bCapitals && To - From > 1 && Index < To; ++Index)
				{
					Verse[Index] = true;
				}
				From = To + 1;
			}
			return Verse;
		}

		/** A paragraph going on with a further line of the message. */
		void Append(std::vector<FMesCode>& Glyphs, const std::vector<FMesCode>& Line, const FMesCharacters& Characters)
		{
			if (Glyphs.empty())
			{
				Glyphs = Line;
				return;
			}
			// A word broken at its hyphen goes together again.
			const bool bBroken = Glyphs.size() >= 2 && Characters.CharacterOf(Glyphs.back()) == "-" && IsLetter(Characters.CharacterOf(Glyphs[Glyphs.size() - 2]));
			const std::optional<FMesCharacterCode> Space = Characters.CodeAt(" ");
			if (!bBroken && Space)
			{
				Glyphs.push_back(Space->Code);
			}
			Glyphs.insert(Glyphs.end(), Line.begin(), Line.end());
			// Words that flow on stand one space apart. More than one are a slip of the author's there; in a line by itself they may be columns.
			const auto AreSpaces = [&Characters](FMesCode One, FMesCode Next) { return IsSpace(Characters.CharacterOf(One)) && IsSpace(Characters.CharacterOf(Next)); };
			const auto Spare = std::ranges::unique(Glyphs, AreSpaces);
			Glyphs.erase(Spare.begin(), Spare.end());
		}

		/** Whether a row may end before a paragraph's glyph At: at a space, after the dots of a pause, and after a hyphen between two words. */
		bool MayBreakBefore(std::span<const FMesCode> Glyphs, std::size_t At, const FMesCharacters& Characters)
		{
			const std::string_view Character = Characters.CharacterOf(Glyphs[At]);
			const auto Before = [&](std::size_t Back) { return At >= Back ? Characters.CharacterOf(Glyphs[At - Back]) : std::string_view(); };
			if (IsSpace(Character))
			{
				return true;
			}
			if (Before(1) == ".")
			{
				return Before(2) == "." && Bound.find(Character) == std::string_view::npos;
			}
			// Someone who stammers has a letter or two before it.
			return Before(1) == "-" && IsLetter(Character) && IsLetter(Before(2)) && IsLetter(Before(3)) && IsLetter(Before(4));
		}
	}

	std::vector<FMesCode> TalkLine(std::span<const FMesPlacedGlyph> Line, const FMesCharacters& Characters)
	{
		std::vector<FMesCode> Glyphs;
		std::size_t Kept = 0;
		for (const FMesPlacedGlyph& Glyph : Line)
		{
			const bool bSpace = IsSpace(Characters.CharacterOf(Glyph.Code));
			if (bSpace && Glyphs.empty())
			{
				continue;
			}
			Glyphs.push_back(Glyph.Code);
			Kept = bSpace ? Kept : Glyphs.size();
		}
		Glyphs.resize(Kept);
		return Glyphs;
	}

	FTalkText FTalkText::Of(const FLoggedMessage& Message, const FTalkShape& Shape, const FMesCharacters& Characters, std::span<const std::string> Names)
	{
		FTalkText Text;
		if (Message.Lines.empty())
		{
			return Text;
		}
		std::vector<FWrittenLine> Lines;
		Lines.reserve(Message.Lines.size());
		for (const std::vector<FMesPlacedGlyph>& Line : Message.Lines)
		{
			Lines.push_back(WrittenLine(Line, Characters));
		}

		std::size_t First = 0;
		if (!Shape.IsAnswer(0) && Message.Chosen != 0)
		{
			const auto Known = std::ranges::find(Names, WordsOf(Lines.front().Glyphs, Characters));
			const bool bKnown = Known != Names.end() && !Known->empty();
			if (NamesSpeaker(Lines, Characters, bKnown, Shape.bFace))
			{
				Text.Speaker = Lines.front().Glyphs;
				Text.KnownName = bKnown ? static_cast<int32>(Known - Names.begin()) : -1;
				First = 1;
			}
		}

		const std::vector<bool> Verse = First == 0 ? VerseIn(Lines, Message, Shape, Characters) : std::vector<bool>(Lines.size(), false);
		const std::size_t Widest = WidestOf(std::span(Lines).subspan(First));
		std::vector<FMesCode> Paragraph;
		const auto End = [&]
		{
			if (!Paragraph.empty())
			{
				Text.Paragraphs.push_back({std::move(Paragraph)});
				Paragraph.clear();
			}
		};
		// The author's lines were filled by hand: one that ends its sentence with room left for the next word was ended on purpose.
		const auto Begins = [&](std::size_t Index)
		{
			const FWrittenLine& Line = Lines[Index];
			if (Characters.Encoding().IsJapanese())
			{
				// Its lines end where its phrases do, and no space would tell them apart.
				return true;
			}
			const std::string_view Opening = Characters.CharacterOf(Line.Glyphs.front());
			if (IsSmallLetter(Opening))
			{
				return false;
			}
			if (Verse[Index] || Line.bIndented || IsAmong(Points, Opening))
			{
				return true;
			}
			// Elsewhere too verse, a heading and the points of a list go on with a capital, though nothing ended their last line.
			if (!EndsSentence(Paragraph, Characters) && OpensWithCapital(Line.Glyphs, Characters))
			{
				return true;
			}
			// A sheet's rows are as long as they come, whether or not the next would have begun on them.
			if (OpensAnew(Line.Glyphs, Characters) && IsMeasured(Lines[Index - 1].Glyphs, Characters))
			{
				return true;
			}
			if (std::ranges::find(Shape.Pages, static_cast<int32>(Index)) == Shape.Pages.end() && !HadRoom(Lines[Index - 1], Line, Widest, Characters))
			{
				return false;
			}
			if (EndsSentence(Paragraph, Characters))
			{
				return true;
			}
			// Codes, prices and the rows of a table stand for themselves, and no mark ends them.
			const bool bQuoted = Characters.CharacterOf(Paragraph.back()) == "'" && !OpensWithI(Line.Glyphs, Characters);
			return (bQuoted || EndsInFigure(Paragraph, Characters)) && OpensAnew(Line.Glyphs, Characters);
		};
		for (std::size_t Index = First; Index < Lines.size(); ++Index)
		{
			const FWrittenLine& Line = Lines[Index];
			const bool bChosen = static_cast<int32>(Index) == Message.Chosen;
			if (bChosen || Shape.IsAnswer(static_cast<int32>(Index)) || Line.Glyphs.empty())
			{
				End();
				if (bChosen && !Line.Glyphs.empty())
				{
					Text.Paragraphs.push_back({Line.Glyphs, true});
				}
				continue;
			}
			if (!Paragraph.empty() && Begins(Index))
			{
				End();
			}
			Append(Paragraph, Line.Glyphs, Characters);
		}
		End();
		return Text;
	}

	FTalkWords FTalkWords::Of(std::span<const FMesCode> Written, const FMesFont& Font)
	{
		std::vector<FMesPlacedGlyph> Placed;
		Placed.reserve(Written.size());
		for (const FMesCode Code : Written)
		{
			// Only the glyphs' order matters to a name.
			Placed.push_back({.Code = Code, .XUnits = static_cast<int16>(Placed.size())});
		}
		std::vector<FMesButtonWord> Named;
		FindMesButtonWords(Placed, Named, Font.Encoding());
		std::erase_if(Named, [](const FMesButtonWord& Word) { return Word.bDirections; });

		FTalkWords Words;
		for (std::size_t At = 0; At < Written.size();)
		{
			const auto Name = std::ranges::find(Named, At, &FMesButtonWord::FirstGlyph);
			const std::size_t Length = Name != Named.end() ? Name->GlyphCount : 1;
			std::optional<EPadButton> Button;
			if (Name != Named.end())
			{
				Button = Name->Button;
			}
			else if (IsMesButtonGlyph(Placed, At, Font.Encoding()))
			{
				Button = Font.FaceButton(Written[At]);
			}
			const std::span<const FMesCode> Own = Written.subspan(At, Length);
			if (Button && Words.Buttons.size() <= 0xFF)
			{
				Words.Glyphs.push_back({ButtonLead, static_cast<uint8>(Words.Buttons.size())});
				Words.Buttons.push_back({*Button, {Own.begin(), Own.end()}});
			}
			else
			{
				Words.Glyphs.insert(Words.Glyphs.end(), Own.begin(), Own.end());
			}
			At += Length;
		}
		return Words;
	}

	std::vector<FTalkRow> BreakTalk(std::span<const FMesCode> Glyphs, const FMesCharacters& Characters, float Width,
		const std::function<float(std::span<const FMesCode>)>& WidthOf)
	{
		const auto IsSpaceAt = [&](std::size_t At) { return IsSpace(Characters.CharacterOf(Glyphs[At])); };
		const auto Fits = [&](std::size_t From, std::size_t To) { return WidthOf(Glyphs.subspan(From, To - From)) <= Width; };
		std::vector<FTalkRow> Rows;
		std::size_t At = 0;
		while (true)
		{
			while (At < Glyphs.size() && IsSpaceAt(At))
			{
				++At;
			}
			if (At == Glyphs.size())
			{
				return Rows;
			}
			std::size_t Last = At;
			for (std::size_t Next = At; Next < Glyphs.size();)
			{
				std::size_t WordEnd = Next + 1;
				while (WordEnd < Glyphs.size() && !MayBreakBefore(Glyphs, WordEnd, Characters))
				{
					++WordEnd;
				}
				if (!Fits(At, WordEnd))
				{
					break;
				}
				Last = WordEnd;
				Next = WordEnd;
				while (Next < Glyphs.size() && IsSpaceAt(Next))
				{
					++Next;
				}
			}
			if (Last == At)
			{
				Last = At + 1;
				while (Last < Glyphs.size() && Fits(At, Last + 1))
				{
					++Last;
				}
				const std::string_view Following = Last < Glyphs.size() ? Characters.CharacterOf(Glyphs[Last]) : std::string_view();
				if (Last > At + 1 && !Following.empty() && Bound.find(Following) != std::string_view::npos)
				{
					--Last;
				}
			}
			Rows.push_back({static_cast<int32>(At), static_cast<int32>(Last - At)});
			At = Last;
		}
	}
}
