#include "SecondScreen/PanelLabels.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace Weltall
{
	namespace
	{
		/** The field's page's map, less the margin its words keep. */
		constexpr FPanelRect Frame{3.0f, 20.0f, 304.0f, 152.0f};
		constexpr FPanelRect Compass{269.5f, 20.5f, 37.0f, 37.0f};
		constexpr float Reach = 4.75f;

		FPanelRect About(FPanelPoint Middle, float Out)
		{
			return {Middle.X - Out, Middle.Y - Out, 2.0f * Out, 2.0f * Out};
		}

		FPanelLabel LabelAt(int32 Key, float X, float Y, float Width = 40.0f, FPanelPoint Away = {0.0f, 0.0f})
		{
			return {Key, {X, Y}, Reach, Away, "Words", Width};
		}

		bool Overlap(const FPanelRect& A, const FPanelRect& B)
		{
			return A.X < B.Right() && B.X < A.Right() && A.Y < B.Bottom() && B.Y < A.Bottom();
		}

		bool IsWithinFrame(const FPanelRect& Rect)
		{
			return Rect.X >= Frame.X && Rect.Right() <= Frame.Right() && Rect.Y >= Frame.Y && Rect.Bottom() <= Frame.Bottom();
		}

		/** What is wrong with where a plan's labels stand; empty for nothing. */
		std::string FaultOf(const FPanelLabels& Labels, const FPanelLabelPlan& Plan)
		{
			std::vector<FPanelRect> Others = Plan.Taken;
			for (const FPanelLabel& Label : Plan.Labels)
			{
				Others.push_back(About(Label.Mark, Label.Reach));
			}
			for (const FPanelLabel& Label : Plan.Labels)
			{
				const std::optional<FPanelRect> Rect = Labels.Place(Frame, Label);
				if (!Rect)
				{
					continue;
				}
				if (!IsWithinFrame(*Rect))
				{
					return "label " + std::to_string(Label.Key) + " leaves the frame";
				}
				for (const FPanelRect& Other : Others)
				{
					// The rounding of a mark's own edge apart.
					if (Overlap(Rect->Inset(0.01f), Other))
					{
						return "label " + std::to_string(Label.Key) + " covers something";
					}
				}
				Others.push_back(*Rect);
			}
			return {};
		}
	}

	TEST_CASE("The words beside a map's marks keep within the frame and cover nothing", "[SecondScreen]")
	{
		SECTION("wherever a mark lies, with the compass and the leader there")
		{
			int32 Without = 0;
			for (float X = 0.0f; X <= 310.0f; X += 3.7f)
			{
				for (float Y = 17.0f; Y <= 175.0f; Y += 3.1f)
				{
					for (const float Width : {18.0f, 52.0f, 96.0f})
					{
						FPanelLabelPlan Plan;
						Plan.Labels = {LabelAt(1, X, Y, Width, {X - 155.0f, Y - 96.0f})};
						Plan.Taken = {Compass, About({X + 9.0f, Y - 7.0f}, 7.0f)};
						FPanelLabels Labels;
						Labels.Set(Frame, Plan, 0.0, false);
						const std::string Fault = FaultOf(Labels, Plan);
						INFO("a mark at " << X << ", " << Y << ", words " << Width << " wide");
						REQUIRE(Fault.empty());
						const bool bRoomy = Frame.Inset(20.0f).Contains(X, Y) && !Compass.Inset(-20.0f).Contains(X, Y);
						Without += bRoomy && !Labels.Place(Frame, Plan.Labels.front()) ? 1 : 0;
					}
				}
			}
			CHECK(Without == 0);
		}
		SECTION("a whole village of them, as the map turns once round and the leader walks about")
		{
			FPanelLabels Labels;
			int32 Standing = 0;
			constexpr int32 Frames = 1440;
			constexpr int32 Marks = 8;
			for (int32 Tick = 0; Tick < Frames; ++Tick)
			{
				const float Turn = static_cast<float>(Tick) * 6.2831853f / static_cast<float>(Frames);
				FPanelLabelPlan Plan;
				for (int32 Mark = 0; Mark < Marks; ++Mark)
				{
					const float Angle = Turn + static_cast<float>(Mark) * 6.2831853f / static_cast<float>(Marks);
					const FPanelPoint Out{std::cos(Angle) * 58.0f, std::sin(Angle) * 58.0f};
					Plan.Labels.push_back(LabelAt(Mark, 155.0f + Out.X, 96.0f + Out.Y, Mark % 2 == 0 ? 37.0f : 55.0f, Out));
				}
				Plan.Taken = {Compass, About({155.0f + 60.0f * std::sin(5.0f * Turn), 96.0f + 60.0f * std::sin(3.0f * Turn)}, 8.0f)};
				Labels.Set(Frame, Plan, static_cast<double>(Tick) / 60.0, false);
				const std::string Fault = FaultOf(Labels, Plan);
				INFO("frame " << Tick);
				REQUIRE(Fault.empty());
				for (const FPanelLabel& Label : Plan.Labels)
				{
					Standing += Labels.Place(Frame, Label) ? 1 : 0;
				}
			}
			// Now and then one has to wait until the leader is past.
			CHECK(Standing > Frames * Marks * 95 / 100);
		}
		SECTION("where there is no room for them they are left out")
		{
			FPanelLabelPlan Plan;
			Plan.Labels = {LabelAt(1, 155.0f, 96.0f), LabelAt(2, 60.0f, 60.0f, 500.0f)};
			Plan.Taken = {About({155.0f, 96.0f}, 60.0f)};
			FPanelLabels Labels;
			Labels.Set(Frame, Plan, 0.0, false);
			CHECK_FALSE(Labels.Place(Frame, Plan.Labels[0]));
			CHECK_FALSE(Labels.Place(Frame, Plan.Labels[1]));
		}
		SECTION("a mark at the frame's edge or past it has none")
		{
			for (const FPanelPoint At : {FPanelPoint{1.0f, 96.0f}, {155.0f, 18.0f}, {309.0f, 96.0f}, {155.0f, 174.0f}})
			{
				FPanelLabelPlan Plan;
				Plan.Labels = {LabelAt(1, At.X, At.Y)};
				FPanelLabels Labels;
				Labels.Set(Frame, Plan, 0.0, false);
				CHECK_FALSE(Labels.Place(Frame, Plan.Labels.front()));
			}
		}
	}

	TEST_CASE("The words stand on the side of their mark that leads out of the map", "[SecondScreen]")
	{
		const auto Placed = [](FPanelPoint Away, std::vector<FPanelRect> Taken = {}, std::vector<FPanelRect> Avoided = {})
		{
			FPanelLabelPlan Plan{{LabelAt(1, 155.0f, 96.0f, 40.0f, Away)}, std::move(Taken), std::move(Avoided)};
			FPanelLabels Labels;
			Labels.Set(Frame, Plan, 0.0, false);
			return Labels.Place(Frame, Plan.Labels.front()).value_or(FPanelRect());
		};
		const FPanelRect Right = Placed({1.0f, 0.0f});
		CHECK(Right.X > 155.0f + Reach);
		CHECK(std::abs(Right.MiddleY() - 96.0f) < 0.01f);
		CHECK(Placed({-30.0f, 0.0f}).Right() < 155.0f - Reach);
		CHECK(Placed({0.0f, -5.0f}).Bottom() < 96.0f - Reach);
		CHECK(Placed({0.0f, 5.0f}).Y > 96.0f + Reach);
		// Where it is all the same they stand as they are read.
		CHECK(Placed({0.0f, 0.0f}) == Right);

		// Another side where that one is taken, and also where somebody stands there, unless there is no other.
		const FPanelRect Aside = Placed({1.0f, 0.0f}, {Right});
		CHECK_FALSE(Overlap(Aside, Right));
		CHECK(Aside.Width == 40.0f);
		const FPanelRect Person = About({Right.MiddleX(), Right.MiddleY()}, 2.25f);
		CHECK_FALSE(Overlap(Placed({1.0f, 0.0f}, {}, {Person}), Person));
		CHECK(Placed({1.0f, 0.0f}, {}, {About({155.0f, 96.0f}, 60.0f)}) == Right);
	}

	TEST_CASE("The words stay on their side of a mark while they can, and go back to a better one", "[SecondScreen]")
	{
		FPanelLabels Labels;
		const auto Set = [&Labels](float X, double Seconds, std::vector<FPanelRect> Taken = {}, bool bAnew = false)
		{
			FPanelLabelPlan Plan{{LabelAt(1, X, 96.0f, 40.0f, {1.0f, 0.0f})}, std::move(Taken), {}};
			Labels.Set(Frame, Plan, Seconds, bAnew);
			const std::optional<FPanelRect> Rect = Labels.Place(Frame, Plan.Labels.front());
			REQUIRE(Rect);
			return FPanelPoint{Rect->MiddleX() - X, Rect->MiddleY() - 96.0f};
		};
		SECTION("as the map moves under them")
		{
			const FPanelPoint First = Set(100.0f, 0.0);
			for (int32 Step = 1; Step <= 100; ++Step)
			{
				const FPanelPoint Now = Set(100.0f + static_cast<float>(Step), Step / 60.0);
				REQUIRE(std::abs(Now.X - First.X) < 0.01f);
				REQUIRE(std::abs(Now.Y - First.Y) < 0.01f);
			}
			// Before the frame's edge they have to leave it.
			CHECK(Set(290.0f, 2.0).X < First.X);
		}
		SECTION("once the leader is past, but not at once")
		{
			const FPanelRect Leader = About({185.0f, 96.0f}, 8.0f);
			const FPanelPoint Aside = Set(155.0f, 0.0, {Leader});
			CHECK(std::abs(Aside.Y) > 5.0f);
			CHECK(std::abs(Set(155.0f, 0.5).Y - Aside.Y) < 0.01f);
			CHECK(std::abs(Set(155.0f, 1.5).Y) < 0.01f);
		}
		SECTION("at once when the map is looked at anew")
		{
			CHECK(std::abs(Set(155.0f, 0.0, {About({185.0f, 96.0f}, 8.0f)}).Y) > 5.0f);
			CHECK(std::abs(Set(155.0f, 0.1, {}, true).Y) < 0.01f);
		}
		SECTION("other words of the same mark are new")
		{
			Set(155.0f, 0.0);
			FPanelLabel Other = LabelAt(1, 155.0f, 96.0f);
			Other.Words = "Others";
			CHECK_FALSE(Labels.Place(Frame, Other));
			Labels.Forget();
			CHECK_FALSE(Labels.Place(Frame, LabelAt(1, 155.0f, 96.0f)));
		}
	}
}
