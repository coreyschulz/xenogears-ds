#include "SecondScreen/PanelCanvas.h"

#include "Display/ListLight.h"
#include "Input/ButtonGlyphs.h"
#include "Input/ControlBindings.h"
#include "Menu/MenuButtonIcons.h"
#include "Menu/MenuSpriteSheet.h"
#include "SecondScreen/SecondScreen.h"
#include "Text/MesCharacters.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

namespace Weltall
{
	namespace
	{
		/** The battle windows' frame, a sheet's frame a piece; each corner's origin is its window's corner. */
		constexpr int32 FrameTopLeft = 0x4A;
		constexpr int32 FrameTop = 0x4B;
		constexpr int32 FrameTopRight = 0x4C;
		constexpr int32 FrameLeft = 0x4D;
		constexpr int32 FrameRight = 0x4E;
		constexpr int32 FrameBottomLeft = 0x4F;
		constexpr int32 FrameBottom = 0x50;
		constexpr int32 FrameBottomRight = 0x51;
		/** How far a piece reaches to either side of its window's edge. */
		constexpr float FrameReach = 8.0f;

		/** The menus' orbs: the first grey one and the first red one, one picture each whatever its place in the arcs. */
		constexpr int32 GreyOrb = 0x109;
		constexpr int32 RedOrb = 0x116;

		/** What a space is in words set close. */
		constexpr float SpaceWidth = 4.0f;

		constexpr FDrawColor Neutral{};

		/** Where the menus' silver characters are in their sheet; -1 for one it lacks. */
		int32 SilverFrame(char Character)
		{
			if (Character >= '0' && Character <= '9')
			{
				return Character - '0';
			}
			if (Character >= 'A' && Character <= 'Z')
			{
				return 0xA + Character - 'A';
			}
			if (Character >= 'a' && Character <= 'z')
			{
				return 0x24 + Character - 'a';
			}
			switch (Character)
			{
			case '/':
				return 0x3E;
			case '.':
				return 0x3F;
			case '%':
				return -1;
			case '+':
				return 0xE3;
			case '-':
				return 0xE5;
			case '!':
				return 0xED;
			case ':':
				return 0xEE;
			case 'x':
				return 0xF1;
			default:
				return -1;
			}
		}

		/** One of the game's sets of figures: its sheet's frames, how far apart they stand, and where the first's origin is from the set's top left. */
		struct FDigitSet
		{
			EPanelSheet Sheet;
			int32 First;
			int32 Slash;
			float Step;
			float SlashStep;
			float OriginX;
			float OriginY;
		};

		const FDigitSet& SetOf(EPanelDigits Digits)
		{
			static constexpr std::array<FDigitSet, 4> Sets = {{
				{EPanelSheet::Menu, 0, 0x3E, 8.0f, 8.0f, 0.0f, 0.0f},
				{EPanelSheet::Hud, 0x67, 0x71, 9.0f, 9.0f, 5.0f, 12.0f},
				{EPanelSheet::Hud, 0x83, 0x8D, 6.0f, 7.0f, 3.0f, 2.0f},
				{EPanelSheet::Hud, 0x92, 0x9C, 5.0f, 5.0f, 3.0f, 1.0f},
			}};
			return Sets[static_cast<std::size_t>(Digits)];
		}

		/** The game's own picture of a button: a frame of the battle's sheet for a round one, of the menus' for L1 and R1, as its slot says. */
		const FSheetButtonPicture* OwnButton(EPadButton Button)
		{
			FControlBindings Written;
			Written.bOriginalButtonIcons = true;
			const std::string Icon = ButtonGlyph(Button, Written, EButtonIconSet::PlayStation).Icon;
			for (const FSheetButtonPicture& Own : BattleHudButtonPictures)
			{
				if (Own.Slot == EMenuIconSlot::FaceButton && Own.Icon == Icon)
				{
					return &Own;
				}
			}
			for (const FSheetButtonPicture& Own : MenuSheetButtonPictures)
			{
				if (Own.Slot == EMenuIconSlot::Hint && Own.Icon == Icon)
				{
					return &Own;
				}
			}
			return nullptr;
		}

		float StartOf(float X, float Width, EPanelAlign Align)
		{
			switch (Align)
			{
			case EPanelAlign::Middle:
				// To a whole pixel, on which the letters' own are square.
				return std::floor(X - Width * 0.5f + 0.5f);
			case EPanelAlign::Right:
				return X - Width;
			case EPanelAlign::Left:
				break;
			}
			return X;
		}
	}

