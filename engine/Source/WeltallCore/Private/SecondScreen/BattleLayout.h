#pragma once

#include "Battle/BattleTouch.h"
#include "Foundation/Types.h"
#include "SecondScreen/PanelGeometry.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace Weltall
{
	/**
	 * Where the battle's page has everything, in the second screen's pixels: the three members along the top at all times,
	 * and below them one thing at a time. What is touched most is the largest, and lies where the thumbs are, along the sides.
	 */
	namespace BattleLayout
	{
		inline constexpr float Gap = 3.0f;
		inline constexpr float MemberHeight = 62.0f;

		constexpr FPanelRect Member(int32 Place)
		{
			return {2.0f + 103.0f * static_cast<float>(Place), 2.0f, 100.0f, MemberHeight};
		}

		/** All below the members. */
		inline constexpr FPanelRect Area{2.0f, 68.0f, 306.0f, 200.0f};

		/** The commands: the inner ring's four around each other as the pad's directions choose them, the outer ring's above them, each over the one its direction reaches first. */
		constexpr FPanelRect Command(EBattleRingCommand Which)
		{
			constexpr float Side = 97.0f;
			constexpr float Middle = 106.0f;
			constexpr float Outer = 38.0f;
			constexpr float Inner = Area.Height - Outer - Gap;
			constexpr float HalfInner = (Inner - Gap) * 0.5f;
			constexpr float Top = Area.Y;
			constexpr float Below = Area.Y + Outer + Gap;
			constexpr float MiddleX = Area.X + Side + Gap;
			constexpr float RightX = MiddleX + Middle + Gap;
			switch (Which)
			{
			case EBattleRingCommand::Attack:
				return {RightX, Below, Side, Inner};
			case EBattleRingCommand::Item:
				return {MiddleX, Below + HalfInner + Gap, Middle, HalfInner};
			case EBattleRingCommand::Guard:
			case EBattleRingCommand::Charge:
				return {Area.X, Below, Side, Inner};
			case EBattleRingCommand::Ether:
				return {MiddleX, Below, Middle, HalfInner};
			case EBattleRingCommand::Combo:
			case EBattleRingCommand::Booster:
				return {RightX, Top, Side, Outer};
			case EBattleRingCommand::Escape:
				return {Area.X, Top, Side, Outer};
			case EBattleRingCommand::Board:
			case EBattleRingCommand::Special:
				break;
			}
			return {MiddleX, Top, Middle, Outer};
		}

		/** The strip along the bottom: the way back on its left, on its right what takes the choice, between them what is said of it. */
		inline constexpr float BarHeight = 30.0f;
		inline constexpr float BarButton = 74.0f;
		inline constexpr FPanelRect Bar{Area.X, Area.Y + Area.Height - BarHeight, Area.Width, BarHeight};
		inline constexpr FPanelRect Back{Bar.X, Bar.Y, BarButton, BarHeight};
		inline constexpr FPanelRect Take{Bar.X + Bar.Width - BarButton, Bar.Y, BarButton, BarHeight};
		inline constexpr FPanelRect Said{Bar.X + BarButton + Gap, Bar.Y, Bar.Width - 2.0f * (BarButton + Gap), BarHeight};

		/** All between the members and the strip. */
		inline constexpr FPanelRect Page{Area.X, Area.Y, Area.Width, Area.Height - BarHeight - Gap};

		/** The attack mode: its three buttons down the right side, one above the other from the least to the most; the rest on their left. */
		inline constexpr float PressWidth = 106.0f;
		constexpr FPanelRect Press(EBattlePress Which)
		{
			return FPanelRect{Area.X + Area.Width - PressWidth, Area.Y, PressWidth, Area.Height}.Row(static_cast<int32>(Which), 3, 4.0f);
		}
		inline constexpr FPanelRect AttackSide{Area.X, Area.Y, Area.Width - PressWidth - 4.0f, Area.Height - BarHeight - Gap};

		/** A list's cells: two columns, as the game's own cursor goes through them. */
		inline constexpr float RowHeight = 27.0f;
		inline constexpr int32 RowsShown = 6;
		inline constexpr FPanelRect List{Page.X, Page.Y, Page.Width, RowHeight * static_cast<float>(RowsShown) + 4.0f};

		/** The Combo menu: the queue, below it the seven Deathblows in two columns, and in the last cell the word to go, as the game's cursor finds them. */
		inline constexpr int32 ComboGo = 7;
		inline constexpr FPanelRect ComboQueue{Page.X, Page.Y, Page.Width, 24.0f};
		constexpr FPanelRect ComboCell(int32 Cell)
		{
			const FPanelRect Cells{Page.X, Page.Y + ComboQueue.Height + Gap, Page.Width, Page.Height - ComboQueue.Height - Gap};
			return Cells.Row(Cell / 2, 4, Gap).Column(Cell % 2, 2, 4.0f);
		}

		/** The enemies to choose from, as many as Count, about the page's middle: one below the other while they are few, else in two columns. */
		inline constexpr int32 MostEnemies = 8;
		constexpr FPanelRect Enemy(int32 Index, int32 Count)
		{
			constexpr float Highest = 62.0f;
			const int32 Columns = Count > 3 ? 2 : 1;
			const int32 Rows = std::max((Count + Columns - 1) / Columns, 1);
			const float Height = std::min(Page.Row(0, Rows, Gap).Height, Highest);
			const float Top = Page.Y + (Page.Height - (Height + Gap) * static_cast<float>(Rows) + Gap) * 0.5f;
			const FPanelRect Cell = Page.Column(Index % Columns, Columns, 4.0f);
			return {Cell.X, Top + (Height + Gap) * static_cast<float>(Index / Columns), Cell.Width, Height};
		}

		/** The enemies while nobody is asked, about the middle: their names, or with bTells all that is told of them. */
		constexpr FPanelRect Resting(int32 Index, int32 Count, bool bTells)
		{
			const bool bTwoColumns = Count > (bTells ? 3 : 4);
			const int32 Columns = bTwoColumns ? 2 : 1;
			const int32 Rows = (Count + Columns - 1) / Columns;
			const float Height = bTells ? (bTwoColumns ? 47.0f : 54.0f) : 28.0f;
			const float Between = bTells ? Gap : 6.0f;
			const float Width = bTwoColumns ? (Area.Width - 4.0f) * 0.5f : bTells ? 224.0f : 172.0f;
			const float Top = Area.MiddleY() - (Height * static_cast<float>(Rows) + Between * static_cast<float>(Rows - 1)) * 0.5f;
			// One left over stands in the middle of its row.
			const bool bAlone = !bTwoColumns || (Index == Count - 1 && Count % 2 != 0);
			const float Left = bAlone ? Area.MiddleX() - Width * 0.5f : Area.X + (Width + 4.0f) * static_cast<float>(Index % 2);
			return {Left, Top + (Height + Between) * static_cast<float>(Index / Columns), Width, Height};
		}
	}
}
