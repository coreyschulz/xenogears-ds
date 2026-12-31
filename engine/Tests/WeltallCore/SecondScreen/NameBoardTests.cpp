#include "Field/EventContext.h"
#include "Field/EventMachine.h"
#include "Game/GameSession.h"
#include "Game/GameStaging.h"
#include "Input/PadState.h"
#include "Menu/MenuGameMenus.h"
#include "Menu/MenuNameEntry.h"
#include "Menu/MenuPrimitive.h"
#include "Menu/MenuProgram.h"
#include "SecondScreen/MenuPage.h"
#include "SecondScreen/NameBoard.h"
#include "SecondScreen/PanelArt.h"
#include "SecondScreen/PanelCanvas.h"
#include "SecondScreen/PanelGeometry.h"
#include "SecondScreen/PanelTouch.h"
#include "Support/GameDiscs.h"
#include "Text/MesText.h"
#include "TwoScreens.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using namespace Weltall;

// Enter Name on the second screen, as it comes through the screen's touches, the menu's page and the menu itself.
namespace
{
	/** A forest, where the player has the menu at once. */
	constexpr int32 ForestMap = 22;
	constexpr uint8 EnterNameMenu = 3;
	constexpr int32 HeroesName = 0;
	/** A hangar, whose mechanic changes the name of the gear there when the first answer is chosen. */
	constexpr int32 HangarMap = 293;
	constexpr int32 Mechanic = 22;
	constexpr int32 GearsName = 11;
	constexpr int32 MostOfGear = 10;

	/** The board's letters: twenty to a row and 14 pixels apart, 4 more after each five, and the rows 32. */
	constexpr float LetterWidth = 14.0f;
	constexpr float RowHeight = 32.0f;
	constexpr FPanelPoint OnCell(int32 Letter, int32 Row)
	{
		return {16.0f + LetterWidth * static_cast<float>(Letter) + 4.0f * static_cast<float>(Letter / 5), 91.0f + RowHeight * static_cast<float>(Row)};
	}
	/** The large letters from A on, and two rows below them the small ones; and the bar for a space. */
	constexpr FPanelPoint OnLetter(char Letter)
	{
		if (Letter == ' ')
		{
			return OnCell(12, 4);
		}
		const bool bSmall = Letter >= 'a';
		const int32 Index = Letter - (bSmall ? 'a' : 'A');
		return OnCell(Index % 20, Index / 20 + (bSmall ? 2 : 0));
	}
	constexpr FPanelPoint OnEnd{286.0f, 219.0f};
	constexpr FPanelPoint OnErase{33.0f, 258.0f};
	constexpr FPanelPoint OnDone{277.0f, 258.0f};
	/** The name's letters, each 17 pixels wide: the place before the first Letters of them. */
	constexpr FPanelPoint OnName(int32 Letters) { return {66.0f + 17.0f * static_cast<float>(Letters), 38.0f}; }

	/** The fingers' numbers. */
	constexpr int32 Thumb = 1;
	constexpr int32 OtherThumb = 2;

	struct FNameBelow final : Testing::FTwoScreens
	{
		/** The hero's name, asked for by the test, or a gear's, as the game's own script asks for it. */
		explicit FNameBelow(const FIso9660& Disc, bool bBelow = true, int32 Number = HeroesName) : FTwoScreens(Disc, {}, bBelow), Slot(Number)
		{
			if (Number == HeroesName)
			{
				Walk(ForestMap);
				REQUIRE(RequestMenu(Run->Loop(), EnterNameMenu, HeroesName));
			}
			else
			{
				Walk(HangarMap);
				REQUIRE(FEventMachine::StartScript(Context(), Mechanic, FEventMachine::TalkScript, FEventMachine::TalkPriority));
				ShowUntil(20, [&] { return Context().Messages.Windows.front().bChoice; });
				Show(30);
				Show(4, {FPadState::Bit(EPadButton::Cross)});
			}
			ShowUntil(5, [&] { return Run->Menus().Running() != nullptr; });
			Show(120);
			Old = Kept();
		}

