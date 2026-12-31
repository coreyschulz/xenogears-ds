#include "Field/FieldMessages.h"
#include "SecondScreen/TalkHistory.h"
#include "Support/TalkMap.h"
#include "Text/MesText.h"

#include <catch_amalgamated.hpp>

#include <string>
#include <utility>
#include <vector>

using namespace Weltall;
using Weltall::Testing::FTalkMap;
using Weltall::Testing::FTalkScript;
using Weltall::Testing::PlainWords;

namespace
{
	using FLines = std::vector<std::string>;

	/** A map whose every tick the second screen's list follows. */
	struct FHeardMap
	{
		FHeardMap(std::vector<uint8> Code, const std::vector<std::string>& Messages) : Map(std::move(Code), Messages) {}

		void Tick(uint16 Pressed = 0)
		{
			Map.Tick(Pressed);
			News += History.Follow(Map.Log, Map.Context.Messages, bUnderWay) ? 1 : 0;
		}

		template <typename FReached>
		void TickUntil(FReached&& Reached)
		{
			for (int32 Ticks = 0; Ticks < 600; ++Ticks)
			{
				if (Reached())
				{
					return;
				}
				Tick();
			}
			FAIL("what the test waits for did not come");
		}

		/** The lines of the list's message so many from its end. */
		FLines Lines(std::size_t Back = 0) const
		{
			REQUIRE(Back < History.Entries().size());
			FLines Words;
			for (const std::vector<FMesPlacedGlyph>& Line : History.Entries()[History.Entries().size() - 1 - Back].Message.Lines)
			{
				std::vector<FMesCode> Glyphs;
				for (const FMesPlacedGlyph& Glyph : Line)
				{
					Glyphs.push_back(Glyph.Code);
				}
				Words.push_back(PlainWords(Glyphs));
			}
			return Words;
		}

		FTalkMap Map;
		FTalkHistory History;
		bool bUnderWay = true;
		/** The ticks that brought something to read. */
		int32 News = 0;
	};
}

TEST_CASE("The log tells which of its messages a window types, and which line of it its page begins with", "[Text]")
{
	constexpr FMessageLogKey Window{EMessageLogSource::Field, 0};
	FTalkMap Map(FTalkScript().Say(0).Wait().Say(1).Wait().Done(), {"Miller\n\"The wheel stands still.{page}\nCome back in spring.\"", "Good day."});
	CHECK_FALSE(Map.Log.TypedBy(Window));
	Map.TickUntil([&] { return !Map.Log.Messages().empty(); });
	REQUIRE(Map.Log.TypedBy(Window));
	CHECK(Map.Log.TypedBy(Window)->Number == Map.Log.FirstKept());
	CHECK(Map.Log.TypedBy(Window)->PageFirst == 0);
	CHECK_FALSE(Map.Log.TypedBy({EMessageLogSource::Field, 1}));
	CHECK_FALSE(Map.Log.TypedBy({EMessageLogSource::BattleEvent, 0}));

	Map.TickUntil([&] { return Map.Waits(); });
	CHECK(Map.Log.TypedBy(Window)->PageFirst == 0);
	Map.Tick(FTalkMap::Confirm);
	Map.TickUntil([&] { return Map.Waits(); });
	CHECK(Map.Log.TypedBy(Window)->Number == Map.Log.FirstKept());
	CHECK(Map.Log.TypedBy(Window)->PageFirst == 2);

	Map.Tick(FTalkMap::Confirm);
	Map.TickUntil([&] { return Map.Log.Messages().size() == 2; });
	CHECK(Map.Log.TypedBy(Window)->Number == Map.Log.FirstKept() + 1);
	CHECK(Map.Log.TypedBy(Window)->PageFirst == 0);
}

TEST_CASE("What is said is listed a page at a time, once the first screen has it whole", "[SecondScreen]")
{
	FHeardMap Game(FTalkScript().Say(0).Wait().Done(), {"Miller\n\"The wheel stands still.{page}\nCome back in spring.\""});
	const FTalkHistory& History = Game.History;
	while (!Game.Map.Waits())
	{
		REQUIRE(History.Entries().empty());
		Game.Tick();
	}
	Game.TickUntil([&] { return !History.Entries().empty(); });
	CHECK(Game.Map.Waits());
	CHECK(Game.News == 1);
	REQUIRE(Game.Lines() == FLines{"Miller", "\"The wheel stands still."});
	CHECK(History.Entries().front().Shape == FTalkShape{});
	CHECK(History.Entries().front().Face == FTalkEntry::NoFace);

	// As long as the next is typed the list stays as it is.
	Game.Tick(FTalkMap::Confirm);
	while (!Game.Map.Waits())
	{
		REQUIRE(Game.Lines().size() == 2);
		Game.Tick();
	}
	CHECK(Game.News == 1);
	Game.TickUntil([&] { return Game.News == 2; });
	CHECK(History.Entries().size() == 1);
	CHECK(Game.Lines() == FLines{"Miller", "\"The wheel stands still.", "Come back in spring.\""});
	CHECK(History.Entries().front().Shape.Pages == std::vector<int32>{2});

	Game.Tick(FTalkMap::Confirm);
	Game.TickUntil([&] { return !Game.Map.Window().bOpen; });
	Game.Tick();
	CHECK(Game.News == 2);
	CHECK(History.Entries().size() == 1);
}

