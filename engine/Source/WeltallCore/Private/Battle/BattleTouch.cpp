#include "Battle/BattleTouch.h"

#include "Battle/BattleContext.h"
#include "Battle/BattleOffer.h"
#include "Battle/BattleParty.h"
#include "Battle/BattlePartySteps.h"
#include "Battle/BattlePendingTouch.h"
#include "Battle/BattleProgramShow.h"

#include <algorithm>

namespace Weltall
{
	namespace
	{
		using namespace BattleParty;
		using EKind = FBattleTouch::EKind;

		/** The Combo menu's cell that accepts the queue, after the seven Deathblows. */
		constexpr uint8 ComboGoCell = 7;
		/** The selector points its arrows again after an event it has not drawn them for. */
		constexpr uint8 NoArrowsYet = 0xFE;

		/** How a list shows its entries, two to a row: the rows on the screen at once and a row's height, which its scroll counts. */
		struct FListShape
		{
			int32 Entries = 0;
			int32 RowsShown = 0;
			int32 RowHeight = 0;
		};

		constexpr FListShape EtherShape{BattleOffer::EtherEntries, 6, 16};
		constexpr FListShape ItemShape{BattleOffer::ItemEntries, 8, 13};

		FBattleTouch Make(EKind Kind, EBattleAsk Ask, uint8 Number = 0)
		{
			FBattleTouch Touch;
			Touch.Kind = Kind;
			Touch.Ask = Ask;
			Touch.Number = Number;
			return Touch;
		}

		bool IsList(EBattleAsk Ask)
		{
			return Ask == EBattleAsk::EtherList || Ask == EBattleAsk::ItemList || Ask == EBattleAsk::Specials;
		}

		/** What the attack mode asks for, until its combo is over. */
		EBattleAsk AskOfAttack(const FBattleContext& Context, uint8 Slot)
		{
			const FBattlePartyInput& Party = Context.Party;
			const bool bOver = Context.ApRecords[Slot].InGear == 0 ? Party.ApLeft == 0 : BattleOffer::IsGearComboDone(Context, Slot);
			return Party.bComboClosed || bOver ? EBattleAsk::Nothing : EBattleAsk::Attack;
		}

		/** What a list's menu asks for: itself, the target of what was chosen in it, or the ring again once it was left and closes. */
		EBattleAsk AskOfMenu(const FBattlePartyInput& Party, EBattleAsk List, uint8 Result, uint8 Open, uint8 Left)
		{
			if (Party.Routines[Party.Depth - 1u].Routine == EBattlePartyRoutine::SelectTarget)
			{
				return EBattleAsk::Target;
			}
			return Result == Open ? List : Result == Left ? EBattleAsk::Ring : EBattleAsk::Nothing;
		}

		/** The battle waits for the button at a message it has shown whole, or at a page of its result. */
		bool WaitsForButton(const FBattleContext& Context)
		{
			const FBattleEventWork& Event = Context.Event;
			switch (Context.Party.InputMode)
			{
			case BattleInputModes::Messages: return Event.bKeyWait && Event.bMessageShown && Event.Text && Event.Text->IsStopped();
			case BattleInputModes::Result: return Event.bKeyWait;
			default: return false;
			}
		}

		bool CanAimAt(const FBattleContext& Context, uint8 Slot)
		{
			const FBattleTargeting& Targeting = Context.Targeting;
			const auto Last = Targeting.List.begin() + std::min<std::ptrdiff_t>(Targeting.Count, std::ssize(Targeting.List));
			return Slot < FBattleContext::SlotCount && std::find(Targeting.List.begin(), Last, Slot) != Last;
		}

		bool IsCandidate(const FBattleContext& Context, uint8 Slot)
		{
			return Slot < FBattleContext::SlotCount && (Context.Targeting.Candidates & (1u << Slot)) != 0;
		}

		/** The list's cursor put on Entry, its rows scrolled no further than it takes; false when it was there already. */
		bool PointList(FBattlePartyInput& Party, EBattleAsk Which, uint8 Entry)
		{
			FBattleListMenu& List = Party.List;
			if (Which == EBattleAsk::Specials)
			{
				const bool bMoves = List.Cell != Entry;
				List.Cell = Entry;
				return bMoves;
			}
			if (Party.ListScrollWay == 0 && List.Cell + List.TopRow * 2 == Entry)
			{
				return false;
			}
			const FListShape& Shape = Which == EBattleAsk::EtherList ? EtherShape : ItemShape;
			const int32 Row = Entry / 2;
			const int32 Top = std::clamp<int32>(List.TopRow, Row - Shape.RowsShown + 1, Row);
			List.TopRow = static_cast<uint8>(Top);
			List.Cell = static_cast<uint8>(Entry - Top * 2);
			Party.ListScroll = Top * Shape.RowHeight;
			Party.ListScrollWay = 0;
			return true;
		}

