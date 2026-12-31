#include "Game/GameSession.h"
#include "Game/GameStaging.h"
#include "Game/WorldMapProgram.h"
#include "Menu/MenuGameMenus.h"
#include "SecondScreen/WorldPlaces.h"
#include "Support/GameDiscs.h"
#include "Text/MesText.h"
#include "TwoScreens.h"
#include "WorldMap/WorldMapContext.h"
#include "WorldMap/WorldMapFrame.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

using namespace Weltall;

// The second screen's page of the world map while the game runs: what it takes from the first screen, whose names it tells, and its touches.

namespace
{
	/** Map 15, from which the world map is asked for as a script would. */
	constexpr uint16 ForestMap = 15;
	/** The story of a good while into the game, with the entrance north of a town in the desert and the view south to it. */
	constexpr uint16 DesertStory = 100;
	constexpr uint16 DesertEntrance = 6;
	constexpr uint16 LookingSouth = 0x800;
	/** The dots about there: the town the entrance is north of, two places in the mountains, the second of which this era gives no name. */
	constexpr uint32 TownDot = 1u << 0;
	constexpr uint32 PathDot = 1u << 23;
	constexpr uint32 NamelessDot = 1u << 22;
	/** The places the player knows, a bit each, as the scripts' variables have them: the lower half of the bits, then the upper. */
	constexpr int32 KnownVariable = 0xFE;

	/** A game on two displays that goes out to the world map. */
	struct FTravels final : Testing::FTwoScreens
	{
		using Testing::FTwoScreens::FTwoScreens;

		const FWorldMapProgram* WorldMap() const { return Run->Loop()->WorldMap(); }

		void Enter(uint16 Story, uint16 Entrance, const std::function<void(FGameState&)>& Staged = nullptr)
		{
			REQUIRE_FALSE(Run->EnterField(ForestMap));
			Show(60);
			FGameState& State = Run->Session()->Game();
			State.SetSavedEventVariable(0, Story);
			if (Staged)
			{
				Staged(State);
			}
			REQUIRE(RequestWorldMap(Run->Loop(), State, 0x401, Entrance, LookingSouth, 1));
		}

		void EnterDesert() { Enter(DesertStory, DesertEntrance); }

		/** Until the world map is the player's, its page lit. */
		void ReachDesert() { Reach(DesertStory, DesertEntrance); }

		void Reach(uint16 Story, uint16 Entrance, const std::function<void(FGameState&)>& Staged = nullptr)
		{
			Enter(Story, Entrance, Staged);
			for (int32 Frame = 0; Frame < 600 && (WorldMap() == nullptr || !WorldMap()->Runtime().CouldOpenMenu()); ++Frame)
			{
				Show();
			}
			REQUIRE(WorldMap() != nullptr);
			Show(60);
		}

		/** The place the party stands on; -1 for none. */
		int32 Place() const { return WorldMap() != nullptr && WorldMap()->TicksMap() ? WorldMap()->Runtime().Context().Place : -1; }

		/** Holds a direction until the party stands on a place. */
		void WalkOntoAPlace(EPadButton Way)
		{
			for (int32 Frame = 0; Frame < 400 && Place() == -1; ++Frame)
			{
				Show(1, {.Buttons = FPadState::Bit(Way)});
			}
			REQUIRE(Place() != -1);
		}

		/** Whether the game leaves the world map for a field within a few seconds. */
		bool LeavesTheWorld()
		{
			for (int32 Frame = 0; Frame < 300 && WorldMap() != nullptr; ++Frame)
			{
				Show();
			}
			return WorldMap() == nullptr && Run->Loop()->Field() != nullptr;
		}

