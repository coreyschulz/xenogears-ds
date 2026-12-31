#pragma once

#include "Battle/BattleTouch.h"
#include "Foundation/Types.h"

#include <cstddef>
#include <span>

namespace Weltall
{
	struct FBattleCommand;
	struct FBattleContext;

	/**
	 * What a member's menus offer, read without changing anything: the rules decide it as a button is pressed, this is for
	 * what stands beside them (FBattlePendingTouch, FBattlePanelReader).
	 */
	namespace BattleOffer
	{
		/** A command's place on a ring. */
		struct FRingPlace
		{
			/** A command nothing switches off. */
			static constexpr int32 Always = -1;

			EBattleRingCommand Command = EBattleRingCommand::Attack;
			/** The menu's state with its cursor on it, and on the items of the other ring (its own again for a command on one ring). */
			uint8 State = 0;
			uint8 OtherState = 0;
			/** Its number among those that can be switched off (FBattlePartyInput::Disabled). */
			int32 Number = Always;
			/** Its word among the HUD's pictures for a member's rings. */
			int32 Picture = 0;
		};

		/** The seven commands on the two rings on foot or in a gear, the inner ring's first. */
		std::span<const FRingPlace> Ring(bool bInGear);
		/** Which stands on; none for a state that is no ring's. */
		const FRingPlace* PlaceOf(uint8 MenuState);
		const FRingPlace* PlaceOf(bool bInGear, EBattleRingCommand Command);
		/** It is not switched off; and Attack and Combo have somebody to go to. */
		bool IsOffered(const FBattleContext& Context, uint8 Slot, const FRingPlace& Place);

		/** Bit Number of a word of the learned, counted from the highest. */
		constexpr bool HasLearned(uint16 Word, int32 Number) { return Number >= 0 && Number < 16 && (Word & (0x8000u >> Number)) != 0; }
		/** A word of what the member in Slot has learned (GameStateLayout::Skills), as the rules read it; 0 for no member's. */
		uint16 Learned(const FBattleContext& Context, uint8 Slot, std::size_t Field);

		/** The commands of a list's entries: the Ether list's on foot and in a gear, a gear's Specials. */
		inline constexpr int32 EtherEntries = 16;
		inline constexpr int32 ItemEntries = 48;
		inline constexpr int32 SpecialEntries = 4;
		const FBattleCommand& EtherCommand(const FBattleContext& Context, uint8 Slot, uint8 Entry);
		const FBattleCommand& SpecialCommand(const FBattleContext& Context, uint8 Slot, uint8 Entry);
		/** The list has the entry; whether the EP or the fuel are enough is another matter. */
		bool HasEther(const FBattleContext& Context, uint8 Slot, uint8 Entry);
		bool HasSpecial(const FBattleContext& Context, uint8 Slot, uint8 Entry);

		/** A targeting word's low bits: whom of a side the ability reaches. */
		inline constexpr uint16 ReachMask = 0xF;
		inline constexpr uint16 TakesAll = 1;
		inline constexpr uint16 TakesGroup = 2;
		/** The target selector would find somebody for a list's targeting word; without anybody it goes back to the list at once. */
		bool HasTarget(const FBattleContext& Context, uint16 Word);

		/** How surely an entry of the Ether list works, in percent, for the one member whose may fail; NoChance for any other's. */
		inline constexpr int32 NoChance = -1;
		int32 EtherChance(const FBattleContext& Context, uint8 Slot, uint8 Entry);

		/** The attack mode's button as the menus' events number it. */
		uint8 EventOf(EBattlePress Press);
		/** The shots left in the gun a button fires, for the member who has guns; NoGun for any other button. */
		inline constexpr int32 NoGun = -1;
		int32 ShotsLeft(const FBattleContext& Context, uint8 Slot, EBattlePress Press);
		/** The ammunition in that gun, by its number among the weapons; 0 for none, and for a button that fires no gun. */
		uint8 AmmunitionIn(const FBattleContext& Context, uint8 Slot, EBattlePress Press);

		/** Where a member's attack stands, or would after some presses more: what is left to pay with, and what was pressed. */
		struct FAttack
		{
			/** The first press of a gear that began in Infinity, which has none. */
			static constexpr uint8 NoPress = 0xFF;

			uint8 Slot = 0;
			bool bInGear = false;
			/** AP on foot, fuel in a gear. */
			int32 Left = 0;
			/** A gear's: the level the turn began at, whether the target is in a gear too, the press a second one would follow. */
			uint8 Level = 0;
			bool bAgainstGear = false;
			uint8 First = NoPress;
			/** No press can follow. */
			bool bOver = false;
		};

		/** Whom the acting member's next press is for as the attack mode stands: its cursor's target once it is open and until the first press. */
		uint8 AttackTarget(const FBattleContext& Context);
		/** The attack as it stands, aimed at Target. */
		FAttack AttackOf(const FBattleContext& Context, uint8 Slot, uint8 Target);

		/** The gears' attacks by their places in FBattleProgramTables::GearAttacks: the three buttons' own, the three that can follow each, Infinity's three. */
		constexpr uint8 FollowUp(EBattlePress First, EBattlePress Second) { return static_cast<uint8>((static_cast<uint8>(First) + 1) * 3 + static_cast<uint8>(Second)); }
		constexpr uint8 InfinityAttack(EBattlePress Press) { return static_cast<uint8>(12 + static_cast<uint8>(Press)); }
		/** The member has learned the one at that place. */
		bool HasGearAttack(const FBattleContext& Context, uint8 Slot, uint8 At);

		struct FPress
		{
			int32 Cost = 0;
			/** Neither the buttons nor what was learned forbid it, and there is enough left to pay it. */
			bool bPossible = false;
		};

		/** What a press more would be. */
		FPress NextPress(const FBattleContext& Context, const FAttack& Attack, EBattlePress Press);
		/** The attack after it, no blow struck: whether it finishes a Deathblow on foot is not looked at. */
		FAttack After(const FAttack& Attack, EBattlePress Press, const FPress& Taken);

		/** The member's one press on foot takes all the AP for a whole combo (FBattleContext::IsStoryId). */
		bool IsWholeCombo(const FBattleContext& Context, uint8 Slot);
		/** The gear's combo is over though its rules say so only at their next step: nothing learned can follow at its level, or the target has fallen. */
		bool IsGearComboDone(const FBattleContext& Context, uint8 Slot);
	}
}