		/** The sound of a cursor that was only pointed; one put where a choice is made sounds as that is confirmed. */
		void PlayPointed(FBattleContext& Context, bool bPoints)
		{
			if (bPoints)
			{
				PlayMenuSound(Context, ESound::Move);
			}
		}

		int32 EntriesOf(EBattleAsk List)
		{
			switch (List)
			{
			case EBattleAsk::EtherList: return EtherShape.Entries;
			case EBattleAsk::ItemList: return ItemShape.Entries;
			case EBattleAsk::Specials: return BattleOffer::SpecialEntries;
			default: return 0;
			}
		}
	}

	FBattleTouch FBattleTouch::Command(EBattleRingCommand Which)
	{
		return Make(EKind::Command, EBattleAsk::Ring, static_cast<uint8>(Which));
	}

	FBattleTouch FBattleTouch::Press(EBattlePress Which)
	{
		FBattleTouch Touch = Make(EKind::Press, EBattleAsk::Attack);
		Touch.Buttons[0] = Which;
		Touch.ButtonCount = 1;
		return Touch;
	}

	FBattleTouch FBattleTouch::Presses(std::span<const EBattlePress> Run)
	{
		// More than a turn can hold is no run of the game's: it keeps no press, and is not taken.
		FBattleTouch Touch = Make(EKind::Presses, EBattleAsk::Attack);
		if (Run.size() <= Touch.Buttons.size())
		{
			std::copy(Run.begin(), Run.end(), Touch.Buttons.begin());
			Touch.ButtonCount = static_cast<uint8>(Run.size());
		}
		return Touch;
	}

	FBattleTouch FBattleTouch::AttackTarget(uint8 Slot)
	{
		return Make(EKind::AttackTarget, EBattleAsk::Attack, Slot);
	}

	FBattleTouch FBattleTouch::Row(EBattleAsk List, uint8 Entry)
	{
		return Make(EKind::Row, IsList(List) ? List : EBattleAsk::Nothing, Entry);
	}

	FBattleTouch FBattleTouch::PointAtRow(EBattleAsk List, uint8 Entry)
	{
		return Make(EKind::PointAtRow, IsList(List) ? List : EBattleAsk::Nothing, Entry);
	}

	FBattleTouch FBattleTouch::ComboCell(uint8 Cell)
	{
		return Make(EKind::ComboCell, EBattleAsk::Combo, Cell);
	}

	FBattleTouch FBattleTouch::ComboGo()
	{
		return Make(EKind::ComboGo, EBattleAsk::Combo, ComboGoCell);
	}

	FBattleTouch FBattleTouch::Target(uint8 Slot)
	{
		return Make(EKind::Target, EBattleAsk::Target, Slot);
	}

	FBattleTouch FBattleTouch::PointAtTarget(uint8 Slot)
	{
		return Make(EKind::PointAtTarget, EBattleAsk::Target, Slot);
	}

	FBattleTouch FBattleTouch::Cancel(EBattleAsk From)
	{
		return Make(EKind::Cancel, From);
	}

