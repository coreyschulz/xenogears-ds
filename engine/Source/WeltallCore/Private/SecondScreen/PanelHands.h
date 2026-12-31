#pragma once

#include "Foundation/Types.h"
#include "Input/PadState.h"

#include <deque>
#include <optional>

namespace Weltall
{
	class FGameRun;

	/** The game's buttons by what they do, as its logical bits: which of the controller's each is depends on the release (MenuRoleButton). */
	enum class EPanelButton : uint16
	{
		/** Opens the menu in the field and on the world map. */
		Menu = 0x10,
		Confirm = 0x20,
		Cancel = 0x40,
	};

	/** The menus' own sounds, by the kernel's numbers for them (IMenuSound::PlaySystemEffect). */
	enum class EPanelSound : uint8
	{
		Cursor = 1,
		Confirm = 2,
		Cancel = 3,
		/** Something that cannot be had. */
		Refused = 4,
	};

	/**
	 * What the second screen does on the player's behalf: presses the controller's buttons, one after the other as a thumb
	 * would, and makes the menus' sounds.
	 */
	class FPanelHands
	{
	public:
		/** One press of the buttons (FPadState::Bit), after those asked for before it. */
		void Press(uint16 Buttons);
		void Press(EPadButton Button) { Press(FPadState::Bit(Button)); }
		/** As long a press as a thumb's: for where the game looks, some frames after a button went down, whether it is held. */
		void PressLong(EPadButton Button);
		void Press(const FGameRun& Game, EPanelButton Button);
		/** The buttons held for this display frame: said again in each while they are. */
		void Hold(uint16 Buttons) { Holding |= Buttons; }
		/** What was asked for and not yet pressed is not pressed any more. */
		void Forget();
		/** Presses are still to be made, or to be let go of. */
		bool IsBusy() const { return Pressing.has_value() || !Asked.empty(); }

		/** A display frame's time passes; the buttons held in it. */
		uint16 Advance(double DeltaSeconds);

		/** Heard through Game's sound, unless the player has the screen silent. */
		void Sound(const FGameRun& Game, EPanelSound Effect) const;

	private:
		struct FPress
		{
			uint16 Buttons;
			double HeldFor;
			/** How long it has been held, then let go. */
			double Seconds = 0.0;
		};

		std::deque<FPress> Asked;
		std::optional<FPress> Pressing;
		uint16 Holding = 0;
	};
}
