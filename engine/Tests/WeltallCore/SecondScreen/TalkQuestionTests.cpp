#include "Field/FieldMessages.h"
#include "SecondScreen/SecondScreen.h"
#include "SecondScreen/TalkQuestion.h"
#include "Support/TalkMap.h"
#include "Text/MesCharacters.h"

#include <catch_amalgamated.hpp>

#include <array>
#include <optional>
#include <string>
#include <vector>

using namespace Weltall;
using Weltall::Testing::FTalkMap;
using Weltall::Testing::FTalkScript;
using Weltall::Testing::PlainWords;

namespace
{
	const std::string Banks = "Ferrywoman\n\"Which bank?\"\n    The near one\n    The far one\n    Neither";
	constexpr int32 FirstBank = 2;
	constexpr int32 LastBank = 4;

	std::optional<FTalkQuestion> Asked(const FTalkMap& Map)
	{
		return FTalkQuestion::Of(Map.Context.Messages, FMesCharacters::Font());
	}

	/** Asks, says what follows the answer, and rests. */
	std::vector<uint8> AsksThenSpeaks()
	{
		return FTalkScript().Say(0).Ask(FirstBank, LastBank).Wait().Say(1).Wait().Done();
	}

	/** What a tick left that the scripts, the first screen or the log can tell. */
	std::vector<int32> Left(const FTalkMap& Map)
	{
		const FFieldMessageWindow& Window = Map.Window();
		std::vector<int32> State = {Window.bOpen, Window.bChoice, Window.bTextWaits, Window.ChoiceCursor, Window.Openings, Window.OpenTicks,
			Window.Text && Window.Text->HasText(), Window.Text ? static_cast<int32>(Window.Text->StopReason()) : -1, Window.Text ? Window.Text->Row(0).WidthUnits : -1,
			Map.Context.Variables.Raw(FTalkMap::Choice), static_cast<int32>(Map.Log.Messages().size())};
		for (const FEventThread& Thread : Map.Context.States.front().Threads)
		{
			State.push_back(Thread.Pc);
		}
		for (const FLoggedMessage& Message : Map.Log.Messages())
		{
			State.push_back(Message.Chosen);
			State.push_back(static_cast<int32>(Message.Lines.size()));
		}
		return State;
	}
}

TEST_CASE("A question is there from the tick the first screen offers it in until it is answered", "[SecondScreen]")
{
	FTalkMap Map(AsksThenSpeaks(), {Banks, "As you like."});
	CHECK_FALSE(Asked(Map));
	while (!Map.Window().bChoice)
	{
		REQUIRE_FALSE(Asked(Map));
		Map.Tick();
	}
	const auto Question = Asked(Map);
	REQUIRE(Question);
	REQUIRE(Question->Answers.size() == 3);
	CHECK(PlainWords(Question->Answers[0]) == "The near one");
	CHECK(PlainWords(Question->Answers[1]) == "The far one");
	CHECK(PlainWords(Question->Answers[2]) == "Neither");
	CHECK(Question->Cursor == 0);

	// The pad's cursor is the question's, round past the last.
	for (const int32 Cursor : {1, 2, 0})
	{
		Map.Tick(0, FTalkMap::Down);
		REQUIRE(Asked(Map));
		CHECK(Asked(Map)->IsSame(*Question));
		CHECK(Asked(Map)->Cursor == Cursor);
	}
	Map.Tick(FTalkMap::Confirm);
	CHECK_FALSE(Asked(Map));
}

TEST_CASE("An answer touched does in every tick what the same answer given with the pad does", "[SecondScreen]")
{
	for (int32 Answer = 0; Answer <= LastBank - FirstBank; ++Answer)
	{
		INFO("answer " << Answer);
		FTalkMap ByPad(AsksThenSpeaks(), {Banks, "As you like."});
		FTalkMap ByTouch(AsksThenSpeaks(), {Banks, "As you like."});
		ByPad.TickUntil([&] { return Asked(ByPad).has_value(); });
		ByTouch.TickUntil([&] { return Asked(ByTouch).has_value(); });
		for (int32 Moved = 0; Moved < Answer; ++Moved)
		{
			ByPad.Tick(0, FTalkMap::Down);
			ByTouch.Tick();
		}
		// The finger lifts between two ticks, and the pad's button is read in the next.
		const auto Question = Asked(ByTouch);
		REQUIRE(Question->Cursor == 0);
		REQUIRE(Question->Choose(ByTouch.Context, Answer));
		CHECK_FALSE(Asked(ByTouch));
		ByPad.Tick(FTalkMap::Confirm);
		ByTouch.Tick();
		for (int32 Tick = 0; Tick < 60; ++Tick)
		{
			INFO("tick " << Tick << " after the answer");
			REQUIRE(Left(ByPad) == Left(ByTouch));
			ByPad.Tick();
			ByTouch.Tick();
		}
		CHECK(ByTouch.Context.Variables.Raw(FTalkMap::Choice) == FirstBank + Answer);
		REQUIRE(ByTouch.Log.Messages().size() == 2);
		CHECK(ByTouch.Log.Messages().front().Chosen == FirstBank + Answer);
	}
}

