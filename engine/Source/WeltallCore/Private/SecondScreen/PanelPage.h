#pragma once

#include "Foundation/Types.h"
#include "Menu/MenuPrimitive.h"
#include "SecondScreen/PanelCanvas.h"
#include "SecondScreen/PanelHands.h"
#include "SecondScreen/PanelTouch.h"

namespace Weltall
{
	class FGameRun;

	/**
	 * A page of the second screen: what it shows while its part of the game runs. It lives as long as the screen, so what it
	 * remembers of the player's doing (where a map was pulled to, which list was open) is there when it is shown again.
	 */
	class IPanelPage
	{
	public:
		virtual ~IPanelPage() = default;

		/** The console started, or started again: nothing the page has of the game before is good any more. */
		virtual void StartConsole(const FGameRun& Game) { static_cast<void>(Game); }

		/** The game ran a frame, whether the page is shown or not; bShown says which. Everything read of the game here may be gone after the next. */
		virtual void Follow(FGameRun& Game, bool bNewProgram, bool bShown)
		{
			static_cast<void>(Game);
			static_cast<void>(bNewProgram);
			static_cast<void>(bShown);
		}

		/** The page is shown from now on. */
		virtual void Open(FGameRun& Game) { static_cast<void>(Game); }

		/** What a finger asked for on one of the zones Draw or DrawOver said, before the game's next frame. */
		virtual void Take(const FPanelGesture& Gesture, FGameRun& Game, FPanelHands& Hands)
		{
			static_cast<void>(Gesture);
			static_cast<void>(Game);
			static_cast<void>(Hands);
		}

		/** A display frame's time passes while the page is shown, its gestures taken. */
		virtual void Update(FGameRun& Game, FPanelHands& Hands, const FPanelTouch& Touch, double DeltaSeconds)
		{
			static_cast<void>(Game);
			static_cast<void>(Hands);
			static_cast<void>(Touch);
			static_cast<void>(DeltaSeconds);
		}

		/**
		 * What the page has come to show in the place of something else that was touched, and in which a tap can do what is not to
		 * be undone: of a series of taps on what was there before, what is left does not count for it, as it does not when the
		 * page itself is another.
		 */
		struct FNewcomer
		{
			/** Grows with every one. */
			int32 Number = 0;
			/** How far apart the taps of such a series can be, and for how long there can be some left. */
			double Gap = 0.0;
			double Lasts = 0.0;
		};
		virtual FNewcomer Newcomer() const { return {}; }

		/** Whether something to read came onto the page in this display frame: the screen, dimmed or about to be, lights up for it as for a touch. */
		virtual bool HasNews() const { return false; }

		/** Draws the page, on the backdrop, and says where its zones are. */
		virtual void Draw(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch) = 0;

		/** Whether the game's own menu is drawn over the page (FMenuPage::Placement), or which parts of its battle's HUD are, and what the page draws over that. */
		virtual bool ShowsMenu() const { return false; }
		virtual FMenuParts ShowsBattleParts() const { return 0; }
		virtual void DrawOver(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch)
		{
			static_cast<void>(Game);
			static_cast<void>(Canvas);
			static_cast<void>(Touch);
		}
	};
}
