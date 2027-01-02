#include "Game/CharacterSkills.h"

#include "Foundation/LittleEndian.h"
#include "Game/GameState.h"
#include "Game/GameStateLayout.h"

#include <algorithm>
#include <array>

namespace Weltall
{
	namespace
	{
		constexpr uint16 UpperTierOpen = 0x4000;
		constexpr uint16 CountedAsNothing = 0xFFFF;
		constexpr uint32 Whole = 100;
	}

	uint16 LearnableDeathblowMask(uint8 Character, std::span<const uint8> GrowthTable)
	{
		const std::size_t Start = Character * CharacterSkills::GrowthRecordSize + CharacterSkills::DeathblowLevels;
		if (Start + CharacterSkills::DeathblowCount > GrowthTable.size())
		{
			return 0;
		}
		const auto Levels = GrowthTable.subspan(Start, CharacterSkills::DeathblowCount);
		const auto Count = std::find(Levels.begin(), Levels.end(), uint8{0xFF}) - Levels.begin();
		return static_cast<uint16>(0xFFFFu << (16 - Count));
	}

	uint16 TeachableDeathblowMask(uint8 Character, int32 Level, uint16 Learned, bool bUpperTierOpen, bool bLevels, std::span<const uint8> GrowthTable)
	{
		const uint16 Listed = LearnableDeathblowMask(Character, GrowthTable);
		const std::size_t Levels = Character * CharacterSkills::GrowthRecordSize + CharacterSkills::DeathblowLevels;
		const int32 Limit = bUpperTierOpen ? CharacterSkills::DeathblowCount : CharacterSkills::FirstUpperTier;
		uint16 Teachable = 0;
		for (int32 Number = 0; Number < Limit; ++Number)
		{
			const uint16 Bit = static_cast<uint16>(0x8000u >> Number);
			if ((Learned & Bit) != 0)
			{
				continue;
			}
			if ((Listed & Bit) == 0 || (bLevels && Level < GrowthTable[Levels + static_cast<std::size_t>(Number)]))
			{
				break;
			}
			Teachable = static_cast<uint16>(Teachable | Bit);
		}
		return Teachable;
	}

	bool IsDeathblowLearned(const FGameState& State, int32 Character, int32 Deathblow)
	{
		using namespace GameStateLayout;
		const uint16 Learned = LittleEndian::ReadU16(State.Block(), LearnedSkillsOffset + static_cast<std::size_t>(Character) * LearnedSkillsSize + Skills::Deathblows);
		return (Learned & (0x8000u >> Deathblow)) != 0;
	}

	bool IsUpperDeathblowTierOpen(const FGameState& State)
	{
		return (LittleEndian::ReadU16(State.Block(), GameStateLayout::StoryFlagsOffset) & UpperTierOpen) != 0;
	}

	uint32 DeathblowPercent(const FGameState& State, int32 Character, int32 Deathblow, std::span<const uint8> GrowthTable)
	{
		using namespace GameStateLayout;
		std::array<uint16, CharacterSkills::AttackCounters> Counters{};
		for (std::size_t Counter = 0; Counter < Counters.size(); ++Counter)
		{
			Counters[Counter] = LittleEndian::ReadU16(State.Block(), CharacterOffset(static_cast<std::size_t>(Character)) + Character::DeathblowCounters + Counter * 2);
		}
		return DeathblowPercent(Counters, IsUpperDeathblowTierOpen(State), Character, Deathblow, GrowthTable);
	}

	uint32 DeathblowPercent(std::span<const uint16, CharacterSkills::AttackCounters> Counters, bool bUpperTierOpen, int32 Character, int32 Deathblow,
		std::span<const uint8> GrowthTable)
	{
		if (Deathblow >= CharacterSkills::FirstUpperTier && !bUpperTierOpen)
		{
			return 0;
		}
		const std::size_t Thresholds = static_cast<std::size_t>(Character) * CharacterSkills::GrowthRecordSize + static_cast<std::size_t>(Deathblow) * Counters.size() * 2;
		uint32 Sum = 0;
		uint32 Counted = 0;
		for (std::size_t Counter = 0; Counter < Counters.size(); ++Counter)
		{
			const std::size_t At = Thresholds + Counter * 2;
			const uint32 Threshold = At + 2 <= GrowthTable.size() ? LittleEndian::ReadU16(GrowthTable, At) : 0;
			const uint32 Value = Counters[Counter];
			if (Threshold == 0)
			{
				continue;
			}
			if (Value != 0 && Threshold != CountedAsNothing)
			{
				Sum += std::min(Whole, Value * Whole / Threshold);
			}
			++Counted;
		}
		return Counted == 0 ? 0 : Sum / Counted;
	}
}
