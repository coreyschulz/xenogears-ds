#include "../Display/FakeDisplayDevice.h"
#include "Battle/BattlePanelFigures.h"
#include "Battle/BattleTouch.h"
#include "SecondScreen/BattleBoard.h"
#include "SecondScreen/BattleLayout.h"
#include "SecondScreen/PanelArt.h"
#include "SecondScreen/PanelCanvas.h"
#include "SecondScreen/PanelTouch.h"
#include "Support/GameDiscs.h"
#include "Support/PlayedRun.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <functional>
#include <string>
#include <utility>
#include <vector>

using namespace Weltall;

// The battle's page without a battle: figures made up, those among them that no battle would have, drawn and touched.

namespace
{
	constexpr auto Weak = EBattlePress::Weak;
	constexpr auto Strong = EBattlePress::Strong;
	constexpr auto Fierce = EBattlePress::Fierce;
	constexpr int32 Infinity = FBattlePanelMember::InfinityLevel;
	constexpr double Step = 1.0 / 60.0;

	/** The page's pictures and letters, from a console that has just started. */
	struct FPictures final : Testing::FPlayedRun
	{
		using FPlayedRun::FPlayedRun;
		void StartConsole() override
		{
			FPlayedRun::StartConsole();
			Art.StartConsole(*Run);
		}

		Testing::FFakeDisplayDevice Device;
		FPanelArt Art{Device};
	};

	/** The board as the second screen shows it frame by frame, of Figures. */
	class FShownBoard
	{
	public:
		explicit FShownBoard(const FIso9660& Disc) : Pictures(Disc)
		{
			REQUIRE_FALSE(Pictures.Run->PowerOn());
			REQUIRE(Pictures.Art.IsReady());
		}

		/** A frame of the display's; what a finger asks for in it. */
		FBattleBoard::FWish Frame()
		{
			FBattleBoard::FWish Asked;
			for (const FPanelGesture& Gesture : Fingers.Take(Step))
			{
				const FBattleBoard::FWish Wish = Board.Take(Gesture);
				if (Wish.Touch || Wish.bConfirms)
				{
					CHECK_FALSE((Asked.Touch || Asked.bConfirms));
					Asked = Wish;
				}
			}
			Board.Update(Fingers, Step);
			bNews = bNews || Board.HasNews();
			Board.Follow(Figures);
			Fingers.BeginZones();
			List.Primitives.clear();
			{
				FPanelCanvas Canvas(Pictures.Art, List, Seconds);
				Board.Draw(Canvas, Fingers, Buttons, bTells);
			}
			if (Board.ShowsResult())
			{
				FDrawList Above;
				FPanelCanvas Canvas(Pictures.Art, Above, Seconds);
				Board.DrawOverResult(Canvas, Fingers, Buttons);
				List.Primitives.insert(List.Primitives.end(), Above.Primitives.begin(), Above.Primitives.end());
			}
			Seconds += Step;
			CheckWithinScreen();
			return Asked;
		}

		void Show(double For)
		{
			for (double Shown = 0.0; Shown < For; Shown += Step)
			{
				Frame();
			}
		}

		/** Other figures, shown until they can be touched. */
		void Show(FBattlePanelFigures Now)
		{
			Figures = std::move(Now);
			Show(1.0);
		}

		/** A finger there for a moment. */
		FBattleBoard::FWish Tap(float X, float Y)
		{
			FBattleBoard::FWish Asked;
			const auto Pass = [&]
			{
				const FBattleBoard::FWish Wish = Frame();
				Asked = Wish.Touch || Wish.bConfirms ? Wish : Asked;
			};
			Fingers.Touch(EPanelTouch::Down, 1, X, Y);
			Pass();
			Pass();
			Fingers.Touch(EPanelTouch::Lifted, 1, X, Y);
			Pass();
			Pass();
			return Asked;
		}
		FBattleBoard::FWish Tap(const FPanelRect& Rect) { return Tap(Rect.MiddleX(), Rect.MiddleY()); }

		/** Every texel and colour drawn in Rect with a picture: other digits are another writing. */
		std::vector<float> WrittenIn(const FPanelRect& Rect) const
		{
			std::vector<float> Written;
			for (const FDrawPrimitive& Primitive : List.Primitives)
			{
				if (Primitive.Texture && Rect.Contains(Primitive.Corners[0].X, Primitive.Corners[0].Y))
				{
					for (const FDrawVertex& Corner : Primitive.Corners)
					{
						Written.insert(Written.end(), {Corner.X, Corner.Y, Corner.U, Corner.V, static_cast<float>(Corner.Color.R)});
					}
				}
			}
			return Written;
		}

		/** The brightest colour of what lies in Rect. */
		int32 BrightestIn(const FPanelRect& Rect) const
		{
			int32 Brightest = 0;
			for (const FDrawPrimitive& Primitive : List.Primitives)
			{
				if (Rect.Contains(Primitive.Corners[0].X, Primitive.Corners[0].Y))
				{
					const FDrawColor Colour = Primitive.Corners[0].Color;
					Brightest = std::max({Brightest, int32{Colour.R}, int32{Colour.G}, int32{Colour.B}});
				}
			}
			return Brightest;
		}

		FBattlePanelFigures Figures;
		bool bTells = false;
		bool bNews = false;
		FBattleBoard Board;
		FPanelTouch Fingers;
		FDrawList List;

	private:
		/** Nothing is drawn where nobody sees it: but for a window's glow, all lies on the screen, or is cut off at a list's edge. */
		void CheckWithinScreen()
		{
			constexpr float Glow = 9.0f;
			constexpr float Right = static_cast<float>(FSecondScreen::Size.Width) + Glow;
			constexpr float Bottom = static_cast<float>(FSecondScreen::Size.Height) + Glow;
			int32 Outside = 0;
			for (const FDrawPrimitive& Primitive : List.Primitives)
			{
				for (std::size_t Corner = 0; Corner < Primitive.CornerCount; ++Corner)
				{
					const FScreenRect& Clip = Primitive.Clip;
					const float X = std::clamp(Primitive.Corners[Corner].X, static_cast<float>(Clip.X), static_cast<float>(Clip.X + Clip.Width));
					const float Y = std::clamp(Primitive.Corners[Corner].Y, static_cast<float>(Clip.Y), static_cast<float>(Clip.Y + Clip.Height));
					Outside += X < -Glow || Y < -Glow || X > Right || Y > Bottom ? 1 : 0;
				}
			}
			CHECK(Outside == 0);
		}

		FPictures Pictures;
		BattleParts::FButtons Buttons;
		double Seconds = 0.0;
	};

	const std::string LongName = "Somebody whose name is far too long";
	const std::string LongWords = "guards against an element, long";

	std::vector<FBattlePanelStatus> AllStatuses()
	{
		std::vector<FBattlePanelStatus> Statuses;
		for (uint8 Which = 0; Which < 9; ++Which)
		{
			Statuses.push_back({Which, Which % 2 == 0, Which, Which % 3 == 0 ? LongWords : "word"});
		}
		Statuses.push_back({FBattlePanelStatus::CannotAct, false, 1, ""});
		return Statuses;
	}

	FBattlePanelMember MemberOf(uint8 Character)
	{
		FBattlePanelMember Member;
		Member.bThere = true;
		Member.Character = Character;
		Member.Drawn = Character;
		Member.Name = "Name";
		Member.Hp = 480;
		Member.MaxHp = 999;
		Member.Ep = 40;
		Member.MaxEp = 99;
		Member.TurnAp = 7;
		Member.Gauge = 0.5f;
		return Member;
	}

	FBattlePanelMember InGear(FBattlePanelMember Member)
	{
		Member.bInGear = true;
		Member.Gear = Member.Character;
		Member.GearName = "Gear";
		Member.GearHp = 30000;
		Member.GearMaxHp = 60000;
		Member.Fuel = 2000;
		Member.MaxFuel = 9900;
		return Member;
	}

	FBattlePanelEnemy EnemyOf(uint8 Slot)
	{
		FBattlePanelEnemy Enemy;
		Enemy.Slot = Slot;
		Enemy.Name = "Enemy";
		Enemy.Twin = static_cast<uint8>(Slot - 2);
		Enemy.Hp = 700;
		Enemy.MaxHp = 1200;
		return Enemy;
	}

