#pragma once

#include "SecondScreen/PanelPage.h"
#include "SecondScreen/TalkHistory.h"
#include "SecondScreen/TalkList.h"
#include "SecondScreen/TalkQuestion.h"
#include "SecondScreen/TalkScene.h"
#include "SecondScreen/TalkText.h"

#include <optional>
#include <string>
#include <vector>

namespace Weltall
{
	/**
	 * While somebody speaks: what was said before, to read again, and the answers to a question to touch. A tap goes on as the
	 * player's button does. The one speaking, their window and what is typed in it stay on the first screen.
	 */
	class FTalkPage final : public IPanelPage
	{
	public:
		void StartConsole(const FGameRun& Game) override;
		void Follow(FGameRun& Game, bool bNewProgram, bool bShown) override;
		void Open(FGameRun& Game) override;
		void Take(const FPanelGesture& Gesture, FGameRun& Game, FPanelHands& Hands) override;
		void Update(FGameRun& Game, FPanelHands& Hands, const FPanelTouch& Touch, double DeltaSeconds) override;
		bool HasNews() const override { return bNews; }
		void Draw(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch) override;

		/** Whether it is the field's page now: a conversation is under way (FTalkScene), and there is something to read. The first line of all is that once it is whole. */
		bool IsUnderWay() const { return Scene.IsUnderWay() && !bBroken && !History.Entries().empty(); }
		/** A battle, a movie or a menu came into the conversation, and since then nobody has spoken yet: whether it goes on is still to be seen. */
		bool IsBroken() const { return Scene.IsUnderWay() && bBroken; }

	private:
		/** A question's buttons: where they are, where the arrow and the words begin in each and how large those are. */
		struct FAnswerSet
		{
			std::vector<FScreenRect> Places;
			float ArrowX = 0.0f;
			float WordsX = 0.0f;
			float Scale = 1.0f;
		};
		static FAnswerSet SetAnswers(FPanelCanvas& Canvas, const std::vector<FTalkWords>& Answers);

		/** The question as it is shown, which it is a little longer than it is asked. */
		struct FShownQuestion
		{
			FTalkQuestion Question;
			std::vector<FTalkWords> Answers;
			/** Its answers' first zone: another question's are others, so that a finger never lifts from an answer it did not touch. */
			int32 FirstZone = 0;
			/** How far its buttons are in their places, 0 to 1. */
			float Way = 0.0f;
			double Seconds = 0.0;
		};

		/** The player's button pressed for a tap, if the first screen's window waits for it. */
		void GoOn(FGameRun& Game, FPanelHands& Hands) const;
		void DrawAnswers(FPanelCanvas& Canvas, FPanelTouch& Touch, const FAnswerSet& Set) const;

		FTalkScene Scene;
		bool bBroken = false;
		FTalkHistory History;
		FTalkList List;
		/** The characters' names by their numbers. */
		std::vector<std::string> Names;

		/** The question the game asks now. */
		std::optional<FTalkQuestion> Asked;
		std::optional<FShownQuestion> Shown;
		int32 Questions = 0;
		/** For how many ticks a page has waited for the button. */
		int32 Waited = 0;
		/** The frame of the game's own arrows (FFieldMessages::CursorFrame), which this page's move with. */
		int32 ArrowFrame = 0;
		float Mark = 0.0f;
		/** The finger on the screen stopped the list as it went on from a pull. */
		bool bCaught = false;
		/** Something was said since the last display frame; in it. */
		bool bHeard = false;
		bool bNews = false;
	};
}
