#include "Game/GameState.h"
#include "Input/PadState.h"
#include "Media/PsxExecutable.h"
#include "Menu/MenuNameEntry.h"
#include "Menu/MenuPlay.h"
#include "Support/GameDiscs.h"
#include "Support/MenuFingers.h"
#include "Support/MenuFrameDigest.h"
#include "Support/XorShift32.h"
#include "Text/MesText.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace Weltall;

// Enter Name under the fingers of a display that shows the menus. The buttons do on it what the original has them do
// (MenuNameOracleTests); what a finger types is always seen, and no name is taken of which nothing is.
namespace
{
	constexpr uint8 PersonsName = 0;
	constexpr uint8 GearsName = 11;
	constexpr int32 MostOfPerson = 9;
	constexpr int32 MostOfGear = 10;

	/** The menus' system effects. */
	using FSounds = std::vector<uint8>;
	constexpr uint8 CursorSound = 1;
	constexpr uint8 TypedSound = 2;
	constexpr uint8 CancelSound = 3;
	constexpr uint8 Buzzer = 4;

	struct FHeard final : IMenuSound
	{
		void PlaySystemEffect(uint8 Effect) override { Effects.push_back(Effect); }
		void PlayEffect(uint8) override {}
		void Pause() override {}
		void Resume() override {}
		int32 OutputMode() const override { return 1; }
		void SetOutputMode(int32) override {}

		FSounds Effects;
	};

	/** A new game's Enter Name, open and waiting for the first letter. */
	struct FNameScreen
	{
		explicit FNameScreen(const FIso9660& Disc, uint8 Number = PersonsName, bool bTouched = true)
		{
			const auto Executable = ReadBootExecutable(Disc);
			REQUIRE(Executable);
			auto Made = FMenuPlay::NewGame(Disc.Image(), *Executable, 1, {EMenuMode::EnterName, Number, false}, &Heard, nullptr, nullptr, nullptr, false, nullptr,
				bTouched ? &Fingers : nullptr);
			REQUIRE(Made);
			Play = std::move(*Made);
			Slot = Number;
			Old = Kept();
			REQUIRE(Wait(90));
			Heard.Effects.clear();
		}

		/** Frames with Held down; whether the menu goes on. */
		bool Wait(int32 Frames = 1, FPadState Held = {})
		{
			for (int32 Frame = 0; Frame < Frames; ++Frame)
			{
				const TResult<bool> Drawn = Play->Frame(Held);
				if (!Drawn)
				{
					FAIL(Drawn.Error().Message);
				}
				if (!*Drawn)
				{
					return false;
				}
			}
			return true;
		}
		/** A button pressed and let go of. */
		bool Press(EPadButton Button) { return Wait(2, {FPadState::Bit(Button)}) && Wait(4); }

		const FMenuNameEntry& Entry() const
		{
			REQUIRE(Play->Menu().Snapshot().Name);
			return *Play->Menu().Snapshot().Name;
		}
		/** The cell that types a letter, or the first that types a space. */
		const FMenuNameCell& CellOf(char Letter) const
		{
			const auto Codes = MesCodesOfText(std::string_view(&Letter, 1));
			REQUIRE(Codes);
			const auto Cell = std::ranges::find_if(Entry().Cells, [&](const FMenuNameCell& Each) {
				return Letter == ' ' ? Each.Kind == FMenuNameCell::EKind::Space : Each.Kind == FMenuNameCell::EKind::Letter && Each.Code == FMesCode{0, Codes->front()};
			});
			REQUIRE(Cell != Entry().Cells.end());
			return *Cell;
		}
		const FMenuNameCell& End() const
		{
			const auto Cell = std::ranges::find(Entry().Cells, FMenuNameCell::EKind::End, &FMenuNameCell::Kind);
			REQUIRE(Cell != Entry().Cells.end());
			return *Cell;
		}
		bool IsOn(const FMenuNameCell& Cell) const { return Entry().Column == Cell.Column && Entry().Row == Cell.Row; }

