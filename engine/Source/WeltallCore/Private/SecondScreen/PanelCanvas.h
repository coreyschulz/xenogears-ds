#pragma once

#include "Foundation/Types.h"
#include "Presentation/DrawList.h"
#include "SecondScreen/PanelArt.h"
#include "SecondScreen/PanelGeometry.h"

#include <array>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace Weltall
{
	/** Where the place a text or a number is given lies in it. */
	enum class EPanelAlign : uint8
	{
		Left,
		Middle,
		Right,
	};

	/** Tints for the game's letters and pictures: 128 leaves them as they are. */
	namespace PanelInk
	{
		inline constexpr FDrawColor Plain{128, 128, 128};
		/** Said in passing: a unit, what a figure is of. */
		inline constexpr FDrawColor Quiet{82, 86, 104};
		/** Not to be had now. */
		inline constexpr FDrawColor Faint{46, 48, 60};
		/** A heading; the windows' own glow. */
		inline constexpr FDrawColor Gold{136, 116, 74};
		/** The battle's figures at a quarter of their most or less, and at an eighth (FBattleHud). */
		inline constexpr FDrawColor Low{128, 128, 0};
		inline constexpr FDrawColor Critical{160, 24, 16};
	}

	/** Colours of plain shapes. */
	namespace PanelColour
	{
		inline constexpr FDrawColor Black{0, 0, 0};
		/** Behind every page, from its top to its bottom: the menus' darkened picture. */
		inline constexpr FDrawColor BackdropTop{9, 10, 17};
		inline constexpr FDrawColor BackdropBottom{2, 2, 5};
		/** Within a window, as the menus' grey over their dark. */
		inline constexpr FDrawColor WindowTop{48, 48, 56};
		inline constexpr FDrawColor WindowBottom{30, 30, 37};
		/** Within one a finger is on, or that is chosen. */
		inline constexpr FDrawColor LitTop{104, 44, 40};
		inline constexpr FDrawColor LitBottom{58, 18, 18};
		/** A window's own line and the game's gauges. */
		inline constexpr FDrawColor Line{239, 239, 239};
		inline constexpr FDrawColor GaugeLine{164, 214, 206};
		inline constexpr FDrawColor GaugeEmpty{16, 22, 26};
		/** The world map's arrow. */
		inline constexpr FDrawColor Marker{232, 32, 24};
	}

	/** The game's sets of figures. */
	enum class EPanelDigits : uint8
	{
		/** The menus' silver, 8 x 8. */
		Silver,
		/** The battle's written HP: 9 pixels a figure, 18 high with those that reach up and down. */
		Script,
		/** The battle's small white ones, 6 pixels apart. */
		Small,
		/** The gears' green ones, 5 apart. */
		Green,
	};

	/** How a picture is drawn. */
	struct FPanelPaint
	{
		FDrawColor Tint = PanelInk::Plain;
		float Scale = 1.0f;
		EDrawBlend Blend = EDrawBlend::Opaque;
		EBlendMode Mode = EBlendMode::Average;
	};

	/**
	 * The second screen as a page draws on it: shapes, the game's pictures, its letters and its figures, in the screen's own
	 * pixels (FSecondScreen::Size), each over what was drawn before it. A display frame's; nothing on it outlives the frame.
	 */
	class FPanelCanvas
	{
	public:
		/** InSeconds is the screen's own clock, which everything that moves by itself goes by. */
		FPanelCanvas(FPanelArt& InArt, FDrawList& InList, double InSeconds);

		FPanelArt& Art() { return Pictures; }
		double Seconds() const { return Clock; }
		/** From 0 to 1 and back in Period seconds, evenly eased. */
		float Pulse(double Period) const;

		/** While it lives, only what lies within Rect is drawn, and within the clips around it. To whole pixels. */
		class FClip
		{
		public:
			FClip(FPanelCanvas& InCanvas, const FPanelRect& Rect);
			~FClip() { Canvas.Clip = Before; }
			FClip(const FClip&) = delete;
			FClip& operator=(const FClip&) = delete;

		private:
			FPanelCanvas& Canvas;
			FScreenRect Before;
		};

		/** While it lives, all that is drawn is mixed with what lies below it, as the console's GPU mixes them. */
		class FMix
		{
		public:
			FMix(FPanelCanvas& InCanvas, EBlendMode Mode) : Canvas(InCanvas), Before(std::exchange(InCanvas.Mixed, Mode)) {}
			~FMix() { Canvas.Mixed = Before; }
			FMix(const FMix&) = delete;
			FMix& operator=(const FMix&) = delete;

		private:
			FPanelCanvas& Canvas;
			std::optional<EBlendMode> Before;
		};

		void Fill(const FPanelRect& Rect, FDrawColor Colour) { Gradient(Rect, Colour, Colour); }
		void Gradient(const FPanelRect& Rect, FDrawColor Top, FDrawColor Bottom);
		void GradientAcross(const FPanelRect& Rect, FDrawColor Left, FDrawColor Right);
		/** Everything drawn so far as with a weaker light behind the screen, or all but the first First of it: Light of it, 0 to 1. */
		void Dim(float Light, std::size_t First = 0);
		/** How much was drawn so far (Dim, Move, Since). */
		std::size_t Drawn() const { return List.Primitives.size(); }
		/** What was drawn so far, but for its first First, with every corner where Where puts it (FPanelPoint to FPanelPoint). */
		template <typename FWhere>
		void Move(std::size_t First, FWhere&& Where)
		{
			for (FDrawPrimitive& Primitive : std::span(List.Primitives).subspan(First))
			{
				for (FDrawVertex& Corner : Primitive.Corners)
				{
					const FPanelPoint To = Where(FPanelPoint{Corner.X, Corner.Y});
					Corner.X = To.X;
					Corner.Y = To.Y;
				}
			}
		}
		/** What was drawn from the first First on, as it is so far; and such a drawing once more, for as long as the pictures stay the same. */
		std::span<const FDrawPrimitive> Since(std::size_t First) const { return std::span(List.Primitives).subspan(First); }
		void Repeat(std::span<const FDrawPrimitive> Drawing) { List.Primitives.insert(List.Primitives.end(), Drawing.begin(), Drawing.end()); }
		/** Colour mixed with what is there (FMix). */
		void Shade(const FPanelRect& Rect, EBlendMode Mode, FDrawColor Colour);
		/** Rect's edge, drawn inwards. */
		void Outline(const FPanelRect& Rect, float Width, FDrawColor Colour);
		void Line(FPanelPoint From, FPanelPoint To, float Width, FDrawColor Colour);
		void Triangle(const std::array<FPanelPoint, 3>& Points, FDrawColor Colour);
		void Triangle(const std::array<FPanelPoint, 3>& Points, const std::array<FDrawColor, 3>& Colours);
		/** Light added to what is there, its colours blending across. */
		void Glow(const std::array<FPanelPoint, 3>& Points, const std::array<FDrawColor, 3>& Colours);
		/** A disc, or a ring where Inner is not 0. */
		void Disc(FPanelPoint Middle, float Radius, FDrawColor Colour, float Inner = 0.0f);

		/** A window: its line runs along Rect's inside; the glow of one that has it reaches 8 pixels further. 16 x 16 at least. */
		void Window(const FPanelRect& Rect, EPanelWindow Look = EPanelWindow::Plain);
		/**
		 * The same without the glow, which would lie over what was drawn beside it. Of windows side by side those that have one
		 * are drawn first, by Window, and then each of them all by this.
		 */
		void WindowOver(const FPanelRect& Rect, EPanelWindow Look);
		/** A button: a window a finger can press, drawn lit while it is held, with its word in the middle. */
		void Button(const FPanelRect& Rect, std::string_view Word, bool bHeld, bool bEnabled = true);

		/** Whether a sheet has a frame of the disc's own: words the port had to letter itself are no picture that can be drawn here. */
		bool HasPicture(EPanelSheet Sheet, int32 Frame) const;
		/** The rectangle a sheet's frame covers about its origin; empty for a frame it lacks. */
		FPanelRect BoundsOf(EPanelSheet Sheet, int32 Frame) const;
		/** A sheet's frame with its top left corner at X and Y. */
		void Picture(EPanelSheet Sheet, int32 Frame, float X, float Y, const FPanelPaint& Paint = {});
		/** A sheet's frame with its middle there. */
		void PictureAbout(EPanelSheet Sheet, int32 Frame, float X, float Y, const FPanelPaint& Paint = {});
		/** A sheet's frame with its origin there, as the game places it. */
		void PictureFrom(EPanelSheet Sheet, int32 Frame, float X, float Y, const FPanelPaint& Paint = {});
		/** A sheet's frame of one part turned a quarter to the right, its top left corner then at X and Y. */
		void PictureTurned(EPanelSheet Sheet, int32 Frame, float X, float Y, const FPanelPaint& Paint = {});
		/** A sheet's frame of one part stretched over Rect, or as much of it from its left as Share says, cut to as much of Rect. */
		void PictureOver(EPanelSheet Sheet, int32 Frame, const FPanelRect& Rect, FDrawColor Tint = PanelInk::Plain, float Share = 1.0f);
		/** A character's large portrait, 48 x 48; false for one without. */
		bool Portrait(int32 Character, float X, float Y, const FPanelPaint& Paint = {});
		/** The texels Piece of a page's own texture (FPanelArt::UploadToPortRows) stretched over Rect, mirrored along a side of it that is negative. */
		void Texels(const FDrawTexture& Texture, const FPanelRect& Rect, const FPanelRect& Piece, FDrawColor Left = PanelInk::Plain, FDrawColor Right = PanelInk::Plain);
		/**
		 * One of the player's buttons among words, as high as they are; returns how wide it is, 0 for one that the message
		 * font's own glyphs show as it is (FPanelArt::Button).
		 */
		float PadButton(float X, float Y, EPadButton Button, const FPanelPaint& Paint = {});
		float PadButtonWidth(EPadButton Button, float Scale = 1.0f) const;
		/** The same as a picture on its own, its middle at Middle: the game's own, round or the box of L1 and R1, where the player's is like it. */
		float FaceButton(float X, float Middle, EPadButton Button, float Scale = 1.0f);
		float FaceButtonWidth(EPadButton Button, float Scale = 1.0f) const;
		/** The menus' orb, 16 x 16, grey or, lit, red. */
		void Orb(float X, float Y, bool bLit, FDrawColor Tint = PanelInk::Plain);

		/** The height of a line of text's cells. */
		static constexpr float TextHeight = 13.0f;
		/**
		 * The port's own words, UTF-8, in the message font, their cells' top at Y: set close, as the menus' labels are. Returns
		 * how wide they are. Scale is best in quarters, which the display's pixels show evenly.
		 */
		float Text(float X, float Y, std::string_view Words, FDrawColor Ink = PanelInk::Plain, EPanelAlign Align = EPanelAlign::Left, float Scale = 1.0f);
		float TextWidth(std::string_view Words, float Scale = 1.0f);
		/** Words as they are where Width has room for them, else cut short with two dots after them. */
		std::string Shortened(std::string_view Words, float Width, float Scale = 1.0f);
		/** Words in the middle of Rect's height, drawn smaller where they are too wide for it, and cut short where that is not enough. */
		void TextWithin(const FPanelRect& Rect, std::string_view Words, FDrawColor Ink = PanelInk::Plain, EPanelAlign Align = EPanelAlign::Left, float Scale = 1.0f);
		/** Words on as many lines as they need in Rect, LineHeight apart; returns how many lines there were. */
		int32 TextLines(const FPanelRect& Rect, std::string_view Words, FDrawColor Ink = PanelInk::Plain, float Scale = 1.0f, float LineHeight = 14.0f);
		/** A text of the game's in its own codes, up to its end, its marks and inserts left out. */
		float Codes(float X, float Y, std::span<const uint8> Text, FDrawColor Ink = PanelInk::Plain, EPanelAlign Align = EPanelAlign::Left, float Scale = 1.0f);
		float CodesWidth(std::span<const uint8> Text, float Scale = 1.0f);
		/** Glyphs of the message font, one after the other. */
		float Glyphs(float X, float Y, std::span<const FMesCode> Run, FDrawColor Ink = PanelInk::Plain, EPanelAlign Align = EPanelAlign::Left, float Scale = 1.0f)
		{
			return SetGlyphs(X, Y, Run, Ink, Align, Scale);
		}
		float GlyphsWidth(std::span<const FMesCode> Run, float Scale = 1.0f) { return WidthOf(Run, Scale); }

		/** Letters, digits and / : + - . of the menus' silver ones, 8 pixels each; returns how wide they are. */
		float Silver(float X, float Y, std::string_view Words, FDrawColor Ink = PanelInk::Plain, EPanelAlign Align = EPanelAlign::Left);
		/** A number and, with a Most of 0 or more, a slash and that; returns how wide they are. */
		float Number(float X, float Y, int32 Value, EPanelDigits Digits, FDrawColor Ink = PanelInk::Plain, EPanelAlign Align = EPanelAlign::Left, int32 Most = -1);

		/** A gauge in the battle's outline, filled from the left by Share with a gradient. */
		void Gauge(const FPanelRect& Rect, float Share, FDrawColor Left, FDrawColor Right);

		/** The tint of a figure of its most, as the battle shows HP running out. */
		static FDrawColor InkOf(int32 Value, int32 Most);

	private:
		FDrawPrimitive& Add();
		FDrawPrimitive& AddTextured(const FDrawTexture& Texture, const FPanelPaint& Paint);
		void AddQuad(const std::array<FPanelPoint, 4>& Points, const std::array<FDrawColor, 4>& Colours);
		void AddPart(EPanelSheet Sheet, const FMenuSpritePart& Part, const FPanelRect& Place, const FPanelPaint& Paint);
		void AddGlyph(const FPanelGlyph& Glyph, float X, float Y, float Scale, FDrawColor Ink);
		float SetGlyphs(float X, float Y, std::span<const FMesCode> Run, FDrawColor Ink, EPanelAlign Align, float Scale);
		float WidthOf(std::span<const FMesCode> Run, float Scale);
		/** Words' glyphs in Scratch, which the next call takes. */
		std::span<const FMesCode> GlyphsOf(std::string_view Words);
		std::span<const FMesCode> GlyphsOfCodes(std::span<const uint8> Text);
		float DigitsWidth(EPanelDigits Digits, std::string_view Figures) const;

		FPanelArt& Pictures;
		FDrawList& List;
		double Clock = 0.0;
		FScreenRect Clip;
		std::optional<EBlendMode> Mixed;
		std::vector<FMesCode> Scratch;
	};
}
