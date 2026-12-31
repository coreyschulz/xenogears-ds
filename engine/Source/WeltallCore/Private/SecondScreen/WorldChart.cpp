#include "SecondScreen/WorldChart.h"

#include "Foundation/LittleEndian.h"
#include "Game/GameState.h"
#include "Game/WorldMapProgram.h"
#include "Graphics/Gte.h"
#include "SecondScreen/PanelParts.h"
#include "WorldMap/WorldMapContext.h"
#include "WorldMap/WorldMapMovement.h"
#include "WorldMap/WorldMapOps.h"
#include "WorldMap/WorldMapStateLayout.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>
#include <utility>

namespace Weltall
{
	namespace
	{
		constexpr float FullTurn = 4096.0f;
		constexpr float WorldSide = static_cast<float>(FWorldGround::WorldSide);

		/** The dots of the known places whose places are the game state's. */
		constexpr int32 ShipDot = 24;
		constexpr int32 ShevatDot = 25;
		constexpr int32 ThamesDot = 26;

		/** A step longer than this between ticks is a jump, not a way gone. */
		constexpr float Jump = 400.0f;

		/** The display's pixels to one of the page's on the screen it is made for. */
		constexpr float Fineness = 4.0f;

		/** The ground's own tiles are drawn where a cell has as many of the page's pixels, the picture where it has fewer. */
		constexpr float LeastCell = 3.0f;
		/** Nearer than this many units a pixel, names and marks have their full size. */
		constexpr float NearView = 64.0f;

		/** The ground's light, so that it lies back behind what is marked on it, and what is left of it past the end of the one world shown whole. */
		constexpr float GroundLight = 0.8f;
		constexpr float BeyondLight = 0.46f;
		constexpr float FarthestLight = 0.12f;

		constexpr FDrawColor BeamColour{104, 34, 26};

		float Whole(int32 Fixed)
		{
			return static_cast<float>(Fixed) / 4096.0f;
		}

		/** To the display's own pixels: the ground's texels stay square on them as the chart moves. */
		float Snapped(float At)
		{
			return std::floor(At * Fineness + 0.5f) / Fineness;
		}

		FDrawColor Lit(float Light)
		{
			const uint8 Tint = static_cast<uint8>(std::clamp(Light, 0.0f, 1.99f) * 128.0f);
			return {Tint, Tint, Tint};
		}

		bool Overlap(const FPanelRect& A, const FPanelRect& B)
		{
			return A.X < B.Right() && B.X < A.Right() && A.Y < B.Bottom() && B.Y < A.Bottom();
		}

		/** How large what is marked on the ground is: smaller on the whole world, where it stands closer. */
		struct FMarkSizes
		{
			/** From a place's mark's middle to its corners. */
			float Mark;
			/** The names' scale. */
			float Name;
			float Ship;
			/** The gears' badge's side. */
			float Badge;
			float Arrow;
			/** The beam's to the small map's own. */
			float Beam;
		};

		const FMarkSizes& SizesOf(const FWorldView& View)
		{
			static constexpr FMarkSizes Near{3.75f, 1.0f, 1.0f, 12.0f, 1.0f, 3.0f};
			static constexpr FMarkSizes Far{2.5f, 0.75f, 0.7f, 6.0f, 0.8f, 1.6f};
			return View.UnitsPerPixel < NearView ? Near : Far;
		}

		/** What the party's arrow takes up about its middle, at a size of 1. */
		constexpr float ArrowReach = 6.0f;

		/** The menus' badge of a member in a gear. */
		constexpr int32 GearBadge = 0x15A;

