#include "SecondScreen/TalkText.h"
#include "Support/GameDiscs.h"
#include "Support/GameText.h"
#include "Support/TalkMap.h"
#include "Text/MesCharacters.h"
#include "Text/MessageLog.h"

#include <catch_amalgamated.hpp>

#include <string>
#include <string_view>
#include <vector>

using namespace Weltall;
using Weltall::Testing::PlainGlyphs;
using Weltall::Testing::PlainWords;

namespace
{
	using FLines = std::vector<std::string>;

	FLoggedMessage Logged(const FLines& Lines)
	{
		FLoggedMessage Message;
		for (const std::string& Line : Lines)
		{
			std::vector<FMesPlacedGlyph>& Glyphs = Message.Lines.emplace_back();
			for (const FMesCode Code : PlainGlyphs(Line))
			{
				Glyphs.push_back({.Code = Code});
			}
		}
		return Message;
	}

	FTalkText Set(const FLoggedMessage& Message, const FTalkShape& Shape = {}, const FLines& Names = {})
	{
		return FTalkText::Of(Message, Shape, FMesCharacters::Font(), Names);
	}

	std::string SpeakerOf(const FLines& Lines, const FLines& Names = {})
	{
		return PlainWords(Set(Logged(Lines), {}, Names).Speaker);
	}

	FLines ParagraphsOf(const FTalkText& Text)
	{
		FLines Paragraphs;
		for (const FTalkText::FParagraph& Paragraph : Text.Paragraphs)
		{
			Paragraphs.push_back(PlainWords(Paragraph.Glyphs));
		}
		return Paragraphs;
	}

	FLines ParagraphsOf(const FLines& Lines, const FTalkShape& Shape = {})
	{
		return ParagraphsOf(Set(Logged(Lines), Shape));
	}

	/** Words broken into rows of so many glyphs, each as wide as any other. */
	FLines Broken(std::string_view Words, int32 Width)
	{
		const std::vector<FMesCode> Glyphs = PlainGlyphs(Words);
		FLines Rows;
		for (const FTalkRow Row : BreakTalk(Glyphs, FMesCharacters::Font(), static_cast<float>(Width), [](std::span<const FMesCode> Run) { return static_cast<float>(Run.size()); }))
		{
			Rows.push_back(PlainWords(std::span(Glyphs).subspan(static_cast<std::size_t>(Row.First), static_cast<std::size_t>(Row.Count))));
		}
		return Rows;
	}
}

TEST_CASE("A message's first line is its speaker where what follows is speech", "[SecondScreen]")
{
	CHECK(SpeakerOf({"Keeper", "\"Mind the third step.\""}) == "Keeper");
	CHECK(SpeakerOf({"  Keeper ", "\"Mind the third step.\""}) == "Keeper");
	CHECK(SpeakerOf({"Keeper", "(Nobody mends it...)"}) == "Keeper");
	CHECK(ParagraphsOf({"Keeper", "\"Mind the third step.\""}) == FLines{"\"Mind the third step.\""});

	CHECK(SpeakerOf({"Mind the step", "as you go up."}).empty());
	CHECK(SpeakerOf({"\"Mind the step.\"", "\"It creaks.\""}).empty());
	CHECK(SpeakerOf({"Mind the step."}).empty());
	CHECK(SpeakerOf({"The keeper of the old north gate", "\"Halt!\""}).empty());
	// What stands in brackets under a heading or a cry is no thought of theirs.
	CHECK(SpeakerOf({"    NOTICE", "(Mind the step.)"}).empty());
	CHECK(SpeakerOf({"Baa!", "(It is hungry.)"}).empty());
	CHECK(ParagraphsOf({"Mind the step", "as you go up."}) == FLines{"Mind the step as you go up."});
}

TEST_CASE("Nobody is called what comes before somebody else's words", "[SecondScreen]")
{
	CHECK(SpeakerOf({"The miller always says,", "\"Mind the step.\""}).empty());
	CHECK(SpeakerOf({"Ah, Keeper.", "\"Halt!\""}).empty());
	CHECK(SpeakerOf({"Keeper!", "\"Halt!\""}).empty());
	CHECK(ParagraphsOf({"The miller always says,", "\"Mind the step.\""}) == FLines{"The miller always says, \"Mind the step.\""});
	CHECK(SpeakerOf({"Keeper's apprentice?", "\"Halt!\""}) == "Keeper's apprentice?");
	CHECK(SpeakerOf({"Scratched into the step.", "\"It creaks.\""}) == "Scratched into the step.");
}

