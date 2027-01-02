#pragma once

#include "Rendering/FrameRenderer.h"

#include <optional>

namespace Weltall::Sdl
{
	/** What the second display shows, which it keeps while the next picture would be the same. */
	class FSecondPicture
	{
	public:
		/** Whether Frame differs from what the display shows; it is to be drawn then. */
		bool IsNew(FFrameRenderer& Renderer, int32 Width, int32 Height, const FDisplayOptions& Options, const FDisplayFrame& Frame)
		{
			const std::optional<uint64> Key = Renderer.PictureKey(Width, Height, Options, Frame);
			const bool bSame = Key && Key == Shown;
			Shown = Key;
			return !bSame;
		}

		/** The display lost its picture, or did not get the last. */
		void Forget() { Shown.reset(); }

	private:
		std::optional<uint64> Shown;
	};
}
