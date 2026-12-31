#pragma once

#include "Display/BattleDisplay.h"
#include "Display/BattlingDisplay.h"
#include "Display/DisplayFrame.h"
#include "Display/FieldDisplay.h"
#include "Display/MenuDisplay.h"
#include "Display/MovieDisplay.h"
#include "Display/NoticeDisplay.h"
#include "Display/OverlayDisplay.h"
#include "Display/WorldMapDisplay.h"

#include <string>

namespace Weltall
{
	class FGameRun;
	class IDisplayDevice;

	/** The parts of a battle's HUD a second display shows: all but the names, the arrows about a target, the cockpit and the events. */
	inline constexpr FMenuParts BattlePartsElsewhere =
		MenuParts({EMenuPart::Party, EMenuPart::ActionPoints, EMenuPart::Commands, EMenuPart::Lists, EMenuPart::Hints, EMenuPart::Result});

	/** What a display leaves out of its frames because another shows it (FSecondScreen). */
	struct FShownElsewhere
	{
		/** The game's own menus: the picture they open over stands still as it was. */
		bool bMenus = false;
		/** The battle's figures, commands, lists and result (BattlePartsElsewhere); what belongs to the scene stays. */
		bool bBattleHud = false;
		bool bCompass = false;
		/** The world map's small map. */
		bool bMinimap = false;

		bool operator==(const FShownElsewhere&) const = default;
	};

	/**
	 * The game (FGameRun) as a frontend's display shows it: what its programs draw, followed at each of the game's frames, and
	 * the port's own layers over it. A frontend draws the frames captured, whatever its GPU.
	 */
	class FGameDisplay
	{
	public:
		/** InVersion: the port's, as the title names it. The device must outlive the display and its frames. */
		WELTALLCORE_API FGameDisplay(IDisplayDevice& Device, std::string InVersion);

		/** The console started, or started again (IGameRunView::StartConsole). */
		WELTALLCORE_API void StartConsole(const FGameRun& Game);

		/** The game ran a frame (IGameRunView::Follow). */
		WELTALLCORE_API void Follow(FGameRun& Game, bool bNewProgram);

		/** Fills Frame with what the display shows of the game now. */
		WELTALLCORE_API void Capture(const FGameRun& Game, FDisplayFrame& Frame);

		/** What the frames captured from now on leave to another display. */
		WELTALLCORE_API void SetShownElsewhere(const FShownElsewhere& Parts);

		/**
		 * Adds the game's own menu to the other display's frame, at Placement and with Light, 0 to 1, of its light: once it is
		 * put away or over, its last picture (FMenuDisplay::CapturePanels). False, nothing added, where none has shown one.
		 */
		WELTALLCORE_API bool CaptureMenu(const FGameRun& Game, const FMenuPlacement& Placement, float Light, FDisplayFrame& Frame);
		/** Adds Parts of the battle's own HUD to the other display's frame, at Placement and with Light, 0 to 1, of its light; false, nothing added, outside of a battle. */
		WELTALLCORE_API bool CaptureBattleParts(const FGameRun& Game, FMenuParts Parts, const FMenuPlacement& Placement, float Light, FDisplayFrame& Frame);

		/** Whether the menus draw past the 320 x 224 screen's edges where the display shows them. */
		void SetMenuDrawingAreaWide(bool bWide) { Menu.SetWideDrawingArea(bWide); }

	private:
		/** The player's options of the field's picture, less what another display shows. */
		FFieldRenderOptions FieldOptions(const FGameRun& Game) const;
		/** What the program running shows. */
		void CaptureProgram(const FGameRun& Game, FDisplayFrame& Frame);
		/** A program without a frame of its own yet leaves the picture before it in Frame where a menu elsewhere left that lit, and black otherwise. */
		void HoldPicture(FDisplayFrame& Frame) const;
		/** The menu open over the picture in Frame, or what of it this display keeps. */
		void CaptureOwnMenu(const FGameRun& Game, const FFieldRenderOptions& Options, FDisplayFrame& Frame);
		bool CaptureField(const FGameRun& Game, const FFieldProgram& Program, FDisplayFrame& Frame);
		bool CaptureWorldMap(const FGameRun& Game, const FWorldMapProgram& Program, FDisplayFrame& Frame);

		FNoticeDisplay Notice;
		/** The French translation's credits, which the field's file reading shows. */
		FNoticeDisplay Credits;
		FMovieDisplay Movie;
		FFieldDisplay Field;
		FMenuDisplay Menu;
		FWorldMapDisplay WorldMap;
		FBattleDisplay Battle;
		FBattlingDisplay Battling;
		FOverlayDisplay Overlays;
		/** What the last frame captured showed of the program, before the port's own marks and windows: what the screen holds. */
		FDisplayFrame Shown;
		FShownElsewhere Elsewhere;
	};
}
