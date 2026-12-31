#include "Battle/BattleOffer.h"

#include "Battle/BattleContext.h"
#include "Battle/BattleGameState.h"
#include "Battle/BattleIdsForm.h"
#include "Battle/BattlePartySteps.h"
#include "Battle/BattleProgram.h"
#include "Game/CharacterLooks.h"

#include <algorithm>
#include <array>
#include <utility>

namespace Weltall::BattleOffer
{
	namespace
	{
		using EWhich = EBattleRingCommand;
		namespace C = BattleParty::ECommand;
		namespace S = BattleParty::EState;

		constexpr std::array<FRingPlace, 7> FootRings{{
			{EWhich::Attack, S::Attack, S::Attack, C::Attack, 0x0},
			{EWhich::Item, S::Item, S::OuterItem, C::Item, 0x1},
			{EWhich::Guard, S::Guard, S::Guard, FRingPlace::Always, 0x2},
			{EWhich::Ether, S::Ether, S::Ether, C::Ether, 0x3},
			{EWhich::Combo, S::Combo, S::Combo, C::Combo, 0x4},
			{EWhich::Escape, S::Escape, S::Escape, C::Escape, 0x6},
			{EWhich::Board, S::Board, S::Board, C::Board, 0x7},
		}};

		constexpr std::array<FRingPlace, 7> GearRings{{
			{EWhich::Attack, S::GearAttack, S::GearAttack, C::Attack, 0x8},
			{EWhich::Item, S::GearItem, S::GearOuterItem, C::GearItem, 0x9},
			{EWhich::Charge, S::Charge, S::Charge, FRingPlace::Always, 0xA},
			{EWhich::Ether, S::GearEther, S::GearEther, C::GearEther, 0xB},
			{EWhich::Booster, S::Booster, S::Booster, C::Booster, 0xC},
			{EWhich::Escape, S::GearEscape, S::GearEscape, C::Escape, 0xE},
			{EWhich::Special, S::Special, S::Special, C::Special, 0xF},
		}};

		constexpr int32 FirstAbility = 22;
		constexpr int32 FirstGearAbility = 21;
		constexpr int32 FirstSpecial = 37;

		constexpr std::size_t Index(EBattlePress Press) { return static_cast<std::size_t>(Press); }

		bool IsSwitchedOff(const FBattleContext& Context, uint8 Slot, EBattlePress Press)
		{
			constexpr std::array<int32, 3> Numbers{C::WeakButton, C::StrongButton, C::FierceButton};
			return BattleParty::IsDisabled(Context, Slot, Numbers[Index(Press)]);
		}

		/** Whether a button fires one of the two guns of the member who has them: the least and the greatest do. */
		bool FiresGun(const FBattleContext& Context, uint8 Slot, EBattlePress Press)
		{
			return Context.PartyCharacters[Slot] == BattleParty::Billy && Press != EBattlePress::Strong && Context.GameState != nullptr;
		}

		/** An entry without a command at all, which a list shows but never carries out. */
		bool IsNoCommand(const FBattleCommand& Command)
		{
			return Command.Targeting == 0 && Command.Animation == 0 && Command.Flags == 0 && Command.Power == 0 && Command.Handler == 0
				&& Command.Category == 0;
		}

		int32 GearCost(const FBattleContext& Context, std::size_t At)
		{
			return At < Context.GearTurn.Costs.size() ? Context.GearTurn.Costs[At] : 0;
		}
	}

	std::span<const FRingPlace> Ring(bool bInGear)
	{
		return bInGear ? std::span<const FRingPlace>(GearRings) : std::span<const FRingPlace>(FootRings);
	}

	const FRingPlace* PlaceOf(uint8 MenuState)
	{
		for (const bool bInGear : {false, true})
		{
			for (const FRingPlace& Place : Ring(bInGear))
			{
				if (Place.State == MenuState || Place.OtherState == MenuState)
				{
					return &Place;
				}
			}
		}
		return nullptr;
	}