	FPanelCanvas::FPanelCanvas(FPanelArt& InArt, FDrawList& InList, double InSeconds)
		: Pictures(InArt), List(InList), Clock(InSeconds), Clip{0, 0, static_cast<int16>(FSecondScreen::Size.Width), static_cast<int16>(FSecondScreen::Size.Height)}
	{
	}

	float FPanelCanvas::Pulse(double Period) const
	{
		// In steps of brightness too fine to be seen: between two of them the page stays the same picture, which a display
		// then need not be given again.
		constexpr double Steps = 24.0;
		const double Smooth = 0.5 - 0.5 * std::cos(Clock / Period * 2.0 * std::numbers::pi);
		return static_cast<float>(std::round(Smooth * Steps) / Steps);
	}

	FPanelCanvas::FClip::FClip(FPanelCanvas& InCanvas, const FPanelRect& Rect) : Canvas(InCanvas), Before(InCanvas.Clip)
	{
		const int32 Left = std::max(static_cast<int32>(std::lround(Rect.X)), int32{Before.X});
		const int32 Top = std::max(static_cast<int32>(std::lround(Rect.Y)), int32{Before.Y});
		const int32 Right = std::min(static_cast<int32>(std::lround(Rect.Right())), Before.X + Before.Width);
		const int32 Bottom = std::min(static_cast<int32>(std::lround(Rect.Bottom())), Before.Y + Before.Height);
		Canvas.Clip = {static_cast<int16>(Left), static_cast<int16>(Top), static_cast<int16>(std::max(Right - Left, 0)), static_cast<int16>(std::max(Bottom - Top, 0))};
	}

	FDrawPrimitive& FPanelCanvas::Add()
	{
		FDrawPrimitive& Primitive = List.Primitives.emplace_back();
		Primitive.Clip = Clip;
		if (Mixed)
		{
			Primitive.Blend = EDrawBlend::SemiTransparentAll;
			Primitive.UntexturedBlend = *Mixed;
		}
		return Primitive;
	}

	FDrawPrimitive& FPanelCanvas::AddTextured(const FDrawTexture& Texture, const FPanelPaint& Paint)
	{
		FDrawPrimitive& Quad = Add();
		Quad.Texture = Texture;
		Quad.Texture->Page.Blend = Mixed.value_or(Paint.Mode);
		Quad.Blend = Mixed ? EDrawBlend::SemiTransparentAll : Paint.Blend;
		Quad.bModulate = Paint.Tint != Neutral;
		return Quad;
	}

	void FPanelCanvas::AddQuad(const std::array<FPanelPoint, 4>& Points, const std::array<FDrawColor, 4>& Colours)
	{
		FDrawPrimitive& Quad = Add();
		Quad.bGouraud = true;
		for (std::size_t Corner = 0; Corner < Points.size(); ++Corner)
		{
			Quad.Corners[Corner].X = Points[Corner].X;
			Quad.Corners[Corner].Y = Points[Corner].Y;
			Quad.Corners[Corner].Color = Colours[Corner];
		}
	}

	void FPanelCanvas::Gradient(const FPanelRect& Rect, FDrawColor Top, FDrawColor Bottom)
	{
		AddQuad({{{Rect.X, Rect.Y}, {Rect.Right(), Rect.Y}, {Rect.X, Rect.Bottom()}, {Rect.Right(), Rect.Bottom()}}}, {Top, Top, Bottom, Bottom});
	}

	void FPanelCanvas::GradientAcross(const FPanelRect& Rect, FDrawColor Left, FDrawColor Right)
	{
		AddQuad({{{Rect.X, Rect.Y}, {Rect.Right(), Rect.Y}, {Rect.X, Rect.Bottom()}, {Rect.Right(), Rect.Bottom()}}}, {Left, Right, Left, Right});
	}

	void FPanelCanvas::Shade(const FPanelRect& Rect, EBlendMode Mode, FDrawColor Colour)
	{
		const FMix Mix(*this, Mode);
		Fill(Rect, Colour);
	}

	void FPanelCanvas::Dim(float Light, std::size_t First)
	{
		DimPrimitives(std::span(List.Primitives).subspan(First), Light);
	}

	void FPanelCanvas::Outline(const FPanelRect& Rect, float Width, FDrawColor Colour)
	{
		Fill({Rect.X, Rect.Y, Rect.Width, Width}, Colour);
		Fill({Rect.X, Rect.Bottom() - Width, Rect.Width, Width}, Colour);
		Fill({Rect.X, Rect.Y + Width, Width, Rect.Height - 2.0f * Width}, Colour);
		Fill({Rect.Right() - Width, Rect.Y + Width, Width, Rect.Height - 2.0f * Width}, Colour);
	}

