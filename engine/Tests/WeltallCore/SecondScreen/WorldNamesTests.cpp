#include "SecondScreen/WorldNames.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <random>
#include <vector>

using namespace Weltall;

namespace
{
	/** The chart's part of the page, as WorldPage has it: a pixel for each 32 of the world's units. */
	constexpr FPanelRect Area{0.0f, 18.0f, 310.0f, 158.0f};

	/** Marks by where they are in pixels of a chart without an edge, seen with the party in its middle. */
	FWorldNamePlan PlanAbout(const std::vector<FWorldNameMark>& Places, FPanelPoint Party)
	{
		FWorldNamePlan Plan{.Area = Area, .Height = 12.0f, .MarkReach = 3.75f, .ArrowReach = 6.0f, .Party = {Area.MiddleX(), Area.MiddleY()}, .Marks = {}, .Taken = {}};
		for (FWorldNameMark Each : Places)
		{
			Each.At = {Each.At.X - Party.X + Plan.Party.X, Each.At.Y - Party.Y + Plan.Party.Y};
			if (Area.Contains(Each.At.X, Each.At.Y))
			{
				Plan.Marks.push_back(Each);
			}
		}
		return Plan;
	}

	const FWorldNameMark& MarkOf(const FWorldNamePlan& Plan, int32 Dot)
	{
		return *std::ranges::find(Plan.Marks, Dot, &FWorldNameMark::Dot);
	}

	FPanelRect RectOf(const FWorldNamePlan& Plan, const FWorldNames::FName& Name)
	{
		const FWorldNameMark& Mark = MarkOf(Plan, Name.Dot);
		return FWorldNames::Beside(Plan, Mark.At, Mark.Width, Name.Side);
	}

	/** How deep two rectangles lie in each other; nothing or less where they do not. */
	float Depth(const FPanelRect& A, const FPanelRect& B)
	{
		return std::min({A.Right() - B.X, B.Right() - A.X, A.Bottom() - B.Y, B.Bottom() - A.Y});
	}

	std::vector<FWorldNameMark> PlacesAnywhere(std::mt19937& Random, std::size_t Count, float Reach)
	{
		std::vector<FWorldNameMark> Places;
		std::uniform_real_distribution<float> Somewhere(-Reach, Reach);
		std::uniform_real_distribution<float> Wide(20.0f, 95.0f);
		for (std::size_t Index = 0; Index < Count; ++Index)
		{
			Places.push_back({static_cast<int32>(Index), {Somewhere(Random), Somewhere(Random)}, Index % 7 == 6 ? 0.0f : Wide(Random)});
		}
		return Places;
	}
}

TEST_CASE("A place's name on the second screen's chart stands to the right of its mark where nothing lies there, and on another side where something does", "[SecondScreen]")
{
	FWorldNames Names;
	const std::vector<FWorldNameMark> One{{3, {60.0f, 0.0f}, 40.0f}};
	const FWorldNamePlan Free = PlanAbout(One, {});
	const std::vector<FWorldNames::FName> Alone = Names.Set(Free);
	REQUIRE(Alone.size() == 1);
	CHECK(RectOf(Free, Alone[0]).X > MarkOf(Free, 3).At.X);

	Names.Forget();
	FWorldNamePlan Covered = Free;
	Covered.Taken.push_back(RectOf(Free, Alone[0]));
	const std::vector<FWorldNames::FName> Elsewhere = Names.Set(Covered);
	REQUIRE(Elsewhere.size() == 1);
	CHECK(Elsewhere[0].Side != Alone[0].Side);
	CHECK(Depth(RectOf(Covered, Elsewhere[0]), Covered.Taken[0]) <= 0.0f);

	// A mark without a name has none, and one with no room at all neither.
	Names.Forget();
	FWorldNamePlan Full = Free;
	Full.Taken.push_back(Area);
	Full.Marks.push_back({4, {80.0f, 60.0f}, 0.0f});
	CHECK(Names.Set(Full).empty());
}

