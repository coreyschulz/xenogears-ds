#include "Battle/BattlePendingTouch.h"
#include "Battle/BattleProgram.h"
#include "Battle/BattleRuntime.h"
#include "Battle/BattleTouch.h"
#include "Game/CharacterLooks.h"
#include "Support/BattleReadyParty.h"
#include "Support/GameDiscs.h"
#include "Support/SteppedBattle.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

using namespace Weltall;
using Testing::FSteppedBattle;
using Testing::FSteppedBattleDisc;
using Testing::FSteppedBattleStart;

// A battle's commands by touch against the same choices made with the pad's buttons: two battles begun alike, one of each,
// must be alike to the last figure once the turn is over, and in the turns after it.

namespace
{
	constexpr auto Weak = EBattlePress::Weak;
	constexpr auto Strong = EBattlePress::Strong;
	constexpr auto Fierce = EBattlePress::Fierce;

	/** The characters by their records' numbers: one of the fists, one of the staff, the one with the guns, and the one who fights as a giant where others board. */
	constexpr uint8 Leader = 0;
	constexpr uint8 Caster = 1;
	constexpr uint8 Gunner = 4;
	constexpr uint8 Giant = 7;
	constexpr uint8 Nobody = 0xFF;

	constexpr uint8 MostAp = Testing::ReadyPartyAp;

	/** The commands of a member's lists (FBattleContext::PartyCommandIndex, GearCommandIndex). */
	constexpr int32 FirstAbility = 22;
	constexpr int32 FirstGearAbility = 21;
	constexpr int32 FirstSpecial = 37;
	/** A targeting word's bits. */
	constexpr uint16 Reach = 0x000F;
	constexpr uint16 EnemiesSide = 0x1000;
	constexpr uint16 AnySideOrAlone = 0xF000;

	constexpr uint8 RefusalSound = 0x4F;

	void StageParty(FGameState& State, const std::array<uint8, 3>& Party, bool bInGears)
	{
		Testing::StageReadyParty(State, Party);
		for (int32 Slot = 0; Slot < 3; ++Slot)
		{
			State.SetPartySlotInGear(Slot, bInGears ? 1 : 0);
		}
	}

	/** Two enemies on foot in a forest, and two gears in a corridor. */
	FSteppedBattleStart OnFoot(std::array<uint8, 3> Party = {Leader, Caster, Nobody})
	{
		return {15, 1, [Party](FGameState& State) { StageParty(State, Party, false); }, 3, 2};
	}
	FSteppedBattleStart InGears(std::array<uint8, 3> Party = {Leader, Caster, Nobody})
	{
		return {414, 3, [Party](FGameState& State) { StageParty(State, Party, true); }, 3, 2};
	}

	/**
	 * Somebody who makes the battle's choices. Each call makes one, waiting for the battle to ask for it, and returns once the
	 * battle has it.
	 */
	class FHand
	{
	public:
		explicit FHand(FSteppedBattle& InBattle) : Battle(InBattle) {}
		virtual ~FHand() = default;

		virtual void Command(EBattleRingCommand Which) = 0;
		virtual void Press(EBattlePress Which) = 0;
		virtual void Presses(std::initializer_list<EBattlePress> Run) = 0;
		virtual void AttackTarget(uint8 Slot) = 0;
		virtual void Row(EBattleAsk List, uint8 Entry) = 0;
		virtual void ComboCell(uint8 Cell) = 0;
		virtual void ComboGo() = 0;
		virtual void Target(uint8 Slot) = 0;
		virtual void Cancel(EBattleAsk From) = 0;

		const FBattleContext& Context() { return Battle.Runtime().Context(); }

	protected:
		FSteppedBattle& Battle;
	};

	/** By the pad's buttons, as a player presses them (the USA release's). */
	class FThumb final : public FHand
	{
	public:
		using FHand::FHand;

		void Command(EBattleRingCommand Which) override
		{
			Steer(EBattleAsk::Ring, {Toward(Which)}, [&] { return IsOn(Which); });
			Battle.Tap(EPadButton::Cross);
		}
		void Press(EBattlePress Which) override
		{
			WaitFor(EBattleAsk::Attack);
			Battle.Tap(Which == Weak ? EPadButton::Triangle : Which == Strong ? EPadButton::Square : EPadButton::Cross);
		}
		void Presses(std::initializer_list<EBattlePress> Run) override
		{
			for (const EBattlePress Which : Run)
			{
				Press(Which);
			}
		}
		void AttackTarget(uint8 Slot) override
		{
			Steer(EBattleAsk::Attack, {EPadButton::Right, EPadButton::Down, EPadButton::Left, EPadButton::Up}, [&] { return Context().Party.Cursor == Slot; });
		}
		void Row(EBattleAsk List, uint8 Entry) override
		{
			const auto Cursor = [&] {
				const FBattleListMenu& Menu = Context().Party.List;
				return List == EBattleAsk::Specials ? Menu.Cell : Menu.Cell + Menu.TopRow * 2;
			};
			const bool bSpecials = List == EBattleAsk::Specials;
			Walk(List, [&] { return Entry - Cursor(); }, bSpecials ? EPadButton::Down : EPadButton::Right, bSpecials ? EPadButton::Up : EPadButton::Left);
			Battle.Tap(EPadButton::Cross);
		}
		void ComboCell(uint8 Cell) override
		{
			Walk(EBattleAsk::Combo, [&] { return Cell - Context().Party.Combo.Cursor; }, EPadButton::Right, EPadButton::Left);
			Battle.Tap(EPadButton::Cross);
		}
		void ComboGo() override { ComboCell(7); }
		void Target(uint8 Slot) override
		{
			Steer(EBattleAsk::Target, {EPadButton::Right, EPadButton::Down, EPadButton::Left, EPadButton::Up}, [&] {
				return (Context().Party.Select.Word & Reach) != 0 || Context().Targeting.Target == Slot;
			});
			Battle.Tap(EPadButton::Cross);
		}
		void Cancel(EBattleAsk From) override
		{
			WaitFor(From);
			Battle.Tap(EPadButton::Circle);
		}