	void FPanelCanvas::Line(FPanelPoint From, FPanelPoint To, float Width, FDrawColor Colour)
	{
		const float Along = std::hypot(To.X - From.X, To.Y - From.Y);
		if (Along <= 0.0f)
		{
			return;
		}
		const float AcrossX = -(To.Y - From.Y) / Along * Width * 0.5f;
		const float AcrossY = (To.X - From.X) / Along * Width * 0.5f;
		AddQuad({{{From.X + AcrossX, From.Y + AcrossY}, {To.X + AcrossX, To.Y + AcrossY}, {From.X - AcrossX, From.Y - AcrossY}, {To.X - AcrossX, To.Y - AcrossY}}},
			{Colour, Colour, Colour, Colour});
	}

	void FPanelCanvas::Triangle(const std::array<FPanelPoint, 3>& Points, FDrawColor Colour)
	{
		Triangle(Points, {Colour, Colour, Colour});
	}

	void FPanelCanvas::Triangle(const std::array<FPanelPoint, 3>& Points, const std::array<FDrawColor, 3>& Colours)
	{
		FDrawPrimitive& Shape = Add();
		Shape.CornerCount = 3;
		Shape.bGouraud = true;
		for (std::size_t Corner = 0; Corner < Points.size(); ++Corner)
		{
			Shape.Corners[Corner].X = Points[Corner].X;
			Shape.Corners[Corner].Y = Points[Corner].Y;
			Shape.Corners[Corner].Color = Colours[Corner];
		}
	}

	void FPanelCanvas::Glow(const std::array<FPanelPoint, 3>& Points, const std::array<FDrawColor, 3>& Colours)
	{
		const FMix Mix(*this, EBlendMode::Add);
		Triangle(Points, Colours);
	}

	void FPanelCanvas::Disc(FPanelPoint Middle, float Radius, FDrawColor Colour, float Inner)
	{
		// Enough sides that no corner of it shows.
		const int32 Sides = std::clamp(static_cast<int32>(Radius * 2.5f), 12, 96);
		const auto At = [&](int32 Side, float Out)
		{
			const float Angle = static_cast<float>(Side) / static_cast<float>(Sides) * 2.0f * std::numbers::pi_v<float>;
			return FPanelPoint{Middle.X + std::cos(Angle) * Out, Middle.Y + std::sin(Angle) * Out};
		};
		for (int32 Side = 0; Side < Sides; ++Side)
		{
			if (Inner > 0.0f)
			{
				AddQuad({At(Side, Radius), At(Side + 1, Radius), At(Side, Inner), At(Side + 1, Inner)}, {Colour, Colour, Colour, Colour});
			}
			else
			{
				Triangle({Middle, At(Side, Radius), At(Side + 1, Radius)}, Colour);
			}
		}
	}

	void FPanelCanvas::Window(const FPanelRect& Rect, EPanelWindow Look)
	{
		const bool bLit = Look == EPanelWindow::Lit;
		if (Look == EPanelWindow::Faint)
		{
			Fill(Rect.Inset(1.0f), {16, 16, 20});
		}
		else
		{
			Gradient(Rect.Inset(1.0f), bLit ? PanelColour::LitTop : PanelColour::WindowTop, bLit ? PanelColour::LitBottom : PanelColour::WindowBottom);
		}
		const FMenuSpriteSheet* const Sheet = Pictures.Sheet(EPanelSheet::Hud);
		if (Sheet == nullptr)
		{
			Outline(Rect, 1.0f, Look == EPanelWindow::Faint ? FDrawColor{90, 90, 100} : PanelColour::Line);
			return;
		}
		const auto Piece = [&](int32 Frame, const FPanelRect& Place)
		{
			const std::span<const FMenuSpritePart> Parts = Sheet->Frame(Frame);
			if (Parts.empty())
			{
				return;
			}
			AddPart(EPanelSheet::Hud, Parts.front(), Place, {});
			List.Primitives.back().Texture = FPanelArt::WindowTexture(Look, Parts.front());
		};
		constexpr float Size = FrameReach * 2.0f;
		const float Across = Rect.Width - Size;
		const float Down = Rect.Height - Size;
		const float Left = Rect.X - FrameReach;
		const float Top = Rect.Y - FrameReach;
		const float Right = Rect.Right() - FrameReach;
		const float Bottom = Rect.Bottom() - FrameReach;
		Piece(FrameTop, {Rect.X + FrameReach, Top, Across, Size});
		Piece(FrameBottom, {Rect.X + FrameReach, Bottom, Across, Size});
		Piece(FrameLeft, {Left, Rect.Y + FrameReach, Size, Down});
		Piece(FrameRight, {Right, Rect.Y + FrameReach, Size, Down});
		Piece(FrameTopLeft, {Left, Top, Size, Size});
		Piece(FrameTopRight, {Right, Top, Size, Size});
		Piece(FrameBottomLeft, {Left, Bottom, Size, Size});
		Piece(FrameBottomRight, {Right, Bottom, Size, Size});
	}

