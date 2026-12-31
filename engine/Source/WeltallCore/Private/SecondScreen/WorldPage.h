#pragma once

#include "Input/PadState.h"
#include "SecondScreen/PanelPage.h"
#include "SecondScreen/WorldChart.h"

#include <optional>
#include <vector>

namespace Weltall
{
	class FWorldMapProgram;

	/**
	 * While the party travels the world map: the world from above with the places the player knows and the party on it, the
	 * party and the menu's commands, laid out as the field's page is. A tap on the chart shows the world whole or what is
	 * about the party, a finger pulls it about, and what the confirm button would do where the party stands is a button on it.
	 */
	class FWorldPage final : public IPanelPage
	{
	public:
		void StartConsole(const FGameRun& Game) override;
		void Follow(FGameRun& Game, bool bNewProgram, bool bShown) override;
		void Open(FGameRun& Game) override;
		void Take(const FPanelGesture& Gesture, FGameRun& Game, FPanelHands& Hands) override;
		void Update(FGameRun& Game, FPanelHands& Hands, const FPanelTouch& Touch, double DeltaSeconds) override;
		void Draw(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch) override;

	private:
		/** What the confirm button does where the party stands: enters a place or boards the ship. */
		struct FHere
		{
			/** The place's name, its glyphs' codes; empty for the ship. */
			std::vector<uint8> Name;
			bool bBoards = false;
		};

		void FollowHere(const FWorldMapProgram& Program, const FMesEncoding& Encoding);
		/** Where the view belongs while nobody pulls it. */
		FWorldView Home(float Alpha) const;

		FWorldChart Chart;
		/** The view as it is shown, on its way to the one wanted. */
		FWorldView View;
		bool bViewSet = false;
		/** The whole world, rather than what is about the party. */
		bool bWhole = false;
		/** Where the player pulled the chart to, in the world's units from its home, and how long it stays there. */
		float PulledX = 0.0f;
		float PulledZ = 0.0f;
		double PulledSeconds = 0.0;
		/** The party goes where the player sends it and the picture is up, and the menu would open. */
		bool bInHand = false;
		bool bFree = false;
		std::optional<FHere> Here;
		/** Whether its button is at the chart's top (PanelParts::DoorRect). */
		std::optional<bool> bHereAtTop;
		EPadButton Confirm = EPadButton::Cross;
		/** Whether the game's small map was last hidden: Select, which hides it, steps the chart's scale. */
		std::optional<bool> bSmallMapHidden;
		/** How much the page is lit: less while a scene plays. */
		double Light = 1.0;
		/** How long the game has been played: a pause runs the game's own clock on and sets it back as it ends. */
		uint32 PlayTime = 0;
	};
}
