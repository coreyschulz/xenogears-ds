#include "SecondScreen/TalkPage.h"

#include "Field/EventContext.h"
#include "Field/FieldRuntime.h"
#include "Game/FieldProgram.h"
#include "Game/GameLoop.h"
#include "Game/GameRun.h"
#include "Game/GameSession.h"
#include "Game/KernelState.h"
#include "Menu/MenuGameMenus.h"
#include "SecondScreen/PartyFigures.h"
#include "SecondScreen/SecondScreen.h"
#include "SecondScreen/TalkLetters.h"
#include "Text/MesCharacters.h"

#include <algorithm>
#include <cmath>

namespace Weltall
{
	namespace
	{
		constexpr int32 ListZone = 0;
		constexpr int32 AnswerZones = 100;
		constexpr int32 ZonesAQuestion = 16;
		static_assert(MostTalkAnswers <= ZonesAQuestion);

		constexpr FPanelRect WholeScreen{0.0f, 0.0f, static_cast<float>(FSecondScreen::Size.Width), static_cast<float>(FSecondScreen::Size.Height)};

		/** The player's button in the field, whichever of the controller's it is. */
		constexpr uint16 ConfirmButton = 0x20;

		/** The answers come and go; how long they are there before one can be touched, so that a tap meant to go on chooses none. */
		constexpr double ComeSeconds = 0.18;
		constexpr double GoSeconds = 0.14;
		constexpr double ReadySeconds = 0.3;
		constexpr double MarkSeconds = 0.1;

		/** The game's red arrow as its lists have it, five frames of it from here. */
		constexpr int32 ArrowFrames = 0x15B;

		const FFieldProgram* FieldOf(const FGameRun& Game)
		{
			return Game.Loop() != nullptr ? Game.Loop()->Field() : nullptr;
		}

		/** Whether the field's last frame ran its message windows: a tick, or a pass of a movie they show over. */
		bool RunsMessages(const FFieldProgram& Field)
		{
			const EFieldFrame Kind = Field.Runtime().LastFrame();
			return Field.TicksField() && (Kind == EFieldFrame::Tick || Kind == EFieldFrame::Movie);
		}

		/** The field while the player's button reaches its messages; null otherwise. */
		FEventContext* MessagesReached(FGameRun& Game)
		{
			FFieldProgram* const Field = Game.Loop() != nullptr ? Game.Loop()->Field() : nullptr;
			return Field != nullptr && !Game.HoldsGame() && RunsMessages(*Field) ? &Field->Runtime().Context() : nullptr;
		}

		/** Whether the player's button turns a page now and does nothing else. */
		bool WaitsForButton(const FFieldMessages& Messages)
		{
			bool bWaits = false;
			for (const FFieldMessageWindow& Window : Messages.Windows)
			{
				if (!Window.bOpen || (Window.Age != 0 && !Window.bFocus))
				{
					continue;
				}
				if (Window.bChoice)
				{
					return false;
				}
				bWaits |= Window.OpenTicks == 0 && Window.Text && Window.Text->IsStopped();
			}
			return bWaits;
		}

		FPanelRect PanelRect(const FScreenRect& Rect)
		{
			return {static_cast<float>(Rect.X), static_cast<float>(Rect.Y), static_cast<float>(Rect.Width), static_cast<float>(Rect.Height)};
		}

		float Smooth(float Way)
		{
			return Way * Way * (3.0f - 2.0f * Way);
		}
	}

	void FTalkPage::StartConsole(const FGameRun&)
	{
		Scene.End();
		History.StartConsole();
		Asked.reset();
		Shown.reset();
		Waited = 0;
	}

	void FTalkPage::Follow(FGameRun& Game, bool, bool)
	{
		const FFieldProgram* const Field = FieldOf(Game);
		const FGameSession* const Session = Game.Session();
		// A shop's keeper has often said the last there was to say before it.
		if (Field == nullptr || Session == nullptr || Game.Menus().Running() != nullptr)
		{
			Asked.reset();
			Waited = 0;
			bBroken = true;
			// A battle, a movie and a menu go back to the scene that called for them; the world map does not.
			if (Session == nullptr || Game.Loop() == nullptr || Game.Loop()->WorldMap() != nullptr)
			{
				Scene.End();
			}
			return;
		}
		if (!RunsMessages(*Field))
		{
			return;
		}
		const FEventContext& Context = Field->Runtime().Context();
		if (Context.RunningMap == FKernelState::TitleMap)
		{
			Scene.End();
			return;
		}
		const FFieldMessages& Messages = Context.Messages;
		const FTalkMoment Moment = FTalkMoment::Of(Context);
		Scene.Follow(Moment);
		bBroken = bBroken && !Moment.bSpeaks;
		const bool bHears = Messages.Text.Log != nullptr && History.Follow(*Messages.Text.Log, Messages, Scene.IsUnderWay());
		Asked = FTalkQuestion::Of(Messages, FMesCharacters::Of(Session->Text().Font.Encoding()));
		Waited = WaitsForButton(Messages) ? Waited + 1 : 0;
		ArrowFrame = Messages.CursorFrame;
		if (bHears)
		{
			bHeard = true;
			// A name may be the player's own, given a moment ago.
			Names.clear();
			for (int32 Character = 0; Character < FGameState::CharacterCount; ++Character)
			{
				Names.push_back(GameNameText(*Session, Character));
			}
		}
	}