	void FPanelCanvas::WindowOver(const FPanelRect& Rect, EPanelWindow Look)
	{
		const float Left = std::floor(Rect.X);
		const float Top = std::floor(Rect.Y);
		const FClip Within(*this, {Left, Top, std::ceil(Rect.Right()) - Left, std::ceil(Rect.Bottom()) - Top});
		Window(Rect, Look);
	}

	void FPanelCanvas::Button(const FPanelRect& Rect, std::string_view Word, bool bHeld, bool bEnabled)
	{
		Window(Rect, !bEnabled ? EPanelWindow::Faint : bHeld ? EPanelWindow::Lit : EPanelWindow::Slim);
		TextWithin(Rect.Inset(5.0f), Word, bEnabled ? PanelInk::Plain : PanelInk::Faint, EPanelAlign::Middle);
	}

	bool FPanelCanvas::HasPicture(EPanelSheet Sheet, int32 Frame) const
	{
		const FMenuSpriteSheet* const Source = Pictures.Sheet(Sheet);
		return Source != nullptr && std::ranges::any_of(Source->Frame(Frame), [](const FMenuSpritePart& Part) { return Part.Picture < 0; });
	}

	FPanelRect FPanelCanvas::BoundsOf(EPanelSheet Sheet, int32 Frame) const
	{
		const FMenuSpriteSheet* const Source = Pictures.Sheet(Sheet);
		if (Source == nullptr || Source->Frame(Frame).empty())
		{
			return {};
		}
		int32 Left = 0x7FFF;
		int32 Top = 0x7FFF;
		int32 Right = -0x7FFF;
		int32 Bottom = -0x7FFF;
		for (const FMenuSpritePart& Part : Source->Frame(Frame))
		{
			Left = std::min(Left, int32{Part.X});
			Top = std::min(Top, int32{Part.Y});
			Right = std::max(Right, Part.X + Part.Width);
			Bottom = std::max(Bottom, Part.Y + Part.Height);
		}
		return {static_cast<float>(Left), static_cast<float>(Top), static_cast<float>(Right - Left), static_cast<float>(Bottom - Top)};
	}

	void FPanelCanvas::AddPart(EPanelSheet Sheet, const FMenuSpritePart& Part, const FPanelRect& Place, const FPanelPaint& Paint)
	{
		FDrawPrimitive& Quad = AddTextured(FPanelArt::TextureOf(Sheet, Part), Paint);
		const float Left = Part.bFlipX ? static_cast<float>(Part.U + Part.Width) : static_cast<float>(Part.U);
		const float Right = Part.bFlipX ? static_cast<float>(Part.U) : static_cast<float>(Part.U + Part.Width);
		const float Top = Part.bFlipY ? static_cast<float>(Part.V + Part.Height) : static_cast<float>(Part.V);
		const float Bottom = Part.bFlipY ? static_cast<float>(Part.V) : static_cast<float>(Part.V + Part.Height);
		Quad.Corners = {{{Place.X, Place.Y, Paint.Tint, Left, Top}, {Place.Right(), Place.Y, Paint.Tint, Right, Top}, {Place.X, Place.Bottom(), Paint.Tint, Left, Bottom},
			{Place.Right(), Place.Bottom(), Paint.Tint, Right, Bottom}}};
	}

	void FPanelCanvas::PictureFrom(EPanelSheet Sheet, int32 Frame, float X, float Y, const FPanelPaint& Paint)
	{
		const FMenuSpriteSheet* const Source = Pictures.Sheet(Sheet);
		if (Source == nullptr)
		{
			return;
		}
		for (const FMenuSpritePart& Part : Source->Frame(Frame))
		{
			// A picture of the sheet's own (the port's lettering of a word the disc's sheet lacks) is in no VRAM.
			if (Part.Picture < 0)
			{
				AddPart(Sheet, Part,
					{X + static_cast<float>(Part.X) * Paint.Scale, Y + static_cast<float>(Part.Y) * Paint.Scale, static_cast<float>(Part.Width) * Paint.Scale,
						static_cast<float>(Part.Height) * Paint.Scale},
					Paint);
			}
		}
	}

	void FPanelCanvas::Picture(EPanelSheet Sheet, int32 Frame, float X, float Y, const FPanelPaint& Paint)
	{
		const FPanelRect Bounds = BoundsOf(Sheet, Frame);
		PictureFrom(Sheet, Frame, X - Bounds.X * Paint.Scale, Y - Bounds.Y * Paint.Scale, Paint);
	}

