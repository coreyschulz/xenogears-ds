#include "Field/EventAssembly.h"
#include "Field/EventScripts.h"
#include "Field/EventVariables.h"
#include "SecondScreen/FieldMarks.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using namespace Weltall;

namespace
{
	/** A variable of the story's. */
	constexpr uint32 StoryVariable = 0x1C8;

	/** Text's scripts. Each text has the entrance table's mark first: a script at the bytecode's very beginning counts as none. */
	FEventScripts ScriptsOf(std::string_view Text)
	{
		const auto Section = AssembleEventScripts(Text);
		if (!Section)
		{
			FAIL(Section.Error().Message);
		}
		auto Scripts = FEventScripts::Parse(*Section);
		REQUIRE(Scripts);
		return std::move(*Scripts);
	}

	std::vector<FFieldMark> MarksOf(std::string_view Text) { return FindFieldMarks(ScriptsOf(Text)).Marks; }

	FFieldMarks MarksAt(std::string_view Text, uint16 Progress, uint16 Held = 0)
	{
		FEventVariables Story;
		Story.Set(0, Progress);
		Story.Set(StoryVariable, Held);
		return FindFieldMarks(ScriptsOf(Text), &Story);
	}
}

TEST_CASE("The area map marks what a map's doors, areas and people do", "[SecondScreen][Field]")
{
	const std::vector<FFieldMark> Marks = MarksOf(R"(
actors 5
entrances
actor 0 script 2:
	EnterDoor 0 #120 #3
	End
actor 1 script 2:
	Message msg0 0
	MessageChoice 18
	OpenShop #4
	End
actor 2 script 2:
	OpenMainMenu
	End
actor 3 script 1:
	IfLeaderInArea 7 Outside
	ChangeMap #121 #1
Outside:
	End
actor 4 script 1:
	CallIfLeaderInArea 8 Leave
	End
Leave:
	ExitToWorldMap #1024 #6 #-1 #1
	Return
)");
	REQUIRE(Marks.size() == 5);
	CHECK(Marks[0].Kind == EFieldMark::Exit);
	CHECK(Marks[0].Actor == 0);
	CHECK(Marks[0].Map == 120);
	CHECK(Marks[0].Entrance == 3);
	CHECK(Marks[1].Kind == EFieldMark::Shop);
	CHECK(Marks[2].Kind == EFieldMark::Save);
	CHECK(Marks[3].Kind == EFieldMark::Exit);
	CHECK(Marks[3].Zone == 7);
	CHECK(Marks[3].Actor == FFieldMark::None);
	CHECK(Marks[3].Map == 121);
	CHECK(Marks[4].Kind == EFieldMark::WorldMap);
	CHECK(Marks[4].Zone == 8);
	CHECK(Marks[4].Map == FFieldMark::None);
	CHECK(Marks[4].Entrance == 6);
}

TEST_CASE("An exit the party takes in its gears leads to a map", "[SecondScreen][Field]")
{
	// 4000h over the map's number: in gears.
	const std::vector<FFieldMark> Marks = MarksOf(R"(
actors 2
entrances
actor 0 script 1:
	IfLeaderInArea 0 Outside
	ChangeMap #16651 #2
Outside:
	End
actor 1 script 1:
	IfLeaderInArea 1 Far
	ChangeMap #1024 #2
Far:
	End
)");
	REQUIRE(Marks.size() == 2);
	CHECK(Marks[0].Kind == EFieldMark::Exit);
	CHECK(Marks[0].Map == 267);
	CHECK(Marks[1].Kind == EFieldMark::WorldMap);
}