TEST_CASE("Beside a face a name on a line by itself is the speaker's, though no quotes follow it", "[SecondScreen]")
{
	FTalkShape Face;
	Face.bFace = true;
	const auto Speaker = [&](const FLines& Lines, const FTalkShape& Shape) { return PlainWords(Set(Logged(Lines), Shape).Speaker); };
	CHECK(Speaker({"Keeper", "Come on, come on!"}, Face) == "Keeper");
	CHECK(Speaker({"Old Keeper", "Allow me to show you"}, Face) == "Old Keeper");
	CHECK(Speaker({"Keeper", "Come on, come on!"}, {}).empty());
	// Most windows with a face have no such line.
	CHECK(Speaker({"Faster than you", "went up"}, Face).empty());
	CHECK(Speaker({"The mending of the", "Third step"}, Face).empty());
	CHECK(Speaker({"Everybody In Oldport Mends", "The Steps Again"}, Face).empty());
	CHECK(Speaker({"Halt.", "Mind the step."}, Face).empty());
	CHECK(Speaker({"Oldport", "Steps"}, Face).empty());
}

TEST_CASE("Codes, prices and the rows of a table stand for themselves", "[SecondScreen]")
{
	CHECK(ParagraphsOf({"First gate", "toll-box code", "'2718'", "Second gate", "toll-box code", "'3141'"}) == FLines{"First gate toll-box code '2718'", "Second gate toll-box code '3141'"});
	CHECK(ParagraphsOf({"2・3=6", "4・2=8", "3・3=9"}) == FLines{"2・3=6", "4・2=8", "3・3=9"});
	CHECK(ParagraphsOf({"Total toll: 12G", "Mind the broken steps now!"}) == FLines{"Total toll: 12G", "Mind the broken steps now!"});
	// A data sheet's rows have a figure and its unit, and may fill their lines.
	CHECK(ParagraphsOf({"The old ferry.", "Length 16.3 ells", "Greatest load 17.8 stones", "With its ropes 22.7 stones", "when they are wet."})
		== FLines{"The old ferry.", "Length 16.3 ells", "Greatest load 17.8 stones", "With its ropes 22.7 stones when they are wet."});
	CHECK(ParagraphsOf({"...That makes 5 loaded", "Ferries and 10 oars."}) == FLines{"...That makes 5 loaded Ferries and 10 oars."});
	// Figures within a sentence do not end it, and neither does a quoted word before the pronoun.
	CHECK(ParagraphsOf({"See the 214th", "Ferrywoman leave!"}) == FLines{"See the 214th Ferrywoman leave!"});
	CHECK(ParagraphsOf({"We must mend 2 steps,", "I'm sure of that."}) == FLines{"We must mend 2 steps, I'm sure of that."});
	CHECK(ParagraphsOf({"There was 'another step'", "I wanted you to mend."}) == FLines{"There was 'another step' I wanted you to mend."});
	CHECK(ParagraphsOf({"All 9", "steps creak."}) == FLines{"All 9 steps creak."});
}

TEST_CASE("A name that is known is the speaker's whatever follows it", "[SecondScreen]")
{
	const FLines Names = {"", "Miller", "Ferrywoman"};
	const FTalkText Text = Set(Logged({"Ferrywoman", "Which bank?"}), {}, Names);
	CHECK(PlainWords(Text.Speaker) == "Ferrywoman");
	CHECK(Text.KnownName == 2);
	CHECK(ParagraphsOf(Text) == FLines{"Which bank?"});
	CHECK(Set(Logged({"Keeper", "\"Halt!\""}), {}, Names).KnownName == -1);
	// A character without a name yet has an empty one, which no empty line is.
	CHECK(SpeakerOf({"", "Which bank?"}, Names).empty());
	// Somebody's name alone in a window is what the window says.
	CHECK(ParagraphsOf(Set(Logged({"Miller"}), {}, Names)) == FLines{"Miller"});
}

TEST_CASE("The lines of a sentence flow together", "[SecondScreen]")
{
	CHECK(ParagraphsOf({"Keeper", "\"Mind the third step, it", "creaks whenever somebody", "goes up.\""}) == FLines{"\"Mind the third step, it creaks whenever somebody goes up.\""});
	CHECK(ParagraphsOf({"The road to", "Oldport is closed."}) == FLines{"The road to Oldport is closed."});
	// A sentence that ends where the line was full anyway.
	CHECK(ParagraphsOf({"Nobody has mended it yet.", "Everybody only climbs on."}) == FLines{"Nobody has mended it yet. Everybody only climbs on."});
	// A word broken at its hyphen, and a dash between two words.
	CHECK(ParagraphsOf({"It is a well-", "known step."}) == FLines{"It is a well-known step."});
	CHECK(ParagraphsOf({"It creaks -", "all day long."}) == FLines{"It creaks - all day long."});
	// A space too many goes from a text that flows, not from a line that may be a table's.
	CHECK(ParagraphsOf({"It  creaks whenever", "somebody goes   up."}) == FLines{"It creaks whenever somebody goes up."});
	CHECK(ParagraphsOf({"Bread    20", "", "Butter  150"}) == FLines{"Bread    20", "Butter  150"});
}

