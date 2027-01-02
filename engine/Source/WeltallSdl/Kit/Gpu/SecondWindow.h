#pragma once

#include "Kit/Gpu/WindowGpu.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gpu.h>

#include <memory>
#include <optional>

struct ANativeWindow;

namespace SdlKit
{
	/** What a finger, or the mouse on a desktop, did on the second window: its place in the window's width and height from the top left corner. */
	struct FSecondTouch
	{
		enum class EKind : Uint8
		{
			Down,
			Moved,
			Lifted,
			/** The system took the touch for its own: it means nothing. */
			Cancelled,
		};

		EKind Kind = EKind::Down;
		Uint64 Finger = 0;
		float X = 0.0f;
		float Y = 0.0f;
	};

	/**
	 * The window of a second display, drawn with the GPU of the first: a window of its own on a desktop; on Android, where the
	 * system gives a program one window, the surface of a presentation on the other display, which comes and goes as the
	 * system will (SecondSurface). It never makes the first wait: a frame its display does not take is left out.
	 */
	class FSecondWindow
	{
	public:
		/** The window on Device, which must outlive it. On a desktop it opens at once, Width x Height of the units desktops give windows. */
		FSecondWindow(SDL_GPUDevice* InDevice, const char* Title, int Width, int Height);
		~FSecondWindow();
		FSecondWindow(const FSecondWindow&) = delete;
		FSecondWindow& operator=(const FSecondWindow&) = delete;

		/** Takes note of what the system says of this window. */
		void Follow(const SDL_Event& Event);
		/** Whether there is a window to draw into now that can be seen, one the system gave since the last call taken. */
		bool IsThere();
		/** The format of the targets drawn into; only where the window is there. */
		SDL_GPUTextureFormat Format() const;

		/** Whether the display takes a frame now: asked first, a frame it would not take need not be made. */
		bool IsDue() const;
		/** Lets the frame due now go by: the display keeps the last. */
		void KeepLast();
		/** Changes with each window taken, which starts without a picture. */
		Uint64 Windows() const { return WindowsTaken; }

		/** Draws a frame where the display takes one now, no more of them than it shows; whether it did. */
		bool Draw(const FWindowGpu::FDrawFrame& DrawFrame);

		/** What Event did on this window; none where it is not a touch on it. */
		std::optional<FSecondTouch> TouchOf(const SDL_Event& Event) const;
		/** Whether a desktop's player has this window in use. */
		bool HasFocus() const;
		/** Whether Event is the player's wish to close this window (a desktop's). */
		bool IsClosed(const SDL_Event& Event) const;

	private:
		void Take(SDL_Window* Taken);
		void LetGo();

		SDL_GPUDevice* Device;
		SDL_Window* Window = nullptr;
		/** Whether a desktop's window has been in sight: one that opens behind another is never said to be hidden. */
		bool bSeen = false;
		/** The surface Window stands over, by its number (SecondSurface); 0 on a desktop. */
		Uint64 Surface = 0;
		/** The time between two pictures of its display, and when the next is due; 0 on a desktop. */
		Uint64 Period = 0;
		Uint64 Due = 0;
		Uint64 WindowsTaken = 0;
	};

	/**
	 * Android's hand on the second window, called on the system's thread: the surface of the other display's presentation
	 * and the fingers on it. A surface withdrawn is drawn into no more once Withdraw returns.
	 */
	namespace SecondSurface
	{
		/** Offered with its size and the pictures a second its display shows, the reference to it kept until the next or Withdraw. */
		void Offer(ANativeWindow* Surface, int Width, int Height, float Rate);
		void Withdraw();
		/** Told to the program with its other events. */
		void Touch(const FSecondTouch& Touch);
	}
}
