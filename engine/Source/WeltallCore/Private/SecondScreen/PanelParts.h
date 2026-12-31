#pragma once

#include "Foundation/Types.h"
#include "Input/PadState.h"
#include "SecondScreen/PanelCanvas.h"
#include "SecondScreen/PanelTouch.h"
#include "SecondScreen/PartyFigures.h"

#include <array>
#include <optional>
#include <span>
#include <string_view>

namespace Weltall
{
	class FGameRun;
	class FGameSession;
	class FPanelHands;

	/** The Normal Menu's commands as its orbs have them, and as the second screen's row of them does. */
	enum class EPanelCommand : uint8
	{
		Status,
		Equip,
		Items,
		Abilities,
		Gear,
		File,
		Options,
	};
	inline constexpr int32 PanelCommands = 7;

	/** What the field's page and the world map's share: the line along the top, the party and the menu's commands, drawn from the game's state. */
	namespace PanelParts
	{
		inline constexpr float TopLineHeight = 17.0f;
		inline constexpr float PartyHeight = 52.0f;
		inline constexpr float CommandsHeight = 38.0f;

		/** Where the party is, in Ink, its gold and PlayTime, in vertical blanks as the game counts it. */
		void TopLine(FPanelCanvas& Canvas, const FPanelRect& Rect, const FGameSession& Session, std::string_view Place, uint32 PlayTime, FDrawColor Ink = PanelInk::Plain);

		/** The three members side by side, each a button: zone FirstZone and up. bEnabled: it opens something now. */
		void Party(FPanelCanvas& Canvas, FPanelTouch& Touch, const FPanelRect& Rect, const std::array<FMemberFigures, 3>& Members, int32 FirstZone, bool bEnabled);

		/** The menu's commands side by side, zone FirstZone and up by EPanelCommand; no buttons where the menu cannot open now, and faint unless bLit, as Gear is while nobody has one. */
		void Commands(FPanelCanvas& Canvas, FPanelTouch& Touch, const FPanelRect& Rect, const std::array<FMemberFigures, 3>& Members, int32 FirstZone, bool bEnabled, bool bLit);

		/**
		 * A tap on one of the members or the commands drawn with these zones opens the menu on its screen, by the menu's own
		 * button: a member's on what the panel shows of them, their gear's while they ride it. False: the gesture was on neither.
		 */
		bool OpenMenu(const FPanelGesture& Gesture, int32 MemberZone, int32 CommandZone, FGameRun& Game, FPanelHands& Hands);

		/**
		 * The field's compass from above, its letter where north lies for a view turned so (4096 a turn). Light, from 1 down
		 * to 0, is how much of it there is: the less, the more is seen of what lies below.
		 */
		void Compass(FPanelCanvas& Canvas, FPanelPoint Middle, float Radius, float Turn, float Light = 1.0f);

		/** What the player's button does where the party stands on a map: the place's name, the button's picture and beside it what it does. */
		struct FDoor
		{
			/** The name in the screen's words or in the game's codes, whichever there is; neither for what has none. */
			std::string_view Name{};
			std::span<const uint8> Codes{};
			std::string_view Word{};
			EPadButton Button = EPadButton::Cross;
		};
		/**
		 * Where the button for it lies on a map shown in Area: at its foot, or at its top if Party, where the party is drawn, is
		 * down there as it comes. bAtTop has none before that, and keeps the side it came to while the party moves about.
		 */
		FPanelRect DoorRect(FPanelCanvas& Canvas, const FPanelRect& Area, const FDoor& Door, FPanelPoint Party, std::optional<bool>& bAtTop);
		void DrawDoor(FPanelCanvas& Canvas, const FPanelRect& Rect, const FDoor& Door, bool bHeld);

		/** The party on a map, as the world's small one has it: a red arrow the way Angle says (radians, 0 to the right and on round downwards), glowing. */
		void PartyArrow(FPanelCanvas& Canvas, FPanelPoint At, float Angle, float Size = 1.0f);
		/** A place on a map: a gold diamond in a black edge, as bright as Glow says (0 to 1). */
		void PlaceMark(FPanelCanvas& Canvas, FPanelPoint At, float Radius, float Glow);
	}
}