	void FPanelCanvas::PictureAbout(EPanelSheet Sheet, int32 Frame, float X, float Y, const FPanelPaint& Paint)
	{
		const FPanelRect Bounds = BoundsOf(Sheet, Frame);
		Picture(Sheet, Frame, std::floor(X - Bounds.Width * Paint.Scale * 0.5f + 0.5f), std::floor(Y - Bounds.Height * Paint.Scale * 0.5f + 0.5f), Paint);
	}

	void FPanelCanvas::PictureTurned(EPanelSheet Sheet, int32 Frame, float X, float Y, const FPanelPaint& Paint)
	{
		const FMenuSpriteSheet* const Source = Pictures.Sheet(Sheet);
		if (Source == nullptr || Source->Frame(Frame).empty())
		{
			return;
		}
		const FMenuSpritePart& Part = Source->Frame(Frame).front();
		AddPart(Sheet, Part, {X, Y, static_cast<float>(Part.Height) * Paint.Scale, static_cast<float>(Part.Width) * Paint.Scale}, Paint);
		// Every corner shows what the one before it, going round to the right, showed.
		FDrawPrimitive& Quad = List.Primitives.back();
		const auto Before = Quad.Corners;
		const auto Show = [&](std::size_t Corner, std::size_t From)
		{
			Quad.Corners[Corner].U = Before[From].U;
			Quad.Corners[Corner].V = Before[From].V;
		};
		Show(0, 2);
		Show(1, 0);
		Show(2, 3);
		Show(3, 1);
	}

	void FPanelCanvas::PictureOver(EPanelSheet Sheet, int32 Frame, const FPanelRect& Rect, FDrawColor Tint, float Share)
	{
		const FMenuSpriteSheet* const Source = Pictures.Sheet(Sheet);
		const float Shown = std::clamp(Share, 0.0f, 1.0f);
		if (Source == nullptr || Source->Frame(Frame).empty() || Shown <= 0.0f)
		{
			return;
		}
		const FMenuSpritePart& Part = Source->Frame(Frame).front();
		AddPart(Sheet, Part, {Rect.X, Rect.Y, Rect.Width * Shown, Rect.Height}, {.Tint = Tint});
		FDrawPrimitive& Quad = List.Primitives.back();
		const float Edge = static_cast<float>(Part.U) + static_cast<float>(Part.Width) * Shown;
		Quad.Corners[1].U = Edge;
		Quad.Corners[3].U = Edge;
	}

	bool FPanelCanvas::Portrait(int32 Character, float X, float Y, const FPanelPaint& Paint)
	{
		const std::optional<FPanelArt::FPortrait> Portrait = Pictures.Portrait(Character);
		if (!Portrait)
		{
			return false;
		}
		FDrawPrimitive& Quad = AddTextured(Portrait->Texture, Paint);
		const float Texels = static_cast<float>(Portrait->Size);
		const float Size = static_cast<float>(FPanelArt::PortraitSize) * Paint.Scale;
		const float U = static_cast<float>(Portrait->U);
		const float V = static_cast<float>(Portrait->V);
		Quad.Corners = {{{X, Y, Paint.Tint, U, V}, {X + Size, Y, Paint.Tint, U + Texels, V}, {X, Y + Size, Paint.Tint, U, V + Texels},
			{X + Size, Y + Size, Paint.Tint, U + Texels, V + Texels}}};
		return true;
	}

	void FPanelCanvas::Texels(const FDrawTexture& Texture, const FPanelRect& Rect, const FPanelRect& Piece, FDrawColor Left, FDrawColor Right)
	{
		AddQuad({{{Rect.X, Rect.Y}, {Rect.Right(), Rect.Y}, {Rect.X, Rect.Bottom()}, {Rect.Right(), Rect.Bottom()}}}, {Left, Right, Left, Right});
		FDrawPrimitive& Quad = List.Primitives.back();
		Quad.Texture = Texture;
		for (std::size_t Corner = 0; Corner < Quad.Corners.size(); ++Corner)
		{
			Quad.Corners[Corner].U = (Corner & 1) != 0 ? Piece.Right() : Piece.X;
			Quad.Corners[Corner].V = (Corner & 2) != 0 ? Piece.Bottom() : Piece.Y;
		}
	}

	float FPanelCanvas::PadButtonWidth(EPadButton Button, float Scale) const
	{
		const FPanelArt::FButtonPicture* const Picture = Pictures.Button(Button);
		return Picture != nullptr ? static_cast<float>(Picture->Width) / static_cast<float>(MenuIconTexelsPerPixel) * Scale : 0.0f;
	}

