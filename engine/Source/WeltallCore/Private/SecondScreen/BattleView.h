#pragma once

#include "Battle/BattlePanelFigures.h"
#include "Battle/BattleTouch.h"
#include "Foundation/Types.h"
#include "SecondScreen/BattleParts.h"
#include "SecondScreen/PanelCanvas.h"
#include "SecondScreen/PanelGeometry.h"
#include "SecondScreen/PanelTouch.h"

#include <span>

namespace Weltall
{
	/** What the battle's page shows below the members, one thing at a time. */
	enum class EBattleView : uint8
	{
		/** Nobody is asked anything: who stands against the party. */
		Calm,
		Ring,
		Attack,
		/** The Ethers, the items, a gear's Specials. */
		List,
		Combo,
		Target,
		/** An event of the story plays (FBattlePanelFigures::bScene): there is nothing here but the mark that a touch goes on, where a message waits for it. */
		Scene,
		/** The battle's own windows of what was won. */
		Result,
	};

	/** What can be touched in a view, numbered from the view's first zone on. */
	namespace BattleZone
	{
		inline constexpr int32 Back = 0;
		/** Takes what is chosen; in the Combo menu the word to go. */
		inline constexpr int32 Take = 1;
		inline constexpr int32 Anywhere = 2;
		/** The list itself, to be pulled. */
		inline constexpr int32 List = 3;
		/** Over all the others, where the last tap was, as long as a second one there can have been meant for the view before: it does nothing. */
		inline constexpr int32 LastTap = 4;
		/** And an EBattleRingCommand, an EBattlePress, a combatant's number, a row's Entry. */
		inline constexpr int32 Commands = 10;
		inline constexpr int32 Presses = 30;
		inline constexpr int32 Slots = 40;
		inline constexpr int32 Rows = 100;
		/** And a Deathblow's presses as one number (NumberOf): the list of them changes with every press. */
		inline constexpr int32 Deathblows = 1000;
		inline constexpr int32 Count = 100000;

		/** A run of presses as a number of its own among all that a turn can hold. */
		constexpr int32 NumberOf(std::span<const EBattlePress> Run)
		{
			int32 Number = 0;
			for (const EBattlePress Press : Run)
			{
				Number = Number * 4 + static_cast<int32>(Press) + 1;
			}
			return Number;
		}
	}

	/** A list's place under the finger that pulls it, and under the pad's cursor, which it follows. */
	class FBattleListScroll
	{
	public:
		void Forget() { *this = FBattleListScroll(); }

		/** The finger went by so many pixels, then let go at so many a second. */
		void Pull(float ByY);
		void LetGo(float Speed) { Run = Speed; }
		/** A finger that comes down on it holds it where it is. */
		void Stop() { Run = 0.0f; }
		void Update(bool bHeld, double DeltaSeconds);
		/** How far the list has gone since the player saw where to put the finger that comes down now. */
		float Slipped() const;

		/** How long the list is and how much of it is shown at once. */
		void Fit(float Length, float Shown);
		/** Goes to where what lies from Top to Bottom of the list is seen whole; bAtOnce without a way there. */
		void Show(float Top, float Bottom, bool bAtOnce);
		/** Whether most of what lies there is seen, or will be once the list has got where it is going. */
		bool Sees(float Top, float Bottom) const;

		/** How far down the list its first pixel seen is, to the display's own pixels. */
		float Offset() const;
		bool CanMove() const { return Most > 0.0f; }
		/** The bar that tells where in the list one is, at Area's right edge. */
		void DrawBar(FPanelCanvas& Canvas, const FPanelRect& Area) const;

	private:
		float At = 0.0f;
		float To = 0.0f;
		/** Where it was a moment ago: it follows At. */
		float Seen = 0.0f;
		float Most = 0.0f;
		float Window = 0.0f;
		float Run = 0.0f;
		bool bGoes = false;
	};

