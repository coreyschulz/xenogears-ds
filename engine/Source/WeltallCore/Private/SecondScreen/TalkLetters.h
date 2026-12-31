#pragma once

#include "Foundation/Types.h"
#include "Presentation/DrawList.h"
#include "Text/MesEncoding.h"

#include <span>

namespace Weltall
{
	class FPanelCanvas;
	struct FTalkWords;

	/**
	 * Draws Glyphs, some or all of Words', from X on with their cells' top at Y, the buttons in them as the player has them:
	 * those are pictures with colours of their own, and take Tint where the letters take Ink.
	 */
	void DrawTalk(FPanelCanvas& Canvas, const FTalkWords& Words, std::span<const FMesCode> Glyphs, float X, float Y, float Scale, FDrawColor Ink, FDrawColor Tint);
	/** How wide they are then. */
	float TalkWidth(FPanelCanvas& Canvas, const FTalkWords& Words, std::span<const FMesCode> Glyphs, float Scale);
}
