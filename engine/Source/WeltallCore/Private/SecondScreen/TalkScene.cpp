#include "SecondScreen/TalkScene.h"

#include "Field/EventContext.h"
#include "Field/EventMachine.h"
#include "Field/FieldCutscenes.h"
#include "SecondScreen/FieldMarks.h"

#include <algorithm>

namespace Weltall
{
	namespace
	{
		constexpr uint16 DirectionButtons = 0xF000;

		/**
		 * Whether somebody's touch script is at work. Whoever the party stands against has theirs started anew in every tick,
		 * and most of them do nothing at all: one that has not left its beginning says nothing about them.
		 */
		bool RunsTouchScript(const FEventContext& Context, int32 Actor)
		{
			const FEventActorState* const State = Context.StateOf(Actor);
			return State != nullptr && Context.Scripts != nullptr && Actor < Context.Scripts->ActorCount() && std::ranges::any_of(State->Threads, [&](const FEventThread& Thread)
			{
				return !Thread.IsFree() && Thread.Script == FEventMachine::TouchScript && Thread.Pc != Context.Scripts->EntryPoint(Actor, FEventMachine::TouchScript);
			});
		}

		bool RunsAnyTouchScript(const FEventContext& Context)
		{
			for (int32 Actor = 0; Actor < static_cast<int32>(Context.States.size()); ++Actor)
			{
				if (RunsTouchScript(Context, Actor))
				{
					return true;
				}
			}
			return false;
		}
	}

	FTalkMoment FTalkMoment::Of(const FEventContext& Context)
	{
		FTalkMoment Moment;
		// The leader's own step sets bPlayerControlled, so a map without them on it is nobody's to walk.
		Moment.bFree = Context.bFieldRunning && Context.PlayerLock == 0 && Context.bPlayerControlled;
		const bool bTalks = FieldTalkUnderWay(Context);
		const bool bAll = !Moment.bFree || bTalks;
		for (const FFieldMessageWindow& Window : Context.Messages.Windows)
		{
			if (Window.bOpen && !IsFieldLabel(Context, Window) && !IsFieldFigure(Context.Messages, Window))
			{
				Moment.bSpeaks = true;
				Moment.bAddressed = Moment.bAddressed || bAll || (Window.Text && Window.Text->IsStopped()) || RunsTouchScript(Context, Window.Owner);
			}
		}
		Moment.bWalks = (Context.PadHeld & DirectionButtons) != 0;
		Moment.bGoesOn = (bTalks || RunsAnyTouchScript(Context)) && !Moment.bWalks;
		Moment.Map = Context.RunningMap;
		return Moment;
	}

	void FTalkScene::Follow(const FTalkMoment& Moment)
	{
		FirstMap = bUnderWay ? FirstMap : Moment.Map;
		bReturned = !Moment.bSpeaks && Moment.Map == FirstMap && (bReturned || Moment.Map != Map);
		Map = Moment.Map;
		// Whoever speaks while a conversation is under way keeps it going, so that it does not end under a window about to wait.
		if (bUnderWay ? Moment.bSpeaks : Moment.bAddressed)
		{
			bUnderWay = true;
			FreeTicks = 0;
			return;
		}
		FreeTicks = Moment.bFree ? FreeTicks + 1 : 0;
		if (FreeTicks >= (Moment.bGoesOn ? PatientTicks : bReturned && !Moment.bWalks ? ReturnTicks : EndTicks))
		{
			End();
		}
	}
}
