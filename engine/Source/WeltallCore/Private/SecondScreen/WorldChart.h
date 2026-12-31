#pragma once

#include "Foundation/Types.h"
#include "SecondScreen/PanelCanvas.h"
#include "SecondScreen/WorldGround.h"
#include "SecondScreen/WorldNames.h"
#include "SecondScreen/WorldPlaces.h"

#include <array>
#include <optional>
#include <span>
#include <vector>

namespace Weltall
{
	class FWorldMapProgram;
	struct FMesEncoding;
	struct FWorldMapContext;

	/** How the world is looked at, north up: the world's units a pixel shows and the point in the middle, within the world. */
	struct FWorldView
	{
		float UnitsPerPixel = 32.0f;
		float X = 0.0f;
		float Z = 0.0f;
	};

	/**
	 * The world map from above: its ground (FWorldGround), the places the player knows with their names, the ship and the
	 * gears where they were left, and the party as the game's small map has it, an arrow the way the view looks. Followed after
	 * each of the world map's frames.
	 */
	class FWorldChart
	{
	public:
		void Forget();

		/**
		 * Follows the world map after a frame; Runs counts the programs the kernel started (FGameLoop::ProgramRuns), Encoding is
		 * that of the disc's texts. A cutscene's world is a stage of its own, without the party: the chart stays the last one
		 * travelled, and is the stage's only where there was none.
		 */
		void Follow(const FWorldMapProgram& Program, int32 Runs, const FMesEncoding& Encoding);

		/** Whether there is a world to show, and whether the party is somewhere on it rather than in a cutscene. */
		bool IsThere() const { return Ground.has_value(); }
		bool HasParty() const { return bParty; }

		/** The party, Alpha of the way from the tick before to the last. */
		struct FParty
		{
			float X = 0.0f;
			float Z = 0.0f;
			/** The way the view on the first screen looks, 4096 a turn, 0 north and on to the east. */
			float Heading = 0.0f;
		};
		FParty Party(float Alpha) const;

		/** The whole world, as high as Area. */
		static FWorldView WholeView(const FPanelRect& Area);

		/** Where a point of the world is drawn, of all the times it comes round the one nearest the middle. */
		static FPanelPoint Place(const FPanelRect& Area, const FWorldView& View, float X, float Z);
		/** What point of the world is drawn there. */
		static FWorldView At(const FPanelRect& Area, const FWorldView& View, FPanelPoint Point);

		/** Goal is the view that View is on its way to, Taken what the page draws over the chart, which names keep clear of. */
		void Draw(FPanelCanvas& Canvas, const FPanelRect& Area, const FWorldView& View, const FWorldView& Goal, float Alpha, const FPanelRect& Taken);

	private:
		/** What stands about on the chart without a name. */
		struct FStanding
		{
			float X = 0.0f;
			float Z = 0.0f;
			float Heading = 0.0f;
		};

		void FollowPlaces(const FWorldMapContext& Map);
		void DrawTiles(FPanelCanvas& Canvas, const FPanelRect& Area, const FWorldView& View) const;
		void DrawPicture(FPanelCanvas& Canvas, const FPanelRect& Area, const FWorldView& View) const;
		/** What lies in a view where the known places' names are to stand. */
		FWorldNamePlan PlanNames(FPanelCanvas& Canvas, const FPanelRect& Area, const FWorldView& View, float Alpha, const FPanelRect& Taken) const;
		void DrawPlaces(FPanelCanvas& Canvas, const FPanelRect& Area, const FWorldView& View, float Alpha, const FPanelRect& Taken, std::span<const FWorldNames::FName> Set) const;
		void DrawParty(FPanelCanvas& Canvas, const FPanelRect& Area, const FWorldView& View, float Alpha) const;

		std::optional<FWorldGround> Ground;
		/** The scenes' group the ground is of, and whether the panel's VRAM has its pictures. */
		int32 Group = -1;
		bool bUploaded = false;
		/** The run the places were read in: the port's story can change them from one to the next. */
		int32 PlacesRun = -1;
		std::vector<FWorldPlace> Places;
		/** The places the player knows, a bit each. */
		uint32 Known = 0;
		/** The ship and the gears the party left standing; none while the party is in them. */
		std::optional<FStanding> Ship;
		std::optional<FStanding> Gears;
		bool bParty = false;
		std::array<FParty, 2> Moments{};
		/** The light the small map's arrow throws ahead of the party: its triangles' corners about it, looking north, in the small map's pixels. */
		std::array<FPanelPoint, 12> Beam{};
		FWorldNames Names;
	};
}
