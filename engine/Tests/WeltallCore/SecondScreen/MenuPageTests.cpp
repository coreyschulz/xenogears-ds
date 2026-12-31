#include "Game/GameStaging.h"
#include "Game/PlayerSettings.h"
#include "Menu/MenuGameMenus.h"
#include "Menu/MenuProgram.h"
#include "Menu/MenuTouch.h"
#include "SecondScreen/PanelCanvas.h"
#include "Support/GameDiscs.h"
#include "TwoScreens.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <variant>
#include <vector>

using namespace Weltall;

// The game's menus under the fingers of a second screen, as they come through its touches, its page and the menu itself.

namespace
{
	/** A forest, where the player has the menu at once. */
	constexpr int32 ForestMap = 22;
	constexpr uint8 NormalMenu = 0;
	constexpr uint8 MemberChangeMenu = 1;
	/** The whole menu's commands, counted from the bottom. */
	constexpr uint8 StatusCommand = 6;

	/** On the second screen: the menu's orb of Options, a place in a list of settings, one with nothing there, and the button back. */
	constexpr FPanelPoint OnOptions{23.0f, 106.0f};
	constexpr FPanelPoint OnList{60.0f, 160.0f};
	constexpr FPanelPoint OnNothing{200.0f, 150.0f};
	constexpr FPanelPoint OnFourthRow{100.0f, 109.0f};
	constexpr FPanelPoint OnBack{36.0f, 258.0f};
	constexpr FPanelPoint OnMore{192.0f, 258.0f};
	/** The sign in that button's middle. */
	constexpr FPanelPoint OnPlus{200.0f, 258.0f};
	constexpr FPanelPoint OnAccept{277.0f, 258.0f};
	/** The last of the seven rows in view of a list of settings: on its first page the one that has a value and a page of its own. */
	constexpr FPanelPoint OnSeventhRow{100.0f, 157.0f};
	/** The menu's orb of Status, the buttons to the members before and after, and the one the whole menu has to put the party in order. */
	constexpr FPanelPoint OnStatus{20.0f, 123.0f};
	constexpr FPanelPoint OnPrevious{33.0f, 12.0f};
	constexpr FPanelPoint OnNext{277.0f, 12.0f};
	constexpr FPanelPoint OnArrange{120.0f, 258.0f};
	/** The field page's command of Items. */
	constexpr FPanelPoint OnItemsCommand{111.0f, 250.0f};
	/** The menu's orb of Gear, and those of Skills and of the gears' Equip on the arcs behind Status and Gear. */
	constexpr FPanelPoint OnGear{64.0f, 188.0f};
	constexpr FPanelPoint OnSkills{50.0f, 187.0f};
	constexpr FPanelPoint OnGearEquip{50.0f, 226.0f};
	constexpr FPanelPoint OnItems{47.0f, 152.0f};

	/** A screen of the menu settles, and its buttons are lit. */
	constexpr int32 Settled = 70;

	/** The second screen's lists: the page's own, the menu's, and what the page lays over it. */
	const std::vector<FDrawPrimitive>* ListOf(const FDisplayFrame& Frame, std::size_t Layer)
	{
		const FDisplayListPart* const Part = Layer < Frame.Layers.size() ? std::get_if<FDisplayListPart>(&Frame.Layers[Layer]) : nullptr;
		return Part != nullptr ? &Part->List->Latest.Primitives : nullptr;
	}

	/** How much light the menu's own picture has, by the brightest colour it is drawn with; 0 where there is no picture. */
	int32 MenuLight(const FDisplayFrame& Frame)
	{
		constexpr int32 AsItIs = 128;
		int32 Light = 0;
		// With a menu there are three: without one the page's own is followed by nothing, or by what lies over the menu.
		if (Frame.Layers.size() == 3)
		{
			for (const FDrawPrimitive& Primitive : *ListOf(Frame, 1))
			{
				const FDrawColor& Colour = Primitive.Corners[0].Color;
				Light = std::max<int32>(Light, Primitive.Texture && !Primitive.bModulate ? AsItIs : std::max({Colour.R, Colour.G, Colour.B}));
			}
		}
		return Light;
	}

