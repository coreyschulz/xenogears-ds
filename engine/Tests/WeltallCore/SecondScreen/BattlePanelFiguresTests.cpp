#include "Battle/BattleDeathblowList.h"
#include "Battle/BattlePanelFigures.h"
#include "Battle/BattlePendingTouch.h"
#include "Battle/BattleRuntime.h"
#include "Battle/Show/BattlePresentation.h"
#include "Field/EventContext.h"
#include "Foundation/LittleEndian.h"
#include "Game/BattleGameFiles.h"
#include "Game/BattleGameProgram.h"
#include "Game/CharacterLooks.h"
#include "Game/DeathblowListScreen.h"
#include "Game/FieldProgram.h"
#include "Game/GameStaging.h"
#include "Game/GameStateLayout.h"
#include "Game/IdsPictures.h"
#include "Menu/OptionsText.h"
#include "Support/BattleReadyParty.h"
#include "Support/GameDiscs.h"
#include "Support/GameLoopSession.h"
#include "Support/PlayedRun.h"
#include "Text/MesText.h"
#include "Text/MessageTable.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace Weltall;

// Whole battles with the real show, watched and fought through the panel's figures and touches alone, the rules' own memory
// held beside what the figures say.

namespace
{
	constexpr auto Weak = EBattlePress::Weak;
	constexpr auto Strong = EBattlePress::Strong;
	constexpr auto Fierce = EBattlePress::Fierce;

	constexpr uint8 Nobody = 0xFF;
	constexpr std::array<uint8, 3> Trio{0, 1, 2};
	constexpr std::array<uint8, 3> OneAlone{0, Nobody, Nobody};

	/** The bits of a status word of somebody who has fallen. */
	constexpr uint16 Fallen = 0xC000;

	/** The kernel's tables of names. */
	constexpr int32 AbilityNames = 20;
	constexpr int32 ItemNames = 22;
	constexpr int32 GearAttackNames = 28;
	constexpr int32 GearAbilityNames = 48;
	constexpr int32 SpecialNames = 52;
	/** The commands of a member's lists (FBattleContext::PartyCommandIndex, GearCommandIndex). */
	constexpr int32 FirstAbility = 22;
	constexpr int32 FirstGearAbility = 21;
	constexpr int32 FirstSpecial = 37;

	/** One figure that a hit or a cure changes: what the rules have, and what the first screen has shown of it. */
	struct FWatchedFigure
	{
		/** What the rules made of it, and how many numbers have to have popped up over the combatants before it is seen. */
		struct FChange
		{
			int32 Value = 0;
			uint32 Numbers = 0;
		};

		int32 Live = 0;
		int32 Shown = 0;
		/** The changes that are not shown yet, the oldest first. */
		std::vector<FChange> Changes;
		/** The frames since something of it was shown last. */
		int32 Behind = 0;
		bool bRead = false;
	};

	/** A battle of the whole game's, from a field map, and the panel's reader at it. Every frame is checked against the rules' memory. */
	class FWatchedBattle
	{
	public:
		FWatchedBattle(const FIso9660& Disc, uint16 Map, uint8 Formation, const std::array<uint8, 3>& Party, bool bInGears, const std::function<void(FGameSession&)>& Stage = {})
			: Game(Testing::FGameLoopSession::Start(Disc))
		{
			FGameState& State = Game->Session->Game();
			Testing::StageReadyParty(State, Party);
			if (Stage)
			{
				Stage(*Game->Session);
			}
			Game->EnterField(Map);
			Game->RunUntil([&] { return Game->Loop->Field()->Runtime().Context().bFieldRunning; }, 200);
			Game->Frame();
			for (int32 Slot = 0; Slot < 3; ++Slot)
			{
				State.SetPartySlotInGear(Slot, bInGears ? 1 : 0);
			}
			REQUIRE(RequestBattle(Game->Loop.get(), Formation, 0));
			Game->RunUntil([&] { return Program() != nullptr; }, 20);
			while (Program()->Runtime().IsInTransition())
			{
				Reader.Follow(Program(), Session());
				CHECK_FALSE(Figures().bValid);
				CHECK_FALSE(Touch(FBattleTouch::Command(EBattleRingCommand::Attack)));
				Game->Frame();
			}
			Testing::StageLastingEnemies(Context());
			Reader.Follow(Program(), Session());
			REQUIRE(Figures().bValid);
		}

		const FBattleGameProgram* Program() const { return Game->Loop->Battle(); }
		/** The rules' memory, which a test also changes. */
		FBattleContext& Context() const { return const_cast<FBattleContext&>(Program()->Runtime().Context()); }
		const FBattlePanelFigures& Figures() const { return Reader.Figures(); }
		const FGameSession& Session() const { return *Game->Session; }
		bool Touch(const FBattleTouch& Touch) { return Game->Loop->TouchBattle(Touch); }

		void Frame(FPadState Held = {})
		{
			RunFrame(Held);
			Reader.Follow(Program(), Session());
			if (Figures().bValid)
			{
				Check();
			}
		}
		/** Frames that the reader sees nothing of, as while the second screen is off. */
		void Miss(int32 Frames)
		{
			for (int32 Frame = 0; Frame < Frames; ++Frame)
			{
				RunFrame({});
			}
			WatchAnew();
		}
		/** HP changed by the test, for which no number pops up. */
		void WatchAnew()
		{
			Hp = {};
			GearHp = {};
			EnemyHp = {};
			Pressed.clear();
		}
		void Tap(EPadButton Button)
		{
			Frame(FPadState{FPadState::Bit(Button)});
			Frame();
		}

		void RunUntil(const std::function<bool()>& Done, int32 Limit = 4000)
		{
			for (int32 Frames = 0; !Done(); ++Frames)
			{
				if (Frames >= Limit)
				{
					FAIL("not done after " << Limit << " frames: it asks " << static_cast<int32>(Figures().Ask) << ", phase " << static_cast<int32>(Figures().Phase));
				}
				Frame();
			}
		}
		void UntilAsked(EBattleAsk Ask)
		{
			RunUntil([&] { return Figures().Ask == Ask; });
		}
		void UntilListens(EBattleAsk Ask)
		{
			RunUntil([&] { return Figures().Ask == Ask && Figures().bListens; });
		}
		/** Given where the battle asks for it, and carried out. */
		void Choose(const FBattleTouch& Choice)
		{
			UntilAsked(Choice.Ask);
			REQUIRE(Touch(Choice));
			RunUntil([&] { return !Program()->Runtime().PendingTouch().IsWaiting(); });
			CHECK_FALSE(Figures().bTouchWaits);
		}
		/** To the next ring, whoever's it is. */
		void ToRing() { UntilListens(EBattleAsk::Ring); }
		void ToTurnsEnd()
		{
			RunUntil([&] { return !Context().Turn.bRunning; });
		}

		const FBattlePanelMember& Actor() const
		{
			REQUIRE(Figures().Actor >= 0);
			return Figures().Members[static_cast<std::size_t>(Figures().Actor)];
		}
		/** The member whose turn it is, in the rules' memory. */
		FBattleCombatant& ActorsRecord() const { return Context().Combatants[Context().Party.Actor]; }

		/** Codes of the disc's as the figures write them. */
		std::string TextOf(std::span<const uint8> Codes) const
		{
			std::string Text = MesTextOfCodes(Codes, FMesCharacters::Of(Session().Text().Font.Encoding()));
			Text.erase(Text.find_last_not_of(' ') + 1);
			return Text;
		}
		std::string NameIn(int32 Table, int32 Number) const { return TextOf(Session().Text().NameTables.String(Table, Number)); }
		std::string MessageOf(int32 Number) const
		{
			const TResult<FMessageTable> Table = FMessageTable::Parse(Session().BattleFiles().HudResources.Messages);
			REQUIRE(Table);
			return TextOf(Table->String(Number));
		}

		/** The longest that a member's figure and an enemy's stayed behind the rules'. */
		int32 MemberBehind = 0;
		int32 EnemyBehind = 0;

	private:
		void RunFrame(FPadState Held)
		{
			const auto Error = Game->Frame(Held);
			INFO("frame " << Game->Frames << ": " << (Error ? Error->Message : std::string()));
			REQUIRE_FALSE(Error);
		}

		uint32 Numbers() const { return Program()->Presentation().Show.Numbers.Made; }

		/** The figure keeps to what was shown: it takes a change of the rules' only once a number has popped up for it and for each before it. */
		void Watch(FWatchedFigure& Figure, int32 Live, int32 Shown, int32& LongestBehind)
		{
			if (!Figure.bRead || (Live == Shown && Live == Figure.Live && Shown == Figure.Shown))
			{
				// What was there before the watch began may be seen at any time.
				Figure = {Live, Shown, {{Live, Numbers()}}, 0, true};
				return;
			}
			if (Live != Figure.Live)
			{
				Figure.Changes.push_back({Live, std::max(Numbers(), Figure.Changes.empty() ? 0u : Figure.Changes.back().Numbers) + 1});
				Figure.Live = Live;
			}
			if (Shown != Figure.Shown)
			{
				const auto Change = std::ranges::find(Figure.Changes, Shown, &FWatchedFigure::FChange::Value);
				REQUIRE(Change != Figure.Changes.end());
				CHECK(Numbers() >= Change->Numbers);
				Figure.Changes.erase(Figure.Changes.begin(), Change + 1);
				Figure.Shown = Shown;
				Figure.Behind = 0;
				return;
			}
			++Figure.Behind;
			LongestBehind = std::max(LongestBehind, Figure.Behind);
		}

		void Check()
		{
			const FBattleContext& Rules = Context();
			const FBattleRuntime& Runtime = Program()->Runtime();
			CHECK(Figures().Ask == BattleAskOf(Rules));
			CHECK(Figures().bListens == BattleListens(Rules));
			// A story's scene in a battle asks for the button at most.
			CHECK(Figures().bScene == (Rules.bEventBattle && Rules.Party.InputMode == BattleInputModes::Messages));
			CHECK((!Figures().bScene || Figures().Ask == EBattleAsk::Nothing || Figures().Ask == EBattleAsk::PressOn));
			const bool bAtRest = !Rules.Turn.bRunning && !Runtime.HasEnded();
			for (std::size_t Slot = 0; Slot < Figures().Members.size() && !Runtime.HasEnded(); ++Slot)
			{
				if (Figures().Members[Slot].bThere)
				{
					CheckMember(Figures().Members[Slot], Rules, Slot, bAtRest);
				}
			}
			std::set<std::size_t> Seen;
			for (const FBattlePanelEnemy& Enemy : Figures().Enemies)
			{
				INFO("enemy " << static_cast<int32>(Enemy.Slot));
				REQUIRE(Enemy.Slot >= FBattleContext::PartySlotCount);
				REQUIRE(Enemy.Slot < FBattleContext::SlotCount);
				CHECK(Seen.insert(Enemy.Slot).second);
				// Who goes in the middle of a turn is seen until all of it has been shown.
				CHECK((!bAtRest || IsOnStage(Enemy.Slot)));
				CHECK(Enemy.bActs == (Rules.Turn.bRunning && Rules.TurnActor == Enemy.Slot));
				Watch(EnemyHp[Enemy.Slot - FBattleContext::PartySlotCount], RulesHp(Enemy.Slot), Enemy.Hp, EnemyBehind);
			}
			for (std::size_t Slot = FBattleContext::PartySlotCount; Slot < FBattleContext::SlotCount; ++Slot)
			{
				const FBattleCombatant& Enemy = Rules.Combatants[Slot];
				const bool bStands = ((Rules.Slots[Slot].InGear != 0 ? Enemy.GearPart.Status : Enemy.Status) & Fallen) == 0;
				if (bAtRest)
				{
					CHECK(Seen.contains(Slot) == (IsOnStage(Slot) && bStands));
				}
				if (!Seen.contains(Slot))
				{
					EnemyHp[Slot - FBattleContext::PartySlotCount].bRead = false;
				}
			}
			CheckPresses();
			CheckContents();
		}

		/** What was pressed in a turn stays so to its end, whoever answers it: presses are only added. */
		void CheckPresses()
		{
			const FBattlePanelBlows& Blows = Figures().Blows;
			CHECK((Blows.bThere || Blows.Made.empty()));
			if (!Blows.bThere)
			{
				Pressed.clear();
				return;
			}
			REQUIRE(Blows.Made.size() >= Pressed.size());
			CHECK(std::equal(Pressed.begin(), Pressed.end(), Blows.Made.begin()));
			Pressed = Blows.Made;
		}

		void CheckMember(const FBattlePanelMember& Member, const FBattleContext& Rules, std::size_t Slot, bool bAtRest)
		{
			const FBattleCombatant& Combatant = Rules.Combatants[Slot];
			Watch(Hp[Slot], Combatant.Hp, Member.Hp, MemberBehind);
			// Without a gear the rules' figures of one are another's.
			CHECK(Member.HasGear() == (Combatant.Gear != FBattlePanelMember::NoGear));
			// She who fights as a giant is told of as one before she has grown, which the rules see to as she does.
			constexpr uint8 Giant = 7;
			const bool bGiantToBe = Combatant.Character == Giant && Rules.ApRecords[Slot].InGear == 0;
			const int32 RulesGearHp = bGiantToBe ? std::min(Combatant.Hp * 50, 99999) : static_cast<int32>(Combatant.GearPart.Hp);
			Watch(GearHp[Slot], Member.HasGear() ? RulesGearHp : 0, Member.GearHp, MemberBehind);
			CHECK(Member.Gauge >= 0.0f);
			CHECK(Member.Gauge <= 1.0f);
			// Whose turn it is glows as on the first screen: without a break while an enemy answers it, and no longer than there.
			const std::size_t Whose = Rules.TurnActor < FBattleContext::PartySlotCount ? Rules.TurnActor : Rules.ReactionTurnActor;
			CHECK(Member.bActs == (Rules.Turn.bRunning && Rules.Turn.bActorGlow && Whose == Slot));
			// The wait of whoever has chosen begins anew as their menus close, on the first screen too.
			const float Full = static_cast<float>(static_cast<int16>(Rules.FullWaits[Slot]));
			if (Rules.Party.Depth == 0 && Full > 0.0f && Member.Gauge > 0.0f)
			{
				CHECK(Member.Gauge == Catch::Approx(1.0f - std::max(static_cast<float>(static_cast<int16>(Rules.Waits[Slot])) / Full, 0.0f)));
			}
			if (bAtRest)
			{
				CHECK(Member.Hp == Combatant.Hp);
				CHECK(Member.Ep == Combatant.Ep);
				CHECK(Member.Fuel == (Member.HasGear() ? Combatant.GearPart.Fuel : 0));
				CHECK(Member.bDown == ((Combatant.Status & Fallen) != 0 || (Member.bInGear && (Combatant.GearPart.Status & Fallen) != 0)));
				CHECK(Member.bDefending == ((Combatant.BattleFlags & BattleFlags::Defending) != 0));
			}
		}

