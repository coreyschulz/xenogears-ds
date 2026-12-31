#include "Game/WorldMapProgram.h"
#include "Graphics/Texture.h"
#include "SecondScreen/WorldGround.h"
#include "Support/GameDiscs.h"
#include "Support/GameLoopSession.h"
#include "WorldMap/WorldMapContext.h"
#include "WorldMap/WorldMapTerrain.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <vector>

using namespace Weltall;

// The ground of the second screen's map of the world, against the world the game plays on and draws.

namespace
{
	/** A value of the story in each of the world map's eras, and an entrance its scene has. */
	struct FEra
	{
		uint16 Story;
		uint16 Entrance;
	};
	constexpr std::array<FEra, 9> Eras{{{0, 1}, {24, 1}, {54, 6}, {135, 11}, {149, 16}, {186, 13}, {198, 8}, {204, 18}, {237, 23}}};

	constexpr int32 Cells = FWorldGround::CellsAcross;

	/** The colour of a texel of a picture of 256. */
	uint16 ColourOf(const FVram& Vram, const FTexturePage& Page, const FClutPosition& Clut, int32 U, int32 V)
	{
		const uint16 Pair = Vram.TexelAt(Page.X + U / 2, Page.Y + V);
		return Vram.TexelAt(Clut.X + (U % 2 == 0 ? Pair & 0xFF : Pair >> 8), Clut.Y);
	}

	/** A world map as its first tick leaves it, with the second screen's ground of it and a VRAM that has taken its pictures. */
	struct FWorld
	{
		FWorld(const FIso9660& Disc, uint16 Story, uint16 Scene, uint16 Entrance) : Game(Testing::FGameLoopSession::Start(Disc))
		{
			FGameState& State = Game->Session->Game();
			State.SetSavedEventVariable(0, Story);
			State.SetWorldMapPlace(static_cast<uint16>(0x400 + Scene), Entrance, 0xC00, Scene);
			auto Started = FWorldMapProgram::Start(*Game->Session);
			INFO((Started ? std::string() : Started.Error().Message));
			REQUIRE(Started);
			Program = std::move(*Started);
			for (int32 Frame = 0; Frame <= FWorldMapProgram::EntryFadeFrames && Program->LatestFrame() == nullptr; ++Frame)
			{
				const std::vector<FPadState> Vblanks(static_cast<std::size_t>(Program->VblanksPerFrame()));
				REQUIRE_FALSE(Program->Frame(Vblanks));
			}
			REQUIRE(Program->LatestFrame() != nullptr);
			Ground = FWorldGround::Build(Program->Runtime().Scene().Terrain, Program->Drawing().Vram());
			if (Ground)
			{
				for (const FVramImage& Image : Ground->Images())
				{
					Taken.UploadToPortRows(Image);
				}
			}
		}

		/** The colour of the whole world's picture at the middle of a cell. */
		uint16 PictureColour(int32 Column, int32 Row) const
		{
			const int32 X = (2 * Column + 1) * FWorldGround::PictureSide / (2 * Cells);
			const int32 Y = (2 * Row + 1) * FWorldGround::PictureSide / (2 * Cells);
			for (const FWorldGround::FPiece& Piece : FWorldGround::Pieces())
			{
				if (X >= Piece.X && X < Piece.X + Piece.Width && Y >= Piece.Y && Y < Piece.Y + Piece.Height)
				{
					return ColourOf(Taken, Piece.Texture.Page, Piece.Texture.Clut, Piece.U + X - Piece.X, Piece.V + Y - Piece.Y);
				}
			}
			return 0;
		}

		std::unique_ptr<Testing::FGameLoopSession> Game;
		std::unique_ptr<FWorldMapProgram> Program;
		std::optional<FWorldGround> Ground;
		FVram Taken;
	};

	std::size_t CellIndex(int32 Column, int32 Row)
	{
		return static_cast<std::size_t>((Row & (Cells - 1)) * Cells + (Column & (Cells - 1)));
	}
}

