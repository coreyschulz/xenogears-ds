#include "SecondScreen/PanelHands.h"

#include "Game/GameRun.h"
#include "Game/GameSession.h"
#include "Menu/MenuButtonIcons.h"
#include "Menu/MenuGameSound.h"
#include "Sound/GameSoundSession.h"

namespace Weltall
{
	namespace
	{
		/**
		 * How long a button is held, and let go before the next: three vertical blanks each, so that whatever the game's
		 * frame is (two in the field), one of its frames sees it pressed and one sees it up.
		 */
		constexpr double HeldSeconds = 3.0 / 60.0;
		constexpr double UpSeconds = 3.0 / 60.0;
		/** A long press. The scripts at a city's doors close the name first, and go in if the button is held three field frames later. */
		constexpr double LongSeconds = 12.0 / 60.0;
	}

	void FPanelHands::Press(uint16 Buttons)
	{
		Asked.push_back({Buttons, HeldSeconds});
	}

	void FPanelHands::PressLong(EPadButton Button)
	{
		Asked.push_back({FPadState::Bit(Button), LongSeconds});
	}

	void FPanelHands::Press(const FGameRun& Game, EPanelButton Button)
	{
		Press(MenuRoleButton(static_cast<uint16>(Button), Game.Identity().bJapaneseCommands));
	}

	void FPanelHands::Forget()
	{
		Asked.clear();
		Holding = 0;
	}

	uint16 FPanelHands::Advance(double DeltaSeconds)
	{
		const uint16 Held = Holding;
		Holding = 0;
		if (Pressing)
		{
			Pressing->Seconds += DeltaSeconds;
			if (Pressing->Seconds >= Pressing->HeldFor + UpSeconds)
			{
				Pressing.reset();
			}
		}
		if (!Pressing && !Asked.empty())
		{
			Pressing = Asked.front();
			Asked.pop_front();
		}
		const bool bDown = Pressing && Pressing->Seconds < Pressing->HeldFor;
		return static_cast<uint16>(Held | (bDown ? Pressing->Buttons : 0));
	}

	void FPanelHands::Sound(const FGameRun& Game, EPanelSound Effect) const
	{
		const FGameSession* const Session = Game.Session();
		if (Session != nullptr && Game.Settings().SecondScreen.bSounds)
		{
			FMenuGameSound(*Session->Sound().Sound(), Session->Sound().Resident().MainEffects).PlaySystemEffect(static_cast<uint8>(Effect));
		}
	}
}