		bool IsOnStage(std::size_t Slot) const
		{
			// Some have no HP at all, and are there for an event's sake.
			const FBattleCombatant& Combatant = Context().Combatants[Slot];
			const bool bAnyHp = Context().Slots[Slot].InGear != 0 ? Combatant.GearPart.MaxHp != 0 : Combatant.MaxHp != 0;
			return bAnyHp && Context().InBattle[Slot] && Context().Slots[Slot].Presence == 0 && !Context().Escaped[Slot - FBattleContext::PartySlotCount];
		}

		int32 RulesHp(std::size_t Slot) const
		{
			const FBattleCombatant& Combatant = Context().Combatants[Slot];
			return Context().Slots[Slot].InGear != 0 ? static_cast<int32>(Combatant.GearPart.Hp) : Combatant.Hp;
		}

		/** What the battle does not ask for is empty, and what it asks for is not. */
		void CheckContents() const
		{
			using enum EBattleAsk;
			const FBattlePanelFigures& Now = Figures();
			CHECK((Now.Actor >= 0) == (Now.Ask != Nothing && Now.Ask != PressOn));
			CHECK(Now.Commands.size() == (Now.Ask == Ring ? 7u : 0u));
			CHECK(Now.Targets.empty() == (Now.Ask != Attack && Now.Ask != Target));
			const bool bList = Now.Ask == EtherList || Now.Ask == ItemList || Now.Ask == Specials || Now.Ask == Combo;
			CHECK((Now.List != Nothing) == (bList || Now.Ask == Target));
			CHECK((!bList || Now.List == Now.Ask));
			CHECK(Now.Rows.empty() == (Now.List == Nothing));
			CHECK((Now.List == Combo || Now.Combo.Queue.empty()));
			CHECK((Now.Ask == Attack || (Now.Attack.Made.empty() && Now.Attack.Deathblows.empty() && Now.Attack.ApAtStart == 0)));
		}

		std::unique_ptr<Testing::FGameLoopSession> Game;
		FBattlePanelReader Reader;
		std::array<FWatchedFigure, FBattleContext::PartySlotCount> Hp;
		std::array<FWatchedFigure, FBattleContext::PartySlotCount> GearHp;
		std::array<FWatchedFigure, FBattleContext::EnemySlotCount> EnemyHp;
		/** The presses of the turn's attack mode at the last frame. */
		std::vector<EBattlePress> Pressed;
	};

	const FBattlePanelCommand& CommandOf(const FBattlePanelFigures& Figures, EBattleRingCommand Which)
	{
		const auto Found = std::find_if(Figures.Commands.begin(), Figures.Commands.end(), [&](const FBattlePanelCommand& Command) { return Command.Command == Which; });
		REQUIRE(Found != Figures.Commands.end());
		return *Found;
	}

	const FBattlePanelRow* FirstUsable(const FBattlePanelFigures& Figures)
	{
		const auto Found = std::find_if(Figures.Rows.begin(), Figures.Rows.end(), [](const FBattlePanelRow& Row) { return Row.bUsable; });
		return Found != Figures.Rows.end() ? &*Found : nullptr;
	}

	std::vector<uint8> ChosenSlots(const FBattlePanelFigures& Figures)
	{
		std::vector<uint8> Slots;
		for (const FBattlePanelTarget& Target : Figures.Targets)
		{
			if (Target.bChosen)
			{
				Slots.push_back(Target.Slot);
			}
		}
		return Slots;
	}

	/** Turns of another kind each time, as somebody would play them who sees the figures and nothing else. */
	void PlayTurn(FWatchedBattle& Battle, int32 Kind)
	{
		const FBattlePanelFigures& Figures = Battle.Figures();
		const bool bInGear = Battle.Actor().bInGear;
		const auto Guard = [&] { Battle.Choose(FBattleTouch::Command(bInGear ? EBattleRingCommand::Charge : EBattleRingCommand::Guard)); };
		const auto Attack = [&] {
			Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
			Battle.UntilAsked(EBattleAsk::Attack);
		};
		// The first row there is, for the last of those it can be for.
		const auto FromList = [&](EBattleRingCommand Which, EBattleAsk List) {
			if (!CommandOf(Figures, Which).bEnabled)
			{
				Guard();
				return;
			}
			Battle.Choose(FBattleTouch::Command(Which));
			Battle.UntilAsked(List);
			const FBattlePanelRow* const Row = FirstUsable(Figures);
			if (Row == nullptr)
			{
				Battle.Choose(FBattleTouch::Cancel(List));
				Battle.UntilAsked(EBattleAsk::Ring);
				Guard();
				return;
			}
			if (List == EBattleAsk::Combo)
			{
				const uint8 Cell = Row->Entry;
				Battle.Choose(FBattleTouch::ComboCell(Cell));
				CHECK(Figures.Combo.Queue == std::vector<uint8>{Cell});
				Battle.Choose(FBattleTouch::ComboGo());
			}
			else
			{
				Battle.Choose(FBattleTouch::Row(List, Row->Entry));
			}
			Battle.UntilAsked(EBattleAsk::Target);
			Battle.Choose(FBattleTouch::Target(Figures.Targets.back().Slot));
		};
		switch (Kind % 6)
		{
		case 0:
		{
			// The dearest Deathblow that can be done.
			Attack();
			const auto Dearest = std::find_if(Figures.Attack.Deathblows.rbegin(), Figures.Attack.Deathblows.rend(),
				[](const FBattlePanelDeathblow& Deathblow) { return Deathblow.bPossible; });
			Battle.Choose(Dearest != Figures.Attack.Deathblows.rend() ? FBattleTouch::Presses(Dearest->Left()) : FBattleTouch::Press(Weak));
			break;
		}
		case 1:
			Attack();
			Battle.Choose(FBattleTouch::AttackTarget(Figures.Targets.back().Slot));
			while (Figures.Ask == EBattleAsk::Attack && Figures.Attack.Of(Strong).bPossible)
			{
				Battle.Choose(FBattleTouch::Press(Strong));
				Battle.RunUntil([&] { return Figures.bListens || Figures.Ask != EBattleAsk::Attack; });
			}
			if (Figures.Ask == EBattleAsk::Attack)
			{
				CHECK(Figures.Attack.bCancelEndsTurn);
				Battle.Choose(FBattleTouch::Cancel(EBattleAsk::Attack));
			}
			break;
		case 2: FromList(EBattleRingCommand::Ether, EBattleAsk::EtherList); break;
		case 3: Guard(); break;
		case 4: FromList(EBattleRingCommand::Item, EBattleAsk::ItemList); break;
		case 5:
			if (bInGear)
			{
				FromList(EBattleRingCommand::Special, EBattleAsk::Specials);
			}
			else
			{
				FromList(EBattleRingCommand::Combo, EBattleAsk::Combo);
			}
			break;
		}
		Battle.ToTurnsEnd();
	}
}

TEST_CASE("An enemy who hides is in none of the figures, and those of one name are numbered", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// Four of one name and one that stays hidden.
	FWatchedBattle Battle(*Disc, 57, 0, Trio, false);
	const FBattleContext& Context = Battle.Context();
	int32 Hidden = 0;
	for (std::size_t Slot = FBattleContext::PartySlotCount; Slot < FBattleContext::SlotCount; ++Slot)
	{
		Hidden += Context.InBattle[Slot] && Context.Slots[Slot].Presence != 0 ? 1 : 0;
	}
	REQUIRE(Hidden == 1);
	const FBattlePanelFigures& Figures = Battle.Figures();
	for (int32 Turn = 0; Turn < 8; ++Turn)
	{
		Battle.ToRing();
		REQUIRE(Figures.Enemies.size() == 4);
		for (std::size_t Index = 0; Index < 4; ++Index)
		{
			const FBattlePanelEnemy& Enemy = Figures.Enemies[Index];
			CHECK(Enemy.Twin == Index + 1);
			CHECK_FALSE(Enemy.Name.empty());
			CHECK(Enemy.Name == Figures.Enemies[0].Name);
			CHECK(Figures.EnemyIn(Enemy.Slot) == &Enemy);
			CHECK(Enemy.MaxHp == 9000);
			CHECK_FALSE(Enemy.bEndless);
		}
		CHECK(Figures.EnemyIn(2) == nullptr);
		PlayTurn(Battle, Turn);
	}
}

TEST_CASE("Whoever stands behind the party, an enemy to the rules alone, is in none of the figures", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FWatchedBattle Battle(*Disc, 474, 1, Trio, false);
	const FBattleContext& Context = Battle.Context();
	int32 Behind = 0;
	for (std::size_t Slot = FBattleContext::PartySlotCount; Slot < FBattleContext::SlotCount; ++Slot)
	{
		Behind += Context.InBattle[Slot] && Context.Slots[Slot].Presence == 0 && (Context.Combatants[Slot].Traits & 0x0600) == 0x0600 ? 1 : 0;
	}
	REQUIRE(Behind == 1);
	REQUIRE_FALSE(Battle.Figures().Enemies.empty());
	for (const FBattlePanelEnemy& Enemy : Battle.Figures().Enemies)
	{
		CHECK_FALSE(Enemy.Name.empty());
	}
}

TEST_CASE("An enemy who ends their own part in the battle is among the figures until the first screen has shown it", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// It blows itself up once it is nearly beaten.
	FWatchedBattle Battle(*Disc, 406, 6, Trio, true);
	constexpr uint8 Tank = FBattleContext::PartySlotCount;
	REQUIRE(Battle.Figures().EnemyIn(Tank) != nullptr);
	FBattleCombatant& Enemy = Battle.Context().Combatants[Tank];
	Enemy.GearPart.Hp = std::min(Enemy.GearPart.Hp, 300u);
	Enemy.Hp = std::min(Enemy.Hp, uint16{300});
	Battle.WatchAnew();
	const auto HasGone = [&Battle]() { return Battle.Context().Slots[Tank].Presence != 0; };
	for (int32 Turn = 0; Turn < 24 && !HasGone(); ++Turn)
	{
		Battle.RunUntil([&] { return HasGone() || Battle.Figures().Ask == EBattleAsk::Ring; });
		if (!HasGone())
		{
			Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Charge));
			Battle.RunUntil([&] { return HasGone() || !Battle.Context().Turn.bRunning; });
		}
	}
	REQUIRE(HasGone());
	REQUIRE(Battle.Context().Turn.bRunning);
	int32 Seen = 0;
	while (Battle.Context().Turn.bRunning && !Battle.Program()->Runtime().HasEnded())
	{
		REQUIRE(Battle.Figures().EnemyIn(Tank) != nullptr);
		++Seen;
		Battle.Frame();
	}
	CHECK(Seen > 60);
}

TEST_CASE("On foot no figure runs ahead of the first screen, whatever the party and the enemies do", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FWatchedBattle Battle(*Disc, 15, 1, Trio, false);
	for (int32 Turn = 0; Turn < 18; ++Turn)
	{
		INFO("turn " << Turn);
		Battle.ToRing();
		PlayTurn(Battle, Turn);
	}
	// It was put to the test: blows of both sides were computed long before they were seen.
	CHECK(Battle.MemberBehind > 20);
	CHECK(Battle.EnemyBehind > 20);
}

TEST_CASE("In gears no figure runs ahead of the first screen, whatever the party and the enemies do", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FWatchedBattle Battle(*Disc, 414, 3, Trio, true);
	for (int32 Turn = 0; Turn < 18; ++Turn)
	{
		INFO("turn " << Turn);
		Battle.ToRing();
		CHECK(Battle.Actor().bInGear);
		PlayTurn(Battle, Turn);
	}
	CHECK(Battle.MemberBehind > 20);
	CHECK(Battle.EnemyBehind > 20);
}

TEST_CASE("What an enemy's turn did to a member is told before their own poison takes its part", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr uint16 Poisoned = 0x800;
	FWatchedBattle Battle(*Disc, 22, 1, Trio, false);
	const auto HpOf = [&Battle](std::size_t Slot) { return static_cast<int32>(Battle.Context().Combatants[Slot].Hp); };
	int32 Told = 0;
	for (int32 Turn = 0; Turn < 12 && Told < 3; ++Turn)
	{
		Battle.ToRing();
		for (std::size_t Slot = FBattleContext::PartySlotCount; Slot < FBattleContext::SlotCount; ++Slot)
		{
			Battle.Context().Combatants[Slot].Status |= Poisoned;
		}
		Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Guard));
		std::array<int32, 3> AtFirst{};
		int32 Enemy = -1;
		int32 EnemyHp = 0;
		Battle.RunUntil([&]
		{
			const FBattleContext& Rules = Battle.Context();
			const int32 Acts = Rules.Turn.bRunning && Rules.TurnActor >= FBattleContext::PartySlotCount ? Rules.TurnActor : -1;
			if (std::exchange(Enemy, Acts) != Acts)
			{
				EnemyHp = Acts >= 0 ? HpOf(static_cast<std::size_t>(Acts)) : 0;
				AtFirst = {HpOf(0), HpOf(1), HpOf(2)};
			}
			if (Acts >= 0 && HpOf(static_cast<std::size_t>(Acts)) < EnemyHp)
			{
				// The poison's part has just been computed. Its number comes up in this very frame, which is not what the watch expects.
				EnemyHp = HpOf(static_cast<std::size_t>(Acts));
				Battle.WatchAnew();
				for (std::size_t Slot = 0; Slot < AtFirst.size(); ++Slot)
				{
					INFO("turn " << Turn << ", member " << Slot);
					CHECK(Battle.Figures().Members[Slot].Hp == HpOf(Slot));
					Told += HpOf(Slot) != AtFirst[Slot] ? 1 : 0;
				}
			}
			return Battle.Figures().Ask == EBattleAsk::Ring;
		});
	}
	CHECK(Told >= 3);
}

