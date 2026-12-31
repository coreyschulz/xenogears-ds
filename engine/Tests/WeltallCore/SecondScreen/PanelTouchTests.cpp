#include "SecondScreen/PanelTouch.h"

#include <catch_amalgamated.hpp>

#include <string>
#include <vector>

using namespace Weltall;

// What fingers on the second screen ask for, with zones as a page says them.
namespace
{
	enum EZone : int32
	{
		List,
		Letters,
		Button,
	};

	constexpr double FrameSeconds = 1.0 / 60.0;

	/** A list above, letters below it, and a button at the bottom, each across the screen. */
	struct FFingers
	{
		FFingers()
		{
			Touch.Zone(List, {0.0f, 0.0f, 300.0f, 100.0f}, EPanelZone::Pulled);
			Touch.Zone(Letters, {0.0f, 100.0f, 300.0f, 100.0f}, EPanelZone::Keys);
			Touch.Zone(Button, {0.0f, 220.0f, 300.0f, 20.0f});
		}

		/** What is asked for, a letter each: the zone's, small for a finger that moved and let go; its place's tens of pixels from the left after it. */
		std::string Take()
		{
			std::string Asked;
			for (const FPanelGesture& Gesture : Touch.Take(FrameSeconds))
			{
				if (Gesture.Kind != FPanelGesture::EKind::Pulled)
				{
					Asked += (Gesture.Kind == FPanelGesture::EKind::Tapped ? "TLB" : "tlb")[Gesture.Zone];
					Asked += std::to_string(static_cast<int32>(Gesture.X) / 10);
				}
			}
			return Asked;
		}

		FPanelTouch Touch;
	};
}

TEST_CASE("Two thumbs that type do not wait for each other", "[SecondScreen]")
{
	FFingers Fingers;
	FPanelTouch& Touch = Fingers.Touch;
	Touch.Touch(EPanelTouch::Down, 1, 10.0f, 150.0f);
	CHECK(Fingers.Take().empty());
	REQUIRE(Touch.On(Letters).size() == 1);

	SECTION("The next letter's finger types the one before")
	{
		Touch.Touch(EPanelTouch::Down, 2, 200.0f, 150.0f);
		CHECK(Touch.On(Letters).size() == 1);
		CHECK(Touch.On(Letters).front().X == 200.0f);
		CHECK(Fingers.Take() == "L1");
		// Its own finger is lifted later, or moves first, and means nothing more.
		Touch.Touch(EPanelTouch::Moved, 1, 90.0f, 150.0f);
		Touch.Touch(EPanelTouch::Lifted, 1, 90.0f, 150.0f);
		CHECK(Fingers.Take().empty());
		Touch.Touch(EPanelTouch::Lifted, 2, 200.0f, 150.0f);
		CHECK(Fingers.Take() == "L20");
	}
	SECTION("Even one that was drawn along, where it is now")
	{
		Touch.Touch(EPanelTouch::Moved, 1, 60.0f, 150.0f);
		CHECK(Fingers.Take().empty());
		Touch.Touch(EPanelTouch::Down, 2, 200.0f, 150.0f);
		CHECK(Fingers.Take() == "l6");
	}
	SECTION("In the order they were put down, however soon they are lifted")
	{
		Touch.Touch(EPanelTouch::Down, 2, 200.0f, 150.0f);
		Touch.Touch(EPanelTouch::Lifted, 2, 200.0f, 150.0f);
		Touch.Touch(EPanelTouch::Lifted, 1, 10.0f, 150.0f);
		CHECK(Fingers.Take() == "L1L20");
	}
	SECTION("A button's finger does so too, and one on the list")
	{
		Touch.Touch(EPanelTouch::Down, 2, 200.0f, 230.0f);
		CHECK(Fingers.Take() == "L1");
		Touch.Touch(EPanelTouch::Lifted, 2, 200.0f, 230.0f);
		CHECK(Fingers.Take() == "B20");
		Touch.Touch(EPanelTouch::Down, 3, 30.0f, 150.0f);
		Touch.Touch(EPanelTouch::Down, 4, 200.0f, 50.0f);
		CHECK(Fingers.Take() == "L3");
	}
	SECTION("One that touches nothing does not")
	{
		Touch.Touch(EPanelTouch::Down, 2, 200.0f, 260.0f);
		CHECK(Fingers.Take().empty());
		CHECK(Touch.On(Letters).size() == 1);
	}
	SECTION("A list's finger stays when another comes")
	{
		Touch.Touch(EPanelTouch::Down, 2, 200.0f, 50.0f);
		CHECK(Fingers.Take() == "L1");
		Touch.Touch(EPanelTouch::Down, 3, 100.0f, 50.0f);
		CHECK(Fingers.Take().empty());
		REQUIRE(Touch.On(List).size() == 2);
		CHECK(Touch.On(List).front().X == 100.0f);
		Touch.Touch(EPanelTouch::Lifted, 2, 200.0f, 50.0f);
		CHECK(Fingers.Take() == "T20");
	}
}
