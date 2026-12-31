#pragma once

#include "Foundation/Types.h"
#include "SecondScreen/PanelCanvas.h"

#include <array>
#include <cstddef>
#include <vector>

namespace Weltall
{
	/** A place's mark on a chart of the world, and how large its name is. */
	struct FWorldNameMark
	{
		/** The place's dot (0 to 31), which tells it from the others from one frame to the next. */
		int32 Dot = 0;
		FPanelPoint At;
		/** Nothing for a place without a name, whose mark the others' names keep clear of all the same. */
		float Width = 0.0f;
	};

	/** What lies on a chart of the world where its places' names are to stand. */
	struct FWorldNamePlan
	{
		FPanelRect Area;
		/** The names' height; how far a mark reaches from its middle to each side, and the party's arrow from where the party is. */
		float Height = 0.0f;
		float MarkReach = 0.0f;
		float ArrowReach = 0.0f;
		FPanelPoint Party;
		std::vector<FWorldNameMark> Marks;
		/** What else no name may cover. */
		std::vector<FPanelRect> Taken;
	};

	/**
	 * Which of the places' names there is room for on a chart of the world, and on which side of its mark each stands: the
	 * places nearest the party come first. A name that stands keeps its side while next to nothing covers it there, and its
	 * turn until another place is clearly nearer, so that none comes and goes as the chart moves under it.
	 */
	class FWorldNames
	{
	public:
		/** Another world: no name stands on it yet. */
		void Forget() { Standing = 0; }

		struct FName
		{
			int32 Dot = 0;
			std::size_t Side = 0;
		};
		std::vector<FName> Set(const FWorldNamePlan& Plan);

		/** Where a name of a width stands on a side of its mark; Plan gives the sizes. */
		static FPanelRect Beside(const FWorldNamePlan& Plan, FPanelPoint Mark, float Width, std::size_t Side);

	private:
		/** The side each place's name stood on last, by its dot, and a bit for each that stood in the frame before. */
		std::array<uint8, 32> Sides{};
		uint32 Standing = 0;
	};
}