	/** Three members and some enemies, and nobody asked. */
	FBattlePanelFigures Fight(int32 Enemies = 3, bool bInGears = false)
	{
		FBattlePanelFigures Figures;
		Figures.bValid = true;
		Figures.Phase = EBattlePhase::Fought;
		for (uint8 Slot = 0; Slot < 3; ++Slot)
		{
			Figures.Members[Slot] = bInGears ? InGear(MemberOf(Slot)) : MemberOf(Slot);
		}
		for (int32 Index = 0; Index < Enemies; ++Index)
		{
			Figures.Enemies.push_back(EnemyOf(static_cast<uint8>(3 + Index)));
		}
		return Figures;
	}

	FBattlePanelFigures Asked(FBattlePanelFigures Figures, EBattleAsk Ask, int32 Actor = 0)
	{
		Figures.Ask = Ask;
		Figures.Actor = Actor;
		Figures.bListens = true;
		if (Actor >= 0)
		{
			Figures.Members[static_cast<std::size_t>(Actor)].bActs = true;
			Figures.Members[static_cast<std::size_t>(Actor)].Gauge = 1.0f;
		}
		return Figures;
	}

	FBattlePanelFigures Ring(bool bInGear = false)
	{
		using enum EBattleRingCommand;
		FBattlePanelFigures Figures = Asked(Fight(3, bInGear), EBattleAsk::Ring);
		constexpr std::array OnFoot{Attack, Item, Guard, Ether, Combo, Escape, Board};
		constexpr std::array InGears{Attack, Item, Charge, Ether, Booster, Escape, Special};
		constexpr std::array Words{0x1E, 0x1C, 0x22, 0x24, 0x2C, 0x1A, 0x2E};
		constexpr std::array GearWords{0x1E, 0x1C, 0x21, 0x2B, 0x2D, 0x1A, 0x2F};
		for (std::size_t Index = 0; Index < OnFoot.size(); ++Index)
		{
			Figures.Commands.push_back({(bInGear ? InGears : OnFoot)[Index], Index != 5, Index == 0, (bInGear ? GearWords : Words)[Index]});
		}
		Figures.Cockpit.bThere = bInGear;
		Figures.Cockpit.ChargeFuel = bInGear ? 30 : 0;
		return Figures;
	}

	void AddTargets(FBattlePanelFigures& Figures, bool bAll = false)
	{
		for (const FBattlePanelEnemy& Enemy : Figures.Enemies)
		{
			Figures.Targets.push_back({Enemy.Slot, true, Enemy.Name, Enemy.Twin, bAll || Figures.Targets.empty()});
		}
	}

	FBattlePanelDeathblow DeathblowOf(std::vector<EBattlePress> Presses, uint8 Done = 0, int32 Level = 0)
	{
		FBattlePanelDeathblow Deathblow;
		Deathblow.Name = "Blow";
		std::ranges::copy(Presses, Deathblow.Presses.begin());
		Deathblow.PressCount = static_cast<uint8>(Presses.size());
		Deathblow.Done = Done;
		Deathblow.Cost = 5;
		Deathblow.bPossible = true;
		Deathblow.Level = Level;
		return Deathblow;
	}

	FBattlePanelFigures Attacking(FBattlePanelFigures Figures, int32 Ap = 7)
	{
		Figures = Asked(std::move(Figures), EBattleAsk::Attack);
		AddTargets(Figures);
		Figures.Attack.bInGear = Figures.Members[0].bInGear;
		Figures.Attack.Ap = Ap;
		Figures.Attack.ApAtStart = Ap;
		for (int32 Press = 0; Press < 3; ++Press)
		{
			Figures.Attack.Presses[static_cast<std::size_t>(Press)] = {Figures.Attack.bInGear ? 10 * (Press + 1) : Press + 1, true, -1};
		}
		Figures.Blows = {true, Ap, Ap, {}};
		return Figures;
	}

	FBattlePanelFigures Listing(EBattleAsk List, int32 Rows)
	{
		FBattlePanelFigures Figures = Asked(Fight(3, List == EBattleAsk::Specials), List);
		Figures.List = List;
		for (int32 Index = 0; Index < Rows; ++Index)
		{
			FBattlePanelRow Row;
			Row.Entry = static_cast<uint8>(Index);
			Row.Name = "Row " + std::to_string(Index);
			Row.Cost = List == EBattleAsk::ItemList ? 0 : 4;
			Row.Count = List == EBattleAsk::ItemList ? 99 : 0;
			Row.bUsable = Index % 3 != 2;
			Row.bChosen = Index == 0;
			Row.Help = {"What it does", Index % 2 == 0 ? "and what else" : "\n"};
			Row.Whom = "Whom";
			Figures.Rows.push_back(std::move(Row));
		}
		Figures.Cursor = 0;
		return Figures;
	}

	FBattlePanelFigures ComboMenu(std::vector<uint8> Queue)
	{
		FBattlePanelFigures Figures = Listing(EBattleAsk::Combo, 7);
		Figures.Combo = {21, std::move(Queue), false};
		return Figures;
	}

	FBattlePanelFigures Choosing(bool bParty, bool bAll, int32 Enemies = 3)
	{
		FBattlePanelFigures Figures = Listing(EBattleAsk::EtherList, 4);
		Figures.Ask = EBattleAsk::Target;
		Figures.Reach = bAll ? EBattleReach::All : EBattleReach::One;
		for (FBattlePanelRow& Row : Figures.Rows)
		{
			Row.Side = bParty ? EBattleSide::Party : EBattleSide::Enemies;
		}
		Figures.Enemies.clear();
		for (int32 Index = 0; Index < Enemies; ++Index)
		{
			Figures.Enemies.push_back(EnemyOf(static_cast<uint8>(3 + Index)));
		}
		if (bParty)
		{
			for (uint8 Slot = 0; Slot < 3; ++Slot)
			{
				Figures.Targets.push_back({Slot, false, "Name", 0, bAll || Slot == 0});
			}
		}
		else
		{
			AddTargets(Figures, bAll);
		}
		return Figures;
	}

	/** Everything about everybody at its most, or gone. */
	void Overdo(FBattlePanelFigures& Figures)
	{
		FBattlePanelMember& First = Figures.Members[0];
		First.Name = LongName;
		First.Hp = 0;
		First.bDown = true;
		First.TurnAp = 255;
		First.StoredAp = 255;
		First.Statuses = AllStatuses();
		FBattlePanelMember& Second = Figures.Members[1];
		Second = InGear(MemberOf(FBattlePanelMember::Helper));
		Second.Twin = 2;
		Second.GearHp = 99999;
		Second.GearMaxHp = 99999;
		Second.AttackLevel = Infinity;
		Second.Gauge = 1.0f;
		Second.Statuses = AllStatuses();
		FBattlePanelMember& Third = Figures.Members[2];
		Third.Character = 200;
		Third.StoredAp = 28;
		Third.MaxEp = 0;
		Third.Ep = 0;
		for (std::size_t Index = 0; Index < Figures.Enemies.size(); ++Index)
		{
			FBattlePanelEnemy& Enemy = Figures.Enemies[Index];
			Enemy.Name = Index % 3 == 0 ? "" : Index % 3 == 1 ? LongName : "Enemy";
			Enemy.MaxHp = 65535;
			Enemy.bEndless = Index % 4 == 3;
			Enemy.Weaknesses = 0x3F;
			Enemy.Statuses = AllStatuses();
			Enemy.Drops = {{LongName, 50}, {"Thing", 1}};
			Enemy.bActs = Index == 1;
		}
		for (FBattlePanelRow& Row : Figures.Rows)
		{
			Row.Name = LongName;
			Row.Cost = 65535;
			Row.Count = 99;
			Row.Chance = 100;
			Row.Help = {LongName + LongName, LongName};
			Row.Whom = LongName;
		}
		for (FBattlePanelTarget& Target : Figures.Targets)
		{
			Target.Name = LongName;
		}
	}

	bool IsSame(const FBattleTouch& One, const FBattleTouch& Other)
	{
		return One.Kind == Other.Kind && One.Ask == Other.Ask && One.Number == Other.Number && One.ButtonCount == Other.ButtonCount
			&& std::equal(One.Buttons.begin(), One.Buttons.begin() + One.ButtonCount, Other.Buttons.begin());
	}