		const FMenuNameEntry& Entry() const
		{
			REQUIRE(Run->Menus().Running() != nullptr);
			REQUIRE(Run->Menus().Running()->Snapshot().Name);
			return *Run->Menus().Running()->Snapshot().Name;
		}
		bool IsOn(char Letter) const
		{
			const auto Codes = MesCodesOfText(std::string_view(&Letter, 1));
			REQUIRE(Codes);
			const FMenuNameEntry& Now = Entry();
			return std::ranges::any_of(Now.Cells, [&](const FMenuNameCell& Cell) {
				return Cell.Column == Now.Column && Cell.Row == Now.Row && Cell.Kind == FMenuNameCell::EKind::Letter && Cell.Code == FMesCode{0, Codes->front()};
			});
		}
		std::string Seen() const
		{
			std::vector<uint8> Codes;
			for (const FMesCode Code : Entry().Name)
			{
				Codes.push_back(Code.Code);
			}
			return MesTextOfCodes(Codes);
		}
		std::string Kept() const { return MesTextOfCodes(Run->Session()->Game().Name(Slot)); }

		void Finger(EPanelTouch Kind, int32 Number, FPanelPoint At)
		{
			constexpr FScreenSize Size = FSecondScreen::Size;
			Second.Touch(Kind, static_cast<uint64>(Number), At.X / static_cast<float>(Size.Width), At.Y / static_cast<float>(Size.Height), Size.Width * 4, Size.Height * 4);
		}
		/** A finger put down and lifted, so many frames between, and one after it. */
		void Press(FPanelPoint At, int32 Frames = 3)
		{
			Finger(EPanelTouch::Down, Thumb, At);
			Show(Frames);
			Finger(EPanelTouch::Lifted, Thumb, At);
			Show();
		}
		void Type(std::string_view Letters, int32 Frames = 3)
		{
			for (const char Letter : Letters)
			{
				Press(OnLetter(Letter), Frames);
			}
			Show(2);
		}
		/** A finger that goes there from where it is, a pixel or two a frame. */
		void Slide(FPanelPoint From, FPanelPoint To, int32 Frames = 20)
		{
			for (int32 Frame = 1; Frame <= Frames; ++Frame)
			{
				const float Share = static_cast<float>(Frame) / static_cast<float>(Frames);
				Finger(EPanelTouch::Moved, Thumb, {From.X + (To.X - From.X) * Share, From.Y + (To.Y - From.Y) * Share});
				Show();
			}
		}
		/** The menu ends, and the name is the game's. */
		std::string Taken()
		{
			ShowUntil(5, [&] { return Run->Menus().Running() == nullptr; });
			return Kept();
		}

		int32 Slot = HeroesName;
		std::string Old;
	};

	/** Letters in the places the Japanese release has them: nine rows, twelve pixels to a letter, "End" in the last one, whose second block is empty. */
	FMenuNameEntry NineRows()
	{
		constexpr int32 Width = 12;
		constexpr int32 Height = 16;
		constexpr int32 LastColumn = 22;
		constexpr int32 LettersOfName = 6;
		FMenuNameEntry Entry;
		Entry.Rows = 9;
		Entry.RowHeight = Height;
		Entry.Reach = Height;
		Entry.Letters = {12, 14, 304, static_cast<int16>(Entry.Rows * Height)};
		for (int32 Row = 0; Row < Entry.Rows; ++Row)
		{
			for (int32 Column = 0; Column <= LastColumn; ++Column)
			{
				const int32 Block = Column / FMenuNameEntry::BlockColumns;
				if (Column % FMenuNameEntry::BlockColumns == FMenuNameEntry::BlockColumns - 1)
				{
					continue;
				}
				FMenuNameCell Cell{.Column = Column, .Row = Row};
				Cell.Middle = {26 + Column * Width, 22 + Row * Height};
				if (Row == Entry.Rows - 1)
				{
					Cell.Kind = Column == LastColumn ? FMenuNameCell::EKind::End : Block == 1 ? FMenuNameCell::EKind::Space : FMenuNameCell::EKind::Letter;
				}
				Entry.Cells.push_back(Cell);
			}
		}
		Entry.Name.assign(4, FMesCode{0, 1});
		Entry.Most = LettersOfName;
		Entry.Line = {72, 178, static_cast<int16>(LettersOfName * Width + 16), 22};
		for (int32 Before = 0; Before <= static_cast<int32>(Entry.Name.size()); ++Before)
		{
			Entry.Edges.push_back(80 + Before * Width);
		}
		Entry.bShown = true;
		Entry.Grown = 1.0f;
		Entry.bTyping = true;
		return Entry;
	}

	/** The board over the menu's own picture, without a disc's pictures. */
	struct FBoardOver
	{
		FBoardOver() { Frame.Name = NineRows(); }

