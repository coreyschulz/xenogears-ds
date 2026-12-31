#include "Media/GameFileIndex.h"
#include "SecondScreen/WorldPlaces.h"
#include "Story/WorldMapPatch.h"
#include "Support/GameDiscs.h"
#include "Text/MesText.h"
#include "WorldMap/WorldMapDrawingTables.h"
#include "WorldMap/WorldMapEncounters.h"
#include "WorldMap/WorldMapScene.h"
#include "WorldMap/WorldMapTables.h"

#include <catch_amalgamated.hpp>

#include <array>
#include <optional>
#include <span>
#include <vector>

using namespace Weltall;

// The places the second screen's map of the world names, against the ground that enters them.

namespace
{
	constexpr int32 None = -1;

	/** In each of the world map's eras, the message that names the ground under each of the small map's dots. */
	constexpr std::array<std::array<int8, WorldPlaceDots>, FWorldMapTables::EraCount> NamesByEra{{
		{None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, 1, 2},
		{7, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, 2},
		{7, 11, 9, 37, 10, 26, 12, 13, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, 2},
		{7, 11, 9, 37, 10, 26, 12, 13, None, None, None, None, None, None, None, None, None, None, None, None, None, None, None, 2},
		{7, 11, 9, 37, 10, 26, 12, 13, None, 15, 18, 17, None, 16, None, None, None, None, None, None, None, None, None, 2},
		{7, 11, 9, None, 10, 26, 12, 13, None, 15, 18, 17, None, 16, None, None, None, None, None, None, None, None, None, 2},
		{7, 11, 9, None, 10, 27, 12, 13, 38, 15, 18, 17, None, 16, None, None, None, None, None, None, None, None, None, 2},
		{7, 11, 9, None, 10, 27, 12, 13, 38, 15, 18, 17, 19, 16, None, None, None, None, None, None, None, None, None, 2},
		{None, None, None, None, None, None, 12, None, None, None, None, None, 19, None, None, 23, 32, 33, 31, None, 20, None, None, 2},
	}};
}

TEST_CASE("The second screen's map of the world names the places as the ground they are entered on does", "[SecondScreen][WorldMap][Content]")
{
	for (const EDiscRelease Release : {EDiscRelease::UsaDisc1, EDiscRelease::UsaDisc2})
	{
		CAPTURE(Release);
		const FIso9660* const Disc = Testing::FindDisc(Release);
		if (Disc == nullptr)
		{
			WARN("disc not found in Games/");
			continue;
		}
		const TResult<FGameFileIndex> Index = FGameFileIndex::ReadFrom(*Disc);
		REQUIRE(Index);
		const TResult<FWorldMapTables> Tables = FWorldMapTables::Read(Disc->Image(), *Index, Release);
		REQUIRE(Tables);
		const TResult<FWorldMapDrawingTables> Drawing = FWorldMapDrawingTables::Read(Disc->Image(), *Index, Release);
		REQUIRE(Drawing);
		const FMesEncoding& Encoding = FMesEncoding::Usa();
		for (std::size_t Era = 0; Era < NamesByEra.size(); ++Era)
		{
			CAPTURE(Era);
			const TResult<FWorldMapScene> Scene = ReadWorldMapScene(Disc->Image(), *Index, Tables->Scenes[Era + 1]);
			REQUIRE(Scene);
			const TResult<FMessageTable> Messages = Scene->Messages();
			REQUIRE(Messages);
			const std::vector<FWorldPlace> Places = FindWorldPlaces(*Scene, Drawing->MinimapDots, Encoding);
			REQUIRE(Places.size() == static_cast<std::size_t>(WorldPlaceDots));
			for (std::size_t Dot = 0; Dot < Places.size(); ++Dot)
			{
				CAPTURE(Dot);
				const FWorldPlace& Place = Places[Dot];
				CHECK(Place.Dot == static_cast<int32>(Dot));
				const int32 Named = NamesByEra[Era][Dot];
				CHECK(Place.Name.empty() == (Named == None));
				CHECK(Place.Name == WorldPlaceName(*Messages, Named, Encoding));
				if (Named == None)
				{
					continue;
				}
				// On foot, in gears or in the ship, the game finds the same place where the mark stands.
				const FWorldMapVector Here{static_cast<int32>(Place.X) << 12, 0, static_cast<int32>(Place.Z) << 12, 0};
				bool bFound = false;
				for (std::size_t List = 0; List < 3 && !bFound; ++List)
				{
					const std::optional<std::vector<FWorldMapTrigger>>& Records = Scene->TriggerLists[List];
					bFound = Records && FindWorldMapTrigger(*Records, Here).Place == Named;
				}
				CHECK(bFound);
			}
		}
	}
}

TEST_CASE("The second screen's map of the world knows only the places the player does", "[SecondScreen]")
{
	const FWorldPlace Place{.Dot = 23};
	CHECK_FALSE(Place.IsKnown(0));
	CHECK_FALSE(Place.IsKnown(~(1u << 23)));
	CHECK(Place.IsKnown(1u << 23));
}

TEST_CASE("A place the story puts on the world map is named on the second screen's by the dot it is shown with", "[SecondScreen][WorldMap][Story][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const TResult<FGameFileIndex> Index = FGameFileIndex::ReadFrom(*Disc);
	REQUIRE(Index);
	const TResult<FWorldMapTables> Tables = FWorldMapTables::Read(Disc->Image(), *Index, EDiscRelease::UsaDisc1);
	REQUIRE(Tables);
	const TResult<FWorldMapDrawingTables> Drawing = FWorldMapDrawingTables::Read(Disc->Image(), *Index, EDiscRelease::UsaDisc1);
	REQUIRE(Drawing);
	constexpr std::size_t Era = 8;
	TResult<FWorldMapScene> Scene = ReadWorldMapScene(Disc->Image(), *Index, Tables->Scenes[Era + 1]);
	REQUIRE(Scene);
	const std::vector<FWorldPlace> Before = FindWorldPlaces(*Scene, Drawing->MinimapDots, FMesEncoding::Usa());

	// Four pixels of the small map from the dot, which no place of the disc's has.
	constexpr std::size_t Dot = 21;
	const TResult<FWorldMapPatch> Patch = FWorldMapPatch::Parse(
		"world map 8\nmessage Ruins\n{\nRuins\n}\nplace on foot x 29640 z 16180 width 520 height 400 to map 731 entrance 0 name Ruins\ndot 21\n");
	REQUIRE(Patch);
	REQUIRE_FALSE(Patch->Apply(*Scene));
	const std::vector<FWorldPlace> After = FindWorldPlaces(*Scene, Drawing->MinimapDots, FMesEncoding::Usa());
	REQUIRE(After.size() == Before.size());
	CHECK(Before[Dot].Name.empty());
	CHECK(MesTextOfCodes(After[Dot].Name) == "Ruins");
	CHECK(After[Dot].X == 29900.0f);
	CHECK(After[Dot].Z == 16380.0f);
	for (std::size_t Other = 0; Other < After.size(); ++Other)
	{
		CAPTURE(Other);
		CHECK((Other == Dot || (After[Other].Name == Before[Other].Name && After[Other].X == Before[Other].X && After[Other].Z == Before[Other].Z)));
	}
}
