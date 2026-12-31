#pragma once

#include "Field/FieldMap.h"
#include "Foundation/Result.h"
#include "Foundation/Types.h"
#include "SecondScreen/PlaceNames.h"

#include <array>
#include <vector>

namespace Weltall
{
	class FIso9660;
}

namespace Weltall::Testing
{
	/** How a field map came by its place. */
	enum class EPlaceClue : uint8
	{
		/** It has none. */
		None,
		/** It is entered from the world map, or left for it. */
		WorldMap,
		/** The party walks there from another map of the place. */
		Way,
		/** Its number lies between two of the place's. */
		Number,
		/** Said by hand, where the scripts do not tell or tell wrongly. */
		Hand,
	};

	/** A field map's place while the story stands from From until Until. */
	struct FSurveyedPlace
	{
		int16 From = 0;
		int16 Until = FPlaceRow::End;
		EPlaceText Text = EPlaceText::None;
		uint8 Name = 0;
		EPlaceClue Clue = EPlaceClue::None;

		bool IsNamed() const { return Text != EPlaceText::None; }
		bool IsSame(const FSurveyedPlace& Other) const { return Text == Other.Text && Name == Other.Name; }
	};

	/** The places of the field maps, as the first disc's world map and scripts tell them: what the table of FPlaceNames is made of. */
	struct FPlaceSurvey
	{
		/** By the map's number, in the story's order and without a gap. */
		std::array<std::vector<FSurveyedPlace>, FieldMapCount> Places;
		/** The maps the ways out of each lead to. */
		std::array<std::vector<int16>, FieldMapCount> Ways;

		/** The named ones, maps with the same places following one another in one row for each of these. */
		std::vector<FPlaceRow> Rows() const;
	};

	TResult<FPlaceSurvey> SurveyPlaces(const FIso9660& Disc);
}
