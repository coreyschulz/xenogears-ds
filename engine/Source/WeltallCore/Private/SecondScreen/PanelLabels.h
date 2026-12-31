#pragma once

#include "Foundation/Types.h"
#include "SecondScreen/PanelCanvas.h"
#include "SecondScreen/PanelGeometry.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Weltall
{
	/** Words to stand beside a mark on a map. */
	struct FPanelLabel
	{
		/** What tells the mark from the map's others, from one frame to the next. */
		int32 Key = 0;
		/** The mark's middle, and how far it reaches from there to each side. */
		FPanelPoint Mark;
		float Reach = 0.0f;
		/** The way from the mark on which its words had best stand, of any length; none where it is all the same. */
		FPanelPoint Away{0.0f, 0.0f};
		std::string_view Words;
		/** The words' width at FPanelLabels::Scale. */
		float Width = 0.0f;
	};

	/** Where the marks of a map lie in a view, and what else does. */
	struct FPanelLabelPlan
	{
		/** The first ones come first where there is not room for all. */
		std::vector<FPanelLabel> Labels;
		/** What no words may cover, and what they had better not. */
		std::vector<FPanelRect> Taken;
		std::vector<FPanelRect> Avoided;
	};

	/**
	 * The words beside a map's marks, each on a side of its mark where it lies within the frame and covers nothing. There it
	 * stays while the map moves under it, for as long as it can and stands no worse than it might, and where it comes to
	 * stand anew it fades in. Words there is no room for are left out.
	 */
	class FPanelLabels
	{
	public:
		static constexpr float Scale = 0.75f;
		static constexpr float Height = FPanelCanvas::TextHeight * Scale;

		/** Another map: nothing on it was there before. */
		void Forget() { Shown.clear(); }

		/** Finds every label of a plan its side; bAnew has those that have one look for the best again. Seconds is the screen's clock. */
		void Set(const FPanelRect& Frame, const FPanelLabelPlan& Plan, double Seconds, bool bAnew);
		/** Draws those that have a side, where their marks lie now. */
		void Draw(FPanelCanvas& Canvas, const FPanelRect& Frame, std::span<const FPanelLabel> Labels) const;

		/** Where a label stands on a side of its mark, moved along it as far as Frame needs; none where Frame does not hold both. */
		static std::optional<FPanelRect> Beside(const FPanelRect& Frame, const FPanelLabel& Label, std::size_t Side);
		/** Where the label with a key stands now; none for one left out. */
		std::optional<FPanelRect> Place(const FPanelRect& Frame, const FPanelLabel& Label) const;

	private:
		struct FShown
		{
			int32 Key = 0;
			std::string Words;
			std::size_t Side = 0;
			double Since = 0.0;
		};

		const FShown* Find(const FPanelLabel& Label) const;

		std::vector<FShown> Shown;
	};
}