TEST_CASE("In the attack mode an enemy's HP go down with a blow's number and do not wait for the turn's end", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const bool bInGears = GENERATE(false, true);
	INFO((bInGears ? "in gears" : "on foot"));
	FWatchedBattle Battle(*Disc, bInGears ? 414 : 22, bInGears ? 3 : 0, Trio, bInGears);
	const FBattlePanelFigures& Figures = Battle.Figures();
	Battle.ToRing();
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
	Battle.UntilListens(EBattleAsk::Attack);
	REQUIRE(Figures.ChosenTarget() != nullptr);
	const uint8 Target = Figures.ChosenTarget()->Slot;
	const auto Known = [&] {
		const FBattleCombatant& Enemy = Battle.Context().Combatants[Target];
		return bInGears ? static_cast<int32>(Enemy.GearPart.Hp) : Enemy.Hp;
	};
	const auto Shown = [&] {
		REQUIRE(Figures.EnemyIn(Target) != nullptr);
		return Figures.EnemyIn(Target)->Hp;
	};
	const int32 Before = Shown();
	REQUIRE(Before == Known());

	Battle.Choose(FBattleTouch::Press(Weak));
	Battle.RunUntil([&] { return Known() != Before; }, 60);
	REQUIRE(Known() < Before);
	CHECK(Shown() == Before);
	Battle.RunUntil([&] { return Shown() != Before; }, 400);
	const int32 After = Shown();
	CHECK(After == Known());
	CHECK(Battle.Context().Turn.bRunning);
	if (!bInGears)
	{
		// There are AP left, and whoever has seen enough can keep them.
		CHECK(Figures.Ask == EBattleAsk::Attack);
		CHECK(Figures.Attack.bCancelEndsTurn);
		Battle.Choose(FBattleTouch::Cancel(EBattleAsk::Attack));
	}
	Battle.ToTurnsEnd();
	CHECK(Shown() == After);
}

TEST_CASE("Presses made faster than their blows take an enemy's HP down one by one", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FWatchedBattle Battle(*Disc, 22, 0, Trio, false);
	const FBattlePanelFigures& Figures = Battle.Figures();
	Battle.ToRing();
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
	Battle.UntilListens(EBattleAsk::Attack);
	REQUIRE(Figures.ChosenTarget() != nullptr);
	const uint8 Target = Figures.ChosenTarget()->Slot;
	std::vector<int32> Known{Battle.Context().Combatants[Target].Hp};
	std::vector<int32> Shown = Known;
	bool bBothKnownBeforeOneSeen = false;
	const auto Note = [](std::vector<int32>& Values, int32 Value) {
		if (Value != Values.back())
		{
			Values.push_back(Value);
		}
	};

	REQUIRE(Battle.Touch(FBattleTouch::Presses(std::array{Weak, Weak})));
	Battle.RunUntil([&] {
		REQUIRE(Figures.EnemyIn(Target) != nullptr);
		Note(Known, Battle.Context().Combatants[Target].Hp);
		Note(Shown, Figures.EnemyIn(Target)->Hp);
		bBothKnownBeforeOneSeen = bBothKnownBeforeOneSeen || (Known.size() == 3 && Shown.size() == 1);
		return Shown.size() == 3;
	}, 800);
	CHECK(bBothKnownBeforeOneSeen);
	CHECK(Shown == Known);
	CHECK(Figures.Ask == EBattleAsk::Attack);
}

TEST_CASE("The figures say where a battle stands, from the end of its transition to the last page of its result", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FWatchedBattle Battle(*Disc, 15, 1, Trio, false);
	const FBattlePanelFigures& Figures = Battle.Figures();
	CHECK(Figures.Phase == EBattlePhase::Before);
	CHECK(Figures.Ask == EBattleAsk::Nothing);
	CHECK(Figures.Actor == -1);
	CHECK_FALSE(Figures.bPaused);
	Battle.ToRing();
	CHECK(Figures.Phase == EBattlePhase::Fought);

	Battle.Tap(EPadButton::Start);
	CHECK(Figures.bPaused);
	CHECK_FALSE(Battle.Touch(FBattleTouch::Command(EBattleRingCommand::Guard)));
	Battle.Tap(EPadButton::Start);
	CHECK_FALSE(Figures.bPaused);

	for (std::size_t Slot = FBattleContext::PartySlotCount; Slot < FBattleContext::SlotCount; ++Slot)
	{
		Battle.Context().Combatants[Slot].Hp = 1;
	}
	Battle.WatchAnew();
	std::vector<EBattlePhase> Phases{EBattlePhase::Fought};
	int32 Pages = 0;
	std::array<int32, 3> LastHp{};
	for (int32 Frames = 0; Battle.Program() != nullptr; ++Frames)
	{
		REQUIRE(Frames < 6000);
		REQUIRE(Figures.bValid);
		if (Figures.Phase != Phases.back())
		{
			Phases.push_back(Figures.Phase);
		}
		if (Figures.Phase == EBattlePhase::Fought && Figures.Ask == EBattleAsk::Ring && Figures.bListens)
		{
			PlayTurn(Battle, 0);
			for (std::size_t Slot = 0; Slot < LastHp.size(); ++Slot)
			{
				LastHp[Slot] = Figures.Members[Slot].Hp;
			}
		}
		else if (Figures.Ask == EBattleAsk::PressOn)
		{
			// The button's own, as the page would press it.
			CHECK(Figures.Phase == EBattlePhase::Result);
			CHECK_FALSE(Battle.Touch(FBattleTouch::Cancel(EBattleAsk::PressOn)));
			++Pages;
			Battle.Tap(EPadButton::Cross);
		}
		else
		{
			Battle.Frame();
		}
		if (Figures.bValid && Figures.Phase != EBattlePhase::Fought)
		{
			CHECK(Figures.Enemies.empty());
			CHECK(Figures.Commands.empty());
			CHECK(Figures.Members[0].Hp == LastHp[0]);
		}
	}
	CHECK(Phases == std::vector{EBattlePhase::Fought, EBattlePhase::Ended, EBattlePhase::Result});
	CHECK(Pages > 0);
	CHECK_FALSE(Figures.bValid);
	CHECK_FALSE(Battle.Touch(FBattleTouch::Command(EBattleRingCommand::Guard)));
}

TEST_CASE("Members and enemies are read with their names from the disc and the game's state", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	for (const bool bInGears : {false, true})
	{
		INFO("in gears " << bInGears);
		FWatchedBattle Battle(*Disc, bInGears ? 414 : 15, bInGears ? 3 : 1, {2, 0, Nobody}, bInGears);
		Battle.ToRing();
		const FBattlePanelFigures& Figures = Battle.Figures();
		const FGameState& State = Battle.Session().Game();
		CHECK_FALSE(Figures.Members[2].bThere);
		for (const std::size_t Slot : {0u, 1u})
		{
			const FBattlePanelMember& Member = Figures.Members[Slot];
			const FBattleCombatant& Rules = Battle.Context().Combatants[Slot];
			REQUIRE(Member.bThere);
			CHECK(Member.Character == (Slot == 0 ? 2 : 0));
			CHECK(Member.Drawn == Member.Character);
			CHECK_FALSE(Member.bId);
			CHECK_FALSE(Member.Name.empty());
			CHECK(Member.Name == Battle.TextOf(State.Name(Member.Character)));
			CHECK(Member.Level == Rules.Level);
			CHECK(Member.MaxHp == Rules.MaxHp);
			CHECK(Member.MaxEp == Rules.MaxEp);
			CHECK(Member.bInGear == bInGears);
			REQUIRE(Member.Gear == Rules.Gear);
			CHECK_FALSE(Member.GearName.empty());
			CHECK(Member.GearName == Battle.TextOf(State.Name(FGameState::CharacterCount + Member.Gear)));
			CHECK(Member.GearMaxHp == static_cast<int32>(Rules.GearPart.MaxHp));
			CHECK(Member.MaxFuel == Rules.GearPart.MaxFuel);
			CHECK(Member.Statuses.empty());
		}
		CHECK(Battle.Actor().Gauge == 1.0f);
		REQUIRE(Figures.Enemies.size() == 2);
		for (const FBattlePanelEnemy& Enemy : Figures.Enemies)
		{
			CHECK_FALSE(Enemy.Name.empty());
			CHECK(Enemy.bInGear == bInGears);
			CHECK(Enemy.Weaknesses == (Battle.Context().Combatants[Enemy.Slot].Weakness & 0x3F));
		}
		CHECK((Figures.Enemies[0].X != Figures.Enemies[1].X || Figures.Enemies[0].Z != Figures.Enemies[1].Z));
		// One whom the game never names, and one who cannot be beaten for now.
		constexpr uint16 Nameless = 0x0400;
		FBattleCombatant& First = Battle.Context().Combatants[3];
		First.Traits |= Nameless;
		First.MaxHp = 9999;
		First.GearPart.MaxHp = 99999;
		First.Weakness = 0x02 | 0x40;
		PlayTurn(Battle, 3);
		CHECK(Figures.EnemyIn(3)->Name.empty());
		CHECK(Figures.EnemyIn(3)->bEndless);
		CHECK(Figures.EnemyIn(3)->IsWeakTo(EBattleElement::Fire));
		CHECK_FALSE(Figures.EnemyIn(3)->IsWeakTo(EBattleElement::Light));
		CHECK_FALSE(Figures.EnemyIn(4)->bEndless);
	}
}

TEST_CASE("A frame of the figures keeps the memory of the one before", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FWatchedBattle Battle(*Disc, 15, 1, OneAlone, false);
	const FBattlePanelFigures& Figures = Battle.Figures();
	// Each list twice, so that what it needs has been read.
	const auto Round = [&](const std::function<void()>& See) {
		Battle.ToRing();
		See();
		Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
		Battle.UntilListens(EBattleAsk::Attack);
		See();
		Battle.Choose(FBattleTouch::Cancel(EBattleAsk::Attack));
		Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Item));
		Battle.UntilListens(EBattleAsk::ItemList);
		See();
		Battle.Choose(FBattleTouch::Cancel(EBattleAsk::ItemList));
	};
	Round([] {});
	std::vector<const void*> Before;
	std::vector<const void*> After;
	for (std::vector<const void*>* const Places : {&Before, &After})
	{
		Round([&] {
			for (int32 Frame = 0; Frame < 5; ++Frame)
			{
				Battle.Frame();
				Places->insert(Places->end(), {Figures.Enemies.data(), Figures.Enemies[0].Name.data(), Figures.Members[0].Name.data(), Figures.Members[0].GearName.data(),
												  Figures.Commands.data(), Figures.Attack.Deathblows.data(), Figures.Attack.Teachable.data(), Figures.Rows.data(), Figures.Targets.data()});
				if (!Figures.Rows.empty())
				{
					Places->push_back(Figures.Rows.back().Name.data());
				}
			}
		});
	}
	CHECK(Before == After);
}

TEST_CASE("Frames that were not followed make the reader take the battle as it stands", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FWatchedBattle Battle(*Disc, 15, 1, OneAlone, false);
	const FBattlePanelFigures& Figures = Battle.Figures();
	Battle.ToRing();
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
	Battle.UntilListens(EBattleAsk::Attack);
	const uint8 Target = Battle.Context().Party.Cursor;
	INFO("the target " << static_cast<int32>(Target) << " of " << Figures.Enemies.size());
	REQUIRE(Figures.EnemyIn(Target) != nullptr);
	const int32 Before = Figures.EnemyIn(Target)->Hp;
	Battle.Choose(FBattleTouch::Press(Strong));
	// The blow is computed and on its way.
	Battle.RunUntil([&] { return Battle.Context().Combatants[Target].Hp < Before; });
	CHECK(Figures.EnemyIn(Target)->Hp == Before);
	Battle.Miss(1);
	Battle.Frame();
	CHECK(Figures.EnemyIn(Target)->Hp == Battle.Context().Combatants[Target].Hp);
	CHECK(Figures.EnemyIn(Target)->Hp < Before);
}

namespace
{
	/** A status staged: a word of the member's record or their gear's, its bits, and what the figures make of it. */
	struct FStagedStatus
	{
		uint16 FBattleCombatant::* Own = nullptr;
		uint16 FBattleGearPart::* Gears = nullptr;
		uint16 Bits = 0;
		uint8 Which = 0;
		bool bGood = false;
		/** Its place among the counts, -1 for one that nothing counts. */
		int32 Counter = -1;
	};