	void FTalkPage::Open(FGameRun&)
	{
		List.Open();
		Shown.reset();
		Mark = 0.0f;
		bCaught = false;
	}

	void FTalkPage::GoOn(FGameRun& Game, FPanelHands& Hands) const
	{
		if (Waited < FTalkHistory::RestTicks || Hands.IsBusy() || MessagesReached(Game) == nullptr)
		{
			return;
		}
		for (const EPadButton Button : {EPadButton::Cross, EPadButton::Circle})
		{
			if ((Game.Session()->Pad().FirstPortButtons({.Buttons = FPadState::Bit(Button)}) & ConfirmButton) != 0)
			{
				Hands.Press(Button);
				return;
			}
		}
	}

	void FTalkPage::Take(const FPanelGesture& Gesture, FGameRun& Game, FPanelHands& Hands)
	{
		if (Gesture.Zone == ListZone)
		{
			switch (Gesture.Kind)
			{
			case FPanelGesture::EKind::Tapped:
				if (!bCaught)
				{
					GoOn(Game, Hands);
				}
				break;
			case FPanelGesture::EKind::Pulled:
				List.Pull(Gesture.ByY);
				break;
			case FPanelGesture::EKind::LetGo:
				List.LetGo(Gesture.ByY);
				break;
			}
			return;
		}
		if (Gesture.Kind != FPanelGesture::EKind::Tapped || !Shown || !Asked || !Shown->Question.IsSame(*Asked))
		{
			return;
		}
		const int32 Answer = Gesture.Zone - Shown->FirstZone;
		FEventContext* const Context = MessagesReached(Game);
		if (Context != nullptr && Answer >= 0 && Answer < ZonesAQuestion && Shown->Question.Choose(*Context, Answer))
		{
			Hands.Sound(Game, EPanelSound::Confirm);
			Shown->Question.Cursor = Answer;
			Asked.reset();
		}
	}

	void FTalkPage::Update(FGameRun& Game, FPanelHands&, const FPanelTouch& Touch, double DeltaSeconds)
	{
		bNews = std::exchange(bHeard, false);
		if (!Touch.IsTouched())
		{
			bCaught = false;
		}
		else if (List.Runs())
		{
			List.Stop();
			bCaught = true;
		}
		List.Update(Touch.IsHeld(ListZone), DeltaSeconds);

		const FGameSession* const Session = Game.Session();
		if (Asked && Session != nullptr)
		{
			if (!Shown || !Shown->Question.IsSame(*Asked))
			{
				Shown = FShownQuestion{*Asked, {}, AnswerZones + Questions * ZonesAQuestion};
				Questions = (Questions + 1) % 1024;
				for (const std::vector<FMesCode>& Answer : Asked->Answers)
				{
					Shown->Answers.push_back(FTalkWords::Of(Answer, Session->Text().Font));
				}
			}
			Shown->Question.Cursor = Asked->Cursor;
			Shown->Way = std::min(Shown->Way + static_cast<float>(DeltaSeconds / ComeSeconds), 1.0f);
			Shown->Seconds += DeltaSeconds;
			for (std::size_t Answer = 0; Answer < Asked->Answers.size(); ++Answer)
			{
				if (Touch.IsHeld(Shown->FirstZone + static_cast<int32>(Answer)))
				{
					// The game's cursor goes where the finger is, so that the first screen shows what lifting it chooses.
					if (FEventContext* const Context = MessagesReached(Game); Context != nullptr && Asked->PointAt(*Context, static_cast<int32>(Answer)))
					{
						Shown->Question.Cursor = static_cast<int32>(Answer);
					}
				}
			}
		}
		else if (Shown)
		{
			Shown->Way -= static_cast<float>(DeltaSeconds / GoSeconds);
			if (Shown->Way <= 0.0f)
			{
				Shown.reset();
			}
		}
		const float MarkStep = static_cast<float>(DeltaSeconds / MarkSeconds);
		Mark = std::clamp(Mark + (Waited >= FTalkHistory::RestTicks ? MarkStep : -MarkStep), 0.0f, 1.0f);
	}