	private:
		void WaitFor(EBattleAsk Ask)
		{
			Battle.RunUntil([&] { return BattleAskOf(Context()) == Ask && BattleListens(Context()); });
		}
		/** Forward or back by a cell at a time, the Ether list taking some frames to scroll, until none are left between. */
		void Walk(EBattleAsk Ask, const std::function<int32()>& Between, EPadButton Forward, EPadButton Back)
		{
			WaitFor(Ask);
			for (int32 Tries = 0; Between() != 0; ++Tries)
			{
				REQUIRE(Tries < 60);
				Battle.Tap(Between() > 0 ? Forward : Back);
				Battle.RunUntil([&] { return Context().Party.ListScrollWay == 0; });
			}
		}
		/** Each of Ways in turn until the cursor is where it should be. */
		void Steer(EBattleAsk Ask, std::initializer_list<EPadButton> Ways, const std::function<bool()>& IsThere)
		{
			WaitFor(Ask);
			for (std::size_t Tries = 0; !IsThere(); ++Tries)
			{
				REQUIRE(Tries < 24);
				Battle.Tap(Ways.begin()[Tries % Ways.size()]);
				WaitFor(Ask);
			}
		}
		/** Each way on the two rings has two commands, of which a press more reaches the other. */
		static EPadButton Toward(EBattleRingCommand Which)
		{
			switch (Which)
			{
			case EBattleRingCommand::Attack:
			case EBattleRingCommand::Combo:
			case EBattleRingCommand::Booster: return EPadButton::Right;
			case EBattleRingCommand::Item: return EPadButton::Down;
			case EBattleRingCommand::Guard:
			case EBattleRingCommand::Charge:
			case EBattleRingCommand::Escape: return EPadButton::Left;
			case EBattleRingCommand::Ether:
			case EBattleRingCommand::Board:
			case EBattleRingCommand::Special: return EPadButton::Up;
			}
			return EPadButton::Cross;
		}
		bool IsOn(EBattleRingCommand Which)
		{
			// The menu's states with the cursor on each command, by EBattleRingCommand, on foot and in a gear.
			constexpr std::array<uint8, 10> Foot{1, 2, 3, 4, 7, 9, 10, 0, 0, 0};
			constexpr std::array<uint8, 10> Gear{0x10, 0x11, 0, 0x13, 0, 0x17, 0, 0x12, 0x15, 0x18};
			const FBattlePartyInput& Party = Context().Party;
			return Party.MenuState == (Context().ApRecords[Party.Actor].InGear == 0 ? Foot : Gear)[static_cast<std::size_t>(Which)];
		}
	};

	/** By touches. */
	class FFinger final : public FHand
	{
	public:
		using FHand::FHand;

		void Command(EBattleRingCommand Which) override { Give(EBattleAsk::Ring, FBattleTouch::Command(Which)); }
		void Press(EBattlePress Which) override { Give(EBattleAsk::Attack, FBattleTouch::Press(Which)); }
		void Presses(std::initializer_list<EBattlePress> Run) override { Give(EBattleAsk::Attack, FBattleTouch::Presses({Run.begin(), Run.size()})); }
		void AttackTarget(uint8 Slot) override { Give(EBattleAsk::Attack, FBattleTouch::AttackTarget(Slot)); }
		void Row(EBattleAsk List, uint8 Entry) override { Give(List, FBattleTouch::Row(List, Entry)); }
		void ComboCell(uint8 Cell) override { Give(EBattleAsk::Combo, FBattleTouch::ComboCell(Cell)); }
		void ComboGo() override { Give(EBattleAsk::Combo, FBattleTouch::ComboGo()); }
		void Target(uint8 Slot) override { Give(EBattleAsk::Target, FBattleTouch::Target(Slot)); }
		void Cancel(EBattleAsk From) override { Give(From, FBattleTouch::Cancel(From)); }

	private:
		/** Given as soon as the battle asks, before it listens where it does not yet, and waited for until it is carried out. */
		void Give(EBattleAsk Ask, const FBattleTouch& Touch)
		{
			Battle.RunUntil([&] { return BattleAskOf(Context()) == Ask; });
			REQUIRE(Battle.Runtime().Touch(Touch));
			Battle.RunUntil([&] { return !Battle.Runtime().PendingTouch().IsWaiting(); }, FBattlePendingTouch::MostFrames * FBattleTouch::MostPresses);
		}
	};

	/** What a choice is expected to have done, for the member in Slot, from before the turn to after it. */
	using FExpected = std::function<void(const FBattleContext& Before, const FBattleContext& After, uint8 Slot)>;

	struct FScenario
	{
		FSteppedBattleStart Start;
		/** Changes the battle once it is set up. */
		std::function<void(FBattleContext&)> Prepare;
		std::function<void(FHand&)> Choices;
		FExpected Expected;
	};

	void ToRing(FSteppedBattle& Battle)
	{
		Battle.RunUntil([&] { return BattleAskOf(Battle.Runtime().Context()) == EBattleAsk::Ring || Battle.Runtime().HasEnded(); }, 3000);
	}

	void ToTurnsEnd(FSteppedBattle& Battle)
	{
		Battle.RunUntil([&] { return !Battle.Runtime().Context().Turn.bRunning; }, 3000);
	}

	/** The scenario played by each hand from the same beginning: both battles alike after its turn, and after some more on guard. */
	void CheckAlike(const FSteppedBattleDisc& Disc, const FScenario& Scenario)
	{
		FSteppedBattle ByButtons(Disc, Scenario.Start);
		FSteppedBattle ByTouch(Disc, Scenario.Start);
		FThumb Thumb(ByButtons);
		FFinger Finger(ByTouch);
		for (FSteppedBattle* const Battle : {&ByButtons, &ByTouch})
		{
			Testing::StageLastingEnemies(Battle->Context());
			if (Scenario.Prepare)
			{
				Scenario.Prepare(Battle->Context());
			}
			ToRing(*Battle);
		}
		REQUIRE(BattleAskOf(ByTouch.Context()) == EBattleAsk::Ring);
		REQUIRE(ByButtons.Digest() == ByTouch.Digest());
		const auto Before = std::make_unique<FBattleContext>(ByTouch.Context());

		Scenario.Choices(Thumb);
		ToTurnsEnd(ByButtons);
		Scenario.Choices(Finger);
		ToTurnsEnd(ByTouch);
		Scenario.Expected(*Before, ByTouch.Context(), Before->Party.Actor);
		CHECK(ByButtons.Digest() == ByTouch.Digest());
		for (int32 Turn = 0; Turn < 3 && !ByTouch.Runtime().HasEnded(); ++Turn)
		{
			for (FHand* const Hand : std::initializer_list<FHand*>{&Thumb, &Finger})
			{
				FSteppedBattle& Battle = Hand == &Thumb ? ByButtons : ByTouch;
				ToRing(Battle);
				if (!Battle.Runtime().HasEnded())
				{
					Hand->Command(Battle.Context().ApRecords[Battle.Context().Party.Actor].InGear == 0 ? EBattleRingCommand::Guard : EBattleRingCommand::Charge);
					ToTurnsEnd(Battle);
				}
			}
			INFO("turn " << Turn << " after it");
			CHECK(ByButtons.Digest() == ByTouch.Digest());
		}
	}

	/** The HP that the blows of the enemies' side are taken from. */
	int32 EnemyHp(const FBattleContext& Context, std::size_t Slot)
	{
		const FBattleCombatant& Enemy = Context.Combatants[Slot];
		return Context.Slots[Slot].InGear != 0 ? static_cast<int32>(Enemy.GearPart.Hp) : Enemy.Hp;
	}

