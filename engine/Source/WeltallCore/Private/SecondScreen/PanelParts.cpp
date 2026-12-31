#include "SecondScreen/PanelParts.h"

#include "Game/GameRun.h"
#include "Game/GameSession.h"
#include "Menu/MenuGameMenus.h"
#include "Menu/OptionsText.h"
#include "SecondScreen/PanelHands.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

namespace Weltall::PanelParts
{
	namespace
	{
		/** The menus' sheet's labels, by EPanelCommand. */
		constexpr std::array<int32, PanelCommands> CommandLabels = {0x12B, 0x12C, 0x12D, 0x12E, 0x12F, 0x130, 0x200};

		/** The Normal Menu's commands as its arc counts them from the bottom (FMenuWish::Command), by EPanelCommand. */
		constexpr std::array<int32, PanelCommands> MenuCommands = {6, 5, 4, 3, 2, 1, 7};

		constexpr int32 MenuCommandOf(EPanelCommand Command)
		{
			return MenuCommands[static_cast<std::size_t>(Command)];
		}

		/** A bar's colours from its left to its right. */
		struct FBarColours
		{
			FDrawColor Left;
			FDrawColor Right;
		};
		constexpr FBarColours HpBar{{36, 132, 92}, {132, 236, 150}};
		constexpr FBarColours EpBar{{44, 72, 188}, {120, 200, 255}};
		constexpr FBarColours FuelBar{{168, 92, 24}, {255, 206, 88}};
		/** Any of them running out, and nearly gone. */
		constexpr FBarColours LowBar{{170, 120, 0}, {255, 232, 60}};
		constexpr FBarColours CriticalBar{{140, 16, 12}, {255, 72, 48}};

		/** The button of a door (FDoor): its name's scale, the room at its ends and before its picture, the picture's side, and how near the party it does not come. */
		constexpr float DoorScale = 1.25f;
		constexpr float DoorMargin = 9.0f;
		constexpr float DoorGap = 12.0f;
		constexpr float ButtonSide = 12.0f;
		constexpr float PartyReach = 16.0f;

		float NameWidth(FPanelCanvas& Canvas, const FDoor& Door)
		{
			return Door.Codes.empty() ? Canvas.TextWidth(Door.Name, DoorScale) : Canvas.CodesWidth(Door.Codes, DoorScale);
		}

		/** A play time as the menu shows it: hours, minutes and seconds. */
		std::string PlayTimeText(uint32 Vblanks)
		{
			const uint32 Seconds = Vblanks / 60;
			const auto Two = [](uint32 Value) { return (Value < 10 ? "0" : "") + std::to_string(Value); };
			const std::string Hours = std::to_string(std::min<uint32>(Seconds / 3600, 999));
			return Hours + ':' + Two(Seconds / 60 % 60) + ':' + Two(Seconds % 60);
		}
	}

	void TopLine(FPanelCanvas& Canvas, const FPanelRect& Rect, const FGameSession& Session, std::string_view Place, uint32 PlayTime, FDrawColor Ink)
	{
		FPanelRect Line = Rect;
		const float FiguresY = std::floor(Rect.MiddleY() - 4.0f);
		Line.TakeRight(4.0f);
		const float TimeWidth = Canvas.Silver(Line.Right(), FiguresY, PlayTimeText(PlayTime), {104, 108, 120}, EPanelAlign::Right);
		Line.TakeRight(TimeWidth + 10.0f);
		const float GoldWidth = Canvas.Silver(Line.Right(), FiguresY, std::to_string(Session.Game().Gold()) + " G", PanelInk::Plain, EPanelAlign::Right);
		Line.TakeRight(GoldWidth + 10.0f);
		Line.TakeLeft(5.0f);
		Canvas.TextWithin(Line, Place, Ink);
	}

