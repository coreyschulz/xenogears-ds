#include "Field/EventContext.h"
#include "Field/EventSprites.h"
#include "Field/FieldRuntime.h"
#include "Game/FieldProgram.h"
#include "Game/GameLoop.h"
#include "Game/GameRun.h"
#include "Game/GameSession.h"
#include "Game/GameState.h"
#include "SecondScreen/AreaMap.h"
#include "Support/GameDiscs.h"
#include "Support/PlayedRun.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

using namespace Weltall;

// The second screen's map of a field, followed while the game runs: what it shows of the map and what it knows again.

namespace
{
	/** The world as a panel of its own: a unit a pixel, its middle in the middle, north up. */
	constexpr FPanelRect World{-20000.0f, -20000.0f, 40000.0f, 40000.0f};
	constexpr FAreaMapView FromAbove{1.0f, 0.0f, 0.0f, 0.0f};

	/** How far from the floor a way out may be shown (AreaMap.cpp). */
	constexpr float DoorReach = 160.0f;

	struct FPoint
	{
		float X = 0.0f;
		float Z = 0.0f;
	};

	/** A field with the map drawn of it. */
	struct FMappedRun final : Testing::FPlayedRun
	{
		FMappedRun(const FIso9660& Disc, int32 Number) : FPlayedRun(Disc)
		{
			REQUIRE_FALSE(Run->EnterField(static_cast<uint16>(Number)));
			PlayUntilWalking(Number);
		}

		/** As the story has it at a point, come in by an entrance. */
		FMappedRun(const FIso9660& Disc, int32 Number, uint16 Story, uint16 Entrance) : FPlayedRun(Disc)
		{
			REQUIRE_FALSE(Run->EnterField(static_cast<uint16>(Number), [&](FGameSession& Session)
			{
				Session.Game().SetSavedEventVariable(0, Story);
				Session.Game().SetSavedEventVariable(1, Entrance);
				Session.Game().SetFieldEntrance(Entrance);
			}));
			PlayUntilWalking(Number);
		}

		void Follow(bool bNewProgram) override
		{
			FPlayedRun::Follow(bNewProgram);
			const FFieldProgram* const Program = Run->Loop() != nullptr ? Run->Loop()->Field() : nullptr;
			if (Program != nullptr && Program->TicksField())
			{
				Map.Follow(*Program, Programs);
				bThereBeforeWalked |= Map.IsThere() && !IsWalking();
			}
		}

		FEventContext& Context() { return Field().Runtime().Context(); }

		bool IsWalking()
		{
			const FEventContext& Now = Context();
			return Now.bFieldRunning && Now.PlayerLock == 0 && Now.bPlayerControlled;
		}

		void PlayUntilWalking(int32 Number)
		{
			for (int32 Frame = 0; Frame < 1200; ++Frame)
			{
				if (Run->Loop() != nullptr && Run->Loop()->Field() != nullptr && Context().RunningMap == Number && IsWalking())
				{
					Play(8);
					return;
				}
				Play(1);
			}
			FAIL("the party is never in the player's hands");
		}

		/** Another map by a script's request, in the same program. */
		void GoTo(int32 Number)
		{
			FEventContext& Now = Context();
			Now.MapNumber = Number;
			Now.Variables.Set(0x002, 0);
			Now.Requests.bMapChange = true;
			PlayUntilWalking(Number);
		}

		/** The party on the floor of a layer there. */
		void Stand(float X, float Z, int32 Layer = 0)
		{
			FEventContext& Now = Context();
			Now.StateOf(Now.LeaderActor)->Layer = static_cast<int16>(Layer);
			REQUIRE(EventOps::PlaceActorOnFloor(Now, Now.LeaderActor, static_cast<int32>(X), static_cast<int32>(Z)));
			Play(4);
		}

		FPoint Leader() const
		{
			const FAreaMap::FLeader Now = Map.Leader(1.0f);
			return {Now.X, Now.Z};
		}

		std::vector<FAreaMap::FSeenMark> Marks() const { return Map.SeenMarks(World, FromAbove); }

		bool Shows(EFieldMark Kind, int32 Actor) const
		{
			return std::ranges::any_of(Marks(), [&](const FAreaMap::FSeenMark& Mark) { return Mark.Mark.Kind == Kind && Mark.Mark.Actor == Actor; });
		}

		std::vector<FPoint> People() const
		{
			std::vector<FPoint> Places;
			for (const FPanelPoint& Person : Map.SeenPeople(World, FromAbove))
			{
				Places.push_back({Person.X, -Person.Y});
			}
			return Places;
		}

