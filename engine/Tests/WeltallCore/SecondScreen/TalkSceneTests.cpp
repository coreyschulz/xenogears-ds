#include "Field/EventMachine.h"
#include "SecondScreen/TalkScene.h"
#include "Support/TalkMap.h"

#include <catch_amalgamated.hpp>

#include <algorithm>

using namespace Weltall;
using Weltall::Testing::FTalkMap;
using Weltall::Testing::FTalkScript;

namespace
{
	/** What a tick can leave: the player walks, stands there, waits for whoever talks to them, a scene holds the party, somebody speaks to the player, somebody to themselves. */
	constexpr FTalkMoment Walks{.bFree = true, .bWalks = true};
	constexpr FTalkMoment Stands{.bFree = true};
	constexpr FTalkMoment Waits{.bFree = true, .bGoesOn = true};
	constexpr FTalkMoment Held{};
	constexpr FTalkMoment Speaks{.bSpeaks = true, .bAddressed = true};
	constexpr FTalkMoment Mutters{.bSpeaks = true, .bFree = true};

	/** Whether a conversation is under way after so many ticks of a kind. */
	bool After(FTalkScene& Scene, const FTalkMoment& Moment, int32 Ticks)
	{
		for (int32 Tick = 0; Tick < Ticks; ++Tick)
		{
			Scene.Follow(Moment);
		}
		return Scene.IsUnderWay();
	}
}

TEST_CASE("A conversation is under way from its first window until the player has had the party in hand again", "[SecondScreen]")
{
	FTalkScene Scene;
	CHECK_FALSE(After(Scene, Walks, 100));
	CHECK(After(Scene, Speaks, 1));
	// However long the scene goes on without a word.
	CHECK(After(Scene, Held, 10000));
	CHECK(After(Scene, Speaks, 1));
	CHECK(After(Scene, Walks, FTalkScene::EndTicks - 1));
	CHECK_FALSE(After(Scene, Walks, 1));
	CHECK_FALSE(After(Scene, Walks, 100));
}

TEST_CASE("A scene that lets go of the party for a moment between two lines is one conversation", "[SecondScreen]")
{
	FTalkScene Scene;
	REQUIRE(After(Scene, Speaks, 40));
	for (int32 Line = 0; Line < 5; ++Line)
	{
		REQUIRE(After(Scene, Walks, FTalkScene::EndTicks - 1));
		REQUIRE(After(Scene, Held, 1));
		REQUIRE(After(Scene, Walks, FTalkScene::EndTicks - 1));
		REQUIRE(After(Scene, Speaks, 20));
	}
}

TEST_CASE("Whoever takes a breath in a talk that holds nobody goes on with the same conversation", "[SecondScreen]")
{
	FTalkScene Scene;
	REQUIRE(After(Scene, Speaks, 40));
	for (int32 Line = 0; Line < 5; ++Line)
	{
		REQUIRE(After(Scene, Waits, 60));
		REQUIRE(After(Scene, Speaks, 20));
	}
	// The talk is over as its script is, and where the player walks off.
	REQUIRE(After(Scene, Waits, 60));
	CHECK_FALSE(After(Scene, Walks, 1));
	// A script that never ends keeps no conversation going.
	REQUIRE(After(Scene, Speaks, 1));
	CHECK(After(Scene, Waits, FTalkScene::PatientTicks - 1));
	CHECK_FALSE(After(Scene, Waits, 1));
}

TEST_CASE("Back from a memory told on another map a conversation is waited for a while longer, until the player walks off", "[SecondScreen]")
{
	const auto On = [](FTalkMoment Moment, int32 Map)
	{
		Moment.Map = Map;
		return Moment;
	};
	FTalkScene Scene;
	REQUIRE(After(Scene, On(Speaks, 14), 40));
	REQUIRE(After(Scene, On(Held, 684), 200));
	REQUIRE(After(Scene, On(Held, 14), 30));
	CHECK(After(Scene, On(Stands, 14), FTalkScene::ReturnTicks - 1));
	// Whoever goes on with it there holds nobody.
	CHECK(After(Scene, On(Mutters, 14), 60));
	// From then on it is a conversation as any other on that map.
	CHECK(After(Scene, On(Stands, 14), FTalkScene::EndTicks - 1));
	CHECK_FALSE(After(Scene, On(Stands, 14), 1));

	// It has come back once more, and the player has something else to do.
	REQUIRE(After(Scene, On(Speaks, 14), 1));
	REQUIRE(After(Scene, On(Speaks, 684), 30));
	REQUIRE(After(Scene, On(Stands, 14), FTalkScene::EndTicks));
	CHECK_FALSE(After(Scene, On(Walks, 14), 1));

	// Where a scene ends on another map than it began on, that map is wanted.
	REQUIRE(After(Scene, On(Speaks, 14), 1));
	REQUIRE(After(Scene, On(Held, 1), 30));
	CHECK(After(Scene, On(Stands, 1), FTalkScene::EndTicks - 1));
	CHECK_FALSE(After(Scene, On(Stands, 1), 1));
}

TEST_CASE("A scene in which nothing is said is no conversation, and neither is somebody who speaks to themselves", "[SecondScreen]")
{
	FTalkScene Scene;
	CHECK_FALSE(After(Scene, Held, 1000));
	CHECK_FALSE(After(Scene, Mutters, 1000));
	// They keep one going that is under way: the window may be the talk's own, about to wait for the button.
	CHECK(After(Scene, Speaks, 1));
	CHECK(After(Scene, Mutters, 1000));
	CHECK_FALSE(After(Scene, Walks, FTalkScene::EndTicks));
}

