#pragma once

#include "Foundation/Types.h"

namespace Weltall
{
	/** How the player has the second display, where the device has one or a desktop a second window. */
	struct FSecondScreenOptions
	{
		/** The second display is drawn to; off, the first shows everything, as a console's one screen does. */
		bool bShown = true;
		/** What the second display shows leaves the first: the battle's HUD, the compass, the world map's small map. */
		bool bClearsFirst = true;
		/** What the party does not know of its enemies is told: their HP, what they are weak to, what they leave. */
		bool bEnemyDetails = false;
		/** The attack mode lists the Deathblows that a member could learn now, greyed, beside those they know. */
		bool bDeathblowGuide = false;
		/** The display dims once the player has neither touched it nor pressed a button for a while. */
		bool bDims = true;
		/** A tap on it is heard as the menus' own buttons are. */
		bool bSounds = true;

		bool operator==(const FSecondScreenOptions&) const = default;
	};
}