		/** Half of how far what is shown of the map reaches across and in depth, about its middle. */
		FPoint Reach() const
		{
			constexpr float Length = 1.0e6f;
			return {Map.WholeView({0.0f, 0.0f, 1.0f, Length}, 0.0f).UnitsPerPixel * 0.5f, Map.WholeView({0.0f, 0.0f, Length, 1.0f}, 0.0f).UnitsPerPixel * 0.5f};
		}

		FPoint Middle() const
		{
			const FAreaMapView Whole = Map.WholeView({0.0f, 0.0f, 100.0f, 100.0f}, 0.0f);
			return {Whole.X, Whole.Z};
		}

		FAreaMap Map;
		int32 Programs = 1;
		bool bThereBeforeWalked = false;
	};

	/** A forest with something to pick up at either end, both far from where the party comes in. */
	constexpr int32 FindsMap = 15;
	constexpr int32 EastFind = 61;
	constexpr FPoint EastFindAt{1777.0f, 589.0f};
	constexpr FPoint WestFindAt{-1065.0f, 782.0f};

	bool IsNear(const FPoint& A, const FPoint& B, float Reach)
	{
		return std::hypot(A.X - B.X, A.Z - B.Z) <= Reach;
	}
}

TEST_CASE("What lies there to be picked up is on no map before the player has seen it, and never as a person", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FMappedRun Game(*Disc, FindsMap);
	const auto IsAFind = [](const FPoint& Person) { return IsNear(Person, EastFindAt, 1.0f) || IsNear(Person, WestFindAt, 1.0f); };
	REQUIRE_FALSE(IsNear(Game.Leader(), EastFindAt, 600.0f));
	CHECK_FALSE(Game.Shows(EFieldMark::Find, EastFind));
	CHECK(std::ranges::none_of(Game.People(), IsAFind));

	Game.Stand(EastFindAt.X - 150.0f, EastFindAt.Z);
	CHECK(Game.Shows(EFieldMark::Find, EastFind));
	CHECK(std::ranges::none_of(Game.People(), IsAFind));
}

TEST_CASE("The map of a field knows what was seen when the party comes back to it", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);

	SECTION("what lies there to be picked up")
	{
		FMappedRun Game(*Disc, FindsMap);
		const FPoint In = Game.Leader();
		Game.Stand(EastFindAt.X - 150.0f, EastFindAt.Z);
		Game.Stand(In.X, In.Z);
		REQUIRE(Game.Shows(EFieldMark::Find, EastFind));
		// After a battle the field is another program's.
		++Game.Programs;
		Game.Play(4);
		CHECK(Game.Shows(EFieldMark::Find, EastFind));
		Game.GoTo(5);
		CHECK_FALSE(Game.Shows(EFieldMark::Find, EastFind));
		Game.GoTo(FindsMap);
		REQUIRE_FALSE(IsNear(Game.Leader(), EastFindAt, 600.0f));
		CHECK(Game.Shows(EFieldMark::Find, EastFind));
		// Another game knows nothing of it.
		Game.Map.Forget();
		Game.Play(4);
		CHECK_FALSE(Game.Shows(EFieldMark::Find, EastFind));
	}

	SECTION("the floors the party was on")
	{
		// A room beside the one the party comes in by.
		FMappedRun Game(*Disc, 528);
		const FPoint In = Game.Leader();
		const FPoint Before = Game.Reach();
		Game.Stand(-408.0f, 408.0f);
		const FPoint After = Game.Reach();
		CHECK(After.X > Before.X + 100.0f);
		Game.Stand(In.X, In.Z);
		CHECK(Game.Reach().X == After.X);
		++Game.Programs;
		Game.Play(4);
		CHECK(Game.Reach().X == After.X);
	}
}

TEST_CASE("Ways out and people are on the map where there is floor for the party to see", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// 22: an area the scripts ask about far outside. 104: doors on a floor above. 118, 528: people on floor the party does not reach.
	for (const int32 Number : {5, 22, 104, 118, 528})
	{
		INFO("map " << Number);
		FMappedRun Game(*Disc, Number);
		REQUIRE(Game.Map.IsThere());
		const FPoint Middle = Game.Middle();
		const FPoint Reach = Game.Reach();
		const auto IsBeside = [&](const FPoint& At)
		{
			return std::abs(At.X - Middle.X) <= Reach.X + DoorReach && std::abs(At.Z - Middle.Z) <= Reach.Z + DoorReach;
		};
		const std::vector<FAreaMap::FSeenMark> Marks = Game.Marks();
		CHECK_FALSE(Marks.empty());
		CHECK(std::ranges::all_of(Marks, [&](const FAreaMap::FSeenMark& Mark) { return IsBeside({Mark.At.X, -Mark.At.Y}); }));
		CHECK(std::ranges::all_of(Game.People(), IsBeside));
	}

	// The doors above have their floor shown with them.
	FMappedRun Above(*Disc, 104);
	const std::vector<FAreaMap::FSeenMark> Marks = Above.Marks();
	CHECK(std::ranges::count(Marks, EFieldMark::Exit, [](const FAreaMap::FSeenMark& Mark) { return Mark.Mark.Kind; }) >= 4);
}

