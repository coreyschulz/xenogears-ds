#include "SecondScreen/BattleLayout.h"
#include "SecondScreen/BattleView.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace Weltall
{
	namespace
	{
		/** The cockpit's word for a Booster that runs. */
		constexpr int32 BoosterOn = 0xA2;

		/** How large a command's word is: as large as its button has room for, in quarters, which stay sharp. */
		float WordScale(const FPanelCanvas& Canvas, int32 Picture, const FPanelRect& Rect)
		{
			constexpr float Margin = 8.0f;
			const float Width = Canvas.BoundsOf(EPanelSheet::Hud, Picture).Width;
			for (const float Scale : {1.75f, 1.5f, 1.25f})
			{
				if (Width * Scale <= Rect.Width - 2.0f * Margin && Scale * 28.0f <= Rect.Height)
				{
					return Scale;
				}
			}
			return 1.0f;
		}

		/** What is told below a command's word, about Middle, where HasFigure says that something is. */
		void DrawFigure(FPanelCanvas& Canvas, const FBattlePanelFigures& Figures, const FBattlePanelMember& Member, const FBattlePanelCommand& Command, FPanelPoint Middle)
		{
			const auto Labelled = [&](int32 Label, const std::string& Prefix, int32 Value, FDrawColor Ink)
			{
				const FPanelRect Bounds = Canvas.BoundsOf(EPanelSheet::Hud, Label);
				const float Width = Bounds.Width + 3.0f + 6.0f * static_cast<float>(std::to_string(Value).size() + Prefix.size());
				float X = std::floor(Middle.X - Width * 0.5f);
				Canvas.Picture(EPanelSheet::Hud, Label, X, Middle.Y - Bounds.Height * 0.5f);
				X += Bounds.Width + 3.0f;
				if (!Prefix.empty())
				{
					Canvas.Text(X - 1.0f, Middle.Y - FPanelCanvas::TextHeight * 0.375f, Prefix, Ink, EPanelAlign::Left, 0.75f);
					X += 6.0f;
				}
				Canvas.Number(X, Middle.Y - 4.0f, Value, EPanelDigits::Small, Ink);
			};
			switch (Command.Command)
			{
			case EBattleRingCommand::Attack:
			{
				// What there is to strike with, as the three buttons say what each takes of it: side by side, or closer where a turn has more than the game gives.
				constexpr float Scale = 0.75f;
				const float Room = BattleLayout::Command(Command.Command).Width - 2.0f * BattleParts::OrbSize;
				const float Step = std::min(BattleParts::OrbSize * Scale + 1.0f, Room / static_cast<float>(std::max(Member.TurnAp - 1, 1)));
				const float First = Middle.X - Step * static_cast<float>(Member.TurnAp - 1) * 0.5f;
				for (int32 Index = 0; Index < Member.TurnAp; ++Index)
				{
					BattleParts::ApOrb(Canvas, {First + Step * static_cast<float>(Index), Middle.Y + 5.0f}, true, Scale);
				}
				break;
			}
			case EBattleRingCommand::Combo:
				Labelled(BattleParts::ApLabel, "", Member.StoredAp, PanelInk::Plain);
				break;
			case EBattleRingCommand::Board:
				Canvas.Number(Middle.X, Middle.Y - 4.0f, Member.GearHp, EPanelDigits::Small, FPanelCanvas::InkOf(Member.GearHp, Member.GearMaxHp), EPanelAlign::Middle, Member.GearMaxHp);
				break;
			case EBattleRingCommand::Charge:
				Labelled(BattleParts::FuelLabel, "+", Figures.Cockpit.ChargeFuel, PanelInk::Plain);
				break;
			case EBattleRingCommand::Booster:
				Canvas.PictureAbout(EPanelSheet::Hud, BoosterOn, Middle.X, Middle.Y, {.Scale = 1.5f});
				break;
			case EBattleRingCommand::Item:
			case EBattleRingCommand::Guard:
			case EBattleRingCommand::Ether:
			case EBattleRingCommand::Escape:
			case EBattleRingCommand::Special: break;
			}
		}

		bool HasFigure(const FBattlePanelFigures& Figures, const FBattlePanelMember& Member, EBattleRingCommand Command)
		{
			switch (Command)
			{
			case EBattleRingCommand::Attack: return !Member.bInGear && Member.TurnAp > 0;
			case EBattleRingCommand::Combo: return Member.StoredAp > 0;
			case EBattleRingCommand::Board: return Member.HasGear();
			case EBattleRingCommand::Charge: return Figures.Cockpit.ChargeFuel > 0;
			case EBattleRingCommand::Booster: return Member.bBooster;
			case EBattleRingCommand::Item:
			case EBattleRingCommand::Guard:
			case EBattleRingCommand::Ether:
			case EBattleRingCommand::Escape:
			case EBattleRingCommand::Special: break;
			}
			return false;
		}
	}

	void BattleViews::DrawRing(const FBattleViewFrame& View)
	{
		FPanelCanvas& Canvas = View.Canvas;
		const FBattlePanelFigures& Figures = View.Figures;
		const FBattlePanelMember Nobody;
		const FBattlePanelMember& Member = Figures.Actor >= 0 ? Figures.Members[static_cast<std::size_t>(Figures.Actor)] : Nobody;
		// One is lit: what a finger rests on, else what the pad's cursor is on.
		const auto IsHeld = [&](const FBattlePanelCommand& Command) { return Command.bEnabled && View.IsHeld(BattleZone::Commands + static_cast<int32>(Command.Command)); };
		const bool bAnyHeld = std::ranges::any_of(Figures.Commands, IsHeld);
		const auto IsLit = [&](const FBattlePanelCommand& Command) { return bAnyHeld ? IsHeld(Command) : Command.bChosen; };
		const auto DrawOne = [&](const FBattlePanelCommand& Command)
		{
			const FPanelRect Rect = BattleLayout::Command(Command.Command);
			BattleParts::Choice(Canvas, Rect, IsLit(Command), Command.bEnabled);
			const std::size_t Before = Canvas.Drawn();
			const bool bFigure = HasFigure(Figures, Member, Command.Command);
			const float Scale = WordScale(Canvas, Command.Picture, Rect);
			const float Up = bFigure ? 5.0f : 0.0f;
			Canvas.PictureAbout(EPanelSheet::Hud, Command.Picture, Rect.MiddleX(), Rect.MiddleY() - Up, {.Scale = Scale});
			if (bFigure)
			{
				const float Below = std::floor(Canvas.BoundsOf(EPanelSheet::Hud, Command.Picture).Height * Scale * 0.5f) + 5.0f;
				DrawFigure(Canvas, Figures, Member, Command, {Rect.MiddleX(), Rect.MiddleY() - Up + Below});
			}
			// Where a word leaves no room before it, the red window alone says it.
			const float Word = Rect.MiddleX() - Canvas.BoundsOf(EPanelSheet::Hud, Command.Picture).Width * Scale * 0.5f;
			if (IsLit(Command) && Word - 1.0f >= Rect.X + 2.0f + BattleParts::PointerWidth)
			{
				BattleParts::Pointer(Canvas, std::max(Word - 2.0f, Rect.X + 2.0f + BattleParts::PointerWidth), Rect.MiddleY() - Up);
			}
			if (!Command.bEnabled)
			{
				Canvas.Dim(0.35f, Before);
			}
			View.Zone(BattleZone::Commands + static_cast<int32>(Command.Command), Rect);
		};
		for (const FBattlePanelCommand& Command : Figures.Commands)
		{
			if (IsLit(Command))
			{
				Canvas.Window(BattleLayout::Command(Command.Command), EPanelWindow::Lit);
			}
		}
		for (const FBattlePanelCommand& Command : Figures.Commands)
		{
			DrawOne(Command);
		}
	}
}