		const FMenuNameEntry& Entry() const { return *Frame.Name; }
		void Draw()
		{
			List = {};
			FPanelCanvas Canvas(Art, List, 0.0);
			Board.Draw(Frame, Canvas, Touch);
		}
		/** A finger there on the menu's screen: where the board has it rest. */
		std::optional<FMenuPoint> Put(FMenuPoint At)
		{
			Touch.Touch(EPanelTouch::Down, Thumb, OnPage(At).X, OnPage(At).Y);
			return Board.Update(Entry(), Touch, Testing::FPlayedRun::DisplaySeconds);
		}
		/** It is lifted: what the menu is told. */
		std::optional<FMenuPoint> Lift(FMenuPoint At)
		{
			Touch.Touch(EPanelTouch::Lifted, Thumb, OnPage(At).X, OnPage(At).Y);
			for (const FPanelGesture& Gesture : Touch.Take(Testing::FPlayedRun::DisplaySeconds))
			{
				CHECK(Board.Take(Gesture, Entry()));
			}
			return Board.TakeLifted();
		}
		static FPanelPoint OnPage(FMenuPoint At)
		{
			return {static_cast<float>(At.X + FMenuPage::Placement.X) + 0.5f, static_cast<float>(At.Y + FMenuPage::Placement.Y) + 0.5f};
		}

		Testing::FFakeDisplayDevice Device;
		FPanelArt Art{Device};
		FMenuFrame Frame;
		FDrawList List;
		FPanelTouch Touch;
		FNameBoard Board;
	};
}

TEST_CASE("The second screen draws Enter Name itself, its letters as far apart as it has room", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FNameBelow Game(*Disc);
	// The page's own picture alone, without the menu's.
	CHECK(Game.Below.Layers.size() == 1);
	CHECK(static_cast<std::ptrdiff_t>(Game.Page().size()) > std::ranges::count(Game.Entry().Cells, FMenuNameCell::EKind::Letter, &FMenuNameCell::Kind));
	CHECK(Game.Seen() == Game.Old);

	// Each letter where the board has it, one name after the other.
	std::string All;
	for (const char From : {'A', 'a'})
	{
		for (char Letter = From; Letter < From + 26; ++Letter)
		{
			All += Letter;
		}
	}
	for (std::size_t At = 0; At < All.size(); At += 9)
	{
		const std::string Some = All.substr(At, 9);
		Game.Type(Some);
		CHECK(Game.Seen() == Some);
		for (std::size_t Erased = 0; Erased < Some.size(); ++Erased)
		{
			Game.Press(OnErase);
		}
		Game.Show(2);
		CHECK(Game.Seen().empty());
	}
	Game.Type("Ab c");
	CHECK(Game.Seen() == "Ab c");
	SECTION("Done")
	{
		Game.Press(OnDone);
	}
	SECTION("End")
	{
		Game.Press(OnEnd);
	}
	CHECK(Game.Taken() == "Ab c");
	CHECK(Game.Below.Layers.size() == 1);
}

TEST_CASE("A letter is typed however quick, slow or crooked the finger is", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FNameBelow Game(*Disc);
	SECTION("Down and up between two frames, and the next one right after it")
	{
		Game.Type("Quick", 0);
		CHECK(Game.Seen() == "Quick");
	}
	SECTION("Several between two frames")
	{
		for (const char Letter : std::string_view("abc"))
		{
			Game.Finger(EPanelTouch::Down, Thumb, OnLetter(Letter));
			Game.Finger(EPanelTouch::Lifted, Thumb, OnLetter(Letter));
		}
		SECTION("Alone")
		{
			Game.Show(6);
			CHECK(Game.Seen() == "abc");
		}
		SECTION("And a button right after them, which waits for them")
		{
			const FPanelPoint Button = GENERATE(OnDone, OnErase);
			Game.Finger(EPanelTouch::Down, Thumb, Button);
			Game.Finger(EPanelTouch::Lifted, Thumb, Button);
			if (Button.X == OnDone.X)
			{
				CHECK(Game.Taken() == "abc");
			}
			else
			{
				Game.Show(6);
				CHECK(Game.Seen() == "ab");
			}
		}
	}
	SECTION("Held for seconds")
	{
		Game.Finger(EPanelTouch::Down, Thumb, OnLetter('s'));
		Game.Show(300);
		CHECK(Game.Seen() == Game.Old);
		CHECK(Game.IsOn('s'));
		Game.Finger(EPanelTouch::Lifted, Thumb, OnLetter('s'));
		Game.Show(60);
		CHECK(Game.Seen() == "s");
	}
	SECTION("A millimetre and a half aside, and three below, as thumbs are")
	{
		for (const char Letter : std::string_view("Bad thumb"))
		{
			const FPanelPoint At = OnLetter(Letter);
			Game.Press({At.X + 6.0f, At.Y + 13.0f});
		}
		Game.Show(2);
		CHECK(Game.Seen() == "Bad thumb");
	}
}

