#pragma once

#include "Foundation/Types.h"

#include <initializer_list>
#include <optional>

namespace Weltall
{
	/** A place on the menus' 320 x 224 screen. */
	struct FMenuPoint
	{
		int32 X = 0;
		int32 Y = 0;

		bool operator==(const FMenuPoint&) const = default;
	};

	/** A finger drawn along over a menu: where it was put down, and how far it went since it was last asked about. */
	struct FMenuPull
	{
		FMenuPoint From;
		int32 ByX = 0;
		int32 ByY = 0;
	};

	/**
	 * What a menu's screen does that no place on it stands for: the display that is touched has buttons of its own for those
	 * the screen shown has (FMenuFrame::Deeds), each doing what one of the controller's would.
	 */
	enum class EMenuDeed : uint8
	{
		Back,
		Accept,
		/** The member, the gear, the page or the pair of cards before this one, and after. */
		Previous,
		Next,
		/** The other of a member's two pages. */
		Turn,
		/** The things carried put in order. */
		Sort,
		/** The party put in another order; in the story's again; the member chosen in its other looks. */
		Arrange,
		StoryOrder,
		Look,
		/** The page where another of what the screen offers is chosen, which its words name the Menu button for. */
		Choose,
		/** One less and one more, of something bought or sold or of a setting's value. */
		Less,
		More,
		/** A key taken from a button, and the keys of two changed with one another. */
		Clear,
		Swap,
		/** A name's last letter taken back, and the name taken as it stands. */
		Erase,
		Done,
		Count,
	};

	/** Some of them, a bit each. */
	using FMenuDeeds = uint16;
	static_assert(static_cast<uint32>(EMenuDeed::Count) <= 16);

	constexpr FMenuDeeds MenuDeeds(std::initializer_list<EMenuDeed> Deeds)
	{
		FMenuDeeds Bits = 0;
		for (const EMenuDeed Deed : Deeds)
		{
			Bits = static_cast<FMenuDeeds>(Bits | 1u << static_cast<uint32>(Deed));
		}
		return Bits;
	}

	/** What can be done with a row of settings: its value taken a step down or up, and what it names opened or run. */
	constexpr FMenuDeeds RowDeeds(bool bLess, bool bMore, bool bRuns)
	{
		return static_cast<FMenuDeeds>((bLess ? MenuDeeds({EMenuDeed::Less}) : 0) | (bMore ? MenuDeeds({EMenuDeed::More}) : 0) | (bRuns ? MenuDeeds({EMenuDeed::Accept}) : 0));
	}

	/** A screen of the Normal Menu asked for from outside it, which it opens on and closes with. */
	struct FMenuWish
	{
		/** The command of its arc, counted from the bottom: 1 File, 2 Gear, 3 Abilities, 4 Items, 5 Equip, 6 Status, 7 Options. */
		int32 Command = 0;
		/** The character the screen shows first; none: the party's first. */
		std::optional<uint8> Character = std::nullopt;
	};

	/**
	 * The fingers on a display that shows the menus, in the pixels of the menus' screen. What a finger did is given once, to
	 * the menu's next frame: a screen that has nothing at the place lets it pass, so nothing done during a transition is
	 * found by the screen after it.
	 */
	class IMenuTouch
	{
	public:
		virtual ~IMenuTouch() = default;

		/** Whether there is such a display now. */
		virtual bool IsThere() const { return true; }
		/** Where a finger tapped since the last call. */
		virtual std::optional<FMenuPoint> TakeTap() = 0;
		/** The finger drawn along since the last call. */
		virtual std::optional<FMenuPull> TakePull() = 0;
		/** The display's own button pressed since the last call. */
		virtual std::optional<EMenuDeed> TakeDeed() = 0;
		/** Nothing moves by the last pull, or moves no further: one that goes on by itself is over. */
		virtual void EndPull() {}
		/** Where a finger that was drawn along was lifted since the last call. */
		virtual std::optional<FMenuPoint> TakeLetGo() { return std::nullopt; }
		/** Where a finger rests on the menu now, the last put down of several; none while none does. Asking takes nothing. */
		virtual std::optional<FMenuPoint> Finger() const { return std::nullopt; }
	};
}