	EBattleAsk BattleAskOf(const FBattleContext& Context)
	{
		const FBattlePartyInput& Party = Context.Party;
		if (Context.Fault != EBattleFault::None)
		{
			return EBattleAsk::Nothing;
		}
		if (WaitsForButton(Context))
		{
			return EBattleAsk::PressOn;
		}
		if (Context.End != BattleEnd::Running || Context.bActionsPlayed || Party.Depth == 0 || Party.Routines[0].Routine != EBattlePartyRoutine::Turn
			|| Party.Actor >= FBattleContext::PartySlotCount)
		{
			return EBattleAsk::Nothing;
		}
		const bool bInRing = BattleOffer::PlaceOf(Party.MenuState) != nullptr;
		if (Party.Depth == 1)
		{
			// Until the icon has flown to the command window the menu's state is still the last turn's.
			return !Party.bIconsShown ? EBattleAsk::Nothing : bInRing ? EBattleAsk::Ring : AskOfAttack(Context, Party.Actor);
		}
		switch (Party.Routines[1].Routine)
		{
		case EBattlePartyRoutine::StartAttack: return EBattleAsk::Attack;
		case EBattlePartyRoutine::AttackMode:
		case EBattlePartyRoutine::GearAttackMode: return bInRing ? EBattleAsk::Ring : AskOfAttack(Context, Party.Actor);
		case EBattlePartyRoutine::EtherMenu: return AskOfMenu(Party, EBattleAsk::EtherList, Party.List.Result, 2, 0);
		case EBattlePartyRoutine::ItemMenu: return AskOfMenu(Party, EBattleAsk::ItemList, Party.List.Result, 2, 0);
		case EBattlePartyRoutine::SpecialMenu: return AskOfMenu(Party, EBattleAsk::Specials, Party.List.Result, 2, 0);
		case EBattlePartyRoutine::ComboMenu: return AskOfMenu(Party, EBattleAsk::Combo, Party.Combo.Result, 0, 2);
		default: return EBattleAsk::Nothing;
		}
	}

	bool BattleListens(const FBattleContext& Context)
	{
		const FBattlePartyInput& Party = Context.Party;
		switch (BattleAskOf(Context))
		{
		case EBattleAsk::Nothing: return false;
		case EBattleAsk::PressOn: return true;
		case EBattleAsk::Ring: return Party.Depth == 1;
		case EBattleAsk::Attack:
		{
			if (Party.Depth != 1)
			{
				return false;
			}
			const bool bInfinity = Context.GearTurn.Level == InfinityLevel;
			if (bInfinity && Party.GearHits == 0 && Context.ApRecords[Party.Actor].InGear != 0)
			{
				// Infinity's first step makes the press that opens it itself.
				return false;
			}
			// The next step of the member with the guns opens the window of their ammunition first.
			return bInfinity || Party.bTargetLocked || Party.ListWindow != 0 || Context.PartyCharacters[Party.Actor] != Billy;
		}
		case EBattleAsk::EtherList:
		case EBattleAsk::ItemList:
		case EBattleAsk::Specials:
		case EBattleAsk::Combo: return Party.Depth == 2;
		case EBattleAsk::Target: return true;
		}
		return false;
	}

	bool FBattlePendingTouch::Give(FBattleContext& Context, const FBattleTouch& Touch)
	{
		const EBattleAsk Asked = BattleAskOf(Context);
		if (Asked == EBattleAsk::Nothing || Asked == EBattleAsk::PressOn || Asked != Touch.Ask)
		{
			return false;
		}
		const uint8 Slot = Context.Party.Actor;
		bool bCanBe = true;
		switch (Touch.Kind)
		{
		case EKind::Command:
		{
			const BattleOffer::FRingPlace* const Place = BattleOffer::PlaceOf(Context.ApRecords[Slot].InGear != 0, static_cast<EBattleRingCommand>(Touch.Number));
			if (Place == nullptr)
			{
				return false;
			}
			bCanBe = BattleOffer::IsOffered(Context, Slot, *Place);
			break;
		}
		case EKind::Press:
		case EKind::Presses: return GivePresses(Context, Touch);
		case EKind::AttackTarget: return GiveAttackTarget(Context, Touch.Number);
		case EKind::Row:
		case EKind::PointAtRow:
			if (Touch.Number >= EntriesOf(Asked))
			{
				return false;
			}
			break;
		case EKind::ComboCell:
		{
			const FBattleComboMenu& Combo = Context.Party.Combo;
			if (Touch.Number >= Combo.Offered.size())
			{
				return false;
			}
			bCanBe = Combo.Offered[Touch.Number] != FBattleTargeting::None && Combo.Queued < Context.Party.ComboQueue.size()
				&& Combo.Costs[Touch.Number] <= Combo.Pool;
			break;
		}
		case EKind::Target:
		case EKind::PointAtTarget: bCanBe = IsCandidate(Context, Touch.Number); break;
		case EKind::ComboGo: break;
		case EKind::Cancel:
			if (Asked == EBattleAsk::Ring)
			{
				return false;
			}
			break;
		}
		if (!bCanBe)
		{
			PlaySound(Context, ESound::Refuse);
			return false;
		}
		Forget();
		Kind = Touch.Kind;
		Ask = Asked;
		Number = Touch.Number;
		return true;
	}