		/** The party's ship from above, blue steel with its white engines astern, its bow the way Angle says; 18 pixels long at a Size of 1. */
		void DrawShip(FPanelCanvas& Canvas, FPanelPoint At, float Angle, float Size)
		{
			const float Ahead = std::cos(Angle) * Size;
			const float Aside = std::sin(Angle) * Size;
			const auto Point = [&](float Along, float Across) { return FPanelPoint{At.X + Ahead * Along - Aside * Across, At.Y + Aside * Along + Ahead * Across}; };
			// Either half of it, Edge larger all round.
			const auto Half = [&](float Side, float Edge, FDrawColor Hull, FDrawColor Engine)
			{
				const FPanelPoint Bow = Point(9.0f + Edge * 1.3f, 0.0f);
				const FPanelPoint Shoulder = Point(6.0f + Edge, (2.0f + Edge) * Side);
				const FPanelPoint Waist = Point(-3.0f, (3.4f + Edge) * Side);
				const FPanelPoint Keel = Point(-3.0f, 0.0f);
				Canvas.Triangle({Bow, Shoulder, Keel}, Hull);
				Canvas.Triangle({Shoulder, Waist, Keel}, Hull);
				const FPanelPoint Fin = Point(-6.0f, (6.0f + Edge * 1.2f) * Side);
				const FPanelPoint Tail = Point(-9.0f - Edge, (5.0f + Edge) * Side);
				const FPanelPoint Stern = Point(-8.0f - Edge, 0.0f);
				Canvas.Triangle({Waist, Fin, Tail}, Engine);
				Canvas.Triangle({Waist, Tail, Stern}, Engine);
				Canvas.Triangle({Waist, Stern, Keel}, Engine);
			};
			Half(-1.0f, 1.0f, PanelColour::Black, PanelColour::Black);
			Half(1.0f, 1.0f, PanelColour::Black, PanelColour::Black);
			Half(-1.0f, 0.0f, {144, 160, 194}, {244, 244, 248});
			Half(1.0f, 0.0f, {96, 110, 146}, {188, 190, 202});
		}

		/** The angle a heading of the world (0 north, on to the east) has on the screen (0 to the right, on round downwards). */
		float AngleOf(float Heading)
		{
			return (Heading / FullTurn - 0.25f) * 2.0f * std::numbers::pi_v<float>;
		}
	}

	void FWorldChart::Forget()
	{
		*this = FWorldChart();
	}

	void FWorldChart::Follow(const FWorldMapProgram& Program, int32 Runs, const FMesEncoding& Encoding)
	{
		const FWorldMapContext& Map = Program.Runtime().Context();
		const FWorldMapScene& Scene = Program.Runtime().Scene();
		bParty = !Map.bCutscene;
		if (Group != Scene.GroupHeader && (bParty || !Ground))
		{
			Group = Scene.GroupHeader;
			Ground = FWorldGround::Build(Scene.Terrain, Program.Drawing().Vram());
			bUploaded = false;
		}
		if (!bParty)
		{
			return;
		}
		const bool bNewRun = PlacesRun != Runs;
		if (bNewRun)
		{
			PlacesRun = Runs;
			std::ranges::transform(Program.DrawnWith().ArrowCorners, Beam.begin(),
				[](const FGteVector& Corner) { return FPanelPoint{static_cast<float>(Corner[0]), static_cast<float>(Corner[1])}; });
			Places = FindWorldPlaces(Scene, Program.DrawnWith().MinimapDots, Encoding);
			const auto NameOf = [&](const FWorldMapTrigger& Place) { return Map.Messages ? WorldPlaceName(*Map.Messages, Place.Name, Encoding) : std::vector<uint8>(); };
			Places.push_back({ShevatDot, 0.0f, 0.0f, NameOf(Map.Tables->ShevatPlace)});
			Places.push_back({ThamesDot, 0.0f, 0.0f, NameOf(Map.Tables->ThamesPlace)});
		}
		const FParty Now{FWorldGround::Within(Whole(Map.Controlled.X)), FWorldGround::Within(Whole(Map.Controlled.Z)),
			static_cast<float>((Map.CameraYaw + Map.ViewTurn) & 0xFFF)};
		const bool bJumped = std::hypot(FWorldGround::Way(Moments[1].X, Now.X), FWorldGround::Way(Moments[1].Z, Now.Z)) > Jump;
		Moments[0] = bNewRun || bJumped ? Now : Moments[1];
		Moments[1] = Now;
		FollowPlaces(Map);
	}

