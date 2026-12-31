#include "Field/EventSprites.h"
#include "Field/FieldZone.h"
#include "Menu/MenuGameMenus.h"
#include "SecondScreen/PanelParts.h"
#include "Support/GameDiscs.h"
#include "TwoScreens.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

using namespace Weltall;

// The second screen's page of a field while the game runs: its map under a finger, through a door and in a pause.

namespace
{
	/** A forest whose way in is at its western edge, in the panel's lower left corner. */
	constexpr int32 ForestMap = 22;
	/** A house of one room. */
	constexpr int32 HouseMap = 5;
	constexpr int32 FadeToBlack = 1;
	constexpr int32 CrossFade = 2;
	/** The party comes in under the compass there. */
	constexpr int32 CompassMap = 445;

	/** A city seen from above, as it is at that time of the story: one of its doors, and the map behind it. */
	constexpr int32 CityMap = 94;
	constexpr uint16 CityStory = 100;
	constexpr std::size_t CityDoor = 6;
	constexpr int32 BehindDoor = 96;
	/** Somebody there says the same to themselves over and over. */
	constexpr int32 MutteringMap = 425;

	/** The map's frame on the panel: above the party, below the line at the top. */
	constexpr float MapLeft = 0.0f;
	constexpr float MapTop = PanelParts::TopLineHeight;
	constexpr float MapRight = 310.0f;
	constexpr float MapBottom = 174.0f;
	/** A place on it clear of the compass, and the orb of the Items command. */
	constexpr FPanelPoint OnMap{155.0f, 100.0f};
	constexpr FPanelPoint OnItems{110.0f, 250.0f};
	/** The button for the door the party stands at, at the map's foot. */
	constexpr FPanelPoint OnDoor{155.0f, 152.0f};

	/** A finger that went less far than that was a tap. */
	constexpr float MostNoPull = 9.0f;

	/** The red of the party's arrow, in whatever light and wherever its glow stands: no other plain shape has it. */
	bool IsArrows(FDrawColor Colour)
	{
		return Colour.R > 16 && 4 * Colour.G <= Colour.R + 4 && Colour.B <= Colour.G;
	}

	/** The middle of the party's arrow, wherever it is drawn. */
	std::optional<FPanelPoint> ArrowAt(const Testing::FTwoScreens& Game)
	{
		FPanelPoint Sum;
		float Corners = 0.0f;
		for (const FDrawPrimitive& Primitive : Game.Page())
		{
			if (Primitive.CornerCount == 3 && !Primitive.Texture && Primitive.Blend == EDrawBlend::Opaque && IsArrows(Primitive.Corners[0].Color))
			{
				for (std::size_t Corner = 0; Corner < 3; ++Corner)
				{
					Sum.X += Primitive.Corners[Corner].X;
					Sum.Y += Primitive.Corners[Corner].Y;
					Corners += 1.0f;
				}
			}
		}
		return Corners > 0.0f ? std::optional(FPanelPoint{Sum.X / Corners, Sum.Y / Corners}) : std::nullopt;
	}

	bool IsOnMap(const std::optional<FPanelPoint>& At)
	{
		return At && At->X > MapLeft && At->X < MapRight && At->Y > MapTop && At->Y < MapBottom;
	}

	/** How much light the map has, by what lies under it. */
	float MapLight(const Testing::FTwoScreens& Game)
	{
		for (const FDrawPrimitive& Primitive : Game.Page())
		{
			if (!Primitive.Texture && Primitive.Corners[0].Y == MapTop && Primitive.Corners[3].Y >= MapBottom && Primitive.Corners[3].X == MapRight)
			{
				return static_cast<float>(Primitive.Corners[0].Color.B) / 33.0f;
			}
		}
		return 0.0f;
	}

	/** How much light the page has, by the line above its map. */
	float EdgeLight(const Testing::FTwoScreens& Game)
	{
		for (const FDrawPrimitive& Primitive : Game.Page())
		{
			if (!Primitive.Texture && Primitive.Corners[0].Y == MapTop && Primitive.Corners[3].Y == MapTop + 1.0f)
			{
				return static_cast<float>(Primitive.Corners[0].Color.R) / 78.0f;
			}
		}
		return 0.0f;
	}

	/** How lit the orb of the Items command is. */
	int32 OrbLight(const Testing::FTwoScreens& Game)
	{
		for (const FDrawPrimitive& Primitive : Game.Page())
		{
			const FDrawVertex& From = Primitive.Corners[0];
			if (Primitive.Texture && std::abs(From.X - (OnItems.X - 8.0f)) < 4.0f && From.Y > OnItems.Y - 20.0f && From.Y < OnItems.Y)
			{
				return From.Color.R;
			}
		}
		return 0;
	}

	/** How dark the compass makes what lies below it. */
	int32 CompassDarkness(const Testing::FTwoScreens& Game)
	{
		int32 Most = 0;
		for (const FDrawPrimitive& Primitive : Game.Page())
		{
			if (!Primitive.Texture && Primitive.Blend != EDrawBlend::Opaque && Primitive.UntexturedBlend == EBlendMode::Subtract)
			{
				Most = std::max(Most, int32{Primitive.Corners[0].Color.R});
			}
		}
		return Most;
	}

