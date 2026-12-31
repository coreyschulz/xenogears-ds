#pragma once

#include "Display/DisplayFrame.h"
#include "Foundation/Types.h"
#include "Presentation/DisplayOptions.h"
#include "Presentation/GameScreen.h"
#include "SecondScreen/SecondScreenOptions.h"

#include <memory>

namespace Weltall
{
	class FGameDisplay;
	class FGameRun;
	class IDisplayDevice;
	struct FShownElsewhere;

	/** What a finger did on the second display. */
	enum class EPanelTouch : uint8
	{
		Down,
		Moved,
		Lifted,
		/** The system took it for its own: it means nothing. */
		Cancelled,
	};

	/**
	 * The second display: what a console with two screens would have had there. Each part of the game has its page, drawn with
	 * the game's own pictures and letters: the area's map and the party while the player walks, the world's map, the battle's
	 * figures and commands, the game's own menus, the answers to a question. The pages are touched; what a touch asks for is
	 * done as the player's own button would do it, between two frames of the game.
	 *
	 * Everything runs on the game's thread: Follow after each of its frames, Update before the display frame's run, Capture
	 * whenever the display takes a frame.
	 */
	class FSecondScreen
	{
	public:
		/**
		 * The screen's own pixels, each 4 x 4 of a display of 1240 x 1080: as many to a centimetre as a Nintendo DS has. On a
		 * display of another shape it lies in the middle, the backdrop around it.
		 */
		static constexpr FScreenSize Size{310, 270};

		/** The device must outlive the screen and its frames. */
		WELTALLCORE_API explicit FSecondScreen(IDisplayDevice& Device);
		WELTALLCORE_API ~FSecondScreen();
		FSecondScreen(const FSecondScreen&) = delete;
		FSecondScreen& operator=(const FSecondScreen&) = delete;

		/** Whether there is a display that shows it, and the player wants it: without one it takes nothing and leaves the first screen whole. */
		WELTALLCORE_API void SetShown(bool bInShown);
		WELTALLCORE_API bool IsShown() const;
		/** What the first screen leaves out now for the second to show (FGameDisplay::SetShownElsewhere). */
		WELTALLCORE_API FShownElsewhere TakenOver(const FGameRun& Game) const;

		/** The console started, or started again (IGameRunView::StartConsole). */
		WELTALLCORE_API void StartConsole(const FGameRun& Game);
		/** The game ran a frame (IGameRunView::Follow). */
		WELTALLCORE_API void Follow(FGameRun& Game, bool bNewProgram);

		/** A finger on a display Width x Height pixels large, X and Y in its width and height from the top left corner. */
		WELTALLCORE_API void Touch(EPanelTouch Kind, uint64 Finger, float X, float Y, int32 Width, int32 Height);
		/** The display went: the fingers on it are forgotten. */
		WELTALLCORE_API void ForgetTouches();

		/** Does what the touches since the last call asked of the game; before its Update in each display frame. */
		WELTALLCORE_API void Update(FGameRun& Game, double DeltaSeconds);
		/** The controller's buttons (FPadState::Bit) the touches hold in this display frame, beside the player's own. */
		WELTALLCORE_API uint16 HeldButtons() const;

		/** Fills Frame with what the display shows now. Display is the first screen's, which lends it the game's own menus. */
		WELTALLCORE_API void Capture(const FGameRun& Game, FGameDisplay& Display, FDisplayFrame& Frame);

		/** How its frames are drawn on the display, whatever the player has the first screen's like. */
		WELTALLCORE_API static FDisplayOptions ScreenOptions();

	private:
		struct FState;
		std::unique_ptr<FState> State;
	};
}
