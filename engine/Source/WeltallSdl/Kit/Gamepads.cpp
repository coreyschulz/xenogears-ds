#include "Kit/Gamepads.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <string>
#include <string_view>

namespace SdlKit
{
	namespace
	{
		/** A motor runs this long after the last frame that has it running. */
		constexpr Uint32 MotorMilliseconds = 500;

#if defined(SDL_PLATFORM_ANDROID)
		/**
		 * The gamepad built into AYN's handhelds. Its face buttons tell the letters printed on them, which are placed as
		 * Nintendo's, where Android means A for the bottom one, and SDL, which has no mapping of its own for it, takes them so.
		 */
		constexpr std::string_view LetteredPad = "Odin Controller";

		/** A mapping of SDL's with the buttons of the letters in each other's places. */
		std::string WithLettersPlaced(std::string_view Mapping)
		{
			std::string Placed;
			while (!Mapping.empty())
			{
				const std::size_t End = std::min(Mapping.find(','), Mapping.size());
				std::string Field(Mapping.substr(0, End));
				if (Field.starts_with("a:") || Field.starts_with("b:"))
				{
					Field[0] = Field[0] == 'a' ? 'b' : 'a';
				}
				else if (Field.starts_with("x:") || Field.starts_with("y:"))
				{
					Field[0] = Field[0] == 'x' ? 'y' : 'x';
				}
				Placed += Field + ",";
				Mapping.remove_prefix(std::min(End + 1, Mapping.size()));
			}
			return Placed + "face:bayx,";
		}

		/** Gives such a gamepad's buttons their places, before it is opened. */
		void PlaceLetters(SDL_JoystickID Id)
		{
			const char* const Name = SDL_GetGamepadNameForID(Id);
			if (Name == nullptr || LetteredPad != Name)
			{
				return;
			}
			char* const Mapping = SDL_GetGamepadMappingForID(Id);
			if (Mapping != nullptr && std::string_view(Mapping).find(",face:") == std::string_view::npos && !SDL_SetGamepadMapping(Id, WithLettersPlaced(Mapping).c_str()))
			{
				SDL_LogWarn(SDL_LOG_CATEGORY_INPUT, "The gamepad's buttons cannot be placed: %s", SDL_GetError());
			}
			SDL_free(Mapping);
		}
#endif
	}

	FGamepads::~FGamepads()
	{
		for (const FOpen& Open : Opened)
		{
			SDL_CloseGamepad(Open.Gamepad);
		}
	}

	SDL_Gamepad* FGamepads::Open(const SDL_GamepadDeviceEvent& Event)
	{
		if (std::any_of(Opened.begin(), Opened.end(), [&Event](const FOpen& Open) { return Open.Id == Event.which; }))
		{
			return nullptr;
		}
#if defined(SDL_PLATFORM_ANDROID)
		PlaceLetters(Event.which);
#endif
		SDL_Gamepad* Gamepad = SDL_OpenGamepad(Event.which);
		if (Gamepad != nullptr)
		{
			Opened.push_back({Gamepad, Event.which});
		}
		return Gamepad;
	}

	bool FGamepads::HasNintendoLetters(SDL_Gamepad* Gamepad)
	{
		return SDL_GetGamepadButtonLabel(Gamepad, SDL_GAMEPAD_BUTTON_SOUTH) == SDL_GAMEPAD_BUTTON_LABEL_B;
	}

	void FGamepads::Close(const SDL_GamepadDeviceEvent& Event)
	{
		const auto Gone = std::find_if(Opened.begin(), Opened.end(), [&Event](const FOpen& Open) { return Open.Id == Event.which; });
		if (Gone != Opened.end())
		{
			SDL_CloseGamepad(Gone->Gamepad);
			Opened.erase(Gone);
		}
	}

	void FGamepads::RunMotors(const std::vector<SDL_JoystickID>& Running)
	{
		for (FOpen& Open : Opened)
		{
			const bool bRuns = std::find(Running.begin(), Running.end(), Open.Id) != Running.end();
			if (bRuns || Open.bRuns)
			{
				// The high-frequency motor is the small one of the two.
				SDL_RumbleGamepad(Open.Gamepad, 0, bRuns ? SDL_MAX_UINT16 : 0, MotorMilliseconds);
			}
			Open.bRuns = bRuns;
		}
	}
}
