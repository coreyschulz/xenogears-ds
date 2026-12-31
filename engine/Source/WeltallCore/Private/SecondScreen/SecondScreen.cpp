#include "SecondScreen/SecondScreen.h"

#include "Battle/BattleContext.h"
#include "Battle/BattleRuntime.h"
#include "Display/DisplayDevice.h"
#include "Display/DisplayPool.h"
#include "Display/GameDisplay.h"
#include "Field/EventContext.h"
#include "Field/FieldRuntime.h"
#include "Game/BattleGameProgram.h"
#include "Game/FieldMovie.h"
#include "Game/FieldProgram.h"
#include "Game/GameLoop.h"
#include "Game/GameRun.h"
#include "Game/GameSession.h"
#include "Game/KernelState.h"
#include "Menu/MenuGameMenus.h"
#include "Presentation/ScreenLayout.h"
#include "SecondScreen/BattlePage.h"
#include "SecondScreen/FieldPage.h"
#include "SecondScreen/MenuPage.h"
#include "SecondScreen/PanelArt.h"
#include "SecondScreen/PanelCanvas.h"
#include "SecondScreen/PanelHands.h"
#include "SecondScreen/PanelTouch.h"
#include "SecondScreen/QuietPage.h"
#include "SecondScreen/TalkPage.h"
#include "SecondScreen/TalkScene.h"
#include "SecondScreen/WorldPage.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>

namespace Weltall
{
	namespace
	{
		/** The pages, by what the game runs. */
		enum class EPage : uint8
		{
			Quiet,
			Field,
			Talk,
			World,
			Battle,
			Menu,
			Count,
		};

		/** One page goes and the next comes, as the game's own pictures fade. */
		constexpr double FadeOutSeconds = 0.12;
		constexpr double FadeInSeconds = 0.22;

		/**
		 * Taps on one place that come within this of one another are a series, as somebody goes through a battle's result with.
		 * What is left of it once another page is there is not meant for that page, for so long at the most. After a battle or a
		 * conversation, where a tap mostly just goes on, it can be a slow one; elsewhere whoever knows the menus may be as quick
		 * on purpose. A finger that has gone further than so many pixels has gone to something, and means it. So does one that
		 * is there too early and finds nothing yet: a series begins with a tap that there was something for.
		 */
		constexpr double SeriesGap = 0.5;
		constexpr double SlowSeriesGap = 0.8;
		constexpr double SeriesLasts = 1.0;
		constexpr double SlowSeriesLasts = 1.5;
		constexpr float SeriesReach = 28.0f;

		/** How long nobody touches the screen or presses a button before it dims, how long that takes, and how much of its light stays. */
		constexpr double IdleSeconds = 45.0;
		constexpr double DimSeconds = 2.0;
		constexpr float DimLight = 0.45f;

		/** The menu opens within this of its button, the darkening before it included. */
		constexpr double WishLasts = 1.0;

		constexpr FPanelRect WholeScreen{0.0f, 0.0f, static_cast<float>(FSecondScreen::Size.Width), static_cast<float>(FSecondScreen::Size.Height)};
	}

	struct FSecondScreen::FState
	{
		explicit FState(IDisplayDevice& Device) : Art(Device) {}

		IPanelPage& Page(EPage Which) { return *Pages[static_cast<std::size_t>(Which)]; }

		/** The page for what the game does now. */
		EPage PageFor(const FGameRun& Game) const;

		/** An empty list of the screen's size for this frame. */
		std::shared_ptr<FDisplayList> TakeList(const std::shared_ptr<IDisplayVram>& Vram);

		/** A finger comes down: whether it goes on with a series of taps from before the page, or what it shows, was there. */
		bool GoesOnWithSeries(FPanelPoint At);
		/** What is shown from now on is something else than what was touched so far; taps on that came as far apart as InGap, and there can be some left for InLasts. */
		void BeginAnew(double InGap, double InLasts);

		FPanelArt Art;
		FPanelTouch Touch;
		FPanelHands Hands;
		TDisplayPool<FDisplayList> Lists;

		FQuietPage Quiet;
		FFieldPage Field;
		FTalkPage Talk;
		FWorldPage World;
		FBattlePage Battle;
		FMenuPage Menu;
		std::array<IPanelPage*, static_cast<std::size_t>(EPage::Count)> Pages{&Quiet, &Field, &Talk, &World, &Battle, &Menu};