	bool FBattlePendingTouch::GivePresses(FBattleContext& Context, const FBattleTouch& Touch)
	{
		const bool bJoins = Ask == EBattleAsk::Attack && Kind != EKind::Cancel;
		const uint8 Before = bJoins && Touch.Kind == EKind::Press ? ButtonCount : uint8{0};
		if (Touch.ButtonCount == 0 || Before + Touch.ButtonCount > static_cast<int32>(Buttons.size()))
		{
			return false;
		}
		std::array<EBattlePress, FBattleTouch::MostPresses> Run = Buttons;
		std::copy_n(Touch.Buttons.begin(), Touch.ButtonCount, Run.begin() + Before);
		const uint8 Count = static_cast<uint8>(Before + Touch.ButtonCount);
		const uint8 KeptAim = bJoins ? Aim : FBattleTargeting::None;
		// All of them as the rules would take them, from where the attack stands now.
		BattleOffer::FAttack Attack = BattleOffer::AttackOf(Context, Context.Party.Actor, KeptAim != FBattleTargeting::None ? KeptAim : BattleOffer::AttackTarget(Context));
		for (uint8 Press = 0; Press < Count; ++Press)
		{
			const BattleOffer::FPress Next = BattleOffer::NextPress(Context, Attack, Run[Press]);
			if (!Next.bPossible)
			{
				PlaySound(Context, ESound::Refuse);
				return false;
			}
			Attack = BattleOffer::After(Attack, Run[Press], Next);
		}
		Kind = Touch.Kind;
		Ask = EBattleAsk::Attack;
		Aim = KeptAim;
		Buttons = Run;
		ButtonCount = Count;
		Frames = 0;
		return true;
	}

	bool FBattlePendingTouch::GiveAttackTarget(FBattleContext& Context, uint8 Slot)
	{
		const FBattlePartyInput& Party = Context.Party;
		const bool bPressesWait = Ask == EBattleAsk::Attack && ButtonCount != 0;
		const bool bOpening = Party.Depth > 1 && Party.Routines[1].Routine == EBattlePartyRoutine::StartAttack;
		if (Party.bTargetLocked || bPressesWait)
		{
			return false;
		}
		// While the mode opens it has not listed whom it can reach: the step that listens looks again.
		const bool bCanBe = bOpening ? Slot >= FBattleContext::PartySlotCount && Slot < FBattleContext::SlotCount && Context.InBattle[Slot] : CanAimAt(Context, Slot);
		if (!bCanBe)
		{
			PlaySound(Context, ESound::Refuse);
			return false;
		}
		Forget();
		Kind = EKind::AttackTarget;
		Ask = EBattleAsk::Attack;
		Aim = Slot;
		return true;
	}

	uint8 FBattlePendingTouch::Answer(FBattleContext& Context)
	{
		const uint8 Own = Context.Party.Event;
		if (BattleAskOf(Context) != Ask)
		{
			Forget();
			return Own;
		}
		if (Own >= BattleMenuEvents::Confirm && Own <= BattleMenuEvents::Strong)
		{
			// The player's own buttons go first, also one that comes while the rules do not listen: it breaks a run of presses off.
			Forget();
			return Own;
		}
		if (!BattleListens(Context) || Own != BattleMenuEvents::Nothing)
		{
			return Own;
		}
		if (Kind == EKind::Cancel)
		{
			return Finish(Context, BattleMenuEvents::Cancel);
		}
		switch (Ask)
		{
		case EBattleAsk::Ring: return AnswerRing(Context);
		case EBattleAsk::Attack: return AnswerAttack(Context);
		case EBattleAsk::EtherList:
		case EBattleAsk::ItemList:
		case EBattleAsk::Specials: return AnswerList(Context);
		case EBattleAsk::Combo: return AnswerCombo(Context);
		case EBattleAsk::Target: return AnswerTarget(Context);
		case EBattleAsk::Nothing:
		case EBattleAsk::PressOn: break;
		}
		Forget();
		return Own;
	}

	uint8 FBattlePendingTouch::AnswerRing(FBattleContext& Context)
	{
		FBattlePartyInput& Party = Context.Party;
		const BattleOffer::FRingPlace* const Place = BattleOffer::PlaceOf(Context.ApRecords[Party.Actor].InGear != 0, static_cast<EBattleRingCommand>(Number));
		if (Place == nullptr || !BattleOffer::IsOffered(Context, Party.Actor, *Place))
		{
			return Refuse(Context);
		}
		if (Party.MenuState != Place->State && Party.MenuState != Place->OtherState)
		{
			Party.MenuState = Place->State;
			return Moved(false);
		}
		return Finish(Context, BattleMenuEvents::Confirm);
	}