	/** The row the button at a place of the edges stands in now, which slides in from beyond the edge; none while there is none. */
	std::optional<float> ButtonRow(const FDisplayFrame& Frame, FPanelPoint At)
	{
		constexpr float Middle = static_cast<float>(FSecondScreen::Size.Height) / 2.0f;
		std::optional<float> Row;
		for (const FDrawPrimitive& Primitive : *ListOf(Frame, Frame.Layers.size() - 1))
		{
			const auto [Left, Right] = std::minmax({Primitive.Corners[0].X, Primitive.Corners[1].X, Primitive.Corners[2].X, Primitive.Corners[3].X});
			const auto [Top, Bottom] = std::minmax({Primitive.Corners[0].Y, Primitive.Corners[1].Y, Primitive.Corners[2].Y, Primitive.Corners[3].Y});
			if (Left <= At.X && Right >= At.X && (Top < Middle) == (At.Y < Middle))
			{
				Row = std::min(Row.value_or(Top), Top);
			}
		}
		return Row;
	}

	/** The tint of the word in the middle of the button there; 0 without one. */
	int32 ButtonInk(const FDisplayFrame& Frame, FPanelPoint At)
	{
		constexpr float Word = 6.0f;
		int32 Ink = 0;
		for (const FDrawPrimitive& Primitive : *ListOf(Frame, Frame.Layers.size() - 1))
		{
			const float X = (Primitive.Corners[0].X + Primitive.Corners[3].X) / 2.0f;
			const float Y = (Primitive.Corners[0].Y + Primitive.Corners[3].Y) / 2.0f;
			if (Primitive.Texture && std::abs(X - At.X) < Word && std::abs(Y - At.Y) < Word)
			{
				Ink = std::max<int32>(Ink, Primitive.Corners[0].Color.R);
			}
		}
		return Ink;
	}

	struct FMenuBelow final : Testing::FTwoScreens
	{
		explicit FMenuBelow(const FIso9660& Disc, std::optional<std::array<uint8, 3>> Party = std::nullopt) : FTwoScreens(Disc)
		{
			Walk(ForestMap);
			if (Party)
			{
				Run->Session()->Game().SetParty(*Party);
			}
			// The options screen is there where its settings can be kept.
			Run->Menus().SetSettingsKept([](const FPlayerSettings&) {});
			REQUIRE(RequestMenu(Run->Loop(), NormalMenu, 1));
			ShowUntil(5, [&] { return Run->Menus().Running() != nullptr; });
			Show(Settled);
		}

		void Tap(FPanelPoint At, int32 Frames) { FTwoScreens::Tap(At.X, At.Y, Frames); }

		void OpenOptions()
		{
			Tap(OnOptions, Settled);
			REQUIRE((Run->Menus().Running()->Snapshot().Deeds & MenuDeeds({EMenuDeed::More})) != 0);
		}

		/** A finger drawn along, held there until the menu stands still, and lifted. */
		void Draw(FPanelPoint From, float ByY)
		{
			Pull(From.X, From.Y, 0.0f, ByY, 12);
			Show(30);
			Touch(EPanelTouch::Lifted, From.X, From.Y + ByY);
			Show(20);
		}

		/** One lifted while it is quick. */
		void Flick(FPanelPoint From, float ByY)
		{
			Pull(From.X, From.Y, 0.0f, ByY, 5);
			Touch(EPanelTouch::Lifted, From.X, From.Y + ByY);
			Show(4);
		}

		/** Chooses the fourth of the rows in view and gives it its next value; the settings then, as they are written. */
		std::string StepFourthRow()
		{
			Tap(OnFourthRow, 20);
			Tap(OnMore, 20);
			return WritePlayerSettings(Run->Settings());
		}
	};
}

