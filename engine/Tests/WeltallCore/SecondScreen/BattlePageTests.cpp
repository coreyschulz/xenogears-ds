#include "Battle/BattleContext.h"
#include "Battle/BattlePanelFigures.h"
#include "Battle/BattleRuntime.h"
#include "Game/BattleGameProgram.h"
#include "Game/GameSession.h"
#include "Game/GameStagedState.h"
#include "Game/GameStaging.h"
#include "Game/SaveStateSlots.h"
#include "Graphics/TextureRegion.h"
#include "Input/ControlBindings.h"
#include "Menu/MenuGameMenus.h"
#include "SecondScreen/BattleLayout.h"
#include "Support/GameDiscs.h"
#include "TwoScreens.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <optional>
#include <system_error>
#include <variant>

using namespace Weltall;

// Whole battles on two displays: the second screen's page plays them, and the first keeps the scene alone.

namespace
{
	constexpr uint16 ForestMap = 22;
	constexpr uint8 ForestEnemies = 1;
	/** A forest the leader can walk in at once. */
	constexpr uint16 WalkedMap = 15;
	/** A hangar with two enemies of the gears' size, whom a party in gears can fight. */
	constexpr uint16 HangarMap = 414;
	constexpr uint8 HangarEnemies = 3;

	std::size_t Primitives(const FDisplayFrame& Frame)
	{
		std::size_t Count = 0;
		for (const FDisplayLayer& Layer : Frame.Layers)
		{
			const FDisplayListPart* const Part = std::get_if<FDisplayListPart>(&Layer);
			Count += Part != nullptr ? Part->List->Latest.Primitives.size() : 0;
		}
		return Count;
	}

	struct FBattleOnTwoScreens final : Testing::FTwoScreens
	{
		using FTwoScreens::FTwoScreens;
		using FTwoScreens::Tap;

		void StartConsole() override
		{
			FTwoScreens::StartConsole();
			Reader.Forget();
		}
		void Follow(bool bNewProgram) override
		{
			FTwoScreens::Follow(bNewProgram);
			Reader.Follow(*Run);
			const bool bRing = Figures().bValid && Figures().Ask == EBattleAsk::Ring;
			Commanded += bHadRing && !bRing ? 1 : 0;
			bHadRing = bRing;
		}

		const FBattlePanelFigures& Figures() const { return Reader.Figures(); }
		bool IsInBattle() const { return Run->Loop()->Battle() != nullptr; }

		/** From a map of the field into one of its battles, with a party no enemy there stands up to, or as the story has it. */
		void Enter(uint16 Map, uint8 Formation, bool bInGears, bool bMighty = true)
		{
			REQUIRE_FALSE(Run->EnterField(Map));
			ShowUntil(20, [&] { return FieldNow() != nullptr && Context().bFieldRunning; });
			Show(30);
			FGameState& State = Run->Session()->Game();
			MakeFullState(State);
			if (bMighty)
			{
				MakeMightyParty(State);
			}
			FStagedParty Party;
			Party.Members = {0, 2, 1};
			Party.Ride.assign(3, bInGears ? 1 : 0);
			Party.Apply(State, Run->Loop());
			REQUIRE(RequestBattle(Run->Loop(), Formation, 0));
			ShowUntil(20, [&] { return IsInBattle(); });
		}

		/** Display frames, each looked at. */
		void Pass(int32 Count, FPadState Held = {})
		{
			for (int32 Frame = 0; Frame < Count; ++Frame)
			{
				Show(1, Held);
				Look();
			}
		}
		template <typename FReached>
		void PassUntil(int32 Seconds, FReached&& Reached)
		{
			for (int32 Frame = 0; Frame < Seconds * 60; ++Frame)
			{
				if (Reached())
				{
					return;
				}
				Pass(1);
			}
			FAIL("what the test waits for did not come");
		}
		void Tap(const FPanelRect& Rect)
		{
			Touch(EPanelTouch::Down, Rect.MiddleX(), Rect.MiddleY());
			Pass(4);
			Touch(EPanelTouch::Lifted, Rect.MiddleX(), Rect.MiddleY());
			Pass(4);
		}

