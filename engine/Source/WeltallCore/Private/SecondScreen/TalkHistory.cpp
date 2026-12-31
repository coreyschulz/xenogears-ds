#include "SecondScreen/TalkHistory.h"

#include "Field/FieldMessages.h"
#include "Game/GameState.h"
#include "SecondScreen/FieldMarks.h"

#include <algorithm>

namespace Weltall
{
	static_assert(std::tuple_size_v<decltype(FFieldMessages::Windows)> == 4);

	void FTalkHistory::Take(const FMessageLog& Log, uint64 Number, const FTalkShape& Shape, int32 Face)
	{
		if (Number < Log.FirstKept() || Number - Log.FirstKept() >= Log.Messages().size())
		{
			return;
		}
		const FLoggedMessage& Message = Log.Messages()[static_cast<std::size_t>(Number - Log.FirstKept())];
		const auto Place = std::ranges::lower_bound(Said, Number, {}, &FTalkEntry::Number);
		if (Place != Said.end() && Place->Number == Number)
		{
			if (Place->Message.Lines != Message.Lines || Place->Message.Chosen != Message.Chosen || Place->Shape != Shape)
			{
				Place->Message = Message;
				Place->Shape = Shape;
				Place->State = ++States;
				bTook = true;
			}
			return;
		}
		bTook = true;
		Said.insert(Place, FTalkEntry{.Number = Number, .Message = Message, .Shape = Shape, .Face = Face, .Conversation = Conversations, .State = ++States});
		if (Said.size() > MostEntries)
		{
			Said.pop_front();
		}
	}

	void FTalkHistory::FollowWindow(const FMessageLog& Log, const FFieldMessages& Messages, uint8 Index, bool bUnderWay)
	{
		const FFieldMessageWindow& Window = Messages.Windows[Index];
		FTyping& Types = Typing[Index];
		std::optional<FMessageLog::FTyped> Typed;
		if (Window.bOpen && Window.OpenTicks == 0 && Window.Text && Window.Text->HasText())
		{
			Typed = Log.TypedBy({EMessageLogSource::Field, Index});
		}
		if (Types.bTypes && (!Typed || Typed->Number != Types.Number))
		{
			// It closed, or its script had it say something else: what it typed last may never have rested.
			if (bUnderWay && !Types.bFigure)
			{
				Take(Log, Types.Number, Types.Shape, Types.Face);
			}
			Types = {};
		}
		if (!Typed)
		{
			return;
		}
		if (!Types.bTypes)
		{
			Types.bTypes = true;
			Types.bFigure = IsFieldFigure(Messages, Window);
			Types.Number = Typed->Number;
			Types.PageFirst = Typed->PageFirst;
		}
		Types.Shape.bFace |= Window.bPortrait;
		if (Window.bPortrait && Window.Portrait < FGameState::CharacterCount)
		{
			Types.Face = Window.Portrait;
		}
		if (Typed->PageFirst != Types.PageFirst)
		{
			Types.PageFirst = Typed->PageFirst;
			Types.Shape.Pages.push_back(Typed->PageFirst);
		}
		if (Window.bChoice)
		{
			Types.Shape.FirstAnswer = Typed->PageFirst + Window.ChoiceFirst;
			Types.Shape.Answers = Window.ChoiceCount;
		}
		const bool bWhole = Window.Text->IsStopped() || (Window.Text->IsClosing() && Window.Text->WaitTicks() > 0);
		Types.Rested = bWhole ? Types.Rested + 1 : 0;
		if (bUnderWay && !Types.bFigure && (Window.bChoice || Types.Rested >= RestTicks))
		{
			Take(Log, Types.Number, Types.Shape, Types.Face);
		}
	}

	bool FTalkHistory::Follow(const FMessageLog& Log, const FFieldMessages& Messages, bool bUnderWay)
	{
		bTook = false;
		const uint64 End = Log.FirstKept() + Log.Messages().size();
		if (End < Next)
		{
			// Another run's log, whose messages are counted anew.
			Said.clear();
			StartConsole();
			Next = 0;
			bTook = true;
		}
		if (bUnderWay && !bWasUnderWay)
		{
			++Conversations;
		}
		bWasUnderWay = bUnderWay;
		for (std::size_t Index = 0; Index < Typing.size(); ++Index)
		{
			FollowWindow(Log, Messages, static_cast<uint8>(Index), bUnderWay);
		}
		// What no window of the field's types was said elsewhere, a battle's events among it, or while there was no second screen.
		for (uint64 Number = std::max(Next, Log.FirstKept()); Number < End; ++Number)
		{
			if (std::ranges::none_of(Typing, [Number](const FTyping& Types) { return Types.bTypes && Types.Number == Number; }))
			{
				Take(Log, Number, {}, FTalkEntry::NoFace);
			}
		}
		Next = End;
		return bTook;
	}

	void FTalkHistory::StartConsole()
	{
		Typing.fill({});
		bWasUnderWay = false;
	}
}
