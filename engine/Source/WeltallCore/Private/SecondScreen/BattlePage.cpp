#include "SecondScreen/BattlePage.h"

#include "Game/GameRun.h"
#include "Game/GameSession.h"

namespace Weltall
{
	void FBattlePage::StartConsole(const FGameRun&)
	{
		Reader.Forget();
		Board.Forget();
	}

	void FBattlePage::Follow(FGameRun& Game, bool, bool)
	{
		Reader.Follow(Game);
		Board.Follow(Reader.Figures());
		if (FGameSession* const Session = Game.Session())
		{
			Buttons = BattleParts::FButtons(Session->Pad().HasJapaneseCommands());
		}
	}

	void FBattlePage::Open(FGameRun&)
	{
		Board.Forget();
		Board.Follow(Reader.Figures());
	}

	void FBattlePage::Take(const FPanelGesture& Gesture, FGameRun& Game, FPanelHands& Hands)
	{
		const FBattleBoard::FWish Wish = Board.Take(Gesture);
		if (Wish.Touch)
		{
			// The battle answers with its own sounds, also where it refuses.
			Game.TouchBattle(*Wish.Touch);
		}
		else if (Wish.bConfirms && !Hands.IsBusy())
		{
			Hands.Press(Game, EPanelButton::Confirm);
		}
	}

	void FBattlePage::Update(FGameRun& Game, FPanelHands&, const FPanelTouch& Touch, double DeltaSeconds)
	{
		Board.SetHeld(Game.HoldsGame());
		Board.SetGuides(Game.Settings().SecondScreen.bDeathblowGuide);
		Board.Update(Touch, DeltaSeconds);
	}

	void FBattlePage::Draw(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch)
	{
		Board.Draw(Canvas, Touch, Buttons, Game.Settings().SecondScreen.bEnemyDetails);
	}

	FMenuParts FBattlePage::ShowsBattleParts() const
	{
		return Board.ShowsResult() ? MenuParts({EMenuPart::Result}) : FMenuParts{0};
	}

	void FBattlePage::DrawOver(const FGameRun&, FPanelCanvas& Canvas, FPanelTouch& Touch)
	{
		Board.DrawOverResult(Canvas, Touch, Buttons);
	}
}