		/** What somebody does who only strikes, by touch alone, until the battle is over. */
		void Fight(int32 Seconds)
		{
			for (int32 Frame = 0; IsInBattle(); ++Frame)
			{
				REQUIRE(Frame < Seconds * 60);
				Answer();
			}
		}
		/** A tap for what is asked now, or a frame gone by. */
		void Answer()
		{
			switch (Figures().Ask)
			{
			case EBattleAsk::Ring: Tap(BattleLayout::Command(EBattleRingCommand::Attack)); break;
			case EBattleAsk::Attack: Tap(BattleLayout::Press(EBattlePress::Fierce)); break;
			case EBattleAsk::PressOn: Tap(BattleLayout::Area); break;
			case EBattleAsk::Nothing: Pass(1); break;
			case EBattleAsk::EtherList:
			case EBattleAsk::ItemList:
			case EBattleAsk::Specials:
			case EBattleAsk::Combo:
			case EBattleAsk::Target: FAIL("the battle asks what nobody chose"); break;
			}
		}

		/** How many of the HUD's pieces the first screen leaves out: as many as the page's parts have, or none. */
		std::size_t LeftOut()
		{
			const FShownElsewhere Taken = Second.IsShown() ? Second.TakenOver(*Run) : FShownElsewhere{};
			FDisplayFrame Whole;
			Display.SetShownElsewhere({});
			Display.Capture(*Run, Whole);
			Display.SetShownElsewhere(Taken);
			Display.Capture(*Run, First);
			REQUIRE(Primitives(Whole) >= Primitives(First));
			return Primitives(Whole) - Primitives(First);
		}
		std::size_t InPagesParts()
		{
			FDisplayFrame Parts;
			return Display.CaptureBattleParts(*Run, BattlePartsElsewhere, {}, 1.0f, Parts) ? Primitives(Parts) : 0;
		}

		/** The brightest colour of what the page has where the members' panels are. */
		int32 PanelLight() const
		{
			int32 Brightest = 0;
			for (const FDrawPrimitive& Primitive : Page())
			{
				const FDrawVertex& Corner = Primitive.Corners[0];
				if (Primitive.Texture && Corner.Y >= 0.0f && Corner.Y < BattleLayout::Member(0).Bottom())
				{
					Brightest = std::max({Brightest, int32{Corner.Color.R}, int32{Corner.Color.G}, int32{Corner.Color.B}});
				}
			}
			return Brightest;
		}

		/** What has to be so in every frame of a battle: nothing that is on the one screen is on the other, and the page's light never goes. */
		void Look()
		{
			if (!IsInBattle() || !Second.IsShown())
			{
				Lit = 0;
				return;
			}
			CHECK(LeftOut() == InPagesParts());
			const bool bFought = Figures().bValid && (Figures().Phase == EBattlePhase::Before || Figures().Phase == EBattlePhase::Fought);
			Lit = bFought ? Lit + 1 : 0;
			if (Lit > 40)
			{
				CHECK(PanelLight() >= 100);
			}
			if (Figures().bValid && Figures().Phase == EBattlePhase::Result)
			{
				++ResultFrames;
				// Its windows lie between two layers of the page's own.
				ResultShown += Below.Layers.size() == 3 ? 1 : 0;
			}
		}

		/** The picture on a member's panel, as it lies in the VRAM the page is drawn with. */
		FImageRgba8 FaceOf(int32 Slot) const
		{
			const FPanelRect Panel = BattleLayout::Member(Slot);
			for (const FDrawPrimitive& Primitive : Page())
			{
				const FDrawVertex& First = Primitive.Corners[0];
				const FDrawVertex& Last = Primitive.Corners[3];
				if (!Primitive.Texture || Primitive.Texture->Page.Depth != ETextureDepth::Indexed8 || First.X < Panel.X || First.X >= Panel.Right() || First.Y > Panel.Bottom())
				{
					continue;
				}
				const auto& Vram = static_cast<const Testing::FFakeDisplayDevice::FVramKept&>(*std::get<FDisplayListPart>(Below.Layers[0]).List->Vram);
				return DecodeTextureRegion(*Vram.Kept, TextureRegionBetween(PackTextureView(Primitive.Texture->Page, Primitive.Texture->Clut),
					static_cast<uint8>(First.U), static_cast<uint8>(First.V), static_cast<uint8>(Last.U - 1.0f), static_cast<uint8>(Last.V - 1.0f)));
			}
			FAIL("no picture on the panel of member " << Slot);
			return {};
		}

