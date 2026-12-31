#pragma once

#include "Foundation/Types.h"

#include <array>
#include <string>

namespace Weltall
{
	class FGameSession;
	class FGameState;

	/** A member of the party as the menus know them, from the game's state: true outside a battle, which keeps its own (FBattleContext). */
	struct FMemberFigures
	{
		static constexpr uint8 Nobody = 0xFF;

		/** The character's number, Nobody for an empty place. */
		uint8 Character = Nobody;
		std::string Name;
		int32 Level = 0;
		int32 Hp = 0;
		int32 MaxHp = 0;
		int32 Ep = 0;
		int32 MaxEp = 0;
		int32 ExpToNext = 0;

		/** Their gear: its number, Nobody for none. */
		uint8 Gear = Nobody;
		std::string GearName;
		int32 GearHp = 0;
		int32 GearMaxHp = 0;
		int32 Fuel = 0;
		int32 MaxFuel = 0;
		/** They ride it now. */
		bool bRides = false;

		bool IsThere() const { return Character != Nobody; }
		bool HasGear() const { return Gear != Nobody; }
	};

	/** The party in the order the player keeps it in. */
	std::array<FMemberFigures, 3> PartyFiguresOf(const FGameSession& Session);

	/** What the message font writes for one of the game's names (FGameState::Name), as UTF-8. */
	std::string GameNameText(const FGameSession& Session, int32 Index);
}