	uint8 FBattlePendingTouch::AnswerAttack(FBattleContext& Context)
	{
		FBattlePartyInput& Party = Context.Party;
		if (Aim != FBattleTargeting::None && !Party.bTargetLocked && Aim != Party.Cursor)
		{
			if (!CanAimAt(Context, Aim))
			{
				return Refuse(Context);
			}
			Party.Cursor = Aim;
			if (Context.ApRecords[Party.Actor].InGear == 0)
			{
				ResetQueue(Context, Context.TurnActor, Aim);
			}
			PlaySound(Context, ESound::Move);
			return Moved(ButtonCount == 0);
		}
		if (ButtonCount == 0)
		{
			// The cursor was there already.
			Forget();
			return BattleMenuEvents::Nothing;
		}
		Aim = FBattleTargeting::None;
		const EBattlePress Press = Buttons[0];
		const BattleOffer::FAttack Attack = BattleOffer::AttackOf(Context, Party.Actor, BattleOffer::AttackTarget(Context));
		const uint8 Event = BattleOffer::EventOf(Press);
		// The rules refuse one that has become impossible as they refuse a button's, and those behind it have lost their sense.
		if (ButtonCount == 1 || !BattleOffer::NextPress(Context, Attack, Press).bPossible)
		{
			return Finish(Context, Event);
		}
		std::copy(Buttons.begin() + 1, Buttons.end(), Buttons.begin());
		--ButtonCount;
		Frames = 0;
		return TakeBattleMenuPress(Context, Event);
	}

	uint8 FBattlePendingTouch::AnswerList(FBattleContext& Context)
	{
		const bool bPoints = Kind == EKind::PointAtRow;
		if (PointList(Context.Party, Ask, Number))
		{
			PlayPointed(Context, bPoints);
			return Moved(bPoints);
		}
		return bPoints ? Moved(true) : Finish(Context, BattleMenuEvents::Confirm);
	}

	uint8 FBattlePendingTouch::AnswerCombo(FBattleContext& Context)
	{
		FBattleComboMenu& Combo = Context.Party.Combo;
		if (Combo.Cursor != Number)
		{
			Combo.Cursor = Number;
			return Moved(false);
		}
		return Finish(Context, BattleMenuEvents::Confirm);
	}

	uint8 FBattlePendingTouch::AnswerTarget(FBattleContext& Context)
	{
		FBattleTargetSelect& Select = Context.Party.Select;
		FBattleTargeting& Targeting = Context.Targeting;
		if (!IsCandidate(Context, Number))
		{
			return Refuse(Context);
		}
		const bool bPoints = Kind == EKind::PointAtTarget;
		const uint16 Reach = Select.Word & BattleOffer::ReachMask;
		const bool bThere = Reach == BattleOffer::TakesAll || Targeting.Target == Number
			|| (Reach == BattleOffer::TakesGroup && Targeting.Target < FBattleContext::SlotCount && Context.Slots[Targeting.Target].Group == Context.Slots[Number].Group);
		if (!bThere)
		{
			Targeting.Target = Number;
			Select.ArrowsEvent = NoArrowsYet;
			PlayPointed(Context, bPoints);
			return Moved(bPoints);
		}
		return bPoints ? Moved(true) : Finish(Context, BattleMenuEvents::Confirm);
	}

	uint8 FBattlePendingTouch::Moved(bool bDone)
	{
		Frames = 0;
		if (bDone)
		{
			Forget();
		}
		return BattleMenuEvents::Nothing;
	}

	uint8 FBattlePendingTouch::Refuse(FBattleContext& Context)
	{
		Forget();
		PlaySound(Context, ESound::Refuse);
		return BattleMenuEvents::Nothing;
	}

	uint8 FBattlePendingTouch::Finish(FBattleContext& Context, uint8 Event)
	{
		Forget();
		return TakeBattleMenuPress(Context, Event);
	}

	void FBattlePendingTouch::Follow(const FBattleContext& Context)
	{
		if (BattleAskOf(Context) != Ask || ++Frames > MostFrames)
		{
			Forget();
		}
	}
}