		/** Taps for whoever commands before the first member does, who then has the ring. */
		void ToTheFirstsRing()
		{
			const auto bOf = [this](bool bFirst) { return Figures().Ask == EBattleAsk::Ring && Figures().bListens && (Figures().Actor == 0) == bFirst; };
			for (int32 Commands = 0; !bOf(true); ++Commands)
			{
				REQUIRE(Commands < 12);
				PassUntil(60, [&] { return bOf(true) || bOf(false); });
				Pass(30);
				if (bOf(false))
				{
					Tap(BattleLayout::Command(EBattleRingCommand::Guard));
					PassUntil(5, [&] { return !bOf(false); });
				}
			}
		}

		FBattlePanelReader Reader;
		/** How often a ring was left with a command. */
		int32 Commanded = 0;
		bool bHadRing = false;
		int32 Lit = 0;
		int32 ResultFrames = 0;
		int32 ResultShown = 0;
	};

	constexpr uint16 Bit(EPadButton Button) { return FPadState::Bit(Button); }
}

TEST_CASE("A battle on foot is fought by touch alone, from the first command to the field after it", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const EBattleSpeed Speed = GENERATE(EBattleSpeed::Normal, EBattleSpeed::Quadruple);
	FPlayerSettings Settings;
	Settings.BattleSpeed = Speed;
	FBattleOnTwoScreens Game(*Disc, Settings);
	Game.Enter(ForestMap, ForestEnemies, false);
	Game.Fight(150);
	CHECK(Game.Run->Loop()->Field() != nullptr);
	CHECK(Game.ResultFrames > 10);
	CHECK(Game.ResultShown > Game.ResultFrames / 2);
	// The buttons it pressed are the one that goes on, and no other.
	CHECK(Game.Pressed == Bit(EPadButton::Cross));
	Game.Show(120);
	CHECK(Game.Page().size() > 20);
}

TEST_CASE("A battle in gears is fought by touch alone, from the first command to the field after it", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FBattleOnTwoScreens Game(*Disc);
	Game.Enter(HangarMap, HangarEnemies, true);
	Game.PassUntil(20, [&] { return Game.Figures().Ask == EBattleAsk::Ring; });
	CHECK(Game.Figures().Members[static_cast<std::size_t>(Game.Figures().Actor)].bInGear);
	Game.Fight(150);
	CHECK(Game.Run->Loop()->Field() != nullptr);
}

TEST_CASE("A battle that is lost leaves the second screen as it leaves the first", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FBattleOnTwoScreens Game(*Disc);
	// On foot before two of the gears' size, on guard and nothing else.
	Game.Enter(HangarMap, HangarEnemies, false, false);
	SetNearDeath(Game.Run->Session()->Game());
	bool bSomebodyDown = false;
	for (int32 Frame = 0; Game.IsInBattle(); ++Frame)
	{
		REQUIRE(Frame < 150 * 60);
		if (Game.Figures().Ask == EBattleAsk::Ring)
		{
			Game.Tap(BattleLayout::Command(EBattleRingCommand::Guard));
		}
		else
		{
			Game.Pass(1);
		}
		bSomebodyDown = bSomebodyDown || std::ranges::any_of(Game.Figures().Members, &FBattlePanelMember::bDown);
	}
	CHECK(bSomebodyDown);
	Game.Show(300);
}

