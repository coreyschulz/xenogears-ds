#pragma once

#include "Battle/BattlePanelFigures.h"
#include "Battle/BattleTouch.h"
#include "Foundation/Types.h"
#include "SecondScreen/BattleParts.h"
#include "SecondScreen/BattleView.h"
#include "SecondScreen/PanelCanvas.h"
#include "SecondScreen/PanelHands.h"
#include "SecondScreen/PanelPage.h"
#include "SecondScreen/PanelTouch.h"

#include <array>
#include <optional>

namespace Weltall
{
	/**
	 * The battle's instrument panel: the members' figures along the top, and below them what the battle asks of the player.
	 * It works from the battle's figures alone (FBattlePanelFigures) and says what a finger asks of the game, so it needs
	 * neither a battle nor a console.
	 *
	 * The battle goes through states in which it asks nothing for a few frames: a window closes, a blow falls. The board
	 * keeps what it shows through those, with the figures it was asked with last, and only goes calm when nothing follows.
	 */
	class FBattleBoard
	{
	public:
		/** The ring in the place of anything but another member's ring, as after a button back to it: one tap there can spend a turn. */
		IPanelPage::FNewcomer Newcomer() const { return Came; }

		/** What a finger asks of the game. */
		struct FWish
		{
			std::optional<FBattleTouch> Touch;
			/** The confirm button, pressed as a thumb would. */
			bool bConfirms = false;
		};

		/** Another game, or the page is opened anew: nothing is on its way. */
		void Forget();

		/** The battle ran a frame. */
		void Follow(const FBattlePanelFigures& Figures);
		/** A screen of the port's own stands over the first screen and holds the battle: it rests as in a pause. */
		void SetHeld(bool bInHeld) { bHeld = bInHeld; }
		/** The player's option: the attack mode also lists the Deathblows that the member could learn now. */
		void SetGuides(bool bInGuides);
		/** A display frame's time passes. */
		void Update(const FPanelTouch& Touch, double DeltaSeconds);
		FWish Take(const FPanelGesture& Gesture);

		/** Something the player is to answer came up in this display frame. */
		bool HasNews() const { return bNews; }

		void Draw(FPanelCanvas& Canvas, FPanelTouch& Touch, const BattleParts::FButtons& Buttons, bool bTells) const;

		EBattleView Shown() const { return View.Kind; }
		/** The game's own windows of the result are to be drawn over the board, and what the board has over those. */
		bool ShowsResult() const { return View.Kind == EBattleView::Result; }
		void DrawOverResult(FPanelCanvas& Canvas, FPanelTouch& Touch, const BattleParts::FButtons& Buttons) const;

	private:
		/** What is shown, and for whom: another member's ring is another view. */
		struct FView
		{
			EBattleView Kind = EBattleView::Calm;
			EBattleAsk List = EBattleAsk::Nothing;
			int32 Actor = -1;

			bool operator==(const FView&) const = default;
		};

		/** A member's HP on their way down to what they are. */
		struct FHurt
		{
			/** Whose HP they are: another member's or, as they board their gear, the gear's begin anew. */
			int32 Body = -1;
			int32 Hp = 0;
			float Shown = 0.0f;
			float Light = 0.0f;
			double Seconds = 0.0;
		};

		static FView ViewOf(const FBattlePanelFigures& Figures);
		/** Whether the view stays though nothing is asked at the moment. */
		bool Lingers() const;
		void Change(const FView& To);
		bool IsStill() const { return bHeld || Latest.bPaused; }
		/** A finger that comes down on the list stops it where a pull has left it running, and mostly that is all it was to do. */
		void FollowFinger(bool bOnList);
		void FollowHurt(double DeltaSeconds);
		/** What the attack mode has had at its most since it came up. */
		void KeepAttackStart();
		/** Whom the thing chosen in the list is for: somebody of the other side can mostly be chosen too, but is seldom meant. */
		bool IsMeant(const FBattlePanelTarget& Target) const;
		FBattleViewFrame FrameOf(FPanelCanvas& Canvas, FPanelTouch& Touch, const BattleParts::FButtons& Buttons, bool bTells) const;
		void DrawMembers(const FBattleViewFrame& Frame) const;
		void DrawView(const FBattleViewFrame& Frame) const;
		bool Takes() const;

		/** As the battle was in its last frame, kept while the page fades after it. */
		FBattlePanelFigures Latest;
		/** As it was when it last asked for what is shown. */
		FBattlePanelFigures Asked;
		bool bThere = false;
		bool bHeld = false;
		bool bGuides = false;
		FView View;
		/** How lit the whole is, and the view below the members. */
		float Presence = 0.0f;
		float Light = 0.0f;
		/** How far the attack mode's buttons have gone to rest while a blow falls. */
		float Rest = 0.0f;
		/** Since the view came, and since the battle last asked something. */
		double Since = 0.0;
		double Unasked = 0.0;
		/** How long nothing has kept the view any more. */
		double Unkept = 0.0;
		int32 Views = 0;
		/** The last view that asked something, and what came up in the place of another one. */
		EBattleView LastAsked = EBattleView::Calm;
		IPanelPage::FNewcomer Came;
		/** The members are there from the fight's beginning on: a scene before it has none of them on the first screen either. */
		bool bFights = false;
		float MembersLight = 0.0f;
		/** Of the mark that a touch goes on, in a scene. */
		float Mark = 0.0f;
		/** Where the last tap was, whatever it was for, and how long ago. */
		FPanelPoint LastTap{};
		double SinceTap = 60.0;
		/** Where a tap on a row took it, and how long ago; or where the last one was that was let go for it. */
		FPanelPoint RowTap{};
		double SinceRowTap = 60.0;
		bool bNews = false;
		std::array<FHurt, 3> Hurts;
		FBattleViewFrame::FAttackStart AttackStart;
		FBattleListScroll Scroll;
		int32 CursorSeen = -1;
		bool bWasOnList = false;
		/** The finger that is down has met the list elsewhere than where it was seen: it chooses none of its rows. */
		bool bCaught = false;
	};
}