		bool bShown = false;
		EPage Shown = EPage::Quiet;
		/** How much of the page's light there is, 0 to 1, and how long what is shown has had all of it. */
		double Light = 0.0;
		double LitSeconds = 0.0;
		/** The page's last (IPanelPage::Newcomer). */
		int32 Newcomer = 0;
		/** When and where a finger last came down, whether all since what is shown changed were taps of one series, and how far apart those can be. */
		double LastDown = -SlowSeriesGap;
		FPanelPoint LastPlace{};
		bool bSeries = false;
		double Gap = SeriesGap;
		double Lasts = SeriesLasts;
		/** The last tap was one of a series, or can be the first of one. */
		bool bTapped = false;
		double Seconds = 0.0;
		double Idle = 0.0;
		/** How long the menu's screen asked for has waited for the menu to open. */
		double WishSeconds = 0.0;
		uint16 Held = 0;
	};

	EPage FSecondScreen::FState::PageFor(const FGameRun& Game) const
	{
		const FGameLoop* const Loop = Game.Loop();
		if (Loop == nullptr || Loop->Stage() == EGameLoopStage::Boot || Loop->Movie() != nullptr)
		{
			return EPage::Quiet;
		}
		if (Game.Menus().Running() != nullptr)
		{
			return EPage::Menu;
		}
		if (const FFieldProgram* const Program = Loop->Field())
		{
			if (Program->Movie() != nullptr && Program->Movie()->View() != EFieldMovieView::InScene)
			{
				return EPage::Quiet;
			}
			const FEventContext* const Context = Program->TicksField() ? &Program->Runtime().Context() : nullptr;
			if (Context != nullptr && Context->RunningMap == FKernelState::TitleMap)
			{
				return EPage::Quiet;
			}
			if (Talk.IsUnderWay())
			{
				return EPage::Talk;
			}
			// What follows the title or a movie may stand in the dark for a while, or be a scene with nobody of the party in it.
			// So may a conversation that a battle or a menu came into: it goes on, or the party goes its way.
			const FTalkMoment Moment = Context != nullptr ? FTalkMoment::Of(*Context) : FTalkMoment();
			const bool bGoesOn = Talk.IsBroken() && Moment.bGoesOn;
			return (Shown == EPage::Quiet || Talk.IsBroken()) && (!Moment.bFree || bGoesOn) ? EPage::Quiet : EPage::Field;
		}
		if (Loop->WorldMap() != nullptr)
		{
			return EPage::World;
		}
		return Loop->Battle() != nullptr ? EPage::Battle : EPage::Quiet;
	}

	bool FSecondScreen::FState::GoesOnWithSeries(FPanelPoint At)
	{
		const bool bQuick = Seconds - std::exchange(LastDown, Seconds) < Gap;
		const FPanelPoint Before = std::exchange(LastPlace, At);
		const bool bGoesOn = bTapped && bQuick && std::hypot(At.X - Before.X, At.Y - Before.Y) < SeriesReach;
		bTapped = bGoesOn || (Light >= 1.0 && Touch.HasSomethingAt(At.X, At.Y));
		bSeries = bSeries && bGoesOn && LitSeconds < Lasts;
		return bSeries;
	}

	void FSecondScreen::FState::BeginAnew(double InGap, double InLasts)
	{
		LitSeconds = 0.0;
		bSeries = true;
		Gap = InGap;
		Lasts = InLasts;
	}

	std::shared_ptr<FDisplayList> FSecondScreen::FState::TakeList(const std::shared_ptr<IDisplayVram>& Vram)
	{
		std::shared_ptr<FDisplayList> List = Lists.Take();
		List->Screen = Size;
		List->Place = EDisplayPlace::Middle;
		List->Compass.reset();
		List->Latest.Primitives.clear();
		List->bPrevious = false;
		List->Alpha = 1.0f;
		List->Vram = Vram;
		List->IconVram = nullptr;
		return List;
	}

	FSecondScreen::FSecondScreen(IDisplayDevice& Device) : State(std::make_unique<FState>(Device)) {}

	FSecondScreen::~FSecondScreen() = default;

	void FSecondScreen::SetShown(bool bInShown)
	{
		if (bInShown == State->bShown)
		{
			return;
		}
		State->bShown = bInShown;
		State->Light = 0.0;
		State->Idle = 0.0;
		State->Held = 0;
		ForgetTouches();
	}

	bool FSecondScreen::IsShown() const
	{
		return State->bShown;
	}