	void CheckAsks(const FBattleBoard::FWish& Wish, const FBattleTouch& Expected)
	{
		REQUIRE(Wish.Touch.has_value());
		CHECK_FALSE(Wish.bConfirms);
		CHECK(Wish.Touch->Kind == Expected.Kind);
		CHECK(int32{Wish.Touch->Number} == int32{Expected.Number});
		CHECK(IsSame(*Wish.Touch, Expected));
	}

	bool AsksNothing(const FBattleBoard::FWish& Wish) { return !Wish.Touch && !Wish.bConfirms; }

	/** A list's row, as it lies before it is pulled, and its middle. */
	FPanelRect RowPlace(int32 Entry)
	{
		const FPanelRect First = BattleLayout::List.Inset(2.0f).Row(0, 1, 0.0f).Column(Entry % 2, 2, 2.0f);
		return FPanelRect{First.X, First.Y + BattleLayout::RowHeight * static_cast<float>(Entry / 2), First.Width, BattleLayout::RowHeight};
	}

	/** One of the attack mode's targets, two side by side in one row. */
	FPanelRect TargetPlace(int32 Column)
	{
		return FPanelRect{BattleLayout::AttackSide.X, BattleLayout::AttackSide.Y, BattleLayout::AttackSide.Width, 28.0f}.Column(Column, 2, 3.0f);
	}

	/** The attack mode's last press is made: its blows fall and nothing is asked. */
	FBattlePanelFigures Striking(FBattlePanelFigures Figures)
	{
		Figures.Ask = EBattleAsk::Nothing;
		Figures.Actor = -1;
		Figures.bListens = false;
		Figures.Targets.clear();
		Figures.Attack = {};
		Figures.Blows = {true, 0, 3, {Fierce}};
		return Figures;
	}

	/** Where the first of the attack mode's Deathblows are: below the targets' one row and the AP. */
	FPanelRect DeathblowPlace(int32 Column)
	{
		return FPanelRect{BattleLayout::AttackSide.X, BattleLayout::AttackSide.Y + 28.0f + 4.0f + 26.0f + 4.0f, BattleLayout::AttackSide.Width, 28.0f}.Column(Column, 2, 4.0f);
	}
}

TEST_CASE("Every state of a battle is drawn within the second screen, however much or little there is to tell", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FShownBoard Shown(*Disc);
	std::vector<std::pair<EBattleView, FBattlePanelFigures>> States;
	for (int32 Enemies = 0; Enemies <= 8; ++Enemies)
	{
		States.emplace_back(EBattleView::Calm, Fight(Enemies));
		States.emplace_back(EBattleView::Attack, Attacking(Fight(Enemies), 3 + Enemies % 5));
		States.emplace_back(EBattleView::Attack, Attacking(Fight(Enemies, true)));
		States.emplace_back(EBattleView::Target, Choosing(false, Enemies % 2 == 0, Enemies));
	}
	States.emplace_back(EBattleView::Ring, Ring());
	States.emplace_back(EBattleView::Ring, Ring(true));
	for (const EBattleAsk List : {EBattleAsk::EtherList, EBattleAsk::ItemList, EBattleAsk::Specials})
	{
		for (const int32 Rows : {0, 1, 4, 16, 48})
		{
			States.emplace_back(EBattleView::List, Listing(List, Rows));
			// On the last of them, on an empty place behind them, and on none.
			for (const int32 Cursor : {Rows - 1, Rows + 3, -1})
			{
				States.emplace_back(EBattleView::List, Listing(List, Rows)).second.Cursor = Cursor;
			}
		}
	}
	States.emplace_back(EBattleView::Combo, ComboMenu({}));
	States.emplace_back(EBattleView::Combo, ComboMenu({0, 1, 1, 6, 6, 6, 6}));
	States.emplace_back(EBattleView::Target, Choosing(true, false));
	States.emplace_back(EBattleView::Target, Choosing(true, true));
	for (const EBattleAsk Ask : {EBattleAsk::Nothing, EBattleAsk::PressOn})
	{
		States.emplace_back(EBattleView::Scene, Asked(Fight(5), Ask, -1)).second.bScene = true;
	}
	for (const EBattleAsk Ask : {EBattleAsk::Nothing, EBattleAsk::PressOn})
	{
		States.emplace_back(EBattleView::Result, Asked(Fight(0), Ask, -1)).second.Phase = EBattlePhase::Result;
	}
	// Nobody has anything that a story may not have given them yet.
	States.emplace_back(EBattleView::Calm, FBattlePanelFigures{.bValid = true});
	// The attack mode with as many Deathblows as a member learns, some of them out of reach, and a turn's presses made.
	for (const bool bInGear : {false, true})
	{
		FBattlePanelFigures Many = Attacking(Fight(4, bInGear));
		for (int32 Index = 0; Index < 30; ++Index)
		{
			FBattlePanelDeathblow Deathblow = DeathblowOf({Weak, Strong, Fierce, Weak, Weak, Strong, static_cast<EBattlePress>(Index % 3)}, static_cast<uint8>(Index % 7), bInGear ? 1 + Index % 4 : 0);
			Deathblow.Name = Index % 2 == 0 ? LongName : "Blow";
			Deathblow.bPossible = Index % 5 != 0;
			Many.Attack.Deathblows.push_back(Deathblow);
		}
		Many.Attack.Teachable = Many.Attack.Deathblows;
		Many.Attack.Made = {Weak, Strong, Fierce, Weak, Weak, Weak, Weak};
		Many.Attack.Ap = 0;
		Many.Attack.bCancelEndsTurn = true;
		Many.Attack.bTargetLocked = true;
		Many.Attack.Presses[0].Shots = 0;
		Many.Attack.Presses[2] = {9, false, 100, LongName};
		States.emplace_back(EBattleView::Attack, Many);
	}

	Shown.Board.SetGuides(true);
	for (const bool bOverdone : {false, true})
	{
		for (const bool bPaused : {false, true})
		{
			for (std::size_t Index = 0; Index < States.size(); ++Index)
			{
				INFO("state " << Index << (bOverdone ? ", everything at its most" : "") << (bPaused ? ", paused" : ""));
				auto [View, Figures] = States[Index];
				if (bOverdone)
				{
					Overdo(Figures);
				}
				Shown.bTells = Index % 2 == 0;
				Shown.Figures = Figures;
				Shown.Figures.bPaused = false;
				Shown.Show(0.6);
				Shown.Figures.bPaused = bPaused;
				Shown.bTells = !Shown.bTells;
				Shown.Show(0.1);
				CHECK(Shown.Board.Shown() == View);
				CHECK(Shown.Board.ShowsResult() == (View == EBattleView::Result));
			}
		}
	}
	// And after all of them nothing, as the battle goes.
	Shown.Figures = {};
	Shown.Show(1.0);
	CHECK(Shown.List.Primitives.empty());
}

