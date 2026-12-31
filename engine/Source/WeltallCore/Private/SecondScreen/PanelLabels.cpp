#include "SecondScreen/PanelLabels.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <utility>

namespace Weltall
{
	namespace
	{
		/** Between a mark and its words. */
		constexpr float Gap = 2.0f;
		/** The room a label looks for about it as it takes a side, so that it does not have to leave it at the next step. */
		constexpr float WantedClear = 3.0f;
		/** Words come in from some of their light: without any they would be black, which shows on the light ground of a map. */
		constexpr double FirstLight = 0.4;
		constexpr double FadeSeconds = 0.25;
		/** How long a label stays where it had to make way for something, at the least, and how much nearer to the best another side has to be for it to move (Towards). */
		constexpr double StaySeconds = 1.0;
		constexpr float WorthMoving = 0.4f;

		/** The display's pixels to one of the screen's on the screen it is made for: the letters lie square on them. */
		constexpr float Fineness = 4.0f;

		/** The sides of a mark, the best to read first: so much of the words' own width and height, and of the mark's, right of its middle and down from it. */
		constexpr std::array<std::array<float, 2>, 12> Sides = {{{1.0f, 0.0f}, {-1.0f, 0.0f}, {0.0f, -1.0f}, {0.0f, 1.0f}, {1.0f, -0.5f}, {1.0f, 0.5f}, {-1.0f, -0.5f},
			{-1.0f, 0.5f}, {0.6f, -1.0f}, {0.6f, 1.0f}, {-0.6f, -1.0f}, {-0.6f, 1.0f}}};

		bool Overlap(const FPanelRect& A, const FPanelRect& B)
		{
			return A.X < B.Right() && B.X < A.Right() && A.Y < B.Bottom() && B.Y < A.Bottom();
		}

		FPanelRect MarkOf(const FPanelLabel& Label)
		{
			return {Label.Mark.X - Label.Reach, Label.Mark.Y - Label.Reach, 2.0f * Label.Reach, 2.0f * Label.Reach};
		}

		/** Whether a label may stand at Rect for all the Others; its own mark, which it is always beside, may be among them. */
		bool IsClear(const FPanelRect& Rect, const FPanelLabel& Label, std::span<const FPanelRect> Others)
		{
			return std::ranges::none_of(Others, [&, Own = MarkOf(Label)](const FPanelRect& Other) { return Other != Own && Overlap(Rect, Other); });
		}

		float Snapped(float At)
		{
			return std::floor(At * Fineness + 0.5f) / Fineness;
		}

		/** How much a side lies the way a label's words had best stand: 1 for all, -1 for the way against it, and 0 for each where it is all the same. */
		float Towards(const FPanelLabel& Label, std::size_t Side)
		{
			const auto [Across, Down] = Sides[Side];
			const float Length = std::hypot(Label.Away.X, Label.Away.Y) * std::hypot(Across, Down);
			return Length > 0.0f ? (Across * Label.Away.X + Down * Label.Away.Y) / Length : 0.0f;
		}

		/** The best side of all that have room for a label, those first that have it all about and cover nothing of what is to be avoided; none without room. */
		std::optional<std::size_t> BestSide(const FPanelRect& Frame, const FPanelLabel& Label, std::span<const FPanelRect> Taken, std::span<const FPanelRect> Avoided)
		{
			std::optional<std::size_t> Best;
			std::pair<int32, float> BestWorth;
			for (std::size_t Side = 0; Side < Sides.size(); ++Side)
			{
				const std::optional<FPanelRect> Rect = FPanelLabels::Beside(Frame, Label, Side);
				if (!Rect || !IsClear(*Rect, Label, Taken))
				{
					continue;
				}
				const int32 Room = (IsClear(Rect->Inset(-WantedClear), Label, Taken) ? 2 : 0) + (IsClear(*Rect, Label, Avoided) ? 1 : 0);
				const std::pair Worth(Room, Towards(Label, Side));
				if (!Best || Worth > BestWorth)
				{
					Best = Side;
					BestWorth = Worth;
				}
			}
			return Best;
		}
	}

