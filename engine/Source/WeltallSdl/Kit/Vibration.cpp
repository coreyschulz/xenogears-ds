#include "Kit/Vibration.h"

#include "Kit/AndroidHost.h"

namespace SdlKit
{
	void VibrateForTouch()
	{
#if defined(SDL_PLATFORM_ANDROID)
		AndroidHost::VibrateForTouch();
#endif
	}
}
