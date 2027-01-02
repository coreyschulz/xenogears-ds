#include "Kit/Gpu/SecondWindow.h"

#include "Kit/Window.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <mutex>

#if defined(SDL_PLATFORM_ANDROID)
#include <android/native_window.h>
#endif

namespace SdlKit
{
	namespace
	{
		/** The touch device the second display's fingers are told with, which no device of SDL's has: "second". */
		constexpr SDL_TouchID SecondDisplay = 0x7365636F6E64;

		/** A frame is drawn at most this long before it is due: the first display's frames, which bring the second's, come a little unevenly. */
		constexpr Uint64 MostEarly = 2 * SDL_NS_PER_MS;

		/** What the system's thread hands the game's; the game's holds Access while it draws into the surface. */
		struct FOffer
		{
			std::mutex Access;
			ANativeWindow* Surface = nullptr;
			/** The time between two pictures of its display. */
			Uint64 Period = 0;
			/** Changes with each surface offered; the number of none is 0. */
			Uint64 Number = 0;
			Uint64 Offered = 0;
		};

		FOffer& Offer()
		{
			static FOffer* const Only = new FOffer();
			return *Only;
		}
	}

	FSecondWindow::FSecondWindow(SDL_GPUDevice* InDevice, [[maybe_unused]] const char* Title, [[maybe_unused]] int Width, [[maybe_unused]] int Height)
		: Device(InDevice)
	{
#if !defined(SDL_PLATFORM_ANDROID)
		if (SDL_Window* const OnDisplay = WindowOnDisplay(Title, "XDS_SECOND_DISPLAY"))
		{
			// Nothing lies over it, and nobody says that it is seen.
			bSeen = true;
			Take(OnDisplay);
			return;
		}
		// The keyboard stays the first window's, and a click presses here at once instead of bringing the window up first.
		SDL_Window* const Opened = SDL_CreateWindow(Title, Width, Height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_NOT_FOCUSABLE);
		// In the display's lower right corner, where it covers the least of the game's own window.
		SDL_Rect Usable;
		if (Opened != nullptr && SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(Opened), &Usable))
		{
			SDL_SetWindowPosition(Opened, Usable.x + Usable.w - Width, Usable.y + Usable.h - Height);
		}
		Take(Opened);
#endif
	}

	FSecondWindow::~FSecondWindow()
	{
		LetGo();
	}

	void FSecondWindow::Take(SDL_Window* Taken)
	{
		if (Taken == nullptr)
		{
			SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "The second window cannot open: %s", SDL_GetError());
			return;
		}
		if (!SDL_ClaimWindowForGPUDevice(Device, Taken))
		{
			SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "The second window cannot be drawn: %s", SDL_GetError());
			SDL_DestroyWindow(Taken);
			return;
		}
		// The newest picture in place of one that waits to be shown, which a finger on the display sees sooner.
		if (SDL_WindowSupportsGPUPresentMode(Device, Taken, SDL_GPU_PRESENTMODE_MAILBOX))
		{
			SDL_SetGPUSwapchainParameters(Device, Taken, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, SDL_GPU_PRESENTMODE_MAILBOX);
		}
		Window = Taken;
		++WindowsTaken;
	}

	void FSecondWindow::LetGo()
	{
		if (Window != nullptr)
		{
			SDL_ReleaseWindowFromGPUDevice(Device, Window);
			SDL_DestroyWindow(Window);
			Window = nullptr;
		}
	}

	void FSecondWindow::Follow(const SDL_Event& Event)
	{
		bSeen |= Window != nullptr && Event.type == SDL_EVENT_WINDOW_EXPOSED && Event.window.windowID == SDL_GetWindowID(Window);
	}

	bool FSecondWindow::IsThere()
	{
#if defined(SDL_PLATFORM_ANDROID)
		ANativeWindow* Offered = nullptr;
		{
			FOffer& Now = Offer();
			const std::lock_guard Lock(Now.Access);
			if (Now.Number == Surface)
			{
				return Window != nullptr;
			}
			Surface = Now.Number;
			Period = Now.Period;
			Offered = Now.Surface;
			if (Offered != nullptr)
			{
				ANativeWindow_acquire(Offered);
			}
		}
		// Made without the lock: SDL makes no window while the activity is paused but waits for it to go on, which the
		// system's thread, waiting for the lock itself, would then never let it.
		LetGo();
		if (Offered != nullptr)
		{
			// Tried once for each surface: the next one the system gives is another chance.
			const SDL_PropertiesID Properties = SDL_CreateProperties();
			SDL_SetPointerProperty(Properties, SDL_PROP_WINDOW_CREATE_ANDROID_WINDOW_POINTER, Offered);
			Take(SDL_CreateWindowWithProperties(Properties));
			SDL_DestroyProperties(Properties);
			ANativeWindow_release(Offered);
			SDL_Log("The second display is %s", Window != nullptr ? "drawn to" : "not drawn to");
		}
		return Window != nullptr;
#else
		// Behind the first one in full screen, say, it shows the player nothing.
		return Window != nullptr && bSeen && (SDL_GetWindowFlags(Window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED)) == 0;
#endif
	}

	SDL_GPUTextureFormat FSecondWindow::Format() const
	{
		return SDL_GetGPUSwapchainTextureFormat(Device, Window);
	}

	bool FSecondWindow::IsDue() const
	{
		return Window != nullptr && SDL_GetTicksNS() + MostEarly >= Due;
	}

	void FSecondWindow::KeepLast()
	{
		Due = std::max(Due + Period, SDL_GetTicksNS());
	}

	bool FSecondWindow::Draw(const FWindowGpu::FDrawFrame& DrawFrame)
	{
		// Withdrawn meanwhile, the surface is one nothing shows; the next IsThere lets it go.
		FOffer& Now = Offer();
		const std::lock_guard Lock(Now.Access);
		const Uint64 Time = SDL_GetTicksNS();
		if (Window == nullptr || Now.Number != Surface || Time + MostEarly < Due)
		{
			return false;
		}
		SDL_GPUCommandBuffer* const Commands = SDL_AcquireGPUCommandBuffer(Device);
		if (Commands == nullptr)
		{
			return false;
		}
		SDL_GPUTexture* Target = nullptr;
		Uint32 Width = 0;
		Uint32 Height = 0;
		if (!SDL_AcquireGPUSwapchainTexture(Commands, Window, &Target, &Width, &Height) || Target == nullptr)
		{
			SDL_CancelGPUCommandBuffer(Commands);
			return false;
		}
		Due = std::max(Due + Period, Time);
		DrawFrame(Commands, Target, static_cast<int>(Width), static_cast<int>(Height));
		return SDL_SubmitGPUCommandBuffer(Commands);
	}

	std::optional<FSecondTouch> FSecondWindow::TouchOf(const SDL_Event& Event) const
	{
		using EKind = FSecondTouch::EKind;
		const SDL_WindowID Id = Window != nullptr ? SDL_GetWindowID(Window) : 0;
		switch (Event.type)
		{
		case SDL_EVENT_FINGER_DOWN:
		case SDL_EVENT_FINGER_MOTION:
		case SDL_EVENT_FINGER_UP:
		case SDL_EVENT_FINGER_CANCELED:
		{
			const SDL_TouchFingerEvent& Finger = Event.tfinger;
			if (Finger.touchID != SecondDisplay && (Id == 0 || Finger.windowID != Id))
			{
				return std::nullopt;
			}
			const EKind Kind = Event.type == SDL_EVENT_FINGER_DOWN ? EKind::Down : Event.type == SDL_EVENT_FINGER_MOTION ? EKind::Moved
				: Event.type == SDL_EVENT_FINGER_UP ? EKind::Lifted : EKind::Cancelled;
			return FSecondTouch{Kind, Finger.fingerID, Finger.x, Finger.y};
		}
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP:
		case SDL_EVENT_MOUSE_MOTION:
		{
			const bool bMotion = Event.type == SDL_EVENT_MOUSE_MOTION;
			if (Id == 0 || (bMotion ? Event.motion.windowID : Event.button.windowID) != Id || (bMotion ? Event.motion.which : Event.button.which) == SDL_TOUCH_MOUSEID
				|| (bMotion ? (Event.motion.state & SDL_BUTTON_LMASK) == 0 : Event.button.button != SDL_BUTTON_LEFT))
			{
				return std::nullopt;
			}
			int Width = 1;
			int Height = 1;
			SDL_GetWindowSize(Window, &Width, &Height);
			const float X = (bMotion ? Event.motion.x : Event.button.x) / static_cast<float>(Width);
			const float Y = (bMotion ? Event.motion.y : Event.button.y) / static_cast<float>(Height);
			return FSecondTouch{bMotion ? EKind::Moved : Event.button.down ? EKind::Down : EKind::Lifted, 0, X, Y};
		}
		default:
			return std::nullopt;
		}
	}

	bool FSecondWindow::HasFocus() const
	{
		return Window != nullptr && (SDL_GetWindowFlags(Window) & SDL_WINDOW_INPUT_FOCUS) != 0;
	}

	bool FSecondWindow::IsClosed(const SDL_Event& Event) const
	{
		return Window != nullptr && Event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && Event.window.windowID == SDL_GetWindowID(Window);
	}

	namespace SecondSurface
	{
		void Offer([[maybe_unused]] ANativeWindow* Surface, [[maybe_unused]] int Width, [[maybe_unused]] int Height, [[maybe_unused]] float Rate)
		{
#if defined(SDL_PLATFORM_ANDROID)
			FOffer& Now = SdlKit::Offer();
			const std::lock_guard Lock(Now.Access);
			ANativeWindow_acquire(Surface);
			if (Now.Surface != nullptr)
			{
				ANativeWindow_release(Now.Surface);
			}
			Now.Surface = Surface;
			Now.Period = Rate > 0.0f ? static_cast<Uint64>(SDL_NS_PER_SECOND / static_cast<double>(Rate)) : 0;
			Now.Number = ++Now.Offered;
			SDL_Log("The second display offers %d x %d pixels, %.0f times a second", Width, Height, static_cast<double>(Rate));
#endif
		}

		void Withdraw()
		{
#if defined(SDL_PLATFORM_ANDROID)
			FOffer& Now = SdlKit::Offer();
			const std::lock_guard Lock(Now.Access);
			if (Now.Surface != nullptr)
			{
				ANativeWindow_release(Now.Surface);
				Now.Surface = nullptr;
			}
			Now.Number = 0;
#endif
		}

		void Touch(const FSecondTouch& Touch)
		{
			using EKind = FSecondTouch::EKind;
			SDL_Event Event{};
			Event.type = Touch.Kind == EKind::Down ? SDL_EVENT_FINGER_DOWN : Touch.Kind == EKind::Moved ? SDL_EVENT_FINGER_MOTION
				: Touch.Kind == EKind::Lifted ? SDL_EVENT_FINGER_UP : SDL_EVENT_FINGER_CANCELED;
			Event.tfinger.timestamp = SDL_GetTicksNS();
			Event.tfinger.touchID = SecondDisplay;
			Event.tfinger.fingerID = Touch.Finger;
			Event.tfinger.x = Touch.X;
			Event.tfinger.y = Touch.Y;
			Event.tfinger.pressure = 1.0f;
			SDL_PushEvent(&Event);
		}
	}
}