TEST_CASE("A finger that stops a rolling list leaves nothing behind for the next one", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FMenuBelow Still(*Disc);
	Still.OpenOptions();
	const std::string AtTop = Still.StepFourthRow();
	FMenuBelow Plain(*Disc);
	Plain.OpenOptions();
	Plain.Draw(OnList, -64.0f);
	const std::string FurtherDown = Plain.StepFourthRow();
	const std::string Unchanged = WritePlayerSettings({});
	REQUIRE(AtTop != Unchanged);
	REQUIRE(FurtherDown != Unchanged);
	REQUIRE(FurtherDown != AtTop);

	FMenuBelow Game(*Disc);
	SECTION("Stopped by the button back")
	{
		Game.OpenOptions();
		Game.Flick({OnList.X, OnList.Y + 30.0f}, -90.0f);
		Game.Tap(OnBack, Settled);
		Game.OpenOptions();
		Game.Draw(OnList, -64.0f);
		CHECK(Game.StepFourthRow() == FurtherDown);
	}
	SECTION("Rolling where there is no list, a tap is taken soon after")
	{
		Game.Flick(OnNothing, -90.0f);
		Game.Show(10);
		Game.OpenOptions();
		CHECK(Game.StepFourthRow() == AtTop);
	}
	SECTION("Taken by the system")
	{
		Game.Pull(OnNothing.X, OnNothing.Y, 0.0f, -40.0f, 6);
		Game.Touch(EPanelTouch::Cancelled, OnNothing.X, OnNothing.Y - 40.0f);
		Game.Show(4);
		Game.OpenOptions();
		Game.Draw(OnList, -64.0f);
		CHECK(Game.StepFourthRow() == FurtherDown);
	}
}

TEST_CASE("A finger that is early for the field's page is not held against the ones after it", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	/** The field page's orb of Items, where the menu has nothing. */
	constexpr FPanelPoint OnFieldsItems{110.0f, 250.0f};
	const int32 Apart = GENERATE(14, 20, 28);
	INFO("a tap each " << Apart << " frames");
	FMenuBelow Game(*Disc);
	Game.Tap(OnBack, 6);
	Game.Pressed = 0;
	// The page is there half a second later, and takes one of the next few, however soon after one another they come.
	int32 Frames = 10;
	for (; Frames < 180 && Game.Pressed == 0; Frames += Apart)
	{
		Game.Tap(OnFieldsItems, Apart - 4);
	}
	CHECK(Frames < 80 + Apart);
	Game.ShowUntil(3, [&] { return Game.Run->Menus().Running() != nullptr; });
}

TEST_CASE("Whoever taps the menu's button back once too often opens nothing in the field", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const int32 Apart = GENERATE(10, 15, 20);
	INFO("a tap each " << Apart << " frames");
	FMenuBelow Game(*Disc);
	for (int32 Frames = 0; Frames < 60; Frames += Apart)
	{
		Game.Tap(OnBack, Apart - 4);
	}
	Game.Show(120);
	CHECK(Game.Run->Menus().Running() == nullptr);
}

TEST_CASE("The buttons two screens share stay as one opens from the other, and the others come and go once", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FMenuBelow Game(*Disc);
	const std::optional<float> BackRow = ButtonRow(Game.Below, OnBack);
	REQUIRE(BackRow);
	REQUIRE(ButtonRow(Game.Below, OnArrange));
	REQUIRE_FALSE(ButtonRow(Game.Below, OnNext));
	// How often one of the buttons came or left, by the display's pictures of one change of screen.
	const auto Changes = [&Game, &BackRow](FPanelPoint At)
	{
		std::array<int32, 3> Changed{};
		std::array<bool, 3> Was{};
		const std::array<FPanelPoint, 3> Buttons{OnPrevious, OnNext, OnArrange};
		const auto See = [&](bool bCounts)
		{
			for (std::size_t Button = 0; Button < Buttons.size(); ++Button)
			{
				const bool bThere = ButtonRow(Game.Below, Buttons[Button]).has_value();
				Changed[Button] += bCounts && bThere != Was[Button] ? 1 : 0;
				Was[Button] = bThere;
			}
		};
		See(false);
		// The finger's light about a button reaches past it: seen from the moment it is lifted.
		Game.FTwoScreens::Tap(At.X, At.Y);
		for (int32 Picture = 0; Picture < 2 * Settled; ++Picture)
		{
			Game.Show();
			See(true);
			CHECK(ButtonRow(Game.Below, OnBack) == BackRow);
		}
		return Changed;
	};
	CHECK(Changes(OnStatus) == std::array<int32, 3>{1, 1, 1});
	CHECK(ButtonRow(Game.Below, OnNext));
	CHECK(Changes(OnBack) == std::array<int32, 3>{1, 1, 1});
	CHECK(ButtonRow(Game.Below, OnArrange));
}

