#include "App/SdlApp.h"

#include "Foundation/PathText.h"
#include "Game/StateNotice.h"
#include "Host/GameHost.h"
#include "Host/GameServices.h"
#include "Host/HostNotices.h"
#include "Host/PlayerAssets.h"
#include "Input/GamePads.h"
#include "Kit/AndroidHost.h"
#include "Kit/CrashReport.h"
#include "Kit/Dialogs.h"
#include "Kit/Gpu/SecondWindow.h"
#include "Kit/Gpu/WindowGpu.h"
#include "Kit/ProgramFolders.h"
#include "Media/GameFileIndex.h"
#include "Menu/MenuGameMenus.h"
#include "Menu/MenuLanguage.h"
#include "Menu/MenuResources.h"
#include "Menu/OptionsText.h"
#include "Rendering/FrameRenderer.h"
#include "Rendering/GpuDisplayDevice.h"
#include "SecondScreen/SecondScreen.h"
#include "Textures/TextureModLibrary.h"

#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_timer.h>

#include <string_view>
#include <system_error>
#include <utility>

namespace Weltall::Sdl
{
	namespace
	{
		constexpr const char* Title = "Xenogears DS";
		constexpr const char* AppIdentifier = "com.xenogearsds.app";

		/** The second window's size on a desktop: half the pixels of a handheld's lower display, whose shape it has. */
		constexpr int DesktopSecondWidth = 620;
		constexpr int DesktopSecondHeight = 540;

		/** How often the discs are looked for again where nobody is there to say when. */
		constexpr double LookAgainSeconds = 2.0;

		/** The folder -Games= names, else Games beside the program. */
		std::filesystem::path GamesFolderOf(int ArgumentCount, char** Arguments)
		{
			constexpr std::string_view Option = "-Games=";
			for (int Index = 1; Index < ArgumentCount; ++Index)
			{
				const std::string_view Argument = Arguments[Index];
				if (Argument.starts_with(Option))
				{
					return TextPath(Argument.substr(Option.size()));
				}
			}
			const std::filesystem::path Games = SdlKit::ProgramFolder() / "Games";
#if defined(SDL_PLATFORM_IOS) || defined(SDL_PLATFORM_ANDROID)
			// The Files app, or a computer, shows the player only the folders that are there.
			std::error_code Error;
			std::filesystem::create_directories(Games, Error);
#endif
			return Games;
		}

		/** Where the player finds one of the program's files: its path, on iOS its place in the Files app. */
		std::filesystem::path PlaceOf(const std::filesystem::path& File)
		{
#if defined(SDL_PLATFORM_IOS)
			return std::filesystem::path("Files") / Title / File.lexically_relative(SdlKit::ProgramFolder());
#else
			return File;
#endif
		}

		/** What the kit tells of a touch, as the second screen takes it. */
		EPanelTouch PanelTouchOf(SdlKit::FSecondTouch::EKind Kind)
		{
			switch (Kind)
			{
			case SdlKit::FSecondTouch::EKind::Down:
				return EPanelTouch::Down;
			case SdlKit::FSecondTouch::EKind::Moved:
				return EPanelTouch::Moved;
			case SdlKit::FSecondTouch::EKind::Lifted:
				return EPanelTouch::Lifted;
			case SdlKit::FSecondTouch::EKind::Cancelled:
				break;
			}
			return EPanelTouch::Cancelled;
		}

#if defined(SDL_PLATFORM_ANDROID)
		void KeepDiscs(const FGameDiscs& Discs)
		{
			std::vector<std::string> Found;
			for (const std::filesystem::path& File : Discs.Library().Files())
			{
				Found.push_back(PathText(File));
			}
			SdlKit::AndroidHost::KeepDiscs(Found);
		}
#endif

		/** What the player is told while no disc is there: with the buttons Choose folder, where bChooses, Look again and Exit. */
		std::string MissingText(const FPlayerFiles& Files, [[maybe_unused]] bool bChooses)
		{
#if defined(SDL_PLATFORM_IOS)
			return DiscsMissingInFilesText(Files.Discs);
#elif defined(SDL_PLATFORM_ANDROID)
			// The activity's page says what is needed itself, and adds what was found that does not serve.
			return DiscsFoundText(Files.Discs);
#else
			const std::filesystem::path SettingsFile = Files.Settings.SettingsFile();
			return DiscsMissingText(Files.Discs, bChooses ? nullptr : &SettingsFile, false);
#endif
		}
	}

