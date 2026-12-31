#include "SecondScreen/WorldGround.h"

#include "Graphics/Texture.h"
#include "WorldMap/WorldMapDrawing.h"
#include "WorldMap/WorldMapTerrain.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace Weltall
{
	namespace
	{
		/** The port's rows of the VRAM: the terrain's pages side by side, right of them the colours, a row each, and below them the picture. */
		constexpr int32 PageCount = 6;
		constexpr int32 PageUnits = 128;
		constexpr int32 PageTexels = 256;
		constexpr int32 PageRows = 256;
		constexpr int32 PagesY = FVram::Height;
		constexpr int32 PictureY = PagesY + PageRows;
		constexpr int32 ColoursX = PageCount * PageUnits;
		constexpr int32 BankCount = 2;
		constexpr int32 BankColoursY = PagesY;
		constexpr int32 PictureColoursY = BankColoursY + BankCount;
		constexpr int32 ColourCount = 256;

		/** Black as a colour: a texel of 0 is none. */
		constexpr uint16 OpaqueBit = 0x8000;

		constexpr uint32 BankBit = 1u << 11;
		constexpr uint32 SeaBit = 1u << 12;
		constexpr uint32 MirroredAcrossBit = 1u << 13;
		constexpr uint32 MirroredDownBit = 1u << 14;

		constexpr int32 TilesAcross = PageTexels / FWorldGround::TileSide;

		/** The picture's fineness before it is brought to its size: the parts along a side of a cell, each the mean of its texels. */
		constexpr int32 PartsAcross = 4;
		constexpr int32 PartTexels = FWorldGround::TileSide / PartsAcross;
		constexpr int32 FineSide = FWorldGround::CellsAcross * PartsAcross;

		/** How much a slope takes and loses of the light from the north-west, and the least and the most light it is left with. */
		constexpr float Relief = 0.4f;
		constexpr float LeastLight = 0.5f;
		constexpr float MostLight = 1.6f;

		/** A colour's channels, 0 to 31 each. */
		using FChannels = std::array<float, 3>;
		using FTileParts = std::array<FChannels, PartsAcross * PartsAcross>;

		/** How a cell's word lays its tile on it (FWorldMapTerrain). */
		struct FTile
		{
			int32 Column = 0;
			int32 Row = 0;
			int32 Page = 0;
			int32 Bank = 0;
			bool bMirroredAcross = false;
			bool bMirroredDown = false;
		};

		FTile TileOf(uint32 Word)
		{
			// The last of the eight page numbers is the first page again; no playable scene's ground has the one before it.
			const int32 Page = static_cast<int32>(WorldMapTerrainPageOf(Word));
			return {static_cast<int32>(Word >> 16 & 0xF), static_cast<int32>(Word >> 20 & 0xF), Page < PageCount ? Page : 0, (Word & BankBit) != 0 ? 1 : 0,
				(Word & MirroredAcrossBit) != 0, (Word & MirroredDownBit) != 0};
		}

		/** The words of the world's cells, row by row. */
		std::vector<uint32> WordsOf(const FWorldMapTerrain& Terrain)
		{
			std::vector<uint32> Words;
			Words.reserve(static_cast<std::size_t>(FWorldGround::CellsAcross) * FWorldGround::CellsAcross);
			constexpr int32 QuadrantCells = FWorldGround::BlockCells / 2;
			for (int32 Row = 0; Row < FWorldGround::CellsAcross; ++Row)
			{
				for (int32 Column = 0; Column < FWorldGround::CellsAcross; ++Column)
				{
					const int32 Block = Row / FWorldGround::BlockCells * FWorldGround::BlocksAcross + Column / FWorldGround::BlockCells;
					const int32 Quadrant = Row / QuadrantCells % 2 * 2 + Column / QuadrantCells % 2;
					Words.push_back(Terrain.VertexWord(Block, Quadrant, Column % QuadrantCells, Row % QuadrantCells));
				}
			}
			return Words;
		}

		uint32 WordAt(std::span<const uint32> Words, int32 Column, int32 Row)
		{
			constexpr int32 Wraps = FWorldGround::CellsAcross - 1;
			return Words[static_cast<std::size_t>((Row & Wraps) * FWorldGround::CellsAcross + (Column & Wraps))];
		}

		/** The means of the parts of the terrain's tiles, made as they are first asked for. */
		class FTileMeans
		{
		public:
			explicit FTileMeans(const FVram& InVram) : Vram(InVram), Known(PageCount * BankCount * TilesAcross * TilesAcross) {}

			const FTileParts& Of(const FTile& Tile)
			{
				std::optional<FTileParts>& Parts = Known[static_cast<std::size_t>(((Tile.Page * BankCount + Tile.Bank) * TilesAcross + Tile.Row) * TilesAcross + Tile.Column)];
				if (!Parts)
				{
					Parts = Mean(Tile);
				}
				return *Parts;
			}

		private:
			FTileParts Mean(const FTile& Tile) const
			{
				const FTexturePage Page = FTexturePage::FromAttribute(WorldMapTerrainPages[static_cast<std::size_t>(Tile.Page)]);
				FTileParts Parts{};
				for (int32 Row = 0; Row < FWorldGround::TileSide; ++Row)
				{
					for (int32 Column = 0; Column < FWorldGround::TileSide; ++Column)
					{
						const int32 U = Tile.Column * FWorldGround::TileSide + Column;
						const uint16 Pair = Vram.At(Page.X + U / 2, Page.Y + Tile.Row * FWorldGround::TileSide + Row);
						const uint16 Colour = Vram.At(U % 2 == 0 ? Pair & 0xFF : Pair >> 8, WorldMapFogRow + Tile.Bank * WorldMapFogLevels);
						FChannels& Part = Parts[static_cast<std::size_t>(Row / PartTexels * PartsAcross + Column / PartTexels)];
						for (std::size_t Channel = 0; Channel < Part.size(); ++Channel)
						{
							Part[Channel] += static_cast<float>(Colour >> (5 * Channel) & 31) / static_cast<float>(PartTexels * PartTexels);
						}
					}
				}
				return Parts;
			}

			const FVram& Vram;
			std::vector<std::optional<FTileParts>> Known;
		};

		/** Where one of the fine picture's columns or rows falls in the picture: the first it covers, how much it adds to it, and to the next. */
		struct FShare
		{
			int32 At = 0;
			float First = 0.0f;
			float Next = 0.0f;
		};

		std::vector<FShare> FineShares()
		{
			constexpr float Step = static_cast<float>(FWorldGround::PictureSide) / static_cast<float>(FineSide);
			std::vector<FShare> Shares;
			for (int32 Fine = 0; Fine < FineSide; ++Fine)
			{
				const float From = static_cast<float>(Fine) * Step;
				const int32 At = static_cast<int32>(From);
				const float First = std::min(Step, static_cast<float>(At + 1) - From);
				Shares.push_back({At, First, At + 1 < FWorldGround::PictureSide ? Step - First : 0.0f});
			}
			return Shares;
		}

		/** The picture's colours, no more of them than a palette holds, and which of them each 15-bit colour is shown as. */
		struct FPalette
		{
			std::vector<uint16> Colours;
			std::vector<uint8> PickOf;
		};

		/** Pixels counts the picture's pixels of each 15-bit colour: the commonest and the ones furthest from any other are kept. */
		FPalette ReduceColours(std::span<const uint32> Pixels)
		{
			struct FColour
			{
				uint32 Key;
				uint32 Pixels;
				/** How far it is from the nearest one kept, squared, and which that is. */
				uint32 Away = std::numeric_limits<uint32>::max();
				uint8 Nearest = 0;
			};
			std::vector<FColour> Found;
			for (std::size_t Key = 0; Key < Pixels.size(); ++Key)
			{
				if (Pixels[Key] != 0)
				{
					Found.push_back({static_cast<uint32>(Key), Pixels[Key]});
				}
			}
			const auto Distance = [](uint32 A, uint32 B)
			{
				// The eye tells greens best and blues least.
				constexpr std::array<int32, 3> Weights{2, 4, 1};
				int32 Sum = 0;
				for (std::size_t Channel = 0; Channel < Weights.size(); ++Channel)
				{
					const int32 Between = static_cast<int32>(A >> (5 * Channel) & 31) - static_cast<int32>(B >> (5 * Channel) & 31);
					Sum += Weights[Channel] * Between * Between;
				}
				return static_cast<uint32>(Sum);
			};
			FPalette Palette;
			while (Palette.Colours.size() < ColourCount && !Found.empty())
			{
				const auto Missed = [](const FColour& Colour) { return uint64{Colour.Pixels} * Colour.Away; };
				const FColour Kept = *std::ranges::max_element(Found, {}, Missed);
				if (Missed(Kept) == 0)
				{
					break;
				}
				for (FColour& Colour : Found)
				{
					if (const uint32 Away = Distance(Colour.Key, Kept.Key); Away < Colour.Away)
					{
						Colour.Away = Away;
						Colour.Nearest = static_cast<uint8>(Palette.Colours.size());
					}
				}
				Palette.Colours.push_back(static_cast<uint16>(Kept.Key | OpaqueBit));
			}
			Palette.PickOf.resize(Pixels.size());
			for (const FColour& Colour : Found)
			{
				Palette.PickOf[Colour.Key] = Colour.Nearest;
			}
			return Palette;
		}
	}

	float FWorldGround::Within(float Place)
	{
		constexpr float Side = static_cast<float>(WorldSide);
		const float Inside = Place - std::floor(Place / Side) * Side;
		// A hair before the beginning rounds to the end.
		return Inside < Side ? Inside : 0.0f;
	}

	std::optional<FWorldGround> FWorldGround::Build(const FWorldMapTerrain& Terrain, const FVram& Vram)
	{
		if (Terrain.BlocksX() != BlocksAcross || Terrain.BlocksZ() != BlocksAcross)
		{
			return std::nullopt;
		}
		const std::vector<uint32> Words = WordsOf(Terrain);
		if (std::ranges::all_of(Words, [](uint32 Word) { return (Word & SeaBit) != 0; }))
		{
			return std::nullopt;
		}
		FWorldGround Ground;
		Ground.BuildPatches(Words);
		Ground.CopyPages(Vram);
		Ground.PaintWorld(Words, Vram);
		return Ground;
	}

	void FWorldGround::BuildPatches(std::span<const uint32> Words)
	{
		for (int32 Block = 0; Block < BlocksAcross * BlocksAcross; ++Block)
		{
			Starts[static_cast<std::size_t>(Block)] = static_cast<uint32>(AllPatches.size());
			const int32 Left = Block % BlocksAcross * BlockCells;
			const int32 Top = Block / BlocksAcross * BlockCells;
			std::array<bool, static_cast<std::size_t>(BlockCells) * BlockCells> bDrawn{};
			const auto IsDrawn = [&](int32 Column, int32 Row) -> bool& { return bDrawn[static_cast<std::size_t>((Row - Top) * BlockCells + Column - Left)]; };
			for (int32 Row = Top; Row < Top + BlockCells; ++Row)
			{
				for (int32 Column = Left; Column < Left + BlockCells; ++Column)
				{
					if (IsDrawn(Column, Row))
					{
						continue;
					}
					const FTile First = TileOf(WordAt(Words, Column, Row));
					// Whether the cell as far from this one goes on with its picture.
					const auto GoesOn = [&](int32 East, int32 South)
					{
						if (IsDrawn(Column + East, Row + South))
						{
							return false;
						}
						const FTile Tile = TileOf(WordAt(Words, Column + East, Row + South));
						return Tile.Page == First.Page && Tile.Bank == First.Bank && Tile.bMirroredAcross == First.bMirroredAcross && Tile.bMirroredDown == First.bMirroredDown
							&& Tile.Column == First.Column + (First.bMirroredAcross ? -East : East) && Tile.Row == First.Row + (First.bMirroredDown ? -South : South);
					};
					int32 Across = 1;
					while (Column + Across < Left + BlockCells && GoesOn(Across, 0))
					{
						++Across;
					}
					const auto RowGoesOn = [&](int32 South)
					{
						int32 East = 0;
						while (East < Across && GoesOn(East, South))
						{
							++East;
						}
						return East == Across;
					};
					int32 Down = 1;
					while (Row + Down < Top + BlockCells && RowGoesOn(Down))
					{
						++Down;
					}
					for (int32 South = 0; South < Down; ++South)
					{
						for (int32 East = 0; East < Across; ++East)
						{
							IsDrawn(Column + East, Row + South) = true;
						}
					}
					AllPatches.push_back({static_cast<uint8>(Column), static_cast<uint8>(Row), static_cast<uint8>(Across), static_cast<uint8>(Down),
						static_cast<uint8>(First.bMirroredAcross ? First.Column - Across + 1 : First.Column),
						static_cast<uint8>(First.bMirroredDown ? First.Row - Down + 1 : First.Row), static_cast<uint8>(First.Page), static_cast<uint8>(First.Bank),
						First.bMirroredAcross, First.bMirroredDown});
				}
			}
		}
		Starts.back() = static_cast<uint32>(AllPatches.size());
	}

	void FWorldGround::CopyPages(const FVram& Vram)
	{
		for (int32 Page = 0; Page < PageCount; ++Page)
		{
			const FTexturePage From = FTexturePage::FromAttribute(WorldMapTerrainPages[static_cast<std::size_t>(Page)]);
			FVramImage& Image = Uploads.emplace_back();
			Image.Rect = {static_cast<int16>(Page * PageUnits), PagesY, PageUnits, PageRows};
			for (int32 Unit = 0; Unit < PageUnits * PageRows; ++Unit)
			{
				Image.Units.push_back(Vram.At(From.X + Unit % PageUnits, From.Y + Unit / PageUnits));
			}
		}
		FVramImage& Palettes = Uploads.emplace_back();
		Palettes.Rect = {ColoursX, BankColoursY, ColourCount, BankCount};
		for (int32 Entry = 0; Entry < ColourCount * BankCount; ++Entry)
		{
			const uint16 Colour = Vram.At(Entry % ColourCount, WorldMapFogRow + Entry / ColourCount * WorldMapFogLevels);
			Palettes.Units.push_back(Colour != 0 ? Colour : OpaqueBit);
		}
	}

	void FWorldGround::PaintWorld(std::span<const uint32> Words, const FVram& Vram)
	{
		FTileMeans Means(Vram);
		const std::vector<FShare> Shares = FineShares();
		std::vector<FChannels> Picture(static_cast<std::size_t>(PictureSide) * PictureSide);
		const auto Height = [Words](int32 Column, int32 Row) { return -8.0f * static_cast<float>(static_cast<int8>(WordAt(Words, Column, Row) & 0xFF)); };
		for (int32 Row = 0; Row < CellsAcross; ++Row)
		{
			for (int32 Column = 0; Column < CellsAcross; ++Column)
			{
				const FTile Tile = TileOf(WordAt(Words, Column, Row));
				const FTileParts& Parts = Means.Of(Tile);
				const float Rise = Height(Column + 1, Row) - Height(Column - 1, Row) + Height(Column, Row + 1) - Height(Column, Row - 1);
				const float Light = std::clamp(1.0f + Relief * Rise / static_cast<float>(2 * CellSide), LeastLight, MostLight);
				for (int32 Part = 0; Part < PartsAcross * PartsAcross; ++Part)
				{
					const int32 East = Part % PartsAcross;
					const int32 South = Part / PartsAcross;
					const FChannels& Mean = Parts[static_cast<std::size_t>((Tile.bMirroredDown ? PartsAcross - 1 - South : South) * PartsAcross
						+ (Tile.bMirroredAcross ? PartsAcross - 1 - East : East))];
					const FShare& X = Shares[static_cast<std::size_t>(Column * PartsAcross + East)];
					const FShare& Y = Shares[static_cast<std::size_t>(Row * PartsAcross + South)];
					const auto Add = [&](int32 AtX, int32 AtY, float Share)
					{
						if (Share <= 0.0f)
						{
							return;
						}
						FChannels& Pixel = Picture[static_cast<std::size_t>(AtY * PictureSide + AtX)];
						for (std::size_t Channel = 0; Channel < Pixel.size(); ++Channel)
						{
							Pixel[Channel] += Mean[Channel] * Light * Share;
						}
					};
					Add(X.At, Y.At, X.First * Y.First);
					Add(X.At + 1, Y.At, X.Next * Y.First);
					Add(X.At, Y.At + 1, X.First * Y.Next);
					Add(X.At + 1, Y.At + 1, X.Next * Y.Next);
				}
			}
		}
		const auto KeyOf = [](const FChannels& Pixel)
		{
			uint32 Key = 0;
			for (std::size_t Channel = 0; Channel < Pixel.size(); ++Channel)
			{
				Key |= static_cast<uint32>(std::min(Pixel[Channel] + 0.5f, 31.0f)) << (5 * Channel);
			}
			return Key;
		};
		std::vector<uint32> Pixels(std::size_t{1} << 15);
		for (const FChannels& Pixel : Picture)
		{
			++Pixels[KeyOf(Pixel)];
		}
		const FPalette Palette = ReduceColours(Pixels);
		FVramImage& Colours = Uploads.emplace_back();
		Colours.Rect = {ColoursX, PictureColoursY, static_cast<int16>(Palette.Colours.size()), 1};
		Colours.Units = Palette.Colours;
		for (const FPiece& Piece : Pieces())
		{
			FVramImage& Image = Uploads.emplace_back();
			Image.Rect = {static_cast<int16>(Piece.Texture.Page.X + Piece.U / 2), static_cast<int16>(Piece.Texture.Page.Y + Piece.V), static_cast<int16>(Piece.Width / 2),
				static_cast<int16>(Piece.Height)};
			for (int32 Row = 0; Row < Piece.Height; ++Row)
			{
				for (int32 Column = 0; Column < Piece.Width; Column += 2)
				{
					const auto Index = [&](int32 East)
					{
						return Palette.PickOf[KeyOf(Picture[static_cast<std::size_t>((Piece.Y + Row) * PictureSide + Piece.X + Column + East)])];
					};
					Image.Units.push_back(static_cast<uint16>(Index(0) | Index(1) << 8));
				}
			}
		}
	}

	std::span<const FWorldGround::FPatch> FWorldGround::Patches(int32 BlockColumn, int32 BlockRow) const
	{
		const std::size_t Block = static_cast<std::size_t>(BlockRow * BlocksAcross + BlockColumn);
		return std::span(AllPatches).subspan(Starts[Block], Starts[Block + 1] - Starts[Block]);
	}

	FDrawTexture FWorldGround::TextureOf(const FPatch& Patch)
	{
		return {0, {Patch.Page * PageUnits, PagesY, ETextureDepth::Indexed8, EBlendMode::Average}, {ColoursX, BankColoursY + Patch.Bank}};
	}

	const std::array<FWorldGround::FPiece, FWorldGround::PictureParts * FWorldGround::PictureParts>& FWorldGround::Pieces()
	{
		// The four whole pages, then one the two narrow parts at the right share, one the two low ones at the bottom do, and the corner's.
		struct FPlace
		{
			int32 Page;
			uint8 U;
			uint8 V;
		};
		static constexpr std::array<FPlace, PictureParts * PictureParts> Places{{{0, 0, 0}, {1, 0, 0}, {4, 0, 0}, {2, 0, 0}, {3, 0, 0}, {4, 128, 0}, {5, 0, 0}, {5, 0, 128}, {6, 0, 0}}};
		static_assert(PictureSide > 2 * PageTexels && PictureSide - 2 * PageTexels <= PageTexels / 2);
		static constexpr std::array<FPiece, PictureParts * PictureParts> Parts = []
		{
			std::array<FPiece, PictureParts * PictureParts> Made{};
			for (std::size_t Index = 0; Index < Made.size(); ++Index)
			{
				FPiece& Piece = Made[Index];
				Piece.X = static_cast<int32>(Index % PictureParts) * PageTexels;
				Piece.Y = static_cast<int32>(Index / PictureParts) * PageTexels;
				Piece.Width = std::min(PageTexels, PictureSide - Piece.X);
				Piece.Height = std::min(PageTexels, PictureSide - Piece.Y);
				Piece.Texture = {0, {Places[Index].Page * PageUnits, PictureY, ETextureDepth::Indexed8, EBlendMode::Average}, {ColoursX, PictureColoursY}};
				Piece.U = Places[Index].U;
				Piece.V = Places[Index].V;
			}
			return Made;
		}();
		return Parts;
	}
}
