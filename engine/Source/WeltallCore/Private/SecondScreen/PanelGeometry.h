#pragma once

#include "Foundation/Types.h"

namespace Weltall
{
	/** A point of the second screen. */
	struct FPanelPoint
	{
		float X = 0.0f;
		float Y = 0.0f;
	};

	/** A rectangle of the second screen, in its pixels (FSecondScreen::Size) or parts of them. */
	struct FPanelRect
	{
		float X = 0.0f;
		float Y = 0.0f;
		float Width = 0.0f;
		float Height = 0.0f;

		constexpr float Right() const { return X + Width; }
		constexpr float Bottom() const { return Y + Height; }
		constexpr float MiddleX() const { return X + Width * 0.5f; }
		constexpr float MiddleY() const { return Y + Height * 0.5f; }

		constexpr bool Contains(float AtX, float AtY) const { return AtX >= X && AtX < Right() && AtY >= Y && AtY < Bottom(); }

		/** Smaller by as much on every side; larger for a negative one. */
		constexpr FPanelRect Inset(float By) const { return {X + By, Y + By, Width - 2.0f * By, Height - 2.0f * By}; }
		constexpr FPanelRect Moved(float ByX, float ByY) const { return {X + ByX, Y + ByY, Width, Height}; }

		/** Cuts a strip off one side and returns it, what is left staying: a page's layout, from the outside in. */
		constexpr FPanelRect TakeTop(float Size)
		{
			const FPanelRect Strip{X, Y, Width, Size};
			Y += Size;
			Height -= Size;
			return Strip;
		}
		constexpr FPanelRect TakeBottom(float Size)
		{
			Height -= Size;
			return {X, Y + Height, Width, Size};
		}
		constexpr FPanelRect TakeLeft(float Size)
		{
			const FPanelRect Strip{X, Y, Size, Height};
			X += Size;
			Width -= Size;
			return Strip;
		}
		constexpr FPanelRect TakeRight(float Size)
		{
			Width -= Size;
			return {X + Width, Y, Size, Height};
		}

		/** Cell Index of Count as wide as each other, side by side with Gap between them. */
		constexpr FPanelRect Column(int32 Index, int32 Count, float Gap) const
		{
			const float Each = (Width - Gap * static_cast<float>(Count - 1)) / static_cast<float>(Count);
			return {X + (Each + Gap) * static_cast<float>(Index), Y, Each, Height};
		}
		/** The same one above the other. */
		constexpr FPanelRect Row(int32 Index, int32 Count, float Gap) const
		{
			const float Each = (Height - Gap * static_cast<float>(Count - 1)) / static_cast<float>(Count);
			return {X, Y + (Each + Gap) * static_cast<float>(Index), Width, Each};
		}

		bool operator==(const FPanelRect&) const = default;
	};
}