TEST_CASE("The page's choices and the pad's are the same ones, whichever hand makes them", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FBattleOnTwoScreens Game(*Disc);
	Game.Enter(ForestMap, ForestEnemies, false);
	const FBattlePanelFigures& Figures = Game.Figures();
	const auto Until = [&](EBattleAsk Ask)
	{
		Game.PassUntil(10, [&, Ask] { return Figures.Ask == Ask && Figures.bListens; });
		Game.Pass(30);
	};
	const auto Press = [&](EPadButton Button)
	{
		Game.Pass(2, {Bit(Button)});
		Game.Pass(20);
	};
	const auto Cell = [](int32 Entry)
	{
		const FPanelRect Inside = BattleLayout::List.Inset(2.0f);
		FPanelRect Rect = Inside.Column(Entry % 2, 2, 2.0f);
		Rect.Y += BattleLayout::RowHeight * static_cast<float>(Entry / 2);
		Rect.Height = BattleLayout::RowHeight;
		return Rect;
	};

	Until(EBattleAsk::Ring);
	Game.Tap(BattleLayout::Command(EBattleRingCommand::Item));
	Until(EBattleAsk::ItemList);
	REQUIRE(Figures.Rows.size() > 8);
	CHECK(Figures.Cursor == 0);
	// The finger's row is the pad's, and from there it goes on by the pad.
	Game.Tap(Cell(4));
	Game.Pass(20);
	CHECK(Figures.Cursor == 4);
	CHECK(Figures.Ask == EBattleAsk::ItemList);
	Press(EPadButton::Down);
	CHECK(Figures.Cursor == 6);
	Press(EPadButton::Right);
	CHECK(Figures.Cursor == 7);
	Game.Tap(BattleLayout::Back);
	Until(EBattleAsk::Ring);
	// The page's own cancel by the pad, and an item given by touch to a member whose panel is touched.
	Game.Tap(BattleLayout::Command(EBattleRingCommand::Item));
	Until(EBattleAsk::ItemList);
	Press(EPadButton::Circle);
	Until(EBattleAsk::Ring);
	Game.Tap(BattleLayout::Command(EBattleRingCommand::Item));
	Until(EBattleAsk::ItemList);
	// A row the cursor is not on yet: the first touch goes there, and the button beside the list takes it.
	const auto ForParty = std::ranges::find_if(Figures.Rows, [&](const FBattlePanelRow& Row)
		{ return Row.bUsable && Row.Side == EBattleSide::Party && Row.Reach == EBattleReach::One && Row.Entry != Figures.Cursor && Row.Entry < 2 * BattleLayout::RowsShown; });
	REQUIRE(ForParty != Figures.Rows.end());
	const uint8 Entry = ForParty->Entry;
	const int32 Count = ForParty->Count;
	Game.Tap(Cell(Entry));
	Game.Pass(20);
	REQUIRE(Figures.Cursor == Entry);
	REQUIRE(Figures.Ask == EBattleAsk::ItemList);
	Game.Tap(BattleLayout::Take);
	Until(EBattleAsk::Target);
	// The enemies could have it too.
	REQUIRE(std::ranges::count(Figures.Targets, false, &FBattlePanelTarget::bEnemy) == 3);
	Game.Tap(BattleLayout::Back);
	Until(EBattleAsk::ItemList);
	CHECK(Figures.Cursor == Entry);
	// With the cursor on it one touch of the row is enough.
	Game.Tap(Cell(Entry));
	Until(EBattleAsk::Target);
	Game.Tap(BattleLayout::Member(1));
	Game.PassUntil(10, [&] { return Figures.Ask == EBattleAsk::Ring; });
	Game.Pass(30);
	Game.Tap(BattleLayout::Command(EBattleRingCommand::Item));
	Until(EBattleAsk::ItemList);
	const auto Left = std::ranges::find_if(Figures.Rows, [Entry](const FBattlePanelRow& Row) { return Row.Entry == Entry; });
	CHECK((Left == Figures.Rows.end() || Left->Count == Count - 1));
	CHECK(Game.Pressed == 0);
}