	FShownElsewhere FSecondScreen::TakenOver(const FGameRun& Game) const
	{
		FShownElsewhere Taken;
		if (Game.Settings().SecondScreen.bClearsFirst && State->Art.IsReady())
		{
			// Whichever page is shown yet: the first screen never has any of them, so nothing blinks there as the pages change.
			Taken.bMenus = true;
			Taken.bCompass = true;
			Taken.bMinimap = true;
			Taken.bBattleHud = true;
		}
		return Taken;
	}

	void FSecondScreen::StartConsole(const FGameRun& Game)
	{
		State->Art.StartConsole(Game);
		State->Touch.Forget();
		State->Hands.Forget();
		for (IPanelPage* const Page : State->Pages)
		{
			Page->StartConsole(Game);
		}
		State->Shown = EPage::Quiet;
		State->Light = 0.0;
	}

	void FSecondScreen::Follow(FGameRun& Game, bool bNewProgram)
	{
		if (!State->bShown)
		{
			return;
		}
		if (const FGameSession* const Session = Game.Session())
		{
			// In a battle somebody can change their form, which the state of the game around it does not have.
			const FBattleGameProgram* const Battle = Game.Loop() != nullptr ? Game.Loop()->Battle() : nullptr;
			State->Art.FollowLooks(Battle != nullptr ? Battle->Runtime().Context().PartyLooks() : Session->Game().CharacterLooks());
		}
		for (std::size_t Index = 0; Index < State->Pages.size(); ++Index)
		{
			State->Pages[Index]->Follow(Game, bNewProgram, Index == static_cast<std::size_t>(State->Shown));
		}
	}

	void FSecondScreen::Touch(EPanelTouch Kind, uint64 Finger, float X, float Y, int32 Width, int32 Height)
	{
		// Where the page lies on the display, as FDisplayListPart draws it.
		const FDisplayRect Place = PictureArea(Width, Height, ScreenOptions(), Size).ScreenRect(Size);
		if (!State->bShown || Place.Width <= 0 || Place.Height <= 0)
		{
			return;
		}
		State->Idle = 0.0;
		const FPanelPoint At{(X * static_cast<float>(Width) - static_cast<float>(Place.X)) * static_cast<float>(Size.Width) / static_cast<float>(Place.Width),
			(Y * static_cast<float>(Height) - static_cast<float>(Place.Y)) * static_cast<float>(Size.Height) / static_cast<float>(Place.Height)};
		if (Kind == EPanelTouch::Down && State->GoesOnWithSeries(At))
		{
			return;
		}
		State->Touch.Touch(Kind, Finger, At.X, At.Y);
	}

	void FSecondScreen::ForgetTouches()
	{
		State->Touch.Forget();
		State->Hands.Forget();
	}

	void FSecondScreen::Update(FGameRun& Game, double DeltaSeconds)
	{
		// The menus opened from now on are touched on their page; the first screen stays lit under them.
		FMenuGameMenus& Menus = Game.Menus();
		Menus.SetTouch(State->bShown ? &State->Menu : nullptr);
		Menus.SetElsewhere(State->bShown && TakenOver(Game).bMenus);
		// A screen of the menu that was asked for as the game took the party in hand is not opened later instead.
		State->WishSeconds = Menus.HasWish() ? State->WishSeconds + DeltaSeconds : 0.0;
		if (State->WishSeconds > WishLasts || !State->bShown)
		{
			Menus.Wish(std::nullopt);
		}
		if (!State->bShown)
		{
			return;
		}
		State->Seconds += DeltaSeconds;
		FGameSession* const Console = Game.Session();
		// The game's menus are read there, for as long as that takes.
		const bool bInUse = State->Shown == EPage::Menu || State->Touch.IsTouched() || (Console != nullptr && Console->Pad().Held() != 0);
		State->Idle = bInUse ? 0.0 : State->Idle + DeltaSeconds;
		const EPage Wanted = State->PageFor(Game);
		if (Wanted != State->Shown)
		{
			State->Light -= DeltaSeconds / FadeOutSeconds;
			if (State->Light <= 0.0)
			{
				State->Light = 0.0;
				// The quiet one often just stands between two others while the next is read: then the one before it counts.
				const EPage Before = std::exchange(State->Shown, Wanted);
				const bool bSlow = Before == EPage::Quiet ? State->Gap > SeriesGap : Before == EPage::Battle || Before == EPage::Talk;
				State->BeginAnew(bSlow ? SlowSeriesGap : SeriesGap, bSlow ? SlowSeriesLasts : SeriesLasts);
				// In a conversation the rest of a series just goes on, which is what it was meant for.
				State->bSeries = Wanted != EPage::Talk;
				State->Touch.Forget();
				State->Page(Wanted).Open(Game);
				State->Newcomer = State->Page(Wanted).Newcomer().Number;
				if (Wanted == EPage::Quiet && (Before == EPage::Battle || (Before == EPage::Menu && State->Talk.IsBroken())))
				{
					State->Quiet.ComeUp();
				}
			}
		}
		else
		{
			State->LitSeconds += State->Light >= 1.0 ? DeltaSeconds : 0.0;
			State->Light = std::min(State->Light + DeltaSeconds / FadeInSeconds, 1.0);
		}
		IPanelPage& Page = State->Page(State->Shown);
		for (const FPanelGesture& Gesture : State->Touch.Take(DeltaSeconds))
		{
			// A page on its way out is not asked any more, and one on its way in not yet: the second of two quick taps on a
			// menu's Back would otherwise fall on what lies there in the field.
			if (Wanted == State->Shown && State->Light >= 1.0)
			{
				Page.Take(Gesture, Game, State->Hands);
			}
		}
		Page.Update(Game, State->Hands, State->Touch, DeltaSeconds);
		if (const IPanelPage::FNewcomer Came = Page.Newcomer(); std::exchange(State->Newcomer, Came.Number) != Came.Number)
		{
			State->BeginAnew(Came.Gap, Came.Lasts);
		}
		if (Page.HasNews())
		{
			State->Idle = 0.0;
		}
		State->Held = State->Hands.Advance(DeltaSeconds);
	}