	std::optional<FPanelRect> FPanelLabels::Beside(const FPanelRect& Frame, const FPanelLabel& Label, std::size_t Side)
	{
		const auto [Across, Down] = Sides[Side];
		FPanelRect Rect{Label.Mark.X + Across * (Label.Reach + Gap + Label.Width * 0.5f) - Label.Width * 0.5f,
			Label.Mark.Y + Down * (Label.Reach + Gap + Height * 0.5f) - Height * 0.5f, Label.Width, Height};
		if (std::abs(Across) == 1.0f)
		{
			Rect.Y = std::clamp(Rect.Y, Frame.Y, std::max(Frame.Y, Frame.Bottom() - Height));
		}
		else
		{
			Rect.X = std::clamp(Rect.X, Frame.X, std::max(Frame.X, Frame.Right() - Label.Width));
		}
		const bool bHeld = Rect.X >= Frame.X && Rect.Right() <= Frame.Right() && Rect.Y >= Frame.Y && Rect.Bottom() <= Frame.Bottom();
		return bHeld && Frame.Contains(Label.Mark.X, Label.Mark.Y) ? std::optional(Rect) : std::nullopt;
	}

	const FPanelLabels::FShown* FPanelLabels::Find(const FPanelLabel& Label) const
	{
		const auto Found = std::ranges::find_if(Shown, [&](const FShown& Of) { return Of.Key == Label.Key && Of.Words == Label.Words; });
		return Found != Shown.end() ? &*Found : nullptr;
	}

	std::optional<FPanelRect> FPanelLabels::Place(const FPanelRect& Frame, const FPanelLabel& Label) const
	{
		const FShown* const Known = Find(Label);
		return Known != nullptr ? Beside(Frame, Label, Known->Side) : std::nullopt;
	}

	void FPanelLabels::Set(const FPanelRect& Frame, const FPanelLabelPlan& Plan, double Seconds, bool bAnew)
	{
		std::vector<FPanelRect> Taken = Plan.Taken;
		std::ranges::transform(Plan.Labels, std::back_inserter(Taken), MarkOf);
		std::vector<FShown> Now;
		std::vector<const FPanelLabel*> Placed;
		const std::size_t FirstPlaced = Taken.size();
		const auto Put = [&](const FPanelLabel& Label, std::size_t Side, double Since)
		{
			Now.push_back({Label.Key, std::string(Label.Words), Side, Since});
			Placed.push_back(&Label);
			Taken.push_back(*Beside(Frame, Label, Side));
		};
		// Whoever has a side keeps it, before anyone new looks for one.
		std::vector<const FPanelLabel*> Seeking;
		for (const FPanelLabel& Label : Plan.Labels)
		{
			const FShown* const Known = bAnew ? nullptr : Find(Label);
			const std::optional<FPanelRect> Rect = Known != nullptr ? Beside(Frame, Label, Known->Side) : std::nullopt;
			if (Rect && IsClear(*Rect, Label, Taken))
			{
				Put(Label, Known->Side, Known->Since);
			}
			else
			{
				Seeking.push_back(&Label);
			}
		}
		for (const FPanelLabel* const Label : Seeking)
		{
			if (const std::optional<std::size_t> Side = BestSide(Frame, *Label, Taken, Plan.Avoided))
			{
				const FShown* const Known = Find(*Label);
				Put(*Label, *Side, Known != nullptr && Known->Side == *Side ? Known->Since : Seconds);
			}
		}
		// Whoever had to make way for the leader, or has been turned with the map, goes where they stand much better.
		for (std::size_t Index = 0; Index < Now.size(); ++Index)
		{
			FShown& Of = Now[Index];
			if (Seconds - Of.Since < StaySeconds)
			{
				continue;
			}
			FPanelRect& Rect = Taken[FirstPlaced + Index];
			const FPanelRect Own = std::exchange(Rect, FPanelRect());
			const std::optional<std::size_t> Side = BestSide(Frame, *Placed[Index], Taken, Plan.Avoided);
			const bool bMoves = Side && Towards(*Placed[Index], *Side) - Towards(*Placed[Index], Of.Side) > WorthMoving;
			Rect = bMoves ? *Beside(Frame, *Placed[Index], *Side) : Own;
			Of.Side = bMoves ? *Side : Of.Side;
			Of.Since = bMoves ? Seconds : Of.Since;
		}
		Shown = std::move(Now);
	}

	void FPanelLabels::Draw(FPanelCanvas& Canvas, const FPanelRect& Frame, std::span<const FPanelLabel> Labels) const
	{
		for (const FPanelLabel& Label : Labels)
		{
			if (const std::optional<FPanelRect> Rect = Place(Frame, Label))
			{
				const double Light = std::clamp(FirstLight + (1.0 - FirstLight) * (Canvas.Seconds() - Find(Label)->Since) / FadeSeconds, 0.0, 1.0);
				const uint8 Ink = static_cast<uint8>(PanelInk::Plain.R * Light);
				Canvas.Text(Snapped(Rect->X), Snapped(Rect->Y), Label.Words, {Ink, Ink, Ink}, EPanelAlign::Left, Scale);
			}
		}
	}
}
