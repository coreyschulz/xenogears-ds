#include "Battle/BattleContext.h"
#include "Battle/BattleRuntime.h"
#include "Field/EventMachine.h"
#include "Field/FieldCutscenes.h"
#include "Game/BattleGameProgram.h"
#include "Game/GameStaging.h"
#include "Menu/MenuGameMenus.h"
#include "SecondScreen/PanelArt.h"
#include "SecondScreen/TalkQuestion.h"
#include "Support/GameDiscs.h"
#include "Support/StorySweepApproach.h"
#include "TwoScreens.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cstddef>

using namespace Weltall;

// Conversations of the game with a second screen below it, frame by frame as a frontend runs both, the second one touched.

namespace
{
	/** Map 12 opens with a long scene. */
	constexpr uint16 SceneMap = 12;

	/** Map 7: somebody asks, when talked to, a question of two answers. */
	constexpr uint16 AskingMap = 7;
	constexpr int32 Asker = 3;
	constexpr int32 AskedAnswers = 2;
	/** The variable the scripts find the chosen line in, and the line of the second answer. */
	constexpr uint32 ChoiceVariable = 0x014;
	constexpr int32 SecondAnswerLine = 4;

	/** A game on two displays in which somebody talks. */
	struct FTalkedRun final : Testing::FTwoScreens
	{
		using Testing::FTwoScreens::FTwoScreens;

		/** A finger on that pixel of the second screen, and a few frames more. */
		void Tap(int32 X, int32 Y) { Testing::FTwoScreens::Tap(static_cast<float>(X) + 0.5f, static_cast<float>(Y) + 0.5f, 12); }

		const FFieldMessageWindow& Window() { return Context().Messages.Windows.front(); }
		bool Waits() { return Window().bOpen && Window().bTextWaits; }
	};

	/** Goes to the map of the question and has it asked, up to the frame it can be answered in. */
	void HaveAsked(FTalkedRun& Game)
	{
		REQUIRE_FALSE(Game.Run->EnterField(AskingMap));
		Game.ShowUntil(20, [&] { return Game.FieldNow() != nullptr && Game.Context().bFieldRunning; });
		Game.Show(120);
		REQUIRE(FEventMachine::StartScript(Game.Context(), Asker, FEventMachine::TalkScript, FEventMachine::TalkPriority));
		Game.ShowUntil(20, [&] { return Game.Window().bChoice; });
		REQUIRE(Game.Window().ChoiceCount == AskedAnswers);
	}

	/** The middle of the second answer's button. */
	std::array<int32, 2> SecondAnswer()
	{
		const FScreenRect Place = TalkAnswerPlaces(AskedAnswers).back();
		return {Place.X + Place.Width / 2, Place.Y + Place.Height / 2};
	}

	/** A place clear of any button: above them, where the list is. */
	constexpr int32 ListX = 155;
	constexpr int32 ListY = 60;

	struct FShop
	{
		int32 Map;
		uint16 Story;
		int32 Keeper;
	};

	/** Talks to a shop's keeper until the shop is there, and leaves it by the second screen's own button for that. */
	void VisitShop(FTalkedRun& Game, const FShop& Shop)
	{
		Game.Walk(Shop.Map, Shop.Story);
		REQUIRE(Testing::ApproachFieldActor(Game.Context(), Shop.Keeper, Testing::EFieldApproach::Beside, nullptr));
		Game.Show(8);
		Game.Show(6, {.Buttons = FPadState::Bit(EPadButton::Cross)});
		for (int32 Pages = 0; Game.Run->Menus().Running() == nullptr; ++Pages)
		{
			REQUIRE(Pages < 10);
			Game.ShowUntil(20, [&] { return Game.Waits() || Game.Run->Menus().Running() != nullptr; });
			Game.Show(30);
			if (Game.Waits())
			{
				Game.Tap(ListX, ListY);
			}
		}
		Game.Show(120);
		Game.Tap(30, 258);
		Game.ShowUntil(5, [&] { return Game.Run->Menus().Running() == nullptr; });
	}