	void FWorldChart::FollowPlaces(const FWorldMapContext& Map)
	{
		const std::span<const uint8> State = Map.Game->Block();
		const auto Word = [State](std::size_t Offset) { return static_cast<float>(LittleEndian::ReadU16(State, Offset)); };
		Known = LittleEndian::ReadU32(State, WorldMapStateLayout::MinimapDots) | Map.Scene->StoryDots;
		for (FWorldPlace& Place : Places)
		{
			if (Place.Dot == ShevatDot)
			{
				Place.X = Word(WorldMapStateLayout::ShevatX);
				Place.Z = Word(WorldMapStateLayout::ShevatZ);
			}
			else if (Place.Dot == ThamesDot)
			{
				Place.X = Word(WorldMapStateLayout::ThamesX);
				Place.Z = Word(WorldMapStateLayout::ThamesZ);
			}
		}
		Ship.reset();
		if ((Known >> ShipDot & 1) != 0 && !Map.bVehicleAway && Map.TravelMode < WorldMapTravel::SandShip)
		{
			Ship = {Word(WorldMapStateLayout::VehicleX), Word(WorldMapStateLayout::VehicleZ), Word(WorldMapStateLayout::VehicleHeading)};
		}
		// They stand side by side, closer than the chart tells apart.
		Gears.reset();
		for (int32 Slot = 0; Slot < 3 && !Gears && Map.TravelMode == WorldMapTravel::OnFoot; ++Slot)
		{
			const FWorldMapTask& Gear = Map.Tasks[static_cast<std::size_t>(FWorldMapContext::GearSlot + Slot)];
			if (Gear.Hidden == 0 && WorldMapOps::Riding(Map, Slot) == 0)
			{
				Gears = {Whole(Gear.Position.X), Whole(Gear.Position.Z), static_cast<float>(Gear.Heading)};
			}
		}
	}

	FWorldChart::FParty FWorldChart::Party(float Alpha) const
	{
		const FParty& From = Moments[0];
		const FParty& To = Moments[1];
		return {FWorldGround::Within(From.X + FWorldGround::Way(From.X, To.X) * Alpha), FWorldGround::Within(From.Z + FWorldGround::Way(From.Z, To.Z) * Alpha),
			From.Heading + std::remainder(To.Heading - From.Heading, FullTurn) * Alpha};
	}

	FWorldView FWorldChart::WholeView(const FPanelRect& Area)
	{
		return {WorldSide / Area.Height, WorldSide * 0.5f, WorldSide * 0.5f};
	}

	FPanelPoint FWorldChart::Place(const FPanelRect& Area, const FWorldView& View, float X, float Z)
	{
		return {Area.MiddleX() + FWorldGround::Way(View.X, X) / View.UnitsPerPixel, Area.MiddleY() + FWorldGround::Way(View.Z, Z) / View.UnitsPerPixel};
	}

	FWorldView FWorldChart::At(const FPanelRect& Area, const FWorldView& View, FPanelPoint Point)
	{
		return {View.UnitsPerPixel, FWorldGround::Within(View.X + (Point.X - Area.MiddleX()) * View.UnitsPerPixel),
			FWorldGround::Within(View.Z + (Point.Y - Area.MiddleY()) * View.UnitsPerPixel)};
	}