	void Party(FPanelCanvas& Canvas, FPanelTouch& Touch, const FPanelRect& Rect, const std::array<FMemberFigures, 3>& Members, int32 FirstZone, bool bEnabled)
	{
		const auto IsHeld = [&](int32 Place) { return bEnabled && Members[static_cast<std::size_t>(Place)].IsThere() && Touch.IsHeld(FirstZone + Place); };
		for (int32 Place = 0; Place < 3; ++Place)
		{
			if (IsHeld(Place))
			{
				Canvas.Window(Rect.Column(Place, 3, 4.0f), EPanelWindow::Lit);
			}
		}
		for (int32 Place = 0; Place < 3; ++Place)
		{
			const FMemberFigures& Member = Members[static_cast<std::size_t>(Place)];
			const FPanelRect Panel = Rect.Column(Place, 3, 4.0f);
			if (!Member.IsThere())
			{
				Canvas.WindowOver(Panel, EPanelWindow::Faint);
				continue;
			}
			const int32 Zone = FirstZone + Place;
			Canvas.WindowOver(Panel, IsHeld(Place) ? EPanelWindow::Lit : EPanelWindow::Slim);
			if (bEnabled)
			{
				Touch.Zone(Zone, Panel.Inset(-2.0f));
			}
			{
				const FPanelCanvas::FClip Clip(Canvas, Panel.Inset(2.0f));
				Canvas.Portrait(Member.Character, Panel.X + 2.0f, Panel.Bottom() - 2.0f - static_cast<float>(FPanelArt::PortraitSize));
			}
			const FPanelRect Column{Panel.X + 50.0f, Panel.Y + 3.0f, Panel.Width - 53.0f, Panel.Height - 6.0f};
			Canvas.TextWithin({Column.X, Column.Y, Column.Width, 12.0f}, Member.Name);
			const auto Figure = [&](float Y, int32 Value, int32 Most, bool bWhole, const FBarColours& Colours)
			{
				Canvas.Number(Column.Right(), Y, Value, EPanelDigits::Small, FPanelCanvas::InkOf(Value, Most), EPanelAlign::Right, bWhole ? Most : -1);
				const FBarColours& Shown = Most / 8 >= Value ? CriticalBar : Most / 4 >= Value ? LowBar : Colours;
				Canvas.Gauge({Column.X, Y + 9.0f, Column.Width, 4.0f}, Most > 0 ? static_cast<float>(Value) / static_cast<float>(Most) : 0.0f, Shown.Left, Shown.Right);
			};
			// A gear's figures have five places, for which there is room once.
			if (Member.bRides && Member.HasGear())
			{
				Figure(Column.Y + 15.0f, Member.GearHp, Member.GearMaxHp, false, HpBar);
				Figure(Column.Y + 31.0f, Member.Fuel, Member.MaxFuel, false, FuelBar);
			}
			else
			{
				Figure(Column.Y + 15.0f, Member.Hp, Member.MaxHp, true, HpBar);
				Figure(Column.Y + 31.0f, Member.Ep, Member.MaxEp, true, EpBar);
			}
		}
	}

	void Commands(FPanelCanvas& Canvas, FPanelTouch& Touch, const FPanelRect& Rect, const std::array<FMemberFigures, 3>& Members, int32 FirstZone, bool bEnabled, bool bLit)
	{
		const bool bGears = std::ranges::any_of(Members, [](const FMemberFigures& Member) { return Member.IsThere() && Member.HasGear(); });
		for (int32 Command = 0; Command < PanelCommands; ++Command)
		{
			const bool bThere = bGears || Command != static_cast<int32>(EPanelCommand::Gear);
			const bool bOpens = bEnabled && bThere;
			const FDrawColor Tint = bLit && bThere ? PanelInk::Plain : PanelInk::Faint;
			const FPanelRect Cell = Rect.Column(Command, PanelCommands, 0.0f);
			const bool bHeld = bOpens && Touch.IsHeld(FirstZone + Command);
			const float Middle = std::floor(Cell.MiddleX() + 0.5f);
			Canvas.Orb(Middle - 8.0f, Cell.Y + 3.0f, bHeld, Tint);
			// Their letters stand on one line, whichever of them reach below it.
			const int32 Label = CommandLabels[static_cast<std::size_t>(Command)];
			if (Canvas.HasPicture(EPanelSheet::Menu, Label))
			{
				Canvas.Picture(EPanelSheet::Menu, Label, std::floor(Middle - Canvas.BoundsOf(EPanelSheet::Menu, Label).Width * 0.5f + 0.5f), Cell.Y + 22.0f, {.Tint = Tint});
			}
			else if (Command == static_cast<int32>(EPanelCommand::Options))
			{
				// The disc's menus have no such word: on one that letters them otherwise the port writes its own (TypeMenuPortWords).
				Canvas.TextWithin({Cell.X + 1.0f, Cell.Y + 20.0f, Cell.Width - 2.0f, FPanelCanvas::TextHeight}, OptionsText::Titles::Options, Tint, EPanelAlign::Middle);
			}
			if (bOpens)
			{
				Touch.Zone(FirstZone + Command, Cell);
			}
		}
	}