	void CheckStatuses(FWatchedBattle& Battle, std::span<const FStagedStatus> Staged)
	{
		Battle.ToRing();
		FBattleCombatant& Member = Battle.ActorsRecord();
		const FBattleCombatant Well = Member;
		std::array<uint8, FBattleCombatant::DurationCount> Counts{};
		for (std::size_t Counter = 0; Counter < Counts.size(); ++Counter)
		{
			Counts[Counter] = static_cast<uint8>(Counter + 2);
		}
		for (const FStagedStatus& Status : Staged)
		{
			INFO("status " << static_cast<int32>(Status.Which) << ", bits " << Status.Bits);
			Member.Durations = Counts;
			(Status.Own != nullptr ? Member.*Status.Own : Member.GearPart.*Status.Gears) = Status.Bits;
			Battle.Frame();
			const std::vector<FBattlePanelStatus>& Shown = Battle.Actor().Statuses;
			REQUIRE(Shown.size() == 1);
			CHECK(Shown[0].Which == Status.Which);
			CHECK(Shown[0].bGood == Status.bGood);
			CHECK(Shown[0].Turns == (Status.Counter >= 0 ? Counts[static_cast<std::size_t>(Status.Counter)] : 0));
			CHECK_FALSE(Shown[0].Name.empty());
			switch (Status.Which)
			{
			case FBattlePanelStatus::EtherHitsAll: CHECK(Shown[0].Name == OptionsText::SecondScreen::EtherHitsAll); break;
			case FBattlePanelStatus::CannotAct: CHECK(Shown[0].Name == OptionsText::SecondScreen::CannotAct); break;
			default: CHECK(Shown[0].Name == Battle.MessageOf(Status.Which)); break;
			}
			Member = Well;
			Battle.Frame();
			CHECK(Battle.Actor().Statuses.empty());
		}
	}
}

TEST_CASE("Each status is told with its words from the disc, whether it helps, and the turns it has left", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	using FMember = FBattleCombatant;
	using FGear = FBattleGearPart;
	constexpr uint8 HitsAll = FBattlePanelStatus::EtherHitsAll;

	SECTION("on foot")
	{
		FWatchedBattle Battle(*Disc, 15, 1, OneAlone, false);
		constexpr std::array Staged{
			FStagedStatus{&FMember::Status, nullptr, 0x2000, 1},
			FStagedStatus{&FMember::Status, nullptr, 0x1000, 2, false, 1},
			FStagedStatus{&FMember::Status, nullptr, 0x0800, 3},
			FStagedStatus{&FMember::Status, nullptr, 0x0400, 4},
			FStagedStatus{&FMember::Status, nullptr, 0x0200, 5},
			FStagedStatus{&FMember::Status, nullptr, 0x0100, 6},
			FStagedStatus{&FMember::Status, nullptr, 0x0001, 8},
			FStagedStatus{&FMember::Status, nullptr, 0x0002, 0x31, true},
			FStagedStatus{&FMember::Mental, nullptr, 0x2000, 9},
			FStagedStatus{&FMember::Mental, nullptr, 0x1000, 10, false, 2},
			FStagedStatus{&FMember::Mental, nullptr, 0x0800, 11, false, 3},
			FStagedStatus{&FMember::Mental, nullptr, 0x0400, 12},
			FStagedStatus{&FMember::Mental, nullptr, 0x0200, 0x25},
			FStagedStatus{&FMember::Mental, nullptr, 0x0020, 7},
			FStagedStatus{&FMember::Mental, nullptr, 0x0001, 13},
			FStagedStatus{&FMember::Buffs, nullptr, 0x8000, 14, true, 4},
			FStagedStatus{&FMember::Buffs, nullptr, 0x4000, 15, true, 5},
			FStagedStatus{&FMember::Buffs, nullptr, 0x2000, 16, true, 6},
			FStagedStatus{&FMember::Buffs, nullptr, 0x1000, 17, true, 7},
			FStagedStatus{&FMember::Buffs, nullptr, 0x0800, 18, true, 8},
			FStagedStatus{&FMember::PermanentBuffs, nullptr, 0x8000, 14, true},
			FStagedStatus{&FMember::EtherBuffs, nullptr, 0x8000, 21, true, 9},
			FStagedStatus{&FMember::EtherBuffs, nullptr, 0x4000, 22, true, 10},
			FStagedStatus{&FMember::EtherBuffs, nullptr, 0x1000, 24, true, 11},
			FStagedStatus{&FMember::EtherBuffs, nullptr, 0x000A, 25, true},
			FStagedStatus{&FMember::EtherBuffs, nullptr, 0x0005, 26, true},
			FStagedStatus{&FMember::EtherBuffs, nullptr, 0x0400, HitsAll, true},
			FStagedStatus{&FMember::Elements, nullptr, 0x8000, 27, true, 12},
			FStagedStatus{&FMember::Elements, nullptr, 0x4000, 28, true, 12},
			FStagedStatus{&FMember::Elements, nullptr, 0x2000, 29, true, 12},
			FStagedStatus{&FMember::Elements, nullptr, 0x1000, 30, true, 12},
			FStagedStatus{&FMember::Elements, nullptr, 0x0400, 31, true, 13},
			FStagedStatus{&FMember::Elements, nullptr, 0x0800, 32, true, 13},
			FStagedStatus{&FMember::Elements, nullptr, 0x0100, 33, true, 13},
			FStagedStatus{&FMember::Elements, nullptr, 0x0200, 34, true, 13},
			FStagedStatus{&FMember::PermanentElements, nullptr, 0x0200, 34, true},
		};
		REQUIRE(Battle.Context().RuleOptions.bEveryBuffExpires);
		CheckStatuses(Battle, Staged);

		// Those of an enemy are told as those of a member; what ails goes before what helps.
		FBattleCombatant& Enemy = Battle.Context().Combatants[3];
		Enemy.Buffs = 0x8000;
		Enemy.Status = 0x0800;
		PlayTurn(Battle, 3);
		const std::vector<FBattlePanelStatus>& Shown = Battle.Figures().EnemyIn(3)->Statuses;
		REQUIRE(Shown.size() == 2);
		CHECK(Shown[0].Which == 3);
		CHECK_FALSE(Shown[0].bGood);
		CHECK(Shown[1].Which == 14);
		CHECK(Shown[1].bGood);
	}
	SECTION("in a gear, whose own they are but for the pilot's that reach it")
	{
		FWatchedBattle Battle(*Disc, 414, 3, OneAlone, true);
		constexpr std::array Staged{
			FStagedStatus{nullptr, &FGear::Status, 0x1000, 9},
			FStagedStatus{&FMember::Mental, nullptr, 0x2000, 9},
			FStagedStatus{&FMember::Mental, nullptr, 0x1000, 10},
			FStagedStatus{nullptr, &FGear::Status, 0x0400, 0x24},
			FStagedStatus{&FMember::Status, nullptr, 0x2000, 0x24},
			FStagedStatus{nullptr, &FGear::Status, 0x0200, 0x25, false, 1},
			FStagedStatus{nullptr, &FGear::Status, 0x0100, 0x26, false, 2},
			FStagedStatus{nullptr, &FGear::Status, 0x0080, 0x27, false, 3},
			FStagedStatus{nullptr, &FGear::Status, 0x0040, 0x28},
			FStagedStatus{nullptr, &FGear::Status, 0x0020, 0x29, false, 4},
			FStagedStatus{nullptr, &FGear::Status, 0x0010, 0x2A, false, 5},
			FStagedStatus{nullptr, &FGear::Status, 0x0004, 0x2B},
			FStagedStatus{nullptr, &FGear::Status, 0x0001, FBattlePanelStatus::CannotAct},
			FStagedStatus{&FMember::Status, nullptr, 0x0800, 3},
			FStagedStatus{nullptr, &FGear::Buffs, 0x1000, 0x2D, true, 10},
			FStagedStatus{nullptr, &FGear::Buffs, 0x0800, 0x2E, true},
			FStagedStatus{nullptr, &FGear::Buffs, 0x0400, 0x2F, true},
			FStagedStatus{nullptr, &FGear::Buffs, 0x0040, 0x15, true, 11},
			FStagedStatus{nullptr, &FGear::Buffs, 0x0020, 0x16, true, 12},
			FStagedStatus{nullptr, &FGear::Buffs, 0x000A, 0x19, true},
			FStagedStatus{nullptr, &FGear::Buffs, 0x0005, 0x1A, true},
			FStagedStatus{nullptr, &FGear::Buffs, 0x2000, HitsAll, true},
			FStagedStatus{nullptr, &FGear::Elements, 0x8000, 27, true, 7},
			FStagedStatus{nullptr, &FGear::Elements, 0x0400, 31, true, 8},
			FStagedStatus{nullptr, &FGear::PermanentElements, 0x0400, 31, true},
		};
		REQUIRE(Battle.Context().RuleOptions.bGearElementsExpire);
		CheckStatuses(Battle, Staged);

		// Those the disc has no words for are told in the language of the menus.
		SetMenuLanguage(EMenuLanguage::French);
		Battle.ActorsRecord().GearPart.Status |= 0x0001;
		Battle.Frame();
		const std::string InFrench = Battle.Actor().Statuses.empty() ? std::string() : Battle.Actor().Statuses[0].Name;
		SetMenuLanguage(EMenuLanguage::English);
		CHECK_FALSE(InFrench.empty());
		CHECK(InFrench != OptionsText::SecondScreen::CannotAct);
	}
}

TEST_CASE("The rings list what can be had of the member's commands, with the first screen's words", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	using enum EBattleRingCommand;
	const auto CheckRing = [&](FWatchedBattle& Battle, std::initializer_list<EBattleRingCommand> Wanted, uint16 SwitchedOff, EBattleRingCommand Off, EBattleRingCommand Always) {
		for (std::size_t Slot = 0; Slot < FBattleContext::PartySlotCount; ++Slot)
		{
			Battle.Context().Combatants[Slot].DisabledCommands |= SwitchedOff;
		}
		Battle.ToRing();
		const FBattlePanelFigures& Figures = Battle.Figures();
		REQUIRE(Figures.Commands.size() == Wanted.size());
		int32 Chosen = 0;
		for (std::size_t Index = 0; Index < Wanted.size(); ++Index)
		{
			CHECK(Figures.Commands[Index].Command == Wanted.begin()[Index]);
			CHECK(Figures.Commands[Index].Picture >= 0);
			Chosen += Figures.Commands[Index].bChosen ? 1 : 0;
		}
		CHECK(Chosen == 1);
		CHECK_FALSE(CommandOf(Figures, Off).bEnabled);
		CHECK(CommandOf(Figures, Attack).bEnabled);
		// What the figures say can be had is what a touch gets, the last of which is carried out.
		std::vector<std::pair<EBattleRingCommand, bool>> Told;
		for (const FBattlePanelCommand& Command : Figures.Commands)
		{
			Told.emplace_back(Command.Command, Command.bEnabled);
		}
		for (const auto& [Which, bEnabled] : Told)
		{
			INFO("command " << static_cast<int32>(Which));
			CHECK(Battle.Touch(FBattleTouch::Command(Which)) == bEnabled);
		}
		REQUIRE(Battle.Touch(FBattleTouch::Command(Always)));
		Battle.Frame();
		CHECK(CommandOf(Figures, Always).bChosen);
		Battle.ToTurnsEnd();
	};
	{
		FWatchedBattle Battle(*Disc, 15, 1, Trio, false);
		const uint16 ItemBit = Battle.Context().Program->CommandBits[11];
		CheckRing(Battle, {Attack, Item, Guard, Ether, Combo, Escape, Board}, ItemBit, Item, Guard);
	}
	{
		FWatchedBattle Battle(*Disc, 414, 3, Trio, true);
		const uint16 ItemBit = Battle.Context().Program->CommandBits[12];
		CheckRing(Battle, {Attack, Item, Charge, Ether, Booster, Escape, Special}, ItemBit, Item, Charge);
	}
}