	const FRingPlace* PlaceOf(bool bInGear, EBattleRingCommand Command)
	{
		for (const FRingPlace& Place : Ring(bInGear))
		{
			if (Place.Command == Command)
			{
				return &Place;
			}
		}
		return nullptr;
	}

	bool IsOffered(const FBattleContext& Context, uint8 Slot, const FRingPlace& Place)
	{
		if (Place.Number != FRingPlace::Always && BattleParty::IsDisabled(Context, Slot, Place.Number))
		{
			return false;
		}
		const bool bNeedsTarget = Place.Command == EWhich::Attack || Place.Command == EWhich::Combo;
		return !bNeedsTarget || Context.SlotTargets[Slot] != FBattleTargeting::None;
	}

	uint16 Learned(const FBattleContext& Context, uint8 Slot, std::size_t Field)
	{
		const uint8 Character = Context.PartyCharacters[Slot];
		if (Context.GameState == nullptr || !BattleGameState::HasCharacter(Character))
		{
			return 0;
		}
		const uint16 Word = BattleGameState::Word(*Context.GameState, BattleGameState::SkillsOffset(Character, Field));
		switch (Field)
		{
		case GameStateLayout::Skills::Deathblows: return Context.UsableDeathblows(Character, Word);
		case GameStateLayout::Skills::GearDeathblows: return Context.UsableGearAttacks(Character, Word);
		default: return Word;
		}
	}

	const FBattleCommand& EtherCommand(const FBattleContext& Context, uint8 Slot, uint8 Entry)
	{
		const std::size_t At = Context.ApRecords[Slot].InGear == 0 ? FBattleContext::PartyCommandIndex(Slot, FirstAbility + Entry)
																   : FBattleContext::GearCommandIndex(Slot, FirstGearAbility + Entry);
		return Context.Commands[At];
	}

	const FBattleCommand& SpecialCommand(const FBattleContext& Context, uint8 Slot, uint8 Entry)
	{
		return Context.Commands[FBattleContext::GearCommandIndex(Slot, FirstSpecial + Entry)];
	}

	bool HasEther(const FBattleContext& Context, uint8 Slot, uint8 Entry)
	{
		if (IsNoCommand(EtherCommand(Context, Slot, Entry)))
		{
			return false;
		}
		if (BattleIdsForm::IsEntry(Context, Slot, Entry))
		{
			return BattleIdsForm::CanChange(Context, Slot);
		}
		const std::size_t Field = Context.ApRecords[Slot].InGear == 0 ? GameStateLayout::Skills::Abilities : GameStateLayout::Skills::GearAbilities;
		return HasLearned(Learned(Context, Slot, Field), Entry);
	}

	bool HasSpecial(const FBattleContext& Context, uint8 Slot, uint8 Entry)
	{
		constexpr std::array<std::size_t, SpecialEntries> Switches{C::Booster, C::SpecialSecond, C::SpecialThird, C::SpecialFourth};
		return Context.Program != nullptr && !IsNoCommand(SpecialCommand(Context, Slot, Entry))
			&& (HasLearned(Learned(Context, Slot, GameStateLayout::Skills::Special), Entry) || Context.IsTrueId(Slot, Entry))
			&& (Context.Combatants[Slot].DisabledCommands & Context.Program->CommandBits[Switches[Entry]]) == 0;
	}

	int32 EtherChance(const FBattleContext& Context, uint8 Slot, uint8 Entry)
	{
		constexpr uint8 Certain = 100;
		if (Context.PartyCharacters[Slot] != FCharacterLooks::Elly)
		{
			return NoChance;
		}
		// Her command's on foot counts in a gear too.
		const FBattleCommand& Command = Context.Commands[FBattleContext::PartyCommandIndex(Slot, FirstAbility + Entry)];
		return std::min(static_cast<uint8>(Command.EtherBonus + Context.Combatants[Slot].Ether), Certain);
	}

