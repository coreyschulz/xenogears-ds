#pragma once

#include "Display/GameDisplay.h"
#include "Foundation/Result.h"
#include "Game/GameRun.h"
#include "Host/GameContent.h"
#include "SecondScreen/SecondScreen.h"

#include <filesystem>
#include <functional>
#include <memory>

namespace Weltall::Sdl
{
	/** The game (FGameRun) and its display, as this frontend runs them. */
	class FGameHost final : private IGameRunView
	{
	public:
		/** What the game reads beside its discs. */
		struct FFiles
		{
			/** The port's own content; it must outlive the host. */
			const IGameContent& Content;
			/** The player's mods. */
			std::filesystem::path Mods;
		};

		/** Starts the game's sound afresh, as the console's start-up does, and returns it; null when it cannot. It must outlive the next call. */
		using FStartSound = std::function<FGameSoundSession*()>;

		/**
		 * The game powered on with Disc, and OtherDisc beside it where the player has it, its display kept on DisplayDevice (all
		 * must outlive the host); the reason when it cannot start.
		 */
		static TResult<std::unique_ptr<FGameHost>> PowerOn(const FIso9660& Disc, const FIso9660* OtherDisc, const FFiles& Files, FStartSound StartSound,
			const FPlayerSettings& Settings, IDisplayDevice& DisplayDevice);

		/** As PowerOn, a new game that enters field map Number at once, as Staged leaves it (FGameRun::EnterField). */
		static TResult<std::unique_ptr<FGameHost>> EnterField(const FIso9660& Disc, const FIso9660* OtherDisc, const FFiles& Files, FStartSound StartSound,
			const FPlayerSettings& Settings, IDisplayDevice& DisplayDevice, uint16 Number, FGameRun::FStateStaged Staged);

		/** The game, which takes what the frontend has for it. */
		FGameRun& Run() { return Game; }

		/** The second display's screen, which leaves the first whole until it is shown. */
		FSecondScreen& Second() { return SecondScreen; }

		/** What the display shows of the game now; it must be let go before DisplayDevice. */
		FDisplayFrame Capture();
		/** What the second display shows; let go as the first's. */
		FDisplayFrame CaptureSecond();

	private:
		FGameHost(FGameRunSetup Setup, IDisplayDevice& DisplayDevice);

		/** What a game of these runs with. */
		static FGameRunSetup SetupOf(const FIso9660& Disc, const FIso9660* OtherDisc, const FFiles& Files, FStartSound StartSound, const FPlayerSettings& Settings);

		void StartConsole() override;
		void Follow(bool bNewProgram) override;

		FGameDisplay Display;
		FSecondScreen SecondScreen;
		FGameRun Game;
	};
}