		/** Letters tapped one after the other, a frame each. */
		bool Type(std::string_view Letters)
		{
			bool bGoesOn = true;
			for (const char Letter : Letters)
			{
				Fingers.Tap = CellOf(Letter).Middle;
				bGoesOn = bGoesOn && Wait();
			}
			return bGoesOn && Wait();
		}
		bool Do(EMenuDeed Deed, int32 Frames = 2)
		{
			REQUIRE((Play->Menu().Snapshot().Deeds & MenuDeeds({Deed})) != 0);
			Fingers.Deed = Deed;
			return Wait(Frames);
		}
		/** A finger on the name, between its first Before letters and the others. */
		bool Mark(std::size_t Before)
		{
			REQUIRE(Before < Entry().Edges.size());
			Fingers.Tap = FMenuPoint{Entry().Edges[Before], Entry().Line.Y + 1};
			return Wait(2);
		}

		/** The name on the screen, and in the game. */
		std::string Seen() const
		{
			std::vector<uint8> Codes;
			for (const FMesCode Code : Entry().Name)
			{
				REQUIRE(Code.Lead == 0);
				Codes.push_back(Code.Code);
			}
			return MesTextOfCodes(Codes);
		}
		std::string Kept() const { return MesTextOfCodes(std::as_const(*Play).Game().Name(Slot)); }

		/** The screen closes, and with it the menu. */
		void Closes() { REQUIRE_FALSE(Wait(200)); }

		FSounds TakeHeard() { return std::exchange(Heard.Effects, {}); }

		Testing::FMenuFingers Fingers;
		FHeard Heard;
		std::unique_ptr<FMenuPlay> Play;
		int32 Slot = 0;
		/** The name as the screen opened. */
		std::string Old;
	};
}

TEST_CASE("Letters tapped one after the other are the name", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FNameScreen Screen(*Disc);
	CHECK(Screen.Seen() == Screen.Old);
	CHECK(Screen.IsOn(Screen.End()));
	CHECK(Screen.Entry().Most == MostOfPerson);
	CHECK(Screen.Entry().Place == 0);

	REQUIRE(Screen.Type("Q"));
	CHECK(Screen.Seen() == "Q");
	CHECK(Screen.IsOn(Screen.CellOf('Q')));
	CHECK(Screen.Entry().Place == 1);
	CHECK(Screen.TakeHeard() == FSounds{TypedSound});
	REQUIRE(Screen.Type("uo x7"));
	CHECK(Screen.Seen() == "Quo x7");
	SECTION("Done takes it")
	{
		Screen.Do(EMenuDeed::Done);
	}
	SECTION("So does End")
	{
		Screen.Fingers.Tap = Screen.End().Middle;
	}
	SECTION("And the button")
	{
		Screen.Press(EPadButton::Start);
	}
	Screen.Closes();
	CHECK(Screen.Kept() == "Quo x7");
}

