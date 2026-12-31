#include "Support/BattleReadyParty.h"

#include "Battle/BattleContext.h"
#include "Foundation/LittleEndian.h"
#include "Game/GameState.h"

namespace Weltall::Testing
{
	namespace
	{
		constexpr uint16 EverybodyJoined = 0x7FF;

		constexpr std::size_t CharacterRecords = 0x26C;
		constexpr std::size_t CharacterSize = 0xA4;
		constexpr std::size_t HpField = 0x4C;
		constexpr std::size_t EpField = 0x50;
		constexpr std::size_t GearField = 0xA0;

		constexpr std::size_t GearRecords = 0x978;
		constexpr std::size_t GearSize = 0xA4;
		constexpr std::size_t FuelField = 0x38;
		constexpr std::size_t GearHpField = 0x60;

		constexpr std::size_t LearnedSkills = 0x16C0;
		constexpr std::size_t LearnedSize = 0x20;
		/** The Deathblows, the Ether, the gear's of both, and its Specials. */
		constexpr std::array<std::size_t, 5> LearnedWords{0x00, 0x02, 0x04, 0x06, 0x1A};
		constexpr std::size_t ApPerTurnByte = 0x17;

		/** The game's flags word whose bit 14 opens the Deathblows of seven AP, and Infinity. */
		constexpr std::size_t TierWord = 0x22B6;
		constexpr uint16 SevenApTier = 0x4000;

		constexpr std::size_t ItemKinds = 40;
		constexpr uint8 OfEachItem = 5;

		void WriteWord(FGameState& State, std::size_t At, uint16 Word)
		{
			LittleEndian::WriteU16(State.Block(), At, Word);
		}

		void StageMember(FGameState& State, uint8 Character)
		{
			const std::size_t Record = CharacterRecords + Character * CharacterSize;
			// What they have, then the most of it.
			for (const std::size_t Half : {0u, 2u})
			{
				WriteWord(State, Record + HpField + Half, 999);
				WriteWord(State, Record + EpField + Half, 99);
			}
			if (const uint8 Gear = State.Block()[Record + GearField]; Gear < FGameState::GearCount)
			{
				const std::size_t At = GearRecords + Gear * GearSize;
				// One of them is a member's own giant form, which takes none.
				if (LittleEndian::ReadU16(State.Block(), At + FuelField + 2) != 0)
				{
					WriteWord(State, At + FuelField, 4000);
					WriteWord(State, At + FuelField + 2, 5000);
				}
				LittleEndian::WriteU32(State.Block(), At + GearHpField, 90000);
				LittleEndian::WriteU32(State.Block(), At + GearHpField + 4, 99999);
			}
			const std::size_t Skills = LearnedSkills + Character * LearnedSize;
			for (const std::size_t Word : LearnedWords)
			{
				WriteWord(State, Skills + Word, 0xFFFF);
			}
			State.Block()[Skills + ApPerTurnByte] = ReadyPartyAp;
		}
	}

	void StageReadyParty(FGameState& State, const std::array<uint8, 3>& Party)
	{
		State.SetJoinedCharacters(EverybodyJoined);
		State.SetParty(Party);
		for (const uint8 Character : Party)
		{
			if (Character < FGameState::CharacterCount)
			{
				StageMember(State, Character);
			}
		}
		for (std::size_t Item = 0; Item < ItemKinds; ++Item)
		{
			State.InventoryItems(0)[Item] = static_cast<uint8>(Item + 1);
			State.InventoryCounts(0)[Item] = OfEachItem;
		}
		WriteWord(State, TierWord, SevenApTier);
	}

	void StageLastingEnemies(FBattleContext& Context)
	{
		for (std::size_t Slot = 0; Slot < FBattleContext::PartySlotCount; ++Slot)
		{
			Context.Combatants[Slot].Hit = 0xFF;
		}
		for (std::size_t Slot = FBattleContext::PartySlotCount; Slot < FBattleContext::SlotCount; ++Slot)
		{
			FBattleCombatant& Enemy = Context.Combatants[Slot];
			Enemy.Hp = Enemy.MaxHp = 9000;
			Enemy.GearPart.Hp = Enemy.GearPart.MaxHp = 90000;
			Enemy.Defense = Enemy.EtherDefense = 0;
			Enemy.GearPart.Defense = Enemy.GearPart.EtherDefense = 0;
		}
	}
}