TEST_CASE("A page turned before anybody could read it is listed as its window closes", "[SecondScreen]")
{
	FHeardMap Game(FTalkScript().Say(0).Wait().Done(), {"Miller\n\"The wheel stands still.{page}\nCome back in spring.\""});
	Game.TickUntil([&] { return Game.Map.Window().bOpen; });
	while (Game.Map.Window().bOpen)
	{
		Game.Tick(FTalkMap::Confirm);
	}
	Game.Tick();
	REQUIRE(Game.History.Entries().size() == 1);
	CHECK(Game.Lines() == FLines{"Miller", "\"The wheel stands still.", "Come back in spring.\""});
	CHECK(Game.History.Entries().front().Shape.Pages == std::vector<int32>{2});
}

TEST_CASE("A question is listed as it is asked, and its answer as it is given", "[SecondScreen]")
{
	FHeardMap Game(FTalkScript().Say(0).Ask(2, 3).Wait().Say(1).Wait().Done(), {"Ferrywoman\n\"Which bank?\"\n    The near one\n    The far one", "As you like."});
	Game.TickUntil([&] { return Game.Map.Window().bChoice; });
	REQUIRE(Game.History.Entries().size() == 1);
	const FTalkEntry& Entry = Game.History.Entries().front();
	CHECK(Entry.Shape.FirstAnswer == 2);
	CHECK(Entry.Shape.Answers == 2);
	CHECK(Entry.Message.Chosen == -1);
	const int32 Before = Game.News;
	const int32 State = Entry.State;
	for (int32 Tick = 0; Tick < 40; ++Tick)
	{
		Game.Tick();
	}
	CHECK(Game.News == Before);

	REQUIRE(ChooseFieldMessageAnswer(Game.Map.Context, 0, 1));
	Game.TickUntil([&] { return Game.Map.Waits(); });
	Game.TickUntil([&] { return Game.History.Entries().size() == 2; });
	CHECK(Game.History.Entries().front().Message.Chosen == 3);
	CHECK(Game.History.Entries().front().State != State);
	CHECK(Game.Lines() == FLines{"As you like."});
}

TEST_CASE("What people say to themselves is not listed, unless they turn to the player with it", "[SecondScreen]")
{
	FHeardMap Game(FTalkScript().Say(0).Wait().Say(1).Wait().Done(), {"Fresh bread!", "Oh, hello."});
	Game.bUnderWay = false;
	Game.TickUntil([&] { return Game.Map.Waits(); });
	Game.Tick();
	Game.Tick();
	Game.Tick(FTalkMap::Confirm);
	Game.TickUntil([&] { return Game.Map.Waits(); });
	Game.Tick();
	Game.Tick();
	CHECK(Game.History.Entries().empty());
	CHECK(Game.News == 0);

	// A window that waits for the button makes a conversation of what it says.
	Game.bUnderWay = true;
	Game.Tick();
	REQUIRE(Game.History.Entries().size() == 1);
	CHECK(Game.Lines() == FLines{"Oh, hello."});
}

TEST_CASE("A figure over somebody's head is not listed", "[SecondScreen]")
{
	FHeardMap Game(FTalkScript().Write(0).Wait().Say(1).Wait().Done(), {"-15", "Ouch! 15 of them..."});
	Game.TickUntil([&] { return Game.Map.Waits(); });
	Game.Tick();
	Game.Tick();
	CHECK(Game.History.Entries().empty());
	Game.Tick(FTalkMap::Confirm);
	Game.TickUntil([&] { return !Game.History.Entries().empty(); });
	CHECK(Game.Lines() == FLines{"Ouch! 15 of them..."});
	CHECK(Game.History.Entries().size() == 1);
	CHECK(Game.News == 1);
}