	uint16 FSecondScreen::HeldButtons() const
	{
		return State->Held;
	}

	void FSecondScreen::Capture(const FGameRun& Game, FGameDisplay& Display, FDisplayFrame& Frame)
	{
		Frame.Clear();
		Frame.Screen = Size;
		// A console that could not start again left nothing behind to draw with.
		if (!State->Art.IsReady() || Game.Loop() == nullptr)
		{
			return;
		}
		const FSecondScreenOptions& Options = Game.Settings().SecondScreen;
		const float Dimmed = Options.bDims ? static_cast<float>(std::clamp((State->Idle - IdleSeconds) / DimSeconds, 0.0, 1.0)) : 0.0f;
		const float Light = static_cast<float>(State->Light) * (1.0f - Dimmed * (1.0f - DimLight));
		State->Touch.BeginZones();
		State->Art.FollowButtons(Game.ButtonGlyphs());
		IPanelPage& Page = State->Page(State->Shown);
		const std::shared_ptr<IDisplayVram> Vram = State->Art.Follow();
		const std::shared_ptr<FDisplayList> Below = State->TakeList(Vram);
		{
			FPanelCanvas Canvas(State->Art, Below->Latest, State->Seconds);
			Canvas.Gradient(WholeScreen, PanelColour::BackdropTop, PanelColour::BackdropBottom);
			Page.Draw(Game, Canvas, State->Touch);
			Canvas.Dim(Light);
		}
		Frame.Layers.emplace_back(FDisplayListPart(Below));
		const FMenuParts BattleParts = Page.ShowsBattleParts();
		if (Page.ShowsMenu() || BattleParts != 0)
		{
			if (Page.ShowsMenu())
			{
				Display.CaptureMenu(Game, FMenuPage::Placement, Light * State->Menu.MenuLight(), Frame);
			}
			else
			{
				Display.CaptureBattleParts(Game, BattleParts, FMenuPage::Placement, Light, Frame);
			}
			const std::shared_ptr<FDisplayList> Above = State->TakeList(Vram);
			FPanelCanvas Canvas(State->Art, Above->Latest, State->Seconds);
			Page.DrawOver(Game, Canvas, State->Touch);
			Canvas.Dim(Light);
			Frame.Layers.emplace_back(FDisplayListPart(Above));
		}
		// Letters first written on this page are among the pictures now.
		State->Art.Follow();
		// The player's texture packs have pictures for the page as well; what is exported for them are the game's own alone.
		if (!Game.Settings().bCaptureTextures)
		{
			State->Art.FollowPictures(Frame);
		}
	}

	FDisplayOptions FSecondScreen::ScreenOptions()
	{
		FDisplayOptions Options;
		Options.Aspect = EDisplayAspect::Window;
		Options.bIntegerScaling = false;
		Options.Crt = ECrtFilter::Off;
		return Options;
	}
}