TEST_CASE("Each thing the battle page shows asks for what is written on it", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FShownBoard Shown(*Disc);
	SECTION("the commands")
	{
		for (const bool bInGear : {false, true})
		{
			Shown.Show(Ring(bInGear));
			for (const FBattlePanelCommand& Command : FBattlePanelFigures(Shown.Figures).Commands)
			{
				// Also one that cannot be had: the game refuses it aloud.
				CheckAsks(Shown.Tap(BattleLayout::Command(Command.Command)), FBattleTouch::Command(Command.Command));
			}
			CHECK(AsksNothing(Shown.Tap(BattleLayout::Member(1))));
		}
	}
	SECTION("the attack mode")
	{
		Shown.Show(Attacking(Fight(2)));
		for (const EBattlePress Which : {Weak, Strong, Fierce})
		{
			CheckAsks(Shown.Tap(BattleLayout::Press(Which)), FBattleTouch::Press(Which));
		}
		const FPanelRect Targets{BattleLayout::AttackSide.X, BattleLayout::AttackSide.Y, BattleLayout::AttackSide.Width, 28.0f};
		CheckAsks(Shown.Tap(Targets.Column(0, 2, 3.0f)), FBattleTouch::AttackTarget(3));
		CheckAsks(Shown.Tap(Targets.Column(1, 2, 3.0f)), FBattleTouch::AttackTarget(4));
		CheckAsks(Shown.Tap(BattleLayout::Back), FBattleTouch::Cancel(EBattleAsk::Attack));

		// A Deathblow is asked for with the presses it still takes; one that another press has led away from is gone.
		FBattlePanelFigures Pressed = Attacking(Fight(1));
		Pressed.Attack.Deathblows = {DeathblowOf({Weak, Strong, Fierce}, 1), DeathblowOf({Weak, Fierce}, 1), DeathblowOf({Weak}, 1)};
		Pressed.Attack.Deathblows[0].bPossible = false;
		Pressed.Attack.Made = {Weak};
		Pressed.Attack.bTargetLocked = true;
		Shown.Show(Pressed);
		CheckAsks(Shown.Tap(DeathblowPlace(0)), FBattleTouch::Presses(std::array{Fierce}));
		CHECK(AsksNothing(Shown.Tap(DeathblowPlace(1))));
		// There is nobody else to choose any more.
		CHECK(AsksNothing(Shown.Tap(Targets)));

		// In a gear those above its attack level stand behind the others, and the game says no to them.
		FBattlePanelFigures Gear = Attacking(Fight(1, true));
		Gear.Attack.Deathblows = {DeathblowOf({Weak, Strong}, 0, 2), DeathblowOf({Strong, Strong}, 0, 1)};
		Gear.Attack.Deathblows[0].bPossible = false;
		Shown.Show(Gear);
		CheckAsks(Shown.Tap(DeathblowPlace(0)), FBattleTouch::Presses(std::array{Strong, Strong}));
		CheckAsks(Shown.Tap(DeathblowPlace(1)), FBattleTouch::Presses(std::array{Weak, Strong}));
	}
	SECTION("a list")
	{
		const auto Cell = [](int32 Entry) { return BattleLayout::List.Inset(2.0f).Row(0, 1, 0.0f).Column(Entry % 2, 2, 2.0f).Moved(0.0f, BattleLayout::RowHeight * static_cast<float>(Entry / 2)); };
		const auto CellMiddle = [&](int32 Entry) { return FPanelPoint{Cell(Entry).MiddleX(), Cell(Entry).Y + BattleLayout::RowHeight * 0.5f}; };
		for (const EBattleAsk List : {EBattleAsk::EtherList, EBattleAsk::ItemList})
		{
			Shown.Show(Listing(List, 48));
			// The first tap goes there, and the next one takes it.
			CheckAsks(Shown.Tap(CellMiddle(5).X, CellMiddle(5).Y), FBattleTouch::PointAtRow(List, 5));
			Shown.Figures.Rows[0].bChosen = false;
			Shown.Figures.Rows[5].bChosen = true;
			Shown.Figures.Cursor = 5;
			Shown.Show(0.2);
			CheckAsks(Shown.Tap(CellMiddle(5).X, CellMiddle(5).Y), FBattleTouch::Row(List, 5));
			CheckAsks(Shown.Tap(BattleLayout::Take), FBattleTouch::Row(List, 5));
			CheckAsks(Shown.Tap(BattleLayout::Back), FBattleTouch::Cancel(List));

			// Pulled up by three rows, what lies under the finger is what is written there.
			const FPanelPoint From = CellMiddle(8);
			Shown.Fingers.Touch(EPanelTouch::Down, 1, From.X, From.Y);
			Shown.Frame();
			for (int32 Part = 1; Part <= 10; ++Part)
			{
				Shown.Fingers.Touch(EPanelTouch::Moved, 1, From.X, From.Y - 8.1f * static_cast<float>(Part));
				CHECK(AsksNothing(Shown.Frame()));
			}
			Shown.Show(0.5);
			Shown.Fingers.Touch(EPanelTouch::Lifted, 1, From.X, From.Y - 81.0f);
			CHECK(AsksNothing(Shown.Frame()));
			Shown.Show(1.0);
			CheckAsks(Shown.Tap(CellMiddle(2).X, CellMiddle(2).Y), FBattleTouch::PointAtRow(List, 8));

			// The pad's cursor brings the list along.
			Shown.Figures.Rows[5].bChosen = false;
			Shown.Figures.Rows[47].bChosen = true;
			Shown.Figures.Cursor = 47;
			Shown.Show(0.5);
			CheckAsks(Shown.Tap(CellMiddle(11).X, CellMiddle(11).Y), FBattleTouch::Row(List, 47));

			// Pulled away from it, the button takes nothing that cannot be seen: it brings it back into sight first.
			const FPanelPoint Top = CellMiddle(0);
			Shown.Fingers.Touch(EPanelTouch::Down, 1, Top.X, Top.Y);
			Shown.Frame();
			for (int32 Part = 1; Part <= 10; ++Part)
			{
				Shown.Fingers.Touch(EPanelTouch::Moved, 1, Top.X, Top.Y + 15.0f * static_cast<float>(Part));
				Shown.Frame();
			}
			Shown.Show(0.5);
			Shown.Fingers.Touch(EPanelTouch::Lifted, 1, Top.X, Top.Y + 150.0f);
			Shown.Frame();
			Shown.Show(1.0);
			CHECK(AsksNothing(Shown.Tap(BattleLayout::Take)));
			Shown.Show(1.0);
			CheckAsks(Shown.Tap(BattleLayout::Take), FBattleTouch::Row(List, 47));
		}
		// One column of a gear's Specials.
		Shown.Show(Listing(EBattleAsk::Specials, 4));
		CheckAsks(Shown.Tap(CellMiddle(3).X, CellMiddle(3).Y), FBattleTouch::PointAtRow(EBattleAsk::Specials, 1));
	}
	SECTION("the Combo menu")
	{
		Shown.Show(ComboMenu({1}));
		for (uint8 Entry = 0; Entry < 7; ++Entry)
		{
			CheckAsks(Shown.Tap(BattleLayout::ComboCell(Entry)), FBattleTouch::ComboCell(Entry));
		}
		CheckAsks(Shown.Tap(BattleLayout::ComboCell(BattleLayout::ComboGo)), FBattleTouch::ComboGo());
		CheckAsks(Shown.Tap(BattleLayout::Back), FBattleTouch::Cancel(EBattleAsk::Combo));
		// With nothing queued the word to go is dark, and no second way back.
		Shown.Show(ComboMenu({}));
		CHECK(AsksNothing(Shown.Tap(BattleLayout::ComboCell(BattleLayout::ComboGo))));
		CheckAsks(Shown.Tap(BattleLayout::Back), FBattleTouch::Cancel(EBattleAsk::Combo));
	}
	SECTION("whom it is for")
	{
		Shown.Show(Choosing(false, false, 8));
		for (int32 Index = 0; Index < 8; ++Index)
		{
			CheckAsks(Shown.Tap(BattleLayout::Enemy(Index, 8)), FBattleTouch::Target(static_cast<uint8>(3 + Index)));
		}
		CHECK(AsksNothing(Shown.Tap(BattleLayout::Member(0))));
		CheckAsks(Shown.Tap(BattleLayout::Back), FBattleTouch::Cancel(EBattleAsk::Target));
		// What the cursor is on, as the confirm button would take it.
		CheckAsks(Shown.Tap(BattleLayout::Take), FBattleTouch::Target(3));
		// The party's are the panels they have anyway.
		Shown.Show(Choosing(true, false));
		for (uint8 Slot = 0; Slot < 3; ++Slot)
		{
			CheckAsks(Shown.Tap(BattleLayout::Member(Slot)), FBattleTouch::Target(Slot));
		}
		CHECK(AsksNothing(Shown.Tap(BattleLayout::Page)));

		// A remedy can be given to an enemy too, but is seldom meant to be: the first tap there only points, the next one takes it.
		FBattlePanelFigures Remedy = Choosing(true, false);
		AddTargets(Remedy);
		for (FBattlePanelTarget& Target : Remedy.Targets)
		{
			Target.bChosen = Target.Slot == 0;
		}
		Shown.Show(Remedy);
		CheckAsks(Shown.Tap(BattleLayout::Enemy(1, 3)), FBattleTouch::PointAtTarget(4));
		CheckAsks(Shown.Tap(BattleLayout::Member(2)), FBattleTouch::Target(2));
		for (FBattlePanelTarget& Target : Shown.Figures.Targets)
		{
			Target.bChosen = Target.Slot == 4;
		}
		Shown.Show(0.2);
		CheckAsks(Shown.Tap(BattleLayout::Enemy(1, 3)), FBattleTouch::Target(4));
		CheckAsks(Shown.Tap(BattleLayout::Take), FBattleTouch::Target(4));
	}
	SECTION("a message that has been read, and the result")
	{
		Shown.Show(Asked(Fight(0), EBattleAsk::PressOn, -1));
		CHECK(Shown.Tap(20.0f, 20.0f).bConfirms);
		CHECK(Shown.Tap(BattleLayout::Area).bConfirms);
		FBattlePanelFigures Won = Asked(Fight(0), EBattleAsk::PressOn, -1);
		Won.Phase = EBattlePhase::Result;
		Shown.Show(Won);
		CHECK(Shown.Tap(BattleLayout::Area).bConfirms);
	}
	SECTION("nothing, while nobody is asked")
	{
		Shown.Show(Fight());
		for (float Y = 10.0f; Y < 270.0f; Y += 20.0f)
		{
			CHECK(AsksNothing(Shown.Tap(155.0f, Y)));
		}
	}
}