TEST_CASE("A finger drawn over the letters types the one it is lifted from", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FNameBelow Game(*Disc);
	Game.Finger(EPanelTouch::Down, Thumb, OnLetter('b'));
	Game.Show(3);
	CHECK(Game.IsOn('b'));
	Game.Slide(OnLetter('b'), OnLetter('h'));
	CHECK(Game.IsOn('h'));
	CHECK(Game.Seen() == Game.Old);
	SECTION("On another letter")
	{
		Game.Finger(EPanelTouch::Lifted, Thumb, OnLetter('h'));
		Game.Show(3);
		CHECK(Game.Seen() == "h");
	}
	SECTION("Beside them all, or on a button, nothing")
	{
		const FPanelPoint Away = GENERATE(FPanelPoint{155.0f, 262.0f}, OnDone, OnErase, FPanelPoint{155.0f, 40.0f});
		Game.Slide(OnLetter('h'), Away);
		Game.Finger(EPanelTouch::Lifted, Thumb, Away);
		Game.Show(30);
		CHECK(Game.Seen() == Game.Old);
		CHECK(Game.Entry().bTyping);
		Game.Type("h");
		CHECK(Game.Seen() == "h");
	}
	SECTION("Taken by the system, nothing either")
	{
		Game.Finger(EPanelTouch::Cancelled, Thumb, OnLetter('h'));
		Game.Show(30);
		CHECK(Game.Seen() == Game.Old);
	}
}

TEST_CASE("Two thumbs type each its letters", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FNameBelow Game(*Disc);
	Game.Finger(EPanelTouch::Down, Thumb, OnLetter('a'));
	Game.Show(4);
	SECTION("One put down before the other is lifted")
	{
		Game.Finger(EPanelTouch::Down, OtherThumb, OnLetter('o'));
		Game.Show(4);
		CHECK(Game.Seen() == "a");
		CHECK(Game.IsOn('o'));
		Game.Finger(EPanelTouch::Lifted, Thumb, OnLetter('a'));
		Game.Show(4);
		CHECK(Game.Seen() == "a");
		Game.Finger(EPanelTouch::Lifted, OtherThumb, OnLetter('o'));
		Game.Show(4);
		CHECK(Game.Seen() == "ao");
	}
	SECTION("And lifted before it")
	{
		Game.Finger(EPanelTouch::Down, OtherThumb, OnLetter('o'));
		Game.Finger(EPanelTouch::Lifted, OtherThumb, OnLetter('o'));
		Game.Finger(EPanelTouch::Lifted, Thumb, OnLetter('a'));
		Game.Show(4);
		CHECK(Game.Seen() == "ao");
	}
	SECTION("The other on Done, with the letter still under the first")
	{
		Game.Finger(EPanelTouch::Down, OtherThumb, OnDone);
		Game.Show(4);
		Game.Finger(EPanelTouch::Lifted, OtherThumb, OnDone);
		CHECK(Game.Taken() == "a");
	}
}

TEST_CASE("A finger on the name puts the mark between its letters", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FNameBelow Game(*Disc);
	SECTION("Of what is typed")
	{
		Game.Type("Abde");
		Game.Press(OnName(2));
		Game.Show(2);
		CHECK(Game.Entry().Place == 2);
		CHECK(Game.Entry().bBetween);
		Game.Type("c");
		CHECK(Game.Seen() == "Abcde");
		// Drawn along, it takes the mark with it; past the name's end, to the end.
		Game.Finger(EPanelTouch::Down, Thumb, OnName(1));
		Game.Show(3);
		CHECK(Game.Entry().Place == 1);
		Game.Slide(OnName(1), OnName(4));
		CHECK(Game.Entry().Place == 4);
		Game.Slide(OnName(4), OnName(9));
		CHECK(Game.Entry().Place == 5);
		Game.Finger(EPanelTouch::Lifted, Thumb, OnName(9));
		Game.Show(3);
		Game.Press(OnErase);
		Game.Show(2);
		CHECK(Game.Seen() == "Abcd");
	}
	SECTION("Of the old one, which is changed then")
	{
		Game.Press(OnName(static_cast<int32>(Game.Old.size())));
		Game.Type("x");
		CHECK(Game.Seen() == Game.Old + "x");
		Game.Press(OnDone);
		CHECK(Game.Taken() == Game.Old + "x");
	}
}