	/** The texels of every letter and figure in the line along the top. */
	std::vector<float> TopLine(const Testing::FTwoScreens& Game)
	{
		std::vector<float> Shown;
		for (const FDrawPrimitive& Primitive : Game.Page())
		{
			if (Primitive.Texture && Primitive.Corners[3].Y < MapTop)
			{
				Shown.insert(Shown.end(), {Primitive.Corners[0].X, Primitive.Corners[0].U, Primitive.Corners[0].V});
			}
		}
		return Shown;
	}

	/** Pulls the map, lets it settle under the finger, and says where the arrow then is. */
	FPanelPoint ArrowAfterPull(Testing::FTwoScreens& Game, float ByX)
	{
		Game.Pull(OnMap.X, OnMap.Y, ByX, 0.0f, 12);
		Game.Show(60);
		Game.Touch(EPanelTouch::Lifted, OnMap.X + ByX, OnMap.Y);
		const std::optional<FPanelPoint> At = ArrowAt(Game);
		REQUIRE(At);
		return *At;
	}
}

TEST_CASE("A finger pulls the field's map no farther than it goes, and back at once", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	Testing::FTwoScreens Pulled(*Disc);
	Pulled.Walk(ForestMap);
	const std::optional<FPanelPoint> Before = ArrowAt(Pulled);
	REQUIRE(IsOnMap(Before));
	// West of the way in there is nothing more.
	CHECK(std::abs(ArrowAfterPull(Pulled, 140.0f).X - Before->X) < 2.0f);
	const FPanelPoint Back = ArrowAfterPull(Pulled, -80.0f);
	CHECK(Before->X - Back.X > 80.0f - MostNoPull);

	Testing::FTwoScreens Once(*Disc);
	Once.Walk(ForestMap);
	CHECK(std::abs(ArrowAfterPull(Once, -80.0f).X - Back.X) < 3.0f);
}

TEST_CASE("Through a door the map goes dark and the next one comes up with the party where it is, whatever finger held the last one", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	for (const bool bHeld : {false, true})
	{
		INFO((bHeld ? "with" : "without") << " a finger on the map");
		Testing::FTwoScreens Game(*Disc);
		Game.Walk(HouseMap);
		if (bHeld)
		{
			Game.Pull(OnMap.X, OnMap.Y, -60.0f, 30.0f, 8);
		}
		REQUIRE(ArrowAt(Game));
		// As most doors ask for it.
		FEventContext& Context = Game.Context();
		Context.MapNumber = ForestMap;
		Context.Variables.Set(0x002, 0);
		Context.Requests.MapTransition = FadeToBlack;
		Context.Requests.MapTransitionTicks = 16;
		Context.Requests.bMapChange = true;
		std::vector<FPanelPoint> Seen;
		bool bWasDark = false;
		for (int32 Frame = 0; Frame < 240; ++Frame)
		{
			Game.Show();
			const std::optional<FPanelPoint> At = ArrowAt(Game);
			if (Game.Context().RunningMap == HouseMap)
			{
				bWasDark = !At;
			}
			else if (At)
			{
				Seen.push_back(*At);
			}
		}
		CHECK(bWasDark);
		REQUIRE(Seen.size() > 180);
		CHECK(IsOnMap(Seen.back()));
		CHECK(std::ranges::all_of(Seen, [&](const FPanelPoint& At) { return std::hypot(At.X - Seen.back().X, At.Y - Seen.back().Y) < 1.0f; }));
	}
}

TEST_CASE("Where the first screen shows two maps at once the second lets one go dark before the other comes", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	Testing::FTwoScreens Game(*Disc);
	Game.Walk(HouseMap);
	REQUIRE(MapLight(Game) == 1.0f);
	FEventContext& Context = Game.Context();
	Context.MapNumber = ForestMap;
	Context.Variables.Set(0x002, 0);
	Context.Requests.MapTransition = CrossFade;
	Context.Requests.MapTransitionTicks = 16;
	Context.Requests.bMapChange = true;
	float Before = 1.0f;
	float Darkest = 1.0f;
	bool bCutShort = false;
	for (int32 Frame = 0; Frame < 240; ++Frame)
	{
		Game.Show();
		const float Now = MapLight(Game);
		INFO("frame " << Frame << ", light " << Before << " to " << Now);
		// A quarter of a second from light to dark, for the page as a whole at the same time, in whole numbers.
		CHECK(std::abs(Now - Before) < 0.2f);
		bCutShort |= Game.Context().RunningMap == ForestMap && Darkest > 0.1f;
		Before = Now;
		Darkest = std::min(Darkest, Now);
	}
	// The next map was there before the last one was dark, or the test shows nothing.
	CHECK(bCutShort);
	CHECK(Darkest < 0.05f);
	CHECK(Before == 1.0f);
	CHECK(Game.Context().RunningMap == ForestMap);
}