	int32 EnemiesHp(const FBattleContext& Context)
	{
		int32 Sum = 0;
		for (std::size_t Slot = FBattleContext::PartySlotCount; Slot < FBattleContext::SlotCount; ++Slot)
		{
			Sum += Context.InBattle[Slot] ? EnemyHp(Context, Slot) : 0;
		}
		return Sum;
	}

	/** The first entry of the acting member's Ether list whose targeting fits, with a cost. */
	uint8 EtherEntry(const FBattleContext& Context, uint16 Mask, uint16 Wanted)
	{
		const uint8 Slot = Context.Party.Actor;
		for (int32 Entry = 0; Entry < 16; ++Entry)
		{
			const std::size_t At = Context.ApRecords[Slot].InGear == 0 ? FBattleContext::PartyCommandIndex(Slot, FirstAbility + Entry)
																	   : FBattleContext::GearCommandIndex(Slot, FirstGearAbility + Entry);
			const FBattleCommand& Command = Context.Commands[At];
			if (Command.Power != 0 && Command.EpCost != 0 && Command.EpCost <= Context.Combatants[Slot].Ep && (Command.Targeting & Mask) == Wanted)
			{
				return static_cast<uint8>(Entry);
			}
		}
		FAIL("no such Ether");
		return 0;
	}
}

TEST_CASE("On foot each command by touch does what it does by buttons, and leaves the same battle", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FSteppedBattleDisc Files(*Disc);
	FScenario Scenario;
	Scenario.Start = OnFoot();

	SECTION("presses until the AP are used up")
	{
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Attack);
			Hand.Press(Weak);
			Hand.Press(Strong);
			Hand.Press(Strong);
			Hand.Press(Strong);
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			CHECK(After.Party.ApLeft == 0);
			CHECK(After.ApRecords[Slot].StoredAp == 0);
			CHECK(EnemiesHp(After) < EnemiesHp(Before));
		};
	}
	SECTION("a whole Deathblow at once")
	{
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Attack);
			Hand.Presses({Weak, Weak, Fierce});
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			CHECK(After.Party.ApLeft == MostAp - 5);
			CHECK(After.ApRecords[Slot].StoredAp == MostAp - 5);
			CHECK(After.CurrentAttack > 7);
			CHECK(EnemiesHp(After) < EnemiesHp(Before));
		};
	}
	SECTION("the other enemy")
	{
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Attack);
			const FBattleContext& Context = Hand.Context();
			const uint8 Other = Context.SlotTargets[Context.Party.Actor] == 3 ? 4 : 3;
			Hand.AttackTarget(Other);
			Hand.Presses({Strong, Fierce});
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			const std::size_t First = Before.SlotTargets[Slot];
			const std::size_t Other = First == 3 ? 4 : 3;
			CHECK(EnemyHp(After, First) == EnemyHp(Before, First));
			CHECK(EnemyHp(After, Other) < EnemyHp(Before, Other));
		};
	}
	SECTION("a blow, then no more")
	{
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Attack);
			Hand.Press(Weak);
			Hand.Cancel(EBattleAsk::Attack);
		};
		Scenario.Expected = [](const FBattleContext&, const FBattleContext& After, uint8 Slot) { CHECK(After.ApRecords[Slot].StoredAp == MostAp - 1); };
	}
	SECTION("the attack left again, then on guard")
	{
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Attack);
			Hand.Cancel(EBattleAsk::Attack);
			Hand.Command(EBattleRingCommand::Guard);
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			CHECK((After.Combatants[Slot].BattleFlags & BattleFlags::Defending) != 0);
			CHECK(EnemiesHp(After) == EnemiesHp(Before));
			CHECK(After.ApRecords[Slot].StoredAp == 0);
		};
	}
	SECTION("an Ether at one enemy")
	{
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Ether);
			Hand.Row(EBattleAsk::EtherList, EtherEntry(Hand.Context(), AnySideOrAlone | Reach, EnemiesSide));
			Hand.Target(4);
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			CHECK(After.Combatants[Slot].Ep < Before.Combatants[Slot].Ep);
			CHECK(EnemyHp(After, 3) == EnemyHp(Before, 3));
			CHECK(EnemyHp(After, 4) < EnemyHp(Before, 4));
		};
	}
	SECTION("an Ether at all who stand together, by any of them")
	{
		Scenario.Start = OnFoot({Caster, Nobody, Nobody});
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Ether);
			Hand.Row(EBattleAsk::EtherList, EtherEntry(Hand.Context(), AnySideOrAlone | Reach, EnemiesSide | 2));
			Hand.Target(Hand.Context().Targeting.Target);
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8) { CHECK(EnemiesHp(After) < EnemiesHp(Before)); };
	}
	SECTION("an Ether at every enemy, by any of them")
	{
		Scenario.Start = OnFoot({Caster, Nobody, Nobody});
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Ether);
			Hand.Row(EBattleAsk::EtherList, EtherEntry(Hand.Context(), AnySideOrAlone | Reach, EnemiesSide | 1));
			Hand.Target(4);
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8) {
			CHECK(EnemyHp(After, 3) < EnemyHp(Before, 3));
			CHECK(EnemyHp(After, 4) < EnemyHp(Before, 4));
		};
	}
	SECTION("the lists left again, one after the other, and out of the target's choice")
	{
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Ether);
			Hand.Cancel(EBattleAsk::EtherList);
			Hand.Command(EBattleRingCommand::Item);
			Hand.Row(EBattleAsk::ItemList, 1);
			Hand.Cancel(EBattleAsk::Target);
			Hand.Cancel(EBattleAsk::ItemList);
			Hand.Command(EBattleRingCommand::Guard);
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			CHECK(After.Combatants[Slot].Ep == Before.Combatants[Slot].Ep);
			CHECK(After.ListedCounts == Before.ListedCounts);
			CHECK((After.Combatants[Slot].BattleFlags & BattleFlags::Defending) != 0);
		};
	}
	SECTION("an item for another member")
	{
		Scenario.Prepare = [](FBattleContext& Context) { Context.Combatants[0].Hp = Context.Combatants[1].Hp = 100; };
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Item);
			Hand.Row(EBattleAsk::ItemList, 0);
			Hand.Target(Hand.Context().Party.Actor == 0 ? 1 : 0);
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			const std::size_t Other = Slot == 0 ? 1 : 0;
			CHECK(After.ListedCounts[0] == Before.ListedCounts[0] - 1);
			CHECK(After.Combatants[Other].Hp > 100);
			CHECK(After.Combatants[Slot].Hp == 100);
		};
	}
	SECTION("an item far down its list")
	{
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Item);
			const FBattleContext& Context = Hand.Context();
			uint8 Last = 0;
			for (std::size_t Entry = 0; Entry < Context.ListedItems.size(); ++Entry)
			{
				Last = Context.ListedItems[Entry] != 0 ? static_cast<uint8>(Entry) : Last;
			}
			REQUIRE(Last > 16);
			Hand.Row(EBattleAsk::ItemList, Last);
			Hand.Cancel(EBattleAsk::Target);
			Hand.Row(EBattleAsk::ItemList, 0);
			Hand.Target(Context.Party.Actor);
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8) { CHECK(After.ListedCounts[0] == Before.ListedCounts[0] - 1); };
	}
	SECTION("the stored AP's Deathblows, one of them taken back")
	{
		Scenario.Prepare = [](FBattleContext& Context) { Context.ApRecords[0].StoredAp = Context.ApRecords[1].StoredAp = 28; };
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Combo);
			Hand.ComboCell(1);
			Hand.ComboCell(4);
			Hand.Cancel(EBattleAsk::Combo);
			Hand.ComboCell(0);
			Hand.ComboCell(2);
			Hand.ComboGo();
			Hand.Target(4);
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			CHECK(After.ApRecords[Slot].StoredAp < Before.ApRecords[Slot].StoredAp);
			CHECK(std::vector<uint8>(After.Party.ComboCells.begin(), After.Party.ComboCells.begin() + 4) == std::vector<uint8>{1, 0, 2, 0xFF});
			CHECK(EnemyHp(After, 3) == EnemyHp(Before, 3));
			CHECK(EnemyHp(After, 4) < EnemyHp(Before, 4));
		};
	}
	SECTION("a try to escape")
	{
		Scenario.Choices = [](FHand& Hand) { Hand.Command(EBattleRingCommand::Escape); };
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8) { CHECK(EnemiesHp(After) == EnemiesHp(Before)); };
	}
	SECTION("into the gear")
	{
		Scenario.Choices = [](FHand& Hand) { Hand.Command(EBattleRingCommand::Board); };
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			CHECK(Before.ApRecords[Slot].InGear == 0);
			CHECK(After.ApRecords[Slot].InGear != 0);
		};
	}
	CheckAlike(Files, Scenario);
}