		bool FirstHasSmallMap() const
		{
			return std::any_of(First.Layers.begin(), First.Layers.end(), [](const FDisplayLayer& Layer)
			{
				const FDisplayListPart* const Part = std::get_if<FDisplayListPart>(&Layer);
				return Part != nullptr && std::ranges::any_of(Part->List->Latest.Primitives, [](const FDrawPrimitive& Primitive)
				{
					return Primitive.BlendKey >= WorldMapBlendKeys::MinimapPicture && Primitive.BlendKey < WorldMapBlendKeys::Fade;
				});
			});
		}

		/** How many primitives the page is drawn of, the player knowing the places of Known alone. */
		std::size_t DrawnKnowing(uint32 Known)
		{
			FGameState& State = Run->Session()->Game();
			State.SetSavedEventVariable(KnownVariable, static_cast<uint16>(Known));
			State.SetSavedEventVariable(KnownVariable + 1, static_cast<uint16>(Known >> 16));
			Show(4);
			return Page().size();
		}

		/** The letters of the name the disc gives a dot now. */
		std::size_t LettersOf(uint32 Dot) const
		{
			const FMesEncoding& Encoding = Run->Session()->Text().Font.Encoding();
			for (const FWorldPlace& Place : FindWorldPlaces(WorldMap()->Runtime().Scene(), WorldMap()->DrawnWith().MinimapDots, Encoding))
			{
				if (Place.IsKnown(Dot))
				{
					const std::string Name = MesTextOfCodes(Place.Name);
					return Name.size() - static_cast<std::size_t>(std::ranges::count(Name, ' '));
				}
			}
			return 0;
		}
	};
}

TEST_CASE("The world map's small map is on neither screen from its first frame on while the second has the chart, and the first's without one", "[SecondScreen][WorldMap][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTravels Game(*Disc);
	Game.EnterDesert();
	int32 Travelled = 0;
	int32 WithSmallMap = 0;
	for (int32 Frame = 0; Frame < 480; ++Frame)
	{
		Game.Show();
		if (Game.WorldMap() != nullptr)
		{
			++Travelled;
			WithSmallMap += Game.FirstHasSmallMap() ? 1 : 0;
		}
	}
	CHECK(Travelled > 240);
	CHECK(WithSmallMap == 0);

	Game.Second.SetShown(false);
	Game.Show(4);
	CHECK(Game.FirstHasSmallMap());
	Game.Second.SetShown(true);
	Game.Show(4);
	CHECK_FALSE(Game.FirstHasSmallMap());
}

TEST_CASE("The second screen's chart of the world marks and names the places the player knows, and tells nothing of the others", "[SecondScreen][WorldMap][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTravels Game(*Disc);
	Game.ReachDesert();
	const std::size_t Town = Game.LettersOf(TownDot);
	const std::size_t Path = Game.LettersOf(PathDot);
	REQUIRE(Town > 0);
	REQUIRE(Path > 0);
	REQUIRE(Game.LettersOf(NamelessDot) == 0);

	const std::size_t Nothing = Game.DrawnKnowing(0);
	const std::size_t Mark = Game.DrawnKnowing(NamelessDot) - Nothing;
	CHECK(Mark > 0);
	CHECK(Game.DrawnKnowing(TownDot) == Nothing + Mark + Town);
	CHECK(Game.DrawnKnowing(PathDot) == Nothing + Mark + Path);
	CHECK(Game.DrawnKnowing(TownDot | PathDot) == Nothing + 2 * Mark + Town + Path);
	CHECK(Game.DrawnKnowing(0) == Nothing);
}

TEST_CASE("A tap on the second screen's chart of the world shows it whole, and one on the place the party stands on enters it", "[SecondScreen][WorldMap][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTravels Game(*Disc);
	Game.ReachDesert();
	// Near by the ground is its tiles, and the whole world a picture of a few pieces.
	const std::size_t Near = Game.Page().size();
	Game.Tap(20.0f, 40.0f);
	Game.Show(120);
	const std::size_t Whole = Game.Page().size();
	CHECK(2 * Whole < Near);
	Game.Tap(20.0f, 40.0f);
	Game.Show(120);
	CHECK(Game.Page().size() > 2 * Whole);

	// South to the town.
	REQUIRE(Game.Place() == -1);
	Game.WalkOntoAPlace(EPadButton::Up);
	Game.Show(10);
	REQUIRE(Game.Place() != -1);
	Game.Tap(155.0f, 153.0f);
	CHECK(Game.LeavesTheWorld());
}

