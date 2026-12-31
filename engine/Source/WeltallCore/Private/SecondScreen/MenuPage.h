#pragma once

#include "Menu/MenuDrawing.h"
#include "Menu/MenuTouch.h"
#include "SecondScreen/NameBoard.h"
#include "SecondScreen/PanelPage.h"
#include "SecondScreen/SecondScreen.h"

#include <array>
#include <optional>

namespace Weltall
{
	/**
	 * While one of the game's own menus is open: the menu itself, each of its pixels one of the screen's, to touch; along the
	 * edges the buttons for what no place on it stands for (EMenuDeed).
	 */
	class FMenuPage final : public IPanelPage, public IMenuTouch
	{
	public:
		/**
		 * The menu's 320 x 224 pixels in the screen's middle, ten columns too wide for it: cut off are six on the right that no
		 * screen draws in, and four on the left that the menus keep free of all but their windows' glow when they are shown here.
		 */
		static constexpr FMenuPlacement Placement{FSecondScreen::Size, -4,
			(FSecondScreen::Size.Height - MenuScreenSize.Height) / 2};

		void Open(FGameRun& Game) override;
		void Take(const FPanelGesture& Gesture, FGameRun& Game, FPanelHands& Hands) override;
		void Update(FGameRun& Game, FPanelHands& Hands, const FPanelTouch& Touch, double DeltaSeconds) override;
		void Draw(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch) override;
		bool ShowsMenu() const override { return !bBoard; }
		void DrawOver(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch) override;
		/** How much of the page's light the menu's own picture has, 0 to 1: one the menu put away before it is over goes by itself. */
		float MenuLight() const { return static_cast<float>(PictureLight); }

		std::optional<FMenuPoint> TakeTap() override;
		std::optional<FMenuPull> TakePull() override;
		std::optional<EMenuDeed> TakeDeed() override;
		void EndPull() override;
		std::optional<FMenuPoint> TakeLetGo() override;
		std::optional<FMenuPoint> Finger() const override { return Resting; }

	private:
		/** The places along the edges, one deed in each at a time. */
		static constexpr std::size_t Places = 6;

		struct FEdge
		{
			std::optional<EMenuDeed> Deed;
			/** Whether the menu takes it now, or others in its stead; how long since it was last there for either, and how much of the button is seen. */
			bool bOffered = false;
			bool bDimmed = false;
			double Since = 0.0;
			double Light = 0.0;
			/** How long a finger has rested on one that counts up or down, and whether it was done again and again meanwhile. */
			double Held = 0.0;
			bool bRepeated = false;
		};

		void Forget();

		std::array<FEdge, Places> Edges;
		/** How long nothing has stood on the menu's screen, and how much is still seen of what did. */
		double Empty = 0.0;
		double PictureLight = 1.0;
		std::optional<FMenuPoint> Tap;
		std::optional<FMenuPoint> LetGo;
		std::optional<EMenuDeed> Deed;
		/** The pull is over, a roll with it, and what the menu has not taken of it is let go. */
		void DropPull();

		/** The finger that draws the menu along, from where it began to; what it did since the menu asked, in the screen's pixels. */
		std::optional<FMenuPoint> PullFrom;
		float PulledX = 0.0f;
		float PulledY = 0.0f;
		/** A list let go of while it moved goes on by itself, slower and slower. */
		float Rolling = 0.0f;
		/** How long what a finger asked for has waited for the menu. */
		double Waited = 0.0;
		/** Where a finger rests. */
		std::optional<FMenuPoint> Resting;
		/** Enter Name, whose letters are too small for a finger as the menu has them, and whether it is drawn in the menu's place: until another menu opens. */
		FNameBoard Board;
		bool bBoard = false;
	};
}