	void FWorldChart::DrawTiles(FPanelCanvas& Canvas, const FPanelRect& Area, const FWorldView& View) const
	{
		const float Cell = static_cast<float>(FWorldGround::CellSide) / View.UnitsPerPixel;
		const float Block = Cell * static_cast<float>(FWorldGround::BlockCells);
		const float Left = Snapped(Area.MiddleX() - View.X / View.UnitsPerPixel);
		const float Top = Snapped(Area.MiddleY() - View.Z / View.UnitsPerPixel);
		const FDrawColor Tint = Lit(GroundLight);
		constexpr float Tile = static_cast<float>(FWorldGround::TileSide);
		for (int32 Row = static_cast<int32>(std::floor((Area.Y - Top) / Block)); Top + static_cast<float>(Row) * Block < Area.Bottom(); ++Row)
		{
			for (int32 Column = static_cast<int32>(std::floor((Area.X - Left) / Block)); Left + static_cast<float>(Column) * Block < Area.Right(); ++Column)
			{
				// The block that lies there, past the world's end as within it, and the cells between its own place and there.
				const int32 BlockColumn = Column & (FWorldGround::BlocksAcross - 1);
				const int32 BlockRow = Row & (FWorldGround::BlocksAcross - 1);
				const int32 East = (Column - BlockColumn) * FWorldGround::BlockCells;
				const int32 South = (Row - BlockRow) * FWorldGround::BlockCells;
				for (const FWorldGround::FPatch& Patch : Ground->Patches(BlockColumn, BlockRow))
				{
					const FPanelRect Rect{Left + static_cast<float>(East + Patch.Column) * Cell, Top + static_cast<float>(South + Patch.Row) * Cell,
						static_cast<float>(Patch.Across) * Cell, static_cast<float>(Patch.Down) * Cell};
					if (!Overlap(Rect, Area))
					{
						continue;
					}
					FPanelRect Piece{static_cast<float>(Patch.TileColumn) * Tile, static_cast<float>(Patch.TileRow) * Tile, static_cast<float>(Patch.Across) * Tile,
						static_cast<float>(Patch.Down) * Tile};
					if (Patch.bMirroredAcross)
					{
						Piece = {Piece.Right(), Piece.Y, -Piece.Width, Piece.Height};
					}
					if (Patch.bMirroredDown)
					{
						Piece = {Piece.X, Piece.Bottom(), Piece.Width, -Piece.Height};
					}
					Canvas.Texels(FWorldGround::TextureOf(Patch), Rect, Piece, Tint, Tint);
				}
			}
		}
	}

	void FWorldChart::DrawPicture(FPanelCanvas& Canvas, const FPanelRect& Area, const FWorldView& View) const
	{
		const float Side = WorldSide / View.UnitsPerPixel;
		const float Left = Snapped(Area.MiddleX() - View.X / View.UnitsPerPixel);
		const float Top = Snapped(Area.MiddleY() - View.Z / View.UnitsPerPixel);
		const float Texel = Side / static_cast<float>(FWorldGround::PictureSide);
		// What of it lies in Strip, whose light goes from its left to its right.
		const auto Draw = [&](const FPanelRect& Strip, float LeftLight, float RightLight)
		{
			const auto LightAt = [&](float X) { return Lit(LeftLight + (RightLight - LeftLight) * (X - Strip.X) / Strip.Width); };
			for (float WorldTop = Top + std::floor((Strip.Y - Top) / Side) * Side; WorldTop < Strip.Bottom(); WorldTop += Side)
			{
				for (float WorldLeft = Left + std::floor((Strip.X - Left) / Side) * Side; WorldLeft < Strip.Right(); WorldLeft += Side)
				{
					for (const FWorldGround::FPiece& Piece : FWorldGround::Pieces())
					{
						const float PieceX = WorldLeft + static_cast<float>(Piece.X) * Texel;
						const float PieceY = WorldTop + static_cast<float>(Piece.Y) * Texel;
						const float X = std::max(PieceX, Strip.X);
						const float Y = std::max(PieceY, Strip.Y);
						const float Right = std::min(PieceX + static_cast<float>(Piece.Width) * Texel, Strip.Right());
						const float Bottom = std::min(PieceY + static_cast<float>(Piece.Height) * Texel, Strip.Bottom());
						if (X < Right && Y < Bottom)
						{
							Canvas.Texels(Piece.Texture, {X, Y, Right - X, Bottom - Y},
								{static_cast<float>(Piece.U) + (X - PieceX) / Texel, static_cast<float>(Piece.V) + (Y - PieceY) / Texel, (Right - X) / Texel, (Bottom - Y) / Texel},
								LightAt(X), LightAt(Right));
						}
					}
				}
			}
		};
		// One world lies in the light, about the middle; the same again on either side of it in the dark.
		const float Edge = std::max((Area.Width - Side) * 0.5f, 0.0f);
		Draw({Area.X + Edge, Area.Y, Area.Width - 2.0f * Edge, Area.Height}, GroundLight, GroundLight);
		if (Edge > 0.0f)
		{
			Draw({Area.X, Area.Y, Edge, Area.Height}, GroundLight * FarthestLight, GroundLight * BeyondLight);
			Draw({Area.Right() - Edge, Area.Y, Edge, Area.Height}, GroundLight * BeyondLight, GroundLight * FarthestLight);
		}
	}

