#include "SecondScreen/BattleView.h"

#include "Menu/OptionsText.h"
#include "SecondScreen/BattleLayout.h"
#include "SecondScreen/SecondScreen.h"

#include <algorithm>
#include <cmath>

namespace Weltall
{
	namespace
	{
		constexpr double RunSeconds = 0.32;
		constexpr float LeastRun = 6.0f;
		constexpr double WaySeconds = 0.06;
		/** From seeing where to put a finger to its being there; and the farthest that a list has slipped away by then, so that a long way does not take longer to be seen as over. */
		constexpr double SeenSeconds = 0.15;
		constexpr float FarthestSlipped = 40.0f;
		constexpr FDrawColor BarColour{112, 112, 120};

		constexpr FPanelRect WholeScreen{0.0f, 0.0f, static_cast<float>(FSecondScreen::Size.Width), static_cast<float>(FSecondScreen::Size.Height)};
	}

	void FBattleListScroll::Pull(float ByY)
	{
		bGoes = false;
		Run = 0.0f;
		At = std::clamp(At - ByY, 0.0f, Most);
	}

	void FBattleListScroll::Update(bool bHeld, double DeltaSeconds)
	{
		if (bHeld)
		{
			// It goes with the finger.
		}
		else if (bGoes)
		{
			At += (To - At) * static_cast<float>(1.0 - std::exp(-DeltaSeconds / WaySeconds));
			if (std::abs(To - At) < 0.25f)
			{
				At = To;
				bGoes = false;
			}
		}
		else if (Run != 0.0f)
		{
			At -= Run * static_cast<float>(DeltaSeconds);
			Run *= static_cast<float>(std::exp(-DeltaSeconds / RunSeconds));
			if (std::abs(Run) < LeastRun || At <= 0.0f || At >= Most)
			{
				Run = 0.0f;
			}
			At = std::clamp(At, 0.0f, Most);
		}
		const float Behind = std::clamp(Seen - At, -FarthestSlipped, FarthestSlipped);
		Seen = At + Behind * static_cast<float>(std::exp(-DeltaSeconds / SeenSeconds));
	}

	float FBattleListScroll::Slipped() const
	{
		return std::abs(At - Seen);
	}

	void FBattleListScroll::Fit(float Length, float Shown)
	{
		Window = Shown;
		Most = std::max(Length - Shown, 0.0f);
		At = std::min(At, Most);
		To = std::min(To, Most);
	}

	void FBattleListScroll::Show(float Top, float Bottom, bool bAtOnce)
	{
		const float From = bGoes ? To : At;
		To = std::clamp(std::clamp(From, Bottom - Window, std::max(Top, Bottom - Window)), 0.0f, Most);
		Run = 0.0f;
		bGoes = !bAtOnce && To != At;
		if (bAtOnce)
		{
			At = To;
			Seen = To;
		}
	}

	bool FBattleListScroll::Sees(float Top, float Bottom) const
	{
		const float From = bGoes ? To : At;
		return std::min(Bottom, From + Window) - std::max(Top, From) >= (Bottom - Top) * 0.5f;
	}

	float FBattleListScroll::Offset() const
	{
		return std::floor(At * 4.0f + 0.5f) * 0.25f;
	}

	void FBattleListScroll::DrawBar(FPanelCanvas& Canvas, const FPanelRect& Area) const
	{
		if (!CanMove())
		{
			return;
		}
		constexpr float Width = 2.0f;
		constexpr float Least = 12.0f;
		const float Length = std::max(Area.Height * Window / (Window + Most), Least);
		Canvas.Fill({Area.Right() - Width, Area.Y + (Area.Height - Length) * At / Most, Width, Length}, BarColour);
	}

	bool FBattleViewFrame::IsLit(const FBattlePanelTarget& Target) const
	{
		const auto Held = std::ranges::find_if(Figures.Targets, [this](const FBattlePanelTarget& One) { return IsHeld(BattleZone::Slots + One.Slot); });
		return Held == Figures.Targets.end() || Held->bChosen ? Target.bChosen : Held->Slot == Target.Slot;
	}

	void BattleViews::GlowHeld(const FBattleViewFrame& View, int32 Zone, const FPanelRect& Rect)
	{
		if (View.IsHeld(Zone))
		{
			View.Canvas.Window(Rect, EPanelWindow::Lit);
		}
	}

	void BattleViews::DrawBack(const FBattleViewFrame& View, bool bEndsTurn)
	{
		const FPanelRect& Rect = BattleLayout::Back;
		BattleParts::Choice(View.Canvas, Rect, View.IsHeld(BattleZone::Back));
		const float Button = View.Canvas.FaceButton(Rect.X + 5.0f, Rect.MiddleY(), View.Buttons.Cancel);
		FPanelRect Room = Rect.Inset(5.0f);
		Room.TakeLeft(Button + 2.0f);
		if (bEndsTurn)
		{
			View.Canvas.TextWithin(Room, OptionsText::SecondScreen::EndTurn, PanelInk::Plain, EPanelAlign::Middle);
		}
		else
		{
			BattleParts::Word(View.Canvas, BattleParts::ReturnWord, OptionsText::SecondScreen::Back, Room);
		}
		View.Zone(BattleZone::Back, Rect);
	}