TEST_CASE("No name on the second screen's chart covers another, a mark or the party, and none stands nearer another place than its own", "[SecondScreen]")
{
	std::mt19937 Random(7);
	for (int32 Round = 0; Round < 200; ++Round)
	{
		FWorldNames Names;
		const FWorldNamePlan Plan = PlanAbout(PlacesAnywhere(Random, 24, 190.0f), {});
		const std::vector<FWorldNames::FName> Set = Names.Set(Plan);
		for (const FWorldNames::FName& Name : Set)
		{
			const FPanelRect Rect = RectOf(Plan, Name);
			bool bClear = Depth(Rect, {Plan.Party.X - 6.0f, Plan.Party.Y - 6.0f, 12.0f, 12.0f}) <= 0.0f;
			bClear = bClear && Rect.X >= Area.X && Rect.Y >= Area.Y && Rect.Right() <= Area.Right() && Rect.Bottom() <= Area.Bottom();
			for (const FWorldNameMark& Mark : Plan.Marks)
			{
				bClear = bClear && Depth(Rect, {Mark.At.X - 3.75f, Mark.At.Y - 3.75f, 7.5f, 7.5f}) <= 0.0f;
			}
			for (const FWorldNames::FName& Other : Set)
			{
				bClear = bClear && (Other.Dot == Name.Dot || Depth(Rect, RectOf(Plan, Other)) <= 0.0f);
			}
			CHECK(bClear);
		}
	}
}

TEST_CASE("The names on the second screen's chart do not come and go while the party travels", "[SecondScreen]")
{
	// Walks, drives and flights over worlds of places, straight and in bends: how often any one name comes, goes or changes sides within a second.
	std::mt19937 Random(11);
	std::size_t Most = 0;
	float Deepest = 0.0f;
	std::size_t Named = 0;
	for (int32 Way = 0; Way < 360; ++Way)
	{
		const std::vector<FWorldNameMark> Places = PlacesAnywhere(Random, 24, 260.0f);
		const float Step = std::array{8.0f, 12.0f, 32.0f}[static_cast<std::size_t>(Way % 3)] / 32.0f;
		float Heading = static_cast<float>(Random() % 8) * 0.785398f + (Way % 2 == 0 ? 0.0f : 0.001f * static_cast<float>(Random() % 785));
		const float Bend = Way % 4 == 3 ? 0.02f : 0.0f;
		FPanelPoint Party{static_cast<float>(Random() % 360) - 180.0f, static_cast<float>(Random() % 360) - 180.0f};
		FWorldNames Names;
		std::map<int32, std::size_t> Last;
		std::map<int32, std::vector<int32>> Changes;
		for (int32 Frame = 0; Frame < 480; ++Frame)
		{
			// The party moves thirty times a second, and the screen shows the half of each step as well.
			Heading += Bend;
			Party = {Party.X + std::cos(Heading) * Step * 0.5f, Party.Y + std::sin(Heading) * Step * 0.5f};
			const FWorldNamePlan Plan = PlanAbout(Places, Party);
			std::map<int32, std::size_t> Now;
			const std::vector<FWorldNames::FName> Set = Names.Set(Plan);
			for (std::size_t Index = 0; Index < Set.size(); ++Index)
			{
				Now[Set[Index].Dot] = Set[Index].Side;
				const FPanelRect Rect = RectOf(Plan, Set[Index]);
				for (std::size_t Other = Index + 1; Other < Set.size(); ++Other)
				{
					Deepest = std::max(Deepest, Depth(Rect, RectOf(Plan, Set[Other])));
				}
			}
			Named += Now.size();
			for (int32 Dot = 0; Dot < 24 && Frame > 0; ++Dot)
			{
				const auto Before = Last.find(Dot);
				const auto After = Now.find(Dot);
				const std::optional<std::size_t> Was = Before != Last.end() ? std::optional(Before->second) : std::nullopt;
				const std::optional<std::size_t> Is = After != Now.end() ? std::optional(After->second) : std::nullopt;
				if (Was != Is)
				{
					Changes[Dot].push_back(Frame);
				}
			}
			Last = std::move(Now);
		}
		for (const auto& [Dot, Frames] : Changes)
		{
			for (auto First = Frames.begin(); First != Frames.end(); ++First)
			{
				Most = std::max(Most, static_cast<std::size_t>(std::distance(First, std::upper_bound(First, Frames.end(), *First + 60))));
			}
		}
	}
	// The name of a place that leaves at the chart's edge goes round its mark on the way; one that strobed would change dozens of times.
	CHECK(Most <= 6);
	CHECK(Named / (360u * 480u) >= 2);
	// What the next step covers of a name that stands is hardly to be seen.
	CHECK(Deepest <= 2.0f);
}