TEST_CASE("An emptied name is not taken from the second screen", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FNameBelow Game(*Disc);
	SECTION("Emptied letter by letter")
	{
		Game.Type("Ab");
		for (int32 Erased = 0; Erased < 4; ++Erased)
		{
			Game.Press(OnErase);
		}
	}
	SECTION("Or with a finger left on Erase")
	{
		Game.Type("Abcdefghi");
		Game.Press(OnErase, 90);
	}
	Game.Show(2);
	REQUIRE(Game.Seen().empty());
	Game.Type("  ");
	Game.Press(GENERATE(OnDone, OnEnd));
	Game.Show(120);
	CHECK(Game.Seen() == Game.Old);
	Game.Press(OnDone);
	CHECK(Game.Taken() == Game.Old);
}

TEST_CASE("A gear's name is typed on the second screen for the mechanic who changes it", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FNameBelow Game(*Disc, true, GearsName);
	CHECK(Game.Entry().Most == MostOfGear);
	CHECK(Game.Seen() == Game.Old);
	Game.Type("Ten places");
	CHECK(Game.Seen() == "Ten places");
	Game.Press(OnDone);
	CHECK(Game.Taken() == "Ten places");
	// His script goes on, and with it the game.
	Game.ShowUntil(20, [&] { return Game.IsWalking(); });
}

TEST_CASE("Without a second screen Enter Name tells nothing of itself", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FNameBelow Game(*Disc, false);
	REQUIRE(Game.Run->Menus().Running() != nullptr);
	CHECK_FALSE(Game.Run->Menus().Running()->Snapshot().Name);
}

TEST_CASE("Letters that fill the menu's own screen stay on it, and a finger finds each of them", "[SecondScreen][Menu]")
{
	FBoardOver Over;
	REQUIRE_FALSE(FNameBoard::SetsOut(Over.Entry()));
	Over.Draw();
	CHECK(Over.List.Primitives.empty());

	SECTION("A little beside it too")
	{
		const FMenuPoint Beside = GENERATE(FMenuPoint{0, 0}, FMenuPoint{-5, -7}, FMenuPoint{5, 7});
		for (const FMenuNameCell& Cell : Over.Entry().Cells)
		{
			if (Cell.Kind == FMenuNameCell::EKind::Space && Beside != FMenuPoint{})
			{
				continue;
			}
			const FMenuPoint At{Cell.Middle.X + Beside.X, Cell.Middle.Y + Beside.Y};
			INFO(Cell.Column << ", " << Cell.Row);
			REQUIRE(Over.Put(At) == Cell.Middle);
			REQUIRE(Over.Lift(At) == Cell.Middle);
		}
	}
	SECTION("Its copy stands clear above the finger, on the screen")
	{
		// "End" and a space, which are drawn without the disc's letters.
		for (const FMenuNameCell& Cell : Over.Entry().Cells)
		{
			if (Cell.Kind == FMenuNameCell::EKind::Letter)
			{
				continue;
			}
			REQUIRE(Over.Put(Cell.Middle) == Cell.Middle);
			Over.Draw();
			REQUIRE_FALSE(Over.List.Primitives.empty());
			for (const FDrawPrimitive& Drawn : Over.List.Primitives)
			{
				for (const FDrawVertex& Corner : Drawn.Corners)
				{
					CHECK(Corner.X >= 0.0f);
					CHECK(Corner.X <= static_cast<float>(FSecondScreen::Size.Width));
					CHECK(Corner.Y >= 0.0f);
					CHECK(Corner.Y < FBoardOver::OnPage(Cell.Middle).Y - 8.0f);
				}
			}
			CHECK(Over.Lift(Cell.Middle) == Cell.Middle);
		}
	}
	SECTION("Beside them all there is none")
	{
		const FMenuPoint Away{160, 168};
		CHECK_FALSE(Over.Put(Away));
		CHECK_FALSE(Over.Lift(Away));
	}
	SECTION("On the name it puts the mark")
	{
		for (int32 Before = 0; Before <= 4; ++Before)
		{
			const FMenuPoint At{Over.Entry().Edges[static_cast<std::size_t>(Before)] + 3, 190};
			CHECK_FALSE(Over.Put(At));
			const std::optional<FMenuPoint> Told = Over.Lift(At);
			REQUIRE(Told);
			CHECK(Over.Entry().PlaceAt(*Told) == Before);
			CHECK_FALSE(Over.Board.HasLifted());
		}
	}
}