TEST_CASE("The finger's answer is the one lit on the first screen", "[SecondScreen]")
{
	FTalkMap Map(AsksThenSpeaks(), {Banks, "As you like."});
	Map.TickUntil([&] { return Asked(Map).has_value(); });
	const FTalkQuestion Question = *Asked(Map);
	REQUIRE(Question.PointAt(Map.Context, 2));
	CHECK(Map.Window().ChoiceCursor == 2);
	Map.Tick();
	CHECK(Asked(Map)->Cursor == 2);
	// The pad goes on from there.
	Map.Tick(0, FTalkMap::Down);
	CHECK(Asked(Map)->Cursor == 0);
	Map.Tick(FTalkMap::Confirm);
	CHECK(Map.Log.Messages().front().Chosen == FirstBank);
	CHECK_FALSE(Question.PointAt(Map.Context, 1));
}

TEST_CASE("An answer to a question that is not asked any more, or that has no such answer, is none", "[SecondScreen]")
{
	// The same question twice, one after the other in the same window.
	FTalkMap Map(FTalkScript().Say(0).Ask(FirstBank, LastBank).Wait().Say(0).Ask(FirstBank, LastBank).Wait().Done(), {Banks});
	Map.TickUntil([&] { return Asked(Map).has_value(); });
	const FTalkQuestion First = *Asked(Map);
	const std::vector<int32> Before = Left(Map);
	CHECK_FALSE(First.Choose(Map.Context, -1));
	CHECK_FALSE(First.Choose(Map.Context, 3));
	CHECK_FALSE(First.PointAt(Map.Context, -1));
	CHECK_FALSE(First.PointAt(Map.Context, 3));
	CHECK_FALSE(ChooseFieldMessageAnswer(Map.Context, -1, 0));
	CHECK_FALSE(ChooseFieldMessageAnswer(Map.Context, FFieldMessages::WindowCount, 0));
	CHECK_FALSE(ChooseFieldMessageAnswer(Map.Context, 1, 0));
	CHECK(Left(Map) == Before);

	REQUIRE(First.Choose(Map.Context, 1));
	CHECK_FALSE(First.Choose(Map.Context, 1));
	while (!Asked(Map))
	{
		REQUIRE_FALSE(First.Choose(Map.Context, 1));
		Map.Tick();
	}
	const FTalkQuestion Second = *Asked(Map);
	CHECK_FALSE(Second.IsSame(First));
	CHECK_FALSE(First.Choose(Map.Context, 1));
	CHECK_FALSE(First.PointAt(Map.Context, 1));
	CHECK(Asked(Map)->Cursor == 0);
	CHECK(Second.Choose(Map.Context, 2));
	Map.TickUntil([&] { return !Map.Window().bOpen; });
	Map.Tick();
	CHECK(Map.Context.Variables.Raw(FTalkMap::Choice) == LastBank);
}

TEST_CASE("A question whose answers have no words is the first screen's alone", "[SecondScreen]")
{
	FTalkMap Map(FTalkScript().Say(0).Ask(1, 2).Wait().Done(), {"Which bank?\n  \n  "});
	Map.TickUntil([&] { return Map.Window().bChoice; });
	Map.Tick();
	CHECK_FALSE(Asked(Map));
}

TEST_CASE("The answers' buttons are large enough for a thumb, apart from each other and on the screen", "[SecondScreen]")
{
	constexpr int32 Thumb = 28;
	for (const bool bLong : {false, true})
	{
		CHECK(TalkAnswerPlaces(0, bLong).empty());
		CHECK(TalkAnswerPlaces(-1, bLong).empty());
		CHECK(TalkAnswerPlaces(MostTalkAnswers + 1, bLong).empty());
		for (int32 Count = 1; Count <= MostTalkAnswers; ++Count)
		{
			INFO(Count << (bLong ? " long answers" : " answers"));
			const std::vector<FScreenRect> Places = TalkAnswerPlaces(Count, bLong);
			REQUIRE(Places.size() == static_cast<std::size_t>(Count));
			for (std::size_t Index = 0; Index < Places.size(); ++Index)
			{
				const FScreenRect& Place = Places[Index];
				CHECK(Place.Height >= Thumb);
				CHECK(Place.Width >= 4 * Thumb);
				CHECK((Place.X >= 0 && Place.X + Place.Width <= FSecondScreen::Size.Width));
				CHECK((Place.Y >= 0 && Place.Y + Place.Height <= FSecondScreen::Size.Height));
				for (std::size_t Other = 0; Other < Index; ++Other)
				{
					const FScreenRect& Before = Places[Other];
					// Every answer comes after the one before it, down a column and then the next.
					CHECK((Place.X >= Before.X + Before.Width || (Place.X == Before.X && Place.Y >= Before.Y + Before.Height)));
				}
			}
			// What is asked stays in view above them, but for the most answers there can be.
			CHECK(Places.front().Y >= (Count <= 4 ? 120 : Count <= 12 ? 70 : 30));
		}
	}
	// Long ones have the whole width as far as there is room.
	CHECK(TalkAnswerPlaces(6, true).back().Width > 2 * TalkAnswerPlaces(6).back().Width);
}
