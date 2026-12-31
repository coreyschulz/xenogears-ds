#pragma once

#include "Battle/BattlePanelFigures.h"
#include "SecondScreen/BattleBoard.h"
#include "SecondScreen/PanelPage.h"

namespace Weltall
{
	/**
	 * While a battle is fought: its instrument panel. The first screen keeps the scene, whom a choice is for, the damage and
	 * the words of an event; the party's figures, the commands and the lists are here, to be touched or gone through with the
	 * pad, whose cursor is seen on them.
	 */
	class FBattlePage final : public IPanelPage
	{
	public:
		void StartConsole(const FGameRun& Game) override;
		void Follow(FGameRun& Game, bool bNewProgram, bool bShown) override;
		void Open(FGameRun& Game) override;
		void Take(const FPanelGesture& Gesture, FGameRun& Game, FPanelHands& Hands) override;
		void Update(FGameRun& Game, FPanelHands& Hands, const FPanelTouch& Touch, double DeltaSeconds) override;
		FNewcomer Newcomer() const override { return Board.Newcomer(); }
		bool HasNews() const override { return Board.HasNews(); }
		void Draw(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch) override;
		FMenuParts ShowsBattleParts() const override;
		void DrawOver(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch) override;

	private:
		FBattlePanelReader Reader;
		FBattleBoard Board;
		BattleParts::FButtons Buttons;
	};
}
