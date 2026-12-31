#pragma once

#include "Input/PadState.h"
#include "Presentation/DrawList.h"
#include "SecondScreen/AreaMap.h"
#include "SecondScreen/PanelLabels.h"
#include "SecondScreen/PanelPage.h"
#include "SecondScreen/PlaceNames.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Weltall
{
	class FGameSession;

	/**
	 * While the player walks a map: what the place is called, the map from above, with the people on it and the ways out,
	 * named where they lead to another place, the party, and the menu's commands. A finger pulls the map about, a tap on it
	 * shows it whole or near, and a tap on the compass stops it turning with the view. Where the game writes a door's name as
	 * the party comes to it, the way through is a button on the map.
	 */
	class FFieldPage final : public IPanelPage
	{
	public:
		void StartConsole(const FGameRun& Game) override;
		void Follow(FGameRun& Game, bool bNewProgram, bool bShown) override;
		void Open(FGameRun& Game) override;
		void Take(const FPanelGesture& Gesture, FGameRun& Game, FPanelHands& Hands) override;
		void Update(FGameRun& Game, FPanelHands& Hands, const FPanelTouch& Touch, double DeltaSeconds) override;
		void Draw(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch) override;

	private:
		/** The view the map belongs in now, Alpha of the way from the tick before to the last; where the player pulled it to is kept within the map. */
		FAreaMapView WantedView(float Alpha);
		/** The view is not to be eased but set: there was none, or it is of a map that comes out of the dark, whose camera turns to its place meanwhile. */
		bool IsViewLoose() const { return !bViewSet || MapLight < 1.0; }
		/** Where the party is on field map MapNumber. */
		void FollowPlace(const FGameSession& Session, int32 MapNumber);
		/** What stands beside a mark: where a way out leads that is open and leaves the place, as the game itself writes it there or else by the place's name; nothing beside any other. */
		std::string_view WordsFor(const FGameSession& Session, const FAreaMap::FSeenMark& Seen) const;
		/** The words beside the map's marks as they lie in a view, clear of the leader, of the compass and of the button of the door the party stands at. */
		FPanelLabelPlan PlanWords(const FGameSession& Session, FPanelCanvas& Canvas, const FAreaMapView& Of, const FPanelRect& Button, float Alpha) const;
		void DrawWords(const FGameSession& Session, FPanelCanvas& Canvas, const FPanelRect& Button, float Alpha);
		/** The map in its frame, or the last one while that goes dark. */
		void DrawMap(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch);

		FPlaceNames Names;
		/** Where the party is: the place's name, or the chapter's line where it has none. */
		std::string Place;
		/** What the top line says of it, on its way to that, and how much that is lit. */
		std::string ShownPlace;
		double PlaceLight = 1.0;
		FAreaMap Map;
		/** Which map the view and the labels are of (FAreaMap::Which). */
		std::optional<FAreaMap::FSubject> Viewed;
		FPanelLabels Labels;
		/** Whether the labels were set for the whole map. */
		bool bLabelledWhole = false;
		/** The view as it is shown, on its way to the one wanted. */
		FAreaMapView View;
		FAreaMapView Goal;
		bool bViewSet = false;
		/** The whole map in the frame, rather than the leader's surroundings. */
		bool bWhole = false;
		bool bTurns = true;
		/** Where the player pulled the map to, in the world's units from the leader, and how long it stays there. */
		float PulledX = 0.0f;
		float PulledZ = 0.0f;
		double PulledSeconds = 0.0;
		/** The map is set up, and the party does not leave it: what comes before that and after it is not seen on the first screen either. */
		bool bSettled = false;
		/** How much the map is lit: it goes dark as the party leaves it, and the next one comes out of the dark. */
		double MapLight = 0.0;
		/** The last map as it was last drawn, for the time it still takes to go dark once the next one is in its place, and how much it is lit. */
		std::vector<FDrawPrimitive> Gone;
		double GoneLight = 0.0;
		/** How much of the compass there is: little while the leader or a way out lies under it. */
		double CompassLight = 1.0;
		/** The way out the party stands at, whose name the first screen shows: the player's button takes it, or a touch of this page's own. */
		struct FDoorHere
		{
			std::string Name;
			/** Out into the world rather than into another part of the place. */
			bool bLeaves = false;
		};
		std::optional<FDoorHere> Door;
		/** Whether its button is at the map's top (PanelParts::DoorRect). */
		std::optional<bool> bDoorAtTop;
		EPadButton Confirm = EPadButton::Cross;
		/** The player has the party in hand, in a pause as well, and the menu opens now. */
		bool bInHand = false;
		/** Ticks in a row in which it has not been. */
		int32 HeldTicks = 0;
		bool bFree = false;
		/** It is held for no longer than a blow on the way holds it, so far: the page looks as it did, and opens nothing. */
		bool bBriefly = false;
		/** How much the page is lit: less while a scene plays. */
		double Light = 1.0;
		/** How long the game has been played: a pause runs the game's own clock on and sets it back as it ends. */
		uint32 PlayTime = 0;
	};
}