	FWorldNamePlan FWorldChart::PlanNames(FPanelCanvas& Canvas, const FPanelRect& Area, const FWorldView& View, float Alpha, const FPanelRect& Taken) const
	{
		const FMarkSizes Sizes = SizesOf(View);
		const FParty Now = Party(Alpha);
		const auto About = [](FPanelPoint Middle, float Reach) { return FPanelRect{Middle.X - Reach, Middle.Y - Reach, 2.0f * Reach, 2.0f * Reach}; };
		FWorldNamePlan Plan{.Area = Area, .Height = FPanelCanvas::TextHeight * Sizes.Name, .MarkReach = Sizes.Mark, .ArrowReach = ArrowReach * Sizes.Arrow,
			.Party = Place(Area, View, Now.X, Now.Z), .Marks = {}, .Taken = {Taken}};
		if (Ship)
		{
			Plan.Taken.push_back(About(Place(Area, View, Ship->X, Ship->Z), 6.0f));
		}
		if (Gears)
		{
			Plan.Taken.push_back(About(Place(Area, View, Gears->X, Gears->Z), Sizes.Badge * 0.5f));
		}
		for (const FWorldPlace& Each : Places)
		{
			const FPanelPoint At = Place(Area, View, Each.X, Each.Z);
			if (Each.IsKnown(Known) && Area.Contains(At.X, At.Y))
			{
				Plan.Marks.push_back({Each.Dot, At, Each.Name.empty() ? 0.0f : Canvas.CodesWidth(Each.Name, Sizes.Name)});
			}
		}
		return Plan;
	}

	void FWorldChart::DrawPlaces(FPanelCanvas& Canvas, const FPanelRect& Area, const FWorldView& View, float Alpha, const FPanelRect& Taken, std::span<const FWorldNames::FName> Set) const
	{
		const FMarkSizes Sizes = SizesOf(View);
		if (Ship)
		{
			DrawShip(Canvas, Place(Area, View, Ship->X, Ship->Z), AngleOf(Ship->Heading), Sizes.Ship);
		}
		if (Gears)
		{
			const FPanelPoint At = Place(Area, View, Gears->X, Gears->Z);
			Canvas.PictureAbout(EPanelSheet::Menu, GearBadge, At.X, At.Y, {.Scale = Sizes.Badge / 24.0f});
		}
		const float Glow = Canvas.Pulse(1.6);
		for (const FWorldPlace& Each : Places)
		{
			const FPanelPoint At = Place(Area, View, Each.X, Each.Z);
			if (Each.IsKnown(Known) && Area.Inset(-Sizes.Mark).Contains(At.X, At.Y))
			{
				PanelParts::PlaceMark(Canvas, At, Sizes.Mark, Glow);
			}
		}
		const FWorldNamePlan Plan = PlanNames(Canvas, Area, View, Alpha, Taken);
		for (const FWorldNames::FName& Name : Set)
		{
			const auto Of = std::ranges::find(Places, Name.Dot, &FWorldPlace::Dot);
			const auto Mark = std::ranges::find(Plan.Marks, Name.Dot, &FWorldNameMark::Dot);
			if (Of == Places.end() || Mark == Plan.Marks.end())
			{
				continue;
			}
			const FPanelRect Rect = FWorldNames::Beside(Plan, Mark->At, Mark->Width, Name.Side);
			if (Rect.X >= Area.X && Rect.Right() <= Area.Right() && Rect.Y >= Area.Y && Rect.Bottom() <= Area.Bottom())
			{
				Canvas.Codes(Snapped(Rect.X), Snapped(Rect.Y), Of->Name, PanelInk::Plain, EPanelAlign::Left, Sizes.Name);
			}
		}
	}