TEST_CASE("The battle page takes no finger for what came up under it a moment ago", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FShownBoard Shown(*Disc);
	Shown.Show(Ring());
	CheckAsks(Shown.Tap(BattleLayout::Command(EBattleRingCommand::Attack)), FBattleTouch::Command(EBattleRingCommand::Attack));
	// The attack mode's buttons lie where the command was: the second of two quick taps is for neither.
	Shown.Figures = Attacking(Fight(1));
	CHECK(AsksNothing(Shown.Tap(BattleLayout::Press(Strong))));
	CHECK(AsksNothing(Shown.Tap(BattleLayout::Press(Strong))));
	CHECK(Shown.Board.Shown() == EBattleView::Attack);
	Shown.Show(0.4);
	CheckAsks(Shown.Tap(BattleLayout::Press(Strong)), FBattleTouch::Press(Strong));

	// A finger that lay there before is not one that presses.
	Shown.Show(Ring());
	const FPanelRect Place = BattleLayout::Press(Strong);
	Shown.Fingers.Touch(EPanelTouch::Down, 1, Place.MiddleX(), Place.MiddleY());
	Shown.Frame();
	Shown.Figures = Attacking(Fight(1));
	for (int32 Frame = 0; Frame < 60; ++Frame)
	{
		CHECK(AsksNothing(Shown.Frame()));
	}
	Shown.Fingers.Touch(EPanelTouch::Lifted, 1, Place.MiddleX(), Place.MiddleY());
	CHECK(AsksNothing(Shown.Frame()));

	// Paused the game stands, and so does the page.
	Shown.Figures.bPaused = true;
	Shown.Show(0.1);
	CHECK(AsksNothing(Shown.Tap(Place)));
	Shown.Figures.bPaused = false;
	Shown.Show(0.1);
	CheckAsks(Shown.Tap(Place), FBattleTouch::Press(Strong));
}

TEST_CASE("Whoever knows the way through a battle's page need not wait for it", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FShownBoard Shown(*Disc);
	const auto UntilShown = [&](EBattleView View) {
		for (int32 Frame = 0; Shown.Board.Shown() != View; ++Frame)
		{
			REQUIRE(Frame < 8);
			Shown.Frame();
		}
	};
	Shown.Show(Ring());
	CheckAsks(Shown.Tap(BattleLayout::Command(EBattleRingCommand::Attack)), FBattleTouch::Command(EBattleRingCommand::Attack));
	Shown.Figures = Attacking(Fight(1));
	UntilShown(EBattleView::Attack);
	// The view has only just come: what lies elsewhere can be had at once, and nothing where the command was.
	CHECK(AsksNothing(Shown.Tap(BattleLayout::Press(Strong))));
	CheckAsks(Shown.Tap(BattleLayout::Press(Weak)), FBattleTouch::Press(Weak));

	// In the ring of the next member just so: two quick taps on Guard are one member's, and any other command can be had.
	Shown.Show(Ring());
	CheckAsks(Shown.Tap(BattleLayout::Command(EBattleRingCommand::Guard)), FBattleTouch::Command(EBattleRingCommand::Guard));
	Shown.Figures = Ring();
	Shown.Figures.Members[0].bActs = false;
	Shown.Figures.Members[1].bActs = true;
	Shown.Figures.Actor = 1;
	Shown.Show(0.1);
	CHECK(AsksNothing(Shown.Tap(BattleLayout::Command(EBattleRingCommand::Guard))));
	CheckAsks(Shown.Tap(BattleLayout::Command(EBattleRingCommand::Attack)), FBattleTouch::Command(EBattleRingCommand::Attack));

	// Where any touch goes on, nobody can have seen yet from what.
	Shown.Figures = Asked(Fight(0), EBattleAsk::PressOn, -1);
	UntilShown(EBattleView::Scene);
	CHECK(AsksNothing(Shown.Tap(20.0f, 20.0f)));
	Shown.Show(0.4);
	CHECK(Shown.Tap(20.0f, 20.0f).bConfirms);
}

TEST_CASE("Any number of quick taps on a row are for the row, and for nobody who has come up in its place", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FShownBoard Shown(*Disc);
	// The cursor is on the row already: the first tap takes it.
	constexpr int32 Entry = 5;
	const FPanelPoint Place{RowPlace(Entry).MiddleX(), RowPlace(Entry).MiddleY()};
	FBattlePanelFigures Rows = Listing(EBattleAsk::ItemList, 8);
	Rows.Rows[0].bChosen = false;
	Rows.Rows[Entry].bChosen = true;
	Rows.Cursor = Entry;
	Shown.Show(Rows);
	CheckAsks(Shown.Tap(Place.X, Place.Y), FBattleTouch::Row(EBattleAsk::ItemList, Entry));
	// A remedy, which can be given to an enemy too, and one of them stands there now.
	Shown.Figures = Choosing(true, false);
	Shown.Figures.List = EBattleAsk::ItemList;
	AddTargets(Shown.Figures);
	const auto Enemies = [](int32 Index) { return BattleLayout::Enemy(Index, 3); };
	const bool bUnderIt = Enemies(0).Contains(Place.X, Place.Y) || Enemies(1).Contains(Place.X, Place.Y) || Enemies(2).Contains(Place.X, Place.Y);
	REQUIRE(bUnderIt);
	for (int32 Tap = 0; Tap < 4; ++Tap)
	{
		INFO("tap " << Tap);
		Shown.Show(0.3);
		CHECK(AsksNothing(Shown.Tap(Place.X, Place.Y)));
	}
	Shown.Show(1.0);
	const FBattleBoard::FWish Wish = Shown.Tap(Place.X, Place.Y);
	REQUIRE(Wish.Touch.has_value());
	CHECK(Wish.Touch->Kind == FBattleTouch::PointAtTarget(3).Kind);
}

TEST_CASE("Back from whom a row is for, its list lies where it was", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FShownBoard Shown(*Disc);
	Shown.Show(Listing(EBattleAsk::ItemList, 48));
	// Pulled up by three rows, and one of those taken that are seen now.
	const FPanelPoint From{RowPlace(8).MiddleX(), RowPlace(8).MiddleY()};
	Shown.Fingers.Touch(EPanelTouch::Down, 1, From.X, From.Y);
	Shown.Frame();
	for (int32 Part = 1; Part <= 10; ++Part)
	{
		Shown.Fingers.Touch(EPanelTouch::Moved, 1, From.X, From.Y - 8.1f * static_cast<float>(Part));
		Shown.Frame();
	}
	Shown.Show(0.5);
	Shown.Fingers.Touch(EPanelTouch::Lifted, 1, From.X, From.Y - 81.0f);
	Shown.Show(1.0);
	CheckAsks(Shown.Tap(RowPlace(2)), FBattleTouch::PointAtRow(EBattleAsk::ItemList, 8));
	FBattlePanelFigures Rows = Shown.Figures;
	Rows.Rows[0].bChosen = false;
	Rows.Rows[8].bChosen = true;
	Rows.Cursor = 8;
	Shown.Show(Rows);
	CheckAsks(Shown.Tap(RowPlace(2)), FBattleTouch::Row(EBattleAsk::ItemList, 8));

	Shown.Figures = Choosing(true, false);
	Shown.Figures.List = EBattleAsk::ItemList;
	Shown.Show(1.0);
	CheckAsks(Shown.Tap(BattleLayout::Back), FBattleTouch::Cancel(EBattleAsk::Target));
	Shown.Show(Rows);
	CheckAsks(Shown.Tap(RowPlace(4)), FBattleTouch::PointAtRow(EBattleAsk::ItemList, 10));

	// Another member's list begins anew.
	FBattlePanelFigures Others = Listing(EBattleAsk::ItemList, 48);
	Others.Actor = 1;
	Shown.Show(Others);
	CheckAsks(Shown.Tap(RowPlace(4)), FBattleTouch::PointAtRow(EBattleAsk::ItemList, 4));
}