TEST_CASE("The menu's own picture comes and goes with its page, never from one picture to the next", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	Testing::FTwoScreens Game(*Disc);
	Game.Walk(ForestMap);
	REQUIRE(MenuLight(Game.Below) == 0);
	int32 Was = 0;
	// The page takes an eighth of a second to go and longer to come: no picture changes it by more than a sixth of its light.
	const auto Watch = [&Game, &Was](int32 Pictures)
	{
		int32 Largest = 0;
		for (int32 Picture = 0; Picture < Pictures; ++Picture)
		{
			Game.Show();
			const int32 Light = MenuLight(Game.Below);
			Largest = std::max(Largest, std::abs(Light - Was));
			Was = Light;
		}
		return Largest;
	};
	Game.Tap(OnItemsCommand.X, OnItemsCommand.Y, 0);
	const int32 Coming = Watch(60);
	const int32 Whole = Was;
	REQUIRE(Whole >= 128);
	CHECK(Coming <= Whole / 6);
	Game.Tap(OnBack.X, OnBack.Y, 0);
	const int32 Going = Watch(60);
	CHECK(Was == 0);
	CHECK(Going <= Whole / 6);
	CHECK(Game.Run->Menus().Running() == nullptr);
}

TEST_CASE("A menu that puts its screen away before it is over takes the picture's light with it", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FMenuBelow Game(*Disc);
	const int32 Whole = MenuLight(Game.Below);
	REQUIRE(Whole >= 128);
	// Back at the arc: the party slides out, the arc is gone some frames before the menu is.
	Game.FTwoScreens::Tap(OnBack.X, OnBack.Y, 0);
	int32 Was = Whole;
	int32 Largest = 0;
	for (int32 Picture = 0; Picture < 2 * Settled; ++Picture)
	{
		Game.Show();
		const int32 Light = MenuLight(Game.Below);
		CHECK(Light <= Was);
		Largest = std::max(Largest, Was - Light);
		Was = Light;
	}
	CHECK(Was == 0);
	CHECK(Largest <= Whole / 6);
}

TEST_CASE("The party's change goes with the window its members stand in", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	Testing::FTwoScreens Game(*Disc);
	Game.Walk(ForestMap);
	REQUIRE(RequestMenu(Game.Run->Loop(), MemberChangeMenu, 0));
	Game.ShowUntil(5, [&] { return Game.Run->Menus().Running() != nullptr; });
	Game.Show(Settled);
	const auto HasWindow = [&Game]
	{
		return std::ranges::any_of(*ListOf(Game.Below, 1), [](const FDrawPrimitive& Primitive)
			{ return Primitive.Corners[3].X - Primitive.Corners[0].X > 150.0f && Primitive.Corners[3].Y - Primitive.Corners[0].Y > 150.0f; });
	};
	REQUIRE(MenuLight(Game.Below) > 0);
	REQUIRE(HasWindow());
	Game.Tap(OnBack.X, OnBack.Y, 0);
	int32 Pictures = 0;
	for (Game.Show(); MenuLight(Game.Below) > 0 && Pictures < Settled; Game.Show())
	{
		++Pictures;
		CHECK(HasWindow());
	}
	CHECK(Pictures > 5);
	CHECK(Pictures < Settled);
}

TEST_CASE("A button the chosen row has no use for stays in its place, dimmed, and a finger finds nothing there", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr int32 Lit = 128;
	FMenuBelow Game(*Disc);
	const auto Offered = [&Game] { return Game.Run->Menus().Running()->Snapshot().Deeds; };
	// It comes with the others, while the options are still on their way.
	Game.Tap(OnOptions, 20);
	REQUIRE(Offered() == 0);
	REQUIRE(ButtonRow(Game.Below, OnPlus));
	CHECK(ButtonRow(Game.Below, OnAccept) == ButtonRow(Game.Below, OnPlus));
	Game.Show(Settled);
	const FMenuDeeds OnValue = Offered();
	REQUIRE((OnValue & MenuDeeds({EMenuDeed::Accept})) == 0);
	const std::optional<float> Row = ButtonRow(Game.Below, OnAccept);
	REQUIRE(Row);
	CHECK(ButtonInk(Game.Below, OnBack) == Lit);
	CHECK(ButtonInk(Game.Below, OnPlus) == Lit);
	const int32 Dimmed = ButtonInk(Game.Below, OnAccept);
	CHECK(Dimmed > 0);
	CHECK(Dimmed < Lit / 2);
	// A finger does not light it, and does nothing.
	Game.Touch(EPanelTouch::Down, OnAccept.X, OnAccept.Y);
	Game.Show(6);
	CHECK(ButtonInk(Game.Below, OnAccept) == Dimmed);
	Game.Touch(EPanelTouch::Lifted, OnAccept.X, OnAccept.Y);
	Game.Show(6);
	CHECK(Offered() == OnValue);
	// On the row that has a page of its own it is lit where it stands, and opens that.
	Game.Tap(OnSeventhRow, 0);
	for (int32 Picture = 0; Picture < 20; ++Picture)
	{
		Game.Show();
		CHECK(ButtonRow(Game.Below, OnAccept) == Row);
	}
	CHECK(ButtonInk(Game.Below, OnAccept) == Lit);
	Game.Tap(OnAccept, 20);
	CHECK(Offered() == OnValue);
	CHECK(ButtonInk(Game.Below, OnAccept) == Dimmed);
	CHECK(ButtonRow(Game.Below, OnAccept) == Row);
}