	/** How many letters the second screen's page has, and how many pictures, letters among them. */
	std::ptrdiff_t LettersOn(const FTalkedRun& Game)
	{
		const FTexturePage Page = FPanelArt::LettersTexture(0).Page;
		return std::ranges::count_if(Game.Page(), [&Page](const FDrawPrimitive& Primitive) { return Primitive.Texture && Primitive.Texture->Page.X == Page.X && Primitive.Texture->Page.Y == Page.Y; });
	}

	std::ptrdiff_t PicturesOn(const FTalkedRun& Game)
	{
		return std::ranges::count_if(Game.Page(), [](const FDrawPrimitive& Primitive) { return Primitive.Texture.has_value(); });
	}
}

TEST_CASE("A tap on the second screen turns the page that waits, and does nothing while one is typed", "[SecondScreen][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTalkedRun Game(*Disc);
	REQUIRE_FALSE(Game.Run->EnterField(SceneMap));
	Game.ShowUntil(20, [&] { return Game.FieldNow() != nullptr && Game.Window().bOpen && Game.Window().OpenTicks == 0; });
	const uint16 First = Game.Window().Openings;
	REQUIRE_FALSE(Game.Waits());
	Game.Tap(ListX, ListY);
	CHECK(Game.Pressed == 0);

	Game.ShowUntil(20, [&] { return Game.Waits(); });
	Game.Show(120);
	REQUIRE(Game.Waits());
	REQUIRE(Game.Window().Openings == First);
	Game.Tap(ListX, ListY);
	CHECK(Game.Pressed == FPadState::Bit(EPadButton::Cross));
	CHECK((!Game.Waits() || Game.Window().Openings != First));

	// So the whole scene is read.
	for (int32 Page = 0; Page < 6; ++Page)
	{
		Game.ShowUntil(30, [&] { return Game.Waits(); });
		Game.Show(12);
		Game.Tap(ListX, ListY);
		REQUIRE_FALSE(Game.Waits());
	}
}

TEST_CASE("An answer touched on the second screen is the one the scene goes on with", "[SecondScreen][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTalkedRun Game(*Disc);
	HaveAsked(Game);
	const auto [X, Y] = SecondAnswer();
	Game.Show(30);
	CHECK(Game.Window().ChoiceCursor == 0);
	// Beside the answers a tap gives none.
	Game.Tap(ListX, ListY);
	REQUIRE(Game.Window().bChoice);
	Game.Tap(X, Y);
	CHECK_FALSE(Game.Window().bChoice);
	Game.ShowUntil(5, [&] { return Game.Waits(); });
	CHECK(Game.Context().Variables.Raw(ChoiceVariable) == SecondAnswerLine);
	// The answer was given with no button, which what is said next would have been skipped by.
	CHECK(Game.Pressed == 0);
}

TEST_CASE("A tap meant to go on, as the answers come under it, gives none", "[SecondScreen][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const auto [X, Y] = SecondAnswer();
	// Before the buttons are there, and just as they are.
	for (const int32 Delay : {0, 13})
	{
		INFO(Delay << " frames after the question");
		FTalkedRun Game(*Disc);
		HaveAsked(Game);
		Game.Show(Delay);
		Game.Tap(X, Y);
		CHECK(Game.Window().bChoice);
		CHECK(Game.Window().ChoiceCursor == 0);
		CHECK(Game.Pressed == 0);
	}
}

TEST_CASE("Before anything was ever said the field's page stays until a line can be read", "[SecondScreen][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTalkedRun Game(*Disc);
	Game.Walk(9);
	// The field's page has the party and the commands, the talk's nothing but what was said.
	const auto Pictures = [&] { return std::ranges::count_if(Game.Page(), [](const FDrawPrimitive& Primitive) { return Primitive.Texture.has_value(); }); };
	const std::ptrdiff_t OfField = Pictures();
	REQUIRE(OfField > 60);
	REQUIRE(FEventMachine::StartScript(Game.Context(), 11, FEventMachine::TalkScript, FEventMachine::TalkPriority));
	Game.ShowUntil(20, [&] { return Game.Window().bOpen; });
	int32 Typed = 0;
	for (; Typed < 600 && !Game.Waits(); ++Typed)
	{
		REQUIRE(Pictures() > 60);
		Game.Show();
	}
	CHECK(Typed > 20);
	REQUIRE(Game.Waits());
	Game.Show(40);
	CHECK(Pictures() > 0);
	CHECK(Pictures() < 60);
}