	std::unique_ptr<FSdlApp> FSdlApp::Start(int ArgumentCount, char** Arguments)
	{
		SDL_SetAppMetadata(Title, WELTALL_VERSION, AppIdentifier);
#if defined(SDL_PLATFORM_ANDROID)
		SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
		// The window on the second display may take the keys: the gamepad is the game's all the same.
		SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
		// The activity has the system's keyboard up while something is typed (AndroidHost::Type).
		SDL_SetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD, "0");
#endif
		if (!SDL_Init(SDL_INIT_VIDEO))
		{
			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "SDL cannot start: %s", SDL_GetError());
			return nullptr;
		}
		std::unique_ptr<FSdlApp> App(new FSdlApp(GamesFolderOf(ArgumentCount, Arguments)));
		SDL_Log("%s, Weltall %s", Title, WELTALL_VERSION);
		const std::filesystem::path& Log = App->Files.Log.File();
		SdlKit::ReportCrashes(Log, Title, GameCrashedText(PlaceOf(Log), PlaceOf(SdlKit::CrashDumpOf(Log)), WELTALL_VERSION));
		// The game is played without sound or gamepads all the same.
		for (const SDL_InitFlags Devices : {SDL_INIT_AUDIO, SDL_INIT_GAMEPAD})
		{
			if (!SDL_InitSubSystem(Devices))
			{
				SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "No %s here: %s", Devices == SDL_INIT_AUDIO ? "sound" : "gamepads", SDL_GetError());
			}
		}
		if (const std::optional<FError> Failed = App->OpenWindow())
		{
			App->Stopped(*Failed, false);
			App->TellStop();
			return nullptr;
		}
#if defined(SDL_PLATFORM_IOS) || defined(SDL_PLATFORM_ANDROID)
		// A phone's player has the screen in hand before anything else; a handheld's its buttons.
		if (!SDL_HasGamepad())
		{
			App->Controls.UseTouch();
		}
#endif
		return App;
	}

	FSdlApp::FSdlApp(const std::filesystem::path& Games)
		: Files(Games), Controls(Files.Settings.PlayedControls()), Input(Controls)
	{
		if (!SdlKit::IsUnattended())
		{
			Achievements = std::make_unique<FAchievements>(Web, WELTALL_VERSION, Files.Profile.Achievements(), LogReport);
		}
		Files.Settings.SetChanged([this]() { FollowSettings(); });
		FollowLanguage();
	}

	FSdlApp::~FSdlApp() = default;

	std::optional<FError> FSdlApp::OpenWindow()
	{
		Window = SdlKit::FWindow::Create(Title);
		if (!Window)
		{
			return FError{std::string("the game's window cannot open: ") + SDL_GetError()};
		}
		Gpu = SdlKit::FWindowGpu::Create(Window->Get());
		if (!Gpu)
		{
			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "The game's window cannot be drawn: %s", SDL_GetError());
			return FError{std::string(OptionsText::Stop::NoGraphics)};
		}
		SDL_GPUDevice* const Device = Gpu->Device();
		SDL_Log("Drawing through %s", SDL_GetGPUDeviceDriver(Device));
		Renderer = FFrameRenderer::Create(Device, Gpu->Format());
		if (!Renderer)
		{
			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "The game cannot be drawn: %s", SDL_GetError());
			return FError{std::string(OptionsText::Stop::NoGraphics)};
		}
		TexturePacks = std::make_unique<FTextureModLibrary>(LogReport, FGpuDisplayDevice::SurfaceAtlas(Device));
#if defined(SDL_PLATFORM_ANDROID)
		TexturePacks->SetLinkedPacks(OpenPickedFile);
		SaveFolder = std::make_unique<FAndroidSaveFolder>();
		DeviceFiles = std::make_unique<FAndroidFiles>(FDeviceFiles::FFolders{Files.Discs.Games().parent_path(), Files.Profile.Saves, Files.Log.File().parent_path(),
			SdlKit::ContentFolder().parent_path() / "Import"}, Title, [this]() { SaveFolder->Sync().Sync(); });