TEST_CASE("A finger drawn along the menu's commands opens the one it is lifted from", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FMenuBelow Game(*Disc);
	FGameState& Carried = Game.Run->Session()->Game();
	for (std::size_t Slot = 0; Slot < 40; ++Slot)
	{
		Carried.InventoryItems(0)[Slot] = static_cast<uint8>(60 + Slot);
		Carried.InventoryCounts(0)[Slot] = static_cast<uint8>(1 + Slot);
	}
	const auto Offers = [&Game](EMenuDeed Deed) { return (Game.Run->Menus().Running()->Snapshot().Deeds & MenuDeeds({Deed})) != 0; };
	// How many there are of each thing in view.
	const auto Counts = [&Game]
	{
		std::vector<std::array<int32, 4>> Digits;
		for (const FMenuPrimitive& Primitive : Game.Run->Menus().Running()->Snapshot().Primitives)
		{
			const FMenuCorner& At = Primitive.Corners[0];
			if (Primitive.IsPolygon() && At.X > 125 && At.X < 155)
			{
				Digits.push_back({At.X, At.Y, At.U, At.V});
			}
		}
		std::ranges::sort(Digits);
		return Digits;
	};
	// From where the list will be to the arc's foot, and up again fast enough for a list under it to roll on.
	constexpr FPanelPoint Foot{70.0f, 230.0f};
	constexpr int32 Slowly = 12;
	constexpr int32 Frames = 4;
	Game.Pull(OnItems.X, OnItems.Y, Foot.X - OnItems.X, Foot.Y - OnItems.Y, Slowly);
	for (int32 Frame = 1; Frame <= Frames; ++Frame)
	{
		const float Share = static_cast<float>(Frame) / static_cast<float>(Frames);
		Game.Touch(EPanelTouch::Moved, std::lerp(Foot.X, OnItems.X, Share), std::lerp(Foot.Y, OnItems.Y, Share));
		Game.Show();
	}
	REQUIRE(Offers(EMenuDeed::Arrange));
	SECTION("With the list as it opens for a tap")
	{
		Game.Touch(EPanelTouch::Lifted, OnItems.X, OnItems.Y);
		Game.Show(Settled);
		REQUIRE(Offers(EMenuDeed::Sort));
		const auto Drawn = Counts();
		REQUIRE(Drawn.size() >= 8);
		Game.Tap(OnBack, Settled);
		REQUIRE(Offers(EMenuDeed::Arrange));
		Game.Tap(OnItems, Settled);
		REQUIRE(Offers(EMenuDeed::Sort));
		CHECK(Counts() == Drawn);
	}
	SECTION("None of them, lifted elsewhere")
	{
		Game.Touch(EPanelTouch::Moved, OnNothing.X, OnNothing.Y);
		Game.Show();
		Game.Touch(EPanelTouch::Lifted, OnNothing.X, OnNothing.Y);
		Game.Show(Settled);
		CHECK(Offers(EMenuDeed::Arrange));
	}
	SECTION("None of them, taken by the system")
	{
		Game.Touch(EPanelTouch::Cancelled, OnItems.X, OnItems.Y);
		Game.Show(Settled);
		CHECK(Offers(EMenuDeed::Arrange));
	}
}

