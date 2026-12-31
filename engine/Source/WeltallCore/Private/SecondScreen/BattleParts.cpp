#include "SecondScreen/BattleParts.h"

#include "Menu/MenuButtonIcons.h"
#include "Menu/OptionsText.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace Weltall::BattleParts
{
	namespace
	{
		/** The kernel's bits for the battle's buttons (MenuRoleButton): the least press, the middle one, the greatest with the confirm, the cancel. */
		constexpr uint16 WeakRole = 0x80;
		constexpr uint16 StrongRole = 0x10;
		constexpr uint16 ConfirmRole = 0x20;
		constexpr uint16 CancelRole = 0x40;

		/** The menus' list pointer, five pictures of it, and how long it shows each. */
		constexpr int32 PointerFrames = 0x15B;
		constexpr int32 PointerFrameCount = 5;
		constexpr double PointerSeconds = 3.0 / 60.0;

		/** The menus' orb, grey and red. */
		constexpr int32 GreyOrb = 0x109;
		constexpr int32 RedOrb = 0x116;

		/** A bar's colours from its left to its right, as the members' panels of the other pages have them. */
		struct FBarColours
		{
			FDrawColor Left;
			FDrawColor Right;
		};
		constexpr FBarColours HpBar{{36, 132, 92}, {132, 236, 150}};
		constexpr FBarColours EpBar{{44, 72, 188}, {120, 200, 255}};
		constexpr FBarColours FuelBar{{168, 92, 24}, {255, 206, 88}};
		constexpr FBarColours LowBar{{170, 120, 0}, {255, 232, 60}};
		constexpr FBarColours CriticalBar{{140, 16, 12}, {255, 72, 48}};
		constexpr FDrawColor LostHp{168, 28, 20};

		/** The time gauge's own: the first screen's runs from a dark green into a light that moves along it. */
		constexpr FBarColours TimeBar{{8, 66, 40}, {126, 186, 170}};
		constexpr FDrawColor TimeFull{214, 246, 236};

		constexpr FDrawColor BadInk{168, 70, 58};
		constexpr FDrawColor GoodInk{70, 148, 104};
		constexpr FDrawColor BadMark{236, 52, 36};
		constexpr FDrawColor GoodMark{72, 224, 124};

		/** A line that says several things says one after the other; one that is too long for its place goes by, so many pixels a second. */
		constexpr double OwnSeconds = 2.4;
		constexpr double StatusSeconds = 1.6;
		constexpr double GoesPerSecond = 40.0;

		constexpr float PortraitX = 2.0f;
		constexpr float ColumnX = 51.0f;
		constexpr float ColumnWidth = 46.0f;

		/** Own, which may be empty, and then the words of each of Statuses that the disc has any for, in turn in the one line Rect at Scale. */
		void TellInTurn(FPanelCanvas& Canvas, const FPanelRect& Rect, std::string_view Own, FDrawColor OwnInk, const std::vector<FBattlePanelStatus>& Statuses, float Scale)
		{
			struct FSaying
			{
				std::string_view Words;
				FDrawColor Ink;
				float Scale = 1.0f;
				float TooWide = 0.0f;
				double Seconds = 0.0;
			};
			std::vector<FSaying> Sayings;
			double All = 0.0;
			const auto Add = [&](std::string_view Words, FDrawColor Ink, double Seconds)
			{
				constexpr float Smallest = 0.75f;
				const float Size = Canvas.TextWidth(Words, Scale) <= Rect.Width ? Scale : Smallest;
				const float TooWide = std::max(Canvas.TextWidth(Words, Size) - Rect.Width, 0.0f);
				Sayings.push_back({Words, Ink, Size, TooWide, Seconds + static_cast<double>(TooWide) / GoesPerSecond});
				All += Sayings.back().Seconds;
			};
			if (!Own.empty())
			{
				Add(Own, OwnInk, OwnSeconds);
			}
			for (const FBattlePanelStatus& Status : Statuses)
			{
				if (!Status.Name.empty())
				{
					Add(Status.Name, Status.bGood ? GoodInk : BadInk, StatusSeconds);
				}
			}
			double At = All > 0.0 ? std::fmod(Canvas.Seconds(), All) : 0.0;
			for (const FSaying& Saying : Sayings)
			{
				if (At >= Saying.Seconds)
				{
					At -= Saying.Seconds;
					continue;
				}
				// Its beginning and its end are there for a while to be read.
				const double Still = (Saying.Seconds - static_cast<double>(Saying.TooWide) / GoesPerSecond) * 0.5;
				const float Gone = std::clamp(static_cast<float>((At - Still) * GoesPerSecond), 0.0f, Saying.TooWide);
				const FPanelCanvas::FClip Clip(Canvas, {Rect.X, Rect.Y - 2.0f, Rect.Width + 1.0f, Rect.Height + 4.0f});
				Canvas.Text(Rect.X - std::floor(Gone * 4.0f) * 0.25f, std::floor(Rect.MiddleY() - FPanelCanvas::TextHeight * Saying.Scale * 0.5f + 0.5f), Saying.Words, Saying.Ink,
					EPanelAlign::Left, Saying.Scale);
				return;
			}
		}

		void TimeGauge(FPanelCanvas& Canvas, const FPanelRect& Rect, float Share, bool bFlashes)
		{
			const float Flash = bFlashes ? Canvas.Pulse(0.6) : 0.0f;
			Canvas.Gauge(Rect, Share, Between(TimeBar.Left, TimeFull, Flash), Between(TimeBar.Right, TimeFull, Flash));
			const FPanelRect Inside = Rect.Inset(1.0f);
			const float Filled = Inside.Width * std::clamp(Share, 0.0f, 1.0f);
			if (Filled < 1.0f)
			{
				return;
			}
			// The light that runs along the first screen's own gauges.
			constexpr float Length = 18.0f;
			constexpr double RunSeconds = 1.5;
			const float Run = static_cast<float>(std::fmod(Canvas.Seconds(), RunSeconds) / RunSeconds) * (Inside.Width + 2.0f * Length) - Length;
			const FPanelCanvas::FClip Clip(Canvas, {Inside.X, Inside.Y, Filled, Inside.Height});
			const FPanelCanvas::FMix Lighter(Canvas, EBlendMode::Add);
			Canvas.GradientAcross({Inside.X + Run - Length, Inside.Y, Length, Inside.Height}, PanelColour::Black, {70, 82, 78});
			Canvas.GradientAcross({Inside.X + Run, Inside.Y, Length, Inside.Height}, {70, 82, 78}, PanelColour::Black);
		}

		/** A picture of the elements' on its own dark disc, about At. */
		void Badge(FPanelCanvas& Canvas, FPanelPoint At, FDrawColor Edge)
		{
			Canvas.Disc(At, ElementSize * 0.5f, Edge);
			Canvas.Disc(At, ElementSize * 0.5f - 0.75f, {14, 14, 20});
		}
	}

	FButtons::FButtons(bool bJapaneseCommands)
		: Presses{MenuRoleButton(WeakRole, bJapaneseCommands), MenuRoleButton(StrongRole, bJapaneseCommands), MenuRoleButton(ConfirmRole, bJapaneseCommands)},
		  Confirm(MenuRoleButton(ConfirmRole, bJapaneseCommands)), Cancel(MenuRoleButton(CancelRole, bJapaneseCommands))
	{
	}

	FDrawColor Lit(FDrawColor Colour, float Light)
	{
		const float Share = std::clamp(Light, 0.0f, 1.0f);
		const auto Channel = [Share](uint8 Value) { return static_cast<uint8>(std::lround(static_cast<float>(Value) * Share)); };
		return {Channel(Colour.R), Channel(Colour.G), Channel(Colour.B)};
	}

	FDrawColor Between(FDrawColor From, FDrawColor To, float Share)
	{
		const float Way = std::clamp(Share, 0.0f, 1.0f);
		const auto Channel = [Way](uint8 A, uint8 B) { return static_cast<uint8>(std::lround(static_cast<float>(A) + (static_cast<float>(B) - static_cast<float>(A)) * Way)); };
		return {Channel(From.R, To.R), Channel(From.G, To.G), Channel(From.B, To.B)};
	}

	void Choice(FPanelCanvas& Canvas, const FPanelRect& Rect, bool bLit, bool bEnabled)
	{
		Canvas.WindowOver(Rect, bLit ? EPanelWindow::Lit : bEnabled ? EPanelWindow::Slim : EPanelWindow::Faint);
	}

	void Word(FPanelCanvas& Canvas, int32 Frame, std::string_view Own, const FPanelRect& Room)
	{
		if (Canvas.HasPicture(EPanelSheet::Hud, Frame))
		{
			Canvas.PictureAbout(EPanelSheet::Hud, Frame, Room.MiddleX(), Room.MiddleY());
			return;
		}
		Canvas.TextWithin(Room, Own, PanelInk::Plain, EPanelAlign::Middle);
	}

	float ButtonWidth(const FPanelCanvas& Canvas, EPadButton Button, float Scale)
	{
		constexpr float Own = 12.0f;
		const float Width = Canvas.PadButtonWidth(Button, Scale);
		return Width > 0.0f ? Width : Own * Scale;
	}

	void RestingRings(FPanelCanvas& Canvas, FPanelPoint Middle)
	{
		Canvas.Disc(Middle, 90.0f, {38, 33, 25}, 88.5f);
		Canvas.Disc(Middle, 84.0f, {25, 23, 22}, 83.0f);
		Canvas.Disc(Middle, 46.0f, {20, 19, 20}, 45.0f);
	}

	void ApOrb(FPanelCanvas& Canvas, FPanelPoint Middle, bool bLeft, float Scale)
	{
		const float Half = OrbSize * Scale * 0.5f;
		Canvas.Picture(EPanelSheet::Menu, bLeft ? RedOrb : GreyOrb, Middle.X - Half, Middle.Y - Half, {.Tint = bLeft ? PanelInk::Plain : PanelInk::Quiet, .Scale = Scale});
	}

	int32 PointerFrame(double Seconds)
	{
		return PointerFrames + PointerFrameCount - 1 - static_cast<int32>(std::fmod(Seconds / PointerSeconds, PointerFrameCount));
	}

	void Pointer(FPanelCanvas& Canvas, float Right, float Middle, float Scale)
	{
		const int32 Frame = PointerFrame(Canvas.Seconds());
		const FPanelRect Bounds = Canvas.BoundsOf(EPanelSheet::Menu, Frame);
		Canvas.Picture(EPanelSheet::Menu, Frame, Right - Bounds.Width * Scale, std::floor(Middle - Bounds.Height * Scale * 0.5f + 0.5f), {.Scale = Scale});
	}

	void Bar(FPanelCanvas& Canvas, const FPanelRect& Rect, EBar Which, int32 Value, int32 Most, float Shown)
	{
		const FBarColours& Own = Which == EBar::Hp ? HpBar : Which == EBar::Ep ? EpBar : FuelBar;
		const FBarColours& Colours = Most / 8 >= Value ? CriticalBar : Most / 4 >= Value ? LowBar : Own;
		const float Share = Most > 0 ? static_cast<float>(Value) / static_cast<float>(Most) : 0.0f;
		Canvas.Gauge(Rect, Share, Colours.Left, Colours.Right);
		if (Shown > Share)
		{
			const FPanelRect Inside = Rect.Inset(1.0f);
			Canvas.Fill({Inside.X + Inside.Width * Share, Inside.Y, Inside.Width * (std::min(Shown, 1.0f) - Share), Inside.Height}, LostHp);
		}
	}

	void StatusMarks(FPanelCanvas& Canvas, float X, float Y, const std::vector<FBattlePanelStatus>& Statuses, int32 Most)
	{
		constexpr float Half = 3.0f;
		const int32 Count = std::min(static_cast<int32>(Statuses.size()), Most);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const bool bGood = Statuses[static_cast<std::size_t>(Index)].bGood;
			const FPanelPoint At{X + StatusStep * static_cast<float>(Index) + Half + 1.0f, Y + Half + 1.0f};
			const auto Shape = [&](float Grown, FDrawColor Colour)
			{
				const float Tip = (bGood ? -1.0f : 1.0f) * (Half + Grown * 1.4f);
				const float Base = (bGood ? 1.0f : -1.0f) * (Half - 1.0f + Grown * 0.8f);
				Canvas.Triangle({{{At.X, At.Y + Tip}, {At.X - Half - Grown * 1.3f, At.Y + Base}, {At.X + Half + Grown * 1.3f, At.Y + Base}}}, Colour);
			};
			Shape(1.0f, PanelColour::Black);
			Shape(0.0f, bGood ? GoodMark : BadMark);
		}
	}

	void AttackLevel(FPanelCanvas& Canvas, float X, float Y, int32 Level, int32 InfinityTurns, float Scale)
	{
		constexpr int32 Lamps = 3;
		const float Width = 5.0f * Scale;
		const float Height = 7.0f * Scale;
		const float Step = 6.0f * Scale;
		const bool bInfinity = Level >= FBattlePanelMember::InfinityLevel;
		Canvas.Fill({X - 1.0f, Y - 1.0f, Step * Lamps + 3.0f, Height + 4.0f}, {104, 146, 138});
		Canvas.Fill({X, Y, Step * Lamps + 1.0f, Height + 2.0f}, {6, 10, 8});
		for (int32 Lamp = 0; Lamp < Lamps; ++Lamp)
		{
			const FPanelRect Place{X + 1.0f + Step * static_cast<float>(Lamp), Y + 1.0f, Width, Height};
			if (bInfinity)
			{
				const float Glow = InfinityTurns > 0 && Lamp >= InfinityTurns ? 0.2f : 0.7f + 0.3f * Canvas.Pulse(0.8);
				Canvas.Gradient(Place, Lit({255, 120, 88}, Glow), Lit({216, 20, 12}, Glow));
			}
			else if (Lamp < Level)
			{
				Canvas.Gradient(Place, {150, 255, 130}, {24, 196, 36});
			}
			else
			{
				Canvas.Fill(Place, {18, 44, 22});
			}
		}
	}

	void Member(FPanelCanvas& Canvas, const FPanelRect& Panel, const FBattlePanelMember& Member, const FMemberLook& Look)
	{
		if (!Member.bThere)
		{
			const std::size_t Empty = Canvas.Drawn();
			Canvas.Window(Panel, EPanelWindow::Faint);
			Canvas.Dim(0.35f, Empty);
			return;
		}
		Canvas.Window(Panel, Look.Window);
		if (Look.Window == EPanelWindow::Plain)
		{
			// Whose turn it is, seen from the corner of an eye: their panel is lit from within, and its line is gold.
			Canvas.Shade(Panel.Inset(1.0f), EBlendMode::Add, {44, 33, 10});
			Canvas.Outline(Panel.Inset(1.0f), 1.0f, {255, 214, 120});
		}
		const std::size_t Before = Canvas.Drawn();
		const bool bGear = Member.bInGear && Member.HasGear();
		const float Bottom = Panel.Y + PortraitX + static_cast<float>(FPanelArt::PortraitSize);
		{
			const FPanelCanvas::FClip Clip(Canvas, Panel.Inset(2.0f));
			Canvas.Portrait(Member.Character, Panel.X + PortraitX, Panel.Y + PortraitX, {.Tint = Member.bDown ? FDrawColor{52, 50, 62} : PanelInk::Plain});
		}
		if (Look.Hurt > 0.0f)
		{
			const uint8 Red = static_cast<uint8>(150.0f * Look.Hurt);
			Canvas.Shade(Panel.Inset(2.0f), EBlendMode::Add, {Red, static_cast<uint8>(Red / 8), static_cast<uint8>(Red / 8)});
		}
		StatusMarks(Canvas, Panel.X + 3.0f, Panel.Y + 3.0f, Member.Statuses, 5);
		if (bGear)
		{
			// At level 0 there is nothing to tell yet.
			if (Member.AttackLevel > 0)
			{
				AttackLevel(Canvas, Panel.X + 4.0f, Bottom - 11.0f, Member.AttackLevel, Member.InfinityTurns);
			}
		}
		else if (Member.StoredAp > 0)
		{
			Canvas.Picture(EPanelSheet::Hud, ApLabel, Panel.X + 2.0f, Bottom - 8.0f);
			// In gold there is no room for more.
			Canvas.Number(Panel.X + 15.0f, Bottom - 9.0f, Member.StoredAp, EPanelDigits::Small, Member.StoredAp < FBattlePanelMember::MostStoredAp ? PanelInk::Plain : PanelInk::Gold);
		}

		const FPanelRect Column{Panel.X + ColumnX, Panel.Y + 3.0f, ColumnWidth, 48.0f};
		const std::string Name = Member.Twin > 0 ? NameOf(Member.Name, Member.Twin) : Member.Name;
		TellInTurn(Canvas, {Column.X, Column.Y, Column.Width, 12.0f}, Name, PanelInk::Plain, Member.Statuses, 1.0f);
		const int32 Hp = bGear ? Member.GearHp : Member.Hp;
		const int32 MaxHp = bGear ? Member.GearMaxHp : Member.MaxHp;
		const FDrawColor HpInk = FPanelCanvas::InkOf(Hp, MaxHp);
		// A gear's have five places: there is room for no more than those.
		float Right = Column.Right() + 1.0f;
		if (!bGear)
		{
			const std::string Most = std::to_string(MaxHp);
			const float Width = 6.0f * static_cast<float>(Most.size());
			Canvas.Number(Right, Panel.Y + 21.0f, MaxHp, EPanelDigits::Small, HpInk, EPanelAlign::Right);
			Canvas.Picture(EPanelSheet::Hud, SmallSlash, Right - Width - 7.0f, Panel.Y + 20.0f, {.Tint = HpInk});
			Right -= Width + 6.0f;
		}
		Canvas.Number(Right, Panel.Y + 13.0f, Hp, EPanelDigits::Script, HpInk, EPanelAlign::Right);
		Bar(Canvas, {Column.X, Panel.Y + 31.0f, Column.Width, 4.0f}, EBar::Hp, Hp, MaxHp, Look.HpShown);
		const bool bFuel = bGear && !Look.bPaysEp;
		const int32 Value = bFuel ? Member.Fuel : Member.Ep;
		const int32 Most = bFuel ? Member.MaxFuel : Member.MaxEp;
		if (!bFuel || Most > 0)
		{
			Canvas.Number(Column.Right(), Panel.Y + 37.0f, Value, EPanelDigits::Small, FPanelCanvas::InkOf(Value, Most), EPanelAlign::Right, bFuel ? -1 : Most);
			Bar(Canvas, {Column.X, Panel.Y + 46.0f, Column.Width, 4.0f}, bFuel ? EBar::Fuel : EBar::Ep, Value, Most);
			if (bGear && !bFuel)
			{
				Canvas.Text(Column.X, Panel.Y + 36.0f, "EP", PanelInk::Gold, EPanelAlign::Left, 0.75f);
			}
		}
		TimeGauge(Canvas, {Panel.X + 25.0f, Panel.Y + 53.0f, Panel.Width - 28.0f, 6.0f}, Member.bDown ? 0.0f : Member.Gauge, Member.Gauge >= 1.0f && !Member.bDown);
		Canvas.Picture(EPanelSheet::Hud, TimeLabel, Panel.X + 3.0f, Panel.Y + 51.0f);
		if (Look.bFaint)
		{
			Canvas.Dim(0.4f, Before);
		}
	}

	bool IsBlank(std::string_view Line)
	{
		return Line.find_first_not_of(" \n") == std::string_view::npos;
	}

	std::string NameOf(std::string_view Name, uint8 Twin)
	{
		std::string Written(Name.empty() ? "???" : Name);
		if (Twin > 0)
		{
			Written += ' ' + std::to_string(Twin);
		}
		return Written;
	}

	float NameScale(FPanelCanvas& Canvas, const std::vector<FBattlePanelEnemy>& Enemies, float Width, float Largest)
	{
		for (const float Scale : {1.25f, 1.0f})
		{
			if (Scale <= Largest && std::ranges::all_of(Enemies, [&](const FBattlePanelEnemy& Enemy) { return Canvas.TextWidth(NameOf(Enemy.Name, Enemy.Twin), Scale) <= Width; }))
			{
				return Scale;
			}
		}
		return 0.75f;
	}

	void NameWithin(FPanelCanvas& Canvas, const FPanelRect& Rect, std::string_view Name, uint8 Twin, FDrawColor Ink, EPanelAlign Align, float Scale)
	{
		std::string Written = NameOf(Name, Twin);
		const float X = Align == EPanelAlign::Left ? Rect.X : Align == EPanelAlign::Middle ? Rect.MiddleX() : Rect.Right();
		constexpr float LineHeight = 10.0f;
		// All of a kind the same way, though a 1 takes less room than the other numbers.
		if (Rect.Height >= 2.0f * LineHeight && Canvas.TextWidth(Twin > 0 ? NameOf(Name, 2) : Written, Scale) > Rect.Width)
		{
			// Broken where the longer half is the shortest.
			constexpr float Small = 0.75f;
			std::size_t At = std::string::npos;
			float Widest = Rect.Width;
			for (std::size_t Space = Written.find(' '); Space != std::string::npos; Space = Written.find(' ', Space + 1))
			{
				const float Width = std::max(Canvas.TextWidth(std::string_view(Written).substr(0, Space), Small), Canvas.TextWidth(std::string_view(Written).substr(Space + 1), Small));
				if (Width <= Widest)
				{
					At = Space;
					Widest = Width;
				}
			}
			if (At != std::string::npos)
			{
				const float Top = std::floor(Rect.MiddleY() - LineHeight + 0.5f);
				Canvas.Text(X, Top, std::string_view(Written).substr(0, At), Ink, Align, Small);
				Canvas.Text(X, Top + LineHeight, std::string_view(Written).substr(At + 1), Ink, Align, Small);
				return;
			}
		}
		if (Twin > 0 && Canvas.TextWidth(Written, Scale) > Rect.Width)
		{
			const std::string Number = ' ' + std::to_string(Twin);
			Written = Canvas.Shortened(Name, Rect.Width - Canvas.TextWidth(Number, Scale), Scale) + Number;
		}
		Canvas.Text(X, std::floor(Rect.MiddleY() - FPanelCanvas::TextHeight * Scale * 0.5f + 0.5f), Canvas.Shortened(Written, Rect.Width, Scale), Ink, Align, Scale);
	}

	void Element(FPanelCanvas& Canvas, FPanelPoint At, EBattleElement Which)
	{
		switch (Which)
		{
		case EBattleElement::Water:
			Badge(Canvas, At, {44, 104, 214});
			Canvas.Triangle({{{At.X, At.Y - 4.0f}, {At.X - 2.5f, At.Y + 0.75f}, {At.X + 2.5f, At.Y + 0.75f}}}, FDrawColor{150, 214, 255});
			Canvas.Disc({At.X, At.Y + 1.25f}, 2.6f, {76, 158, 255});
			break;
		case EBattleElement::Fire:
			Badge(Canvas, At, {214, 60, 20});
			Canvas.Triangle({{{At.X + 0.5f, At.Y - 4.25f}, {At.X - 3.0f, At.Y + 1.5f}, {At.X + 3.0f, At.Y + 1.5f}}}, FDrawColor{255, 92, 24});
			Canvas.Disc({At.X, At.Y + 1.0f}, 2.9f, {255, 92, 24});
			Canvas.Triangle({{{At.X, At.Y - 1.0f}, {At.X - 1.5f, At.Y + 2.0f}, {At.X + 1.5f, At.Y + 2.0f}}}, FDrawColor{255, 226, 92});
			Canvas.Disc({At.X, At.Y + 2.0f}, 1.4f, {255, 226, 92});
			break;
		case EBattleElement::Earth:
			Badge(Canvas, At, {160, 110, 46});
			Canvas.Triangle({{{At.X - 1.0f, At.Y - 3.25f}, {At.X - 4.0f, At.Y + 2.5f}, {At.X + 2.5f, At.Y + 2.5f}}}, FDrawColor{214, 160, 82});
			Canvas.Triangle({{{At.X + 1.75f, At.Y - 0.75f}, {At.X - 0.75f, At.Y + 2.5f}, {At.X + 4.0f, At.Y + 2.5f}}}, FDrawColor{150, 100, 44});
			break;
		case EBattleElement::Wind:
			Badge(Canvas, At, {44, 166, 100});
			for (int32 Gust = 0; Gust < 3; ++Gust)
			{
				const float Y = At.Y - 2.5f + 2.5f * static_cast<float>(Gust);
				const float Shift = Gust == 1 ? 1.0f : 0.0f;
				Canvas.Fill({At.X - 3.25f + Shift, Y - 0.5f, Gust == 2 ? 4.5f : 6.0f, 1.0f}, {136, 250, 178});
			}
			break;
		case EBattleElement::Dark:
			Badge(Canvas, At, {120, 62, 190});
			Canvas.Disc(At, 3.25f, {178, 116, 255});
			Canvas.Disc({At.X + 1.75f, At.Y - 1.0f}, 2.75f, {14, 14, 20});
			break;
		case EBattleElement::Light:
			Badge(Canvas, At, {206, 176, 70});
			for (int32 Ray = 0; Ray < 4; ++Ray)
			{
				const float Angle = static_cast<float>(Ray) * 0.25f * std::numbers::pi_v<float>;
				const float X = std::cos(Angle) * 4.0f;
				const float Y = std::sin(Angle) * 4.0f;
				Canvas.Line({At.X - X, At.Y - Y}, {At.X + X, At.Y + Y}, 0.75f, {255, 240, 150});
			}
			Canvas.Disc(At, 2.25f, {255, 252, 214});
			break;
		}
	}

	void Enemy(FPanelCanvas& Canvas, const FPanelRect& Rect, const FBattlePanelEnemy& Enemy, const FEnemyLook& Look)
	{
		if (!Look.bTells)
		{
			NameWithin(Canvas, Rect, Enemy.Name, Enemy.Twin, PanelInk::Plain, EPanelAlign::Middle, Look.Scale);
			return;
		}
		std::string Drops;
		if (Look.bMore)
		{
			for (const FBattlePanelDrop& Drop : Enemy.Drops)
			{
				Drops += (Drops.empty() ? "" : "   ") + Drop.Name + ' ' + std::to_string(Drop.Chance) + '%';
			}
		}
		const bool bMore = Look.bMore && (!Drops.empty() || std::ranges::any_of(Enemy.Statuses, [](const FBattlePanelStatus& Status) { return !Status.Name.empty(); }));

		// The name and beside it what hurts them, below it what is left of them, and last what they leave.
		constexpr float LineHeight = 14.0f;
		constexpr float BarHeight = 5.0f;
		constexpr float MoreHeight = 11.0f;
		const bool bGauge = !Enemy.bEndless;
		const float Height = LineHeight + (bGauge ? BarHeight + 3.0f : 0.0f) + (bMore ? MoreHeight + 2.0f : 0.0f);
		FPanelRect Rest{Rect.X, std::floor(Rect.MiddleY() - Height * 0.5f + 0.5f), Rect.Width, Height};
		FPanelRect Line = Rest.TakeTop(LineHeight);

		// The name goes before all beside it: the marks first and then the elements are left out where there is no room for them.
		const float LeastName = std::min(Canvas.TextWidth(NameOf(Enemy.Name, Enemy.Twin), Look.Scale) + 2.0f, Line.Width);
		constexpr float ElementStep = ElementSize + 1.0f;
		constexpr int32 MostMarks = 3;
		constexpr std::array Elements{EBattleElement::Light, EBattleElement::Dark, EBattleElement::Wind, EBattleElement::Earth, EBattleElement::Fire, EBattleElement::Water};
		const float ElementsWidth = ElementStep * static_cast<float>(std::ranges::count_if(Elements, [&](EBattleElement Which) { return Enemy.IsWeakTo(Which); }));
		if (ElementsWidth > 0.0f && Line.Width - ElementsWidth >= LeastName)
		{
			for (const EBattleElement Which : Elements)
			{
				if (Enemy.IsWeakTo(Which))
				{
					Element(Canvas, {Line.Right() - ElementSize * 0.5f, Line.MiddleY()}, Which);
					Line.Width -= ElementStep;
				}
			}
		}
		const int32 Marks = std::min(static_cast<int32>(Enemy.Statuses.size()), MostMarks);
		if (const float MarksWidth = StatusStep * static_cast<float>(Marks); Marks > 0 && Line.Width - MarksWidth >= LeastName)
		{
			StatusMarks(Canvas, Line.Right() - MarksWidth, Line.MiddleY() - 4.0f, Enemy.Statuses, Marks);
			Line.Width -= MarksWidth + 1.0f;
		}
		NameWithin(Canvas, Line, Enemy.Name, Enemy.Twin, PanelInk::Plain, EPanelAlign::Left, Look.Scale);
		if (bGauge)
		{
			constexpr float FigureWidth = 6.0f;
			constexpr float LeastGauge = 32.0f;
			Rest.TakeTop(2.0f);
			FPanelRect Gauge = Rest.TakeTop(BarHeight);
			const float Figures = FigureWidth * static_cast<float>(std::to_string(Enemy.MaxHp).size()) + 4.0f;
			if (Gauge.Width - Figures >= LeastGauge)
			{
				Canvas.Number(Gauge.Right(), Gauge.Y - 1.0f, Enemy.Hp, EPanelDigits::Small, FPanelCanvas::InkOf(Enemy.Hp, Enemy.MaxHp), EPanelAlign::Right);
				Gauge.Width -= Figures;
			}
			Bar(Canvas, Gauge, EBar::Hp, Enemy.Hp, Enemy.MaxHp);
		}
		if (bMore)
		{
			Rest.TakeTop(3.0f);
			TellInTurn(Canvas, {Rest.X, Rest.Y, Rest.Width, MoreHeight}, Drops, PanelInk::Gold, Enemy.Statuses, 0.75f);
		}
	}
}
