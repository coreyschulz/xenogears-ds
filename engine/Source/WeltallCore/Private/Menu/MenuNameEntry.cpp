#include "Menu/MenuNameEntry.h"

#include <algorithm>
#include <cstdlib>

namespace Weltall
{
	namespace
	{
		bool Contains(const FScreenRect& Rect, FMenuPoint At)
		{
			return At.X >= Rect.X && At.X < Rect.X + Rect.Width && At.Y >= Rect.Y && At.Y < Rect.Y + Rect.Height;
		}
	}

	const FMenuNameCell* FMenuNameEntry::CellAt(FMenuPoint At) const
	{
		if (!Contains(Letters, At) || RowHeight <= 0)
		{
			return nullptr;
		}
		const int32 On = std::min((At.Y - Letters.Y) / RowHeight, Rows - 1);
		const FMenuNameCell* Nearest = nullptr;
		const FMenuNameCell* Empty = nullptr;
		int32 Least = Reach;
		int32 LeastEmpty = Reach;
		for (const FMenuNameCell& Cell : Cells)
		{
			if (Cell.Row != On)
			{
				continue;
			}
			if (Cell.Middle == At)
			{
				return &Cell;
			}
			const bool bEmpty = Cell.Kind == FMenuNameCell::EKind::Space;
			// "End" is written on past its cell.
			const int32 Away = Cell.Kind == FMenuNameCell::EKind::End && At.X >= Cell.Middle.X ? 0 : std::abs(At.X - Cell.Middle.X);
			int32& Closest = bEmpty ? LeastEmpty : Least;
			if (Away < Closest)
			{
				Closest = Away;
				(bEmpty ? Empty : Nearest) = &Cell;
			}
		}
		return Nearest != nullptr ? Nearest : Empty;
	}

	std::optional<int32> FMenuNameEntry::PlaceAt(FMenuPoint At) const
	{
		if (!Contains(Line, At) || Edges.empty())
		{
			return std::nullopt;
		}
		const auto Nearest = std::ranges::min_element(Edges, {}, [&At](int32 Edge) { return std::abs(Edge - At.X); });
		return static_cast<int32>(Nearest - Edges.begin());
	}
}