TEST_CASE("What the menus draw at their left edge stays whole on the second screen", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// The member with the longest name is the first.
	FMenuBelow Game(*Disc, std::array<uint8, 3>{6, 0, 2});
	// How far left the pictures, faces and letters of the upper half reach; the windows' glow, which may go out at the edge, blends.
	const auto Reach = [&Game]
	{
		float Left = 1000.0f;
		for (const FDrawPrimitive& Primitive : *ListOf(Game.Below, 1))
		{
			if (Primitive.Texture && Primitive.Blend == EDrawBlend::Opaque)
			{
				Left = std::min({Left, Primitive.Corners[0].X, Primitive.Corners[1].X, Primitive.Corners[2].X, Primitive.Corners[3].X});
			}
		}
		return Left;
	};
	SECTION("The name beside the Deathblows")
	{
		Game.Tap(OnStatus, Settled);
		Game.Tap(OnSkills, Settled);
		CHECK(Reach() >= 0.0f);
		CHECK(Reach() < 4.0f);
	}
	SECTION("The face on a gear's sheet, and the gear's name where it is equipped")
	{
		Game.Tap(OnGear, Settled);
		CHECK(Reach() >= 0.0f);
		CHECK(Reach() < 4.0f);
		Game.Tap(OnGearEquip, Settled);
		CHECK(Reach() >= 0.0f);
		CHECK(Reach() < 4.0f);
	}
}

TEST_CASE("The menus' marks of L1 and R1 stand on the page's buttons and not beside them", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const auto IsMark = [](const FMenuPrimitive& Primitive) { return Primitive.Part == EMenuPart::TurnMarks; };
	// Whether a display's list has a mark's picture with its first corner in Rect; a mirrored one's texels begin one further there.
	const auto Shows = [](const std::vector<FDrawPrimitive>& Drawn, const FMenuPrimitive& Mark, const FPanelRect& Rect)
	{
		return std::ranges::any_of(Drawn, [&](const FDrawPrimitive& Primitive)
			{
				const FDrawVertex& At = Primitive.Corners[0];
				const float Further = At.U - static_cast<float>(Mark.Corners[0].U);
				return Primitive.Texture && (Further == 0.0f || Further == 1.0f) && At.V == static_cast<float>(Mark.Corners[0].V) && Rect.Contains(At.X, At.Y);
			});
	};
	const auto PlaceOf = [](const FMenuPrimitive& Mark, float ByX, float ByY)
	{
		return FPanelRect{static_cast<float>(Mark.Corners[0].X) + ByX - 1.0f, static_cast<float>(Mark.Corners[0].Y) + ByY - 1.0f, 3.0f, 3.0f};
	};

	FMenuBelow Game(*Disc);
	Game.Tap(OnStatus, Settled);
	const FMenuFrame& Frame = Game.Run->Menus().Running()->Snapshot();
	// An arrow and a box each.
	REQUIRE(std::ranges::count_if(Frame.Primitives, IsMark) == 4);
	std::vector<FMenuPrimitive> Marks;
	std::ranges::copy_if(Frame.Primitives, std::back_inserter(Marks), IsMark);
	for (const FMenuPrimitive& Mark : Marks)
	{
		CHECK_FALSE(Shows(*ListOf(Game.Below, 1), Mark, PlaceOf(Mark, -4.0f, 23.0f)));
		// The box of each is on the button to its side.
		if (Mark.ButtonRole != 0)
		{
			const float X = Mark.Corners[0].X < 160 ? OnPrevious.X : OnNext.X;
			CHECK(Shows(*ListOf(Game.Below, 2), Mark, {X - 30.0f, 0.0f, 60.0f, 24.0f}));
		}
	}

	// On one display they are where the game has them.
	Testing::FTwoScreens Alone(*Disc, {}, false);
	Alone.Walk(ForestMap);
	Alone.Run->Session()->Game().MenuLastCommand = StatusCommand;
	REQUIRE(RequestMenu(Alone.Run->Loop(), NormalMenu, 0));
	Alone.ShowUntil(5, [&] { return Alone.Run->Menus().Running() != nullptr; });
	Alone.Show(2 * Settled);
	Alone.Show(3, {FPadState::Bit(EPadButton::Cross)});
	Alone.Show(2 * Settled);
	for (const FMenuPrimitive& Mark : Marks)
	{
		CHECK(Shows(*ListOf(Alone.First, Alone.First.Layers.size() - 1), Mark, PlaceOf(Mark, 0.0f, 0.0f)));
	}
}