TEST_CASE("At a door whose name the game writes the map stays, with the way through it as a button", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const auto StandAtDoor = [](Testing::FTwoScreens& Game)
	{
		Game.Walk(CityMap, CityStory);
		const FFieldZone& Door = Game.Context().Zones[CityDoor];
		int32 X = 0;
		int32 Z = 0;
		for (const FGteVector& Corner : Door.Corners)
		{
			X += Corner[0] / 4;
			Z += Corner[2] / 4;
		}
		FEventContext& Context = Game.Context();
		REQUIRE(EventOps::PlaceActorOnFloor(Context, Context.LeaderActor, X, Z));
		Game.ShowUntil(5, [&] { return Game.Context().Messages.OpenMask != 0; });
		Game.Show(90);
		REQUIRE(Game.Context().Messages.OpenMask != 0);
		REQUIRE(Game.Context().RunningMap == CityMap);
	};
	{
		Testing::FTwoScreens Game(*Disc);
		StandAtDoor(Game);
		CHECK(IsOnMap(ArrowAt(Game)));
		CHECK(EdgeLight(Game) == 1.0f);
		Game.Tap(OnDoor.X, OnDoor.Y);
		Game.ShowUntil(8, [&] { return Game.FieldNow() != nullptr && Game.Context().RunningMap == BehindDoor; });
	}
	// The menu opens there as it does everywhere.
	Testing::FTwoScreens Game(*Disc);
	StandAtDoor(Game);
	Game.Tap(OnItems.X, OnItems.Y);
	Game.ShowUntil(3, [&] { return Game.Run->Menus().Running() != nullptr; });
}

TEST_CASE("What people say to themselves leaves the page as it is", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	Testing::FTwoScreens Game(*Disc);
	Game.Walk(MutteringMap, CityStory);
	int32 Spoken = 0;
	for (int32 Frame = 0; Frame < 300; ++Frame)
	{
		Game.Show();
		Spoken += Game.Context().Messages.OpenMask != 0 ? 1 : 0;
		REQUIRE(EdgeLight(Game) == 1.0f);
	}
	CHECK(Spoken > 30);
}

TEST_CASE("A blow on the way does not make the field's page flicker, and a scene lowers its light", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	Testing::FTwoScreens Game(*Disc);
	Game.Walk(MutteringMap, CityStory);
	const int32 Lit = OrbLight(Game);
	CHECK(Lit > 100);
	// As a trap's hit does, for 12 ticks.
	Game.Context().PlayerLock = 1;
	Game.Pressed = 0;
	Game.Touch(EPanelTouch::Down, OnItems.X, OnItems.Y);
	for (int32 Frame = 0; Frame < 24; ++Frame)
	{
		Game.Show();
		CHECK(EdgeLight(Game) == 1.0f);
		CHECK(OrbLight(Game) == Lit);
	}
	// Nothing opens all the same.
	Game.Touch(EPanelTouch::Lifted, OnItems.X, OnItems.Y);
	CHECK(Game.Pressed == 0);
	// What takes longer is a scene.
	Game.Show(40);
	CHECK(EdgeLight(Game) < 0.5f);
	CHECK(OrbLight(Game) < Lit / 2);
	Game.Context().PlayerLock = 0;
	Game.ShowUntil(3, [&] { return EdgeLight(Game) == 1.0f; });
	CHECK(OrbLight(Game) == Lit);
}

TEST_CASE("In a pause the second screen offers no menu, and the time played stands", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	Testing::FTwoScreens Game(*Disc);
	Game.Walk(ForestMap);
	Game.Show(2, FPadState{FPadState::Bit(EPadButton::Start)});
	Game.ShowUntil(2, [&] { return Game.Field().Runtime().LastFrame() == EFieldFrame::Paused; });
	Game.Show(6);
	const std::vector<float> Line = TopLine(Game);
	REQUIRE_FALSE(Line.empty());
	Game.Show(150);
	REQUIRE(Game.Field().Runtime().LastFrame() == EFieldFrame::Paused);
	CHECK(TopLine(Game) == Line);
	Game.Tap(OnItems.X, OnItems.Y, 20);
	CHECK(Game.Pressed == 0);
	CHECK(Game.Field().Runtime().LastFrame() == EFieldFrame::Paused);

	Game.Show(2, FPadState{FPadState::Bit(EPadButton::Start)});
	Game.ShowUntil(2, [&] { return Game.Field().Runtime().LastFrame() == EFieldFrame::Tick; });
	Game.Show(70);
	CHECK(TopLine(Game) != Line);
	Game.Tap(OnItems.X, OnItems.Y, 20);
	CHECK(Game.Pressed != 0);
}

TEST_CASE("The compass gives way to the party where that comes to lie under it", "[SecondScreen][Field][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	Testing::FTwoScreens Clear(*Disc);
	Clear.Walk(ForestMap);
	Testing::FTwoScreens Under(*Disc);
	Under.Walk(CompassMap);
	REQUIRE(IsOnMap(ArrowAt(Under)));
	CHECK(CompassDarkness(Under) > 0);
	CHECK(2 * CompassDarkness(Under) < CompassDarkness(Clear));
}