	void BattleViews::DrawTake(const FBattleViewFrame& View, const FPanelRect& Rect, bool bEnabled)
	{
		BattleParts::Choice(View.Canvas, Rect, bEnabled && View.IsHeld(BattleZone::Take), bEnabled);
		const std::size_t Before = View.Canvas.Drawn();
		const float Button = View.Canvas.FaceButton(Rect.X + 5.0f, Rect.MiddleY(), View.Buttons.Confirm);
		FPanelRect Room = Rect.Inset(5.0f);
		Room.TakeLeft(Button + 2.0f);
		BattleParts::Word(View.Canvas, BattleParts::AcceptWord, OptionsText::SecondScreen::Accept, Room);
		if (!bEnabled)
		{
			View.Canvas.Dim(0.35f, Before);
		}
		View.Zone(BattleZone::Take, Rect);
	}

	void BattleViews::DrawTakeCell(const FBattleViewFrame& View, const FPanelRect& Rect, bool bChosen, bool bEnabled)
	{
		FPanelCanvas& Canvas = View.Canvas;
		// The pad's cursor can stand there also while there is nothing to take yet.
		BattleParts::Choice(Canvas, Rect, bChosen || (bEnabled && View.IsHeld(BattleZone::Take)), bEnabled);
		const std::size_t Before = Canvas.Drawn();
		FPanelRect Room = Rect.Inset(5.0f);
		if (bChosen)
		{
			Room.TakeLeft(BattleParts::PointerWidth + 4.0f);
			Room.TakeLeft(Canvas.FaceButton(Room.X, Rect.MiddleY(), View.Buttons.Confirm) + 2.0f);
		}
		BattleParts::Word(Canvas, BattleParts::AcceptWord, OptionsText::SecondScreen::Accept, Room);
		if (!bEnabled)
		{
			Canvas.Dim(bChosen ? 0.6f : 0.35f, Before);
		}
		if (bChosen)
		{
			BattleParts::Pointer(Canvas, Rect.X + 5.0f + BattleParts::PointerWidth, Rect.MiddleY());
		}
		View.Zone(BattleZone::Take, Rect);
	}

	void BattleViews::DrawGoOn(const FBattleViewFrame& View, FPanelPoint Middle)
	{
		constexpr float Scale = 1.5f;
		const int32 Frame = BattleParts::PointerFrame(View.Canvas.Seconds());
		constexpr float Between = 5.0f;
		const FPanelRect Arrow = View.Canvas.BoundsOf(EPanelSheet::Menu, Frame);
		const float Left = std::floor(Middle.X - (BattleParts::ButtonWidth(View.Canvas, View.Buttons.Confirm, Scale) + Between + Arrow.Height * Scale) * 0.5f);
		const float Button = View.Canvas.FaceButton(Left, Middle.Y, View.Buttons.Confirm, Scale);
		View.Canvas.PictureTurned(EPanelSheet::Menu, Frame, Left + Button + Between, std::floor(Middle.Y - Arrow.Width * Scale * 0.5f), {.Scale = Scale});
	}

	void BattleViews::DrawScene(const FBattleViewFrame& View)
	{
		const FPanelRect& Room = View.bMembers ? BattleLayout::Area : WholeScreen;
		const FPanelPoint Middle{Room.MiddleX(), Room.MiddleY()};
		BattleParts::RestingRings(View.Canvas, Middle);
		if (View.Mark > 0.0f)
		{
			const std::size_t Before = View.Canvas.Drawn();
			DrawGoOn(View, Middle);
			View.Canvas.Dim(View.Mark, Before);
		}
		if (View.Figures.Ask == EBattleAsk::PressOn)
		{
			View.Zone(BattleZone::Anywhere, WholeScreen);
		}
	}

