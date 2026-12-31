#pragma once

#include "Foundation/Types.h"
#include "Text/MesEncoding.h"

#include <array>
#include <span>
#include <vector>

namespace Weltall
{
	class FMessageTable;
	struct FWorldMapScene;

	/** A place of the world map the game's small map can show with a dot, as the second screen's map marks and names it. */
	struct FWorldPlace
	{
		/** Its bit among those the player knows (FindWorldPlaces). */
		int32 Dot = 0;
		/** In the world's units: the middle of the ground that enters it, or the dot's own place where a scene has none there. */
		float X = 0.0f;
		float Z = 0.0f;
		/** The glyphs of the message that names it, by the codes of the disc's font; empty for a dot with nothing to enter under it. */
		std::vector<uint8> Name;

		/** Whether the player knows it: Known is the mask of the game's state with the story's own (FWorldMapScene::StoryDots). */
		bool IsKnown(uint32 Known) const { return (Known >> Dot & 1) != 0; }
	};

	/** The dots whose places stand still, the first of the mask's bits; the ship, Shevat and Thames follow, whose places are the game state's. */
	inline constexpr int32 WorldPlaceDots = 24;

	/**
	 * A scene's places by dot, each with the name of the nearest ground under it that enters one, and the story's own by the
	 * dots it shows them with. The dots are the small map's tiles (FWorldMapDrawingTables::MinimapDots), Encoding that of the
	 * disc's texts.
	 */
	WELTALLCORE_API std::vector<FWorldPlace> FindWorldPlaces(const FWorldMapScene& Scene, std::span<const std::array<int16, 2>> Dots, const FMesEncoding& Encoding);

	/** The name message Number of a scene's (FWorldMapScene::Messages) gives a place, its glyphs' codes; empty where it gives none. */
	WELTALLCORE_API std::vector<uint8> WorldPlaceName(const FMessageTable& Messages, int32 Number, const FMesEncoding& Encoding);
}