TEST_CASE("Taps meant to go on open no menu while whoever talks takes a breath", "[SecondScreen][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// Map 9: both pause for a second in the middle of what they say, and hold nobody.
	for (const int32 Talker : {11, 14})
	{
		INFO("actor " << Talker);
		FTalkedRun Game(*Disc);
		REQUIRE_FALSE(Game.Run->EnterField(9));
		Game.ShowUntil(20, [&] { return Game.FieldNow() != nullptr && Game.Context().bFieldRunning; });
		Game.Show(120);
		REQUIRE(FEventMachine::StartScript(Game.Context(), Talker, FEventMachine::TalkScript, FEventMachine::TalkPriority));
		Game.ShowUntil(20, [&] { return Game.Window().bOpen; });
		Game.Show(30);
		int32 Paused = 0;
		for (int32 Taps = 0; Taps < 400 && FieldTalkUnderWay(Game.Context()); ++Taps)
		{
			// Where the talk's page has its arrow, the field's has a command of the menu.
			Game.Tap(285, 258);
			REQUIRE(Game.Run->Menus().Running() == nullptr);
			REQUIRE(Game.FieldNow() != nullptr);
			Paused += Game.Window().bOpen ? 0 : 1;
		}
		CHECK_FALSE(FieldTalkUnderWay(Game.Context()));
		CHECK(Paused > 0);
	}
}

TEST_CASE("A conversation that a battle broke off is not shown again after it, until somebody speaks", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr uint16 TavernMap = 9;
	constexpr int32 Talker = 11;
	FTalkedRun Game(*Disc);
	Game.Walk(TavernMap);
	const auto Letters = [&Game]()
	{
		const FTexturePage Page = FPanelArt::LettersTexture(0).Page;
		return std::ranges::count_if(Game.Page(), [&Page](const FDrawPrimitive& Primitive) { return Primitive.Texture && Primitive.Texture->Page.X == Page.X && Primitive.Texture->Page.Y == Page.Y; });
	};
	const auto Talks = [&Game]() { return FieldTalkUnderWay(Game.Context()) || Game.Context().Messages.OpenMask != 0; };
	const auto HearsOut = [&Game, &Talks]()
	{
		REQUIRE(FEventMachine::StartScript(Game.Context(), Talker, FEventMachine::TalkScript, FEventMachine::TalkPriority));
		Game.ShowUntil(20, [&] { return Game.Waits(); });
		for (int32 Pages = 0; Talks(); ++Pages)
		{
			REQUIRE(Pages < 40);
			Game.Show(30);
			Game.Tap(ListX, ListY);
			Game.ShowUntil(20, [&] { return Game.Waits() || !Talks(); });
		}
	};
	HearsOut();
	REQUIRE(RequestBattle(Game.Run->Loop(), 1, 0));
	Game.ShowUntil(30, [&] { return Game.Run->Loop()->Battle() != nullptr && Game.Run->Loop()->Battle()->Runtime().HasOpened(); });
	const_cast<FBattleContext&>(Game.Run->Loop()->Battle()->Runtime().Context()).End = BattleEnd::Escaped;
	Game.ShowUntil(30, [&] { return Game.Run->Loop()->Battle() == nullptr && Letters() == 0; });
	// What is written next is on the field's page, which comes with the party in the player's hands.
	Game.ShowUntil(10, [&] { return Letters() > 0; });
	CHECK(Game.IsWalking());

	// Who speaks after it is heard as ever.
	Game.Show(60);
	const auto OnFieldsPage = Letters();
	REQUIRE(FEventMachine::StartScript(Game.Context(), Talker, FEventMachine::TalkScript, FEventMachine::TalkPriority));
	Game.ShowUntil(20, [&] { return Game.Waits(); });
	Game.Show(30);
	CHECK(Letters() > OnFieldsPage);
}