TEST_CASE("A finger that stops the list of Deathblows as it runs on makes none of them", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FShownBoard Shown(*Disc);
	FBattlePanelFigures Many = Attacking(Fight(2));
	Many.Attack.Deathblows.clear();
	for (const EBattlePress First : {Weak, Strong, Fierce})
	{
		for (const EBattlePress Second : {Weak, Strong, Fierce})
		{
			Many.Attack.Deathblows.push_back(DeathblowOf({First, Second}));
			Many.Attack.Deathblows.push_back(DeathblowOf({First, Second, Fierce}));
		}
	}
	Shown.Show(Many);
	const FPanelRect Place = DeathblowPlace(0);
	const bool bThumbRests = GENERATE(false, true);
	if (bThumbRests)
	{
		// Another finger, that lies elsewhere all the while, has nothing to do with the list.
		Shown.Fingers.Touch(EPanelTouch::Down, 7, 120.0f, 262.0f);
	}
	const auto Flick = [&]
	{
		constexpr int32 Parts = 6;
		const float From = Place.MiddleY() + 40.0f;
		Shown.Fingers.Touch(EPanelTouch::Down, 1, Place.MiddleX(), From);
		Shown.Frame();
		for (int32 Part = 1; Part <= Parts; ++Part)
		{
			Shown.Fingers.Touch(EPanelTouch::Moved, 1, Place.MiddleX(), From - 6.0f * static_cast<float>(Part));
			Shown.Frame();
		}
		Shown.Fingers.Touch(EPanelTouch::Lifted, 1, Place.MiddleX(), From - 36.0f);
		Shown.Frame();
	};
	Flick();
	Shown.Show(0.15);
	const auto Lies = [&Shown]
	{
		// Where the letters are, whatever light the finger puts them in.
		std::vector<float> Heights;
		for (const FDrawPrimitive& Primitive : Shown.List.Primitives)
		{
			if (Primitive.Texture)
			{
				Heights.push_back(Primitive.Corners[0].Y);
			}
		}
		return Heights;
	};
	const std::vector<float> Running = Lies();
	Shown.Frame();
	CHECK(Lies() != Running);
	Shown.Fingers.Touch(EPanelTouch::Down, 1, Place.MiddleX(), Place.MiddleY());
	Shown.Frame();
	const std::vector<float> Stopped = Lies();
	Shown.Show(0.2);
	CHECK(Lies() == Stopped);
	Shown.Fingers.Touch(EPanelTouch::Lifted, 1, Place.MiddleX(), Place.MiddleY());
	CHECK(AsksNothing(Shown.Frame()));
	// The next one means what it finds there.
	const FBattleBoard::FWish Wish = Shown.Tap(Place);
	REQUIRE(Wish.Touch.has_value());
	CHECK(Wish.Touch->Kind == FBattleTouch::EKind::Presses);

	// One that has come and gone within a frame is no other.
	Flick();
	Shown.Show(0.1);
	Shown.Fingers.Touch(EPanelTouch::Down, 1, Place.MiddleX(), Place.MiddleY());
	Shown.Fingers.Touch(EPanelTouch::Lifted, 1, Place.MiddleX(), Place.MiddleY());
	CHECK(AsksNothing(Shown.Frame()));

	// But an attack's own buttons do not run away: they are pressed all the while.
	Flick();
	CheckAsks(Shown.Tap(259.0f, 234.0f), FBattleTouch::Press(Fierce));
}

TEST_CASE("While its last blow falls the attack mode rests: only who is struck stays lit, and no finger changes that", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FShownBoard Shown(*Disc);
	const FBattlePanelFigures Attack = Attacking(Fight(2), 3);
	Shown.Show(Attack);
	const int32 Struck = Shown.BrightestIn(TargetPlace(0));
	const int32 Other = Shown.BrightestIn(TargetPlace(1));
	const int32 Press = Shown.BrightestIn(BattleLayout::Press(Weak));
	// Held, both would be lit.
	const std::size_t Drawn = Shown.List.Primitives.size();
	Shown.Fingers.Touch(EPanelTouch::Down, 1, TargetPlace(1).MiddleX(), TargetPlace(1).MiddleY());
	Shown.Show(0.1);
	CHECK(Shown.Fingers.IsTouched());
	CHECK(Shown.BrightestIn(TargetPlace(1)) >= Other);
	Shown.Fingers.Touch(EPanelTouch::Cancelled, 1, 0.0f, 0.0f);
	Shown.Show(0.1);
	CHECK(Shown.List.Primitives.size() == Drawn);

	Shown.Figures = Striking(Attack);
	Shown.Show(1.0);
	REQUIRE(Shown.Board.Shown() == EBattleView::Attack);
	CHECK(Shown.BrightestIn(TargetPlace(0)) >= Struck);
	CHECK(Shown.BrightestIn(TargetPlace(1)) < Other * 3 / 4);
	CHECK(Shown.BrightestIn(BattleLayout::Press(Weak)) < Press * 3 / 4);
	const std::size_t AtRest = Shown.List.Primitives.size();
	for (const FPanelRect& Place : {TargetPlace(1), BattleLayout::Press(Weak), BattleLayout::Back})
	{
		Shown.Fingers.Touch(EPanelTouch::Down, 1, Place.MiddleX(), Place.MiddleY());
		Shown.Show(0.2);
		CHECK(Shown.List.Primitives.size() == AtRest);
		Shown.Fingers.Touch(EPanelTouch::Cancelled, 1, 0.0f, 0.0f);
	}
}

TEST_CASE("The page's light does not flicker as a battle's last turn ends", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FShownBoard Shown(*Disc);
	const FBattlePanelFigures Attack = Attacking(Fight(2), 3);
	Shown.Show(Attack);
	Shown.Figures = Striking(Attack);
	Shown.Show(2.0);
	const int32 Light = Shown.BrightestIn(BattleLayout::AttackSide);
	// The turn is over a frame or two before the rules have it that the battle is.
	Shown.Figures.Blows = {};
	Shown.Figures.Members[0].bActs = false;
	for (int32 Frame = 0; Frame < 2; ++Frame)
	{
		Shown.Frame();
		CHECK(Shown.BrightestIn(BattleLayout::AttackSide) == Light);
	}
	Shown.Figures.Phase = EBattlePhase::Ended;
	for (int32 Frame = 0; Frame < 30; ++Frame)
	{
		Shown.Frame();
		CHECK(Shown.BrightestIn(BattleLayout::AttackSide) == Light);
	}
	CHECK(Shown.Board.Shown() == EBattleView::Attack);
	// Where the battle goes on the view goes, as nothing follows.
	Shown.Figures.Phase = EBattlePhase::Fought;
	Shown.Show(0.5);
	CHECK(Shown.Board.Shown() == EBattleView::Calm);
}

TEST_CASE("Who pays for an Ether with their EP sees them, in a gear as well", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FShownBoard Shown(*Disc);
	// Below the HP, beside the picture.
	const FPanelRect Panel = BattleLayout::Member(0);
	const FPanelRect Place{Panel.X + 40.0f, Panel.Y + 33.0f, Panel.Width - 41.0f, 12.0f};
	const auto Written = [&](FBattlePanelFigures Figures, int32 Ep, int32 Fuel) {
		for (FBattlePanelMember& Member : Figures.Members)
		{
			Member = InGear(std::move(Member));
		}
		Figures.Members[0].Ep = Ep;
		Figures.Members[0].Fuel = Fuel;
		Shown.Show(std::move(Figures));
		std::vector<float> Of = Shown.WrittenIn(Place);
		REQUIRE_FALSE(Of.empty());
		return Of;
	};
	const auto TellsEp = [&](const FBattlePanelFigures& Figures) {
		const bool bEp = Written(Figures, 40, 2000) != Written(Figures, 41, 2000);
		const bool bFuel = Written(Figures, 40, 2000) != Written(Figures, 40, 3000);
		CHECK(bEp != bFuel);
		return bEp;
	};
	CHECK(TellsEp(Listing(EBattleAsk::EtherList, 4)));
	CHECK(TellsEp(Choosing(false, false)));
	CHECK_FALSE(TellsEp(Listing(EBattleAsk::ItemList, 4)));
	CHECK_FALSE(TellsEp(Ring(true)));
	CHECK_FALSE(TellsEp(Fight(3, true)));
}

