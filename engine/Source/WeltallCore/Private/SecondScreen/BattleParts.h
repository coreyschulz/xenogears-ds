#pragma once

#include "Battle/BattlePanelFigures.h"
#include "Battle/BattleTouch.h"
#include "Foundation/Types.h"
#include "Input/PadState.h"
#include "SecondScreen/PanelCanvas.h"
#include "SecondScreen/PanelGeometry.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace Weltall
{
	/** What the battle page's views are put together from, drawn from the battle's figures alone. */
	namespace BattleParts
	{
		/** Frames of the battle's sheet: its written words for going back and for taking, and its small labels. */
		inline constexpr int32 ReturnWord = 0x32;
		inline constexpr int32 AcceptWord = 0x35;
		inline constexpr int32 TimeLabel = 0x8F;
		inline constexpr int32 ApLabel = 0x90;
		inline constexpr int32 FuelLabel = 0x91;
		/** The stroke between a small number and the most it can be. */
		inline constexpr int32 SmallSlash = 0x8D;

		/** Which of the controller's buttons the battle's own are on, which differs between the releases. */
		struct FButtons
		{
			explicit FButtons(bool bJapaneseCommands = false);

			EPadButton Of(EBattlePress Press) const { return Presses[static_cast<std::size_t>(Press)]; }

			std::array<EPadButton, 3> Presses{};
			EPadButton Confirm = EPadButton::Cross;
			EPadButton Cancel = EPadButton::Circle;
		};

		/** Colour with Light of its light, 0 to 1. */
		FDrawColor Lit(FDrawColor Colour, float Light);
		/** From From to To by Share. */
		FDrawColor Between(FDrawColor From, FDrawColor To, float Share);

		/** The window of something to choose, over its glow and those of its neighbours: lit where the cursor or a finger is on it. */
		void Choice(FPanelCanvas& Canvas, const FPanelRect& Rect, bool bLit, bool bEnabled = true);

		/** One of the battle's written words in the middle of Room; Own in the message font where the disc's sheet has no picture of it. */
		void Word(FPanelCanvas& Canvas, int32 Frame, std::string_view Own, const FPanelRect& Room);

		/** The rings that rest behind a page with little on it, about Middle: the shape the commands have on the console's screen. */
		void RestingRings(FPanelCanvas& Canvas, FPanelPoint Middle);

		/** An AP: the menus' orb, red while it is there to spend, about Middle. */
		void ApOrb(FPanelCanvas& Canvas, FPanelPoint Middle, bool bLeft, float Scale = 1.0f);
		inline constexpr float OrbSize = 16.0f;

		/** How wide one of the player's buttons is as FPanelCanvas::FaceButton draws it. */
		float ButtonWidth(const FPanelCanvas& Canvas, EPadButton Button, float Scale = 1.0f);

		/** The picture of the menus' red pointer that it shows after Seconds, running as it does. */
		int32 PointerFrame(double Seconds);
		/** That pointer beside what is chosen, its right end at Right. */
		inline constexpr float PointerWidth = 8.0f;
		void Pointer(FPanelCanvas& Canvas, float Right, float Middle, float Scale = 1.0f);

		/** How a member's panel is at the moment. */
		struct FMemberLook
		{
			EPanelWindow Window = EPanelWindow::Slim;
			/** What of their HP the gauge has not followed yet: they were hurt a moment ago. */
			float HpShown = 1.0f;
			/** Just hurt, from 1 down to 0. */
			float Hurt = 0.0f;
			/** Not to be chosen while others are. */
			bool bFaint = false;
			/** What they are asked takes EP: in a gear those are told in the place of its fuel. */
			bool bPaysEp = false;
		};
		void Member(FPanelCanvas& Canvas, const FPanelRect& Panel, const FBattlePanelMember& Member, const FMemberLook& Look);

		/** Whether a line of the disc's has nothing to read: some have their end alone. */
		bool IsBlank(std::string_view Line);

		/** An enemy's name and number as the page writes them; three question marks for one the game itself never names. */
		std::string NameOf(std::string_view Name, uint8 Twin);
		/** The size at which every name of Enemies has room in Width, Largest at the most: those side by side are written alike. */
		float NameScale(FPanelCanvas& Canvas, const std::vector<FBattlePanelEnemy>& Enemies, float Width, float Largest = 1.0f);
		/**
		 * NameOf in the middle of Rect's height. Where a line of Rect has no room for it, it goes on in a second one if there is
		 * height enough; else the name is cut short and the number is kept, which tells it from its like.
		 */
		void NameWithin(FPanelCanvas& Canvas, const FPanelRect& Rect, std::string_view Name, uint8 Twin, FDrawColor Ink, EPanelAlign Align, float Scale);

		/** How an enemy is told of. */
		struct FEnemyLook
		{
			/** Also what the game does not tell of them, as much of it as there is room for. */
			bool bTells = false;
			/** With a line for what they leave and for the words of what ails and helps them. */
			bool bMore = false;
			/** The size of the name (NameScale). */
			float Scale = 1.0f;
		};
		/** An enemy, its window drawn already or none. */
		void Enemy(FPanelCanvas& Canvas, const FPanelRect& Rect, const FBattlePanelEnemy& Enemy, const FEnemyLook& Look);

		/** An element, a small picture of it with its middle at At. */
		inline constexpr float ElementSize = 11.0f;
		void Element(FPanelCanvas& Canvas, FPanelPoint At, EBattleElement Which);

		/** Marks for what ails somebody and what helps them, side by side. */
		inline constexpr float StatusStep = 8.0f;
		void StatusMarks(FPanelCanvas& Canvas, float X, float Y, const std::vector<FBattlePanelStatus>& Statuses, int32 Most);

		/** A gauge filled with the battle's own gradient. */
		enum class EBar : uint8
		{
			Hp,
			Ep,
			Fuel,
		};
		void Bar(FPanelCanvas& Canvas, const FPanelRect& Rect, EBar Which, int32 Value, int32 Most, float Shown = -1.0f);

		/** A gear's attack level as so many lamps lit of three; in Infinity they are red, one for each of its last turns (0: all of them). */
		void AttackLevel(FPanelCanvas& Canvas, float X, float Y, int32 Level, int32 InfinityTurns = 0, float Scale = 1.0f);
	}
}
