#include "SecondScreen/BattleLayout.h"
#include "SecondScreen/BattleView.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Weltall
{
	namespace
	{
		constexpr float RowHeight = BattleLayout::RowHeight;

		/** What a row costs in the colour its kind of cost has in the members' gauges. */
		constexpr FDrawColor EpInk{72, 108, 136};
		constexpr FDrawColor FuelInk{136, 104, 48};
		constexpr FDrawColor ApInk{136, 88, 40};
		constexpr FDrawColor ChanceInk{88, 104, 96};

		/** The light of what cannot be had; on the red of the cursor it takes more to be read. */
		constexpr float FaintLight = 0.4f;
		constexpr float FaintOnRed = 0.6f;

		/** The gears' Specials stand in one column, all else in two, as the game's cursor goes through them. */
		int32 ColumnsOf(EBattleAsk List)
		{
			return List == EBattleAsk::Specials ? 1 : 2;
		}

		FDrawColor CostInk(EBattleAsk List)
		{
			return List == EBattleAsk::EtherList ? EpInk : List == EBattleAsk::Specials ? FuelInk : PanelInk::Plain;
		}

		/** The cell of an entry within the list from Inside's top on. */
		FPanelRect CellOf(const FPanelRect& Inside, int32 Entry, int32 Columns)
		{
			FPanelRect Cell = Inside.Column(Entry % Columns, Columns, 2.0f);
			Cell.Y = Inside.Y + RowHeight * static_cast<float>(Entry / Columns);
			Cell.Height = RowHeight;
			return Cell;
		}

		/** The bar behind what the cursor is on, as the lists of the menus have it. */
		void DrawChosen(FPanelCanvas& Canvas, const FPanelRect& Cell)
		{
			Canvas.Gradient(Cell.Inset(0.5f), PanelColour::LitTop, PanelColour::LitBottom);
			BattleParts::Pointer(Canvas, Cell.X + BattleParts::PointerWidth + 3.0f, Cell.MiddleY());
		}

		void DrawRow(const FBattleViewFrame& View, const FBattlePanelRow& Row, const FPanelRect& Cell)
		{
			FPanelCanvas& Canvas = View.Canvas;
			const std::size_t Before = Canvas.Drawn();
			FPanelRect Room{Cell.X + 14.0f, Cell.Y, Cell.Width - 19.0f, Cell.Height};
			const float FigureY = std::floor(Cell.MiddleY() - 4.0f);
			const bool bItems = View.Figures.List == EBattleAsk::ItemList;
			if (const int32 Figure = bItems ? Row.Count : Row.Cost; Figure > 0)
			{
				const float Width = Canvas.Number(Room.Right(), FigureY, Figure, EPanelDigits::Small, CostInk(View.Figures.List), EPanelAlign::Right);
				Room.Width -= Width + 4.0f;
			}
			if (Row.Chance >= 0)
			{
				const float Width = Canvas.Text(Room.Right(), std::floor(Cell.MiddleY() - 5.0f), std::to_string(Row.Chance) + "%", ChanceInk, EPanelAlign::Right, 0.75f);
				Room.Width -= Width + 4.0f;
			}
			Canvas.TextWithin(Room, Row.Name);
			if (!Row.bUsable)
			{
				Canvas.Dim(Row.bChosen ? FaintOnRed : FaintLight, Before);
			}
		}

		/** The help of what is chosen, between the two buttons. */
		void DrawHelp(FPanelCanvas& Canvas, const FBattlePanelRow& Row)
		{
			const FPanelRect Area = BattleLayout::Said;
			std::vector<std::pair<std::string_view, FDrawColor>> Lines;
			for (const std::string& Line : Row.Help)
			{
				if (!BattleParts::IsBlank(Line))
				{
					Lines.emplace_back(Line, PanelInk::Plain);
				}
			}
			if (!BattleParts::IsBlank(Row.Whom))
			{
				Lines.emplace_back(Row.Whom, PanelInk::Gold);
			}
			const float LineHeight = Lines.size() > 2 ? 10.5f : 14.0f;
			float Top = Area.MiddleY() - LineHeight * static_cast<float>(Lines.size()) * 0.5f;
			for (const auto& [Line, Ink] : Lines)
			{
				Canvas.TextWithin({Area.X, Top, Area.Width, LineHeight}, Line, Ink, EPanelAlign::Middle, 0.75f);
				Top += LineHeight;
			}
		}
	}

	BattleViews::FListSpan BattleViews::ListSpanOf(EBattleView View, const FBattlePanelFigures& Figures)
	{
		if (View != EBattleView::List)
		{
			return {};
		}
		const int32 Columns = ColumnsOf(Figures.List);
		int32 Last = std::max(Figures.Cursor, 0);
		for (const FBattlePanelRow& Row : Figures.Rows)
		{
			Last = std::max<int32>(Last, Row.Entry);
		}
		const float Top = RowHeight * static_cast<float>(std::max(Figures.Cursor, 0) / Columns);
		return {true, RowHeight * static_cast<float>(Last / Columns + 1), RowHeight * static_cast<float>(BattleLayout::RowsShown), Top, Top + RowHeight};
	}

	void BattleViews::DrawList(const FBattleViewFrame& View)
	{
		FPanelCanvas& Canvas = View.Canvas;
		const FBattlePanelFigures& Figures = View.Figures;
		const int32 Columns = ColumnsOf(Figures.List);
		const FBattlePanelRow* const Chosen = Figures.ChosenRow();
		const bool bTakes = Chosen != nullptr && Chosen->bUsable;
		GlowHeld(View, BattleZone::Back, BattleLayout::Back);
		if (bTakes)
		{
			GlowHeld(View, BattleZone::Take, BattleLayout::Take);
		}
		Canvas.WindowOver(BattleLayout::List, EPanelWindow::Slim);
		const FPanelRect Inside = BattleLayout::List.Inset(2.0f);
		View.Zone(BattleZone::List, BattleLayout::List, EPanelZone::Pulled);
		const float Offset = View.Scroll.Offset();
		{
			const FPanelCanvas::FClip Clip(Canvas, Inside);
			if (Figures.Cursor >= 0)
			{
				DrawChosen(Canvas, CellOf(Inside, Figures.Cursor, Columns).Moved(0.0f, -Offset));
			}
			for (const FBattlePanelRow& Row : Figures.Rows)
			{
				const FPanelRect Cell = CellOf(Inside, Row.Entry, Columns).Moved(0.0f, -Offset);
				if (Cell.Bottom() <= Inside.Y || Cell.Y >= Inside.Bottom())
				{
					continue;
				}
				const int32 Zone = BattleZone::Rows + Row.Entry;
				if (!Row.bChosen && View.IsHeld(Zone))
				{
					Canvas.Shade(Cell.Inset(0.5f), EBlendMode::Add, {34, 26, 26});
				}
				DrawRow(View, Row, Cell);
				const float Top = std::max(Cell.Y, Inside.Y);
				View.Zone(Zone, {Cell.X, Top, Cell.Width, std::min(Cell.Bottom(), Inside.Bottom()) - Top});
			}
		}
		View.Scroll.DrawBar(Canvas, Inside);
		DrawBack(View);
		if (Chosen != nullptr)
		{
			DrawHelp(Canvas, *Chosen);
		}
		DrawTake(View, BattleLayout::Take, bTakes);
	}

	void BattleViews::DrawCombo(const FBattleViewFrame& View)
	{
		FPanelCanvas& Canvas = View.Canvas;
		const FBattlePanelFigures& Figures = View.Figures;
		const FBattlePanelCombo& Combo = Figures.Combo;

		// What is queued so far, and the AP that are left for more, of the most that are ever kept.
		FPanelRect Line = BattleLayout::ComboQueue;
		FPanelRect Pool = Line.TakeRight(72.0f);
		const FPanelRect Label = Canvas.BoundsOf(EPanelSheet::Hud, BattleParts::ApLabel);
		Canvas.Picture(EPanelSheet::Hud, BattleParts::ApLabel, Pool.X + 8.0f, std::floor(Pool.MiddleY() - Label.Height * 0.5f));
		Pool.Width -= Canvas.Number(Pool.Right() - 3.0f, std::floor(Pool.MiddleY() - 1.0f), FBattlePanelMember::MostStoredAp, EPanelDigits::Small, PanelInk::Quiet, EPanelAlign::Right) + 3.0f;
		Canvas.Picture(EPanelSheet::Hud, BattleParts::SmallSlash, Pool.Right() - 6.0f, std::floor(Pool.MiddleY() - 2.0f), {.Tint = PanelInk::Quiet});
		Canvas.Number(Pool.Right() - 6.0f, std::floor(Pool.MiddleY() - 9.0f), Combo.Pool, EPanelDigits::Script, PanelInk::Plain, EPanelAlign::Right);
		for (int32 Place = 0; Place < static_cast<int32>(FBattleTouch::MostPresses); ++Place)
		{
			const FPanelRect Slot = Line.Column(Place, static_cast<int32>(FBattleTouch::MostPresses), 3.0f);
			const FPanelPoint Middle{Slot.MiddleX(), Slot.MiddleY()};
			const bool bFilled = Place < static_cast<int32>(Combo.Queue.size());
			Canvas.Orb(Middle.X - 8.0f, Middle.Y - 8.0f, bFilled, bFilled ? PanelInk::Plain : PanelInk::Quiet);
			if (bFilled)
			{
				Canvas.Number(Middle.X + 0.5f, Middle.Y - 4.0f, Place + 1, EPanelDigits::Small, PanelInk::Plain, EPanelAlign::Middle);
			}
		}

		const auto DrawOne = [&](const FBattlePanelRow& Row)
		{
			const FPanelRect Rect = BattleLayout::ComboCell(Row.Entry);
			BattleParts::Choice(Canvas, Rect, Row.bChosen || (Row.bUsable && View.IsHeld(BattleZone::Rows + Row.Entry)), Row.bUsable);
			const std::size_t Before = Canvas.Drawn();
			FPanelRect Room{Rect.X + 14.0f, Rect.Y + 2.0f, Rect.Width - 20.0f, 16.0f};
			Room.Width -= Canvas.Number(Room.Right(), Room.Y + 4.0f, Row.Cost, EPanelDigits::Small, ApInk, EPanelAlign::Right) + 4.0f;
			Canvas.TextWithin(Room, Row.Name);
			if (Row.bChosen)
			{
				BattleParts::Pointer(Canvas, Rect.X + 12.0f, Room.MiddleY());
			}
			if (!Row.bUsable)
			{
				Canvas.Dim(Row.bChosen ? FaintOnRed : FaintLight, Before);
			}
			// Where in the queue it stands: as often as it is there.
			float X = Room.X + 6.0f;
			for (std::size_t Place = 0; Place < Combo.Queue.size(); ++Place)
			{
				if (Combo.Queue[Place] == Row.Entry)
				{
					Canvas.Disc({X, Rect.Bottom() - 8.0f}, 5.0f, {196, 40, 28});
					Canvas.Number(X + 0.5f, Rect.Bottom() - 12.0f, static_cast<int32>(Place) + 1, EPanelDigits::Small, PanelInk::Plain, EPanelAlign::Middle);
					X += 13.0f;
				}
			}
			View.Zone(BattleZone::Rows + Row.Entry, Rect);
		};
		GlowHeld(View, BattleZone::Back, BattleLayout::Back);
		if (!Combo.Queue.empty())
		{
			GlowHeld(View, BattleZone::Take, BattleLayout::ComboCell(BattleLayout::ComboGo));
		}
		if (const FBattlePanelRow* const Chosen = Figures.ChosenRow())
		{
			Canvas.Window(BattleLayout::ComboCell(Chosen->Entry), EPanelWindow::Lit);
		}
		else if (Combo.bGoChosen)
		{
			Canvas.Window(BattleLayout::ComboCell(BattleLayout::ComboGo), EPanelWindow::Lit);
		}
		else if (Figures.Cursor >= 0 && Figures.Cursor < BattleLayout::ComboGo)
		{
			// The pad's cursor goes over the places of the Deathblows not learned yet, too.
			const FPanelRect Empty = BattleLayout::ComboCell(Figures.Cursor);
			BattleParts::Choice(Canvas, Empty, false, false);
			BattleParts::Pointer(Canvas, Empty.X + 12.0f, Empty.MiddleY());
		}
		for (const FBattlePanelRow& Row : Figures.Rows)
		{
			DrawOne(Row);
		}
		DrawTakeCell(View, BattleLayout::ComboCell(BattleLayout::ComboGo), Combo.bGoChosen, !Combo.Queue.empty());
		DrawBack(View);
	}
}