TEST_CASE("What is on another storey is on the map there, in less light, and not where the leader stands", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr uint16 Story = 200;

	SECTION("the ways out of the deck below")
	{
		FMappedRun Game(*Disc, 288, Story, 1);
		const std::vector<FAreaMap::FSeenMark> Marks = Game.Marks();
		const auto LightOf = [&](int32 Actor)
		{
			const auto Mark = std::ranges::find_if(Marks, [&](const FAreaMap::FSeenMark& Of) { return Of.Mark.Kind == EFieldMark::Exit && Of.Mark.Actor == Actor; });
			return Mark != Marks.end() ? Mark->Light : 0.0f;
		};
		for (const int32 Below : {33, 34, 35})
		{
			INFO("actor " << Below);
			CHECK(LightOf(Below) > 0.0f);
			CHECK(LightOf(Below) < 0.75f);
		}
		CHECK(std::ranges::any_of(Marks, [](const FAreaMap::FSeenMark& Mark) { return Mark.Light == 1.0f; }));
	}

	SECTION("what lies there to be picked up, which the player has not seen from here")
	{
		// A shaft: the one lies by the party's feet, the other five hundred units above.
		FMappedRun Game(*Disc, 242, Story, 0);
		const std::vector<FAreaMap::FSeenMark> Marks = Game.Marks();
		CHECK(std::ranges::count(Marks, EFieldMark::Find, [](const FAreaMap::FSeenMark& Mark) { return Mark.Mark.Kind; }) == 1);
		CHECK_FALSE(Game.Shows(EFieldMark::Find, 10));
	}

	SECTION("a save point that is kept far below while the party is not in its room")
	{
		FMappedRun Game(*Disc, 448, Story, 0);
		CHECK(Game.Shows(EFieldMark::Save, 24));
	}

	SECTION("who sits at a table, on a bit of floor of their own")
	{
		FMappedRun Game(*Disc, 202, Story, 0);
		const std::vector<FPoint> People = Game.People();
		for (const FPoint& Seat : {FPoint{352.0f, 399.0f}, FPoint{174.0f, 405.0f}, FPoint{59.0f, 323.0f}, FPoint{260.0f, 45.0f}, FPoint{384.0f, 125.0f}})
		{
			INFO("at " << Seat.X << ", " << Seat.Z);
			CHECK(std::ranges::any_of(People, [&](const FPoint& Person) { return IsNear(Person, Seat, 4.0f); }));
		}
	}

	SECTION("people the scripts keep far under the floor until they are wanted, and doors, which are people to them")
	{
		FMappedRun Game(*Disc, 198, Story, 0);
		CHECK(std::ranges::count(Game.Marks(), EFieldMark::Exit, [](const FAreaMap::FSeenMark& Mark) { return Mark.Mark.Kind; }) == 7);
		CHECK(Game.People().empty());
	}
}

TEST_CASE("Valves and boulders are nobody on the map, though they answer whoever talks to them", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// The sewers below a city: nothing but its own machines waits there.
	CHECK(FMappedRun(*Disc, 241).People().empty());
	CHECK_FALSE(FMappedRun(*Disc, 1).People().empty());
}

TEST_CASE("The whole view fits what is drawn of the map, whichever way that is turned", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// A small room on a floor that runs on for thousands of units, all closed.
	FMappedRun Game(*Disc, 704, 200, 0);
	const FPoint Reach = Game.Reach();
	CHECK(Reach.X < 120.0f);
	CHECK(Reach.Z < 200.0f);
	const auto Across = [&Game](float Turn) { return Game.Map.WholeView({0.0f, 0.0f, 1.0f, 1.0e6f}, Turn).UnitsPerPixel; };
	// An eighth of a turn: a box as large as the room would be wider, its corners being empty.
	constexpr float Eighth = 512.0f;
	const float Box = 2.0f * (Reach.X + Reach.Z) * std::sqrt(0.5f);
	CHECK(Across(Eighth) < Box * 0.9f);
	CHECK(Across(Eighth) > Box * 0.5f);
	// Its middle is in the middle, turned as well.
	const FAreaMapView Whole = Game.Map.WholeView({0.0f, 0.0f, 100.0f, 100.0f}, Eighth);
	const FAreaMapView Held = Game.Map.Within({0.0f, 0.0f, 100.0f, 100.0f}, {Whole.UnitsPerPixel, 1.0e5f, -1.0e5f, Eighth});
	CHECK(std::abs(Held.X - Whole.X) < 1.0f);
	CHECK(std::abs(Held.Z - Whole.Z) < 1.0f);
}