TEST_CASE("The member with the guns fires them by touch as by buttons, before their ammunition's window is open", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FSteppedBattleDisc Files(*Disc);
	FScenario Scenario;
	Scenario.Start = OnFoot({Gunner, Nobody, Nobody});
	const auto Stage = Scenario.Start.Stage;
	Scenario.Start.Stage = [Stage](FGameState& State) {
		constexpr std::size_t AmmunitionCounts = 0x2286;
		constexpr std::size_t Kinds = 16;
		Stage(State);
		std::fill_n(State.Block().begin() + AmmunitionCounts, Kinds, uint8{9});
	};
	Scenario.Choices = [](FHand& Hand) {
		Hand.Command(EBattleRingCommand::Attack);
		Hand.Cancel(EBattleAsk::Attack);
		Hand.Command(EBattleRingCommand::Attack);
		Hand.Presses({Weak, Fierce});
	};
	Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
		CHECK(After.ApRecords[Slot].StoredAp == MostAp - 4);
		CHECK(EnemiesHp(After) < EnemiesHp(Before));
	};
	CheckAlike(Files, Scenario);
}

TEST_CASE("Any press of the first member's other look is a whole combo by touch as by buttons", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FSteppedBattleDisc Files(*Disc);
	FScenario Scenario;
	Scenario.Start = OnFoot({Leader, Nobody, Nobody});
	const auto Stage = Scenario.Start.Stage;
	Scenario.Start.Stage = [Stage](FGameState& State) {
		Stage(State);
		FCharacterLooks Looks;
		REQUIRE(Looks.Switch(Leader));
		State.SetCharacterLooks(Looks);
	};
	const EBattlePress Which = GENERATE(Weak, Strong, Fierce);
	Scenario.Choices = [Which](FHand& Hand) {
		Hand.Command(EBattleRingCommand::Attack);
		Hand.Press(Which);
	};
	Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
		CHECK(After.Party.ApLeft == 0);
		CHECK(After.ApRecords[Slot].StoredAp == 0);
		CHECK(EnemiesHp(After) < EnemiesHp(Before));
	};
	CheckAlike(Files, Scenario);
}

TEST_CASE("The member who fights as a giant does by touch what the buttons do, in a gear's menus but without its fuel", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FSteppedBattleDisc Files(*Disc);
	FScenario Scenario;
	Scenario.Start = InGears({Giant, Nobody, Nobody});

	SECTION("a blow at the other enemy")
	{
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Attack);
			const FBattleContext& Context = Hand.Context();
			Hand.AttackTarget(Context.SlotTargets[Context.Party.Actor] == 3 ? 4 : 3);
			Hand.Press(Fierce);
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			CHECK(After.Combatants[Slot].IsInGear());
			CHECK(After.Combatants[Slot].GearPart.Fuel == 0);
			const std::size_t First = Before.SlotTargets[Slot];
			CHECK(EnemyHp(After, First) == EnemyHp(Before, First));
			CHECK(EnemiesHp(After) < EnemiesHp(Before));
		};
	}
	SECTION("on guard")
	{
		Scenario.Choices = [](FHand& Hand) { Hand.Command(EBattleRingCommand::Charge); };
		Scenario.Expected = [](const FBattleContext&, const FBattleContext& After, uint8 Slot) {
			CHECK((After.Combatants[Slot].BattleFlags & BattleFlags::Defending) != 0);
			CHECK(After.Combatants[Slot].GearPart.Fuel == 0);
		};
	}
	SECTION("an Ether")
	{
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Ether);
			Hand.Row(EBattleAsk::EtherList, EtherEntry(Hand.Context(), AnySideOrAlone | Reach, 0));
			Hand.Target(Hand.Context().Party.Actor);
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) { CHECK(After.Combatants[Slot].Ep < Before.Combatants[Slot].Ep); };
	}
	CheckAlike(Files, Scenario);
}

