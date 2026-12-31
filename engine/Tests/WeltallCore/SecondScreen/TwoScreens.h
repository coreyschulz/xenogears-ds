#pragma once

#include "../Display/FakeDisplayDevice.h"
#include "Display/GameDisplay.h"
#include "Field/EventContext.h"
#include "Field/FieldRuntime.h"
#include "Game/FieldProgram.h"
#include "Game/GameLoop.h"
#include "Game/GameRun.h"
#include "Game/GameSession.h"
#include "Game/GameState.h"
#include "SecondScreen/SecondScreen.h"
#include "Support/PlayedRun.h"

#include <catch_amalgamated.hpp>

#include <variant>
#include <vector>

namespace Weltall::Testing
{
	/** A played game on two displays, or on the first alone, as a frontend shows it: the second screen's touches hold their buttons, and both screens are drawn after every display frame. */
	struct FTwoScreens : FPlayedRun
	{
		explicit FTwoScreens(const FIso9660& Disc, const FPlayerSettings& Settings = {}, bool bBelow = true) : FPlayedRun(Disc, Settings) { Second.SetShown(bBelow); }

		void StartConsole() override
		{
			FPlayedRun::StartConsole();
			Display.StartConsole(*Run);
			Second.StartConsole(*Run);
		}

		void Follow(bool bNewProgram) override
		{
			FPlayedRun::Follow(bNewProgram);
			Display.Follow(*Run, bNewProgram);
			Second.Follow(*Run, bNewProgram);
		}

		/** Display frames with Held down, and what the second screen's touches hold. */
		void Show(int32 DisplayFrames = 1, FPadState Held = {})
		{
			for (int32 Shown = 0; Shown < DisplayFrames; ++Shown)
			{
				Second.Update(*Run, DisplaySeconds);
				Pressed |= Second.HeldButtons();
				FPadState All = Held;
				All.Buttons |= Second.HeldButtons();
				Play(1, All);
				Display.SetShownElsewhere(Second.IsShown() ? Second.TakenOver(*Run) : FShownElsewhere{});
				Display.Capture(*Run, First);
				Second.Capture(*Run, Display, Below);
			}
		}

		/** Shows the game until Reached, which has to come within so many seconds. */
		template <typename FReached>
		void ShowUntil(int32 Seconds, FReached&& Reached)
		{
			for (int32 Shown = 0; Shown < Seconds * 60; ++Shown)
			{
				if (Reached())
				{
					return;
				}
				Show();
			}
			FAIL("what the test waits for did not come");
		}

		/** A finger on the second screen, in its own pixels. */
		void Touch(EPanelTouch Kind, float X, float Y)
		{
			constexpr FScreenSize Size = FSecondScreen::Size;
			Second.Touch(Kind, 1, X / static_cast<float>(Size.Width), Y / static_cast<float>(Size.Height), Size.Width * 4, Size.Height * 4);
		}

		/** A finger down there for a few frames, and Frames after it. */
		void Tap(float X, float Y, int32 Frames = 1)
		{
			Touch(EPanelTouch::Down, X, Y);
			Show(4);
			Touch(EPanelTouch::Lifted, X, Y);
			Show(Frames);
		}

		/** A finger that goes by so much in so many frames, and is still down at the end. */
		void Pull(float X, float Y, float ByX, float ByY, int32 Frames)
		{
			Touch(EPanelTouch::Down, X, Y);
			Show();
			for (int32 Frame = 1; Frame <= Frames; ++Frame)
			{
				const float Share = static_cast<float>(Frame) / static_cast<float>(Frames);
				Touch(EPanelTouch::Moved, X + ByX * Share, Y + ByY * Share);
				Show();
			}
		}

		/** What the second screen's page is drawn of. */
		const std::vector<FDrawPrimitive>& Page() const
		{
			const FDisplayListPart* const Part = Below.Layers.empty() ? nullptr : std::get_if<FDisplayListPart>(&Below.Layers[0]);
			REQUIRE(Part != nullptr);
			return Part->List->Latest.Primitives;
		}

		const FFieldProgram* FieldNow() const { return Run->Loop() != nullptr ? Run->Loop()->Field() : nullptr; }
		FEventContext& Context() { return Field().Runtime().Context(); }

		/** The player walks the map. */
		bool IsWalking()
		{
			if (FieldNow() == nullptr || !FieldNow()->TicksField())
			{
				return false;
			}
			const FEventContext& Now = Context();
			return Now.bFieldRunning && Now.PlayerLock == 0 && Now.bPlayerControlled && !Now.bMenuLocked && Now.Messages.OpenMask == 0;
		}

		/** Goes to a field map as the story has it at a point, until the player has the party in hand there and the page is lit. */
		void Walk(int32 Map, uint16 Story = 0)
		{
			REQUIRE_FALSE(Run->EnterField(static_cast<uint16>(Map), [Story](FGameSession& Session) { Session.Game().SetSavedEventVariable(0, Story); }));
			ShowUntil(20, [&] { return IsWalking() && Context().RunningMap == Map; });
			Show(60);
		}

		FFakeDisplayDevice Device;
		FGameDisplay Display{Device, "1.0"};
		FSecondScreen Second{Device};
		FDisplayFrame First;
		FDisplayFrame Below;
		/** Every button the second screen held so far. */
		uint16 Pressed = 0;
	};
}