TEST_CASE("The battle page stays through the moments between two choices, and goes calm when nothing follows", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FShownBoard Shown(*Disc);
	Shown.Show(Ring());
	Shown.bNews = false;

	// A command taken: a window opens on the console's own screen, and nothing is asked meanwhile.
	FBattlePanelFigures Between = Asked(Fight(), EBattleAsk::Nothing);
	Shown.Figures = Between;
	Shown.Show(0.25);
	CHECK(Shown.Board.Shown() == EBattleView::Ring);
	CHECK(Shown.BrightestIn(BattleLayout::Area) >= 128);
	Shown.Figures = Listing(EBattleAsk::ItemList, 6);
	Shown.Show(0.1);
	CHECK(Shown.Board.Shown() == EBattleView::List);
	CHECK(Shown.bNews);

	// The blows of a turn: the attack mode with what was pressed stays for as long as its member acts.
	FBattlePanelFigures Attack = Attacking(Fight(4));
	Shown.Show(Attack);
	Between.Blows = {true, 1, 7, {Fierce, Fierce}};
	Shown.Figures = Between;
	Shown.Show(5.0);
	CHECK(Shown.Board.Shown() == EBattleView::Attack);
	CHECK(AsksNothing(Shown.Tap(BattleLayout::Member(0))));
	Shown.Figures.Members[0].bActs = false;
	Shown.Show(0.5);
	CHECK(Shown.Board.Shown() == EBattleView::Calm);

	// Anything else goes when nothing follows.
	Shown.Show(Ring());
	Shown.Figures = Asked(Fight(), EBattleAsk::Nothing);
	Shown.Show(1.0);
	CHECK(Shown.Board.Shown() == EBattleView::Calm);

	// Another member's ring is another view: a finger that meant the first one's does not press it.
	Shown.Show(Ring());
	FBattlePanelFigures Next = Ring();
	Next.Actor = 1;
	Shown.Figures = Next;
	CHECK(AsksNothing(Shown.Tap(BattleLayout::Command(EBattleRingCommand::Attack))));

	// Decided, by an escape as here, and then over: what was shown last stays while the page fades.
	Shown.Figures = Next;
	Shown.Show(1.0);
	Shown.Figures.Ask = EBattleAsk::Nothing;
	for (const EBattlePhase Phase : {EBattlePhase::Ended, EBattlePhase::Over})
	{
		Shown.Figures.Phase = Phase;
		Shown.Show(1.0);
		CHECK(Shown.Board.Shown() == EBattleView::Ring);
	}
	Shown.Figures.bValid = false;
	Shown.Frame();
	CHECK_FALSE(Shown.List.Primitives.empty());
	Shown.Show(0.5);
	CHECK(Shown.List.Primitives.empty());
}

TEST_CASE("A story's scene in a battle has nothing of the battle's instruments on the page", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FShownBoard Shown(*Disc);
	FBattlePanelFigures Scene = Asked(Fight(3), EBattleAsk::Nothing, -1);
	Scene.bScene = true;
	Shown.Show(Scene);
	CHECK(Shown.Board.Shown() == EBattleView::Scene);
	CHECK(AsksNothing(Shown.Tap(BattleLayout::Area)));
	CHECK(AsksNothing(Shown.Tap(BattleLayout::Member(0))));
	// Neither the members nor the enemies change anything of what is drawn.
	const std::size_t Quiet = Shown.List.Primitives.size();
	FBattlePanelFigures Changed = Scene;
	for (FBattlePanelMember& Member : Changed.Members)
	{
		Member.Hp = 1;
		Member.Name = LongName;
		Member.Statuses = AllStatuses();
	}
	for (FBattlePanelEnemy& Enemy : Changed.Enemies)
	{
		Enemy.Name = LongName;
		Enemy.Statuses = AllStatuses();
	}
	Shown.Show(Changed);
	CHECK(Shown.List.Primitives.size() == Quiet);

	// A message that waits brings only its mark: the page is the same view all through, and the mark goes with the message.
	Shown.bNews = false;
	Shown.Figures = Scene;
	Shown.Figures.Ask = EBattleAsk::PressOn;
	Shown.Show(0.5);
	CHECK(Shown.bNews);
	CHECK(Shown.Board.Shown() == EBattleView::Scene);
	CHECK(Shown.List.Primitives.size() > Quiet);
	CHECK(Shown.Tap(BattleLayout::Area).bConfirms);
	Shown.Figures.Ask = EBattleAsk::Nothing;
	Shown.Show(0.5);
	CHECK(AsksNothing(Shown.Tap(BattleLayout::Area)));
	CHECK(Shown.List.Primitives.size() == Quiet);

	// Some battles are a scene only. As one goes the pad is the player's again, but there is nobody to be led any more.
	FBattlePanelFigures Leaving = Scene;
	Leaving.Phase = EBattlePhase::Ended;
	Leaving.bScene = false;
	Shown.Figures = Leaving;
	Shown.Show(0.2);
	CHECK(Shown.List.Primitives.size() == Quiet);
	Shown.Show(Scene);

	// The fight begins: now everybody is there, and stays there through a scene at its end.
	Shown.Show(Fight(3));
	CHECK(Shown.Board.Shown() == EBattleView::Calm);
	const std::size_t Fought = Shown.List.Primitives.size();
	CHECK(Fought > Quiet);
	Scene.Phase = EBattlePhase::Ended;
	Shown.Show(Scene);
	CHECK(Shown.List.Primitives.size() > Quiet);
}

TEST_CASE("A battle that follows on another begins with nothing of that one on the page", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FShownBoard Shown(*Disc);
	FBattlePanelFigures Scene = Asked(Fight(3), EBattleAsk::Nothing, -1);
	Scene.Phase = EBattlePhase::Before;
	Scene.bScene = true;
	Shown.Show(Scene);
	const std::size_t Alone = Shown.List.Primitives.size();
	const auto Leave = [&Shown]
	{
		Shown.Figures.bValid = false;
		Shown.Show(1.0);
		CHECK(Shown.List.Primitives.empty());
	};
	Leave();
	Shown.Show(Fight(3));
	CHECK(Shown.List.Primitives.size() > Alone);
	const int32 Newcomer = Shown.Board.Newcomer().Number;
	Leave();
	// The members' instruments belonged to the fight that is over.
	Shown.Show(Scene);
	CHECK(Shown.Board.Shown() == EBattleView::Scene);
	CHECK(Shown.List.Primitives.size() == Alone);
	CHECK(Shown.Board.Newcomer().Number == Newcomer);
	// And they are there as this one's fight begins.
	Shown.Show(Fight(3));
	CHECK(Shown.List.Primitives.size() > Alone);
}

TEST_CASE("The battle page says when something comes up that a tap too many could spend a turn in", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FShownBoard Shown(*Disc);
	Shown.Show(Ring());
	const int32 AtFirst = Shown.Board.Newcomer().Number;
	const auto Newcomers = [&] { return Shown.Board.Newcomer().Number - AtFirst; };
	// One member's turn after the other's, each with a tap on Guard: every tap is meant.
	Shown.Show(Fight());
	Shown.Show(Ring());
	CHECK(Newcomers() == 0);
	// Back from a list, and from the attack mode: a tap too many on the button back is none for the ring.
	Shown.Show(Listing(EBattleAsk::ItemList, 6));
	CHECK(Newcomers() == 0);
	Shown.Show(Ring());
	CHECK(Newcomers() == 1);
	const double GoingBack = Shown.Board.Newcomer().Gap;
	Shown.Show(Attacking(Fight(2)));
	Shown.Show(Fight());
	Shown.Show(Ring());
	CHECK(Newcomers() == 2);
	// What is left of a turn's presses comes as quickly as they did: a slower one is meant, unlike one more step back.
	const double Pressing = Shown.Board.Newcomer().Gap;
	CHECK(Pressing > 0.5);
	CHECK(Pressing < 0.85);
	CHECK(GoingBack > 1.0);
	FBattlePanelFigures Pressed = Attacking(Fight(2));
	Shown.Show(Pressed);
	Shown.Show(Ring());
	CHECK(Shown.Board.Newcomer().Gap == GoingBack);
	Pressed.Attack.Made = {EBattlePress::Weak};
	Shown.Show(Pressed);
	Shown.Show(Ring());
	CHECK(Shown.Board.Newcomer().Gap == Pressing);
	CHECK(Newcomers() == 4);
	// Whoever is chosen for a row can be so as quickly as anybody likes: by the same button that took the row, too.
	Shown.Show(Listing(EBattleAsk::ItemList, 6));
	Shown.Show(Choosing(false, false));
	CHECK(Newcomers() == 4);
}