TEST_CASE("A door is on the floor before it, though the floor runs on up to a roof", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// The door of the largest house of a village, whose roof can be walked; it opens from the street the party stands in.
	FMappedRun Game(*Disc, 1);
	constexpr int32 Door = 54;
	const std::vector<FAreaMap::FSeenMark> Marks = Game.Marks();
	const auto Mark = std::ranges::find_if(Marks, [](const FAreaMap::FSeenMark& Of) { return Of.Mark.Kind == EFieldMark::Exit && Of.Mark.Actor == Door; });
	REQUIRE(Mark != Marks.end());
	CHECK(Mark->Light == 1.0f);
}

TEST_CASE("Stairs are a way out on the map as a door is", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr int32 Upstairs = 110;
	constexpr int32 Below = 109;
	FMappedRun Game(*Disc, Upstairs);
	CHECK(std::ranges::any_of(Game.Marks(), [](const FAreaMap::FSeenMark& Of) { return Of.Mark.Kind == EFieldMark::Exit && Of.Mark.Map == Below; }));
}

TEST_CASE("A way out whose area reaches far past the floor is marked where the floor ends", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr int32 Back = 500;
	FMappedRun Game(*Disc, 503);
	const std::vector<FAreaMap::FSeenMark> Marks = Game.Marks();
	const auto Mark = std::ranges::find_if(Marks, [](const FAreaMap::FSeenMark& Of) { return Of.Mark.Kind == EFieldMark::Exit && Of.Mark.Map == Back; });
	REQUIRE(Mark != Marks.end());
	CHECK(IsNear({Mark->At.X, -Mark->At.Y}, {194.0f, -7027.0f}, 30.0f));
}

TEST_CASE("A way out that counts at one height only is on the storey of that height", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// Both ways on are on the gallery, over the floor that the party comes in on.
	FMappedRun Game(*Disc, 157);
	const std::vector<FAreaMap::FSeenMark> Marks = Game.Marks();
	constexpr int32 On = 158;
	CHECK(std::ranges::count_if(Marks, [](const FAreaMap::FSeenMark& Of) { return Of.Mark.Map == On; }) == 2);
	CHECK(std::ranges::none_of(Marks, [](const FAreaMap::FSeenMark& Of) { return Of.Mark.Map == On && Of.Light >= 1.0f; }));
	CHECK(std::ranges::any_of(Marks, [](const FAreaMap::FSeenMark& Of) { return Of.Light >= 1.0f; }));
}

TEST_CASE("Areas that lie one upon the other and lead the same way are one mark", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// The desert ends on four sides, each with an area of the scripts for what the camera shows and a second one behind it.
	CHECK(FMappedRun(*Disc, 48).Marks().size() == 4);
	// The meadow around the first village has eight ends side by side, and houses.
	const std::vector<FAreaMap::FSeenMark> Village = FMappedRun(*Disc, 1).Marks();
	CHECK(std::ranges::count_if(Village, [](const FAreaMap::FSeenMark& Of) { return Of.Mark.Kind == EFieldMark::WorldMap; }) == 5);
}

TEST_CASE("Rooms far apart on one map are shown one at a time", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// Two rooms of a building, three thousand units from each other.
	FMappedRun Game(*Disc, 340);
	const std::optional<FAreaMap::FSubject> Here = Game.Map.Which();
	REQUIRE(Here);
	const float HereZ = Game.Middle().Z;
	REQUIRE(std::abs(HereZ) > 1500.0f);
	CHECK(Game.Reach().Z < 400.0f);
	// The other is the same, turned about.
	const FPoint In = Game.Leader();
	Game.Stand(-In.X, -In.Z);
	CHECK(Game.Map.Which() != Here);
	CHECK(Game.Middle().Z * HereZ < 0.0f);
	CHECK(Game.Reach().Z < 400.0f);
}

TEST_CASE("A room that is not shown has none of its ways out on the map either", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FMappedRun Game(*Disc, 486, 200, 0);
	const FPoint Middle = Game.Middle();
	const FPoint Reach = Game.Reach();
	const std::vector<FAreaMap::FSeenMark> Marks = Game.Marks();
	CHECK_FALSE(Marks.empty());
	CHECK(std::ranges::all_of(Marks, [&](const FAreaMap::FSeenMark& Mark)
	{
		return std::abs(Mark.At.X - Middle.X) <= Reach.X + DoorReach && std::abs(-Mark.At.Y - Middle.Z) <= Reach.Z + DoorReach;
	}));
}

TEST_CASE("A small room has its map once the player walks it", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FMappedRun Game(*Disc, 167);
	CHECK(Game.Map.IsThere());
	CHECK_FALSE(Game.bThereBeforeWalked);
}