TEST_CASE("By the rebalanced rules too a touch does what the buttons do", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FSteppedBattleDisc Files(*Disc);
	FScenario Scenario;
	Scenario.Start = OnFoot();
	Scenario.Prepare = [](FBattleContext& Context) { Context.Balance.BattleRules = EBattleRules::Rebalanced; };

	SECTION("a whole Deathblow at once")
	{
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Attack);
			Hand.Presses({Weak, Weak, Fierce});
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			CHECK(After.ApRecords[Slot].StoredAp == MostAp - 5);
			CHECK(EnemiesHp(After) < EnemiesHp(Before));
		};
	}
	SECTION("on guard, which keeps the AP back")
	{
		Scenario.Choices = [](FHand& Hand) { Hand.Command(EBattleRingCommand::Guard); };
		Scenario.Expected = [](const FBattleContext&, const FBattleContext& After, uint8 Slot) {
			CHECK((After.Combatants[Slot].BattleFlags & BattleFlags::Defending) != 0);
			CHECK(After.ApRecords[Slot].StoredAp == MostAp);
		};
	}
	SECTION("an item")
	{
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Item);
			Hand.Row(EBattleAsk::ItemList, 0);
			Hand.Target(Hand.Context().Party.Actor);
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8) { CHECK(After.ListedCounts[0] == Before.ListedCounts[0] - 1); };
	}
	SECTION("the Booster, which the gear then has for good")
	{
		Scenario.Start = InGears();
		Scenario.Choices = [](FHand& Hand) { Hand.Command(EBattleRingCommand::Booster); };
		Scenario.Expected = [](const FBattleContext&, const FBattleContext& After, uint8 Slot) {
			constexpr uint16 Booster = 0x8000;
			CHECK((After.Combatants[Slot].GearPart.PermanentBuffs & Booster) != 0);
			CHECK((After.Combatants[Slot].GearPart.Buffs & Booster) == 0);
		};
	}
	SECTION("a gear's Ether")
	{
		Scenario.Start = InGears();
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Ether);
			Hand.Row(EBattleAsk::EtherList, EtherEntry(Hand.Context(), AnySideOrAlone | Reach, EnemiesSide));
			Hand.Target(4);
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			CHECK(After.Combatants[Slot].Ep < Before.Combatants[Slot].Ep);
			CHECK(EnemyHp(After, 4) < EnemyHp(Before, 4));
		};
	}
	CheckAlike(Files, Scenario);
}

TEST_CASE("In a gear each command by touch does what it does by buttons, and leaves the same battle", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FSteppedBattleDisc Files(*Disc);
	FScenario Scenario;
	Scenario.Start = InGears();
	const auto SpendsFuel = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
		CHECK(After.Combatants[Slot].GearPart.Fuel < Before.Combatants[Slot].GearPart.Fuel);
		CHECK(EnemiesHp(After) < EnemiesHp(Before));
	};

	SECTION("one press, which ends the turn at the lowest level")
	{
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Attack);
			Hand.Press(Strong);
		};
		Scenario.Expected = SpendsFuel;
	}
	SECTION("a Deathblow of the third level at the other enemy")
	{
		Scenario.Prepare = [](FBattleContext& Context) { Context.Combatants[0].AttackLevel = Context.Combatants[1].AttackLevel = 3; };
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Attack);
			const FBattleContext& Context = Hand.Context();
			Hand.AttackTarget(Context.SlotTargets[Context.Party.Actor] == 3 ? 4 : 3);
			Hand.Presses({Fierce, Strong});
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			const std::size_t First = Before.SlotTargets[Slot];
			CHECK(After.Combatants[Slot].GearPart.Fuel < Before.Combatants[Slot].GearPart.Fuel);
			CHECK(EnemyHp(After, First) == EnemyHp(Before, First));
			CHECK(EnemiesHp(After) < EnemiesHp(Before));
			CHECK(After.Combatants[Slot].AttackLevel < 3);
		};
	}
	SECTION("one press of two, then no more")
	{
		Scenario.Prepare = [](FBattleContext& Context) { Context.Combatants[0].AttackLevel = Context.Combatants[1].AttackLevel = 2; };
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Attack);
			Hand.Press(Weak);
			Hand.Cancel(EBattleAsk::Attack);
		};
		Scenario.Expected = SpendsFuel;
	}
	SECTION("in Infinity")
	{
		Scenario.Prepare = [](FBattleContext& Context) {
			constexpr std::size_t InfinityCounter = 6;
			for (const std::size_t Slot : {0u, 1u})
			{
				Context.Combatants[Slot].AttackLevel = 4;
				Context.Combatants[Slot].Durations[InfinityCounter] = 3;
			}
		};
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Attack);
			Hand.Press(Strong);
		};
		Scenario.Expected = SpendsFuel;
	}
	SECTION("the attack left again, then the fuel")
	{
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Attack);
			Hand.Cancel(EBattleAsk::Attack);
			Hand.Command(EBattleRingCommand::Charge);
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			CHECK(After.Combatants[Slot].GearPart.Fuel > Before.Combatants[Slot].GearPart.Fuel);
			CHECK((After.Combatants[Slot].BattleFlags & BattleFlags::Defending) != 0);
		};
	}
	SECTION("the Booster")
	{
		Scenario.Choices = [](FHand& Hand) { Hand.Command(EBattleRingCommand::Booster); };
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			constexpr uint16 Booster = 0x8000;
			CHECK((Before.Combatants[Slot].GearPart.Buffs & Booster) == 0);
			CHECK((After.Combatants[Slot].GearPart.Buffs & Booster) != 0);
		};
	}
	SECTION("an Ether at one enemy")
	{
		Scenario.Choices = [](FHand& Hand) {
			Hand.Command(EBattleRingCommand::Ether);
			Hand.Row(EBattleAsk::EtherList, EtherEntry(Hand.Context(), AnySideOrAlone | Reach, EnemiesSide));
			Hand.Target(4);
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			CHECK(After.Combatants[Slot].Ep < Before.Combatants[Slot].Ep);
			CHECK(EnemyHp(After, 3) == EnemyHp(Before, 3));
		};
	}
	SECTION("a Special of the gear's")
	{
		Scenario.Start = InGears({Leader, Nobody, Nobody});
		Scenario.Choices = [](FHand& Hand) {
			constexpr int32 AtOneEnemy = 2;
			REQUIRE(Hand.Context().Commands[FBattleContext::GearCommandIndex(0, FirstSpecial + AtOneEnemy)].Targeting == EnemiesSide);
			Hand.Command(EBattleRingCommand::Special);
			Hand.Row(EBattleAsk::Specials, AtOneEnemy);
			Hand.Target(4);
		};
		Scenario.Expected = [SpendsFuel](const FBattleContext& Before, const FBattleContext& After, uint8 Slot) {
			SpendsFuel(Before, After, Slot);
			CHECK(EnemyHp(After, 3) == EnemyHp(Before, 3));
		};
	}
	SECTION("an item for the gear itself")
	{
		// The twenty-first item, which is for whoever uses it.
		constexpr uint8 ForOneself = 20;
		Scenario.Choices = [](FHand& Hand) {
			REQUIRE(Hand.Context().Items[Hand.Context().ListedItems[ForOneself]].Targeting == 0x4000);
			Hand.Command(EBattleRingCommand::Item);
			Hand.Row(EBattleAsk::ItemList, ForOneself);
			Hand.Target(Hand.Context().Party.Actor);
		};
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8) { CHECK(EnemiesHp(After) == EnemiesHp(Before)); };
	}
	SECTION("a try to escape")
	{
		Scenario.Choices = [](FHand& Hand) { Hand.Command(EBattleRingCommand::Escape); };
		Scenario.Expected = [](const FBattleContext& Before, const FBattleContext& After, uint8) { CHECK(EnemiesHp(After) == EnemiesHp(Before)); };
	}
	CheckAlike(Files, Scenario);
}

