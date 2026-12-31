#pragma once

#include "Foundation/Types.h"

#include <utility>
#include <vector>

namespace Weltall
{
	class FEventScripts;
	class FEventVariables;
	struct FEventContext;
	struct FFieldMessages;
	struct FFieldMessageWindow;

	/** What a place on a field map is to the player. */
	enum class EFieldMark : uint8
	{
		/** A door or the map's edge: another map lies behind it. */
		Exit,
		/** The way out to the world map. */
		WorldMap,
		/** The menu opens there to save. */
		Save,
		Shop,
		GearShop,
		/** Something to pick up, gone from the map once taken. */
		Find,
	};

	/** A stretch of a map between lines along its axes, in the world's units; a side without a line is open. */
	struct FFieldStretch
	{
		static constexpr int32 Open = 0x10000;

		int32 Left = -Open;
		int32 Right = Open;
		int32 Near = -Open;
		int32 Far = Open;

		bool operator==(const FFieldStretch&) const = default;
	};

	/** A place of a field map that its scripts do something at, known by what they do: the maps themselves list none. */
	struct FFieldMark
	{
		static constexpr int32 None = -1;

		EFieldMark Kind = EFieldMark::Exit;
		/** The actor whose script it is; None for an area the leader steps into. */
		int32 Actor = None;
		/** The area, by its number among the map's (FEventContext::Zones); None for an actor's. */
		int32 Zone = None;
		/** Whether the area is asked for at its own height only, that of its first corner, and not on every storey over and under it. */
		bool bOneStorey = false;
		/**
		 * The map an exit leads to and the entrance there; None where a script works it out. A way out to the world map has
		 * no map, and the entrance there bears the number of the name the world map has for the place left (FWorldMapTrigger).
		 */
		int32 Map = None;
		int32 Entrance = None;
		/**
		 * The message that names a way out to the party standing at it, before the player's button takes them through: a city
		 * seen from above has one at each of its doors, letters without a window around them. None for one without.
		 */
		int32 Label = None;
		/** Where the scripts ask for the leader's own place, with neither an actor nor an area: what they ask for. */
		FFieldStretch Stretch{};
		/** As the story stands now. What is known of an exit that is shut may be another time's. */
		bool bOpen = true;
	};

	/** The marks of a map, and the variables of the story they were judged by: the address of each and what it held. */
	struct FFieldMarks
	{
		std::vector<FFieldMark> Marks;
		std::vector<std::pair<uint32, uint16>> JudgedBy;

		/** Whether the story has moved on since, so that they are to be found again. */
		bool AreStale(const FEventVariables& Story) const;
	};

	/**
	 * The marks of a map: every actor's talk and touch scripts and every area's script followed as far as what they do for a
	 * player who comes there, to a battle or a film. Story says which ways the scripts go now, and where the party is taken
	 * after people have talked is a scene of its own to tell; without it they are followed wherever they may go, into scenes too.
	 */
	FFieldMarks FindFieldMarks(const FEventScripts& Scripts, const FEventVariables* Story = nullptr);

	/** Whether the actor is one of the map's people the player can talk to now. */
	bool IsFieldPerson(const FEventContext& Context, int32 Actor);
	/** Whether the actor's scripts still run: a find taken is out of the map. */
	bool IsFieldActorThere(const FEventContext& Context, int32 Actor);
	/** Whether a message only names the place the party stands at (FFieldMark::Label): nobody says it, and the party stays in the player's hand. */
	bool IsFieldLabel(const FEventContext& Context, const FFieldMessageWindow& Window);
	/** Whether a message is a figure and nothing else, such as what a trap takes of the party's HP, over the leader's head: nobody says that either. */
	bool IsFieldFigure(const FFieldMessages& Messages, const FFieldMessageWindow& Window);
}
