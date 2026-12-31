#pragma once

#include "Foundation/Types.h"
#include "Menu/MenuTouch.h"
#include "Presentation/GameScreen.h"
#include "Text/MesEncoding.h"

#include <optional>
#include <vector>

namespace Weltall
{
	/** One of the places on Enter Name's screen that a name's letters are chosen from. */
	struct FMenuNameCell
	{
		enum class EKind : uint8
		{
			Letter,
			/** An empty one, which types a space. */
			Space,
			/** "End", which takes the name. */
			End,
		};

		EKind Kind = EKind::Letter;
		/** The letter, in the message font. */
		FMesCode Code{};
		/** Where the cursor is when it is on it, the empty columns between the blocks counted (FMenuNameEntry::BlockColumns). */
		int32 Column = 0;
		int32 Row = 0;
		/** Its middle on the menus' screen: a finger exactly there means it, wherever a display draws it. */
		FMenuPoint Middle{};
	};

	/**
	 * What Enter Name shows in a frame, for a display that sets it otherwise than the menus' screen does: the letters to
	 * choose from, and the name as far as it is typed. What a finger does there is told to the menu as done at the places
	 * the same things have on the menus' screen.
	 */
	struct FMenuNameEntry
	{
		/** The columns from one block of letters to the next: five letters, and an empty one. */
		static constexpr int32 BlockColumns = 6;

		std::vector<FMenuNameCell> Cells{};
		int32 Rows = 0;
		/** Where the letters lie on the menus' screen, a row's height, and how far to a letter's side a finger still means it. */
		FScreenRect Letters{};
		int32 RowHeight = 0;
		int32 Reach = 0;

		/** The cell the cursor is on. */
		int32 Column = 0;
		int32 Row = 0;

		/** The name as it is seen, a glyph each, and how many it can have. */
		std::vector<FMesCode> Name{};
		int32 Most = 0;
		/** The place the next letter is typed at, from 0: before the letter that is there, or over it. */
		int32 Place = 0;
		bool bBetween = false;
		/** Where the name is written on the menus' screen, and each letter's left edge there, the end of the last one after them. */
		FScreenRect Line{};
		std::vector<int32> Edges{};

		/** Whose portrait stands beside it, and the number of the menus' text above it. */
		uint8 Owner = 0;
		uint8 Prompt = 0;

		/** Whether the name is there, on the menus' layer (FMenuFrame::Layer); how far the letters' window has grown, 0 to 1; and whether a letter can be typed. */
		bool bShown = false;
		float Grown = 0.0f;
		bool bTyping = false;

		/** What a finger means that is there on the menus' screen: the letter it is on, the nearest one beside it, or else the empty cell; null away from them all. */
		WELTALLCORE_API const FMenuNameCell* CellAt(FMenuPoint At) const;
		/** How many of the name's letters lie before a finger on its line, 0 to all; none for one elsewhere. */
		WELTALLCORE_API std::optional<int32> PlaceAt(FMenuPoint At) const;
	};
}