TEST_CASE("The name written at a way out is the message that has no window around it", "[SecondScreen][Field]")
{
	// An actor may leave the window out once, for all it says after that; another's windows are none the less.
	const std::vector<FFieldMark> Marks = MarksOf(R"(
actors 5
entrances
actor 0 script 0:
	End
actor 0 script 1:
	SetWindowLayoutVar #0 #0 #0 #0 #321
	IfLeaderInArea 0 Outside
	MessageAtActor party0 msg5 0
	WaitMessageClosed
	ChangeMap #120 #0
Outside:
	End
actor 1 script 0:
	End
actor 1 script 2:
	Message msg6 0
	WaitMessageClosed
	ChangeMap #121 #0
	End
actor 2 script 0:
	End
actor 2 script 2:
	Message msg7 64
	WaitMessageClosed
	Message msg8 64
	WaitMessageClosed
	IfButtonHeld 0x20 Stays
	ChangeMap #122 #0
Stays:
	End
actor 3 script 0:
	End
actor 3 script 2:
	MessageCentered msg9 98
	WaitMessageClosed
	ExitToWorldMap #1024 #6 #-1 #1
actor 4 script 0:
	End
actor 4 script 2:
	EnterDoor 0 #123 #0
	End
)");
	REQUIRE(Marks.size() == 5);
	const auto LabelOf = [&](int32 Map)
	{
		const auto Mark = std::ranges::find(Marks, Map, &FFieldMark::Map);
		REQUIRE(Mark != Marks.end());
		return Mark->Label;
	};
	CHECK(LabelOf(120) == 5);
	CHECK(LabelOf(121) == FFieldMark::None);
	// Two of them tell something.
	CHECK(LabelOf(122) == FFieldMark::None);
	CHECK(LabelOf(FFieldMark::None) == 9);
	CHECK(LabelOf(123) == FFieldMark::None);
}