	float FPanelCanvas::PadButton(float X, float Y, EPadButton Button, const FPanelPaint& Paint)
	{
		const FPanelArt::FButtonPicture* const Picture = Pictures.Button(Button);
		if (Picture == nullptr)
		{
			return 0.0f;
		}
		const float Width = PadButtonWidth(Button, Paint.Scale);
		const float Height = static_cast<float>(Picture->Height) / static_cast<float>(MenuIconTexelsPerPixel) * Paint.Scale;
		FDrawPrimitive& Quad = AddTextured(Picture->Texture, Paint);
		const float U = static_cast<float>(Picture->U);
		const float V = static_cast<float>(Picture->V);
		const float Right = U + static_cast<float>(Picture->Width);
		const float Bottom = V + static_cast<float>(Picture->Height);
		Quad.Corners = {{{X, Y, Paint.Tint, U, V}, {X + Width, Y, Paint.Tint, Right, V}, {X, Y + Height, Paint.Tint, U, Bottom}, {X + Width, Y + Height, Paint.Tint, Right, Bottom}}};
		return Width;
	}

	float FPanelCanvas::FaceButton(float X, float Middle, EPadButton Button, float Scale)
	{
		if (const FPanelArt::FButtonPicture* const Drawn = Pictures.Button(Button))
		{
			return PadButton(X, Middle - static_cast<float>(Drawn->Height) / static_cast<float>(MenuIconTexelsPerPixel) * Scale * 0.5f, Button, {.Scale = Scale});
		}
		const FSheetButtonPicture* const Own = OwnButton(Button);
		if (Own != nullptr && Own->Slot == EMenuIconSlot::FaceButton)
		{
			const FPanelRect Bounds = BoundsOf(EPanelSheet::Hud, Own->Frame);
			Picture(EPanelSheet::Hud, Own->Frame, X, Middle - Bounds.Height * Scale * 0.5f, {.Scale = Scale});
			return Bounds.Width * Scale;
		}
		const FMenuSpriteSheet* const Source = Pictures.Sheet(EPanelSheet::Menu);
		if (Own == nullptr || Source == nullptr || Source->Frame(Own->Frame).empty())
		{
			return 0.0f;
		}
		// The menus' mark is an arrow and, its last part, the box.
		const FMenuSpritePart& Box = Source->Frame(Own->Frame).back();
		const float Height = static_cast<float>(Box.Height) * Scale;
		const FPanelRect Place{X, std::floor(Middle - Height * 0.5f + 0.5f), static_cast<float>(Box.Width) * Scale, Height};
		AddPart(EPanelSheet::Menu, Box, Place, {});
		return Place.Width;
	}

	float FPanelCanvas::FaceButtonWidth(EPadButton Button, float Scale) const
	{
		if (Pictures.Button(Button) != nullptr)
		{
			return PadButtonWidth(Button, Scale);
		}
		const FSheetButtonPicture* const Own = OwnButton(Button);
		if (Own != nullptr && Own->Slot == EMenuIconSlot::FaceButton)
		{
			return BoundsOf(EPanelSheet::Hud, Own->Frame).Width * Scale;
		}
		const FMenuSpriteSheet* const Source = Pictures.Sheet(EPanelSheet::Menu);
		return Own != nullptr && Source != nullptr && !Source->Frame(Own->Frame).empty() ? static_cast<float>(Source->Frame(Own->Frame).back().Width) * Scale : 0.0f;
	}

	void FPanelCanvas::Orb(float X, float Y, bool bLit, FDrawColor Tint)
	{
		Picture(EPanelSheet::Menu, bLit ? RedOrb : GreyOrb, X, Y, {.Tint = Tint});
	}

	void FPanelCanvas::AddGlyph(const FPanelGlyph& Glyph, float X, float Y, float Scale, FDrawColor Ink)
	{
		FDrawPrimitive& Quad = AddTextured(FPanelArt::LettersTexture(Glyph.Plane), {.Tint = Ink});
		const float Texels = static_cast<float>(Glyph.Last - Glyph.First + 1);
		const float Right = X + Texels * Scale;
		const float Bottom = Y + TextHeight * Scale;
		const float U = static_cast<float>(Glyph.U + Glyph.First);
		const float V = static_cast<float>(Glyph.V);
		Quad.Corners = {{{X, Y, Ink, U, V}, {Right, Y, Ink, U + Texels, V}, {X, Bottom, Ink, U, V + TextHeight}, {Right, Bottom, Ink, U + Texels, V + TextHeight}}};
	}