	void FWorldChart::DrawParty(FPanelCanvas& Canvas, const FPanelRect& Area, const FWorldView& View, float Alpha) const
	{
		const FMarkSizes Sizes = SizesOf(View);
		const FParty Now = Party(Alpha);
		FPanelPoint Leader = Place(Area, View, Now.X, Now.Z);
		if (!Area.Contains(Leader.X, Leader.Y))
		{
			return;
		}
		// Whole on the chart by its edge as well: the world's north and south end there.
		const FPanelRect Room = Area.Inset(ArrowReach);
		Leader = {std::clamp(Leader.X, Room.X, Room.Right()), std::clamp(Leader.Y, Room.Y, Room.Bottom())};
		// The small map's own arrow is a beam the way the view looks; ours marks the spot as well.
		const float Angle = AngleOf(Now.Heading);
		const auto Turned = [&](const FPanelPoint& Corner)
		{
			// North is up, and the angle of north a quarter turn back.
			const float Across = Corner.X * Sizes.Beam;
			const float Along = -Corner.Y * Sizes.Beam;
			return FPanelPoint{Leader.X + std::cos(Angle) * Along - std::sin(Angle) * Across, Leader.Y + std::sin(Angle) * Along + std::cos(Angle) * Across};
		};
		for (std::size_t Corner = 0; Corner < Beam.size(); Corner += 3)
		{
			Canvas.Glow({Turned(Beam[Corner]), Turned(Beam[Corner + 1]), Turned(Beam[Corner + 2])}, {BeamColour, PanelColour::Black, PanelColour::Black});
		}
		PanelParts::PartyArrow(Canvas, Leader, Angle, Sizes.Arrow);
	}

	void FWorldChart::Draw(FPanelCanvas& Canvas, const FPanelRect& Area, const FWorldView& View, const FWorldView& Goal, float Alpha, const FPanelRect& Taken)
	{
		if (!Ground)
		{
			return;
		}
		if (!bUploaded)
		{
			for (const FVramImage& Image : Ground->Images())
			{
				Canvas.Art().UploadToPortRows(Image);
			}
			Ground->ForgetImages();
			bUploaded = true;
		}
		const FPanelCanvas::FClip Clip(Canvas, Area);
		if (static_cast<float>(FWorldGround::CellSide) / View.UnitsPerPixel >= LeastCell)
		{
			DrawTiles(Canvas, Area, View);
		}
		else
		{
			DrawPicture(Canvas, Area, View);
		}
		if (bParty)
		{
			// On the way to where less of them fit, the names already stand as they will there.
			DrawPlaces(Canvas, Area, View, Alpha, Taken, Names.Set(PlanNames(Canvas, Area, Goal.UnitsPerPixel > View.UnitsPerPixel ? Goal : View, Alpha, Taken)));
			DrawParty(Canvas, Area, View, Alpha);
		}
	}
}