TEST_CASE("On foot the Deathblows to come are those the member has learned, with their presses and AP", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FWatchedBattle Battle(*Disc, 15, 1, Trio, false);
	const FBattlePanelFigures& Figures = Battle.Figures();
	const FBattlePanelAttack& Attack = Figures.Attack;
	std::set<int32> Seen;
	for (int32 Turn = 0; Turn < 12 && Seen.size() < Trio.size(); ++Turn)
	{
		Battle.ToRing();
		const int32 Slot = Figures.Actor;
		INFO("the member in " << Slot);
		if (!Seen.insert(Slot).second)
		{
			PlayTurn(Battle, 3);
			continue;
		}
		Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
		Battle.UntilListens(EBattleAsk::Attack);
		CHECK_FALSE(Attack.bInGear);
		CHECK(Attack.Ap == Testing::ReadyPartyAp);
		CHECK(Attack.ApAtStart == Testing::ReadyPartyAp);
		CHECK(Attack.Made.empty());
		CHECK_FALSE(Attack.bWholeCombo);
		CHECK_FALSE(Attack.bTargetLocked);
		CHECK_FALSE(Attack.bCancelEndsTurn);
		for (const EBattlePress Press : {Weak, Strong, Fierce})
		{
			CHECK(Attack.Of(Press).Cost == static_cast<int32>(Press) + 1);
			CHECK(Attack.Of(Press).bPossible);
			CHECK(Attack.Of(Press).Shots == -1);
		}
		REQUIRE(Figures.Targets.size() == 2);
		CHECK(ChosenSlots(Figures) == std::vector<uint8>{Battle.Context().Party.Cursor});

		// The port's own list of them says the same.
		const std::vector<FMemberDeathblows> Members = ListDeathblows(Battle.Context(), Battle.Session().Text().NameTables);
		const auto Own = std::find_if(Members.begin(), Members.end(), [&](const FMemberDeathblows& Member) { return Member.Slot == Slot; });
		REQUIRE(Own != Members.end());
		std::set<std::pair<std::string, std::vector<EBattlePress>>> Listed;
		std::set<std::pair<std::string, std::vector<EBattlePress>>> Told;
		for (const FListedDeathblow& Deathblow : Own->Deathblows)
		{
			if (Deathblow.State != FListedDeathblow::EState::Learned)
			{
				continue;
			}
			std::vector<EBattlePress> Presses;
			for (const uint8 Button : Deathblow.Presses)
			{
				Presses.push_back(Button == 0 ? Fierce : Button == 2 ? Weak : Strong);
			}
			Listed.emplace(Battle.TextOf(Deathblow.Name), Presses);
		}
		std::size_t BeginWeak = 0;
		for (const FBattlePanelDeathblow& Deathblow : Attack.Deathblows)
		{
			Told.emplace(Deathblow.Name, std::vector(Deathblow.All().begin(), Deathblow.All().end()));
			int32 Ap = 0;
			for (const EBattlePress Press : Deathblow.All())
			{
				Ap += static_cast<int32>(Press) + 1;
			}
			CHECK(Deathblow.Cost == Ap);
			CHECK(Deathblow.bPossible);
			CHECK(Deathblow.Done == 0);
			CHECK(Deathblow.Level == 0);
			BeginWeak += Deathblow.Presses[0] == Weak ? 1 : 0;
		}
		CHECK_FALSE(Told.empty());
		CHECK(Told.size() == Attack.Deathblows.size());
		CHECK(Told == Listed);

		// One press on, those that begin with it are left, and less AP.
		Battle.Choose(FBattleTouch::Press(Weak));
		Battle.UntilListens(EBattleAsk::Attack);
		CHECK(Attack.Made == std::vector{Weak});
		CHECK(Attack.Ap == Testing::ReadyPartyAp - 1);
		CHECK(Attack.ApAtStart == Testing::ReadyPartyAp);
		CHECK(Attack.bTargetLocked);
		CHECK(Attack.bCancelEndsTurn);
		CHECK(Figures.Targets.size() == 1);
		CHECK(Attack.Deathblows.size() == BeginWeak);
		for (const FBattlePanelDeathblow& Deathblow : Attack.Deathblows)
		{
			CHECK(Deathblow.Presses[0] == Weak);
			CHECK(Deathblow.Done == 1);
			CHECK(Deathblow.Left().size() + 1 == Deathblow.All().size());
			CHECK(Deathblow.bPossible);
		}
		// With fewer AP the dear ones are out of reach.
		Battle.Context().Party.ApLeft = 4;
		Battle.Frame();
		for (const FBattlePanelDeathblow& Deathblow : Attack.Deathblows)
		{
			CHECK(Deathblow.bPossible == (Deathblow.Cost <= 4));
		}
		// The rest of one, asked for as the figures have it.
		const auto Reachable = std::find_if(Attack.Deathblows.begin(), Attack.Deathblows.end(), [](const FBattlePanelDeathblow& Deathblow) { return Deathblow.bPossible; });
		REQUIRE(Reachable != Attack.Deathblows.end());
		const std::vector<EBattlePress> All(Reachable->All().begin(), Reachable->All().end());
		const int32 Cost = Reachable->Cost;
		REQUIRE(Battle.Touch(FBattleTouch::Presses(Reachable->Left())));
		Battle.Frame();
		CHECK(Attack.Waiting + static_cast<int32>(Attack.Made.size()) == static_cast<int32>(All.size()));
		Battle.ToTurnsEnd();
		CHECK(Battle.Context().Party.ButtonCount == All.size());
		CHECK(Battle.Context().Party.ApLeft == 4 - Cost);
		CHECK(Figures.Members[static_cast<std::size_t>(Slot)].StoredAp == 4 - Cost);
	}
	CHECK(Seen.size() == Trio.size());
}

TEST_CASE("The Deathblows to learn are those that the member's level, the story and a turn's AP allow", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr std::size_t FirstsDeathblows = 0x16C0;
	constexpr std::size_t StoryFlags = 0x22B6;
	// The first member has learned two of them.
	FWatchedBattle Battle(*Disc, 15, 1, OneAlone, false, [](FGameSession& Session) { LittleEndian::WriteU16(Session.Game().Block(), FirstsDeathblows, 0xC000); });
	const FBattlePanelAttack& Attack = Battle.Figures().Attack;
	FBattleCombatant& Member = Battle.Context().Combatants[0];
	FBattlePartyInput& Party = Battle.Context().Party;
	Battle.ToRing();
	CHECK(Attack.Teachable.empty());
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
	Battle.UntilListens(EBattleAsk::Attack);
	const auto Presses = [](const FBattlePanelDeathblow& Deathblow) { return std::vector(Deathblow.All().begin(), Deathblow.All().end()); };
	const auto ToldAt = [&](uint8 Level)
	{
		Member.Level = Level;
		Battle.Frame();
		CHECK(Attack.Deathblows.size() == 2);
		return Attack.Teachable.size();
	};
	// The third takes level 16 and the fourth 22.
	CHECK(ToldAt(15) == 0);
	REQUIRE(ToldAt(16) == 1);
	CHECK(Presses(Attack.Teachable[0]) == std::vector{Strong, Fierce});
	CHECK(Attack.Teachable[0].Name == Battle.TextOf(DeathblowName(Battle.Context(), Battle.Session().Text().NameTables, 0, 2)));
	CHECK_FALSE(Attack.Teachable[0].Name.empty());
	CHECK(Attack.Teachable[0].Cost == 5);
	CHECK(Attack.Teachable[0].bPossible);
	REQUIRE(ToldAt(22) == 2);
	CHECK(Presses(Attack.Teachable[1]) == std::vector{Weak, Weak, Weak, Fierce});
	CHECK(Attack.Teachable[1].Cost == 6);
	// A turn of fewer AP does not reach the dear one.
	for (const auto& [Ap, Count] : {std::pair{4, 0u}, std::pair{5, 1u}, std::pair{6, 2u}})
	{
		Party.ApAtStart = static_cast<uint8>(Ap);
		Party.ApLeft = static_cast<uint8>(Ap);
		CHECK(ToldAt(22) == Count);
	}
	Party.ApAtStart = Testing::ReadyPartyAp;
	Party.ApLeft = Testing::ReadyPartyAp;
	// Those of seven AP only once the story has opened them.
	uint8* const Flags = const_cast<uint8*>(Battle.Session().Game().Block().data()) + StoryFlags + 1;
	*Flags &= 0xBF;
	CHECK(ToldAt(99) == 5);
	*Flags |= 0x40;
	CHECK(ToldAt(99) == 11);

	// One press on, those that begin with it are left.
	Member.Level = 22;
	Battle.Choose(FBattleTouch::Press(Weak));
	Battle.UntilListens(EBattleAsk::Attack);
	REQUIRE(Attack.Teachable.size() == 1);
	CHECK(Attack.Teachable[0].Done == 1);
	CHECK(Attack.Teachable[0].Cost == 5);
}

TEST_CASE("In a gear there is no Deathblow to learn", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FWatchedBattle Battle(*Disc, 414, 3, OneAlone, true, [](FGameSession& Session) { LittleEndian::WriteU16(Session.Game().Block(), 0x16C0, 0); });
	Battle.Context().Combatants[0].Level = 99;
	Battle.ToRing();
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
	Battle.UntilListens(EBattleAsk::Attack);
	CHECK(Battle.Figures().Attack.bInGear);
	CHECK(Battle.Figures().Attack.Teachable.empty());
}

TEST_CASE("The gunman's presses are told with the ammunition of the gun that each fires", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr uint8 Gunman = 4;
	constexpr int32 WeaponNames = 23;
	const uint8 Member = GENERATE(uint8{4}, uint8{0});
	FWatchedBattle Battle(*Disc, 15, 1, {Member, Nobody, Nobody}, false);
	Battle.ToRing();
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
	Battle.UntilListens(EBattleAsk::Attack);
	const FBattlePanelAttack& Attack = Battle.Figures().Attack;
	CHECK(Attack.Of(Strong).Ammunition.empty());
	if (Member != Gunman)
	{
		CHECK(Attack.Of(Weak).Ammunition.empty());
		CHECK(Attack.Of(Fierce).Ammunition.empty());
		return;
	}
	// What each of the two guns has loaded lies in the member's record.
	const std::span<const uint8, FGameState::BlockSize> Record = Battle.Session().Game().Block();
	constexpr std::size_t MembersRecord = GameStateLayout::CharacterOffset(Gunman);
	const uint8 First = Record[MembersRecord + 0x6F];
	const uint8 Second = Record[MembersRecord + 0x72];
	REQUIRE(First != 0);
	REQUIRE(Second != 0);
	CHECK(Attack.Of(Weak).Ammunition == Battle.NameIn(WeaponNames, First));
	CHECK(Attack.Of(Fierce).Ammunition == Battle.NameIn(WeaponNames, Second));
	CHECK_FALSE(Attack.Of(Weak).Ammunition.empty());
	CHECK_FALSE(Attack.Of(Fierce).Ammunition.empty());
}

TEST_CASE("In a gear the Deathblows stand by attack level, with the fuel of the presses to come", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr std::size_t InfinityCounter = 6;
	FWatchedBattle Battle(*Disc, 414, 3, OneAlone, true);
	const FBattlePanelFigures& Figures = Battle.Figures();
	const FBattlePanelAttack& Attack = Figures.Attack;
	const auto& Costs = Battle.Context().GearTurn.Costs;
	FBattleCombatant& Member = Battle.Context().Combatants[0];
	Member.AttackLevel = 2;
	Battle.ToRing();
	CHECK(Battle.Actor().AttackLevel == 2);
	CHECK(Battle.Actor().InfinityTurns == 0);
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
	Battle.UntilListens(EBattleAsk::Attack);
	CHECK(Attack.bInGear);
	CHECK(Attack.ApAtStart == 0);
	// A gear that never rises above the second level has none of the third.
	Member.MaxAttackLevel = 2;
	Battle.Frame();
	CHECK(Attack.Deathblows.size() == 6);
	Member.MaxAttackLevel = 3;
	Battle.Frame();
	REQUIRE(Attack.Deathblows.size() == 9);
	const int32 Names = GearAttackNames + Member.Gear;
	for (std::size_t Index = 0; Index < Attack.Deathblows.size(); ++Index)
	{
		const FBattlePanelDeathblow& Deathblow = Attack.Deathblows[Index];
		const std::size_t First = Index / 3;
		const std::size_t FollowUp = 3 + Index;
		CHECK(Deathblow.Level == static_cast<int32>(First) + 1);
		CHECK(std::vector(Deathblow.All().begin(), Deathblow.All().end()) == std::vector{static_cast<EBattlePress>(First), static_cast<EBattlePress>(Index % 3)});
		CHECK(Deathblow.Name == Battle.NameIn(Names, Battle.Context().Program->GearAttacks[FollowUp]));
		CHECK_FALSE(Deathblow.Name.empty());
		CHECK(Deathblow.Cost == Costs[First] + Costs[FollowUp]);
		CHECK(Deathblow.bPossible == (Deathblow.Level <= 2));
	}
	CHECK(Attack.Of(Strong).Cost == Costs[1]);
	CHECK_FALSE(Attack.bCancelEndsTurn);
	CHECK(Figures.Cockpit.bThere);

	const int32 Fuel = Battle.Actor().Fuel;
	Battle.Choose(FBattleTouch::Press(Strong));
	Battle.UntilListens(EBattleAsk::Attack);
	CHECK(Battle.Actor().Fuel == Fuel - Costs[1]);
	CHECK(Attack.Made == std::vector{Strong});
	CHECK(Attack.bCancelEndsTurn);
	REQUIRE(Attack.Deathblows.size() == 3);
	CHECK(Attack.Deathblows[1].Done == 1);
	CHECK(Attack.Deathblows[1].Cost == Costs[7]);
	CHECK(Attack.Of(Weak).Cost == Costs[6]);
	CHECK(Attack.Deathblows[1].bPossible);
	Battle.Choose(FBattleTouch::Presses(Attack.Deathblows[1].Left()));
	Battle.ToTurnsEnd();

	Member.AttackLevel = 4;
	Member.Durations[InfinityCounter] = 3;
	Battle.ToRing();
	CHECK(Battle.Actor().AttackLevel == FBattlePanelMember::InfinityLevel);
	// This turn and the two after it.
	CHECK(Battle.Actor().InfinityTurns == 3);
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
	Battle.UntilListens(EBattleAsk::Attack);
	REQUIRE(Attack.Deathblows.size() == 3);
	for (std::size_t Press = 0; Press < 3; ++Press)
	{
		CHECK(Attack.Deathblows[Press].Level == FBattlePanelMember::InfinityLevel);
		CHECK(Attack.Deathblows[Press].PressCount == 1);
		CHECK(Attack.Deathblows[Press].Name == Battle.NameIn(Names, Battle.Context().Program->GearAttacks[12 + Press]));
		CHECK(Attack.Deathblows[Press].Cost == Costs[12 + Press]);
		CHECK(Attack.Of(static_cast<EBattlePress>(Press)).Cost == Costs[12 + Press]);
	}
	CHECK_FALSE(Attack.bCancelEndsTurn);
	Battle.Choose(FBattleTouch::Cancel(EBattleAsk::Attack));
	Battle.UntilAsked(EBattleAsk::Ring);
}