TEST_CASE("The battle's page rests while the game is paused or held, and goes on where it was", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FBattleOnTwoScreens Game(*Disc);
	Game.Enter(ForestMap, ForestEnemies, false);
	const FBattlePanelFigures& Figures = Game.Figures();
	Game.PassUntil(20, [&] { return Figures.Ask == EBattleAsk::Ring; });
	Game.Pass(60);
	const int32 Bright = Game.PanelLight();
	REQUIRE(Bright >= 100);
	const FPanelRect Attack = BattleLayout::Command(EBattleRingCommand::Attack);
	const auto CheckRests = [&]
	{
		CHECK(Game.PanelLight() < Bright / 2);
		CHECK(Game.PanelLight() > 0);
		Game.Touch(EPanelTouch::Down, Attack.MiddleX(), Attack.MiddleY());
		Game.Show(4);
		Game.Touch(EPanelTouch::Lifted, Attack.MiddleX(), Attack.MiddleY());
		Game.Show(20);
		CHECK(Figures.Ask == EBattleAsk::Ring);
	};
	for (const EControlAction Screen : {EControlAction::DeathblowList, EControlAction::MessageLog})
	{
		Game.Run->PressPortKey(Screen);
		REQUIRE(Game.Run->HoldsGame());
		Game.Show(4);
		CheckRests();
		Game.Run->PressPortKey(Screen);
		REQUIRE_FALSE(Game.Run->HoldsGame());
		Game.Show(4);
		CHECK(Game.PanelLight() == Bright);
	}
	Game.Show(2, {Bit(EPadButton::Start)});
	Game.Show(10);
	REQUIRE(Figures.bPaused);
	CheckRests();
	Game.Show(2, {Bit(EPadButton::Start)});
	Game.Show(10);
	REQUIRE_FALSE(Figures.bPaused);
	CHECK(Game.PanelLight() == Bright);
	// The turn begins with the AP that the command told of.
	const int32 TurnAp = Figures.Members[static_cast<std::size_t>(Figures.Actor)].TurnAp;
	Game.Tap(Attack);
	Game.PassUntil(2, [&] { return Figures.Ask == EBattleAsk::Attack; });
	CHECK(TurnAp > 0);
	CHECK(Figures.Attack.ApAtStart == TurnAp);
}

TEST_CASE("The second screen comes and goes in the middle of a battle, and the first has what it leaves", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FBattleOnTwoScreens Game(*Disc, {}, false);
	Game.Enter(ForestMap, ForestEnemies, false);
	const FBattlePanelFigures& Figures = Game.Figures();
	Game.ShowUntil(20, [&] { return Figures.Ask == EBattleAsk::Ring; });
	Game.Show(30);
	CHECK(Game.LeftOut() == 0);
	CHECK(Game.InPagesParts() > 0);
	Game.Second.SetShown(true);
	Game.Show(60);
	CHECK(Game.LeftOut() == Game.InPagesParts());
	CHECK(Game.PanelLight() >= 100);
	Game.Tap(BattleLayout::Command(EBattleRingCommand::Attack));
	Game.PassUntil(2, [&] { return Figures.Ask == EBattleAsk::Attack; });
	Game.Pass(30);
	Game.Second.SetShown(false);
	Game.Show(2);
	CHECK(Game.LeftOut() == 0);
	Game.Show(30, {Bit(EPadButton::Circle)});
	Game.Second.SetShown(true);
	Game.Show(60);
	REQUIRE(Figures.Ask == EBattleAsk::Ring);
	Game.Tap(BattleLayout::Command(EBattleRingCommand::Attack));
	Game.PassUntil(2, [&] { return Figures.Ask == EBattleAsk::Attack; });

	// The player keeps the first screen's HUD: the page is there beside it.
	FPlayerSettings Settings = Game.Run->Settings();
	Settings.SecondScreen.bClearsFirst = false;
	Game.Run->ApplySettings(Settings);
	Game.Show(30);
	CHECK(Game.LeftOut() == 0);
	CHECK(Game.PanelLight() >= 100);
}

TEST_CASE("Somebody who still taps on as a battle's result is over opens nothing in the field", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FBattleOnTwoScreens Game(*Disc);
	Game.Enter(ForestMap, ForestEnemies, false);
	while (Game.Figures().Phase != EBattlePhase::Result)
	{
		REQUIRE(Game.IsInBattle());
		Game.Answer();
	}
	// Where the field's page has the third member's panel, which opens a screen of the menu: three taps a second, or one each
	// two thirds of a second, and as many as fall into the time in which somebody sees that the battle is over.
	const bool bSlow = GENERATE(false, true);
	INFO((bSlow ? "slowly" : "quickly"));
	const auto Tap = [&] { Game.Tap(255.0f, 230.0f, bSlow ? 38 : 16); };
	for (int32 Taps = 0; Game.FieldNow() == nullptr; ++Taps)
	{
		REQUIRE(Taps < 300);
		Tap();
	}
	for (int32 Taps = 0; Taps < (bSlow ? 2 : 5); ++Taps)
	{
		Tap();
		CHECK(Game.Run->Menus().Running() == nullptr);
	}
	Game.Show(120);
	CHECK(Game.Run->Menus().Running() == nullptr);
	// After a moment's pause the same place is touched for what is there.
	Tap();
	Game.ShowUntil(3, [&] { return Game.Run->Menus().Running() != nullptr; });
}