#endif
		Assets = std::make_unique<FPlayerAssets>(Files.Discs, Files.Settings, Files.Content, *TexturePacks, LogReport);
		DisplayDevice = std::make_unique<FGpuDisplayDevice>(Device, *TexturePacks);
		FolderChooser = std::make_unique<FDiscFolderChooser>(Window->Get(), Files.Discs, Files.Settings);
#if defined(SDL_PLATFORM_ANDROID)
		// Told of the surfaces the other display offers, whether or not they are drawn to.
		Second = std::make_unique<SdlKit::FSecondWindow>(Device, Title, DesktopSecondWidth, DesktopSecondHeight);
#endif
		FollowWindow();
		Window->Show();
		StartGame();
		if (SdlKit::IsHandheld())
		{
			SDL_HideCursor();
		}
		LastCounter = SDL_GetPerformanceCounter();
		return std::nullopt;
	}

	void FSdlApp::FollowSettings()
	{
		const FPlayerSettings& Settings = Files.Settings.Settings();
		Controls.SetBindings(Files.Settings.PlayedControls());
		Files.Discs.FollowDiscFolder(Settings.DiscFolder);
		FollowWindow();
		if (Assets)
		{
			Assets->FollowSettings();
		}
		if (Host)
		{
			Host->Run().ApplySettings(Settings);
		}
	}

	void FSdlApp::FollowWindow()
	{
		// Once for each choice: the player may size the window otherwise after.
		const FDisplayOptions& Display = Files.Settings.Settings().Display;
		if (!bWindowFollowed || Display.bFullScreen != Followed.bFullScreen || Display.WindowSize != Followed.WindowSize)
		{
			Window->SetMode(Display.bFullScreen, {Display.WindowSize.Width, Display.WindowSize.Height});
		}
#if defined(SDL_PLATFORM_ANDROID)
		if (!bWindowFollowed || Display.FrameRate != Followed.FrameRate)
		{
			SdlKit::AndroidHost::UseDisplayRate(Display.FrameRate);
		}
#endif
		Followed = Display;
		bWindowFollowed = true;
	}

	FDisplayModes FSdlApp::DisplayModes() const
	{
		FDisplayModes Modes;
#if defined(SDL_PLATFORM_ANDROID)
		Modes.bStopsInBackground = true;
		Modes.bHasSecondScreen = SdlKit::AndroidHost::HasSecondDisplay();
		const std::vector<int> Rates = SdlKit::AndroidHost::DisplayRates();
		Modes.FrameRates.assign(Rates.begin(), Rates.end());
#elif defined(SDL_PLATFORM_IOS)
		Modes.bStopsInBackground = true;
#else
		Modes.bHasSecondScreen = true;
		Modes.bSupportsFullscreen = true;
		for (const SdlKit::FWindow::FSize& Size : Window->DisplaySizes())
		{
			Modes.WindowSizes.push_back({Size.Width, Size.Height});
		}
		Modes.Window = {Window->Size().Width, Window->Size().Height};
#endif
		return Modes;
	}

	void FSdlApp::ShowGameIcon(const FIso9660& Disc)
	{
		const auto Index = FGameFileIndex::ReadFrom(Disc);
		const auto Icon = Index ? ReadGameIcon(Disc.Image(), *Index) : TResult<FGameIcon>(Index.Error());
		if (Icon)
		{
			Window->SetIcon({Icon->Pixels.front().data(), Icon->Pixels.size() * Icon->Pixels.front().size()}, FGameIcon::Size);
		}
	}

	void FSdlApp::ToggleFullScreen()
	{
		FPlayerSettings Settings = Files.Settings.Settings();
		Settings.Display.bFullScreen = !Settings.Display.bFullScreen;
		Files.Settings.Change(Settings);
	}

	void FSdlApp::FollowLanguage()
	{
		SetMenuLanguage(ShownMenuLanguage(Files.Settings.Settings().MenuLanguage, Files.Discs.Library().PlayedLanguage()));
	}

	void FSdlApp::StartGame()
	{
		SinceLooked = 0.0;
		FollowLanguage();
		const FIso9660* Disc = Files.Discs.StartDisc();
		if (Disc == nullptr)
		{
			return;
		}
		ShowGameIcon(*Disc);
		Files.OpenSaves();
		Files.Mods.GiveTo(Files.Discs.Library());
		Assets->GiveToDiscs();
		auto Powered = FGameHost::PowerOn(*Disc, Files.Discs.OtherDisc(), {Files.Content, Files.Mods.Folder()}, [this, Disc]() { return Sound.Start(*Disc); },
			Files.Settings.Settings(), *DisplayDevice);
		if (!Powered)
		{
			Stopped(Powered.Error(), false);
			return;
		}
		Host = std::move(*Powered);
		GiveGameServices();
#if defined(SDL_PLATFORM_ANDROID)
		Files.Saves->SetChanged([this]() { SaveFolder->Sync().Sync(); });
		SaveFolder->Sync().Use(Files.Saves->Folder(), Files.Discs.Library().PlayedEdition() == EDiscEdition::Japanese ? "Japan" : "");
		KeepDiscs(Files.Discs);
		SdlKit::AndroidHost::HideSetup();
#endif
	}

	void FSdlApp::GiveGameServices()
	{
		FGameServices Services;
		Services.Settings = &Files.Settings;
		Services.Discs = &Files.Discs;
		Services.Mods = &Files.Mods;
		Services.Saves = &*Files.Saves;
		Services.States = &*Files.States;
		Services.Glyphs = &Controls;
		Services.Keys = &Controls;
		Services.Assets = Assets.get();
#if defined(SDL_PLATFORM_ANDROID)
		// The other disc may have come into the player's folder from a computer, with the game in front all the while.
		Services.DiscsSought = []() { SdlKit::AndroidHost::LookThroughDiscs(); };
#endif
		Services.DiscsLookedFor = [this]()
		{
			Assets->GiveToDiscs();
#if defined(SDL_PLATFORM_ANDROID)
			KeepDiscs(Files.Discs);
#endif
		};
		Services.DiscFolder = FolderChooser.get();
#if defined(SDL_PLATFORM_ANDROID)
		Services.DeviceFiles = &DeviceFiles->Transfers();
		Services.SaveFolder = &SaveFolder->Sync();
#endif
		Services.Achievements = Achievements.get();
		Services.Typing = &TextTyping.Typing();
		Services.DisplayModes = [this]() { return DisplayModes(); };
		Services.Quit = [this]() { bQuit = true; };
		Services.Stopped = [this](const FError& Error) { Stopped(Error, true); };
		GiveServices(Host->Run(), std::move(Services));
	}

	void FSdlApp::Stopped(const FError& Error, bool bStarted)
	{
		SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "The game %s: %s", bStarted ? "stopped" : "cannot start", Error.Message.c_str());
		bAskForDiscs = false;
		const std::filesystem::path LogFile = PlaceOf(Files.Log.File());
		StopNotice = GameStoppedText(Error, bStarted, &LogFile, WELTALL_VERSION);
	}

	bool FSdlApp::TellStop()
	{
		const int Pressed = SdlKit::ShowMessage(Window ? Window->Get() : nullptr, Title, StopNotice, {std::string(OptionsText::Window::Exit)});
		StopNotice.clear();
		return Pressed >= 0;
	}

	void FSdlApp::FollowSecond()
	{
		const bool bWanted = Files.Settings.Settings().SecondScreen.bShown;
#if defined(SDL_PLATFORM_ANDROID)
		SdlKit::AndroidHost::UseSecondDisplay(bWanted);
#elif !defined(SDL_PLATFORM_IOS)
		if (!bWanted || !Host)
		{
			SecondRenderer.reset();
			Second.reset();
			SecondPicture.Forget();
		}
		else if (!Second && !SdlKit::IsUnattended())
		{
			Second = std::make_unique<SdlKit::FSecondWindow>(Gpu->Device(), Title, DesktopSecondWidth, DesktopSecondHeight);
		}
#endif
		const bool bThere = Second && Second->IsThere() && bWanted;
		bSecondThere = bThere;
		if (bThere && (!SecondRenderer || Second->Format() != SecondFormat))
		{
			SecondFormat = Second->Format();
			SecondPicture.Forget();
			SecondRenderer = FFrameRenderer::Create(Gpu->Device(), SecondFormat);
			if (!SecondRenderer)
			{
				SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "The second display cannot be drawn to: %s", SDL_GetError());
			}
		}
		if (Host)
		{
			Host->Second().SetShown(bThere && SecondRenderer);
		}
		Controls.SetSecondScreen(bThere);
	}

	void FSdlApp::CloseSecond()
	{
		FPlayerSettings Settings = Files.Settings.Settings();
		Settings.SecondScreen.bShown = false;
		Files.Settings.Change(Settings);
	}

	bool FSdlApp::IsInUse() const
	{
#if defined(SDL_PLATFORM_ANDROID)
		// Either display may have the focus, and nobody tells which; the system stops the program itself once it is out of sight.
		return true;
#else
		return Window->HasFocus() || (Second && Second->HasFocus());
#endif
	}

	void FSdlApp::Play(double DeltaSeconds)
	{
		const FDisplayOptions& Display = Files.Settings.Settings().Display;
		const bool bInUse = IsInUse();
		const bool bHeld = !bInUse && Display.bPauseInBackground;
		// A game holding itself still makes no sound either, though it takes the player's buttons.
		Sound.Advance(DeltaSeconds, bHeld || Host->Run().HoldsGame(), !bInUse && !Display.bSoundInBackground);
		if (bHeld)
		{
			Input.RunMotors({});
			return;
		}
		FGameRun& Run = Host->Run();
		FSecondScreen& Below = Host->Second();
		Below.Update(Run, DeltaSeconds);
		FPlayedFrame Frame = Controls.TakeFrame(static_cast<float>(DeltaSeconds), !Run.UsesShouldersForSpeed(), Run.ReadsSecondPad());
		Run.AddViewInput(Frame.View);
		for (const EControlAction Key : Frame.PortKeys)
		{
			Run.PressPortKey(Key);
		}
		// The second screen presses the first controller's buttons beside the player, and is a controller where there is no other.
		Frame.Held.Buttons |= Below.HeldButtons();
		Frame.Pads.bConnected = Frame.Pads.bConnected || Below.IsShown();
		Run.SetPads(Frame.Pads);
		Run.Update(DeltaSeconds, Frame.Held);
		Input.RunMotors(Run.Motors());
	}

	void FSdlApp::LookAgain()
	{
		Files.Discs.Rescan();
		StartGame();
	}

	void FSdlApp::AwaitDiscs(double DeltaSeconds)
	{
		SinceLooked += DeltaSeconds;
		if (FolderChooser->IsChoosing())
		{
			return;
		}
#if defined(SDL_PLATFORM_ANDROID)
		// The activity's own page asks, over the picture, and the player answers it whenever they like.
		if (const std::optional<SdlKit::AndroidHost::ESetupAnswer> Answer = SdlKit::AndroidHost::TakeSetupAnswer())
		{
			switch (*Answer)
			{
			case SdlKit::AndroidHost::ESetupAnswer::ChooseFolder:
				FolderChooser->Choose();
				return;
			case SdlKit::AndroidHost::ESetupAnswer::LookAgain:
				bAskForDiscs = true;
				LookAgain();
				if (Host)
				{
					return;
				}
				break;
			case SdlKit::AndroidHost::ESetupAnswer::Exit:
				bQuit = true;
				return;
			}
		}
		if (bAskForDiscs)
		{
			bAskForDiscs = false;
			SdlKit::AndroidHost::ShowSetup(MissingText(Files, true));
		}
		return;
#endif
		if (bAskForDiscs)
		{
			AskForDiscs();
		}
		else if (SinceLooked >= LookAgainSeconds)
		{
			LookAgain();
		}
	}

	void FSdlApp::AskForDiscs()
	{
		namespace Text = OptionsText::Discs;
		const bool bChooses = FolderChooser->CanChoose();
		std::vector<std::string> Buttons;
		if (bChooses)
		{
			Buttons.emplace_back(std::string(Text::ChooseFolderButton));
		}
		Buttons.emplace_back(std::string(Text::LookAgainButton));
		Buttons.emplace_back(std::string(OptionsText::Window::Exit));
		const int Pressed = SdlKit::ShowMessage(Window->Get(), Title, MissingText(Files, bChooses), Buttons);
		if (Pressed < 0)
		{
			bAskForDiscs = false;
			bQuit = bQuit || SdlKit::IsHandheld();
			return;
		}
		if (Pressed == static_cast<int>(Buttons.size()) - 1)
		{
			bQuit = true;
			return;
		}
		if (bChooses && Pressed == 0)
		{
			FolderChooser->Choose();
			return;
		}
		LookAgain();
	}

	SDL_AppResult FSdlApp::Iterate()
	{
		const uint64 Now = SDL_GetPerformanceCounter();
		const double DeltaSeconds = static_cast<double>(Now - LastCounter) / static_cast<double>(SDL_GetPerformanceFrequency());
		LastCounter = Now;
		Files.Settings.Advance(DeltaSeconds);
		if (FolderChooser->Follow() && !Host)
		{
			// The same folder may hold other discs now.
			Files.Discs.Rescan();
			bAskForDiscs = true;
		}
#if defined(SDL_PLATFORM_ANDROID)
		DeviceFiles->Transfers().Follow(Files.Mods, Files.Settings, [this]() { Assets->ReloadReplacements(); });
		if (Host)
		{
			if (std::optional<std::string> Line = SaveFolder->Sync().Follow(Host->Run().Menus().ShowsCards()))
			{
				Host->Run().Notice().Show(std::move(*Line));
			}
		}
		if (Host && SdlKit::AndroidHost::TakeSetupAnswer() == SdlKit::AndroidHost::ESetupAnswer::ChooseFolder)
		{
			// The folder chosen after the system ended the program that asked for it: the activity tells of it at once.
			FolderChooser->Choose();
		}
#endif
		Assets->Tick();
		FollowSecond();

		// A window beside others may leave the mouse free, which it then holds only while one of its buttons is held; beside the
		// second screen's, which the mouse touches, it has to.
		const FDisplayOptions& Display = Files.Settings.Settings().Display;
		const bool bFree = bSecondThere || (!Display.bFullScreen && Display.WindowMouse == EWindowMouse::Free);
		Window->HoldMouse(Host && Window->HasFocus() && !FolderChooser->IsChoosing() && (!bFree || Input.IsMouseButtonHeld()));

		if (Host)
		{
			Play(DeltaSeconds);
			TextTyping.Follow(Window->Get());
		}
		if (!IsPictureDue())
		{
			// Nothing new to show: until the next vertical blank of the game's is due.
			SDL_DelayPrecise(SDL_NS_PER_MS);
			return bQuit ? SDL_APP_SUCCESS : SDL_APP_CONTINUE;
		}
		if (!Draw())
		{
			Sound.Advance(0.0, true, true);
			Stopped(FError{std::string(OptionsText::Stop::GraphicsLost)}, true);
			TellStop();
			return SDL_APP_FAILURE;
		}
		DrawSecond();
		if (!StopNotice.empty())
		{
			Window->HoldMouse(false);
			Sound.Advance(0.0, true, true);
			bQuit = TellStop() || SdlKit::IsHandheld() || bQuit;
		}
		else if (!Host && Files.Discs.StartDisc() == nullptr)
		{
			AwaitDiscs(DeltaSeconds);
		}
		else if (!Host && bAskForDiscs)
		{
			// Found in the folder the player just chose.
			bAskForDiscs = false;
			StartGame();
		}
		return bQuit ? SDL_APP_SUCCESS : SDL_APP_CONTINUE;
	}

	bool FSdlApp::IsPictureDue()
	{
		if (!SdlKit::KeepsGameRate() || !Host)
		{
			return true;
		}
		// Shown anew now and then whatever the game does: a notice of the port's fades by itself.
		constexpr Uint64 Longest = 100 * SDL_NS_PER_MS;
		const FGameRun& Run = Host->Run();
		const Uint64 Now = SDL_GetTicksNS();
		if (Run.FramesRun() == FramesDrawn && !Run.HoldsGame() && !bQuit && StopNotice.empty() && Now - LastDrawn < Longest)
		{
			return false;
		}
		FramesDrawn = Run.FramesRun();
		LastDrawn = Now;
		return true;
	}

	bool FSdlApp::Draw()
	{
		const bool bDrawn = Gpu->Draw([this](SDL_GPUCommandBuffer* Commands, SDL_GPUTexture* Target, int Width, int Height)
		{
			const FPlayerSettings& Settings = Files.Settings.Settings();
			Controls.FollowWindow(static_cast<float>(Width) / static_cast<float>(Height));
			const FTouchPad* Pad = Controls.ShownTouchPad();
			Renderer->Render(Commands, Target, Width, Height, Settings.Display, Host ? Host->Capture() : FDisplayFrame{},
				Pad != nullptr ? DrawTouchPad(*Pad, Height, Settings.Controls.TouchOpacity) : FTouchControlsDraw{});
		});
		if (!bDrawn)
		{
			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "The GPU takes no commands: %s", SDL_GetError());
		}
		return bDrawn;
	}

	void FSdlApp::DrawSecond()
	{
		if (!Host || !Host->Second().IsShown())
		{
			return;
		}
		if (!Second->IsDue())
		{
			return;
		}
		if (std::exchange(SecondWindows, Second->Windows()) != Second->Windows())
		{
			SecondPicture.Forget();
		}
		const FDisplayFrame Below = Host->CaptureSecond();
		if (SecondWidth > 0 && !SecondPicture.IsNew(*SecondRenderer, SecondWidth, SecondHeight, FSecondScreen::ScreenOptions(), Below))
		{
			Second->KeepLast();
			return;
		}
		const bool bDrawn = Second->Draw([this, &Below](SDL_GPUCommandBuffer* Commands, SDL_GPUTexture* Target, int Width, int Height)
		{
			SecondWidth = Width;
			SecondHeight = Height;
			SecondRenderer->Render(Commands, Target, Width, Height, FSecondScreen::ScreenOptions(), Below, FTouchControlsDraw{});
		});
		if (!bDrawn)
		{
			SecondPicture.Forget();
		}
	}

	SDL_AppResult FSdlApp::HandleEvent(const SDL_Event& Event)
	{
		if (Event.type >= SDL_EVENT_WINDOW_FIRST && Event.type <= SDL_EVENT_WINDOW_LAST)
		{
			// The second window may have another size, or have lost what it showed.
			SecondPicture.Forget();
		}
		if (Second)
		{
			Second->Follow(Event);
			if (const std::optional<SdlKit::FSecondTouch> Touch = Second->TouchOf(Event))
			{
				if (Host)
				{
					Host->Second().Touch(PanelTouchOf(Touch->Kind), Touch->Finger, Touch->X, Touch->Y, SecondWidth, SecondHeight);
				}
				return SDL_APP_CONTINUE;
			}
			if (Second->IsClosed(Event))
			{
				CloseSecond();
				return SDL_APP_CONTINUE;
			}
		}
		if (SdlKit::IsHandheld())
		{
			// The lower screen alone can be touched: while it shows nothing of the game's, a finger there means nothing.
			if (Event.type == SDL_EVENT_FINGER_DOWN || Event.type == SDL_EVENT_FINGER_MOTION || Event.type == SDL_EVENT_FINGER_UP || Event.type == SDL_EVENT_FINGER_CANCELED)
			{
				return SDL_APP_CONTINUE;
			}
		}
		switch (Event.type)
		{
		case SDL_EVENT_QUIT:
		// The game's own window: SDL quits by itself only where it is the last one.
		case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
			return SDL_APP_SUCCESS;
		case SDL_EVENT_TERMINATING:
		case SDL_EVENT_WILL_ENTER_BACKGROUND:
			Files.Settings.SaveUnsaved();
			return SDL_APP_CONTINUE;
#if defined(SDL_PLATFORM_ANDROID)
		case SDL_EVENT_DID_ENTER_FOREGROUND:
			// The player may have been away to play on another device, whose saves are in the folder by now.
			if (SaveFolder)
			{
				SaveFolder->Sync().Sync();
			}
			return SDL_APP_CONTINUE;
#endif
		case SDL_EVENT_KEY_DOWN:
			// Alt and Enter, or F11, as in the Unreal frontend.
			if (Event.key.scancode == SDL_SCANCODE_F11 || (Event.key.scancode == SDL_SCANCODE_RETURN && (Event.key.mod & SDL_KMOD_ALT) != 0))
			{
				if (!Event.key.repeat)
				{
					ToggleFullScreen();
				}
				return SDL_APP_CONTINUE;
			}
			break;
		default:
			break;
		}
		if (!TextTyping.HandleEvent(Event))
		{
#if defined(SDL_PLATFORM_ANDROID)
			const bool bOnScreen = TextTyping.Typing().IsAsked();
#else
			const bool bOnScreen = false;
#endif
			Input.HandleEvent(Event, Window->HoldsMouse(), bOnScreen);
		}
		return SDL_APP_CONTINUE;
	}
}