TEST_CASE("A finger that rests on the letters has the menu's cursor, and types only as it lifts", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FNameScreen Screen(*Disc);
	Screen.Fingers.Rests = Screen.CellOf('b').Middle;
	REQUIRE(Screen.Wait(2));
	CHECK(Screen.IsOn(Screen.CellOf('b')));
	CHECK(Screen.TakeHeard() == FSounds{CursorSound});
	REQUIRE(Screen.Wait(200));
	CHECK(Screen.TakeHeard().empty());

	Screen.Fingers.Rests = Screen.CellOf('d').Middle;
	REQUIRE(Screen.Wait(2));
	CHECK(Screen.IsOn(Screen.CellOf('d')));
	CHECK(Screen.TakeHeard() == FSounds{CursorSound});
	CHECK(Screen.Seen() == Screen.Old);

	SECTION("Away from the letters it leaves the cursor where it was, and has typed nothing")
	{
		Screen.Fingers.Rests = FMenuPoint{160, 150};
		REQUIRE(Screen.Wait(2));
		CHECK(Screen.IsOn(Screen.CellOf('d')));
		Screen.Fingers.Rests.reset();
		REQUIRE(Screen.Wait(2));
		CHECK(Screen.Seen() == Screen.Old);
		CHECK(Screen.TakeHeard().empty());
	}
	SECTION("Lifted, it types the letter it was on")
	{
		Screen.Fingers.Tap = std::exchange(Screen.Fingers.Rests, std::nullopt);
		REQUIRE(Screen.Wait(2));
		CHECK(Screen.Seen() == "d");
		CHECK(Screen.TakeHeard() == FSounds{TypedSound});
	}
	SECTION("The buttons' directions wait for it, and go on from where it was")
	{
		REQUIRE(Screen.Press(EPadButton::Right));
		CHECK(Screen.IsOn(Screen.CellOf('d')));
		REQUIRE(Screen.Press(EPadButton::Cross));
		CHECK(Screen.Seen() == "d");
		Screen.Fingers.Rests.reset();
		REQUIRE(Screen.Press(EPadButton::Right));
		CHECK(Screen.IsOn(Screen.CellOf('e')));
		REQUIRE(Screen.Press(EPadButton::Cross));
		CHECK(Screen.Seen() == "de");
	}
	SECTION("Another's letter is typed, and the cursor stays under the one that rests")
	{
		Screen.Fingers.Tap = Screen.CellOf('z').Middle;
		REQUIRE(Screen.Wait(2));
		CHECK(Screen.Seen() == "z");
		CHECK(Screen.IsOn(Screen.CellOf('d')));
		CHECK(Screen.TakeHeard() == FSounds{TypedSound});
	}
}

TEST_CASE("Whatever fingers do on Enter Name, it is written as a line of text would be", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FNameScreen Screen(*Disc);
	/** What the name has to be: the text, and how many of its letters are before the mark. */
	struct FLine
	{
		std::string Text;
		std::size_t Mark = 0;
		/** Nothing was done to the old name yet: the first letter takes its place. */
		bool bOld = true;
	} Line{Screen.Old};
	constexpr std::string_view Letters = "ABxyz 01-?";
	Testing::FXorShift32 Random(20);
	for (int32 Step = 0; Step < 600; ++Step)
	{
		// Blanks at the end and past the mark are not seen, and go.
		const auto Trim = [&Line] {
			while (Line.Text.size() > Line.Mark && Line.Text.back() == ' ')
			{
				Line.Text.pop_back();
			}
		};
		const uint32 What = Random.Below(10);
		if (What < 6)
		{
			const char Letter = Letters[Random.Below(static_cast<uint32>(Letters.size()))];
			REQUIRE(Screen.Type(std::string_view(&Letter, 1)));
			if (std::exchange(Line.bOld, false))
			{
				Line.Text.clear();
			}
			Trim();
			if (Line.Text.size() < static_cast<std::size_t>(MostOfPerson))
			{
				Line.Text.insert(Line.Text.begin() + static_cast<std::ptrdiff_t>(Line.Mark), Letter);
				++Line.Mark;
			}
		}
		else if (What < 8)
		{
			REQUIRE(Screen.Do(EMenuDeed::Erase));
			if (std::exchange(Line.bOld, false))
			{
				Line.Text.clear();
			}
			Trim();
			Line.Mark -= Line.Mark > 0 ? 1 : 0;
			if (!Line.Text.empty())
			{
				Line.Text.erase(Line.Mark, 1);
			}
		}
		else
		{
			const std::size_t Before = Random.Below(static_cast<uint32>(Screen.Entry().Name.size() + 1));
			REQUIRE(Screen.Mark(Before));
			Trim();
			if (!Line.Text.empty())
			{
				Line.bOld = false;
				Line.Mark = std::min(Before, Line.Text.size());
			}
		}
		INFO("Step " << Step << ", " << What);
		REQUIRE(Screen.Seen() == Line.Text);
		REQUIRE(Screen.Entry().Place == static_cast<int32>(Line.Mark));
	}
}