TEST_CASE("An exit is found behind the scripts that show its sign", "[SecondScreen][Field]")
{
	SECTION("the area starts another actor's script, which waits for a button")
	{
		const std::vector<FFieldMark> Marks = MarksOf(R"(
actors 2
entrances
actor 0 script 1:
	IfLeaderInArea 4 Outside
	StartScriptWaitStart actor1 script4@3
	End
Outside:
	StartScriptWaitStart actor1 script5@0
	End
actor 1 script 4:
	Message msg3 64
	WaitMessageClosed
	IfButtonHeld 0x20 Stays
	ChangeMap #474 #0
Stays:
	End
actor 1 script 5:
	CloseWindow 0
	End
)");
		REQUIRE(Marks.size() == 1);
		CHECK(Marks[0].Kind == EFieldMark::Exit);
		CHECK(Marks[0].Zone == 4);
		CHECK(Marks[0].Map == 474);
		CHECK(Marks[0].Label == 3);
	}
	SECTION("the area tells the map's scripts that the leader is there by a variable of the map")
	{
		const std::vector<FFieldMark> Marks = MarksOf(R"(
actors 2
entrances
actor 0 script 1:
	IfLeaderInArea 0 Second
	SetVar var[400] #1
	End
Second:
	IfLeaderInArea 1 Outside
	SetVar var[400] #2
Outside:
	End
actor 1 script 1:
	If var[400] == #2 else World
	MessageAtActor party0 msg1 0
	WaitMessageClosed
	ChangeMap #102 #0
World:
	If var[400] == #1 else Nothing
	ExitToWorldMap #1024 #11 #-1 #1
Nothing:
	End
)");
		REQUIRE(Marks.size() == 2);
		CHECK(Marks[0].Zone == 0);
		CHECK(Marks[0].Kind == EFieldMark::WorldMap);
		CHECK(Marks[1].Zone == 1);
		CHECK(Marks[1].Map == 102);
	}
	SECTION("a look at the world map is no exit")
	{
		CHECK(MarksOf(R"(
actors 1
entrances
actor 0 script 2:
	ExitToWorldMap #1024 #3 #-1 #8
	ChangeMap #101 #0
	End
)").empty());
	}
	SECTION("a scene that takes the party away is no exit")
	{
		CHECK(MarksOf(R"(
actors 2
entrances
actor 0 script 1:
	IfLeaderInArea 4 Outside
	StartScriptWaitEnd actor1 script4@1
Outside:
	End
actor 1 script 4:
	Message msg1 1
	WaitMessageClosed
	ChangeMap #512 #0
	StopAndHalt
)").empty());
	}
}

TEST_CASE("An exit that asks for the leader's own place is marked by the lines it asks for", "[SecondScreen][Field]")
{
	const std::vector<FFieldMark> Marks = MarksOf(R"(
actors 1
entrances
actor 0 script 1:
	If var[01E] > #50 else Below
	If var[01E] < #150 else Below
	If var[020] > #-190 else Below
	If var[020] < #-90 else Below
	ChangeMap #320 #0
Below:
	If var[01E] < #-1000 else Nothing
	ExitToWorldMap #1024 #9 #-1 #1
Nothing:
	End
)");
	REQUIRE(Marks.size() == 2);
	CHECK(Marks[0].Map == 320);
	CHECK(Marks[0].Stretch == FFieldStretch{50, 150, -190, -90});
	CHECK(Marks[1].Kind == EFieldMark::WorldMap);
	CHECK(Marks[1].Stretch == FFieldStretch{.Right = -1000});
	CHECK(Marks[1].Actor == FFieldMark::None);
	CHECK(Marks[1].Zone == FFieldMark::None);
}

TEST_CASE("The story says where an exit leads, and whether it is open", "[SecondScreen][Field]")
{
	constexpr std::string_view Text = R"(
actors 2
entrances
actor 0 script 1:
	IfLeaderInArea 14 Outside
	IfAccGreater #23 Earlier
	ExitToWorldMap #1024 #2 #-1 #1
Earlier:
	ChangeMap #1 #8
Outside:
	End
actor 1 script 3:
	If var[1C8] & #1 else Shut
	ChangeMap #79 #2
Shut:
	Message msg0 0
	End
)";
	const FFieldMarks Early = MarksAt(Text, 5);
	REQUIRE(Early.Marks.size() == 2);
	CHECK(Early.Marks[0].Actor == 1);
	CHECK(Early.Marks[0].Map == 79);
	CHECK_FALSE(Early.Marks[0].bOpen);
	CHECK(Early.Marks[1].Kind == EFieldMark::Exit);
	CHECK(Early.Marks[1].Map == 1);
	CHECK(Early.Marks[1].bOpen);

	const FFieldMarks Later = MarksAt(Text, 24, 3);
	REQUIRE(Later.Marks.size() == 2);
	CHECK(Later.Marks[0].bOpen);
	CHECK(Later.Marks[1].Kind == EFieldMark::WorldMap);
	CHECK(Later.Marks[1].bOpen);

	// They are found anew once a variable they went by has changed, and only then.
	FEventVariables Story;
	Story.Set(0, 5);
	CHECK_FALSE(Early.AreStale(Story));
	Story.Set(0x1CA, 1);
	CHECK_FALSE(Early.AreStale(Story));
	Story.Set(StoryVariable, 1);
	CHECK(Early.AreStale(Story));
	Story.Set(StoryVariable, 0);
	Story.Set(0, 6);
	CHECK(Early.AreStale(Story));

	// Without the story both ways are followed, and nothing is taken for shut.
	const std::vector<FFieldMark> Any = MarksOf(Text);
	REQUIRE(Any.size() == 2);
	CHECK(Any[0].bOpen);
	CHECK(Any[1].Kind == EFieldMark::WorldMap);
}

TEST_CASE("Where people take the party after a talk is a scene and no exit", "[SecondScreen][Field]")
{
	constexpr std::string_view Text = R"(
actors 4
entrances
actor 0 script 2:
	Message msg0 0
	WaitMessageClosed
	MessageAtActorPortrait actor1 msg1 0
	WaitMessageClosed
	ChangeMap #327 #2
	StopAndHalt
actor 1 script 2:
	Message msg2 0
	WaitMessageClosed
	ChangeMap #328 #0
	StopAndHalt
actor 2 script 2:
	MessageCentered msg3 3
	WaitMessageClosed
	MessageCentered msg4 3
	WaitMessageClosed
	ChangeMap #329 #0
	StopAndHalt
actor 3 script 2:
	Message msg5 0
	WaitMessageClosed
	Message msg6 0
	MessageChoice 18
	WaitMessageClosed
	If var[014] == #1 else Stays
	ChangeMap #330 #0
Stays:
	End
)";
	const std::vector<FFieldMark> Marks = MarksAt(Text, 154).Marks;
	REQUIRE(Marks.size() == 3);
	// A door's keeper has a line to say, a lock's machine more, and the last asks first.
	CHECK(Marks[0].Map == 328);
	CHECK(Marks[1].Map == 329);
	CHECK(Marks[2].Map == 330);
	// Without the story the scene is followed as well: it tells which maps belong together.
	CHECK(MarksOf(Text).size() == 4);
}

TEST_CASE("What the player picks up is a find, gone or not", "[SecondScreen][Field]")
{
	const std::vector<FFieldMark> Marks = MarksOf(R"(
actors 2
entrances
actor 0 script 2:
	GiveItem #12
	Message msg0 0
	WaitMessageClosed
	RemoveActor self
	End
actor 1 script 2:
	GiveItem #12
	End
)");
	REQUIRE(Marks.size() == 1);
	CHECK(Marks[0].Kind == EFieldMark::Find);
	CHECK(Marks[0].Actor == 0);
}