TEST_CASE("A battle's result dims with the page it lies on", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FBattleOnTwoScreens Game(*Disc);
	Game.Enter(ForestMap, ForestEnemies, false);
	while (Game.Figures().Phase != EBattlePhase::Result)
	{
		REQUIRE(Game.IsInBattle());
		Game.Answer();
	}
	Game.Pass(60);
	const auto LightAt = [&](float Share)
	{
		FDisplayFrame Parts;
		REQUIRE(Game.Display.CaptureBattleParts(*Game.Run, BattlePartsElsewhere, {}, Share, Parts));
		double Sum = 0.0;
		for (const FDrawPrimitive& Primitive : std::get<FDisplayListPart>(Parts.Layers.front()).List->Latest.Primitives)
		{
			const FDrawColor Colour = Primitive.Texture && !Primitive.bModulate ? FDrawColor{128, 128, 128} : Primitive.Corners[0].Color;
			Sum += Colour.R + Colour.G + Colour.B;
		}
		return Sum;
	};
	const double Whole = LightAt(1.0f);
	REQUIRE(Whole > 0.0);
	CHECK(LightAt(0.5f) < 0.52 * Whole);
	CHECK(LightAt(0.5f) > 0.4 * Whole);
}

TEST_CASE("A tap too many on the way back to the commands spends no turn", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const bool bInGears = GENERATE(false, true);
	const int32 Apart = GENERATE(18, 24, 36, 60);
	INFO("a tap each " << Apart << " frames");
	FBattleOnTwoScreens Game(*Disc);
	Game.Enter(bInGears ? HangarMap : ForestMap, bInGears ? HangarEnemies : ForestEnemies, bInGears);
	Game.PassUntil(20, [&] { return Game.Figures().Ask == EBattleAsk::Ring; });
	Game.Pass(30);
	const int32 Actor = Game.Figures().Actor;
	Game.Tap(BattleLayout::Command(EBattleRingCommand::Ether));
	Game.PassUntil(5, [&] { return Game.Figures().Ask == EBattleAsk::EtherList; });
	Game.Pass(40);
	// One tap leaves the list; whoever goes back without looking gives it three, or two that are slow.
	for (int32 Taps = 0; Taps < (Apart < 60 ? 3 : 2); ++Taps)
	{
		Game.Tap(BattleLayout::Back);
		Game.Pass(Apart - 8);
	}
	Game.Pass(30);
	CHECK(Game.Figures().Ask == EBattleAsk::Ring);
	CHECK(Game.Figures().Actor == Actor);
	CHECK(Game.Figures().Members[static_cast<std::size_t>(Actor)].Gauge == 1.0f);
	// A moment later the same place is the button that is there.
	Game.Pass(90);
	Game.Tap(BattleLayout::Command(EBattleRingCommand::Guard));
	Game.PassUntil(5, [&] { return Game.Figures().Ask != EBattleAsk::Ring || Game.Figures().Actor != Actor; });
}