TEST_CASE("The Deathblows to learn are listed when the player wants them, darker than the others and nothing to touch", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FShownBoard Shown(*Disc);
	// Within their windows, whose light is the same for all.
	const FPanelRect First = DeathblowPlace(0).Inset(4.0f);
	const FPanelRect Second = DeathblowPlace(1).Inset(4.0f);
	// Below the targets, whose pointer runs.
	const FPanelRect Below{BattleLayout::AttackSide.X, First.Y, BattleLayout::AttackSide.Width, BattleLayout::AttackSide.Bottom() - First.Y};
	FBattlePanelFigures Figures = Attacking(Fight(2));
	Figures.Attack.Deathblows = {DeathblowOf({Weak, Fierce})};
	Shown.Show(Figures);
	const std::size_t Without = Shown.List.Primitives.size();
	Figures.Attack.Teachable = {DeathblowOf({Strong, Fierce}), DeathblowOf({Weak, Weak, Fierce})};
	Shown.Show(Figures);
	CHECK(Shown.List.Primitives.size() == Without);
	CHECK(Shown.WrittenIn(Second).empty());

	Shown.Board.SetGuides(true);
	Shown.Show(0.5);
	CHECK(Shown.List.Primitives.size() > Without);
	const auto DarkIn = [&Shown](const FPanelRect& Rect)
	{
		return std::ranges::count_if(Shown.List.Primitives, [&Rect](const FDrawPrimitive& Primitive)
			{ return Primitive.Texture && Rect.Contains(Primitive.Corners[0].X, Primitive.Corners[0].Y) && Primitive.Corners[0].Color.R < 100; });
	};
	CHECK(DarkIn(Second) > 0);
	CHECK(DarkIn(First) == 0);
	CHECK(AsksNothing(Shown.Tap(DeathblowPlace(1))));
	CheckAsks(Shown.Tap(DeathblowPlace(0)), FBattleTouch::Presses(std::array{Weak, Fierce}));

	// Another battle does not forget what the player has chosen.
	Shown.Show(FBattlePanelFigures{});
	Shown.Show(Figures);
	CHECK_FALSE(Shown.WrittenIn(Second).empty());

	// Switched in the middle of a turn, where there are no others: they have their place at once, and it is gone with them.
	Figures.Attack.Deathblows.clear();
	Shown.Board.Forget();
	Shown.Show(Figures);
	const std::vector<float> Guided = Shown.WrittenIn(Below);
	CHECK_FALSE(Shown.WrittenIn(First).empty());
	Shown.Board.SetGuides(false);
	Shown.Show(0.5);
	const std::vector<float> Plain = Shown.WrittenIn(Below);
	CHECK(Plain != Guided);
	Shown.Board.Forget();
	Figures.Attack.Teachable.clear();
	Shown.Show(Figures);
	CHECK(Shown.WrittenIn(Below) == Plain);
	Figures.Attack.Teachable = {DeathblowOf({Strong, Fierce}), DeathblowOf({Weak, Weak, Fierce})};
	Shown.Show(Figures);
	Shown.Board.SetGuides(true);
	Shown.Show(0.5);
	CHECK(Shown.WrittenIn(Below) == Guided);
}

TEST_CASE("The battle page tells of the enemies only what the player wants to know", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FShownBoard Shown(*Disc);
	// What is drawn of the enemies is the same whatever they have, but for their names.
	const auto DrawnWith = [&](const FBattlePanelFigures& Figures, bool bTells)
	{
		Shown.bTells = bTells;
		Shown.Show(Figures);
		return Shown.List.Primitives.size();
	};
	const auto Changed = [](FBattlePanelFigures Figures)
	{
		for (FBattlePanelEnemy& Enemy : Figures.Enemies)
		{
			Enemy.Hp = 1;
			Enemy.MaxHp = 65535;
			Enemy.Weaknesses = 0x3F;
			Enemy.Statuses = AllStatuses();
			Enemy.Drops = {{"Thing", 50}};
		}
		return Figures;
	};
	for (const FBattlePanelFigures& Figures : {Fight(2), Attacking(Fight(2)), Choosing(false, false, 2)})
	{
		Shown.Board.Forget();
		CHECK(DrawnWith(Figures, false) == DrawnWith(Changed(Figures), false));
		CHECK(DrawnWith(Figures, true) != DrawnWith(Changed(Figures), true));
		CHECK(DrawnWith(Figures, true) > DrawnWith(Figures, false));
	}
}

TEST_CASE("Enemies' names side by side have one size, and one there is no room for keeps its number", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FPictures Pictures(*Disc);
	REQUIRE_FALSE(Pictures.Run->PowerOn());
	FDrawList List;
	FPanelCanvas Canvas(Pictures.Art, List, 0.0);
	std::vector<FBattlePanelEnemy> Enemies{EnemyOf(3), EnemyOf(4), EnemyOf(5)};
	Enemies[1].Name = "Enemy of more letters";
	const float Longest = Canvas.TextWidth(BattleParts::NameOf(Enemies[1].Name, Enemies[1].Twin));
	CHECK(BattleParts::NameScale(Canvas, Enemies, Longest * 1.25f + 1.0f, 1.25f) == 1.25f);
	CHECK(BattleParts::NameScale(Canvas, Enemies, Longest * 1.25f + 1.0f) == 1.0f);
	CHECK(BattleParts::NameScale(Canvas, Enemies, Longest, 1.25f) == 1.0f);
	CHECK(BattleParts::NameScale(Canvas, Enemies, Longest - 1.0f, 1.25f) == 0.75f);

	const FPanelRect Room{10.0f, 10.0f, 50.0f, 20.0f};
	Canvas.Text(0.0f, 0.0f, "2", PanelInk::Plain, EPanelAlign::Left, 0.75f);
	REQUIRE_FALSE(List.Primitives.empty());
	const FDrawPrimitive Two = List.Primitives.back();
	List.Primitives.clear();
	BattleParts::NameWithin(Canvas, Room, Enemies[1].Name, Enemies[1].Twin, PanelInk::Plain, EPanelAlign::Left, 0.75f);
	REQUIRE_FALSE(List.Primitives.empty());
	const FDrawPrimitive& Last = List.Primitives.back();
	CHECK(Last.Corners[0].U == Two.Corners[0].U);
	CHECK(Last.Corners[0].V == Two.Corners[0].V);
	CHECK(Last.Corners[1].X <= Room.Right() + 1.0f);
	CHECK(Canvas.TextWidth(Canvas.Shortened(Enemies[1].Name, 40.0f), 1.0f) <= 40.0f);
	CHECK(Canvas.Shortened(Enemies[1].Name, 40.0f).ends_with(".."));
	CHECK(Canvas.Shortened(Enemies[1].Name, Longest) == Enemies[1].Name);

	// Where there is height for it, a name goes on in a second line instead, with all of its letters and the number at its end.
	const auto Written = [&](const FPanelRect& Rect)
	{
		List.Primitives.clear();
		BattleParts::NameWithin(Canvas, Rect, "Longer Enemy", 2, PanelInk::Plain, EPanelAlign::Middle, 0.75f);
		return List.Primitives;
	};
	const float Whole = Canvas.TextWidth(BattleParts::NameOf("Longer Enemy", 2), 0.75f);
	const std::vector<FDrawPrimitive> OneLine = Written({10.0f, 10.0f, Whole + 1.0f, 20.0f});
	const std::vector<FDrawPrimitive> TwoLines = Written({10.0f, 10.0f, Whole - 4.0f, 20.0f});
	CHECK(TwoLines.size() == OneLine.size());
	REQUIRE_FALSE(TwoLines.empty());
	CHECK(TwoLines.back().Corners[0].Y >= TwoLines.front().Corners[0].Y + 9.0f);
	CHECK(OneLine.back().Corners[0].Y < OneLine.front().Corners[0].Y + 9.0f);
	for (const FDrawPrimitive& Letter : TwoLines)
	{
		CHECK(Letter.Corners[0].X >= 9.0f);
		CHECK(Letter.Corners[1].X <= 10.0f + Whole - 4.0f + 1.0f);
	}
}