	float FPanelCanvas::WidthOf(std::span<const FMesCode> Run, float Scale)
	{
		float Pen = 0.0f;
		bool bInked = false;
		for (const FMesCode Code : Run)
		{
			const FPanelGlyph& Glyph = Pictures.Glyph(Code);
			if (Glyph.Last < Glyph.First)
			{
				Pen += SpaceWidth;
				bInked = false;
				continue;
			}
			// Two letters' outlines share a column.
			Pen += static_cast<float>(Glyph.Last - Glyph.First + (bInked ? 0 : 1));
			bInked = true;
		}
		return Pen * Scale;
	}

	float FPanelCanvas::SetGlyphs(float X, float Y, std::span<const FMesCode> Run, FDrawColor Ink, EPanelAlign Align, float Scale)
	{
		const float Width = WidthOf(Run, Scale);
		float Pen = StartOf(X, Width, Align);
		bool bInked = false;
		for (const FMesCode Code : Run)
		{
			const FPanelGlyph Glyph = Pictures.Glyph(Code);
			if (Glyph.Last < Glyph.First)
			{
				Pen += SpaceWidth * Scale;
				bInked = false;
				continue;
			}
			Pen -= bInked ? Scale : 0.0f;
			AddGlyph(Glyph, Pen, Y, Scale, Ink);
			Pen += static_cast<float>(Glyph.Last - Glyph.First + 1) * Scale;
			bInked = true;
		}
		return Width;
	}

	std::span<const FMesCode> FPanelCanvas::GlyphsOf(std::string_view Words)
	{
		Scratch.clear();
		while (!Words.empty())
		{
			const FMesCharacterCode Next = PlainCodeAt(Pictures.Letters(), Words);
			Scratch.push_back(Next.Code);
			Words.remove_prefix(std::min(Next.Bytes, Words.size()));
		}
		return Scratch;
	}

	std::span<const FMesCode> FPanelCanvas::GlyphsOfCodes(std::span<const uint8> Text)
	{
		Scratch.clear();
		const FMesFont& Font = Pictures.Letters();
		for (std::size_t At = 0; At < Text.size() && Text[At] != 0; ++At)
		{
			if (Text[At] >= Font.LeadByte() && At + 1 < Text.size())
			{
				Scratch.push_back({Text[At], Text[At + 1]});
				++At;
			}
			else if (Text[At] >= Font.FirstGlyphCode())
			{
				Scratch.push_back({0, Text[At]});
			}
		}
		return Scratch;
	}

	float FPanelCanvas::Text(float X, float Y, std::string_view Words, FDrawColor Ink, EPanelAlign Align, float Scale)
	{
		return SetGlyphs(X, Y, GlyphsOf(Words), Ink, Align, Scale);
	}

	float FPanelCanvas::TextWidth(std::string_view Words, float Scale)
	{
		return WidthOf(GlyphsOf(Words), Scale);
	}

	float FPanelCanvas::Codes(float X, float Y, std::span<const uint8> Text, FDrawColor Ink, EPanelAlign Align, float Scale)
	{
		return SetGlyphs(X, Y, GlyphsOfCodes(Text), Ink, Align, Scale);
	}

	float FPanelCanvas::CodesWidth(std::span<const uint8> Text, float Scale)
	{
		return WidthOf(GlyphsOfCodes(Text), Scale);
	}

	std::string FPanelCanvas::Shortened(std::string_view Words, float Width, float Scale)
	{
		std::string Cut(Words);
		if (TextWidth(Cut, Scale) <= Width)
		{
			return Cut;
		}
		while (!Cut.empty() && TextWidth(Cut + "..", Scale) > Width)
		{
			// A whole character of it at a time.
			do
			{
				const bool bWithin = (static_cast<uint8>(Cut.back()) & 0xC0) == 0x80;
				Cut.pop_back();
				if (!bWithin)
				{
					break;
				}
			} while (!Cut.empty());
		}
		return Cut + "..";
	}

	void FPanelCanvas::TextWithin(const FPanelRect& Rect, std::string_view Words, FDrawColor Ink, EPanelAlign Align, float Scale)
	{
		constexpr float Smaller = 0.75f;
		std::string Cut;
		float Size = Scale;
		if (TextWidth(Words, Size) > Rect.Width)
		{
			Size *= Smaller;
			Cut = Shortened(Words, Rect.Width, Size);
			Words = Cut;
		}
		const float X = Align == EPanelAlign::Left ? Rect.X : Align == EPanelAlign::Middle ? Rect.MiddleX() : Rect.Right();
		Text(X, std::floor(Rect.MiddleY() - TextHeight * Size * 0.5f + 0.5f), Words, Ink, Align, Size);
	}

