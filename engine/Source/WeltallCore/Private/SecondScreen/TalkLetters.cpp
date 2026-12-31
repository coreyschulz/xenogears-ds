#include "SecondScreen/TalkLetters.h"

#include "SecondScreen/PanelCanvas.h"
#include "SecondScreen/TalkText.h"

#include <algorithm>

namespace Weltall
{
	namespace
	{
		/** Hands on the letters between Glyphs' buttons, and the buttons, in their order. */
		template <typename TLetters, typename TButton>
		void ForEachPart(FPanelCanvas& Canvas, const FTalkWords& Words, std::span<const FMesCode> Glyphs, const TLetters& Letters, const TButton& Button)
		{
			while (!Glyphs.empty())
			{
				const auto Next = std::ranges::find(Glyphs, FTalkWords::ButtonLead, &FMesCode::Lead);
				Letters(std::span<const FMesCode>(Glyphs.begin(), Next));
				if (Next == Glyphs.end())
				{
					return;
				}
				const FTalkWords::FButton& Shown = Words.Buttons[Next->Code];
				if (Canvas.PadButtonWidth(Shown.Button) > 0.0f)
				{
					Button(Shown.Button);
				}
				else
				{
					Letters(std::span<const FMesCode>(Shown.Written));
				}
				Glyphs = {Next + 1, Glyphs.end()};
			}
		}
	}

	void DrawTalk(FPanelCanvas& Canvas, const FTalkWords& Words, std::span<const FMesCode> Glyphs, float X, float Y, float Scale, FDrawColor Ink, FDrawColor Tint)
	{
		ForEachPart(Canvas, Words, Glyphs, [&](std::span<const FMesCode> Letters) { X += Canvas.Glyphs(X, Y, Letters, Ink, EPanelAlign::Left, Scale); },
			[&](EPadButton Button) { X += Canvas.PadButton(X, Y, Button, {.Tint = Tint, .Scale = Scale}); });
	}

	float TalkWidth(FPanelCanvas& Canvas, const FTalkWords& Words, std::span<const FMesCode> Glyphs, float Scale)
	{
		float Width = 0.0f;
		ForEachPart(Canvas, Words, Glyphs, [&](std::span<const FMesCode> Letters) { Width += Canvas.GlyphsWidth(Letters, Scale); },
			[&](EPadButton Button) { Width += Canvas.PadButtonWidth(Button, Scale); });
		return Width;
	}
}