	int32 ShotsLeft(const FBattleContext& Context, uint8 Slot, EBattlePress Press)
	{
		using namespace GameStateLayout;
		if (!FiresGun(Context, Slot, Press))
		{
			return NoGun;
		}
		const std::span<const uint8, FGameState::BlockSize> Block = std::as_const(*Context.GameState).Block();
		const std::size_t CountAt = (Context.ApRecords[Slot].InGear != 0 ? StoryFlagsOffset : AmmunitionCountsOffset) + AmmunitionIn(Context, Slot, Press);
		return CountAt < Block.size() ? Block[CountAt] : 0;
	}

	uint8 AmmunitionIn(const FBattleContext& Context, uint8 Slot, EBattlePress Press)
	{
		using namespace GameStateLayout;
		// The first gun's kind of ammunition and the second's in the member's record, and in the gear's.
		constexpr std::array<std::size_t, 2> Loaded{0x6F, 0x72};
		constexpr std::array<std::size_t, 2> LoadedInGear{0x04, 0x07};
		if (!FiresGun(Context, Slot, Press))
		{
			return 0;
		}
		const std::span<const uint8, FGameState::BlockSize> Block = std::as_const(*Context.GameState).Block();
		const std::size_t Gun = Press == EBattlePress::Weak ? 0 : 1;
		const std::size_t Record = CharacterOffset(BattleParty::Billy);
		const std::size_t KindAt = Context.ApRecords[Slot].InGear != 0 ? GearOffset(Block[Record + Character::Gear]) + LoadedInGear[Gun] : Record + Loaded[Gun];
		return KindAt < Block.size() ? Block[KindAt] : uint8{0};
	}

	bool HasTarget(const FBattleContext& Context, uint16 Word)
	{
		constexpr uint16 KnockedOut = 0x8000;
		constexpr uint16 KnockedOutOrGone = 0xC001;
		constexpr uint16 ActorAlone = 0x4000;
		constexpr uint16 BothSides = 0x2000;
		constexpr uint16 Enemies = 0x1000;
		const bool bRevives = (Word & KnockedOut) != 0;
		if (!bRevives && (Word & ActorAlone) != 0)
		{
			return true;
		}
		const bool bBoth = (Word & BothSides) != 0;
		const std::size_t First = bBoth || (Word & Enemies) == 0 ? 0 : FBattleContext::PartySlotCount;
		const std::size_t Last = bBoth || (Word & Enemies) != 0 ? FBattleContext::SlotCount : FBattleContext::PartySlotCount;
		for (std::size_t Target = First; Target < Last; ++Target)
		{
			if (!Context.InBattle[Target] || Context.Slots[Target].Presence != 0)
			{
				continue;
			}
			const FBattleCombatant& Combatant = Context.Combatants[Target];
			const uint16 Status = Context.ApRecords[Target].InGear == 0 ? Combatant.Status : Combatant.GearPart.Status;
			if (bRevives ? (Status & KnockedOut) != 0 : (Status & KnockedOutOrGone) == 0)
			{
				return true;
			}
		}
		return false;
	}

	uint8 EventOf(EBattlePress Press)
	{
		switch (Press)
		{
		case EBattlePress::Weak: return BattleMenuEvents::Weak;
		case EBattlePress::Strong: return BattleMenuEvents::Strong;
		case EBattlePress::Fierce: return BattleMenuEvents::Confirm;
		}
		return BattleMenuEvents::Nothing;
	}

	uint8 AttackTarget(const FBattleContext& Context)
	{
		const FBattlePartyInput& Party = Context.Party;
		const bool bAims = !Party.bTargetLocked && PlaceOf(Party.MenuState) == nullptr;
		return bAims ? Party.Cursor : Context.SlotTargets[Party.Actor];
	}