	int32 FPanelCanvas::TextLines(const FPanelRect& Rect, std::string_view Words, FDrawColor Ink, float Scale, float LineHeight)
	{
		int32 Lines = 0;
		while (!Words.empty())
		{
			// As many whole words as the line holds, one at least.
			const std::size_t Break = std::min(Words.find('\n'), Words.size());
			std::size_t Taken = 0;
			for (std::size_t At = 0; At <= Break; ++At)
			{
				if (At != Break && Words[At] != ' ')
				{
					continue;
				}
				if (Taken != 0 && TextWidth(Words.substr(0, At), Scale) > Rect.Width)
				{
					break;
				}
				Taken = At;
			}
			Text(Rect.X, Rect.Y + static_cast<float>(Lines) * LineHeight, Words.substr(0, Taken), Ink, EPanelAlign::Left, Scale);
			++Lines;
			Words.remove_prefix(std::min(Taken + 1, Words.size()));
		}
		return Lines;
	}

	float FPanelCanvas::Silver(float X, float Y, std::string_view Words, FDrawColor Ink, EPanelAlign Align)
	{
		constexpr float Step = 8.0f;
		const float Width = static_cast<float>(Words.size()) * Step;
		float Pen = StartOf(X, Width, Align);
		for (const char Character : Words)
		{
			if (const int32 Frame = SilverFrame(Character); Frame >= 0)
			{
				PictureFrom(EPanelSheet::Menu, Frame, Pen, Y, {.Tint = Ink});
			}
			Pen += Step;
		}
		return Width;
	}

	float FPanelCanvas::DigitsWidth(EPanelDigits Digits, std::string_view Figures) const
	{
		const FDigitSet& Set = SetOf(Digits);
		float Width = 0.0f;
		for (const char Figure : Figures)
		{
			Width += Figure == '/' ? Set.SlashStep : Set.Step;
		}
		return Width;
	}

	float FPanelCanvas::Number(float X, float Y, int32 Value, EPanelDigits Digits, FDrawColor Ink, EPanelAlign Align, int32 Most)
	{
		const FDigitSet& Set = SetOf(Digits);
		std::string Figures = std::to_string(std::max(Value, 0));
		if (Most >= 0)
		{
			Figures += '/' + std::to_string(Most);
		}
		const float Width = DigitsWidth(Digits, Figures);
		float Pen = StartOf(X, Width, Align);
		for (const char Figure : Figures)
		{
			const bool bSlash = Figure == '/';
			PictureFrom(Set.Sheet, bSlash ? Set.Slash : Set.First + (Figure - '0'), Pen + Set.OriginX, Y + Set.OriginY, {.Tint = Ink});
			Pen += bSlash ? Set.SlashStep : Set.Step;
		}
		return Width;
	}

	void FPanelCanvas::Gauge(const FPanelRect& Rect, float Share, FDrawColor Left, FDrawColor Right)
	{
		// The battle's outline: a line with its corners off, dark within.
		Fill({Rect.X + 1.0f, Rect.Y, Rect.Width - 2.0f, 1.0f}, PanelColour::GaugeLine);
		Fill({Rect.X + 1.0f, Rect.Bottom() - 1.0f, Rect.Width - 2.0f, 1.0f}, PanelColour::GaugeLine);
		Fill({Rect.X, Rect.Y + 1.0f, 1.0f, Rect.Height - 2.0f}, PanelColour::GaugeLine);
		Fill({Rect.Right() - 1.0f, Rect.Y + 1.0f, 1.0f, Rect.Height - 2.0f}, PanelColour::GaugeLine);
		const FPanelRect Inside = Rect.Inset(1.0f);
		Fill(Inside, PanelColour::GaugeEmpty);
		const float Shown = std::clamp(Share, 0.0f, 1.0f);
		if (Shown > 0.0f)
		{
			// The gradient lies over the whole gauge: a fuller one shows more of it.
			const auto Mix = [Shown](uint8 From, uint8 To) { return static_cast<uint8>(static_cast<float>(From) + (static_cast<float>(To) - static_cast<float>(From)) * Shown); };
			GradientAcross({Inside.X, Inside.Y, Inside.Width * Shown, Inside.Height}, Left, {Mix(Left.R, Right.R), Mix(Left.G, Right.G), Mix(Left.B, Right.B)});
		}
	}

	FDrawColor FPanelCanvas::InkOf(int32 Value, int32 Most)
	{
		return Most / 8 >= Value ? PanelInk::Critical : Most / 4 >= Value ? PanelInk::Low : PanelInk::Plain;
	}
}