TEST_CASE("A whole Deathblow asked for at once is taken to its last press, whoever strikes it and however long its blows last", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const bool bInGear = GENERATE(false, true);
	int32 WithDeathblows = 0;
	// The last character's own pictures are too large for the corridor's field.
	const uint8 Characters = bInGear ? FGameState::CharacterCount - 1 : FGameState::CharacterCount;
	for (uint8 Character = 0; Character < Characters; ++Character)
	{
		INFO("the character " << static_cast<int32>(Character) << (bInGear ? " in a gear" : " on foot"));
		FWatchedBattle Battle(*Disc, bInGear ? 414 : 15, bInGear ? 3 : 1, {Character, Nobody, Nobody}, bInGear);
		const FBattlePanelFigures& Figures = Battle.Figures();
		const FBattlePartyInput& Party = Battle.Context().Party;
		// The giant form never rises to a level.
		constexpr uint8 Giant = 7;
		Battle.Context().Combatants[0].AttackLevel = Character == Giant ? 0 : 3;
		Battle.ToRing();
		Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
		Battle.UntilAsked(EBattleAsk::Attack);
		const FBattlePanelDeathblow* Longest = nullptr;
		for (const FBattlePanelDeathblow& Deathblow : Figures.Attack.Deathblows)
		{
			if (Deathblow.bPossible && (Longest == nullptr || std::pair(Longest->PressCount, Longest->Cost) < std::pair(Deathblow.PressCount, Deathblow.Cost)))
			{
				Longest = &Deathblow;
			}
		}
		WithDeathblows += Longest != nullptr ? 1 : 0;
		// Two members have none on foot, and the giant form has none: as many presses as go.
		std::vector<EBattlePress> All = bInGear ? std::vector{Weak} : std::vector(FBattleTouch::MostPresses, Weak);
		int32 Cost = bInGear ? Figures.Attack.Of(Weak).Cost : Testing::ReadyPartyAp;
		if (Longest != nullptr)
		{
			All.assign(Longest->All().begin(), Longest->All().end());
			Cost = Longest->Cost;
		}
		const int32 Fuel = Battle.Actor().Fuel;
		// Before the mode is open, and none of them asked for again.
		REQUIRE(Battle.Touch(FBattleTouch::Presses(All)));
		int32 Slowest = 0;
		int32 Waited = 0;
		std::size_t Taken = 0;
		Battle.RunUntil([&] {
			++Waited;
			if (Party.ButtonCount != Taken)
			{
				Slowest = std::max(Slowest, Waited);
				Waited = 0;
				Taken = Party.ButtonCount;
			}
			return !Battle.Context().Turn.bRunning;
		});
		// Each comes some frames after the one before: far from the time after which a touch is dropped.
		CHECK(Slowest * 3 < FBattlePendingTouch::MostFrames);
		// A gear's one press at most is not kept.
		CHECK((Taken == All.size() || (bInGear && All.size() == 1)));
		if (bInGear)
		{
			CHECK(Figures.Members[0].Fuel == Fuel - Cost);
		}
		else
		{
			CHECK(Party.ApLeft == Testing::ReadyPartyAp - Cost);
		}
	}
	CHECK(WithDeathblows == 9);
}

TEST_CASE("The cockpit's figures are the acting gear's, and nobody else has one", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	{
		FWatchedBattle Battle(*Disc, 15, 1, OneAlone, false);
		Battle.ToRing();
		CHECK_FALSE(Battle.Figures().Cockpit.bThere);
	}
	FWatchedBattle Battle(*Disc, 414, 3, OneAlone, true);
	const FBattlePanelCockpit& Cockpit = Battle.Figures().Cockpit;
	FBattleCombatant& Member = Battle.Context().Combatants[0];
	CHECK_FALSE(Cockpit.bThere);
	Member.GearPart.Fuel = 100;
	Member.GearPart.ArmorBreak = 30;
	Battle.ToRing();
	REQUIRE(Cockpit.bThere);
	CHECK(Cockpit.Output > 0);
	CHECK(Cockpit.ArmorBroken == 30);
	CHECK(Cockpit.Agility == Member.GearPart.Agility);
	CHECK(Cockpit.InfinityChance == Battle.Context().GearTurn.InfinityChance);
	CHECK(Cockpit.bLowFuel);
	const int32 Charge = Cockpit.ChargeFuel;
	CHECK(Charge > 0);
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Charge));
	Battle.ToTurnsEnd();
	CHECK_FALSE(Cockpit.bThere);
	CHECK(Battle.Figures().Members[0].Fuel == 100 + Charge);
}

TEST_CASE("Charge is told with the fuel that there is room for", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const int32 Room = GENERATE(0, 1, 7);
	FWatchedBattle Battle(*Disc, 414, 3, OneAlone, true);
	const FBattlePanelCockpit& Cockpit = Battle.Figures().Cockpit;
	FBattleGearPart& Gear = Battle.Context().Combatants[0].GearPart;
	Gear.Fuel = Gear.MaxFuel;
	Battle.ToRing();
	REQUIRE(Battle.Context().GearTurn.Charge > 7);
	Gear.Fuel = static_cast<decltype(Gear.Fuel)>(Gear.MaxFuel - Room);
	Battle.Frame();
	CHECK(Cockpit.ChargeFuel == Room);
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Charge));
	Battle.ToTurnsEnd();
	CHECK(Battle.Figures().Members[0].Fuel == Battle.Figures().Members[0].MaxFuel);
}

TEST_CASE("The gauge is full while a member is asked and begins anew as their menus close", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const bool bInGears = GENERATE(false, true);
	FWatchedBattle Battle(*Disc, bInGears ? 414 : 22, bInGears ? 3 : 1, Trio, bInGears);
	const FBattleContext& Rules = Battle.Context();
	Battle.ToRing();
	const FBattlePanelMember& Member = Battle.Actor();
	CHECK(Member.Gauge == 1.0f);
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
	Battle.UntilListens(EBattleAsk::Attack);
	CHECK(Member.Gauge == 1.0f);
	Battle.Choose(FBattleTouch::Press(Fierce));
	int32 Anew = 0;
	while (Rules.Turn.bRunning)
	{
		if (Battle.Figures().bListens && Battle.Figures().Ask == EBattleAsk::Attack)
		{
			REQUIRE(Battle.Touch(FBattleTouch::Cancel(EBattleAsk::Attack)));
		}
		if (Rules.Party.Depth == 0)
		{
			REQUIRE(Member.Gauge < 0.05f);
			++Anew;
		}
		else
		{
			REQUIRE(Member.Gauge == 1.0f);
		}
		Battle.Frame();
	}
	CHECK(Anew > 0);
}

TEST_CASE("No more AP are kept back than the page has room for", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FWatchedBattle Battle(*Disc, 15, 1, OneAlone, false);
	Battle.Context().ApRecords[0].StoredAp = FBattlePanelMember::MostStoredAp - 1;
	Battle.ToRing();
	CHECK(Battle.Actor().StoredAp == FBattlePanelMember::MostStoredAp - 1);
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
	Battle.UntilListens(EBattleAsk::Attack);
	Battle.Choose(FBattleTouch::Press(Weak));
	Battle.UntilListens(EBattleAsk::Attack);
	REQUIRE(Battle.Figures().Attack.Ap >= 2);
	Battle.Choose(FBattleTouch::Cancel(EBattleAsk::Attack));
	Battle.ToTurnsEnd();
	CHECK(Battle.Figures().Members[0].StoredAp == FBattlePanelMember::MostStoredAp);
}

TEST_CASE("Whom only an event has on its stage is nobody to choose, unless the pad's cursor finds them", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr uint8 Boss = FBattleContext::PartySlotCount;
	constexpr uint8 Unseen = Boss + 1;
	FWatchedBattle Battle(*Disc, 660, 1, Trio, true);
	const FBattlePanelFigures& Figures = Battle.Figures();
	// As the disc has them: neither has HP on foot, and the second has none at all.
	std::array<FBattleCombatant, FBattleContext::SlotCount>& Combatants = Battle.Context().Combatants;
	for (const uint8 Slot : {Boss, Unseen})
	{
		Combatants[Slot].Hp = Combatants[Slot].MaxHp = 0;
	}
	Combatants[Unseen].GearPart.Hp = Combatants[Unseen].GearPart.MaxHp = 0;
	for (std::size_t Slot = 0; Slot < Trio.size(); ++Slot)
	{
		Combatants[Slot].GearPart.Hp = Combatants[Slot].GearPart.MaxHp = 60000;
	}
	Battle.WatchAnew();
	Battle.ToRing();
	REQUIRE(Battle.Context().InBattle[Unseen]);
	REQUIRE(Battle.Context().Slots[Unseen].Presence == 0);
	CHECK(Figures.EnemyIn(Unseen) == nullptr);
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
	Battle.UntilListens(EBattleAsk::Attack);
	const FBattleTargeting& Targeting = Battle.Context().Targeting;
	const auto Listed = std::span(Targeting.List).first(std::min<std::size_t>(Targeting.Count, Targeting.List.size()));
	REQUIRE(std::ranges::find(Listed, Unseen) != Listed.end());
	REQUIRE(Figures.Targets.size() == 1);
	CHECK(Figures.Targets[0].Slot == Boss);
	CHECK(Figures.Targets[0].bChosen);

	// The pad's cursor goes there, as on one screen: then the page says so as well.
	for (const EPadButton Button : {EPadButton::Right, EPadButton::Down, EPadButton::Left, EPadButton::Up})
	{
		Battle.Tap(Button);
		if (ChosenSlots(Figures) == std::vector{Unseen})
		{
			break;
		}
	}
	CHECK(ChosenSlots(Figures) == std::vector{Unseen});
	REQUIRE(Figures.Targets.size() == 2);
	CHECK_FALSE(Figures.Targets[0].bUnseen);
	CHECK(Figures.Targets[1].bUnseen);
	// And from there back to the one who can be seen.
	Battle.Choose(FBattleTouch::AttackTarget(Boss));
	CHECK(ChosenSlots(Figures) == std::vector{Boss});
	CHECK(Figures.Targets.size() == 1);
}

TEST_CASE("The Booster and what hurts an enemy more are told by the rules that are played", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const EBattleRules Rules = GENERATE(EBattleRules::Original, EBattleRules::Rebalanced);
	const bool bRebalanced = Rules == EBattleRules::Rebalanced;
	INFO("rebalanced " << bRebalanced);
	FWatchedBattle Battle(*Disc, 414, 3, OneAlone, true);
	const FBattlePanelFigures& Figures = Battle.Figures();
	Battle.Context().Balance.BattleRules = Rules;
	FBattleCombatant& Enemy = Battle.Context().Combatants[3];
	Enemy.Weakness = 0x20;
	// The rebalanced data's weak points to fire and to earth, which mean nothing to the original's rules.
	Enemy.GearPart.PermanentElements = 0x10 | 0x80;
	Battle.ToRing();
	for (const bool bOn : {true, false})
	{
		CHECK(Figures.Members[0].bBooster == !bOn);
		Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Booster));
		Battle.ToTurnsEnd();
		CHECK(Figures.Members[0].bBooster == bOn);
		Battle.ToRing();
	}
	const FBattlePanelEnemy* const Shown = Figures.EnemyIn(3);
	REQUIRE(Shown != nullptr);
	CHECK(Shown->IsWeakTo(EBattleElement::Light));
	CHECK(Shown->IsWeakTo(EBattleElement::Fire) == bRebalanced);
	CHECK(Shown->IsWeakTo(EBattleElement::Earth) == bRebalanced);
	CHECK_FALSE(Shown->IsWeakTo(EBattleElement::Water));
	CHECK_FALSE(Shown->IsWeakTo(EBattleElement::Wind));
	CHECK(Shown->Statuses.empty());
}

TEST_CASE("The member who fights as a giant has a gear's menus, without its cockpit, fuel, Booster and Specials", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	using enum EBattleRingCommand;
	int32 GearsWord = -1;
	{
		FWatchedBattle Battle(*Disc, 414, 3, OneAlone, true);
		Battle.ToRing();
		GearsWord = CommandOf(Battle.Figures(), Charge).Picture;
	}
	constexpr uint8 Giant = 7;
	FWatchedBattle Battle(*Disc, 414, 3, {Giant, Nobody, Nobody}, true);
	const FBattlePanelFigures& Figures = Battle.Figures();
	const FBattlePanelMember& Member = Figures.Members[0];
	Battle.ToRing();
	CHECK(Member.Character == Giant);
	CHECK(Member.bInGear);
	CHECK(Member.Gear != FBattlePanelMember::NoGear);
	CHECK(Member.GearMaxHp == Member.MaxHp * 50);
	CHECK(Member.MaxFuel == 0);
	CHECK_FALSE(Figures.Cockpit.bThere);
	CHECK_FALSE(CommandOf(Figures, Booster).bEnabled);
	CHECK_FALSE(CommandOf(Figures, Special).bEnabled);
	// On guard: another word than the gears' for the fuel.
	CHECK(CommandOf(Figures, Charge).bEnabled);
	CHECK(CommandOf(Figures, Charge).Picture >= 0);
	CHECK(CommandOf(Figures, Charge).Picture != GearsWord);
	Battle.Choose(FBattleTouch::Command(Attack));
	Battle.UntilListens(EBattleAsk::Attack);
	CHECK(Figures.Attack.bInGear);
	for (const EBattlePress Press : {Weak, Strong, Fierce})
	{
		CHECK(Figures.Attack.Of(Press).Cost == 0);
		CHECK(Figures.Attack.Of(Press).bPossible);
	}
	const uint8 Target = ChosenSlots(Figures).at(0);
	const int32 Before = Figures.EnemyIn(Target)->Hp;
	Battle.Choose(FBattleTouch::Press(Strong));
	Battle.ToTurnsEnd();
	CHECK(Figures.EnemyIn(Target)->Hp < Before);
}

TEST_CASE("Before she grows the giant's HP are told as she would have them now, not as the battle began", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr uint8 Giant = 7;
	FWatchedBattle Battle(*Disc, 1, 10, {Giant, Nobody, Nobody}, false);
	Battle.ToRing();
	FBattleCombatant& Member = Battle.ActorsRecord();
	REQUIRE(Member.Character == Giant);
	Member.Hp = static_cast<uint16>(Member.MaxHp / 3);
	Battle.WatchAnew();
	Battle.Miss(1);
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Guard));
	Battle.ToRing();
	const int32 Told = Battle.Actor().GearHp;
	const int32 MostTold = Battle.Actor().GearMaxHp;
	CHECK(Told == std::min(Member.Hp * 50, 99999));
	CHECK(Told < MostTold);
	Battle.WatchAnew();
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Board));
	Battle.RunUntil([&] { return Battle.Figures().Members[0].bInGear; });
	CHECK(Battle.Figures().Members[0].GearHp == Told);
	CHECK(Battle.Figures().Members[0].GearMaxHp == MostTold);
}