	void BattleViews::DrawCalm(const FBattleViewFrame& View)
	{
		FPanelCanvas& Canvas = View.Canvas;
		const FBattlePanelFigures& Figures = View.Figures;
		BattleParts::RestingRings(Canvas, {BattleLayout::Area.MiddleX(), BattleLayout::Area.MiddleY()});
		const int32 Count = std::min(static_cast<int32>(Figures.Enemies.size()), BattleLayout::MostEnemies);
		constexpr float Margin = 6.0f;
		const float Scale = BattleParts::NameScale(Canvas, Figures.Enemies, BattleLayout::Resting(0, Count, View.bTells).Width - 2.0f * Margin);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Figures.Enemies[static_cast<std::size_t>(Index)].bActs)
			{
				Canvas.Window(BattleLayout::Resting(Index, Count, View.bTells), EPanelWindow::Plain);
			}
		}
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FBattlePanelEnemy& Enemy = Figures.Enemies[static_cast<std::size_t>(Index)];
			const FPanelRect Rect = BattleLayout::Resting(Index, Count, View.bTells);
			Canvas.WindowOver(Rect, Enemy.bActs ? EPanelWindow::Plain : EPanelWindow::Faint);
			BattleParts::Enemy(Canvas, Rect.Inset(Margin), Enemy, {.bTells = View.bTells, .bMore = true, .Scale = Scale});
		}
	}

	void BattleViews::DrawTarget(const FBattleViewFrame& View)
	{
		FPanelCanvas& Canvas = View.Canvas;
		const FBattlePanelFigures& Figures = View.Figures;
		std::vector<const FBattlePanelTarget*> Enemies;
		for (const FBattlePanelTarget& Target : Figures.Targets)
		{
			if (Target.bEnemy)
			{
				Enemies.push_back(&Target);
			}
		}
		const int32 Count = std::min(static_cast<int32>(Enemies.size()), BattleLayout::MostEnemies);
		const FBattlePanelRow* const Row = Figures.ChosenRow();
		// Most of what is for the party can be given to an enemy too, as the pad's cursor can go to them; it is not what is meant.
		const bool bForParty = Row != nullptr && Row->Side != EBattleSide::Enemies;
		constexpr float Margin = 6.0f;
		constexpr float Before = BattleParts::PointerWidth + 4.0f;
		const float Scale = BattleParts::NameScale(Canvas, Figures.Enemies, BattleLayout::Enemy(0, Count).Width - 2.0f * Margin - Before, View.bTells ? 1.0f : 1.25f);
		const bool bTakes = Figures.ChosenTarget() != nullptr;
		GlowHeld(View, BattleZone::Back, BattleLayout::Back);
		if (bTakes)
		{
			GlowHeld(View, BattleZone::Take, BattleLayout::Take);
		}
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (View.IsLit(*Enemies[static_cast<std::size_t>(Index)]))
			{
				Canvas.Window(BattleLayout::Enemy(Index, Count), EPanelWindow::Lit);
			}
		}
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const std::size_t First = Canvas.Drawn();
			const FBattlePanelTarget& Target = *Enemies[static_cast<std::size_t>(Index)];
			const FPanelRect Rect = BattleLayout::Enemy(Index, Count);
			const bool bLit = View.IsLit(Target);
			BattleParts::Choice(Canvas, Rect, bLit);
			FPanelRect Room = Rect.Inset(Margin);
			Room.TakeLeft(Before);
			if (bLit)
			{
				BattleParts::Pointer(Canvas, Room.X - 3.0f, Rect.MiddleY());
			}
			if (const FBattlePanelEnemy* const Enemy = Figures.EnemyIn(Target.Slot))
			{
				BattleParts::Enemy(Canvas, Room, *Enemy, {.bTells = View.bTells, .Scale = Scale});
			}
			else
			{
				BattleParts::NameWithin(Canvas, Room, Target.Name, Target.Twin, PanelInk::Plain, EPanelAlign::Left, Scale);
			}
			if (bForParty && !bLit)
			{
				Canvas.Dim(0.5f, First);
			}
			View.Zone(BattleZone::Slots + Target.Slot, Rect);
		}
		DrawBack(View);
		DrawTake(View, BattleLayout::Take, bTakes);
		if (Row == nullptr)
		{
			return;
		}
		if (Count > 0)
		{
			Canvas.TextWithin(BattleLayout::Said.Inset(4.0f), Row->Name, PanelInk::Gold, EPanelAlign::Middle);
			return;
		}
		// It is for one of the party, whose panels are above: the room below them says what it is.
		const FPanelPoint Middle{BattleLayout::Page.MiddleX(), BattleLayout::Page.MiddleY()};
		BattleParts::RestingRings(Canvas, Middle);
		constexpr float NameScale = 1.5f;
		constexpr float NameHeight = 24.0f;
		constexpr float LineHeight = 15.0f;
		const float Lines = static_cast<float>(std::ranges::count_if(Row->Help, [](const std::string& Line) { return !BattleParts::IsBlank(Line); }));
		FPanelRect Words{BattleLayout::Page.X + 20.0f, std::floor(Middle.Y - (NameHeight + LineHeight * Lines) * 0.5f), BattleLayout::Page.Width - 40.0f, NameHeight};
		Canvas.TextWithin(Words, Row->Name, PanelInk::Plain, EPanelAlign::Middle, NameScale);
		Words = {Words.X, Words.Bottom() + 1.0f, Words.Width, LineHeight};
		for (const std::string& Line : Row->Help)
		{
			if (!BattleParts::IsBlank(Line))
			{
				Canvas.TextWithin(Words, Line, PanelInk::Plain, EPanelAlign::Middle);
				Words.Y += LineHeight;
			}
		}
	}
}
