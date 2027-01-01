#pragma once

#include <SDL3/SDL_platform_defines.h>

#if defined(SDL_PLATFORM_ANDROID)
#include "Kit/WebRequest.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace SdlKit
{
	/** What the program asks of its Android activity (GameActivity.java), whose methods these are; from any thread. */
	namespace AndroidHost
	{
		/** Opens the system's folder picker. Told gets the folder the activity made of the one the player picked, empty where they closed it; on the system's thread. */
		void ChooseFolder(std::function<void(const std::string& Folder)> Told);

		/** Shows the page that asks for the game's discs, with Text, or takes it away. */
		void ShowSetup(const std::string& Text);
		void HideSetup();

		/** The files the discs were found in: those of the player's folder the activity has open for the game at its next start, before anything else in it. Told once for each change. */
		void KeepDiscs(const std::vector<std::string>& Files);

		/** Has the player's folder looked through again, for discs that came or went, and waits for it, though not for long. */
		void LookThroughDiscs();

		/** The page's buttons, by the numbers the activity gives them. */
		enum class ESetupAnswer : int
		{
			ChooseFolder,
			LookAgain,
			Exit,
		};
		/** The button the player pressed on it since the last call. */
		std::optional<ESetupAnswer> TakeSetupAnswer();

		/** Whether the device has a second display the game can show something on, whether it does now or not. */
		bool HasSecondDisplay();

		/** Whether the game is to show anything on the device's second display, which otherwise keeps what the system has there. Told once for each change. */
		void UseSecondDisplay(bool bUse);

		/** What the player types, by the numbers the activity gives it. */
		enum class ETyped : int
		{
			Nothing,
			Name,
			Password,
		};
		/** Has the system's keyboard up for it, whichever display was touched last, or takes it away. Closed by the player, it ends the text input of SDL's window. */
		void Type(ETyped What);

		/** The numbers of pictures a second the first display can show, in order. */
		std::vector<int> DisplayRates();

		/** How many of them it is to show; 0, as many as it can. */
		void UseDisplayRate(int Rate);

		/** How far a transfer through the system's file pickers is (FileTransfers.java); kind, state and failure by the numbers the caller gives them. */
		struct FTransferTold
		{
			int Kind = 0;
			int State = 0;
			int Failure = 0;
			std::string Name;
			int File = 0;
			int Files = 0;
			std::int64_t Copied = 0;
			std::int64_t Total = 0;
			std::string Detail;
		};
		/** What the transfers tell, on threads of the system's. */
		struct FTransferEars
		{
			std::function<void(FTransferTold Told)> Told;
			/** A zip picked for a mod, open as Descriptor, which is the callee's from then on: whether it is read where it lies, by its address, instead of unpacked. */
			std::function<bool(int Descriptor, const std::string& Name, const std::string& Address)> Link;
		};
		/** Nobody is told any more once this returns, where there are none. A file picked before there were any is copied from then on. */
		void SetTransferEars(FTransferEars Ears);
		/** Opens the picker for a transfer of the kind: Path is the folder files go into or come from, or the file copied out; Name what is written is to be called. */
		void StartTransfer(int Kind, const std::string& Path, const std::string& Name);
		/** A file picked before opened again by its address, for the caller to close; -1 where it is not to be had. */
		int OpenPicked(const std::string& Address);
		/** The permission to read the files at these addresses is kept, and that for any other file picked given back. */
		void KeepPicked(const std::vector<std::string>& Addresses);

		/** The folder the player has their saves kept in step with (SaveFolder.java). Told hears, on any thread, that its picker closed; nobody once this returns, where it is none. */
		void SetSaveFolderChosen(std::function<void()> Told);
		void ChooseSaveFolder();
		void ForgetSaveFolder();
		struct FSaveFolderChosen
		{
			/** What tells it from any other; empty while there is none. */
			std::string Id;
			/** Where the player finds it. */
			std::string Place;
		};
		FSaveFolderChosen SaveFolder();
		/** The paths of the saves in it; nothing where it cannot be looked through. What follows speaks of it as last listed. */
		std::optional<std::vector<std::string>> ListSaveFolder();
		std::optional<std::string> ReadSaveFolder(const std::string& Path);
		bool WriteSaveFolder(const std::string& Path, const std::string& Bytes);
		bool RemoveSaveFolder(const std::string& Path);

		/** The page at an address, waited for on the calling thread. */
		FWebPage Fetch(const FWebQuery& Query, int Seconds);

		/** Vibrates briefly for a touch on a control, where the device can. */
		void VibrateForTouch();
	}
}
#endif