	bool OpenMenu(const FPanelGesture& Gesture, int32 MemberZone, int32 CommandZone, FGameRun& Game, FPanelHands& Hands)
	{
		const int32 Member = Gesture.Zone - MemberZone;
		const int32 Command = Gesture.Zone - CommandZone;
		const bool bMember = Member >= 0 && Member < 3;
		if (Gesture.Kind != FPanelGesture::EKind::Tapped || (!bMember && (Command < 0 || Command >= PanelCommands)))
		{
			return false;
		}
		FMenuWish Wish;
		if (bMember)
		{
			const FMemberFigures Figures = Game.Session() != nullptr ? PartyFiguresOf(*Game.Session())[static_cast<std::size_t>(Member)] : FMemberFigures{};
			if (!Figures.IsThere())
			{
				return true;
			}
			Wish.Command = MenuCommandOf(Figures.bRides && Figures.HasGear() ? EPanelCommand::Gear : EPanelCommand::Status);
			Wish.Character = Figures.Character;
		}
		else
		{
			Wish.Command = MenuCommandOf(static_cast<EPanelCommand>(Command));
		}
		// One screen at a time: while the menu's button is on its way down, another tap comes too late.
		if (!Game.Menus().HasWish() && !Hands.IsBusy())
		{
			Game.Menus().Wish(Wish);
			Hands.Press(Game, EPanelButton::Menu);
			Hands.Sound(Game, EPanelSound::Confirm);
		}
		return true;
	}

	void Compass(FPanelCanvas& Canvas, FPanelPoint Middle, float Radius, float Turn, float Light)
	{
		const auto Lit = [Light](FDrawColor Colour)
		{
			const auto Channel = [Light](uint8 Value) { return static_cast<uint8>(static_cast<float>(Value) * Light); };
			return FDrawColor{Channel(Colour.R), Channel(Colour.G), Channel(Colour.B)};
		};
		{
			const FPanelCanvas::FMix Darker(Canvas, EBlendMode::Subtract);
			Canvas.Disc(Middle, Radius + 1.0f, Lit({232, 228, 226}));
		}
		const FPanelCanvas::FMix Lighter(Canvas, EBlendMode::Add);
		Canvas.Disc(Middle, Radius, Lit({176, 204, 244}), Radius - 2.0f);
		Canvas.Disc(Middle, Radius * 0.62f, Lit({120, 120, 124}), Radius * 0.62f - 1.0f);
		// North is up in a view that is not turned (FAreaMap::Place).
		const float Angle = Turn / 4096.0f * 2.0f * std::numbers::pi_v<float>;
		for (int32 Quarter = 0; Quarter < 4; ++Quarter)
		{
			const float Way = Angle + static_cast<float>(Quarter) * 0.5f * std::numbers::pi_v<float>;
			const float X = std::sin(Way);
			const float Y = -std::cos(Way);
			Canvas.Line({Middle.X + X * Radius * 0.62f, Middle.Y + Y * Radius * 0.62f}, {Middle.X + X * (Radius - 2.0f), Middle.Y + Y * (Radius - 2.0f)}, 1.0f, Lit({220, 226, 236}));
		}
		// The letter stands over the ring: what it covers is taken away first.
		const float NorthX = Middle.X + std::sin(Angle) * (Radius + 1.0f) - 4.0f;
		const float NorthY = Middle.Y - std::cos(Angle) * (Radius + 1.0f) - 4.0f;
		{
			const FPanelCanvas::FMix Darker(Canvas, EBlendMode::Subtract);
			Canvas.Silver(NorthX, NorthY, "N", Lit({255, 255, 255}));
		}
		Canvas.Silver(NorthX, NorthY, "N", Lit({200, 20, 28}));
	}

