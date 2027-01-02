#include "SecondScreen/BattleBoard.h"

#include "SecondScreen/BattleLayout.h"
#include "SecondScreen/SecondScreen.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Weltall
{
	namespace
	{
		/** The whole comes with the battle and goes with it; one view goes and the next comes, quickly, as the player waits for it. */
		constexpr double PresenceSeconds = 0.25;
		constexpr double GoSeconds = 0.06;
		constexpr double ComeSeconds = 0.12;
		constexpr double CalmSeconds = 0.35;

		/**
		 * Whoever knows the way does not wait to see each view, so one takes a touch as soon as it is there. Only for this long it
		 * takes none where the last tap was: the second of two quick ones was not meant for what has come up under it. Nor does
		 * one in which a touch anywhere goes on.
		 */
		constexpr double ReadySeconds = 0.22;
		/** Two taps on the same place, and how far apart they can be to be meant as one. */
		constexpr float SamePlace = 28.0f;
		constexpr double TwiceWithin = 0.8;
		/** How far apart the taps of a series can be that goes on into the ring: on the buttons back to it, or a turn's presses; and for how long some can be left. */
		constexpr double TapsApartGoingBack = 1.25;
		constexpr double TapsApartPressing = 0.7;
		constexpr double TapsLeftFor = 1.5;
		/** As far as this, a third of a row, a list may have slipped away under a finger for it to be on the row it was meant for. */
		constexpr float SlippedTooFar = 9.0f;
		/** The longest that the battle's windows leave the player unasked between two choices of one turn. */
		constexpr double LingerSeconds = 0.35;
		/** A turn is over a frame before the battle that it ends, which keeps the view after all. */
		constexpr double UnkeptSeconds = 0.05;

		/** HP lost: how long they are seen as lost, the seconds in which a whole gauge would empty, and how long the flash takes. */
		constexpr double LostSeconds = 0.4;
		constexpr float LostPerSecond = 0.9f;
		constexpr double FlashSeconds = 0.4;

		/** While the game is paused or held. */
		constexpr float StillLight = 0.4f;

		/** The attack mode's buttons while a blow falls: when they begin to rest, how long that takes, and what is left of their light. */
		constexpr double RestsAfter = 0.12;
		constexpr double RestSeconds = 0.15;
		constexpr float RestLight = 0.45f;

		/** The views' zones, so many for each, from the first on; after this many views the numbers begin anew. */
		constexpr int32 FirstViewZone = 1000;
		constexpr int32 MostViews = 1000;

		constexpr FPanelRect WholeScreen{0.0f, 0.0f, static_cast<float>(FSecondScreen::Size.Width), static_cast<float>(FSecondScreen::Size.Height)};

		bool Asks(const FBattlePanelFigures& Figures)
		{
			return Figures.Ask != EBattleAsk::Nothing;
		}

		float ShareOf(int32 Value, int32 Most)
		{
			return Most > 0 ? std::clamp(static_cast<float>(Value) / static_cast<float>(Most), 0.0f, 1.0f) : 0.0f;
		}

		const FBattlePanelTarget* TargetIn(const FBattlePanelFigures& Figures, std::size_t Slot)
		{
			const auto Found = std::ranges::find_if(Figures.Targets, [Slot](const FBattlePanelTarget& Target) { return Target.Slot == Slot; });
			return Found != Figures.Targets.end() ? &*Found : nullptr;
		}
	}

	void FBattleBoard::Forget()
	{
		// But for the player's option, and what has a number, by which others know it.
		const IPanelPage::FNewcomer LastCame = Came;
		const int32 LastViews = Views;
		const bool bGuided = bGuides;
		*this = FBattleBoard();
		Came = LastCame;
		Views = LastViews;
		bGuides = bGuided;
	}

	void FBattleBoard::SetGuides(bool bInGuides)
	{
		if (std::exchange(bGuides, bInGuides) != bInGuides && View.Kind == EBattleView::Attack)
		{
			// Chosen in the middle of a turn: its parts find their places anew.
			AttackStart = {};
			KeepAttackStart();
		}
	}

	FBattleBoard::FView FBattleBoard::ViewOf(const FBattlePanelFigures& Figures)
	{
		if (Figures.Phase == EBattlePhase::Result)
		{
			return {EBattleView::Result};
		}
		if (Figures.bScene)
		{
			return {EBattleView::Scene};
		}
		switch (Figures.Ask)
		{
		case EBattleAsk::Ring: return {EBattleView::Ring, EBattleAsk::Nothing, Figures.Actor};
		case EBattleAsk::Attack: return {EBattleView::Attack, EBattleAsk::Nothing, Figures.Actor};
		case EBattleAsk::EtherList:
		case EBattleAsk::ItemList:
		case EBattleAsk::Specials: return {EBattleView::List, Figures.Ask, Figures.Actor};
		case EBattleAsk::Combo: return {EBattleView::Combo, Figures.Ask, Figures.Actor};
		case EBattleAsk::Target: return {EBattleView::Target, Figures.List, Figures.Actor};
		case EBattleAsk::PressOn: return {EBattleView::Scene};
		case EBattleAsk::Nothing: break;
		}
		return {};
	}

	bool FBattleBoard::Lingers() const
	{
		// The battle is over and leaves: nothing new comes up any more. One that was a scene only has no enemies to name either.
		if (Latest.Phase == EBattlePhase::Over || (Latest.Phase == EBattlePhase::Ended && !bFights))
		{
			return true;
		}
		if (View.Kind == EBattleView::Calm || View.Kind == EBattleView::Scene || View.Kind == EBattleView::Result)
		{
			return false;
		}
		// What decided the battle stays too: the names of those the party has run from do not come once more.
		if (Latest.Phase == EBattlePhase::Ended)
		{
			return true;
		}
		// The blows of a turn are seen on the first screen, and here what they were made of, until it is over.
		const bool bTurnGoesOn = View.Kind == EBattleView::Attack && Latest.Phase == EBattlePhase::Fought && View.Actor >= 0
			&& Latest.Members[static_cast<std::size_t>(View.Actor)].bActs;
		return bTurnGoesOn || Unasked < LingerSeconds;
	}

	void FBattleBoard::Follow(const FBattlePanelFigures& Figures)
	{
		if (Figures.bValid && !bThere)
		{
			// One battle can follow another without the page having gone.
			Forget();
		}
		bThere = Figures.bValid;
		if (!bThere)
		{
			return;
		}
		Latest = Figures;
		// The pad is the player's again a few frames before a scene's battle goes, and nobody fights in those.
		bFights = bFights || (!Latest.bScene && Latest.Phase < EBattlePhase::Ended);
		if (ViewOf(Latest) == View)
		{
			Asked = Latest;
			KeepAttackStart();
			return;
		}
		// What was asked is over, but who is there and how they are goes on beside it.
		Asked.Members = Latest.Members;
		Asked.Enemies = Latest.Enemies;
		if (View.Kind == EBattleView::Attack && Latest.Blows.bThere)
		{
			Asked.Attack.Ap = Latest.Blows.Ap;
			Asked.Attack.ApAtStart = Latest.Blows.ApAtStart;
			Asked.Attack.Made = Latest.Blows.Made;
		}
	}

	void FBattleBoard::Change(const FView& To)
	{
		if (To.Kind == EBattleView::Ring && LastAsked != EBattleView::Ring)
		{
			// Whoever goes back step by step looks at each of them first, and is one tap too many here. After a turn it is a press
			// too many, which comes as quickly as those before it: a thumb that waited for the ring means it.
			const bool bBack = View.Actor == To.Actor && Asked.Attack.Made.empty();
			Came = {Came.Number + 1, bBack ? TapsApartGoingBack : TapsApartPressing, TapsLeftFor};
		}
		LastAsked = To.Kind != EBattleView::Calm ? To.Kind : LastAsked;
		// A list that is come back to from whom its row is for lies where it was.
		const bool bSameList = (View.Kind == EBattleView::List || View.Kind == EBattleView::Target) && View.List == To.List && View.Actor == To.Actor;
		if (!bSameList)
		{
			Scroll.Forget();
		}
		View = To;
		Asked = Latest;
		Light = 0.0f;
		Rest = 0.0f;
		Since = 0.0;
		Views = (Views + 1) % MostViews;
		CursorSeen = -1;
		AttackStart = {};
		KeepAttackStart();
		bNews = View.Kind != EBattleView::Calm;
	}

	void FBattleBoard::KeepAttackStart()
	{
		AttackStart.Targets = std::max(AttackStart.Targets, static_cast<int32>(Asked.Targets.size()));
		AttackStart.bDeathblows = AttackStart.bDeathblows || BattleViews::ListsDeathblows(Asked.Attack, bGuides);
	}

	bool FBattleBoard::IsMeant(const FBattlePanelTarget& Target) const
	{
		const FBattlePanelRow* const Row = Asked.ChosenRow();
		return Row == nullptr || (Row->Side == EBattleSide::Enemies) == Target.bEnemy;
	}

	void FBattleBoard::Update(const FPanelTouch& Touch, double DeltaSeconds)
	{
		bNews = false;
		const float Step = static_cast<float>(DeltaSeconds / PresenceSeconds);
		// With the first light of all there is nothing to come up in yet but the whole.
		MembersLight = bFights ? (Presence <= 0.0f ? 1.0f : std::min(MembersLight + Step, 1.0f)) : 0.0f;
		Presence = std::clamp(Presence + (bThere ? Step : -Step), 0.0f, 1.0f);
		if (!bThere)
		{
			return;
		}
		const bool bWaits = Latest.Ask == EBattleAsk::PressOn;
		bNews = bWaits && Mark <= 0.0f;
		Mark = std::clamp(Mark + static_cast<float>(bWaits ? DeltaSeconds / ComeSeconds : -DeltaSeconds / GoSeconds), 0.0f, 1.0f);
		FollowHurt(DeltaSeconds);
		const int32 List = FirstViewZone + Views * BattleZone::Count + BattleZone::List;
		FollowFinger(Touch.IsOn(List));
		SinceTap += DeltaSeconds;
		SinceRowTap += DeltaSeconds;
		Unasked = Asks(Latest) ? 0.0 : Unasked + (IsStill() ? 0.0 : DeltaSeconds);
		const FView Now = ViewOf(Latest);
		Unkept = Now.Kind == EBattleView::Calm && !Lingers() ? Unkept + DeltaSeconds : 0.0;
		const FView To = Now.Kind == EBattleView::Calm && Unkept < UnkeptSeconds ? View : Now;
		if (To != View)
		{
			Light -= static_cast<float>(DeltaSeconds / GoSeconds);
			if (Light <= 0.0f)
			{
				Change(To);
			}
			return;
		}
		// Between two turns the calm is often over before it has quite come.
		Light = std::min(Light + static_cast<float>(DeltaSeconds / (View.Kind == EBattleView::Calm ? CalmSeconds : ComeSeconds)), 1.0f);
		Since += DeltaSeconds;
		// While a blow falls that nothing can be added to, the buttons that made it rest.
		const bool bRests = View.Kind == EBattleView::Attack && Unasked > RestsAfter;
		const float RestStep = static_cast<float>(DeltaSeconds / RestSeconds);
		Rest = std::clamp(Rest + (bRests ? RestStep : -RestStep), 0.0f, 1.0f);
		const BattleViews::FListSpan Span = View.Kind == EBattleView::Attack ? BattleViews::AttackSpanOf(Asked, AttackStart, bGuides) : BattleViews::ListSpanOf(View.Kind, Asked);
		if (Span.bThere)
		{
			Scroll.Fit(Span.Length, Span.Seen);
			if (Asked.Cursor != CursorSeen)
			{
				Scroll.Show(Span.CursorTop, Span.CursorBottom, CursorSeen < 0);
				CursorSeen = Asked.Cursor;
			}
			Scroll.Update(Touch.IsHeld(List), DeltaSeconds);
		}
	}

	void FBattleBoard::FollowFinger(bool bOnList)
	{
		if (bOnList && !bWasOnList)
		{
			bCaught = Scroll.Slipped() > SlippedTooFar;
			Scroll.Stop();
		}
		bWasOnList = bOnList;
	}

	void FBattleBoard::FollowHurt(double DeltaSeconds)
	{
		for (std::size_t Slot = 0; Slot < Hurts.size(); ++Slot)
		{
			const FBattlePanelMember& Member = Latest.Members[Slot];
			FHurt& Hurt = Hurts[Slot];
			const bool bGear = Member.bInGear && Member.HasGear();
			const int32 Body = Member.bThere ? Member.Character * 2 + (bGear ? 1 : 0) : -1;
			const int32 Hp = bGear ? Member.GearHp : Member.Hp;
			const float Share = ShareOf(Hp, bGear ? Member.GearMaxHp : Member.MaxHp);
			if (Hurt.Body != Body)
			{
				Hurt = {Body, Hp, Share};
				continue;
			}
			if (Hp < Hurt.Hp)
			{
				Hurt.Light = 1.0f;
				Hurt.Seconds = 0.0;
			}
			Hurt.Hp = Hp;
			Hurt.Seconds += DeltaSeconds;
			Hurt.Light = std::max(Hurt.Light - static_cast<float>(DeltaSeconds / FlashSeconds), 0.0f);
			if (Hurt.Seconds > LostSeconds)
			{
				Hurt.Shown -= LostPerSecond * static_cast<float>(DeltaSeconds);
			}
			Hurt.Shown = std::max(Hurt.Shown, Share);
		}
	}

	bool FBattleBoard::Takes() const
	{
		// What the game asks by now can be something else than what is still to be seen, and at a higher speed for more than a moment.
		if (!bThere || IsStill() || (Asks(Latest) && ViewOf(Latest) != View))
		{
			return false;
		}
		const bool bAnywhere = View.Kind == EBattleView::Scene || View.Kind == EBattleView::Result;
		return !bAnywhere || (Light >= 1.0f && Since >= ReadySeconds);
	}

	FBattleBoard::FWish FBattleBoard::Take(const FPanelGesture& Gesture)
	{
		if (Gesture.Kind == FPanelGesture::EKind::Tapped)
		{
			LastTap = {Gesture.X, Gesture.Y};
			SinceTap = 0.0;
		}
		const int32 Zone = Gesture.Zone - (FirstViewZone + Views * BattleZone::Count);
		if (!Takes() || Zone < 0 || Zone >= BattleZone::Count)
		{
			return {};
		}
		if (Gesture.Kind != FPanelGesture::EKind::Tapped)
		{
			if (Zone == BattleZone::List)
			{
				Gesture.Kind == FPanelGesture::EKind::Pulled ? Scroll.Pull(Gesture.ByY) : Scroll.LetGo(Gesture.ByY);
			}
			return {};
		}
		if (Zone >= BattleZone::Rows)
		{
			// The finger can have come and gone within a frame.
			FollowFinger(true);
			if (bCaught)
			{
				return {};
			}
		}
		const auto Is = [Zone](int32 First, int32 Count) { return Zone >= First && Zone < First + Count; };
		const auto NumberFrom = [Zone](int32 First) { return static_cast<uint8>(Zone - First); };
		constexpr int32 RingCommands = static_cast<int32>(EBattleRingCommand::Special) + 1;
		constexpr int32 AllSlots = 11;
		switch (View.Kind)
		{
		case EBattleView::Ring:
			if (Is(BattleZone::Commands, RingCommands))
			{
				return {FBattleTouch::Command(static_cast<EBattleRingCommand>(NumberFrom(BattleZone::Commands)))};
			}
			break;
		case EBattleView::Attack:
			if (Zone == BattleZone::Back)
			{
				return {FBattleTouch::Cancel(EBattleAsk::Attack)};
			}
			if (Is(BattleZone::Presses, 3))
			{
				return {FBattleTouch::Press(static_cast<EBattlePress>(NumberFrom(BattleZone::Presses)))};
			}
			if (Is(BattleZone::Slots, AllSlots))
			{
				return {FBattleTouch::AttackTarget(NumberFrom(BattleZone::Slots))};
			}
			for (const FBattlePanelDeathblow& Deathblow : Asked.Attack.Deathblows)
			{
				if (Zone == BattleZone::Deathblows + BattleZone::NumberOf(Deathblow.All()))
				{
					return {FBattleTouch::Presses(Deathblow.Left())};
				}
			}
			break;
		case EBattleView::List:
			if (Zone == BattleZone::Back)
			{
				return {FBattleTouch::Cancel(View.List)};
			}
			if (Zone == BattleZone::Take && Asked.Cursor >= 0)
			{
				// Pulled out of sight, what would be taken is shown first.
				if (const BattleViews::FListSpan Span = BattleViews::ListSpanOf(View.Kind, Asked); !Scroll.Sees(Span.CursorTop, Span.CursorBottom))
				{
					Scroll.Show(Span.CursorTop, Span.CursorBottom, false);
					return {};
				}
				return {FBattleTouch::Row(View.List, static_cast<uint8>(Asked.Cursor))};
			}
			if (Is(BattleZone::Rows, BattleZone::Deathblows - BattleZone::Rows))
			{
				// The first tap chooses and shows the help, the next one takes.
				const uint8 Entry = NumberFrom(BattleZone::Rows);
				if (Entry != Asked.Cursor)
				{
					return {FBattleTouch::PointAtRow(View.List, Entry)};
				}
				RowTap = {Gesture.X, Gesture.Y};
				SinceRowTap = 0.0;
				return {FBattleTouch::Row(View.List, Entry)};
			}
			break;
		case EBattleView::Combo:
			if (Zone == BattleZone::Back)
			{
				return {FBattleTouch::Cancel(EBattleAsk::Combo)};
			}
			if (Zone == BattleZone::Take)
			{
				// With nothing queued the word is dark: it is no second way back.
				return {Asked.Combo.Queue.empty() ? std::nullopt : std::optional(FBattleTouch::ComboGo())};
			}
			if (Is(BattleZone::Rows, BattleZone::Deathblows - BattleZone::Rows))
			{
				return {FBattleTouch::ComboCell(NumberFrom(BattleZone::Rows))};
			}
			break;
		case EBattleView::Target:
			if (Zone == BattleZone::Back)
			{
				return {FBattleTouch::Cancel(EBattleAsk::Target)};
			}
			if (const FBattlePanelTarget* const Chosen = Asked.ChosenTarget(); Zone == BattleZone::Take && Chosen != nullptr)
			{
				return {FBattleTouch::Target(Chosen->Slot)};
			}
			if (Is(BattleZone::Slots, AllSlots))
			{
				const uint8 Slot = NumberFrom(BattleZone::Slots);
				const FBattlePanelTarget* const Target = TargetIn(Asked, Slot);
				const bool bMeant = Target == nullptr || IsMeant(*Target);
				// Whoever taps a row twice to take it is a tap late where the cursor was on it already: that one is not for whom it
				// finds in the row's place. Nor are any more of them for somebody the row's thing is not meant for.
				const bool bLate = SinceRowTap < TwiceWithin && std::hypot(Gesture.X - RowTap.X, Gesture.Y - RowTap.Y) < SamePlace;
				SinceRowTap = bLate && !bMeant ? 0.0 : TwiceWithin;
				if (bLate)
				{
					return {};
				}
				// Whom it is not meant for is only pointed at first: a remedy is not lost on an enemy by a tap too many.
				return {bMeant || Target->bChosen ? FBattleTouch::Target(Slot) : FBattleTouch::PointAtTarget(Slot)};
			}
			break;
		case EBattleView::Scene:
		case EBattleView::Result:
			return {std::nullopt, Zone == BattleZone::Anywhere};
		case EBattleView::Calm: break;
		}
		return {};
	}

	FBattleViewFrame FBattleBoard::FrameOf(FPanelCanvas& Canvas, FPanelTouch& Touch, const BattleParts::FButtons& Buttons, bool bTells) const
	{
		return {Canvas, Touch, Asked, Buttons, Scroll, FirstViewZone + Views * BattleZone::Count, Takes(), bTells, bGuides, 1.0f - Rest * (1.0f - RestLight), AttackStart, Mark, bFights};
	}

	void FBattleBoard::DrawMembers(const FBattleViewFrame& Frame) const
	{
		const bool bAimed = View.Kind == EBattleView::Target
			&& std::ranges::any_of(Asked.Targets, [](const FBattlePanelTarget& Target) { return !Target.bEnemy; });
		// All that glow first, then every panel over the glow of the others.
		std::array<EPanelWindow, 3> Windows{};
		for (std::size_t Slot = 0; Slot < Windows.size(); ++Slot)
		{
			const FBattlePanelTarget* const Target = bAimed ? TargetIn(Asked, Slot) : nullptr;
			const bool bLit = Target != nullptr && Frame.IsLit(*Target);
			const bool bActs = !bAimed && Latest.Members[Slot].bThere && Latest.Members[Slot].bActs;
			Windows[Slot] = bLit ? EPanelWindow::Lit : bActs ? EPanelWindow::Plain : EPanelWindow::Slim;
			if (Windows[Slot] != EPanelWindow::Slim)
			{
				Frame.Canvas.Window(BattleLayout::Member(static_cast<int32>(Slot)), Windows[Slot]);
			}
		}
		for (std::size_t Slot = 0; Slot < Windows.size(); ++Slot)
		{
			const FPanelRect Panel = BattleLayout::Member(static_cast<int32>(Slot));
			const FBattlePanelTarget* const Target = bAimed ? TargetIn(Asked, Slot) : nullptr;
			const bool bFaint = bAimed && (Target == nullptr || !(Frame.IsLit(*Target) || IsMeant(*Target)));
			{
				const FPanelCanvas::FClip Clip(Frame.Canvas, Panel);
				// What an Ether takes is told where on foot it always is, also of a pilot, who pays for the gear's.
				const bool bPaysEp = View.List == EBattleAsk::EtherList && View.Actor == static_cast<int32>(Slot);
				BattleParts::Member(Frame.Canvas, Panel, Latest.Members[Slot],
					{.Window = Windows[Slot], .HpShown = Hurts[Slot].Shown, .Hurt = Hurts[Slot].Light, .bFaint = bFaint, .bPaysEp = bPaysEp});
			}
			if (Target != nullptr)
			{
				Frame.Zone(BattleZone::Slots + static_cast<int32>(Slot), Panel);
			}
		}
	}

	void FBattleBoard::DrawView(const FBattleViewFrame& Frame) const
	{
		// What is lit below the members does not shine over their panels.
		const float Top = BattleLayout::Member(0).Bottom() + 1.0f;
		const FPanelCanvas::FClip Clip(Frame.Canvas, bFights ? FPanelRect{0.0f, Top, WholeScreen.Width, WholeScreen.Height - Top} : WholeScreen);
		switch (View.Kind)
		{
		case EBattleView::Calm: BattleViews::DrawCalm(Frame); break;
		case EBattleView::Ring: BattleViews::DrawRing(Frame); break;
		case EBattleView::Attack: BattleViews::DrawAttack(Frame); break;
		case EBattleView::List: BattleViews::DrawList(Frame); break;
		case EBattleView::Combo: BattleViews::DrawCombo(Frame); break;
		case EBattleView::Target: BattleViews::DrawTarget(Frame); break;
		case EBattleView::Scene: BattleViews::DrawScene(Frame); break;
		case EBattleView::Result: break;
		}
	}

	void FBattleBoard::Draw(FPanelCanvas& Canvas, FPanelTouch& Touch, const BattleParts::FButtons& Buttons, bool bTells) const
	{
		if (Presence <= 0.0f)
		{
			return;
		}
		const std::size_t First = Canvas.Drawn();
		const FBattleViewFrame Frame = FrameOf(Canvas, Touch, Buttons, bTells);
		if (View.Kind != EBattleView::Result && MembersLight > 0.0f)
		{
			DrawMembers(Frame);
			// The result's windows take the whole screen: the members go with the view before them.
			Canvas.Dim(MembersLight * (Latest.Phase == EBattlePhase::Result ? Light : 1.0f), First);
		}
		const std::size_t Below = Canvas.Drawn();
		DrawView(Frame);
		if (Since < ReadySeconds && SinceTap < TwiceWithin)
		{
			Frame.Zone(BattleZone::LastTap, {LastTap.X - SamePlace, LastTap.Y - SamePlace, 2.0f * SamePlace, 2.0f * SamePlace});
		}
		Canvas.Dim(Light, Below);
		Canvas.Dim(Presence * (IsStill() ? StillLight : 1.0f), First);
	}

	void FBattleBoard::DrawOverResult(FPanelCanvas& Canvas, FPanelTouch& Touch, const BattleParts::FButtons& Buttons) const
	{
		const FBattleViewFrame Frame = FrameOf(Canvas, Touch, Buttons, false);
		Frame.Zone(BattleZone::Anywhere, WholeScreen);
		if (Latest.Ask == EBattleAsk::PressOn)
		{
			BattleViews::DrawGoOn(Frame, {WholeScreen.MiddleX(), WholeScreen.Bottom() - 14.0f});
		}
		Canvas.Dim(Light * Presence);
	}
}