TEST_CASE("A conversation ends at once where the game leaves the field for good", "[SecondScreen]")
{
	FTalkScene Scene;
	REQUIRE(After(Scene, Speaks, 1));
	Scene.End();
	CHECK_FALSE(Scene.IsUnderWay());
	CHECK_FALSE(After(Scene, Held, 1));
}

TEST_CASE("A figure over somebody's head is no speech, though a script holds the party", "[SecondScreen]")
{
	const auto Counts = [](const char* Words, bool bWindow = false)
	{
		FTalkMap Map(bWindow ? FTalkScript().Say(0).Done() : FTalkScript().Write(0).Done(), {Words});
		Map.Context.bFieldRunning = true;
		Map.TickUntil([&] { return Map.Window().bOpen; });
		Map.Context.PlayerLock = 1;
		return FTalkMoment::Of(Map.Context).bSpeaks;
	};
	CHECK_FALSE(Counts("-5"));
	CHECK_FALSE(Counts("-120"));
	CHECK_FALSE(Counts("+30"));
	CHECK(Counts("3..."));
	CHECK(Counts("..."));
	CHECK(Counts("12G"));
	// In a window of its own it is something to read: a code, an answer.
	CHECK(Counts("1024", true));
}

TEST_CASE("A window speaks to the player where a script holds the party, they talk or touched somebody, or it waits for the button", "[SecondScreen]")
{
	FTalkMap Map(FTalkScript().Say(0).Done(), {"Fresh bread!"});
	FEventContext& Context = Map.Context;
	Context.bFieldRunning = true;
	Context.bPlayerControlled = true;
	CHECK(FTalkMoment::Of(Context).bFree);
	CHECK_FALSE(FTalkMoment::Of(Context).bSpeaks);

	// Somebody's own script speaks as the party walks by.
	Map.TickUntil([&] { return Map.Window().bOpen; });
	// The leader's step says so anew in every tick, and this field has none.
	Context.bPlayerControlled = true;
	FTalkMoment Moment = FTalkMoment::Of(Context);
	CHECK(Moment.bSpeaks);
	CHECK_FALSE(Moment.bAddressed);
	CHECK(Moment.bFree);

	Context.PlayerLock = 1;
	Moment = FTalkMoment::Of(Context);
	CHECK(Moment.bAddressed);
	CHECK_FALSE(Moment.bFree);
	Context.PlayerLock = 0;

	// A map the leader is not on is nobody's to walk.
	Context.bPlayerControlled = false;
	Moment = FTalkMoment::Of(Context);
	CHECK(Moment.bAddressed);
	CHECK_FALSE(Moment.bFree);
	Context.bPlayerControlled = true;

	const FEventActorState Speaker = Context.States.front();
	const auto Restore = [&]
	{
		Context.States.front() = Speaker;
		REQUIRE_FALSE(FTalkMoment::Of(Context).bAddressed);
		REQUIRE_FALSE(FTalkMoment::Of(Context).bGoesOn);
	};
	const auto Addresses = [&]
	{
		CHECK(FTalkMoment::Of(Context).bAddressed);
		CHECK(FTalkMoment::Of(Context).bGoesOn);
		CHECK_FALSE(FTalkMoment::Of(Context).bWalks);
		// Whoever walks off does not wait for more.
		Context.PadHeld = 0x2000;
		CHECK(FTalkMoment::Of(Context).bWalks);
		CHECK_FALSE(FTalkMoment::Of(Context).bGoesOn);
		Context.PadHeld = 0;
	};
	REQUIRE(FEventMachine::StartScript(Context, 0, FEventMachine::TalkScript, FEventMachine::TalkPriority));
	Addresses();
	Restore();

	// Whoever the party only stands against has their touch script started in every tick, for most of them to do nothing.
	REQUIRE(FEventMachine::StartScript(Context, 0, FEventMachine::TouchScript, FEventMachine::TouchPriority));
	Moment = FTalkMoment::Of(Context);
	CHECK_FALSE(Moment.bAddressed);
	CHECK_FALSE(Moment.bGoesOn);
	const auto Touched = std::ranges::find_if(Context.States.front().Threads, [](const FEventThread& Thread) { return !Thread.IsFree() && Thread.Script == FEventMachine::TouchScript; });
	REQUIRE(Touched != Context.States.front().Threads.end());
	++Touched->Pc;
	Addresses();
	Restore();

	Map.TickUntil([&] { return Map.Waits(); });
	Context.bPlayerControlled = true;
	Moment = FTalkMoment::Of(Context);
	CHECK(Moment.bAddressed);
	CHECK(Moment.bFree);

	// Letters without a window that leave the party in the player's hand name the place they stand at; in a scene they are its words.
	Context.Messages.Windows.front().Flags |= FieldMessageWindowFlags::NoBackground;
	Moment = FTalkMoment::Of(Context);
	CHECK_FALSE(Moment.bSpeaks);
	CHECK_FALSE(Moment.bAddressed);
	Context.PlayerLock = 1;
	Moment = FTalkMoment::Of(Context);
	CHECK(Moment.bSpeaks);
	CHECK(Moment.bAddressed);
}