TEST_CASE("The world of the second screen's map goes round on both axes", "[SecondScreen]")
{
	CHECK(FWorldGround::Way(100.0f, 300.0f) == 200.0f);
	CHECK(FWorldGround::Way(300.0f, 100.0f) == -200.0f);
	// Across its end where that is nearer.
	CHECK(FWorldGround::Way(32700.0f, 100.0f) == 168.0f);
	CHECK(FWorldGround::Way(100.0f, 32700.0f) == -168.0f);
	CHECK(FWorldGround::Within(32767.5f) == 32767.5f);
	CHECK(FWorldGround::Within(32768.0f) == 0.0f);
	CHECK(FWorldGround::Within(3.0f * 32768.0f + 12.0f) == 12.0f);
	CHECK(FWorldGround::Within(-1.0f) == 32767.0f);
	CHECK(FWorldGround::Within(-1.0e-5f) == 0.0f);
}

TEST_CASE("The second screen's map of the world has every cell once, in the tile the first screen shows there", "[SecondScreen][WorldMap][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	for (const FEra& Era : Eras)
	{
		CAPTURE(Era.Story);
		const FWorld World(*Disc, Era.Story, 1, Era.Entrance);
		REQUIRE(World.Ground);
		std::vector<const FWorldGround::FPatch*> PatchOf(static_cast<std::size_t>(Cells) * Cells);
		int32 Twice = 0;
		int32 Astray = 0;
		for (int32 Block = 0; Block < FWorldGround::BlocksAcross * FWorldGround::BlocksAcross; ++Block)
		{
			for (const FWorldGround::FPatch& Patch : World.Ground->Patches(Block % FWorldGround::BlocksAcross, Block / FWorldGround::BlocksAcross))
			{
				for (int32 Cell = 0; Cell < Patch.Across * Patch.Down; ++Cell)
				{
					const int32 Column = Patch.Column + Cell % Patch.Across;
					const int32 Row = Patch.Row + Cell / Patch.Across;
					Astray += Column / FWorldGround::BlockCells + Row / FWorldGround::BlockCells * FWorldGround::BlocksAcross != Block ? 1 : 0;
					const FWorldGround::FPatch*& Of = PatchOf[CellIndex(Column, Row)];
					Twice += Of != nullptr ? 1 : 0;
					Of = &Patch;
				}
			}
		}
		CHECK(Twice == 0);
		CHECK(Astray == 0);
		REQUIRE(std::ranges::find(PatchOf, nullptr) == PatchOf.end());

		// The corners of the ground's triangles in the first screen's frame have the texels the map's tiles have there.
		const FVram& Theirs = World.Program->Drawing().Vram();
		int32 Compared = 0;
		int32 OtherTexels = 0;
		int32 OtherColours = 0;
		for (const FWorldMapPolygon& Polygon : World.Program->LatestFrame()->Polygons)
		{
			if (Polygon.GroundBlock == FWorldMapPolygon::NoGround)
			{
				continue;
			}
			const auto& Corners = Polygon.GroundPlaces;
			const int32 West = std::min({Corners[0][0], Corners[1][0], Corners[2][0]});
			const int32 North = std::min({Corners[0][1], Corners[1][1], Corners[2][1]});
			const int32 Column = Polygon.GroundBlock % FWorldGround::BlocksAcross * FWorldGround::BlockCells + West;
			const int32 Row = Polygon.GroundBlock / FWorldGround::BlocksAcross * FWorldGround::BlockCells + North;
			const FWorldGround::FPatch& Patch = *PatchOf[CellIndex(Column, Row)];
			const int32 Across = Column - Patch.Column;
			const int32 Down = Row - Patch.Row;
			const int32 TileColumn = Patch.TileColumn + (Patch.bMirroredAcross ? Patch.Across - 1 - Across : Across);
			const int32 TileRow = Patch.TileRow + (Patch.bMirroredDown ? Patch.Down - 1 - Down : Down);
			const FDrawTexture Ours = FWorldGround::TextureOf(Patch);
			FClutPosition Clear = FClutPosition::FromAttribute(Polygon.Clut);
			Clear.Y -= Polygon.FogLevel;
			for (std::size_t Corner = 0; Corner < Corners.size(); ++Corner)
			{
				const bool bEast = Corners[Corner][0] != West;
				const bool bSouth = Corners[Corner][1] != North;
				const int32 U = TileColumn * FWorldGround::TileSide + (bEast != Patch.bMirroredAcross ? FWorldGround::TileSide - 1 : 0);
				const int32 V = TileRow * FWorldGround::TileSide + (bSouth != Patch.bMirroredDown ? FWorldGround::TileSide - 1 : 0);
				++Compared;
				OtherTexels += U != Polygon.U[Corner] || V != Polygon.V[Corner] ? 1 : 0;
				const uint16 Colour = ColourOf(Theirs, FTexturePage::FromAttribute(Polygon.TexturePage), Clear, Polygon.U[Corner], Polygon.V[Corner]);
				OtherColours += ColourOf(World.Taken, Ours.Page, Ours.Clut, U, V) != (Colour != 0 ? Colour : 0x8000) ? 1 : 0;
			}
		}
		CHECK(Compared > 1000);
		CHECK(OtherTexels == 0);
		CHECK(OtherColours == 0);
	}
}

