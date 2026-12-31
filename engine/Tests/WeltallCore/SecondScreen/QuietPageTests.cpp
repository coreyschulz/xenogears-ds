#include "TwoScreens.h"

#include "Battle/BattleContext.h"
#include "Battle/BattleRuntime.h"
#include "Field/FieldMessages.h"
#include "Game/BattleGameProgram.h"
#include "Game/GameStaging.h"
#include "Game/KernelState.h"
#include "Menu/MenuGameMenus.h"
#include "SecondScreen/PanelCanvas.h"
#include "Support/GameDiscs.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <optional>

using namespace Weltall;

// The second screen's page while there is nothing to do below: at the title, after a game over, over a movie and as a new game begins.

namespace
{
	/** A forest with something to fight in. */
	constexpr int32 ForestMap = 22;
	/** A bit of a combatant's status: down. */
	constexpr uint16 Down = 0x8000;
	/** The title menu's first command as the menu's page shows it, where the program has no Exit. */
	constexpr FPanelPoint OnNewGame{75.0f, 188.0f};
	constexpr FPanelPoint OnMiddle{155.0f, 135.0f};

	/** Nothing is written or pictured on the page but in its middle, where the quiet page has its orb and its words. */
	bool IsQuiet(const Testing::FTwoScreens& Game)
	{
		return std::ranges::none_of(Game.Page(), [](const FDrawPrimitive& Primitive)
		{
			return Primitive.Texture && (Primitive.Corners[0].Y < 100.0f || Primitive.Corners[3].Y > 180.0f);
		});
	}

	bool IsOnTitleMap(const Testing::FTwoScreens& Game)
	{
		return Game.FieldNow() != nullptr && Game.FieldNow()->TicksField() && Game.FieldNow()->Runtime().Context().RunningMap == FKernelState::TitleMap;
	}

	/** How much text there is on the page below the orb. */
	std::ptrdiff_t LettersBelowOrb(const Testing::FTwoScreens& Game)
	{
		return std::ranges::count_if(Game.Page(), [](const FDrawPrimitive& Primitive) { return Primitive.Texture && Primitive.Corners[0].Y > 145.0f && Primitive.Corners[0].Color.R > 0; });
	}
}

TEST_CASE("A finger goes on from the game over, once the game takes its button there", "[SecondScreen][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	Testing::FTwoScreens Game(*Disc);
	Game.Walk(ForestMap);
	REQUIRE(RequestBattle(Game.Run->Loop(), 0, 0));
	Game.ShowUntil(20, [&] { return Game.Run->Loop()->Battle() != nullptr && Game.Run->Loop()->Battle()->Runtime().IsFought(); });
	FBattleContext& Battle = const_cast<FBattleContext&>(Game.Run->Loop()->Battle()->Runtime().Context());
	for (std::size_t Member = 0; Member < 3; ++Member)
	{
		Battle.Combatants[Member].Status |= Down;
	}
	Battle.End = BattleEnd::Lost;
	Game.ShowUntil(30, [&] { return IsOnTitleMap(Game); });
	Game.Show(30);
	REQUIRE_FALSE(Game.Field().Runtime().TakesButtons());
	CHECK(IsQuiet(Game));
	CHECK(LettersBelowOrb(Game) == 0);
	Game.Tap(OnMiddle.X, OnMiddle.Y, 30);
	CHECK(Game.Pressed == 0);

	Game.ShowUntil(10, [&] { return Game.Field().Runtime().TakesButtons(); });
	Game.Show(40);
	CHECK(IsQuiet(Game));
	CHECK(LettersBelowOrb(Game) > 0);
	Game.Tap(OnMiddle.X, OnMiddle.Y);
	Game.ShowUntil(3, [&] { return Game.Run->Menus().Running() != nullptr; });
}

TEST_CASE("Nothing of a new game's first map is on the second screen before somebody speaks there", "[SecondScreen][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	Testing::FTwoScreens Game(*Disc);
	REQUIRE_FALSE(Game.Run->EnterField(FKernelState::TitleMap));
	Game.ShowUntil(20, [&] { return IsOnTitleMap(Game); });
	Game.Show();
	Game.ShowUntil(20, [&] { return LettersBelowOrb(Game) > 0; });
	Game.Show(60);
	Game.Tap(OnMiddle.X, OnMiddle.Y);
	Game.ShowUntil(5, [&] { return Game.Run->Menus().Running() != nullptr; });
	Game.Show(120);
	Game.Tap(OnNewGame.X, OnNewGame.Y);
	// A finger brings up the button that skips the movie, and the next presses it.
	Game.ShowUntil(5, [&] { return Game.FieldNow() != nullptr && Game.FieldNow()->Movie() != nullptr; });
	Game.Show(120);
	Game.Tap(OnMiddle.X, 60.0f, 60);
	Game.Tap(OnMiddle.X, OnMiddle.Y);
	Game.ShowUntil(10, [&] { return Game.FieldNow() != nullptr && Game.FieldNow()->TicksField() && !IsOnTitleMap(Game); });
	int32 Quiet = 0;
	const auto HasSpoken = [&] { return Game.Context().Messages.OpenMask != 0; };
	for (; Quiet < 60 * 60 && !HasSpoken(); ++Quiet)
	{
		INFO("frame " << Quiet << " of map " << Game.Context().RunningMap);
		REQUIRE(IsQuiet(Game));
		Game.Show();
	}
	CHECK(Quiet > 60);
	REQUIRE(HasSpoken());
	Game.ShowUntil(20, [&] { return !IsQuiet(Game); });
}