TEST_CASE("A gear's one blow that none can follow is among the presses made until its turn is over", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const EBattlePress Press = GENERATE(Weak, Strong, Fierce);
	FWatchedBattle Battle(*Disc, 414, 3, OneAlone, true);
	Battle.Context().Combatants[0].AttackLevel = 0;
	Battle.ToRing();
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
	Battle.UntilListens(EBattleAsk::Attack);
	const FBattlePanelBlows& Blows = Battle.Figures().Blows;
	REQUIRE(Blows.bThere);
	CHECK(Blows.Made.empty());
	const FBattleContext& Rules = Battle.Context();
	Battle.Choose(FBattleTouch::Press(Press));
	Battle.RunUntil([&] { return Rules.Party.GearHits != 0; });
	int32 Told = 0;
	while (Rules.Turn.bRunning && Rules.Turn.bActorGlow)
	{
		REQUIRE(Blows.bThere);
		REQUIRE(Blows.Made == std::vector{Press});
		// The page still shows the attack mode, and nothing touched there is for this turn or kept for the next.
		if (Battle.Figures().Ask == EBattleAsk::Nothing)
		{
			REQUIRE_FALSE(Battle.Touch(FBattleTouch::AttackTarget(FBattleContext::PartySlotCount)));
			REQUIRE_FALSE(Battle.Touch(FBattleTouch::Press(Weak)));
			REQUIRE_FALSE(Battle.Touch(FBattleTouch::Cancel(EBattleAsk::Attack)));
		}
		++Told;
		Battle.Frame();
	}
	CHECK(Told > 30);
	Battle.ToTurnsEnd();
	Battle.Frame();
	CHECK_FALSE(Blows.bThere);
	CHECK(Blows.Made.empty());
}

TEST_CASE("The ship that fights as a gear has none of the Deathblows its pilot has learned for their own", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr uint8 Captain = 3;
	constexpr uint8 Ship = 18;
	FWatchedBattle Battle(*Disc, 15, 1, {Captain, Nobody, Nobody}, true, [](FGameSession& Session) { REQUIRE(Session.Game().SetCharacterGear(Captain, Ship)); });
	const FBattlePanelFigures& Figures = Battle.Figures();
	Battle.ToRing();
	CHECK(Battle.Actor().Gear == Ship);
	CHECK(Battle.Actor().MaxFuel > 0);
	CHECK(Figures.Cockpit.bThere);
	REQUIRE(CommandOf(Figures, EBattleRingCommand::Attack).bEnabled);
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
	Battle.UntilListens(EBattleAsk::Attack);
	CHECK(Figures.Attack.Deathblows.empty());
	const int32 Fuel = Battle.Actor().Fuel;
	const int32 Cost = Figures.Attack.Of(Strong).Cost;
	Battle.Choose(FBattleTouch::Press(Strong));
	Battle.ToTurnsEnd();
	CHECK(Figures.Members[0].Fuel == Fuel - Cost);
}

TEST_CASE("A member without a gear has none of a gear's figures, though the rules hold another's for them, and cannot board", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// A formation that lets whoever has a gear board it.
	FWatchedBattle Battle(*Disc, 1, 10, {0, 2, Nobody}, false, [](FGameSession& Session) { REQUIRE(Session.Game().SetCharacterGear(0, FBattlePanelMember::NoGear)); });
	const FBattlePanelFigures& Figures = Battle.Figures();
	REQUIRE(Battle.Context().Combatants[0].GearPart.MaxHp != 0);
	const FBattlePanelMember& Without = Figures.Members[0];
	CHECK_FALSE(Without.HasGear());
	CHECK(Without.GearName.empty());
	CHECK(Without.GearHp == 0);
	CHECK(Without.GearMaxHp == 0);
	CHECK(Without.Fuel == 0);
	CHECK(Without.MaxFuel == 0);
	CHECK_FALSE(Without.Name.empty());
	CHECK(Without.MaxHp != 0);
	CHECK(Figures.Members[1].HasGear());
	CHECK(Figures.Members[1].GearMaxHp != 0);
	std::array<bool, 2> Seen{};
	for (int32 Turn = 0; Turn < 6 && !(Seen[0] && Seen[1]); ++Turn)
	{
		Battle.ToRing();
		Seen[static_cast<std::size_t>(Figures.Actor)] = true;
		CHECK(CommandOf(Figures, EBattleRingCommand::Board).bEnabled == Battle.Actor().HasGear());
		CHECK(Battle.Touch(FBattleTouch::Command(EBattleRingCommand::Board)) == Battle.Actor().HasGear());
		// In place of a touch that was taken.
		Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Guard));
		Battle.ToTurnsEnd();
	}
	CHECK((Seen[0] && Seen[1]));
}

TEST_CASE("The two gears that help the first member in a special party go by their gear's name, and are nobody else", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FWatchedBattle Battle(*Disc, 180, 15, Trio, true);
	REQUIRE(Battle.Context().bSpecialParty);
	const FBattlePanelFigures& Figures = Battle.Figures();
	Battle.ToRing();
	CHECK(Figures.Members[0].Character == 0);
	CHECK_FALSE(Figures.Members[0].IsHelper());
	CHECK(Figures.Members[0].Twin == 0);
	for (const std::size_t Slot : {1u, 2u})
	{
		const FBattlePanelMember& Member = Figures.Members[Slot];
		REQUIRE(Member.bThere);
		CHECK(Member.IsHelper());
		CHECK(Member.Drawn == FBattlePanelMember::Helper);
		CHECK_FALSE(Member.Name.empty());
		CHECK(Member.Name == Member.GearName);
		CHECK(Member.Twin == Slot);
		CHECK(Member.Level == 0);
		CHECK(Member.bInGear);
		CHECK(Member.GearMaxHp > 0);
	}
	// A turn of one of them, who can do little but strike.
	for (int32 Turn = 0; Turn < 6 && Figures.Actor <= 0; ++Turn)
	{
		PlayTurn(Battle, 3);
		Battle.ToRing();
	}
	REQUIRE(Figures.Actor > 0);
	CHECK(CommandOf(Figures, EBattleRingCommand::Attack).bEnabled);
	CHECK_FALSE(CommandOf(Figures, EBattleRingCommand::Ether).bEnabled);
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
	Battle.UntilListens(EBattleAsk::Attack);
	CHECK(Figures.Attack.Deathblows.empty());
	const int32 Before = Figures.EnemyIn(3)->Hp;
	Battle.Choose(FBattleTouch::Press(Weak));
	Battle.ToTurnsEnd();
	CHECK(Figures.EnemyIn(3)->Hp < Before);
}

namespace
{
	/** The name of the first member's other look, as the disc's own text writes it. */
	std::string OtherName(const FWatchedBattle& Battle) { return Battle.TextOf(IdsPictures::Name(Battle.Session().Text().Font.Encoding())); }
}

TEST_CASE("The first member's other look goes by its own name, and any press of theirs is a whole combo", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FWatchedBattle Battle(*Disc, 15, 1, {1, 0, Nobody}, false, [](FGameSession& Session) {
		FCharacterLooks Looks;
		REQUIRE(Looks.Switch(0));
		Session.Game().SetCharacterLooks(Looks);
	});
	const FBattlePanelFigures& Figures = Battle.Figures();
	CHECK_FALSE(Figures.Members[0].bId);
	CHECK(Figures.Members[1].bId);
	CHECK_FALSE(OtherName(Battle).empty());
	CHECK(Figures.Members[1].Name == OtherName(Battle));
	Battle.ToRing();
	for (int32 Turn = 0; Turn < 6 && Figures.Actor != 1; ++Turn)
	{
		PlayTurn(Battle, 3);
		Battle.ToRing();
	}
	REQUIRE(Figures.Actor == 1);
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Attack));
	Battle.UntilListens(EBattleAsk::Attack);
	CHECK(Figures.Attack.bWholeCombo);
	CHECK(Figures.Attack.Deathblows.empty());
	for (const EBattlePress Press : {Weak, Strong, Fierce})
	{
		CHECK(Figures.Attack.Of(Press).Cost == Testing::ReadyPartyAp);
		CHECK(Figures.Attack.Of(Press).bPossible);
	}
	Battle.Choose(FBattleTouch::Press(Strong));
	Battle.ToTurnsEnd();
	CHECK(Battle.Context().Party.ApLeft == 0);
	CHECK(Figures.Members[1].StoredAp == 0);
}

TEST_CASE("The port's own change has its row among the Ether, and its user the other name once it has been shown", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FWatchedBattle Battle(*Disc, 15, 1, OneAlone, false, [](FGameSession& Session) {
		FPlayerSettings Settings = Session.Settings();
		Settings.Balance.bIdsForm = true;
		Session.SetSettings(Settings);
	});
	const FBattlePanelFigures& Figures = Battle.Figures();
	const FBattlePanelMember& Member = Figures.Members[0];
	const FBattleContext& Rules = Battle.Context();
	Battle.ToRing();
	const std::string Name = Member.Name;
	const std::string Other = OtherName(Battle);
	CHECK_FALSE(Member.bId);
	CHECK(Name != Other);
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Ether));
	Battle.UntilListens(EBattleAsk::EtherList);
	const auto Row = std::find_if(Figures.Rows.begin(), Figures.Rows.end(), [&](const FBattlePanelRow& Listed) { return Listed.Name == Other; });
	REQUIRE(Row != Figures.Rows.end());
	const uint8 Entry = Row->Entry;
	CHECK(Row->Cost == Rules.Commands[FBattleContext::PartyCommandIndex(0, FirstAbility + Entry)].EpCost);
	CHECK(Row->Side == EBattleSide::Oneself);
	CHECK(Row->bUsable);
	CHECK(Row->Help[0].find(Name) != std::string::npos);
	CHECK(Row->Help[0].find(Other) != std::string::npos);
	Battle.Choose(FBattleTouch::Row(EBattleAsk::EtherList, Entry));
	Battle.UntilAsked(EBattleAsk::Target);
	CHECK(ChosenSlots(Figures) == std::vector<uint8>{0});
	Battle.Choose(FBattleTouch::Target(0));
	Battle.RunUntil([&] { return Rules.PartyLooks().IsId(0); });
	CHECK_FALSE(Member.bId);
	CHECK(Member.Name == Name);
	Battle.ToTurnsEnd();
	CHECK(Member.bId);
	CHECK(Member.Name == Other);

	// Three turns of it, and at the fourth the member is themselves again.
	int32 Turns = 0;
	for (Battle.ToRing(); Member.bId && Turns < 8; Battle.ToRing())
	{
		++Turns;
		PlayTurn(Battle, 3);
	}
	CHECK(Turns == 3);
	CHECK(Member.Name == Name);
}