TEST_CASE("No way by touch leaves anybody without a name", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FNameScreen Screen(*Disc);
	SECTION("Taken before anything is typed, it stays the old one")
	{
		Screen.Do(EMenuDeed::Done);
		Screen.Closes();
		CHECK(Screen.Kept() == Screen.Old);
	}
	SECTION("Taken with the mark put into it, too")
	{
		REQUIRE(Screen.Mark(1));
		Screen.Do(EMenuDeed::Done);
		Screen.Closes();
		CHECK(Screen.Kept() == Screen.Old);
	}
	SECTION("Emptied, it is not taken, but comes back to be")
	{
		const bool bBlanks = GENERATE(false, true);
		const bool bByEnd = GENERATE(false, true);
		REQUIRE(Screen.Type("Ab"));
		for (int32 Erased = 0; Erased < 3; ++Erased)
		{
			REQUIRE(Screen.Do(EMenuDeed::Erase));
		}
		CHECK(Screen.Seen().empty());
		if (bBlanks)
		{
			REQUIRE(Screen.Type("  "));
		}
		Screen.TakeHeard();
		if (bByEnd)
		{
			Screen.Fingers.Tap = Screen.End().Middle;
			REQUIRE(Screen.Wait(200));
		}
		else
		{
			REQUIRE(Screen.Do(EMenuDeed::Done, 200));
		}
		CHECK(Screen.TakeHeard() == FSounds{Buzzer});
		CHECK(Screen.Seen() == Screen.Old);
		CHECK(Screen.Entry().Place == 0);
		SECTION("As it is")
		{
			Screen.Do(EMenuDeed::Done);
			Screen.Closes();
			CHECK(Screen.Kept() == Screen.Old);
		}
		SECTION("Or for another to be typed over it")
		{
			REQUIRE(Screen.Type("Cd"));
			CHECK(Screen.Seen() == "Cd");
			Screen.Do(EMenuDeed::Done);
			Screen.Closes();
			CHECK(Screen.Kept() == "Cd");
		}
	}
	SECTION("What the buttons left unseen is not taken by a finger")
	{
		// R1 goes past letters never typed, and what is typed there is not seen.
		REQUIRE(Screen.Press(EPadButton::Up));
		REQUIRE(Screen.Press(EPadButton::R1));
		REQUIRE(Screen.Press(EPadButton::Cross));
		REQUIRE(Screen.Seen().empty());
		REQUIRE(Screen.Do(EMenuDeed::Done, 200));
		CHECK(Screen.Seen() == Screen.Old);
	}
}

TEST_CASE("After the buttons a finger types where the name ends", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FNameScreen Screen(*Disc);
	SECTION("R1 before anything is typed, and between letters")
	{
		REQUIRE(Screen.Press(EPadButton::R1));
		REQUIRE(Screen.Type("Bc"));
		CHECK(Screen.Seen() == "Bc");
		REQUIRE(Screen.Press(EPadButton::R1));
		REQUIRE(Screen.Press(EPadButton::R1));
		REQUIRE(Screen.Type("d"));
		CHECK(Screen.Seen() == "Bcd");
		REQUIRE(Screen.Press(EPadButton::R1));
		REQUIRE(Screen.Do(EMenuDeed::Erase));
		CHECK(Screen.Seen() == "Bc");
	}
	SECTION("Where L1 put the mark, over the letter that is there, as the buttons type")
	{
		REQUIRE(Screen.Type("Bcd"));
		REQUIRE(Screen.Press(EPadButton::L1));
		REQUIRE(Screen.Press(EPadButton::L1));
		CHECK_FALSE(Screen.Entry().bBetween);
		REQUIRE(Screen.Type("x"));
		CHECK(Screen.Seen() == "Bxd");
		CHECK(Screen.Entry().Place == 2);
	}
	SECTION("Where a finger put it, between them")
	{
		REQUIRE(Screen.Type("Bcd"));
		REQUIRE(Screen.Mark(1));
		CHECK(Screen.Entry().bBetween);
		CHECK(Screen.TakeHeard() == FSounds{TypedSound, TypedSound, TypedSound, CursorSound});
		REQUIRE(Screen.Type("x"));
		CHECK(Screen.Seen() == "Bxcd");
		CHECK(Screen.Entry().bBetween);
		Screen.TakeHeard();
		REQUIRE(Screen.Do(EMenuDeed::Erase));
		CHECK(Screen.Seen() == "Bcd");
		CHECK(Screen.TakeHeard() == FSounds{CancelSound});
		REQUIRE(Screen.Do(EMenuDeed::Erase));
		REQUIRE(Screen.Do(EMenuDeed::Erase));
		CHECK(Screen.Seen() == "d");
	}
	SECTION("And the buttons too, where a finger put it")
	{
		REQUIRE(Screen.Type("Bcde"));
		REQUIRE(Screen.Mark(1));
		Screen.TakeHeard();
		// Their cursor is on the letter typed last.
		REQUIRE(Screen.Press(EPadButton::Cross));
		CHECK(Screen.Seen() == "Becde");
		CHECK(Screen.Entry().bBetween);
		CHECK(Screen.TakeHeard() == FSounds{TypedSound});
		REQUIRE(Screen.Press(EPadButton::Circle));
		CHECK(Screen.Seen() == "Bcde");
		CHECK(Screen.TakeHeard() == FSounds{CancelSound});
		REQUIRE(Screen.Press(EPadButton::Circle));
		CHECK(Screen.Seen() == "cde");
		// Moved from there by L1 or R1 it is theirs again: over the letter that is there.
		REQUIRE(Screen.Press(EPadButton::R1));
		CHECK_FALSE(Screen.Entry().bBetween);
		REQUIRE(Screen.Press(EPadButton::Cross));
		CHECK(Screen.Seen() == "cee");
	}
	Screen.Do(EMenuDeed::Done);
	Screen.Closes();
	CHECK_FALSE(Screen.Kept().empty());
	CHECK(Screen.Kept() != Screen.Old);
}

