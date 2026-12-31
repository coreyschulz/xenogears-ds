#include "Game/GameSession.h"
#include "Game/GameStaging.h"
#include "Menu/MenuGameMenus.h"
#include "Support/GameDiscs.h"
#include "TwoScreens.h"

#include <catch_amalgamated.hpp>

#include <algorithm>

using namespace Weltall;

// The second screen's settings, changed while the game runs as the options screen changes them.

namespace
{
	/** Map 15: a forest the leader can walk in at once. */
	constexpr uint16 ForestMap = 15;
	/** Longer than the second screen stays lit for nobody, the time it takes to dim included. */
	constexpr int32 DimmedBySecond = 50;

	/** A game on two displays whose player changes settings, or leaves it alone. */
	struct FLeftAlone final : Testing::FTwoScreens
	{
		using Testing::FTwoScreens::FTwoScreens;

		/** Nobody plays until the second screen has dimmed, if it does; the game runs a frame of each second. */
		void LeaveAlone()
		{
			for (int32 Passed = 0; Passed < DimmedBySecond; ++Passed)
			{
				Second.Update(*Run, 1.0);
				Play(1);
			}
			Show(1);
		}

		/** The next frame, with one of the second screen's settings changed. */
		void ShowWith(bool FSecondScreenOptions::*Setting, bool bOn)
		{
			FPlayerSettings Settings = Run->Settings();
			Settings.SecondScreen.*Setting = bOn;
			Run->ApplySettings(Settings);
			Show(1);
		}

		bool FirstHasCompass() const
		{
			return std::any_of(First.Layers.begin(), First.Layers.end(), [](const FDisplayLayer& Layer)
			{
				const FDisplayListPart* const Part = std::get_if<FDisplayListPart>(&Layer);
				return Part != nullptr && Part->List->Compass && Part->List->Compass->Placement != ECompassPlacement::Off;
			});
		}

		/** The menu on the first screen lies over the picture it was opened on. */
		bool FirstHasMenu() const { return First.Layers.size() > 1 && std::get_if<FDisplayPicture>(&First.Layers[0]) != nullptr; }

		/** The light of everything the second screen's page draws. */
		double Light() const
		{
			double Sum = 0.0;
			for (const FDrawPrimitive& Primitive : Page())
			{
				for (const FDrawVertex& Corner : Primitive.Corners)
				{
					Sum += Corner.Color.R + Corner.Color.G + Corner.Color.B;
				}
			}
			return Sum;
		}
	};
}

TEST_CASE("The first screen leaves the compass and the menus to the second as the player has it, from one frame to the next", "[SecondScreen][Display][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FLeftAlone Game(*Disc);
	Game.Walk(ForestMap);
	// The chapter's card would stay over the picture under a menu.
	Game.ShowUntil(20, [&] { return Game.Run->Session()->ChapterCard().Level() == 0; });
	CHECK_FALSE(Game.FirstHasCompass());
	Game.ShowWith(&FSecondScreenOptions::bClearsFirst, false);
	CHECK(Game.FirstHasCompass());
	Game.ShowWith(&FSecondScreenOptions::bClearsFirst, true);
	CHECK_FALSE(Game.FirstHasCompass());

	REQUIRE(RequestMenu(Game.Run->Loop(), 0, 0));
	Game.Show(180);
	REQUIRE(Game.Run->Menus().Running() != nullptr);
	CHECK_FALSE(Game.FirstHasMenu());
	const std::size_t Layers = Game.Below.Layers.size();
	CHECK(Layers > 1);
	Game.ShowWith(&FSecondScreenOptions::bClearsFirst, false);
	CHECK(Game.FirstHasMenu());
	CHECK(Game.Below.Layers.size() == Layers);
	Game.ShowWith(&FSecondScreenOptions::bClearsFirst, true);
	CHECK_FALSE(Game.FirstHasMenu());

	// Without the second screen the first has them whatever the setting is.
	Game.Second.SetShown(false);
	Game.Show(1);
	CHECK(Game.FirstHasMenu());
	Game.Second.SetShown(true);
	Game.Show(1);
	CHECK_FALSE(Game.FirstHasMenu());
}

TEST_CASE("A texture pack's pictures are found for the second screen's pages, and none of those are exported for one", "[SecondScreen][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const bool bExports = GENERATE(false, true);
	FPlayerSettings Settings;
	Settings.bCaptureTextures = bExports;
	Testing::FTwoScreens Game(*Disc, Settings);
	Game.Walk(ForestMap);
	const FDisplayListPart* const Part = std::get_if<FDisplayListPart>(&Game.Below.Layers.front());
	REQUIRE(Part != nullptr);
	const auto& Vram = static_cast<const Testing::FFakeDisplayDevice::FVramKept&>(*Part->List->Vram);
	CHECK((Vram.ListsUsed.front() == &Part->List->Latest) == !bExports);
	// The battle's pictures are no TIMs: which they are has to be said.
	CHECK((Vram.SheetsUsed > 0) == !bExports);
}

TEST_CASE("The second screen dims once nobody has touched it or pressed a button for a while, where the player has it so", "[SecondScreen][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FLeftAlone Game(*Disc);
	REQUIRE_FALSE(Game.Run->EnterField(ForestMap));
	Game.Show(240);
	const double Lit = Game.Light();
	const auto IsLit = [&Game, Lit]() { return Game.Light() > 0.9 * Lit; };
	const auto IsDim = [&Game, Lit]() { return Game.Light() < 0.6 * Lit; };
	Game.LeaveAlone();
	CHECK(IsDim());

	// A button the field has no use for lights it, so does the stick alone, and a finger where there is nothing to touch.
	constexpr uint16 Up = FPadState::Bit(EPadButton::Up);
	for (const FPadState& Held : {FPadState{FPadState::Bit(EPadButton::L2)}, FPadState{Up, Up, FPadState::StickCentre, 0, true}})
	{
		Game.Show(4, Held);
		CHECK(IsLit());
		Game.LeaveAlone();
		CHECK(IsDim());
	}
	Game.Second.Touch(EPanelTouch::Down, 1, 0.5f, 0.02f, 1240, 1080);
	Game.Second.Touch(EPanelTouch::Lifted, 1, 0.5f, 0.02f, 1240, 1080);
	Game.Show(1);
	CHECK(IsLit());

	Game.ShowWith(&FSecondScreenOptions::bDims, false);
	Game.LeaveAlone();
	CHECK(IsLit());
	Game.ShowWith(&FSecondScreenOptions::bDims, true);
	CHECK(IsDim());

	// A menu is read there, however long that takes.
	REQUIRE(RequestMenu(Game.Run->Loop(), 0, 0));
	Game.Show(180);
	REQUIRE(Game.Run->Menus().Running() != nullptr);
	const double WithMenu = Game.Light();
	Game.LeaveAlone();
	CHECK(Game.Light() == WithMenu);
}
