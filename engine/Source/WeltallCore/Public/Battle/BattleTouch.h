#pragma once

#include "Foundation/Types.h"

#include <array>
#include <span>

namespace Weltall
{
	/** What a battle asks of its player at the moment. */
	enum class EBattleAsk : uint8
	{
		/** Nothing: the waits run, somebody acts, or a window is on its way. */
		Nothing,
		/** A command of the acting member's ring. */
		Ring,
		/** The attack mode: Weak, Strong or Fierce, and until the first of them is taken whom they are for. */
		Attack,
		/** A row of the Ether list, of the items, of a gear's Specials. */
		EtherList,
		ItemList,
		Specials,
		/** The Combo menu: Deathblows for the stored AP, one after another, then the word to go. */
		Combo,
		/** Whom the Ether, the item, the Special or the queued Deathblows are for. */
		Target,
		/** The confirm button, to go on: the message of a battle's event has been read, or a page of the result. */
		PressOn,
	};

	/** The commands of the two rings, which are other ones in a gear. */
	enum class EBattleRingCommand : uint8
	{
		Attack,
		/** Both rings have it: the same list. */
		Item,
		/** On foot. */
		Guard,
		Ether,
		/** On foot: the stored AP's Deathblows. */
		Combo,
		Escape,
		/** On foot: into the gear. */
		Board,
		/** In a gear: fuel, and on guard; for the member who fights as a giant instead of in a gear on guard alone. */
		Charge,
		/** In a gear: on, or off again. */
		Booster,
		/** In a gear: its Specials. */
		Special,
	};

	/** The attack mode's three buttons. */
	enum class EBattlePress : uint8
	{
		Weak,
		Strong,
		Fierce,
	};

	/**
	 * What a finger asks of the battle: made by one of the functions here, handed to FGameRun::TouchBattle.
	 *
	 *     Game.TouchBattle(FBattleTouch::Command(EBattleRingCommand::Attack));
	 *
	 * Each is an answer to what the battle asks (EBattleAsk; FBattlePanelFigures::Ask says it) and does what the same choice
	 * does when it is made with the buttons: by the game's own rules, with its own sounds, its cursor on the first screen
	 * going to what was touched. The page has nothing to play or to undo.
	 *
	 * TouchBattle returns whether the touch was taken. It is not when the battle asks something else by now or is paused,
	 * which is silent, nor when what it names cannot be had (a command switched off, a Deathblow the AP does not reach), which
	 * the game's sound for a refusal tells.
	 *
	 * A touch that was taken is carried out as soon as the battle's rules listen, mostly within the next frame or two: a
	 * window still opening or a blow on its way makes it wait. It is dropped if the battle comes to ask something else
	 * meanwhile, if the turn ends, if the player's own buttons answer first, or after half a second of the battle's time; it
	 * never lives into another turn. One waits at a time and a newer one takes its place, but for the attack mode's: a
	 * target and the presses after it, or one press after another, go together, so fingers may be quicker than the blows.
	 *
	 * PressOn has no touch: that is the confirm button, pressed as a thumb would (FPanelHands), as the pause is Start.
	 */
	struct FBattleTouch
	{
		/** The most presses a turn can hold. */
		static constexpr std::size_t MostPresses = 7;

		/** Ring: a command, FBattlePanelCommand::Command. Guard, Escape, Board, Charge and Booster end the turn. */
		WELTALLCORE_API static FBattleTouch Command(EBattleRingCommand Which);

		/** Attack: one press, after those that still wait. One the game refuses costs nothing but takes those behind it with it. */
		WELTALLCORE_API static FBattleTouch Press(EBattlePress Which);

		/**
		 * Attack: a run of presses, made to be a whole Deathblow's or what is left of one (FBattlePanelDeathblow::Left): one
		 * after another as the battle listens, in place of any that still wait. Not taken unless the AP, or the gear's level
		 * and fuel, are enough for all of it; the rest is dropped where the run is broken: by a press the game refuses, by the
		 * end of the combo, by a press of the player's own in between.
		 */
		WELTALLCORE_API static FBattleTouch Presses(std::span<const EBattlePress> Run);

		/** Attack, before the first press: whom it is for (FBattlePanelTarget::Slot). The battle's cursor and camera go there. */
		WELTALLCORE_API static FBattleTouch AttackTarget(uint8 Slot);

		/**
		 * EtherList, ItemList or Specials, which List names: a row chosen (FBattlePanelRow::Entry), so that the battle asks
		 * for its target next. One that cannot be used (FBattlePanelRow::bUsable) is refused by the game, its cursor on it.
		 */
		WELTALLCORE_API static FBattleTouch Row(EBattleAsk List, uint8 Entry);
		/** The same, but the game's cursor only goes there, and its help stands on the first screen. */
		WELTALLCORE_API static FBattleTouch PointAtRow(EBattleAsk List, uint8 Entry);

		/** Combo: a Deathblow for the end of the queue (FBattlePanelRow::Entry). */
		WELTALLCORE_API static FBattleTouch ComboCell(uint8 Cell);
		/** Combo: the queue is complete, and the battle asks for its target next. With an empty queue it leaves the menu, as the game does. */
		WELTALLCORE_API static FBattleTouch ComboGo();

		/** Target: whom it is for, chosen and confirmed (FBattlePanelTarget::Slot). Where it takes everybody any of them will do, where a group any of the group. */
		WELTALLCORE_API static FBattleTouch Target(uint8 Slot);
		/** The same, but the battle's cursor and camera only go there. */
		WELTALLCORE_API static FBattleTouch PointAtTarget(uint8 Slot);

		/**
		 * The cancel button, where From is asked: from a list or the Combo menu to the ring, from a target to where it was
		 * asked from. In the Combo menu it takes the queue's last Deathblow back while there is one; in the attack mode it
		 * ends the turn once a blow has been struck (FBattlePanelAttack::bCancelEndsTurn). The ring has nothing to go back to.
		 */
		WELTALLCORE_API static FBattleTouch Cancel(EBattleAsk From);

		/** Which of the functions above made it; what follows is what they were given. */
		enum class EKind : uint8
		{
			Command,
			Press,
			Presses,
			AttackTarget,
			Row,
			PointAtRow,
			ComboCell,
			ComboGo,
			Target,
			PointAtTarget,
			Cancel,
		};

		EKind Kind = EKind::Cancel;
		/** What it answers. */
		EBattleAsk Ask = EBattleAsk::Nothing;
		/** The command, the slot, the row or the cell. */
		uint8 Number = 0;
		std::array<EBattlePress, MostPresses> Buttons{};
		uint8 ButtonCount = 0;
	};
}
