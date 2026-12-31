#pragma once

#include "Foundation/Types.h"
#include "Graphics/Vram.h"
#include "Presentation/DrawList.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace Weltall
{
	class FWorldMapTerrain;

	/**
	 * A world's ground from above, north up, in the terrain's own tiles: what the second screen's map of the world is made of.
	 * Seen from near by it is the tiles themselves, each cell's as the game lays it; for the whole world at once it is a picture
	 * of them, made here once, with the hills lit from the north-west as the tiles' own rocks are. Both are drawn from the
	 * port's rows of a VRAM that has taken Images.
	 */
	class FWorldGround
	{
	public:
		/** The cells along a side of the world, one's side in the world's units, and the world's own, past which it begins anew. */
		static constexpr int32 CellsAcross = 256;
		static constexpr int32 CellSide = 128;
		static constexpr int32 WorldSide = CellsAcross * CellSide;
		/** The shorter way along an axis from one place of the world to another, across its end where that is nearer. */
		static float Way(float From, float To) { return std::remainder(To - From, static_cast<float>(WorldSide)); }
		/** The place on an axis that one past the world's end is: 0 and up to its side. */
		WELTALLCORE_API static float Within(float Place);

		/** The patches are kept by the terrain's blocks: how many there are along the world's side, and the cells along a block's. */
		static constexpr int32 BlocksAcross = 16;
		static constexpr int32 BlockCells = CellsAcross / BlocksAcross;

		/** A tile's texels along a side. */
		static constexpr int32 TileSide = 16;

		/** Cells of a block whose tiles lie side by side in the terrain's pictures as they do in the world, and so are drawn as one. */
		struct FPatch
		{
			/** The world's cells: the north-western one, and how many there are across and down. */
			uint8 Column = 0;
			uint8 Row = 0;
			uint8 Across = 1;
			uint8 Down = 1;
			/** Their tiles: the leftmost column and the topmost row in the picture Page, in the colours of Bank. */
			uint8 TileColumn = 0;
			uint8 TileRow = 0;
			uint8 Page = 0;
			uint8 Bank = 0;
			/** The tiles run from east to west, and from south to north. */
			bool bMirroredAcross = false;
			bool bMirroredDown = false;
		};

		/** The texels along a side of the picture of the whole world: a display pixel each where the map's page shows it whole on the screen it is made for. */
		static constexpr int32 PictureSide = 632;

		/** A part of that picture, which is larger than a texture page: where it lies in it, and its texels. */
		struct FPiece
		{
			int32 X = 0;
			int32 Y = 0;
			int32 Width = 0;
			int32 Height = 0;
			FDrawTexture Texture;
			uint8 U = 0;
			uint8 V = 0;
		};
		static constexpr std::size_t PictureParts = 3;

		/** The ground of Terrain, whose pictures and nearest colours Vram holds as a scene's start leaves them; none for a world of another size, or a stage of open sea. */
		WELTALLCORE_API static std::optional<FWorldGround> Build(const FWorldMapTerrain& Terrain, const FVram& Vram);

		/** A block's patches, by its column and row. */
		WELTALLCORE_API std::span<const FPatch> Patches(int32 BlockColumn, int32 BlockRow) const;
		/** What a patch is drawn with. */
		WELTALLCORE_API static FDrawTexture TextureOf(const FPatch& Patch);
		/** The picture's parts, row by row. */
		WELTALLCORE_API static const std::array<FPiece, PictureParts * PictureParts>& Pieces();

		/** What the VRAM both are drawn from takes into its port's rows (FVram::UploadToPortRows), and, once it has, ForgetImages. */
		std::span<const FVramImage> Images() const { return Uploads; }
		void ForgetImages() { Uploads = {}; }

	private:
		/** Words are the terrain's, a cell each, row by row. */
		void BuildPatches(std::span<const uint32> Words);
		void CopyPages(const FVram& Vram);
		void PaintWorld(std::span<const uint32> Words, const FVram& Vram);

		std::vector<FPatch> AllPatches;
		/** Where each block's patches start, and where the last's end. */
		std::array<uint32, BlocksAcross * BlocksAcross + 1> Starts{};
		std::vector<FVramImage> Uploads;
	};
}
