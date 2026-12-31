#pragma once

#include "Menu/MenuTouch.h"

#include <optional>
#include <utility>

namespace Weltall::Testing
{
	/** The fingers of a test on a display that shows the menus: each is there to take once. */
	class FMenuFingers final : public IMenuTouch
	{
	public:
		std::optional<FMenuPoint> TakeTap() override { return std::exchange(Tap, std::nullopt); }
		std::optional<FMenuPull> TakePull() override { return std::exchange(Pull, std::nullopt); }
		std::optional<EMenuDeed> TakeDeed() override { return std::exchange(Deed, std::nullopt); }
		void EndPull() override { ++PullsEnded; }
		std::optional<FMenuPoint> TakeLetGo() override { return std::exchange(LetGo, std::nullopt); }
		std::optional<FMenuPoint> Finger() const override { return Rests; }

		std::optional<FMenuPoint> Tap;
		std::optional<FMenuPull> Pull;
		std::optional<EMenuDeed> Deed;
		/** Where one that was drawn along is lifted. */
		std::optional<FMenuPoint> LetGo;
		/** One that stays where it is until the test moves it. */
		std::optional<FMenuPoint> Rests;
		/** How often the menu said that a pull moves nothing. */
		int32 PullsEnded = 0;
	};
}