TEST_CASE("The second screen's picture of the whole world has the sea where the ships sail and land where the party walks", "[SecondScreen][WorldMap][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	for (const FEra& Era : Eras)
	{
		CAPTURE(Era.Story);
		const FWorld World(*Disc, Era.Story, 1, Era.Entrance);
		REQUIRE(World.Ground);
		const FWorldMapGround Theirs(World.Program->Runtime().Scene().Terrain, *World.Program->Runtime().Context().Tables);
		const auto TypeAt = [&](int32 Column, int32 Row)
		{
			constexpr int32 Side = FWorldGround::CellSide << 12;
			return Theirs.TerrainType((Column & (Cells - 1)) * Side + Side / 2, (Row & (Cells - 1)) * Side + Side / 2);
		};
		int32 Seas = 0;
		int32 Lands = 0;
		int32 DrySeas = 0;
		int32 WetLands = 0;
		for (int32 Row = 0; Row < Cells; ++Row)
		{
			for (int32 Column = 0; Column < Cells; ++Column)
			{
				// Well within a stretch of one kind, and none of what nobody crosses: some of that is rock and some water.
				const int32 Type = TypeAt(Column, Row);
				bool bWithin = Type != WorldMapTerrainType::Mountain;
				for (int32 Near = 0; Near < 9 && bWithin; ++Near)
				{
					bWithin = TypeAt(Column + Near % 3 - 1, Row + Near / 3 - 1) == Type;
				}
				if (!bWithin)
				{
					continue;
				}
				const uint16 Colour = World.PictureColour(Column, Row);
				const int32 Red = Colour & 31;
				const int32 Blue = Colour >> 10 & 31;
				if (Type == WorldMapTerrainType::Sea)
				{
					++Seas;
					DrySeas += Blue <= Red ? 1 : 0;
				}
				else
				{
					// Snow is a little blue too.
					++Lands;
					WetLands += Blue > 2 * Red ? 1 : 0;
				}
			}
		}
		CHECK(Seas > 30000);
		CHECK(DrySeas == 0);
		CHECK(Lands > 4000);
		CHECK(WetLands == 0);
	}
}

TEST_CASE("The second screen has no map of a cutscene's stage of open sea", "[SecondScreen][WorldMap][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	for (const uint16 Scene : {uint16{9}, uint16{14}})
	{
		CAPTURE(Scene);
		CHECK_FALSE(FWorld(*Disc, 24, Scene, 1).Ground);
	}
}