TEST_CASE("A list's rows have the disc's names, what they take, and what is asked for the one chosen", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	for (const bool bInGear : {false, true})
	{
		INFO("in a gear " << bInGear);
		// The second character, who has Ether of every reach.
		FWatchedBattle Battle(*Disc, bInGear ? 414 : 15, bInGear ? 3 : 1, {1, Nobody, Nobody}, bInGear);
		const FBattlePanelFigures& Figures = Battle.Figures();
		const FBattleContext& Rules = Battle.Context();
		Battle.ToRing();
		FBattleCombatant& Member = Battle.ActorsRecord();
		Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Ether));
		Battle.UntilListens(EBattleAsk::EtherList);
		CHECK(Figures.List == EBattleAsk::EtherList);
		REQUIRE(Figures.Rows.size() > 8);
		const auto CommandAt = [&](uint8 Entry) -> const FBattleCommand& {
			return Rules.Commands[bInGear ? FBattleContext::GearCommandIndex(0, FirstGearAbility + Entry) : FBattleContext::PartyCommandIndex(0, FirstAbility + Entry)];
		};
		const auto CheckRows = [&] {
			for (const FBattlePanelRow& Row : Figures.Rows)
			{
				INFO("entry " << static_cast<int32>(Row.Entry));
				CHECK_FALSE(Row.Name.empty());
				CHECK(Row.Name == (bInGear ? Battle.NameIn(GearAbilityNames, Member.Gear * 16 + Row.Entry) : Battle.NameIn(AbilityNames, Member.Character * 16 + Row.Entry)));
				CHECK(Row.Cost == CommandAt(Row.Entry).EpCost);
				CHECK(Row.bUsable == (Row.Cost <= Member.Ep));
				const uint16 Word = CommandAt(Row.Entry).Targeting;
				CHECK(Row.Side == ((Word & 0x4000) != 0 ? EBattleSide::Oneself : (Word & 0x1000) != 0 ? EBattleSide::Enemies : EBattleSide::Party));
				CHECK_FALSE(Row.Help[0].empty());
				CHECK(Row.Count == 0);
				// The one member whose Ether may fail.
				CHECK(Row.Chance > 0);
				CHECK(Row.Chance <= 100);
			}
		};
		CheckRows();
		REQUIRE(Figures.ChosenRow() != nullptr);
		// The EP go down, and some of them cannot be paid for.
		const uint16 Ep = std::exchange(Member.Ep, uint16{7});
		Battle.Frame();
		CheckRows();
		CHECK(std::any_of(Figures.Rows.begin(), Figures.Rows.end(), [](const FBattlePanelRow& Row) { return !Row.bUsable; }));
		Member.Ep = Ep;

		// The reach of each: one, all who stand together, everybody.
		std::set<EBattleReach> Reaches;
		for (const uint8 Entry : {uint8{0}, uint8{3}, uint8{4}, uint8{8}, uint8{12}})
		{
			INFO("entry " << static_cast<int32>(Entry));
			const uint16 Word = CommandAt(Entry).Targeting;
			Battle.Choose(FBattleTouch::PointAtRow(EBattleAsk::EtherList, Entry));
			CHECK(Figures.Ask == EBattleAsk::EtherList);
			REQUIRE(Figures.ChosenRow() != nullptr);
			CHECK(Figures.ChosenRow()->Entry == Entry);
			Battle.Choose(FBattleTouch::Row(EBattleAsk::EtherList, Entry));
			Battle.UntilAsked(EBattleAsk::Target);
			CHECK(Figures.List == EBattleAsk::EtherList);
			CHECK(Figures.ChosenRow()->Entry == Entry);
			Reaches.insert(Figures.Reach);
			std::vector<uint8> Everybody;
			for (const FBattlePanelTarget& Target : Figures.Targets)
			{
				Everybody.push_back(Target.Slot);
				CHECK(Target.bEnemy == (Target.Slot > 2));
				CHECK(Target.Name == (Target.bEnemy ? Figures.EnemyIn(Target.Slot)->Name : Figures.Members[Target.Slot].Name));
			}
			CHECK(Figures.Reach == ((Word & 0xF) == 1 ? EBattleReach::All : (Word & 0xF) == 2 ? EBattleReach::Group : EBattleReach::One));
			CHECK(Figures.ChosenRow()->Reach == Figures.Reach);
			switch (Figures.Reach)
			{
			case EBattleReach::All: CHECK(ChosenSlots(Figures) == Everybody); break;
			case EBattleReach::Group: CHECK_FALSE(ChosenSlots(Figures).empty()); break;
			case EBattleReach::One:
				CHECK(ChosenSlots(Figures).size() == 1);
				// The other one, only pointed at.
				if (Everybody.size() > 1)
				{
					const uint8 Other = ChosenSlots(Figures)[0] == Everybody[0] ? Everybody[1] : Everybody[0];
					Battle.Choose(FBattleTouch::PointAtTarget(Other));
					CHECK(ChosenSlots(Figures) == std::vector<uint8>{Other});
				}
				break;
			}
			Battle.Choose(FBattleTouch::Cancel(EBattleAsk::Target));
			Battle.UntilListens(EBattleAsk::EtherList);
		}
		CHECK(Reaches.size() == 3);
		Battle.Choose(FBattleTouch::Cancel(EBattleAsk::EtherList));

		Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Item));
		Battle.UntilListens(EBattleAsk::ItemList);
		std::size_t Items = 0;
		for (std::size_t Entry = 0; Entry < Rules.ListedItems.size(); ++Entry)
		{
			Items += Rules.ListedItems[Entry] != 0 ? 1 : 0;
		}
		REQUIRE(Figures.Rows.size() == Items);
		for (const FBattlePanelRow& Row : Figures.Rows)
		{
			INFO("entry " << static_cast<int32>(Row.Entry));
			CHECK_FALSE(Row.Name.empty());
			CHECK(Row.Name == Battle.NameIn(ItemNames, Rules.ListedItems[Row.Entry]));
			CHECK(Row.Count == Rules.ListedCounts[Row.Entry]);
			CHECK(Row.Cost == 0);
			CHECK_FALSE(Row.Help[0].empty());
		}
		if (!bInGear)
		{
			// An item more or less is told as the turn is over.
			const FBattlePanelRow* const Row = FirstUsable(Figures);
			REQUIRE(Row != nullptr);
			const uint8 Entry = Row->Entry;
			const int32 Count = Row->Count;
			Battle.Choose(FBattleTouch::Row(EBattleAsk::ItemList, Entry));
			Battle.UntilAsked(EBattleAsk::Target);
			Battle.Choose(FBattleTouch::Target(Figures.Targets.back().Slot));
			Battle.ToTurnsEnd();
			Battle.ToRing();
			Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Item));
			Battle.UntilListens(EBattleAsk::ItemList);
			CHECK(Figures.Rows[0].Entry == Entry);
			CHECK(Figures.Rows[0].Count == Count - 1);
			continue;
		}
		Battle.Choose(FBattleTouch::Cancel(EBattleAsk::ItemList));
		Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Special));
		Battle.UntilListens(EBattleAsk::Specials);
		REQUIRE_FALSE(Figures.Rows.empty());
		for (const FBattlePanelRow& Row : Figures.Rows)
		{
			INFO("entry " << static_cast<int32>(Row.Entry));
			CHECK_FALSE(Row.Name.empty());
			CHECK(Row.Name == Battle.NameIn(SpecialNames, Member.Gear * 4 + Row.Entry));
			CHECK(Row.Cost == Rules.Commands[FBattleContext::GearCommandIndex(0, FirstSpecial + Row.Entry)].FuelCost);
			CHECK_FALSE(Row.Help[0].empty());
		}
		// The cursor on each of them, whatever a longer list scrolled before.
		for (const FBattlePanelRow& Row : std::vector<FBattlePanelRow>(Figures.Rows))
		{
			Battle.Choose(FBattleTouch::PointAtRow(EBattleAsk::Specials, Row.Entry));
			REQUIRE(Figures.ChosenRow() != nullptr);
			CHECK(Figures.ChosenRow()->Entry == Row.Entry);
		}
	}
}

TEST_CASE("The Combo menu's queue grows and its pool shrinks with each Deathblow, and both come back", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FWatchedBattle Battle(*Disc, 15, 1, OneAlone, false);
	const FBattlePanelFigures& Figures = Battle.Figures();
	Battle.Context().ApRecords[0].StoredAp = 10;
	Battle.ToRing();
	CHECK(Battle.Actor().StoredAp == 10);
	REQUIRE(CommandOf(Figures, EBattleRingCommand::Combo).bEnabled);
	Battle.Choose(FBattleTouch::Command(EBattleRingCommand::Combo));
	Battle.UntilListens(EBattleAsk::Combo);
	CHECK(Figures.Combo.Pool == 10);
	CHECK(Figures.Combo.Queue.empty());
	REQUIRE(Figures.Rows.size() == 7);
	const std::vector<FBattlePanelRow> Rows = Figures.Rows;
	for (const FBattlePanelRow& Row : Rows)
	{
		INFO("entry " << static_cast<int32>(Row.Entry));
		CHECK_FALSE(Row.Name.empty());
		CHECK(Row.Cost > 0);
		CHECK(Row.bUsable == (Row.Cost <= 10));
	}
	Battle.Choose(FBattleTouch::ComboCell(Rows[0].Entry));
	CHECK(Figures.Combo.Queue == std::vector<uint8>{Rows[0].Entry});
	CHECK(Figures.Combo.Pool == 10 - Rows[0].Cost);
	for (const FBattlePanelRow& Row : Figures.Rows)
	{
		CHECK(Row.bUsable == (Row.Cost <= Figures.Combo.Pool));
	}
	Battle.Choose(FBattleTouch::ComboCell(Rows[1].Entry));
	CHECK(Figures.Combo.Queue == std::vector<uint8>{Rows[0].Entry, Rows[1].Entry});
	CHECK(Figures.Combo.Pool == 10 - Rows[0].Cost - Rows[1].Cost);
	Battle.Choose(FBattleTouch::Cancel(EBattleAsk::Combo));
	CHECK(Figures.Combo.Queue == std::vector<uint8>{Rows[0].Entry});
	CHECK(Figures.Combo.Pool == 10 - Rows[0].Cost);
	Battle.Choose(FBattleTouch::ComboGo());
	Battle.UntilAsked(EBattleAsk::Target);
	CHECK(Figures.List == EBattleAsk::Combo);
	CHECK(Figures.Combo.Queue == std::vector<uint8>{Rows[0].Entry});
	CHECK(Figures.Combo.bGoChosen);
	Battle.Choose(FBattleTouch::Target(4));
	Battle.ToTurnsEnd();
	CHECK(Figures.Members[0].StoredAp == 10 - Rows[0].Cost);
}

namespace
{
	/** The game as a frontend runs it, with a panel's reader at it. */
	struct FReadRun final : Testing::FPlayedRun
	{
		using FPlayedRun::FPlayedRun;

		void StartConsole() override
		{
			FPlayedRun::StartConsole();
			Reader.Forget();
		}
		void Follow(bool bNewProgram) override
		{
			FPlayedRun::Follow(bNewProgram);
			Reader.Follow(*Run);
			const FBattleGameProgram* const Battle = Run->Loop()->Battle();
			const uint32 Now = Battle != nullptr ? Battle->Runtime().FramesRun() : 0;
			Missed += Now > FramesSeen + 1 ? 1 : 0;
			FramesSeen = Now;
		}
		/** A new game on a field map. */
		void Enter(uint16 Map)
		{
			const std::optional<FError> Error = Run->EnterField(Map);
			INFO((Error ? Error->Message : std::string()));
			REQUIRE_FALSE(Error);
		}
		bool PlayUntil(const std::function<bool()>& Done, int32 Limit = 3000)
		{
			for (int32 Frame = 0; Frame < Limit && !Done(); ++Frame)
			{
				Play(1);
			}
			return Done();
		}

		FBattlePanelReader Reader;
		uint32 FramesSeen = 0;
		int32 Missed = 0;
	};
}

TEST_CASE("A battle that a story begins is a scene until its fight does, and any other is none", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	{
		// The first bout of a tournament.
		FWatchedBattle Bout(*Disc, 101, 0, {0, Nobody, Nobody}, false);
		REQUIRE(Bout.Context().bEventBattle);
		CHECK(Bout.Figures().bScene);
		Bout.ToRing();
		CHECK_FALSE(Bout.Figures().bScene);
		CHECK_FALSE(Bout.Figures().Enemies.empty());
	}
	FWatchedBattle Battle(*Disc, 15, 1, OneAlone, false);
	CHECK_FALSE(Battle.Figures().bScene);
	Battle.ToRing();
	CHECK_FALSE(Battle.Figures().bScene);
}

TEST_CASE("A game run hands touches to the battle that runs, and to none while a screen of the port's holds the game", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr uint16 ForestMap = 22;
	const FBattleTouch Guard = FBattleTouch::Command(EBattleRingCommand::Guard);
	FReadRun Game(*Disc);
	const FBattlePanelFigures& Figures = Game.Reader.Figures();
	CHECK_FALSE(Game.Run->TouchBattle(Guard));
	Game.Enter(ForestMap);
	REQUIRE(Game.PlayUntil([&] { return Game.Run->Loop()->Field() != nullptr && Game.Field().Runtime().Context().bFieldRunning; }));
	Game.Play(30);
	CHECK_FALSE(Game.Run->TouchBattle(Guard));
	CHECK_FALSE(Figures.bValid);

	REQUIRE(RequestBattle(Game.Run->Loop(), 0, 0));
	REQUIRE(Game.PlayUntil([&] { return Game.Run->Loop()->Battle() != nullptr; }));
	REQUIRE(Game.Run->Loop()->Battle()->Runtime().IsInTransition());
	CHECK_FALSE(Game.Run->TouchBattle(Guard));
	CHECK_FALSE(Figures.bValid);
	REQUIRE(Game.PlayUntil([&] { return Figures.Ask == EBattleAsk::Ring && Figures.bListens; }));

	for (const EControlAction Screen : {EControlAction::MessageLog, EControlAction::DeathblowList})
	{
		Game.Run->PressPortKey(Screen);
		REQUIRE(Game.Run->HoldsGame());
		CHECK_FALSE(Game.Run->TouchBattle(Guard));
		Game.Run->PressPortKey(Screen);
		REQUIRE_FALSE(Game.Run->HoldsGame());
	}
	Game.Play(4);
	const int32 Actor = Figures.Actor;
	REQUIRE(Actor >= 0);
	CHECK(Game.Run->TouchBattle(Guard));
	REQUIRE(Game.PlayUntil([&] { return Figures.Ask == EBattleAsk::Nothing; }, 60));
	REQUIRE(Game.PlayUntil([&] { return Figures.Members[static_cast<std::size_t>(Actor)].bDefending; }, 600));

	// Sped up the battle runs several frames to one of the display's, and the reader sees each.
	FPlayerSettings Settings = Game.Run->Settings();
	Settings.BattleSpeed = EBattleSpeed::Quadruple;
	Game.Run->ApplySettings(Settings);
	const int32 Before = Game.Frames;
	Game.Play(60);
	CHECK(Game.Frames - Before > 90);
	CHECK(Game.Missed == 0);
	CHECK(Figures.bValid);

	// A new console: nothing of the battle is left.
	Game.Enter(ForestMap);
	CHECK_FALSE(Figures.bValid);
	CHECK_FALSE(Game.Run->TouchBattle(Guard));
	Game.Play(30);
	CHECK_FALSE(Figures.bValid);
}

TEST_CASE("A battle event's message asks for the button, and those without HP on its stage are no enemies to show", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// A battle that only an event plays, with five gears on its stage.
	constexpr uint16 Map = 2;
	FReadRun Game(*Disc);
	const FBattlePanelFigures& Figures = Game.Reader.Figures();
	Game.Enter(Map);
	REQUIRE(Game.PlayUntil([&] { return Game.Run->Loop()->Field() != nullptr && Game.Field().Runtime().Context().bFieldRunning; }));
	REQUIRE(RequestBattle(Game.Run->Loop(), 0, 0));
	REQUIRE(Game.PlayUntil([&] { return Figures.Ask == EBattleAsk::PressOn; }));
	CHECK(Figures.Phase == EBattlePhase::Before);
	CHECK(Figures.bScene);
	CHECK(Figures.Actor == -1);
	CHECK(Figures.bListens);
	const FBattleContext& Context = Game.Run->Loop()->Battle()->Runtime().Context();
	CHECK(std::count(Context.InBattle.begin() + FBattleContext::PartySlotCount, Context.InBattle.end(), true) == 5);
	CHECK(Figures.Enemies.empty());
	CHECK_FALSE(Game.Run->TouchBattle(FBattleTouch::Cancel(EBattleAsk::PressOn)));
	Game.Play(30);
	CHECK(Figures.Ask == EBattleAsk::PressOn);
	Game.Play(4, FPadState{FPadState::Bit(EPadButton::Cross)});
	CHECK(Game.PlayUntil([&] { return Figures.Ask == EBattleAsk::Nothing; }, 20));
}
