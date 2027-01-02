#include "../Display/FakeDisplayDevice.h"
#include "SecondScreen/PanelArt.h"
#include "SecondScreen/PanelCanvas.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>

using namespace Weltall;

TEST_CASE("What pulses on the second screen goes all the way up and down, in steps too fine to be seen and with rests between them", "[SecondScreen]")
{
	Testing::FFakeDisplayDevice Device;
	FPanelArt Art{Device};
	constexpr double Period = 1.6;
	constexpr int32 Pictures = 96;
	float Before = 0.0f;
	float Most = 0.0f;
	float MostAtOnce = 0.0f;
	int32 Changes = 0;
	for (int32 Picture = 0; Picture <= Pictures; ++Picture)
	{
		FDrawList List;
		const FPanelCanvas Canvas(Art, List, Period * Picture / Pictures);
		const float Now = Canvas.Pulse(Period);
		MostAtOnce = std::max(MostAtOnce, std::abs(Now - Before));
		Changes += Now != Before ? 1 : 0;
		Most = std::max(Most, Now);
		Before = Now;
	}
	CHECK(Before == 0.0f);
	CHECK(Most == 1.0f);
	CHECK(MostAtOnce < 0.05f);
	// Sixty pictures a second over 1.6 seconds: half of them or fewer bring anything new.
	CHECK(Changes <= Pictures / 2);
}