TEST_CASE("A row that is taken with its first tap has no use for a second, and neither has whom it can be for", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const int32 Apart = GENERATE(12, 18, 24, 36, 42);
	INFO("a tap each " << Apart << " frames");
	FBattleOnTwoScreens Game(*Disc);
	Game.Enter(ForestMap, ForestEnemies, false);
	Game.PassUntil(20, [&] { return Game.Figures().Ask == EBattleAsk::Ring; });
	Game.Pass(30);
	Game.Tap(BattleLayout::Command(EBattleRingCommand::Item));
	Game.PassUntil(5, [&] { return Game.Figures().Ask == EBattleAsk::ItemList; });
	Game.Pass(40);
	REQUIRE(Game.Figures().Cursor == 0);
	const FPanelRect Row = BattleLayout::List.Inset(2.0f).Row(0, 1, 0.0f).Column(0, 2, 2.0f);
	const auto TapRow = [&] { Game.Tap(FPanelRect{Row.X, Row.Y, Row.Width, BattleLayout::RowHeight}); };
	TapRow();
	Game.Pass(Apart - 8);
	TapRow();
	Game.Pass(60);
	REQUIRE(Game.Figures().Ask == EBattleAsk::Target);
	const FBattlePanelTarget* const Chosen = Game.Figures().ChosenTarget();
	REQUIRE(Chosen != nullptr);
	CHECK_FALSE(Chosen->bEnemy);
}

TEST_CASE("The button that takes a row takes whom it is for as well, as quickly as it is tapped twice", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const int32 Apart = GENERATE(24, 36, 48);
	INFO("a tap each " << Apart << " frames");
	FBattleOnTwoScreens Game(*Disc);
	Game.Enter(ForestMap, ForestEnemies, false);
	Game.PassUntil(20, [&] { return Game.Figures().Ask == EBattleAsk::Ring; });
	Game.Pass(30);
	Game.Tap(BattleLayout::Command(EBattleRingCommand::Item));
	Game.PassUntil(5, [&] { return Game.Figures().Ask == EBattleAsk::ItemList; });
	Game.Pass(40);
	Game.Tap(BattleLayout::Take);
	Game.Pass(Apart - 8);
	Game.Tap(BattleLayout::Take);
	Game.Pass(30);
	CHECK(Game.Figures().Ask != EBattleAsk::Target);
	CHECK(Game.Figures().Ask != EBattleAsk::ItemList);
}

TEST_CASE("Two quick taps on a command are one member's, however fast the battle runs", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FPlayerSettings Settings;
	Settings.BattleSpeed = GENERATE(EBattleSpeed::Double, EBattleSpeed::Quadruple);
	FBattleOnTwoScreens Game(*Disc, Settings);
	Game.Enter(ForestMap, ForestEnemies, false);
	const FPanelRect Guard = BattleLayout::Command(EBattleRingCommand::Guard);
	for (const int32 Between : {2, 4, 6, 9, 13})
	{
		INFO(Between << " frames between them");
		Game.PassUntil(60, [&] { return Game.Figures().Ask == EBattleAsk::Ring && Game.Figures().bListens; });
		Game.Pass(40);
		// Another member is ready as soon as this one's turn is over, and no enemy is.
		FBattleContext& Battle = const_cast<FBattleContext&>(Game.Run->Loop()->Battle()->Runtime().Context());
		for (std::size_t Slot = 0; Slot < FBattleContext::SlotCount; ++Slot)
		{
			const bool bParty = Slot < FBattleContext::PartySlotCount;
			if (Slot != Battle.Party.Actor && (bParty || Battle.Ready[Slot] != 0xFF))
			{
				Battle.Waits[Slot] = bParty ? 1 : Battle.FullWaits[Slot];
			}
		}
		const int32 Before = Game.Commanded;
		for (const int32 After : {Between, 14})
		{
			Game.Touch(EPanelTouch::Down, Guard.MiddleX(), Guard.MiddleY());
			Game.Pass(2);
			Game.Touch(EPanelTouch::Lifted, Guard.MiddleX(), Guard.MiddleY());
			Game.Pass(After);
		}
		CHECK(Game.Commanded == Before + 1);
	}
}

