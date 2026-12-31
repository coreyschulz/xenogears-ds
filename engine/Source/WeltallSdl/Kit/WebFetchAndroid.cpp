#include "Kit/WebFetch.h"

#include <SDL3/SDL_platform_defines.h>

#if defined(SDL_PLATFORM_ANDROID)
#include "Kit/AndroidHost.h"

namespace SdlKit
{
	FWebPage FetchWebPage(const FWebQuery& Query, const std::atomic<bool>& bStopped)
	{
		// Once asked, the system's own requests end only with their time.
		return bStopped ? FWebPage{} : AndroidHost::Fetch(Query, AnswerSeconds);
	}
}
#endif