TEST_CASE("A name has as many letters as the buttons type, and the next is refused", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const bool bGear = GENERATE(false, true);
	const std::string Full = bGear ? "Abcdefghij" : "Abcdefghi";
	FNameScreen Screen(*Disc, bGear ? GearsName : PersonsName);
	CHECK(Screen.Entry().Most == (bGear ? MostOfGear : MostOfPerson));
	REQUIRE(Screen.Type(Full));
	CHECK(Screen.Seen() == Full);
	Screen.TakeHeard();
	REQUIRE(Screen.Type("k"));
	CHECK(Screen.Seen() == Full);
	CHECK(Screen.TakeHeard() == FSounds{Buzzer});
	REQUIRE(Screen.Mark(3));
	REQUIRE(Screen.Type("k"));
	CHECK(Screen.Seen() == Full);
	CHECK(Screen.TakeHeard() == FSounds{CursorSound, Buzzer});
	Screen.Do(EMenuDeed::Done);
	Screen.Closes();
	CHECK(Screen.Kept() == Full);
}

TEST_CASE("Enter Name is the same with a display to touch as without one, until it is touched", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FNameScreen Alone(*Disc, PersonsName, false);
	FNameScreen Touched(*Disc);
	CHECK_FALSE(Alone.Play->Menu().Snapshot().Name);
	CHECK(Touched.Play->Menu().Snapshot().Name);
	// Letters, one past the name's end, some deleted, one over another, and the name taken.
	int32 Differing = 0;
	using enum EPadButton;
	for (const EPadButton Button : {Up, Cross, Left, Cross, R1, R1, Cross, Circle, Circle, Circle, Up, Cross, Left, Cross, L1, Cross, Down, Cross, Circle, Start})
	{
		for (int32 Frame = 0; Frame < 8; ++Frame)
		{
			const FPadState Held{Frame < 2 ? FPadState::Bit(Button) : uint16{0}};
			const bool bGoesOn = Alone.Wait(1, Held);
			REQUIRE(Touched.Wait(1, Held) == bGoesOn);
			Differing += Testing::CanonicalMenuPackets(Alone.Play->Menu().Snapshot()) != Testing::CanonicalMenuPackets(Touched.Play->Menu().Snapshot()) ? 1 : 0;
		}
	}
	CHECK(Differing == 0);
	CHECK(Alone.TakeHeard() == Touched.TakeHeard());
	Alone.Closes();
	Touched.Closes();
	CHECK(Alone.Kept() == Touched.Kept());
	CHECK(Alone.Kept() != Alone.Old);
}