	FAttack AttackOf(const FBattleContext& Context, uint8 Slot, uint8 Target)
	{
		const FBattlePartyInput& Party = Context.Party;
		FAttack Attack;
		Attack.Slot = Slot;
		Attack.bInGear = Context.ApRecords[Slot].InGear != 0;
		if (!Attack.bInGear)
		{
			Attack.Left = Party.ApLeft;
			Attack.bOver = Party.bComboClosed;
			return Attack;
		}
		Attack.Left = Context.Combatants[Slot].GearPart.Fuel;
		Attack.Level = Context.GearTurn.Level;
		Attack.bAgainstGear = Target < FBattleContext::SlotCount && Context.Combatants[Target].IsInGear();
		Attack.First = Party.ButtonCount != 0 ? Party.Buttons[0] : FAttack::NoPress;
		Attack.bOver = Party.bComboClosed || IsGearComboDone(Context, Slot);
		return Attack;
	}

	bool HasGearAttack(const FBattleContext& Context, uint8 Slot, uint8 At)
	{
		return Context.Program != nullptr && At < Context.Program->GearAttacks.size()
			&& HasLearned(Learned(Context, Slot, GameStateLayout::Skills::GearDeathblows), Context.Program->GearAttacks[At]);
	}

	FPress NextPress(const FBattleContext& Context, const FAttack& Attack, EBattlePress Press)
	{
		FPress Next;
		bool bAllowed = !Attack.bOver && !IsSwitchedOff(Context, Attack.Slot, Press);
		if (!Attack.bInGear)
		{
			Next.Cost = IsWholeCombo(Context, Attack.Slot) ? Attack.Left : static_cast<int32>(Index(Press)) + 1;
			Next.bPossible = bAllowed && Attack.Left > 0 && Next.Cost <= Attack.Left;
			return Next;
		}
		uint8 At = static_cast<uint8>(Press);
		if (Attack.Level == BattleParty::InfinityLevel)
		{
			At = InfinityAttack(Press);
			bAllowed = bAllowed && HasGearAttack(Context, Attack.Slot, At);
		}
		else if (Attack.First != FAttack::NoPress)
		{
			At = FollowUp(static_cast<EBattlePress>(Attack.First), Press);
			bAllowed = bAllowed && Attack.First < Attack.Level && HasGearAttack(Context, Attack.Slot, At);
		}
		Next.Cost = GearCost(Context, At);
		Next.bPossible = bAllowed && Next.Cost <= Attack.Left;
		return Next;
	}

	FAttack After(const FAttack& Attack, EBattlePress Press, const FPress& Taken)
	{
		FAttack Next = Attack;
		Next.Left -= Taken.Cost;
		if (!Attack.bInGear)
		{
			Next.bOver = Next.Left <= 0;
			return Next;
		}
		// Only a first press against a gear that is not past the attack level has a second to follow it.
		Next.bOver = Attack.Level == BattleParty::InfinityLevel || Attack.First != FAttack::NoPress || !Attack.bAgainstGear || Index(Press) >= Attack.Level;
		Next.First = static_cast<uint8>(Index(Press));
		return Next;
	}

	bool IsWholeCombo(const FBattleContext& Context, uint8 Slot)
	{
		return Context.ApRecords[Slot].InGear == 0 && Context.IsStoryId(Slot);
	}

	bool IsGearComboDone(const FBattleContext& Context, uint8 Slot)
	{
		const FBattlePartyInput& Party = Context.Party;
		const uint8 Level = Context.GearTurn.Level;
		if (Party.GearHits == 0)
		{
			return false;
		}
		if (Level != BattleParty::InfinityLevel && Party.Buttons[0] >= Level)
		{
			return true;
		}
		const uint8 Target = Context.SlotTargets[Slot];
		return Target < FBattleContext::SlotCount && (Context.Action.KnockedOut & (1u << Target)) != 0;
	}
}