TEST_CASE("The first member's panel shows the form they fight in", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FPlayerSettings Settings;
	Settings.Balance.bIdsForm = true;
	FBattleOnTwoScreens Game(*Disc, Settings);
	Game.Enter(ForestMap, ForestEnemies, false);
	Game.ToTheFirstsRing();
	const FImageRgba8 Own = Game.FaceOf(0);
	const FImageRgba8 Others = Game.FaceOf(1);
	Game.Tap(BattleLayout::Command(EBattleRingCommand::Ether));
	Game.PassUntil(5, [&] { return Game.Figures().Ask == EBattleAsk::EtherList && Game.Figures().bListens; });
	REQUIRE_FALSE(Game.Figures().Rows.empty());
	REQUIRE(Game.Run->TouchBattle(FBattleTouch::Row(EBattleAsk::EtherList, Game.Figures().Rows.back().Entry)));
	Game.PassUntil(5, [&] { return Game.Figures().Ask == EBattleAsk::Target && Game.Figures().bListens; });
	Game.Pass(30);
	Game.Tap(BattleLayout::Take);
	Game.PassUntil(20, [&] { return Game.Figures().Members[0].bId; });
	Game.Pass(2);
	CHECK(Game.FaceOf(0).Pixels != Own.Pixels);
	CHECK(Game.FaceOf(1).Pixels == Others.Pixels);
}

TEST_CASE("A battle that another one follows at once is played on without the field between them", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FBattleOnTwoScreens Game(*Disc);
	Game.Enter(ForestMap, ForestEnemies, false);
	while (Game.Figures().Phase != EBattlePhase::Result)
	{
		REQUIRE(Game.IsInBattle());
		Game.Answer();
	}
	// As the events of the story's battles ask for the next one.
	constexpr uint8 NextEnemies = ForestEnemies + 1;
	const_cast<FBattleContext&>(Game.Run->Loop()->Battle()->Runtime().Context()).Event.Requests.Chain = FBattleChain{NextEnemies + 1, 0};
	for (int32 Frame = 0; Game.Figures().Phase == EBattlePhase::Result; ++Frame)
	{
		REQUIRE(Frame < 60 * 60);
		Game.Answer();
	}
	Game.PassUntil(20, [&]
	{
		CHECK(Game.FieldNow() == nullptr);
		return Game.IsInBattle() && Game.Figures().Ask == EBattleAsk::Ring;
	});
	Game.Pass(30);
	CHECK(Game.PanelLight() >= 100);
	Game.Fight(150);
	CHECK(Game.Run->Loop()->Field() != nullptr);
}

TEST_CASE("A state loaded in the middle of a battle leaves nothing of it on the second screen", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const std::filesystem::path Folder = std::filesystem::temp_directory_path() / "WeltallBattlePageStates";
	std::error_code Error;
	std::filesystem::remove_all(Folder, Error);
	FSaveStateSlots States(Folder);
	FBattleOnTwoScreens Game(*Disc);
	Game.Run->SetSaveStates(&States);
	Game.Walk(WalkedMap);
	Game.Run->PressPortKey(EControlAction::SaveState);
	REQUIRE(std::filesystem::exists(States.File(1)));
	Game.Enter(ForestMap, ForestEnemies, false);
	Game.PassUntil(20, [&] { return Game.Figures().Ask == EBattleAsk::Ring; });
	Game.Pass(30);
	// With a finger on a command.
	const FPanelRect Attack = BattleLayout::Command(EBattleRingCommand::Attack);
	Game.Touch(EPanelTouch::Down, Attack.MiddleX(), Attack.MiddleY());
	Game.Pass(2);
	const int32 Consoles = Game.Consoles;
	Game.Run->PressPortKey(EControlAction::LoadState);
	REQUIRE(Game.Consoles == Consoles + 1);
	Game.Show(1);
	Game.Touch(EPanelTouch::Lifted, Attack.MiddleX(), Attack.MiddleY());
	Game.ShowUntil(20, [&] { return Game.IsWalking(); });
	Game.Show(120);
	CHECK(Game.IsWalking());
	CHECK(Game.Pressed == 0);
	CHECK(Game.LeftOut() == 0);
	// And the next battle is like the first.
	REQUIRE(RequestBattle(Game.Run->Loop(), ForestEnemies, 0));
	Game.ShowUntil(20, [&] { return Game.IsInBattle(); });
	Game.PassUntil(20, [&] { return Game.Figures().Ask == EBattleAsk::Ring; });
	Game.Pass(30);
	Game.Tap(Attack);
	Game.PassUntil(2, [&] { return Game.Figures().Ask == EBattleAsk::Attack; });
}