TEST_CASE("A finger that boards the ship does nothing more until the party's gears are aboard", "[SecondScreen][WorldMap][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// The ship is a few steps ahead of where the party comes out.
	constexpr uint16 ShipEntrance = 1;
	constexpr int16 ShipX = 29947;
	constexpr int16 ShipZ = 11375;
	constexpr int16 AboardStep = 2;
	FTravels Game(*Disc);
	Game.Reach(DesertStory, ShipEntrance, [](FGameState& State)
	{
		for (int32 Slot = 0; Slot < 3; ++Slot)
		{
			State.SetPartySlotInGear(Slot, 1);
		}
		State.SetWorldMapVehicle(ShipX, 0, ShipZ, 0);
		State.SetWorldMapFlags(1);
	});
	const auto Now = [&Game]() -> const FWorldMapContext& { return Game.WorldMap()->Runtime().Context(); };
	Game.Show(45, {.Buttons = FPadState::Bit(EPadButton::Up)});
	Game.Show(20);
	REQUIRE(Now().TravelMode == WorldMapTravel::Gears);
	Game.Tap(155.0f, 153.0f);
	CHECK(Game.Pressed == FPadState::Bit(EPadButton::Cross));
	Game.ShowUntil(5, [&] { return Now().Tasks[FWorldMapContext::GearSlot].Step == AboardStep; });
	REQUIRE(Now().TravelMode == WorldMapTravel::Gears);
	Game.Show(12);
	Game.Pressed = 0;
	// The same button, and a command of the menu.
	Game.Tap(155.0f, 153.0f, 12);
	Game.Tap(21.0f, 250.0f, 12);
	CHECK(Game.Pressed == 0);
	CHECK_FALSE(Game.Run->Menus().HasWish());
	CHECK(Now().TravelMode == WorldMapTravel::Gears);
	Game.ShowUntil(5, [&] { return Now().TravelMode == WorldMapTravel::SandShip; });
}

TEST_CASE("The second screen offers to enter a place whenever the confirm button does it", "[SecondScreen][WorldMap][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTravels Game(*Disc);

	SECTION("while the picture is still coming up")
	{
		Game.EnterDesert();
		Game.WalkOntoAPlace(EPadButton::Up);
		REQUIRE(Game.WorldMap()->Runtime().Context().Fading != 0);
		Game.Tap(155.0f, 153.0f);
		CHECK(Game.LeavesTheWorld());
	}

	SECTION("but not while the message log has the buttons")
	{
		Game.ReachDesert();
		Game.WalkOntoAPlace(EPadButton::Up);
		Game.Show(10);
		Game.Run->PressPortKey(EControlAction::MessageLog);
		Game.Show(10);
		REQUIRE(Game.Run->HoldsGame());
		Game.Tap(155.0f, 153.0f);
		Game.Show(30);
		// It neither closes the log nor enters.
		CHECK(Game.Run->HoldsGame());
		CHECK(Game.Place() != -1);
	}

	SECTION("and in the south of the whole world at the top of the chart, where it does not cover the party")
	{
		constexpr uint16 SouthernStory = 200;
		constexpr uint16 SouthernEntrance = 15;
		Game.Reach(SouthernStory, SouthernEntrance);
		Game.Tap(20.0f, 40.0f);
		Game.Show(120);
		Game.WalkOntoAPlace(EPadButton::Down);
		Game.Show(10);
		REQUIRE(Game.Place() != -1);
		Game.Tap(155.0f, 40.0f);
		CHECK(Game.LeavesTheWorld());
	}
}