	FPanelRect DoorRect(FPanelCanvas& Canvas, const FPanelRect& Area, const FDoor& Door, FPanelPoint Party, std::optional<bool>& bAtTop)
	{
		const float Name = NameWidth(Canvas, Door);
		const float Width = std::ceil(DoorMargin + Name + (Name > 0.0f ? DoorGap : 0.0f) + ButtonSide + 4.0f + Canvas.TextWidth(Door.Word) + DoorMargin);
		constexpr float Height = 32.0f;
		constexpr float Margin = 6.0f;
		const FPanelRect Below{std::floor(Area.MiddleX() - Width * 0.5f), Area.Bottom() - Height - Margin, Width, Height};
		if (!bAtTop)
		{
			bAtTop = Below.Inset(-PartyReach).Contains(Party.X, Party.Y);
		}
		return *bAtTop ? Below.Moved(0.0f, Area.Y + Margin - Below.Y) : Below;
	}

	void DrawDoor(FPanelCanvas& Canvas, const FPanelRect& Rect, const FDoor& Door, bool bHeld)
	{
		Canvas.Window(Rect, bHeld ? EPanelWindow::Lit : EPanelWindow::Slim);
		const float Middle = Rect.MiddleY();
		const auto TopOf = [&](float Scale) { return std::floor(Middle - FPanelCanvas::TextHeight * Scale * 0.5f + 0.5f); };
		if (Door.Codes.empty())
		{
			Canvas.Text(Rect.X + DoorMargin, TopOf(DoorScale), Door.Name, PanelInk::Plain, EPanelAlign::Left, DoorScale);
		}
		else
		{
			Canvas.Codes(Rect.X + DoorMargin, TopOf(DoorScale), Door.Codes, PanelInk::Plain, EPanelAlign::Left, DoorScale);
		}
		const float WordX = Rect.Right() - DoorMargin - Canvas.TextWidth(Door.Word);
		Canvas.Text(WordX, TopOf(1.0f), Door.Word, PanelInk::Quiet);
		Canvas.FaceButton(WordX - 4.0f - ButtonSide, Middle, Door.Button);
	}

	void PartyArrow(FPanelCanvas& Canvas, FPanelPoint At, float Angle, float Size)
	{
		const auto Tip = [&](float Along, float Across)
		{
			return FPanelPoint{At.X + (std::cos(Angle) * Along - std::sin(Angle) * Across) * Size, At.Y + (std::sin(Angle) * Along + std::cos(Angle) * Across) * Size};
		};
		const auto Arrow = [&](float Grown, FDrawColor Colour)
		{
			const FPanelPoint Nose = Tip(7.0f + Grown * 1.6f, 0.0f);
			const FPanelPoint Notch = Tip(-2.5f - Grown * 0.6f, 0.0f);
			Canvas.Triangle({Nose, Tip(-5.0f - Grown, -4.5f - Grown), Notch}, Colour);
			Canvas.Triangle({Nose, Notch, Tip(-5.0f - Grown, 4.5f + Grown)}, Colour);
		};
		const float Glow = Canvas.Pulse(1.6);
		Arrow(1.25f, PanelColour::Black);
		Arrow(0.0f, {static_cast<uint8>(200.0f + 55.0f * Glow), static_cast<uint8>(24.0f + 40.0f * Glow), static_cast<uint8>(16.0f + 30.0f * Glow)});
	}

	void PlaceMark(FPanelCanvas& Canvas, FPanelPoint At, float Radius, float Glow)
	{
		const auto Diamond = [&](float Reach, FDrawColor Colour)
		{
			Canvas.Triangle({{{At.X - Reach, At.Y}, {At.X, At.Y - Reach}, {At.X + Reach, At.Y}}}, Colour);
			Canvas.Triangle({{{At.X - Reach, At.Y}, {At.X, At.Y + Reach}, {At.X + Reach, At.Y}}}, Colour);
		};
		const uint8 Bright = static_cast<uint8>(170.0f + 85.0f * Glow);
		Diamond(Radius + 1.0f, PanelColour::Black);
		Diamond(Radius, {Bright, static_cast<uint8>(Bright * 3 / 4), 48});
	}
}
