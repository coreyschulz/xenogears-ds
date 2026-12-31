#pragma once

#include "Battle/BattlePartyState.h"
#include "Battle/BattleTouch.h"
#include "Foundation/Types.h"

#include <array>

namespace Weltall
{
	struct FBattleContext;

	/**
	 * What the battle asks of its player as it stands between two frames. A list counts as asked for from the moment its
	 * first window opens, the ring again from the moment a list left begins to close; the attack mode no more once its combo's
	 * end is certain, even where the rules say so only at their next step.
	 */
	WELTALLCORE_API EBattleAsk BattleAskOf(const FBattleContext& Context);

	/** Whether the rules' next step reads an answer to that: not while a window opens or closes, nor in the step a blow takes. */
	WELTALLCORE_API bool BattleListens(const FBattleContext& Context);

	/**
	 * The touch that waits for a battle's rules to listen (FBattleTouch says what becomes of it). The battle's program asks
	 * it for the event of each step of a turn while one waits, in place of the event the input step read; without one the
	 * program does not ask, and the battle runs as it does without a second screen.
	 *
	 * A choice takes the steps the buttons take: the cursor goes where it was touched in one step, which draws it there, and
	 * is confirmed in the next. So every step the rules make is one they could make for a player's thumb.
	 */
	class FBattlePendingTouch
	{
	public:
		/**
		 * The battle frames without a listener after which it is dropped: some more than the slowest window takes to open,
		 * and too few for a finger's owner to have forgotten it.
		 */
		static constexpr int32 MostFrames = 30;

		/** A touch given, between two frames; false where it is not taken. */
		WELTALLCORE_API bool Give(FBattleContext& Context, const FBattleTouch& Touch);

		bool IsWaiting() const { return Ask != EBattleAsk::Nothing; }
		/** The presses among it that the battle has not taken yet. */
		int32 PressesLeft() const { return ButtonCount; }

		/** The event for the step of the turn about to run: the player's own where a button was pressed, else what the touch comes to now. */
		WELTALLCORE_API uint8 Answer(FBattleContext& Context);

		/** A frame of the battle has run. */
		WELTALLCORE_API void Follow(const FBattleContext& Context);

		void Forget() { *this = FBattlePendingTouch{}; }

	private:
		bool GivePresses(FBattleContext& Context, const FBattleTouch& Touch);
		bool GiveAttackTarget(FBattleContext& Context, uint8 Slot);
		uint8 AnswerRing(FBattleContext& Context);
		uint8 AnswerAttack(FBattleContext& Context);
		uint8 AnswerList(FBattleContext& Context);
		uint8 AnswerCombo(FBattleContext& Context);
		uint8 AnswerTarget(FBattleContext& Context);
		/** The cursor stands where the touch puts it: the step runs without an event and shows it there, and unless that was all the touch goes on after it. */
		uint8 Moved(bool bDone);
		/** What the touch names cannot be had any more: it is dropped, with the game's sound. */
		uint8 Refuse(FBattleContext& Context);
		/** The last event of the touch, with what the input makes of a press. */
		uint8 Finish(FBattleContext& Context, uint8 Event);

		FBattleTouch::EKind Kind = FBattleTouch::EKind::Cancel;
		/** What the touch answers; Nothing while none waits. */
		EBattleAsk Ask = EBattleAsk::Nothing;
		uint8 Number = 0;
		/** The attack mode's: whom the presses are for where that is still to be chosen, and the presses left. */
		uint8 Aim = FBattleTargeting::None;
		std::array<EBattlePress, FBattleTouch::MostPresses> Buttons{};
		uint8 ButtonCount = 0;
		/** The battle's frames since it was given, or since it last did something. */
		int32 Frames = 0;
	};
}