	/** What a view is drawn with and from. */
	struct FBattleViewFrame
	{
		FPanelCanvas& Canvas;
		FPanelTouch& Touch;
		/** As the view was last asked for: they stay while the battle carries a choice out. */
		const FBattlePanelFigures& Figures;
		const BattleParts::FButtons& Buttons;
		const FBattleListScroll& Scroll;
		/** The number of the view's first zone: no two views in a row have the same, so a finger never means what it did not see. */
		int32 FirstZone = 0;
		/** Touches are taken. */
		bool bTakes = false;
		/** The player has it that the enemies' HP and the like are told. */
		bool bTells = false;
		/** The player has it that the Deathblows a member could learn now are listed too. */
		bool bGuides = false;
		/** How lit the attack mode's buttons are: less while a blow falls that nothing can be added to. */
		float ButtonLight = 1.0f;
		/** The attack mode as its turn began, which its parts keep their places by as the targets and the Deathblows become fewer. */
		struct FAttackStart
		{
			int32 Targets = 1;
			/** There are any to list: with few AP a member may have learned some and reach none. */
			bool bDeathblows = false;
		};
		FAttackStart AttackStart{};
		/** In a scene: how much there is of the mark that a touch goes on, 0 to 1, and whether the members are there above it. */
		float Mark = 0.0f;
		bool bMembers = true;

		/** The attack mode's blows fall and nothing can be added to them: no finger changes anything. */
		bool Rests() const { return ButtonLight < 1.0f; }
		bool IsHeld(int32 Zone) const { return bTakes && !Rests() && Touch.IsHeld(FirstZone + Zone); }
		/** Whether a target is lit: those the game's cursor is on, unless a finger rests on another, which alone is while it does. */
		bool IsLit(const FBattlePanelTarget& Target) const;
		void Zone(int32 Zone, const FPanelRect& Rect, EPanelZone Kind = EPanelZone::Button) const
		{
			if (bTakes)
			{
				Touch.Zone(FirstZone + Zone, Rect, Kind);
			}
		}
	};

	/** The views below the members' panels, each in a file of its own but for the small ones. */
	namespace BattleViews
	{
		void DrawCalm(const FBattleViewFrame& View);
		void DrawRing(const FBattleViewFrame& View);
		void DrawAttack(const FBattleViewFrame& View);
		void DrawList(const FBattleViewFrame& View);
		void DrawCombo(const FBattleViewFrame& View);
		void DrawTarget(const FBattleViewFrame& View);
		void DrawScene(const FBattleViewFrame& View);

		/** How long a list of the view is and which part of it the game's cursor is on, for its scroll; bThere is false for a view without. */
		struct FListSpan
		{
			bool bThere = false;
			float Length = 0.0f;
			float Seen = 0.0f;
			float CursorTop = 0.0f;
			float CursorBottom = 0.0f;
		};
		FListSpan ListSpanOf(EBattleView View, const FBattlePanelFigures& Figures);
		FListSpan AttackSpanOf(const FBattlePanelFigures& Figures, const FBattleViewFrame::FAttackStart& Start, bool bGuides);
		/** Whether the attack mode has any Deathblow to list as it stands, with bGuides also of those to learn. */
		bool ListsDeathblows(const FBattlePanelAttack& Attack, bool bGuides);

		/** The glow of a button if a finger rests on it: drawn before the windows it must not lie on. */
		void GlowHeld(const FBattleViewFrame& View, int32 Zone, const FPanelRect& Rect);
		/** The button back at the bottom's left, with the pad's own for it; bEndsTurn: there is no way back, only to the turn's end. */
		void DrawBack(const FBattleViewFrame& View, bool bEndsTurn = false);
		/** The button that takes what the cursor is on, as the pad's own for it does. */
		void DrawTake(const FBattleViewFrame& View, const FPanelRect& Rect, bool bEnabled);
		/** The same as a cell among others that the pad's cursor goes to: it is lit and the pad's button is for it only where bChosen. */
		void DrawTakeCell(const FBattleViewFrame& View, const FPanelRect& Rect, bool bChosen, bool bEnabled);
		/** The game waits for the player: the red arrow that its messages have, and the button. */
		void DrawGoOn(const FBattleViewFrame& View, FPanelPoint Middle);
	}
}