TEST_CASE("A line its author ended on purpose ends a paragraph", "[SecondScreen]")
{
	CHECK(ParagraphsOf({"It creaks.", "Nobody mends it."}) == FLines{"It creaks.", "Nobody mends it."});
	CHECK(ParagraphsOf({"It creaks", "", "all day long."}) == FLines{"It creaks", "all day long."});
	CHECK(ParagraphsOf({"We have", "  Bread", "  Butter"}) == FLines{"We have", "Bread", "Butter"});
	// Verse, and what stands below a heading, begin with a capital where no name does. After a full line's end a sentence flows on with one.
	CHECK(ParagraphsOf({"Or perhaps they creak,", "At the same time, for", "Oldport and for me."}) == FLines{"Or perhaps they creak,", "At the same time, for Oldport and for me."});
	CHECK(ParagraphsOf({"-Mind the step-", "The third one creaks."}) == FLines{"-Mind the step-", "The third one creaks."});
	CHECK(ParagraphsOf({"The road leads to Ward", "A and to Oldport's", "No.1 ferry."}) == FLines{"The road leads to Ward A and to Oldport's No.1 ferry."});
	CHECK(ParagraphsOf({"Nobody has mended it yet.", "The others only climb on."}) == FLines{"Nobody has mended it yet. The others only climb on."});
	// The points of a list, and one that goes on in the next line.
	CHECK(ParagraphsOf({"・Bread", "・Butter for a", " whole week"}) == FLines{"・Bread", "・Butter for a whole week"});
	CHECK(ParagraphsOf({"In the larder", "＞＞Nine loaves"}) == FLines{"In the larder", "＞＞Nine loaves"});
	CHECK(ParagraphsOf({"", ""}).empty());
	CHECK(ParagraphsOf(FLines{}).empty());

	// A page that ends a sentence does so on purpose, one in the middle of it does not.
	FTalkShape Paged;
	Paged.Pages = {1};
	CHECK(ParagraphsOf({"Nobody has mended it yet.", "Everybody only climbs on."}, Paged) == FLines{"Nobody has mended it yet.", "Everybody only climbs on."});
	CHECK(ParagraphsOf({"Nobody has mended", "Oldport's steps."}, Paged) == FLines{"Nobody has mended Oldport's steps."});
}

TEST_CASE("A message set in stanzas keeps the lines of its verse", "[SecondScreen]")
{
	// Nothing ends these lines but their author, who begins each of them with a capital.
	const FLines Poem{"Nine steps to Oldport,", "Mended by nobody...", "", "Creaking all day long,", "Climbed all day long...", "", "And the sea, which has", "never asked for them."};
	const FLines Kept{"Nine steps to Oldport,", "Mended by nobody...", "Creaking all day long,", "Climbed all day long...", "And the sea, which has never asked for them."};
	CHECK(ParagraphsOf(Poem) == Kept);
	// Without an empty line, or with one only where a page ends, it is prose.
	CHECK(ParagraphsOf({"Nine steps to Oldport,", "Mended by nobody..."}) == FLines{"Nine steps to Oldport, Mended by nobody..."});
	FTalkShape Paged;
	Paged.Pages = {3};
	CHECK(ParagraphsOf({"Nine steps to Oldport,", "Mended by nobody...", "", "They creak."}, Paged) == FLines{"Nine steps to Oldport, Mended by nobody...", "They creak."});
	// Whoever speaks tells it as prose, with a pause in it.
	CHECK(ParagraphsOf({"Ferryman", "\"Nine steps to Oldport,", "Mended by nobody...", "", "They creak.\""}) == FLines{"\"Nine steps to Oldport, Mended by nobody...", "They creak.\""});
}