namespace
{
	/** A battle at its first ring, nobody in it to fall. */
	std::unique_ptr<FSteppedBattle> AtRing(const FSteppedBattleDisc& Files, const FSteppedBattleStart& Start, const std::function<void(FBattleContext&)>& Prepare = {})
	{
		auto Battle = std::make_unique<FSteppedBattle>(Files, Start);
		Testing::StageLastingEnemies(Battle->Context());
		if (Prepare)
		{
			Prepare(Battle->Context());
		}
		Battle->RunUntil([&] { return BattleAskOf(Battle->Context()) == EBattleAsk::Ring && BattleListens(Battle->Context()); }, 3000);
		Battle->TakeSounds();
		return Battle;
	}

	void UntilAsked(FSteppedBattle& Battle, EBattleAsk Ask, bool bListening = false)
	{
		Battle.RunUntil([&] { return BattleAskOf(Battle.Context()) == Ask && (!bListening || BattleListens(Battle.Context())); });
	}

	void UntilDone(FSteppedBattle& Battle)
	{
		Battle.RunUntil([&] { return !Battle.Runtime().PendingTouch().IsWaiting(); });
	}

	int64 Refusals(const std::vector<uint8>& Sounds) { return std::count(Sounds.begin(), Sounds.end(), RefusalSound); }
}

TEST_CASE("A command that is switched off is refused aloud, one the member has not is not taken, and neither changes the battle", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FSteppedBattleDisc Files(*Disc);
	using enum EBattleRingCommand;
	const auto SwitchOff = [](FBattleContext& Context) { Context.Combatants[0].DisabledCommands = Context.Combatants[1].DisabledCommands = 0xFFFF; };
	const auto Check = [&](const FSteppedBattleStart& Start, std::initializer_list<EBattleRingCommand> SwitchedOff, std::initializer_list<EBattleRingCommand> Others,
						   EBattleRingCommand Always) {
		const auto Battle = AtRing(Files, Start, SwitchOff);
		const std::string Before = Battle->Digest();
		const uint8 State = Battle->Context().Party.MenuState;
		for (const EBattleRingCommand Which : SwitchedOff)
		{
			INFO(static_cast<int32>(Which));
			CHECK_FALSE(Battle->Runtime().Touch(FBattleTouch::Command(Which)));
			CHECK(Refusals(Battle->TakeSounds()) == 1);
		}
		for (const EBattleRingCommand Which : Others)
		{
			INFO(static_cast<int32>(Which));
			CHECK_FALSE(Battle->Runtime().Touch(FBattleTouch::Command(Which)));
			CHECK(Battle->TakeSounds().empty());
		}
		CHECK_FALSE(Battle->Runtime().Touch(FBattleTouch::Cancel(EBattleAsk::Ring)));
		CHECK_FALSE(Battle->Runtime().PendingTouch().IsWaiting());
		Battle->Frame();
		Battle->Frame();
		CHECK(Battle->Context().Party.MenuState == State);
		CHECK(Battle->Digest() == Before);
		// What nothing switches off still goes.
		CHECK(Battle->Runtime().Touch(FBattleTouch::Command(Always)));
		UntilDone(*Battle);
		ToTurnsEnd(*Battle);
	};
	Check(OnFoot(), {Attack, Item, Ether, Combo, Escape, Board}, {Charge, Booster, Special}, Guard);
	Check(InGears(), {Attack, Item, Ether, Booster, Escape, Special}, {Guard, Combo, Board}, Charge);

	// A giant has neither of these two, whatever else is on.
	const auto Battle = AtRing(Files, InGears({Giant, Nobody, Nobody}));
	for (const EBattleRingCommand Which : {Booster, Special})
	{
		INFO(static_cast<int32>(Which));
		CHECK_FALSE(Battle->Runtime().Touch(FBattleTouch::Command(Which)));
		CHECK(Refusals(Battle->TakeSounds()) == 1);
	}
	CHECK(Battle->Runtime().Touch(FBattleTouch::Command(Item)));
}

TEST_CASE("Presses past the AP are refused as they are asked for, and the ones before them stay", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FSteppedBattleDisc Files(*Disc);
	const auto Battle = AtRing(Files, OnFoot(), [](FBattleContext& Context) { Context.ApRecords[0].ApPerTurn = Context.ApRecords[1].ApPerTurn = 3; });
	FBattleRuntime& Runtime = Battle->Runtime();
	const FBattlePartyInput& Party = Battle->Context().Party;
	REQUIRE(Runtime.Touch(FBattleTouch::Command(EBattleRingCommand::Attack)));
	UntilAsked(*Battle, EBattleAsk::Attack);
	Battle->TakeSounds();
	constexpr std::array Dear{Strong, Fierce};
	CHECK_FALSE(Runtime.Touch(FBattleTouch::Presses(Dear)));
	CHECK(Refusals(Battle->TakeSounds()) == 1);
	CHECK_FALSE(Runtime.Touch(FBattleTouch::Presses({})));
	CHECK_FALSE(Runtime.PendingTouch().IsWaiting());
	CHECK(Runtime.Touch(FBattleTouch::Press(Strong)));
	CHECK_FALSE(Runtime.Touch(FBattleTouch::Press(Strong)));
	CHECK(Refusals(Battle->TakeSounds()) == 1);
	CHECK(Runtime.PendingTouch().PressesLeft() == 1);
	UntilDone(*Battle);
	UntilAsked(*Battle, EBattleAsk::Attack, true);
	CHECK(Party.ButtonCount == 1);
	CHECK(Party.ApLeft == 1);
	// The last AP, and nothing asks for more.
	CHECK(Runtime.Touch(FBattleTouch::Press(Weak)));
	UntilDone(*Battle);
	Battle->RunUntil([&] { return BattleAskOf(Battle->Context()) != EBattleAsk::Attack; });
	CHECK(Party.ApLeft == 0);
	CHECK_FALSE(Runtime.Touch(FBattleTouch::Press(Weak)));
}

