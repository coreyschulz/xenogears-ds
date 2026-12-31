#pragma once

#include "Foundation/Types.h"

#include <array>

namespace Weltall
{
	class FGameState;
	struct FBattleContext;
}

namespace Weltall::Testing
{
	/** The AP of a turn of theirs. */
	inline constexpr uint8 ReadyPartyAp = 7;

	/**
	 * The party's three places, 0xFF for nobody: everything learned, full of HP and EP, their gears of HP and fuel, the
	 * Deathblows of seven AP and Infinity open, and the first forty items carried, five of each.
	 */
	void StageReadyParty(FGameState& State, const std::array<uint8, 3>& Party);

	/** In a battle set up: enemies whom every blow hurts and none fells, and a party who do not miss them. */
	void StageLastingEnemies(FBattleContext& Context);
}
