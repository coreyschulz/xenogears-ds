#include "Menu/OptionsText.h"
#include "SecondScreen/BattleLayout.h"
#include "SecondScreen/BattleView.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace Weltall
{
	namespace
	{
		constexpr float Gap = 4.0f;

		constexpr FDrawColor FuelInk{136, 104, 48};

		/** Where the left side has its parts. */
		struct FPlan
		{
			FPanelRect Targets;
			int32 Columns = 1;
			int32 Rows = 1;
			FPanelRect Gauge;
			FPanelRect Blows;
		};

		constexpr float ChipHeight = 28.0f;
		constexpr float GaugeHeight = 26.0f;
		constexpr float BlowHeight = 28.0f;
		constexpr float BlowStep = BlowHeight + 2.0f;

		FPlan PlanOf(const FBattleViewFrame::FAttackStart& Start)
		{
			const int32 Count = std::clamp(Start.Targets, 1, BattleLayout::MostEnemies);
			FPlan Plan;
			Plan.Columns = Count <= 3 ? Count : Count == 4 ? 2 : 3;
			Plan.Rows = (Count + Plan.Columns - 1) / Plan.Columns;
			FPanelRect Side = BattleLayout::AttackSide;
			// Who has learned no Deathblow yet has more room for the rest.
			const float Chip = Start.bDeathblows ? ChipHeight : Plan.Rows < 3 ? 44.0f : 34.0f;
			Plan.Targets = Side.TakeTop(Chip * static_cast<float>(Plan.Rows) + 3.0f * static_cast<float>(Plan.Rows - 1));
			if (Start.bDeathblows)
			{
				Side.TakeTop(Gap);
				Plan.Gauge = Side.TakeTop(GaugeHeight);
				Side.TakeTop(Gap);
				Plan.Blows = Side;
			}
			else
			{
				Plan.Gauge = {Side.X, std::floor(Side.MiddleY() - GaugeHeight * 0.5f), Side.Width, GaugeHeight};
				Plan.Blows = {Side.X, Side.Bottom(), Side.Width, 0.0f};
			}
			return Plan;
		}

		/** A Deathblow as the list has it. */
		struct FListedBlow
		{
			const FBattlePanelDeathblow* Blow = nullptr;
			/** Else it is there to be read, for the player to press it themselves. */
			bool bLearned = true;

			bool CanTouch() const { return bLearned && Blow->bPossible; }
		};

		/** The Deathblows worth a button: on foot those the AP still reach; of a gear's also those its attack level is too low for, which say what it takes. With bGuides, after them those to learn. */
		std::vector<FListedBlow> BlowsOf(const FBattlePanelAttack& Attack, bool bGuides)
		{
			std::vector<FListedBlow> Blows;
			for (const bool bPossible : {true, false})
			{
				for (const FBattlePanelDeathblow& Blow : Attack.Deathblows)
				{
					if (Blow.bPossible == bPossible && (bPossible || Attack.bInGear) && Blow.Done < Blow.PressCount)
					{
						Blows.push_back({&Blow});
					}
				}
			}
			for (const FBattlePanelDeathblow& Blow : Attack.Teachable)
			{
				if (bGuides && Blow.bPossible && Blow.Done < Blow.PressCount)
				{
					Blows.push_back({&Blow, false});
				}
			}
			return Blows;
		}

		/** The buttons of a Deathblow one after the other, those pressed already darker. */
		void DrawSequence(const FBattleViewFrame& View, const FBattlePanelDeathblow& Blow, const FPanelRect& Room)
		{
			constexpr float Between = 1.0f;
			float Width = -Between;
			for (const EBattlePress Press : Blow.All())
			{
				Width += BattleParts::ButtonWidth(View.Canvas, View.Buttons.Of(Press)) + Between;
			}
			const float Scale = Width <= Room.Width ? 1.0f : 0.75f;
			float X = Room.X;
			std::size_t Index = 0;
			for (const EBattlePress Press : Blow.All())
			{
				const std::size_t Before = View.Canvas.Drawn();
				const EPadButton Button = View.Buttons.Of(Press);
				X += View.Canvas.FaceButton(X, Room.MiddleY(), Button, Scale) + Between * Scale;
				if (Index < Blow.Done)
				{
					View.Canvas.Dim(0.35f, Before);
				}
				++Index;
			}
		}

		void DrawTargets(const FBattleViewFrame& View, const FPlan& Plan)
		{
			const FBattlePanelFigures& Figures = View.Figures;
			const bool bChoice = Figures.Targets.size() > 1;
			// Three side by side have no room for the pointer too: the lit window says it.
			const bool bPoints = !bChoice || Plan.Columns < 3;
			constexpr float Margin = 4.0f;
			constexpr float Pointer = BattleParts::PointerWidth + 1.0f;
			constexpr float Roomy = 34.0f;
			const auto ChipAt = [&](int32 Place)
			{
				const int32 Columns = bChoice ? Plan.Columns : 1;
				return Plan.Targets.Row(Place / Columns, Plan.Rows, 3.0f).Column(Place % Columns, Columns, 3.0f);
			};
			// Fallen or gone, while the view stays until the turn is over.
			const auto IsGone = [&](const FBattlePanelTarget& Target) { return Figures.EnemyIn(Target.Slot) == nullptr && !Target.bUnseen; };
			const FPanelRect Chip = ChipAt(0);
			const float Scale = BattleParts::NameScale(View.Canvas, Figures.Enemies, Chip.Width - 2.0f * Margin - (bPoints ? Pointer : 0.0f), !View.bTells && Chip.Height >= Roomy ? 1.25f : 1.0f);
			const int32 Count = std::min(static_cast<int32>(Figures.Targets.size()), BattleLayout::MostEnemies);
			for (int32 Place = 0; Place < Count; ++Place)
			{
				const FBattlePanelTarget& Target = Figures.Targets[static_cast<std::size_t>(Place)];
				if ((bChoice ? View.IsLit(Target) : Target.bChosen) && !IsGone(Target))
				{
					View.Canvas.Window(ChipAt(Place), EPanelWindow::Lit);
				}
			}
			for (int32 Place = 0; Place < Count; ++Place)
			{
				const FBattlePanelTarget& Target = Figures.Targets[static_cast<std::size_t>(Place)];
				const FBattlePanelEnemy* const Enemy = Figures.EnemyIn(Target.Slot);
				const FPanelRect Rect = ChipAt(Place);
				FPanelRect Room = Rect.Inset(Margin);
				const std::size_t Before = View.Canvas.Drawn();
				if (IsGone(Target))
				{
					BattleParts::Choice(View.Canvas, Rect, false, false);
					BattleParts::NameWithin(View.Canvas, Room, Target.Name, Target.Twin, PanelInk::Faint, EPanelAlign::Middle, Scale);
					continue;
				}
				const int32 Zone = BattleZone::Slots + Target.Slot;
				const bool bLit = bChoice ? View.IsLit(Target) : Target.bChosen;
				BattleParts::Choice(View.Canvas, Rect, bLit);
				if (bLit && bPoints)
				{
					BattleParts::Pointer(View.Canvas, Room.X + BattleParts::PointerWidth, Rect.MiddleY());
					Room.TakeLeft(Pointer);
				}
				if (Enemy != nullptr)
				{
					BattleParts::Enemy(View.Canvas, Room, *Enemy, {.bTells = View.bTells, .Scale = Scale});
				}
				else
				{
					BattleParts::NameWithin(View.Canvas, Room, Target.Name, Target.Twin, PanelInk::Plain, EPanelAlign::Middle, Scale);
				}
				if (bChoice)
				{
					View.Zone(Zone, Rect);
				}
				if (!Target.bChosen)
				{
					// The blows are for somebody else, and it is too late to choose anew.
					View.Canvas.Dim(View.ButtonLight, Before);
				}
			}
		}

		void DrawAp(const FBattleViewFrame& View, const FPanelRect& Rect)
		{
			FPanelCanvas& Canvas = View.Canvas;
			const FBattlePanelAttack& Attack = View.Figures.Attack;
			constexpr float LabelWidth = 18.0f;
			constexpr float Step = 25.0f;
			constexpr float OrbScale = 1.5f;
			const int32 Count = std::max({Attack.ApAtStart, Attack.Ap, 1});
			const float Between = std::min(View.AttackStart.bDeathblows ? Step : 34.0f, (Rect.Width - LabelWidth) / static_cast<float>(Count));
			const float Scale = Between < Step ? 1.25f : Between < 33.0f ? OrbScale : 2.0f;
			const FPanelRect Label = Canvas.BoundsOf(EPanelSheet::Hud, BattleParts::ApLabel);
			Canvas.Picture(EPanelSheet::Hud, BattleParts::ApLabel, Rect.X + 2.0f, std::floor(Rect.MiddleY() - Label.Height * 0.5f));
			const auto OrbAt = [&](int32 Index) { return Rect.X + LabelWidth + Between * (static_cast<float>(Index) + 0.5f); };
			const int32 Spent = Count - Attack.Ap;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				BattleParts::ApOrb(Canvas, {OrbAt(Index), Rect.MiddleY()}, Index >= Spent, Scale);
			}
			// Each press over the AP it took, those of one joined by a line.
			int32 At = 0;
			for (const EBattlePress Press : Attack.Made)
			{
				const int32 Cost = std::min(static_cast<int32>(Press) + 1, std::max(Spent - At, 0));
				if (Cost <= 0)
				{
					break;
				}
				const float First = OrbAt(At);
				const float Last = OrbAt(At + Cost - 1);
				const EPadButton Button = View.Buttons.Of(Press);
				const float ButtonScale = Scale >= 2.0f ? 1.5f : 1.0f;
				Canvas.Fill({First, Rect.MiddleY() - 1.0f, Last - First, 2.0f}, {120, 118, 128});
				Canvas.FaceButton((First + Last - BattleParts::ButtonWidth(Canvas, Button, ButtonScale)) * 0.5f, Rect.MiddleY(), Button, ButtonScale);
				At += Cost;
			}
		}

		void DrawFuel(const FBattleViewFrame& View, const FPanelRect& Rect)
		{
			FPanelCanvas& Canvas = View.Canvas;
			const FBattlePanelAttack& Attack = View.Figures.Attack;
			const FBattlePanelMember& Member = View.Figures.Members[static_cast<std::size_t>(std::max(View.Figures.Actor, 0))];
			float X = Rect.X;
			if (Member.MaxFuel > 0)
			{
				constexpr float BarWidth = 76.0f;
				Canvas.Picture(EPanelSheet::Hud, BattleParts::FuelLabel, X, Rect.Y + 1.0f);
				Canvas.Number(X + BarWidth, Rect.Y + 1.0f, Member.Fuel, EPanelDigits::Small, FPanelCanvas::InkOf(Member.Fuel, Member.MaxFuel), EPanelAlign::Right);
				BattleParts::Bar(Canvas, {X, Rect.Y + 12.0f, BarWidth, 6.0f}, BattleParts::EBar::Fuel, Member.Fuel, Member.MaxFuel);
				X += BarWidth + 8.0f;
				BattleParts::AttackLevel(Canvas, X, Rect.Y - 1.0f, Member.AttackLevel, Member.InfinityTurns, 2.0f);
				X += 46.0f;
			}
			for (const EBattlePress Press : Attack.Made)
			{
				const EPadButton Button = View.Buttons.Of(Press);
				Canvas.FaceButton(X, Rect.MiddleY(), Button, 1.25f);
				X += BattleParts::ButtonWidth(Canvas, Button, 1.25f) + 3.0f;
			}
		}

		void DrawBlows(const FBattleViewFrame& View, const FPanelRect& Area)
		{
			FPanelCanvas& Canvas = View.Canvas;
			const std::vector<FListedBlow> Blows = BlowsOf(View.Figures.Attack, View.bGuides);
			if (Blows.empty())
			{
				return;
			}
			if (View.Scroll.CanMove())
			{
				View.Zone(BattleZone::List, Area, EPanelZone::Pulled);
			}
			View.Scroll.DrawBar(Canvas, {Area.X, Area.Y, Area.Width + 3.0f, Area.Height});
			// The light of a held one goes past the sides, and where nothing is pulled also up and down.
			const FPanelRect All{0.0f, 0.0f, Area.Right() + Gap, BattleLayout::Bar.Bottom()};
			const FPanelCanvas::FClip Clip(Canvas, View.Scroll.CanMove() ? FPanelRect{All.X, Area.Y, All.Width, Area.Height} : All);
			const auto PlaceOf = [&](std::size_t Index)
			{
				FPanelRect Rect = Area.Column(static_cast<int32>(Index % 2), 2, Gap);
				Rect.Y = Area.Y + BlowStep * static_cast<float>(Index / 2) - View.Scroll.Offset();
				Rect.Height = BlowHeight;
				return Rect;
			};
			const auto DrawOne = [&](const FListedBlow& Listed, const FPanelRect& Rect, bool bLit)
			{
				const FBattlePanelDeathblow& Blow = *Listed.Blow;
				const int32 Zone = BattleZone::Deathblows + BattleZone::NumberOf(Blow.All());
				Canvas.Window(Rect, bLit ? EPanelWindow::Lit : Listed.CanTouch() ? EPanelWindow::Slim : EPanelWindow::Faint);
				const std::size_t Before = Canvas.Drawn();
				Canvas.TextWithin({Rect.X + 5.0f, Rect.Y + 1.0f, Rect.Width - 10.0f, 13.0f}, Blow.Name);
				DrawSequence(View, Blow, {Rect.X + 4.0f, Rect.Y + 14.0f, Rect.Width - 8.0f, 13.0f});
				if (View.Figures.Attack.bInGear)
				{
					Canvas.Number(Rect.Right() - 5.0f, Rect.Y + 16.0f, Blow.Cost, EPanelDigits::Small, FuelInk, EPanelAlign::Right);
					BattleParts::AttackLevel(Canvas, Rect.X + 40.0f, Rect.Y + 15.0f, Blow.Level);
				}
				if (!Listed.CanTouch())
				{
					// Those to learn are there to be read.
					Canvas.Dim(Listed.bLearned ? 0.4f : 0.65f, Before);
				}
				if (!Listed.bLearned)
				{
					return;
				}
				const float Top = std::max(Rect.Y, Area.Y);
				View.Zone(Zone, {Rect.X, Top, Rect.Width, std::min(Rect.Bottom(), Area.Bottom()) - Top});
			};
			for (const bool bLit : {true, false})
			{
				for (std::size_t Index = 0; Index < Blows.size(); ++Index)
				{
					const FListedBlow& Listed = Blows[Index];
					const FPanelRect Rect = PlaceOf(Index);
					const bool bSeen = Rect.Bottom() > Area.Y && Rect.Y < Area.Bottom();
					if (bSeen && (Listed.CanTouch() && View.IsHeld(BattleZone::Deathblows + BattleZone::NumberOf(Listed.Blow->All()))) == bLit)
					{
						DrawOne(Listed, Rect, bLit);
					}
				}
			}
		}

		std::string_view WordOf(EBattlePress Press)
		{
			switch (Press)
			{
			case EBattlePress::Weak: return OptionsText::SecondScreen::WeakAttack;
			case EBattlePress::Strong: return OptionsText::SecondScreen::StrongAttack;
			case EBattlePress::Fierce: break;
			}
			return OptionsText::SecondScreen::FierceAttack;
		}

		void DrawPress(const FBattleViewFrame& View, EBattlePress Press)
		{
			FPanelCanvas& Canvas = View.Canvas;
			const FBattlePanelAttack& Attack = View.Figures.Attack;
			const FBattlePanelPress& Figure = Attack.Of(Press);
			const FPanelRect Rect = BattleLayout::Press(Press);
			const int32 Zone = BattleZone::Presses + static_cast<int32>(Press);
			BattleParts::Choice(Canvas, Rect, Figure.bPossible && View.IsHeld(Zone), Figure.bPossible);
			const std::size_t Before = Canvas.Drawn();
			constexpr float ButtonScale = 2.0f;
			const EPadButton Button = View.Buttons.Of(Press);
			const float Width = BattleParts::ButtonWidth(Canvas, Button, ButtonScale);
			const float Left = Rect.X + 9.0f;
			Canvas.FaceButton(Left, Rect.MiddleY(), Button, ButtonScale);
			const FPanelRect Words{Left + Width + 7.0f, Rect.Y + 14.0f, Rect.Right() - 6.0f - (Left + Width + 7.0f), 18.0f};
			Canvas.TextWithin(Words, WordOf(Press), PanelInk::Plain, EPanelAlign::Left, 1.25f);
			const float Below = Words.Bottom() + 5.0f;
			if (Attack.bInGear)
			{
				if (Figure.Cost > 0)
				{
					Canvas.Picture(EPanelSheet::Hud, BattleParts::FuelLabel, Words.X, Below);
					Canvas.Number(Words.X + 20.0f, Below, Figure.Cost, EPanelDigits::Small);
				}
			}
			else
			{
				constexpr float Scale = 0.75f;
				constexpr float Size = BattleParts::OrbSize * Scale;
				const float Step = std::min(Size + 1.0f, (Words.Width - Size) / static_cast<float>(std::max(Figure.Cost - 1, 1)));
				for (int32 Index = 0; Index < Figure.Cost; ++Index)
				{
					BattleParts::ApOrb(Canvas, {Words.X + Size * 0.5f + Step * static_cast<float>(Index), Below + 4.0f}, true, Scale);
				}
			}
			if (Figure.Shots >= 0)
			{
				// What the gun it fires is loaded with, and how much of that is left.
				FPanelRect Gun{Rect.X + 9.0f, Rect.Bottom() - 16.0f, Rect.Width - 16.0f, 12.0f};
				Gun.Width -= Canvas.Number(Gun.Right(), Gun.Y + 2.0f, Figure.Shots, EPanelDigits::Small, FPanelCanvas::InkOf(Figure.Shots, 8), EPanelAlign::Right) + 4.0f;
				Canvas.TextWithin(Gun, Figure.Ammunition, PanelInk::Gold, EPanelAlign::Left, 0.75f);
			}
			if (!Figure.bPossible)
			{
				Canvas.Dim(0.35f, Before);
			}
			View.Zone(Zone, Rect, EPanelZone::AtOnce);
		}
	}

	bool BattleViews::ListsDeathblows(const FBattlePanelAttack& Attack, bool bGuides)
	{
		return !BlowsOf(Attack, bGuides).empty();
	}

	BattleViews::FListSpan BattleViews::AttackSpanOf(const FBattlePanelFigures& Figures, const FBattleViewFrame::FAttackStart& Start, bool bGuides)
	{
		if (!Start.bDeathblows)
		{
			return {};
		}
		const std::size_t Count = BlowsOf(Figures.Attack, bGuides).size();
		return {true, BlowStep * static_cast<float>((Count + 1) / 2) - (BlowStep - BlowHeight), PlanOf(Start).Blows.Height, 0.0f, 0.0f};
	}

	void BattleViews::DrawAttack(const FBattleViewFrame& View)
	{
		const FPlan Plan = PlanOf(View.AttackStart);
		for (const EBattlePress Press : {EBattlePress::Weak, EBattlePress::Strong, EBattlePress::Fierce})
		{
			if (View.Figures.Attack.Of(Press).bPossible)
			{
				GlowHeld(View, BattleZone::Presses + static_cast<int32>(Press), BattleLayout::Press(Press));
			}
		}
		GlowHeld(View, BattleZone::Back, BattleLayout::Back);
		DrawTargets(View, Plan);
		if (View.Figures.Attack.bInGear)
		{
			DrawFuel(View, Plan.Gauge);
		}
		else
		{
			DrawAp(View, Plan.Gauge);
		}
		// Whom they are for and what was pressed stay lit while the blows fall; what cannot be pressed meanwhile does not.
		const std::size_t Buttons = View.Canvas.Drawn();
		if (View.AttackStart.bDeathblows)
		{
			DrawBlows(View, Plan.Blows);
		}
		for (const EBattlePress Press : {EBattlePress::Weak, EBattlePress::Strong, EBattlePress::Fierce})
		{
			DrawPress(View, Press);
		}
		DrawBack(View, View.Figures.Attack.bCancelEndsTurn);
		View.Canvas.Dim(View.ButtonLight, Buttons);
	}
}
