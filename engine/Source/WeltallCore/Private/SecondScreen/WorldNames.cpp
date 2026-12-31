#include "SecondScreen/WorldNames.h"

#include <algorithm>
#include <cmath>

namespace Weltall
{
	namespace
	{
		/** The sides of a mark, the best to read first: so much of the name's own width and height away from it, right and down. */
		constexpr std::array<std::array<float, 2>, 16> NameSides{{{1.0f, 0.0f}, {-1.0f, 0.0f}, {0.0f, 1.0f}, {0.0f, -1.0f}, {1.0f, 0.5f}, {1.0f, -0.5f}, {-1.0f, 0.5f},
			{-1.0f, -0.5f}, {0.4f, 1.0f}, {-0.4f, 1.0f}, {0.4f, -1.0f}, {-0.4f, -1.0f}, {0.85f, 1.0f}, {-0.85f, 1.0f}, {0.85f, -1.0f}, {-0.85f, -1.0f}}};

		/** How far a name that stands may be covered, or be out of the chart, before it leaves its side: more than any rounding, and hardly to be seen. */
		constexpr float Slack = 1.5f;
		/** The room a name looks for about it as it takes a side, so that it does not have to leave it at the next step. */
		constexpr float WantedRoom = 3.0f;
		/** How much nearer to the party another place has to be to take a name's room. */
		constexpr float Precedence = 16.0f;
		/** The names keep clear of the chart's edge by so much. */
		constexpr float Margin = 2.0f;

		bool Overlap(const FPanelRect& A, const FPanelRect& B)
		{
			return A.X < B.Right() && B.X < A.Right() && A.Y < B.Bottom() && B.Y < A.Bottom();
		}

		float DistanceTo(const FPanelRect& Rect, FPanelPoint Point)
		{
			return std::hypot(std::max({Rect.X - Point.X, 0.0f, Point.X - Rect.Right()}), std::max({Rect.Y - Point.Y, 0.0f, Point.Y - Rect.Bottom()}));
		}

		bool Holds(const FPanelRect& Area, const FPanelRect& Rect)
		{
			return Rect.X >= Area.X && Rect.Right() <= Area.Right() && Rect.Y >= Area.Y && Rect.Bottom() <= Area.Bottom();
		}

		FPanelRect About(FPanelPoint Middle, float Reach)
		{
			return {Middle.X - Reach, Middle.Y - Reach, 2.0f * Reach, 2.0f * Reach};
		}
	}

	FPanelRect FWorldNames::Beside(const FWorldNamePlan& Plan, FPanelPoint Mark, float Width, std::size_t Side)
	{
		// Past the sides come the same again further out, beside an arrow that lies on the mark.
		const auto [Across, Down] = NameSides[Side % NameSides.size()];
		const float Reach = Plan.MarkReach + (Side < NameSides.size() ? 0.0f : Plan.ArrowReach);
		return {Mark.X + Across * (Width * 0.5f + Reach + 2.0f) - Width * 0.5f, Mark.Y + Down * (Plan.Height * 0.5f + Reach + 0.5f) - Plan.Height * 0.5f, Width, Plan.Height};
	}

	std::vector<FWorldNames::FName> FWorldNames::Set(const FWorldNamePlan& Plan)
	{
		struct FTurn
		{
			const FWorldNameMark* Mark;
			/** From the party, and what counts for the turn. */
			float Away;
			float Turn;
			bool bStood;
		};
		std::vector<FTurn> Turns;
		std::vector<FPanelRect> Full = Plan.Taken;
		Full.push_back(About(Plan.Party, Plan.ArrowReach));
		for (const FWorldNameMark& Mark : Plan.Marks)
		{
			Full.push_back(About(Mark.At, Plan.MarkReach));
			const float Away = std::hypot(Mark.At.X - Plan.Party.X, Mark.At.Y - Plan.Party.Y);
			const bool bStood = ((Standing >> Mark.Dot) & 1) != 0;
			Turns.push_back({&Mark, Away, bStood ? Away - Precedence : Away, bStood});
		}
		std::ranges::stable_sort(Turns, {}, &FTurn::Turn);

		std::vector<FName> Names;
		Standing = 0;
		for (const FTurn& Each : Turns)
		{
			const FWorldNameMark& Mark = *Each.Mark;
			if (Mark.Width <= 0.0f)
			{
				continue;
			}
			// Give: how much a name may be in the way of something else, or how much room it is to have about it, less than nothing.
			const auto IsFree = [&](std::size_t Side, float Give)
			{
				const FPanelRect Rect = Beside(Plan, Mark.At, Mark.Width, Side);
				const FPanelRect Core = Rect.Inset(Give);
				// No other mark is nearer to it than its own, or the arrow on that, or it would name that one.
				const float Own = Side < NameSides.size() ? DistanceTo(Rect, Mark.At) : DistanceTo(Rect.Inset(-Plan.ArrowReach), Plan.Party);
				return Holds(Plan.Area.Inset(Margin - Give), Rect) && std::ranges::none_of(Full, [&Core](const FPanelRect& Other) { return Overlap(Core, Other); })
					&& std::ranges::none_of(Plan.Marks, [&](const FWorldNameMark& Other) { return &Other != &Mark && DistanceTo(Rect, Other.At) < Own - Give; });
			};
			// Where it stood, close to its mark again if it can be, then on any side of it, those first with room to spare.
			uint8& Kept = Sides[static_cast<std::size_t>(Mark.Dot)];
			const bool bByArrow = Each.Away < 2.0f * Plan.ArrowReach + (Each.bStood ? Slack : 0.0f);
			const std::size_t Last = bByArrow ? 2 * NameSides.size() : NameSides.size();
			const std::size_t Close = Kept % NameSides.size();
			std::size_t Side = Last;
			if (IsFree(Close, Each.bStood && Kept == Close ? Slack : 0.0f))
			{
				Side = Close;
			}
			else if (Each.bStood && Kept < Last && IsFree(Kept, Slack))
			{
				Side = Kept;
			}
			else
			{
				for (const float Give : {-WantedRoom, 0.0f})
				{
					for (std::size_t Try = 0; Try < Last && Side == Last; ++Try)
					{
						Side = IsFree(Try, Give) ? Try : Last;
					}
				}
			}
			if (Side < Last)
			{
				Kept = static_cast<uint8>(Side);
				Standing |= 1u << Mark.Dot;
				Full.push_back(Beside(Plan, Mark.At, Mark.Width, Side));
				Names.push_back({Mark.Dot, Side});
			}
		}
		return Names;
	}
}