TEST_CASE("Each conversation has a number of its own", "[SecondScreen]")
{
	FHeardMap Game(FTalkScript().Say(0).Wait().Say(1).Wait().Say(2).Wait().Done(), {"One.", "Two.", "Three."});
	const auto Read = [&Game] {
		const std::size_t Before = Game.History.Entries().size();
		Game.TickUntil([&] { return Game.History.Entries().size() > Before; });
		Game.Tick(FTalkMap::Confirm);
	};
	Read();
	Read();
	Game.TickUntil([&] { return !Game.Map.Window().bOpen; });
	Game.bUnderWay = false;
	Game.History.Follow(Game.Map.Log, Game.Map.Context.Messages, false);
	Game.bUnderWay = true;
	Read();
	const std::deque<FTalkEntry>& Entries = Game.History.Entries();
	REQUIRE(Entries.size() == 3);
	CHECK(Entries[0].Conversation == Entries[1].Conversation);
	CHECK(Entries[2].Conversation == Entries[1].Conversation + 1);
	CHECK(Entries[2].Conversation == Game.History.Conversation());
}

TEST_CASE("What was said while there was no second screen is listed when there is one", "[SecondScreen]")
{
	FHeardMap Game(FTalkScript().Say(0).Wait().Say(1).Wait().Done(), {"One.", "Two."});
	Game.Map.TickUntil([&] { return Game.Map.Waits(); });
	Game.Map.Tick(FTalkMap::Confirm);
	Game.TickUntil([&] { return Game.Map.Waits(); });
	Game.Tick();
	Game.Tick();
	REQUIRE(Game.History.Entries().size() == 2);
	CHECK(Game.Lines(1) == FLines{"One."});
	CHECK(Game.Lines() == FLines{"Two."});
	CHECK(Game.History.Entries().front().Number < Game.History.Entries().back().Number);
}

TEST_CASE("What was said stays through another start of the console, and goes with the log of another run", "[SecondScreen]")
{
	const std::vector<uint8> Code = FTalkScript().Say(0).Wait().Say(1).Wait().Done();
	const std::vector<std::string> Messages = {"One.", "Two."};
	FHeardMap Game(Code, Messages);
	Game.TickUntil([&] { return !Game.History.Entries().empty(); });
	Game.Tick(FTalkMap::Confirm);
	Game.TickUntil([&] { return Game.History.Entries().size() == 2; });
	const int32 Before = Game.History.Conversation();

	// The console again: its windows are new, the log is the one there was.
	FTalkMap Again(Code, Messages);
	Again.Log = Game.Map.Log;
	Game.History.StartConsole();
	for (int32 Tick = 0; Tick < 60; ++Tick)
	{
		Again.Tick();
		Game.History.Follow(Again.Log, Again.Context.Messages, true);
	}
	REQUIRE(Game.History.Entries().size() == 3);
	CHECK(Game.Lines() == FLines{"One."});
	CHECK(Game.History.Conversation() == Before + 1);

	// Another run's log counts its messages from the first again.
	const int32 State = Game.History.Entries().front().State;
	FTalkMap Other(Code, {"Three.", "Four."});
	Game.History.Follow(Other.Log, Other.Context.Messages, false);
	CHECK(Game.History.Entries().empty());
	for (int32 Tick = 0; Tick < 60; ++Tick)
	{
		Other.Tick();
		Game.History.Follow(Other.Log, Other.Context.Messages, true);
	}
	REQUIRE(Game.History.Entries().size() == 1);
	CHECK(Game.Lines() == FLines{"Three."});
	CHECK(Game.History.Entries().front().State > State);
}

TEST_CASE("The list keeps as many messages as the log", "[SecondScreen]")
{
	FTalkScript Script;
	constexpr int32 Many = 40;
	std::vector<std::string> Messages;
	for (int32 Number = 0; Number < Many; ++Number)
	{
		Script.Say(static_cast<uint8>(Number)).Wait();
		Messages.push_back("Sheep " + std::to_string(Number));
	}
	FHeardMap Game(Script.Done(), Messages);
	// Over and over: another console's windows type on into the same log.
	std::size_t Said = 0;
	while (Said <= FTalkHistory::MostEntries)
	{
		FTalkMap Next(Script.Done(), Messages);
		Next.Log = Game.Map.Log;
		Game.History.StartConsole();
		for (int32 Number = 0; Number < Many; ++Number, ++Said)
		{
			Next.TickUntil([&] {
				Game.History.Follow(Next.Log, Next.Context.Messages, true);
				return Next.Waits();
			});
			Next.Tick(FTalkMap::Confirm);
		}
		Next.TickUntil([&] { return !Next.Window().bOpen; });
		Game.History.Follow(Next.Log, Next.Context.Messages, true);
		Game.Map.Log = Next.Log;
	}
	REQUIRE(Game.History.Entries().size() == FTalkHistory::MostEntries);
	CHECK(Game.Lines() == FLines{"Sheep " + std::to_string(Many - 1)});
	CHECK(Game.History.Entries().front().Number + FTalkHistory::MostEntries - 1 == Game.History.Entries().back().Number);
}
