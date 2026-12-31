#pragma once

#include "Foundation/Types.h"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Weltall
{
	class FCdImage;
	class FChapterTitles;
	class FGameFileIndex;
	class FGameSession;
	class FMesCharacters;

	/** Which of the disc's texts a place's name stands in. */
	enum class EPlaceText : uint8
	{
		/** In none, or it is not known which place it is. */
		None,
		/** The world map's messages, the same for each of its scenes: what a place entered from there is called (FWorldMapTrigger::Name). */
		WorldMap,
		/** The messages of the field map that shows the world on a wall, which tell of places the world map does not. */
		Atlas,
		/** The chapters' titles, by the chapter's number: some are the name of the place the chapter is played in. */
		Chapter,
		/** The messages of the field map that shows a city from above, which has the names of what is there at its doors. */
		City,
	};

	/** Field maps First to Last are one place while the story stands at From or past it, and not yet at Until. */
	struct FPlaceRow
	{
		/** Past every value of the story. */
		static constexpr int16 End = 0x7FFF;

		int16 First = 0;
		int16 Last = 0;
		int16 From = 0;
		int16 Until = End;
		EPlaceText Text = EPlaceText::None;
		/** The place's name in Text, by the message's number or the chapter's. */
		uint8 Name = 0;

		bool operator==(const FPlaceRow&) const = default;
	};

	/** A message that names a place, as words on one line; none for one that closes by itself, which tells of something that happens. */
	std::string PlaceWords(std::span<const uint8> Message, const FMesCharacters& Characters);

	/**
	 * What the places of the game are called, in the disc's own words, read once and kept. The game has no name for a field
	 * map: which place each is part of is a table's to say (Rows), and a map whose place is not certain has no name.
	 */
	class FPlaceNames
	{
	public:
		/** Reads the names from the disc a session plays, the player's own messages in place of the disc's; what cannot be read has no name. */
		void Read(const FGameSession& Session);
		void Read(const FCdImage& Image, const FGameFileIndex& Index, const FMesCharacters& Characters, const FChapterTitles& Chapters);

		/** The name of the place field map Map is part of as the session's story stands; empty for one without. Good until the names are read again. */
		std::string_view OfFieldMap(const FGameSession& Session, int32 Map) const;
		/** What the world map calls a place, by its message (FWorldMapTrigger::Name); empty where it says nothing. */
		std::string_view OfWorldMap(int32 Message) const;
		/** The name a row of the table gives its maps. */
		std::string_view Of(const FPlaceRow& Row) const;

		/** The table, by the maps' numbers. */
		static std::span<const FPlaceRow> Rows();
		/** The row that a disc's field map has as the story stands; null for a map without a name. */
		static const FPlaceRow* Find(int32 Map, int32 Story);
		/** Whether a disc's field map is part of several places, so that whoever comes there is still where they were. */
		static bool IsShared(int32 Map);

	private:
		std::vector<std::string> WorldMap;
		std::vector<std::string> Atlas;
		std::vector<std::string> Chapters;
		std::vector<std::string> City;
	};
}
