#include "SecondScreen/QuietPage.h"

#include "Field/EventContext.h"
#include "Field/FieldRuntime.h"
#include "Game/FieldMovie.h"
#include "Game/FieldProgram.h"
#include "Game/GameLoop.h"
#include "Game/GameRun.h"
#include "Game/KernelState.h"
#include "Game/MovieProgram.h"
#include "Game/TitleMarkDrawing.h"
#include "Menu/MenuGameMenus.h"
#include "Menu/OptionsText.h"
#include "SecondScreen/PanelHands.h"
#include "SecondScreen/SecondScreen.h"

#include <algorithm>

namespace Weltall
{
	namespace
	{
		enum EZone : int32
		{
			AnywhereZone,
			SkipZone,
		};

		constexpr float Width = static_cast<float>(FSecondScreen::Size.Width);
		constexpr float Height = static_cast<float>(FSecondScreen::Size.Height);
		constexpr FPanelRect WholeScreen{0.0f, 0.0f, Width, Height};
		constexpr FPanelRect SkipButton{Width / 2.0f - 43.0f, Height / 2.0f - 15.0f, 86.0f, 30.0f};

		constexpr double SkipOffered = 4.0;
		/** How long the orb takes to go before a movie, and each of the others to come or go. */
		constexpr double OrbSeconds = 1.5;
		constexpr double WordsSeconds = 0.4;
		constexpr double SkipFadeSeconds = 0.15;

		/** The title's picture is up and the game waits for its button, rather than on its way in or out. */
		constexpr int32 TitleStands = 250;

		double Toward(double Now, bool bShown, double Step)
		{
			return std::clamp(Now + (bShown ? Step : -Step), 0.0, 1.0);
		}
	}

	FQuietPage::EAbove FQuietPage::AboveOf(const FGameRun& Game)
	{
		const FGameLoop* const Loop = Game.Loop();
		if (Loop == nullptr)
		{
			return EAbove::Anything;
		}
		if (const FMovieProgram* const Program = Loop->Movie())
		{
			return Program->Player() != nullptr && Program->Player()->IsSkippable() ? EAbove::MovieToSkip : EAbove::Movie;
		}
		const FFieldProgram* const Field = Loop->Field();
		if (Field == nullptr || Game.Menus().Running() != nullptr)
		{
			return EAbove::Anything;
		}
		if (const FFieldMovie* const Movie = Field->Movie(); Movie != nullptr && Movie->View() != EFieldMovieView::InScene)
		{
			return (Movie->Request().Flags & FFieldMovieRequest::Skippable) != 0 ? EAbove::MovieToSkip : EAbove::Movie;
		}
		const FEventContext& Context = Field->Runtime().Context();
		if (Context.RunningMap != FKernelState::TitleMap)
		{
			return EAbove::Anything;
		}
		if (Context.Render.bDefeatPicture)
		{
			return Field->Runtime().TakesButtons() ? EAbove::GameOver : EAbove::Anything;
		}
		return FTitleMarkDrawing::Strength(Context.Render, false) >= TitleStands ? EAbove::Title : EAbove::Anything;
	}

	void FQuietPage::Open(FGameRun& Game)
	{
		Above = AboveOf(Game);
		Orb = IsMovie() ? 0.0 : 1.0;
		Words = Skip = SkipSeconds = 0.0;
	}

	void FQuietPage::Take(const FPanelGesture& Gesture, FGameRun& Game, FPanelHands& Hands)
	{
		if (Gesture.Kind != FPanelGesture::EKind::Tapped || Hands.IsBusy())
		{
			return;
		}
		if (Gesture.Zone == SkipZone)
		{
			Hands.Press(Game, EPanelButton::Confirm);
			SkipSeconds = 0.0;
		}
		else if (Waits())
		{
			// The title's script waits for this one alone, whatever its picture says.
			Hands.Press(Game, EPanelButton::Confirm);
		}
		else if (Above == EAbove::MovieToSkip)
		{
			SkipSeconds = SkipSeconds > 0.0 ? 0.0 : SkipOffered;
		}
	}

	void FQuietPage::Update(FGameRun& Game, FPanelHands&, const FPanelTouch& Touch, double DeltaSeconds)
	{
		Above = AboveOf(Game);
		Orb = Toward(Orb, !IsMovie(), DeltaSeconds / OrbSeconds);
		bOver = Waits() ? Above == EAbove::GameOver : bOver;
		Words = Toward(Words, Waits(), DeltaSeconds / WordsSeconds);
		SkipSeconds = Touch.IsHeld(SkipZone) ? SkipSeconds : std::max(SkipSeconds - DeltaSeconds, 0.0);
		Skip = Toward(Skip, SkipSeconds > 0.0 && Above == EAbove::MovieToSkip, DeltaSeconds / SkipFadeSeconds);
	}

	void FQuietPage::Draw(const FGameRun&, FPanelCanvas& Canvas, FPanelTouch& Touch)
	{
		namespace Text = OptionsText::SecondScreen;
		const auto Grey = [](double Light)
		{
			const uint8 Level = static_cast<uint8>(128.0 * Light);
			return FDrawColor{Level, Level, Level};
		};
		if (Waits() || Above == EAbove::MovieToSkip)
		{
			Touch.Zone(AnywhereZone, WholeScreen);
		}
		// Dark under a movie: the page goes and comes with its orb.
		if (Orb < 1.0)
		{
			Canvas.Dim(static_cast<float>(Orb));
		}
		// One of the menus' orbs, breathing; below it what a finger does.
		if (Orb > 0.0)
		{
			Canvas.Orb(Width / 2.0f - 8.0f, Height / 2.0f - 8.0f, Waits(), Grey(Orb * (0.35 + 0.4 * static_cast<double>(Canvas.Pulse(5.0)))));
		}
		if (Words > 0.0)
		{
			Canvas.Text(Width / 2.0f, Height / 2.0f + 22.0f, bOver ? Text::TouchToGoOn : Text::TouchToStart, Grey(Words), EPanelAlign::Middle);
		}
		if (Skip > 0.0)
		{
			const FPanelRect Button = SkipButton.Moved(0.0f, static_cast<float>(1.0 - Skip) * 6.0f);
			Canvas.Button(Button, Text::Skip, Touch.IsHeld(SkipZone));
			if (Above == EAbove::MovieToSkip && SkipSeconds > 0.0)
			{
				Touch.Zone(SkipZone, SkipButton.Inset(-6.0f));
			}
		}
	}
}