TEST_CASE("A row that cannot be paid for is refused by the game with its cursor on it, and one only pointed at is not chosen", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FSteppedBattleDisc Files(*Disc);
	const auto Battle = AtRing(Files, OnFoot({Leader, Nobody, Nobody}), [](FBattleContext& Context) { Context.Combatants[0].Ep = 3; });
	FBattleRuntime& Runtime = Battle->Runtime();
	const FBattleContext& Context = Battle->Context();
	REQUIRE(Runtime.Touch(FBattleTouch::Command(EBattleRingCommand::Ether)));
	UntilAsked(*Battle, EBattleAsk::EtherList);
	// The list is still opening: the touch waits for it.
	REQUIRE_FALSE(BattleListens(Context));
	constexpr uint8 TooDear = 6;
	REQUIRE(Context.Commands[FBattleContext::PartyCommandIndex(0, FirstAbility + TooDear)].EpCost > 3);
	Battle->TakeSounds();
	REQUIRE(Runtime.Touch(FBattleTouch::Row(EBattleAsk::EtherList, TooDear)));
	UntilDone(*Battle);
	CHECK(Refusals(Battle->TakeSounds()) == 1);
	CHECK(BattleAskOf(Context) == EBattleAsk::EtherList);
	CHECK(Context.Party.List.Cell + Context.Party.List.TopRow * 2 == TooDear);
	CHECK(Context.Combatants[0].Ep == 3);

	REQUIRE(Runtime.Touch(FBattleTouch::PointAtRow(EBattleAsk::EtherList, 15)));
	UntilDone(*Battle);
	Battle->Frame();
	CHECK(BattleAskOf(Context) == EBattleAsk::EtherList);
	CHECK(Context.Party.List.Cell + Context.Party.List.TopRow * 2 == 15);
	CHECK(Refusals(Battle->TakeSounds()) == 0);
	// No such row, and another list's.
	CHECK_FALSE(Runtime.Touch(FBattleTouch::Row(EBattleAsk::EtherList, 16)));
	CHECK_FALSE(Runtime.Touch(FBattleTouch::Row(EBattleAsk::ItemList, 0)));
	CHECK_FALSE(Runtime.Touch(FBattleTouch::Row(EBattleAsk::Combo, 0)));

	REQUIRE(Runtime.Touch(FBattleTouch::Row(EBattleAsk::EtherList, 0)));
	UntilDone(*Battle);
	REQUIRE(BattleAskOf(Context) == EBattleAsk::Target);
	// A member cannot be the target of what is for an enemy, nor somebody who is not there.
	Battle->TakeSounds();
	CHECK_FALSE(Runtime.Touch(FBattleTouch::Target(0)));
	CHECK_FALSE(Runtime.Touch(FBattleTouch::Target(9)));
	CHECK_FALSE(Runtime.Touch(FBattleTouch::Target(200)));
	CHECK(Refusals(Battle->TakeSounds()) == 3);
	const uint8 Other = Context.Targeting.Target == 3 ? 4 : 3;
	REQUIRE(Runtime.Touch(FBattleTouch::PointAtTarget(Other)));
	UntilDone(*Battle);
	Battle->Frame();
	CHECK(BattleAskOf(Context) == EBattleAsk::Target);
	CHECK(Context.Targeting.Target == Other);
	CHECK(Context.Combatants[0].Ep == 3);
}

TEST_CASE("Fingers may be quicker than the battle: a target and presses given together come one after another", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FSteppedBattleDisc Files(*Disc);
	const auto Slow = AtRing(Files, OnFoot());
	const auto Quick = AtRing(Files, OnFoot());
	const uint8 Other = Slow->Context().SlotTargets[Slow->Context().Party.Actor] == 3 ? 4 : 3;
	FThumb Thumb(*Slow);
	Thumb.Command(EBattleRingCommand::Attack);
	Thumb.AttackTarget(Other);
	Thumb.Presses({Weak, Strong, Strong, Weak, Weak});
	ToTurnsEnd(*Slow);

	FBattleRuntime& Runtime = Quick->Runtime();
	REQUIRE(Runtime.Touch(FBattleTouch::Command(EBattleRingCommand::Attack)));
	UntilAsked(*Quick, EBattleAsk::Attack);
	REQUIRE_FALSE(BattleListens(Quick->Context()));
	CHECK(Runtime.Touch(FBattleTouch::AttackTarget(Other)));
	for (const EBattlePress Press : {Weak, Strong, Strong, Weak, Weak})
	{
		CHECK(Runtime.Touch(FBattleTouch::Press(Press)));
	}
	CHECK(Runtime.PendingTouch().PressesLeft() == 5);
	// Whom they are for is settled now.
	CHECK_FALSE(Runtime.Touch(FBattleTouch::AttackTarget(3)));
	ToTurnsEnd(*Quick);
	CHECK(Quick->Digest() == Slow->Digest());
}

TEST_CASE("A touch is carried out within a frame or two of the battle's listening", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FSteppedBattleDisc Files(*Disc);
	const auto Battle = AtRing(Files, OnFoot());
	const FBattleContext& Context = Battle->Context();
	const auto Frames = [&](const FBattleTouch& Touch, EBattleAsk Then) {
		REQUIRE(BattleListens(Context));
		REQUIRE(Battle->Runtime().Touch(Touch));
		const int32 Taken = Battle->RunUntil([&] { return BattleAskOf(Context) == Then; });
		Battle->RunUntil([&] { return BattleListens(Context); });
		return Taken;
	};
	// The cursor goes there in one, and the choice is made in the next; from where it stands the choice is made at once.
	CHECK(Frames(FBattleTouch::Command(EBattleRingCommand::Item), EBattleAsk::ItemList) == 2);
	CHECK(Frames(FBattleTouch::Cancel(EBattleAsk::ItemList), EBattleAsk::Ring) == 1);
	CHECK(Frames(FBattleTouch::Command(EBattleRingCommand::Item), EBattleAsk::ItemList) == 1);
	CHECK(Frames(FBattleTouch::Row(EBattleAsk::ItemList, 3), EBattleAsk::Target) == 2);
	CHECK(Frames(FBattleTouch::Cancel(EBattleAsk::Target), EBattleAsk::ItemList) == 1);
	CHECK(Frames(FBattleTouch::Row(EBattleAsk::ItemList, 3), EBattleAsk::Target) == 1);
}