TEST_CASE("The Japanese script's lines stay as they are, and none begins with a mark of the letter before it", "[SecondScreen]")
{
	const FMesCharacters& Characters = FMesCharacters::Japanese();
	const auto Coded = [&Characters](std::string_view Words)
	{
		std::vector<FMesCode> Glyphs;
		while (!Words.empty())
		{
			const auto Code = Characters.CodeAt(Words);
			REQUIRE(Code);
			Glyphs.push_back(Code->Code);
			Words.remove_prefix(Code->Bytes);
		}
		return Glyphs;
	};
	const auto Written = [&Characters](std::span<const FMesCode> Glyphs)
	{
		std::string Words;
		for (const FMesCode Code : Glyphs)
		{
			Words += Characters.CharacterOf(Code);
		}
		return Words;
	};
	FLoggedMessage Message;
	for (const std::string_view Line : {"わたしもり", "「はしは　こわれた", "ふねで　わたれ」"})
	{
		std::vector<FMesPlacedGlyph>& Glyphs = Message.Lines.emplace_back();
		for (const FMesCode Code : Coded(Line))
		{
			Glyphs.push_back({.Code = Code});
		}
	}
	const FTalkText Text = FTalkText::Of(Message, {}, Characters, {});
	CHECK(Written(Text.Speaker) == "わたしもり");
	REQUIRE(Text.Paragraphs.size() == 2);
	CHECK(Written(Text.Paragraphs[0].Glyphs) == "「はしは　こわれた");
	CHECK(Written(Text.Paragraphs[1].Glyphs) == "ふねで　わたれ」");

	const std::vector<FMesCode> Words = Coded("ふねでわたった。");
	const std::vector<FTalkRow> Rows = BreakTalk(Words, Characters, 5.0f, [](std::span<const FMesCode> Run) { return static_cast<float>(Run.size()); });
	REQUIRE(Rows.size() == 2);
	CHECK(Written(std::span(Words).first(static_cast<std::size_t>(Rows[0].Count))) == "ふねでわ");
	CHECK(Written(std::span(Words).subspan(static_cast<std::size_t>(Rows[1].First))) == "たった。");
}

TEST_CASE("A question's answers are left out until one of them is given", "[SecondScreen]")
{
	FTalkShape Asks;
	Asks.FirstAnswer = 2;
	Asks.Answers = 2;
	FLoggedMessage Message = Logged({"Ferrywoman", "\"Which bank?\"", "    The near one", "    The far one", "Mind the step."});
	FTalkText Text = Set(Message, Asks);
	CHECK(PlainWords(Text.Speaker) == "Ferrywoman");
	CHECK(ParagraphsOf(Text) == FLines{"\"Which bank?\"", "Mind the step."});

	Message.Chosen = 3;
	Text = Set(Message, Asks);
	REQUIRE(ParagraphsOf(Text) == FLines{"\"Which bank?\"", "The far one", "Mind the step."});
	CHECK_FALSE(Text.Paragraphs[0].bChosen);
	CHECK(Text.Paragraphs[1].bChosen);
	CHECK_FALSE(Text.Paragraphs[2].bChosen);

	// An answer is nobody's name.
	FTalkShape FirstLine;
	FirstLine.Answers = 2;
	CHECK(Set(Logged({"Miller", "\"Nobody\""}), FirstLine, {"Miller"}).Speaker.empty());
	CHECK(Set(Logged({"Miller", "\"Nobody\""}), FirstLine, {"Miller"}).Paragraphs.empty());
}

TEST_CASE("Rows are broken between words, none wider than there is room", "[SecondScreen]")
{
	CHECK(Broken("the old stone bridge", 9) == FLines{"the old", "stone", "bridge"});
	CHECK(Broken("the old stone bridge", 12) == FLines{"the old", "stone bridge"});
	CHECK(Broken("one two", 7) == FLines{"one two"});
	CHECK(Broken("  one   two  ", 6) == FLines{"one", "two"});
	CHECK(Broken("", 7).empty());
	CHECK(Broken("   ", 7).empty());
	// After a pause, whose dots stay with the word before them, and after a hyphen between two words.
	CHECK(Broken("wait...what now", 10) == FLines{"wait...", "what now"});
	CHECK(Broken("wait...!? now", 9) == FLines{"wait...!?", "now"});
	CHECK(Broken("a weather-beaten door", 12) == FLines{"a weather-", "beaten door"});
	// Someone who stammers says one word.
	CHECK(Broken("so N-nobody knows", 9) == FLines{"so", "N-nobody", "knows"});
}

