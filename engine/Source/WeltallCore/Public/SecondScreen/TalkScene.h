#pragma once

#include "Foundation/Types.h"

namespace Weltall
{
	struct FEventContext;

	/** What a tick of the field left of a conversation. */
	struct FTalkMoment
	{
		/** Somebody speaks: a message window is open, and it is neither the name of the place the party stands at nor a figure over somebody's head. */
		bool bSpeaks = false;
		/**
		 * And speaks to the player: a script holds the party, somebody the player talks to or walked into has their say, or
		 * a window waits for the player's button. People also speak to themselves as the party walks by, some of them over
		 * and over.
		 */
		bool bAddressed = false;
		/** The player has the party in hand: no script holds it, and the pad walked it in this tick. */
		bool bFree = false;
		/** The player holds a direction, to walk off with it. */
		bool bWalks = false;
		/**
		 * The script of a talk or a touch is still at work, and the player waits for it rather than walk off: whoever spoke
		 * may have more to say. Most talks do not hold the party, and many take a breath between two windows.
		 */
		bool bGoesOn = false;
		/** The number of the map it was on. */
		int32 Map = 0;

		WELTALLCORE_API static FTalkMoment Of(const FEventContext& Context);
	};

	/**
	 * Whether a conversation is under way, which the second screen then shows in place of the map: from the first window
	 * that speaks to the player, through whatever its scene does between two lines (a walk, a fade, another map, a movie, a
	 * battle), until the player has had the party in hand for EndTicks with nobody speaking, for ReturnTicks where the scene has
	 * come back to the map it began on, or for PatientTicks while the talk's own script still goes on. A scene in which nothing
	 * is said is none.
	 */
	class FTalkScene
	{
	public:
		/** As long as a cutscene's end is waited for (FFieldCutscenes): scripts let go of the party for a tick or two between lines. */
		static constexpr int32 EndTicks = 8;
		/** Longer than people pause in a talk, a little over three seconds; no longer, for some of these scripts never end. */
		static constexpr int32 PatientTicks = 100;
		/** A second: back from a memory that was told on another map, the party may be let go for nearly as long before whoever told it goes on. */
		static constexpr int32 ReturnTicks = 30;

		/** Takes the field as a tick left it. */
		WELTALLCORE_API void Follow(const FTalkMoment& Moment);
		/** The game went on somewhere no conversation of the field's goes on: the world map, the title, a console started again. */
		void End() { *this = FTalkScene(); }

		bool IsUnderWay() const { return bUnderWay; }

	private:
		bool bUnderWay = false;
		/** The map the conversation began on, the one it is on, and whether it has come back to the first without a word there yet. */
		int32 FirstMap = 0;
		int32 Map = 0;
		bool bReturned = false;
		/** Ticks in a row in which the player had the party in hand and nobody spoke. */
		int32 FreeTicks = 0;
	};
}