TEST_CASE("What a shop's keeper said before it is not shown again after it", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// Each lets go of the party only a while after the shop, without another word.
	for (const FShop Shop : {FShop{114, 200, 12}, FShop{316, 160, 27}, FShop{530, 217, 16}})
	{
		INFO("map " << Shop.Map);
		FTalkedRun Game(*Disc);
		VisitShop(Game, Shop);
		Game.ShowUntil(5, [&] { return LettersOn(Game) == 0; });
		Game.ShowUntil(8, [&]
		{
			// The field's page has the party and the commands, the talk's nothing but what was said.
			REQUIRE((LettersOn(Game) == 0 || PicturesOn(Game) > 60));
			return Game.IsWalking() && LettersOn(Game) > 0;
		});
	}
}

TEST_CASE("A shop's keeper who has more to say after it is waited for in the dark, though the party could walk", "[SecondScreen][Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTalkedRun Game(*Disc);
	VisitShop(Game, {436, 100, 12});
	Game.ShowUntil(5, [&] { return LettersOn(Game) == 0; });
	bool bFree = false;
	Game.ShowUntil(8, [&]
	{
		const bool bSpeaks = Game.Context().Messages.OpenMask != 0;
		bFree = bFree || Game.IsWalking();
		REQUIRE((bSpeaks || LettersOn(Game) == 0));
		return bSpeaks;
	});
	CHECK(bFree);
	Game.ShowUntil(2, [&] { return LettersOn(Game) > 0; });
	CHECK(PicturesOn(Game) - LettersOn(Game) < 10);
}

TEST_CASE("A second screen nobody touches leaves a scene as it is without one", "[SecondScreen][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FPlayerSettings Settings;
	Settings.AutoAdvance = EMesAutoAdvance::Fast;
	FTalkedRun With(*Disc, Settings);
	FTalkedRun Without(*Disc, Settings, false);
	REQUIRE_FALSE(With.Run->EnterField(SceneMap));
	REQUIRE_FALSE(Without.Run->EnterField(SceneMap));
	uint16 Openings = 0;
	for (int32 Second = 0; Second < 40; ++Second)
	{
		INFO("second " << Second);
		With.Show(60);
		Without.Show(60);
		REQUIRE(With.Frames == Without.Frames);
		const FEventContext& Context = With.Context();
		const FEventContext& Other = Without.Context();
		REQUIRE(Context.Actors.size() == Other.Actors.size());
		for (std::size_t Actor = 0; Actor < Context.Actors.size(); ++Actor)
		{
			REQUIRE(Context.Actors[Actor].Translation == Other.Actors[Actor].Translation);
		}
		for (uint32 Address = 0; Address < FEventVariables::AddressEnd; Address += 2)
		{
			REQUIRE(Context.Variables.Raw(Address) == Other.Variables.Raw(Address));
		}
		for (std::size_t Window = 0; Window < Context.Messages.Windows.size(); ++Window)
		{
			REQUIRE(Context.Messages.Windows[Window].bOpen == Other.Messages.Windows[Window].bOpen);
			REQUIRE(Context.Messages.Windows[Window].Openings == Other.Messages.Windows[Window].Openings);
		}
		Openings = Context.Messages.Windows.front().Openings;
	}
	CHECK(Openings > 3);
}

TEST_CASE("Quick taps from before a conversation go on with it as soon as its page is there", "[SecondScreen][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTalkedRun Game(*Disc);
	REQUIRE_FALSE(Game.Run->EnterField(9));
	Game.ShowUntil(20, [&] { return Game.FieldNow() != nullptr && Game.Context().bFieldRunning; });
	Game.Show(120);
	// Where the field's page has its map, and the talk's what was said.
	for (int32 Taps = 0; Taps < 4; ++Taps)
	{
		Game.Tap(ListX, ListY);
	}
	REQUIRE(FEventMachine::StartScript(Game.Context(), 11, FEventMachine::TalkScript, FEventMachine::TalkPriority));
	for (int32 Taps = 0; !Game.Waits(); ++Taps)
	{
		REQUIRE(Taps < 60);
		REQUIRE(Game.Pressed == 0);
		Game.Tap(ListX, ListY);
	}
	// The page comes up with the first words, which takes a third of a second.
	for (int32 Taps = 0; Taps < 3 && Game.Pressed == 0; ++Taps)
	{
		Game.Tap(ListX, ListY);
	}
	CHECK(Game.Pressed == FPadState::Bit(EPadButton::Cross));
}