TEST_CASE("A word wider than a row is broken inside, and no row begins with a mark", "[SecondScreen]")
{
	CHECK(Broken("incomprehensible", 6) == FLines{"incomp", "rehens", "ible"});
	CHECK(Broken("so incomprehensible", 6) == FLines{"so", "incomp", "rehens", "ible"});
	CHECK(Broken("abcdef, g", 6) == FLines{"abcde", "f, g"});
	// A row takes a glyph even where not one has room.
	CHECK(Broken("ab", 0) == FLines{"a", "b"});
}

TEST_CASE("Every glyph of a text but its spaces stands on one row, whatever the width", "[SecondScreen]")
{
	const std::string Words = "Nobody...has mended the weather-beaten third step,, and so it creaks (a little) whenever somebody goes up!? N-never mind.";
	const auto Bare = [](std::string_view Text) {
		std::string Kept;
		for (const char Character : Text)
		{
			Kept += Character == ' ' ? "" : std::string(1, Character);
		}
		return Kept;
	};
	for (int32 Width = 1; Width < 130; ++Width)
	{
		INFO("width " << Width);
		std::string Together;
		for (const std::string& Row : Broken(Words, Width))
		{
			CHECK(static_cast<int32>(Row.size()) <= Width);
			CHECK((Row.front() != ' ' && Row.back() != ' '));
			Together += Row;
		}
		CHECK(Bare(Together) == Bare(Words));
	}
}

TEST_CASE("Each button that a message shows or names is one glyph among its words", "[SecondScreen][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FMesResident Resident = Testing::LoadMesResident(*Disc);
	const FMesFont& Font = Resident.Font;
	const FMesCode Cross{0x00, 0x7F};
	REQUIRE(Font.FaceButton(Cross) == EPadButton::Cross);
	// '*' stands for the Cross button's glyph.
	const auto Written = [Cross](std::string_view Words)
	{
		std::vector<FMesCode> Glyphs;
		for (const char Character : Words)
		{
			Glyphs.push_back(Character == '*' ? Cross : PlainGlyphs(std::string_view(&Character, 1)).front());
		}
		return Glyphs;
	};
	// The words with '*' for every button in them, and the buttons.
	const auto Shown = [&](std::string_view Words, std::vector<EPadButton> Buttons)
	{
		const std::vector<FMesCode> Glyphs = Written(Words);
		const FTalkWords Set = FTalkWords::Of(Glyphs, Font);
		std::string Text;
		std::vector<FMesCode> Back;
		std::vector<EPadButton> Found;
		for (const FMesCode Code : Set.Glyphs)
		{
			if (Code.Lead != FTalkWords::ButtonLead)
			{
				Text += PlainWords(std::span(&Code, 1));
				Back.push_back(Code);
				continue;
			}
			REQUIRE(Code.Code < Set.Buttons.size());
			const FTalkWords::FButton& Button = Set.Buttons[Code.Code];
			Text += '*';
			Back.insert(Back.end(), Button.Written.begin(), Button.Written.end());
			Found.push_back(Button.Button);
		}
		INFO(Words);
		CHECK(Set.Buttons.size() == Buttons.size());
		CHECK(Found == Buttons);
		// With each button's own glyphs in its place they are the message's again.
		CHECK(Back == Glyphs);
		return Text;
	};

	CHECK(Shown("Hit * twice, then * and jump.", {EPadButton::Cross, EPadButton::Cross}) == "Hit * twice, then * and jump.");
	CHECK(Shown("Hold the R1 button and hit *!", {EPadButton::R1, EPadButton::Cross}) == "Hold the * button and hit *!");
	CHECK(Shown("Both the L2 and R2 buttons turn it.", {EPadButton::L2, EPadButton::R2}) == "Both the * and * buttons turn it.");
	CHECK(Shown("Start button", {EPadButton::Start}) == "* button");
	// Only a button's name is one, and the directional ones are called the same everywhere.
	CHECK(Shown("Start at once, L1 will wait.", {}) == "Start at once, L1 will wait.");
	CHECK(Shown("Use the Directional button.", {}) == "Use the Directional button.");
	CHECK(Shown("", {}).empty());

	// No row ends within a button's name.
	const FTalkWords Words = FTalkWords::Of(Written("Press the Select button"), Font);
	const std::vector<FTalkRow> Rows = BreakTalk(Words.Glyphs, FMesCharacters::Font(), 5.0f, [](std::span<const FMesCode> Run) { return static_cast<float>(Run.size()); });
	REQUIRE(Rows.size() == 4);
	CHECK(Rows[1] == FTalkRow{6, 5});
	CHECK(Words.Glyphs[static_cast<std::size_t>(Rows[1].First + Rows[1].Count) - 1].Lead == FTalkWords::ButtonLead);
}