	FTalkPage::FAnswerSet FTalkPage::SetAnswers(FPanelCanvas& Canvas, const std::vector<FTalkWords>& Answers)
	{
		FAnswerSet Set;
		for (const bool bLong : {false, true})
		{
			Set.Places = TalkAnswerPlaces(static_cast<int32>(Answers.size()), bLong);
			if (Set.Places.empty())
			{
				break;
			}
			// Where there are two columns, every pixel of a button is wanted for its words.
			const bool bNarrow = Set.Places.front().Width < Set.Places.back().X;
			Set.ArrowX = bNarrow ? 5.0f : 9.0f;
			Set.WordsX = bNarrow ? 18.0f : 26.0f;
			// All in one size, the largest every one of them fits its button in.
			const float Room = static_cast<float>(Set.Places.front().Width) - Set.WordsX - 4.0f;
			Set.Scale = 1.25f;
			while (Set.Scale > 0.75f && std::ranges::any_of(Answers, [&](const FTalkWords& Words) { return TalkWidth(Canvas, Words, Words.Glyphs, Set.Scale) > Room; }))
			{
				Set.Scale -= 0.25f;
			}
			if (Set.Scale >= 1.0f)
			{
				break;
			}
		}
		return Set;
	}

	void FTalkPage::DrawAnswers(FPanelCanvas& Canvas, FPanelTouch& Touch, const FAnswerSet& Set) const
	{
		const FTalkQuestion& Question = Shown->Question;
		const std::vector<FScreenRect>& Places = Set.Places;
		const float Down = (1.0f - Smooth(Shown->Way)) * (WholeScreen.Bottom() + 1.0f - static_cast<float>(Places.front().Y));
		const bool bReady = Asked && Shown->Way >= 1.0f && Shown->Seconds >= ReadySeconds;
		const float Slide = std::floor(Down * 4.0f) * 0.25f;
		const auto DrawAnswer = [&](std::size_t Answer, bool bLit)
		{
			const FPanelRect Button = PanelRect(Places[Answer]).Moved(0.0f, Slide);
			Canvas.Window(Button, bLit ? EPanelWindow::Lit : EPanelWindow::Slim);
			if (bLit)
			{
				const FPanelRect Arrow = Canvas.BoundsOf(EPanelSheet::Menu, ArrowFrames + ArrowFrame);
				Canvas.Picture(EPanelSheet::Menu, ArrowFrames + ArrowFrame, Button.X + Set.ArrowX, std::floor(Button.MiddleY() - Arrow.Height * 0.5f));
			}
			const FPanelCanvas::FClip Clip(Canvas, Button.Inset(2.0f));
			const FTalkWords& Words = Shown->Answers[Answer];
			DrawTalk(Canvas, Words, Words.Glyphs, Button.X + Set.WordsX, std::floor(Button.MiddleY() - FPanelCanvas::TextHeight * Set.Scale * 0.5f), Set.Scale, PanelInk::Plain,
				PanelInk::Plain);
		};
		// The chosen one's glow reaches under its neighbours.
		const std::size_t Chosen = static_cast<std::size_t>(std::clamp(Question.Cursor, 0, static_cast<int32>(Places.size()) - 1));
		DrawAnswer(Chosen, true);
		for (std::size_t Answer = 0; Answer < Places.size(); ++Answer)
		{
			if (Answer != Chosen)
			{
				DrawAnswer(Answer, false);
			}
			if (bReady)
			{
				Touch.Zone(Shown->FirstZone + static_cast<int32>(Answer), PanelRect(Places[Answer]));
			}
		}
	}

	void FTalkPage::Draw(const FGameRun&, FPanelCanvas& Canvas, FPanelTouch& Touch)
	{
		FPanelRect Area = WholeScreen;
		const FAnswerSet Answers = Shown ? SetAnswers(Canvas, Shown->Answers) : FAnswerSet();
		if (!Answers.Places.empty())
		{
			Area.TakeBottom(Smooth(Shown->Way) * (WholeScreen.Bottom() - static_cast<float>(Answers.Places.front().Y)));
		}
		Touch.Zone(ListZone, WholeScreen, EPanelZone::Pulled);
		List.Draw(Canvas, Area, History, Names);
		if (!Answers.Places.empty())
		{
			DrawAnswers(Canvas, Touch, Answers);
		}
		if (Mark > 0.0f)
		{
			constexpr float Scale = 1.5f;
			const FPanelRect Arrow = Canvas.BoundsOf(EPanelSheet::Menu, ArrowFrames + ArrowFrame);
			const uint8 Light = static_cast<uint8>(std::lround(128.0f * Mark));
			Canvas.PictureTurned(EPanelSheet::Menu, ArrowFrames + ArrowFrame, WholeScreen.Right() - 26.0f, WholeScreen.Bottom() - 6.0f - Arrow.Width * Scale,
				{.Tint = {Light, Light, Light}, .Scale = Scale});
		}
	}
}
