#pragma once

#include "Foundation/Types.h"
#include "SecondScreen/PanelPage.h"

namespace Weltall
{
	/**
	 * The page while there is nothing to do below. At the title a finger starts the game, and goes on from the game over.
	 * While a movie plays the screen is dark; one that can be skipped is, by the button that a finger anywhere brings up:
	 * never by the first touch.
	 */
	class FQuietPage final : public IPanelPage
	{
	public:
		void Open(FGameRun& Game) override;
		/** Opened as the first screen is dark: the page comes up slowly, as after a movie. */
		void ComeUp() { Orb = 0.0; }
		void Take(const FPanelGesture& Gesture, FGameRun& Game, FPanelHands& Hands) override;
		void Update(FGameRun& Game, FPanelHands& Hands, const FPanelTouch& Touch, double DeltaSeconds) override;
		void Draw(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch) override;

	private:
		/** What the first screen shows meanwhile. */
		enum class EAbove : uint8
		{
			Anything,
			Title,
			GameOver,
			Movie,
			MovieToSkip,
		};
		static EAbove AboveOf(const FGameRun& Game);
		bool IsMovie() const { return Above == EAbove::Movie || Above == EAbove::MovieToSkip; }
		/** The first screen waits for the player's button, which a finger anywhere presses. */
		bool Waits() const { return Above == EAbove::Title || Above == EAbove::GameOver; }

		EAbove Above = EAbove::Anything;
		/** The words are the game over's rather than the title's. */
		bool bOver = false;
		/** How much is seen of the orb, of the words below it, and of the button to skip a movie. */
		double Orb = 1.0;
		double Words = 0.0;
		double Skip = 0.0;
		/** How long the button to skip is still offered. */
		double SkipSeconds = 0.0;
	};
}