TEST_CASE("A touch the battle has moved on from is dropped, and never comes in a later turn", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FSteppedBattleDisc Files(*Disc);

	SECTION("while somebody acts nothing is asked, and nothing is taken")
	{
		const auto Battle = AtRing(Files, OnFoot());
		FBattleRuntime& Runtime = Battle->Runtime();
		REQUIRE(Runtime.Touch(FBattleTouch::Command(EBattleRingCommand::Guard)));
		UntilDone(*Battle);
		Battle->TakeSounds();
		int32 Refused = 0;
		Battle->RunUntil(
			[&] {
				if (BattleAskOf(Battle->Context()) == EBattleAsk::Ring)
				{
					return true;
				}
				for (const FBattleTouch& Touch : {FBattleTouch::Command(EBattleRingCommand::Attack), FBattleTouch::Press(Weak), FBattleTouch::Cancel(EBattleAsk::Attack),
						 FBattleTouch::Target(3), FBattleTouch::Cancel(EBattleAsk::Nothing), FBattleTouch::Cancel(EBattleAsk::PressOn)})
				{
					Refused += Runtime.Touch(Touch) ? 0 : 1;
				}
				return false;
			},
			3000);
		CHECK(Refused > 60);
		CHECK_FALSE(Runtime.PendingTouch().IsWaiting());
		CHECK(Refusals(Battle->TakeSounds()) == 0);
	}
	SECTION("the player's own button closes the list a row was chosen in")
	{
		const auto Battle = AtRing(Files, OnFoot());
		FBattleRuntime& Runtime = Battle->Runtime();
		FThumb Thumb(*Battle);
		Thumb.Command(EBattleRingCommand::Item);
		UntilAsked(*Battle, EBattleAsk::ItemList, true);
		// The press and the touch meet in the same frame: the button's goes first, and the touch is not kept for later.
		Battle->Frame(FPadState{FPadState::Bit(EPadButton::Circle)});
		REQUIRE(Runtime.Touch(FBattleTouch::Row(EBattleAsk::ItemList, 4)));
		Battle->Frame();
		CHECK_FALSE(Runtime.PendingTouch().IsWaiting());
		UntilAsked(*Battle, EBattleAsk::Ring, true);
		const uint8 State = Battle->Context().Party.MenuState;
		for (int32 Frame = 0; Frame < 40; ++Frame)
		{
			Battle->Frame();
		}
		CHECK(BattleAskOf(Battle->Context()) == EBattleAsk::Ring);
		CHECK(Battle->Context().Party.MenuState == State);
	}
	SECTION("the pause")
	{
		const auto Battle = AtRing(Files, OnFoot());
		FBattleRuntime& Runtime = Battle->Runtime();
		const std::string Before = Battle->Digest();
		REQUIRE(Runtime.Touch(FBattleTouch::Command(EBattleRingCommand::Attack)));
		REQUIRE(Runtime.Touch(FBattleTouch::Command(EBattleRingCommand::Item)));
		constexpr FPadState Start{FPadState::Bit(EPadButton::Start)};
		Battle->Frame(Start);
		REQUIRE(Runtime.Input().IsPaused());
		CHECK_FALSE(Runtime.PendingTouch().IsWaiting());
		CHECK_FALSE(Runtime.Touch(FBattleTouch::Command(EBattleRingCommand::Item)));
		Battle->Frame();
		Battle->Frame(Start);
		Battle->Frame();
		REQUIRE_FALSE(Runtime.Input().IsPaused());
		Battle->Frame();
		CHECK(BattleAskOf(Battle->Context()) == EBattleAsk::Ring);
		CHECK(Battle->Digest() == Before);
	}
	SECTION("the turn's end in the middle of a run of presses")
	{
		const auto Battle = AtRing(Files, OnFoot({Leader, Nobody, Nobody}));
		FBattleRuntime& Runtime = Battle->Runtime();
		REQUIRE(Runtime.Touch(FBattleTouch::Command(EBattleRingCommand::Attack)));
		UntilAsked(*Battle, EBattleAsk::Attack);
		// The first two are a Deathblow, which ends the combo with AP left.
		constexpr std::array Run{Weak, Fierce, Weak, Weak};
		REQUIRE(Runtime.Touch(FBattleTouch::Presses(Run)));
		ToTurnsEnd(*Battle);
		CHECK(Battle->Context().Party.ButtonCount == 2);
		CHECK(Battle->Context().Party.ApLeft == MostAp - 4);
		CHECK_FALSE(Runtime.PendingTouch().IsWaiting());
		ToRing(*Battle);
		REQUIRE_FALSE(Runtime.HasEnded());
		for (int32 Frame = 0; Frame < 40; ++Frame)
		{
			Battle->Frame();
		}
		CHECK(BattleAskOf(Battle->Context()) == EBattleAsk::Ring);
		CHECK(Battle->Context().Party.ButtonCount == 0);
	}
	SECTION("half a second without anybody who listens")
	{
		FSteppedBattleStart Start = OnFoot();
		// The attack takes long to begin, as if something on the first screen held it up.
		Start.BlockFrames = 100;
		const auto Battle = AtRing(Files, Start);
		FBattleRuntime& Runtime = Battle->Runtime();
		REQUIRE(Runtime.Touch(FBattleTouch::Command(EBattleRingCommand::Attack)));
		UntilAsked(*Battle, EBattleAsk::Attack);
		REQUIRE(Runtime.Touch(FBattleTouch::Press(Weak)));
		int32 Frames = 0;
		while (Runtime.PendingTouch().IsWaiting())
		{
			Battle->Frame();
			++Frames;
		}
		CHECK(Frames == FBattlePendingTouch::MostFrames + 1);
		UntilAsked(*Battle, EBattleAsk::Attack, true);
		for (int32 Frame = 0; Frame < 10; ++Frame)
		{
			Battle->Frame();
		}
		CHECK(Battle->Context().Party.ButtonCount == 0);
	}
}

TEST_CASE("A newer touch takes the place of the one that waits, and a button of the player's own breaks a run of presses", "[SecondScreen][Battle][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FSteppedBattleDisc Files(*Disc);
	const auto Battle = AtRing(Files, OnFoot());
	FBattleRuntime& Runtime = Battle->Runtime();
	const FBattleContext& Context = Battle->Context();
	REQUIRE(Runtime.Touch(FBattleTouch::Command(EBattleRingCommand::Ether)));
	UntilAsked(*Battle, EBattleAsk::EtherList);
	REQUIRE(Runtime.Touch(FBattleTouch::Row(EBattleAsk::EtherList, 0)));
	REQUIRE(Runtime.Touch(FBattleTouch::Cancel(EBattleAsk::EtherList)));
	UntilDone(*Battle);
	CHECK(BattleAskOf(Context) == EBattleAsk::Ring);

	REQUIRE(Runtime.Touch(FBattleTouch::Command(EBattleRingCommand::Attack)));
	UntilAsked(*Battle, EBattleAsk::Attack, true);
	constexpr std::array Run{Weak, Weak, Weak, Fierce};
	REQUIRE(Runtime.Touch(FBattleTouch::Presses(Run)));
	Battle->RunUntil([&] { return Context.Party.ButtonCount == 1 && BattleListens(Context); });
	CHECK(Runtime.PendingTouch().PressesLeft() == 3);
	// The cancel button breaks it off even where the blow under way swallows the press; the press once more ends the turn.
	Battle->Tap(EPadButton::Circle);
	CHECK_FALSE(Runtime.PendingTouch().IsWaiting());
	Battle->RunUntil([&] { return BattleListens(Context) || Context.Party.Depth == 0; });
	Battle->Tap(EPadButton::Circle);
	ToTurnsEnd(*Battle);
	CHECK(Context.Party.ButtonCount <= 2);
	CHECK(Context.Party.ApLeft >= MostAp - 2);
}
