#include "SecondScreen/WorldPage.h"

#include "Foundation/LittleEndian.h"
#include "Game/ChapterCardDrawing.h"
#include "Game/ChapterTitles.h"
#include "Game/GameLoop.h"
#include "Game/GameRun.h"
#include "Game/GameSession.h"
#include "Game/WorldMapProgram.h"
#include "Menu/OptionsText.h"
#include "SecondScreen/PanelParts.h"
#include "SecondScreen/SecondScreen.h"
#include "WorldMap/WorldMapContext.h"
#include "WorldMap/WorldMapMovement.h"
#include "WorldMap/WorldMapStateLayout.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Weltall
{
	namespace
	{
		enum EZone : int32
		{
			MapZone,
			HereZone,
			MemberZone = 10,
			CommandZone = 20,
		};

		constexpr FPanelRect WholeScreen{0.0f, 0.0f, static_cast<float>(FSecondScreen::Size.Width), static_cast<float>(FSecondScreen::Size.Height)};

		/** As the field's page. */
		struct FLayout
		{
			FPanelRect Top;
			FPanelRect Map;
			FPanelRect Party;
			FPanelRect Commands;
		};

		FLayout Layout()
		{
			FPanelRect Left = WholeScreen;
			FLayout Parts;
			Parts.Top = Left.TakeTop(PanelParts::TopLineHeight);
			Parts.Commands = Left.TakeBottom(PanelParts::CommandsHeight);
			Left.TakeBottom(1.0f);
			Parts.Party = Left.TakeBottom(PanelParts::PartyHeight);
			Parts.Party.TakeLeft(2.0f);
			Parts.Party.TakeRight(2.0f);
			Left.TakeBottom(4.0f);
			Parts.Map = Left;
			return Parts;
		}

		constexpr FDrawColor MapEdge{78, 82, 100};

		/** The world's units a pixel shows near by: a cell's tile has as many of the display's pixels as texels. */
		constexpr float NearScale = 32.0f;

		/** A tap on the whole world this near the party, in pixels, looks at the party. */
		constexpr float PartyReach = 16.0f;

		/** How long the chart stays where it was pulled to, and the seconds in which the view goes most of the way to where it belongs. */
		constexpr double PulledFor = 4.0;
		constexpr double ViewSeconds = 0.18;

		/** What is left of the page's light while a scene has the party. */
		constexpr double SceneLight = 0.45;
		constexpr double LightSeconds = 0.35;

		/**
		 * The first of the leader's steps in which they are no longer walking or riding, that of a gear in which it is aboard the
		 * ship, and the first of a gear's and the ship's in which they do more than obey the player.
		 */
		constexpr int16 LeaderAboardStep = 2;
		constexpr int16 GearAboardStep = 2;
		constexpr int16 FirstBusyStep = 8;

		const FWorldMapProgram* WorldMapOf(const FGameRun& Game)
		{
			return Game.Loop() != nullptr ? Game.Loop()->WorldMap() : nullptr;
		}

		/** Whether the party does as the pad says, as it does from the first moment, before the picture has come up: no scene has it, and nobody is climbing into anything or out. */
		bool IsInHand(const FWorldMapContext& Map)
		{
			const FWorldMapTask& Leader = Map.Tasks[FWorldMapContext::LeaderSlot];
			const FWorldMapTask& Gear = Map.Tasks[FWorldMapContext::GearSlot];
			const FWorldMapTask& Ship = Map.Tasks[FWorldMapContext::VehicleSlot];
			const bool bAboard = Map.TravelMode >= WorldMapTravel::SandShip;
			// The one ridden is aboard before the others are; a party on foot may have left theirs there.
			const int16 GearBusyStep = Map.TravelMode == WorldMapTravel::Gears ? GearAboardStep : FirstBusyStep;
			return !Map.bCutscene && Map.Running != 0 && Map.MenuRequested == 0
				&& (bAboard ? Ship.Step < FirstBusyStep : Leader.Step < LeaderAboardStep && Gear.Step < GearBusyStep);
		}
	}

	void FWorldPage::StartConsole(const FGameRun&)
	{
		*this = FWorldPage();
	}

	void FWorldPage::Follow(FGameRun& Game, bool, bool)
	{
		const FWorldMapProgram* const Program = WorldMapOf(Game);
		bFree = false;
		if (Program == nullptr || Game.Session() == nullptr)
		{
			bInHand = false;
			Here.reset();
			return;
		}
		FGameSession& Session = *Game.Session();
		const FMesEncoding& Encoding = Session.Text().Font.Encoding();
		Chart.Follow(*Program, Game.Loop()->ProgramRuns(), Encoding);
		Confirm = Session.Pad().HasJapaneseCommands() ? EPadButton::Circle : EPadButton::Cross;
		const bool bTicked = Program->TicksMap() && Program->Runtime().LastFrame() == EWorldMapFrame::Tick;
		if (!Program->TicksMap() || Program->Runtime().LastFrame() != EWorldMapFrame::Paused)
		{
			PlayTime = Session.Game().PlayTime();
		}
		Here.reset();
		if (bTicked && IsInHand(Program->Runtime().Context()))
		{
			FollowHere(*Program, Encoding);
		}
		if (bTicked || Program->LatestFrame() == nullptr)
		{
			// The pause and the menu leave the party in the player's hands.
			bInHand = bTicked && IsInHand(Program->Runtime().Context()) && Program->Runtime().Context().Fading == 0;
		}
		bFree = bTicked && bInHand && Program->Runtime().CouldOpenMenu();
		const bool bHidden = LittleEndian::ReadU16(Session.Game().Block(), WorldMapStateLayout::MinimapHidden) != 0;
		if (bSmallMapHidden && *bSmallMapHidden != bHidden && bInHand)
		{
			bWhole = !bWhole;
			bHereAtTop.reset();
			PulledSeconds = 0.0;
		}
		bSmallMapHidden = bHidden;
	}

	void FWorldPage::FollowHere(const FWorldMapProgram& Program, const FMesEncoding& Encoding)
	{
		const FWorldMapContext& Map = Program.Runtime().Context();
		// Beside the ship, or any other thing in the way, the button is for that and the place comes after it (ReadFootInput).
		if (Map.TravelMode < WorldMapTravel::SandShip && Map.Contact.Contact != 0)
		{
			if (Map.Contact.Slot == FWorldMapContext::VehicleSlot)
			{
				Here = FHere{{}, true};
			}
		}
		else if (Map.Place != -1)
		{
			Here = FHere{Map.Messages ? WorldPlaceName(*Map.Messages, Map.Place, Encoding) : std::vector<uint8>(), false};
		}
	}

	void FWorldPage::Open(FGameRun&)
	{
		bViewSet = false;
		PulledSeconds = 0.0;
	}

	FWorldView FWorldPage::Home(float Alpha) const
	{
		if (bWhole || !Chart.HasParty())
		{
			return FWorldChart::WholeView(Layout().Map);
		}
		const FWorldChart::FParty Party = Chart.Party(Alpha);
		return {NearScale, Party.X, Party.Z};
	}

	void FWorldPage::Take(const FPanelGesture& Gesture, FGameRun& Game, FPanelHands& Hands)
	{
		const FPanelRect Area = Layout().Map;
		if (Gesture.Zone == HereZone && Gesture.Kind == FPanelGesture::EKind::Tapped)
		{
			if (Here && !Game.HoldsGame())
			{
				Hands.Press(Confirm);
			}
			return;
		}
		if (PanelParts::OpenMenu(Gesture, MemberZone, CommandZone, Game, Hands) || Gesture.Zone != MapZone || !Chart.HasParty())
		{
			return;
		}
		if (Gesture.Kind == FPanelGesture::EKind::Tapped)
		{
			PulledSeconds = 0.0;
			const FWorldChart::FParty Party = Chart.Party(1.0f);
			const FPanelPoint Leader = FWorldChart::Place(Area, View, Party.X, Party.Z);
			if (bWhole && std::hypot(Gesture.X - Leader.X, Gesture.Y - Leader.Y) > PartyReach)
			{
				// Near by, but there: the party's surroundings come back as after a pull.
				const FWorldView There = FWorldChart::At(Area, View, {Gesture.X, Gesture.Y});
				PulledX = FWorldGround::Way(Party.X, There.X);
				PulledZ = FWorldGround::Way(Party.Z, There.Z);
				PulledSeconds = PulledFor;
			}
			bWhole = !bWhole;
			bHereAtTop.reset();
			Hands.Sound(Game, EPanelSound::Cursor);
		}
		else if (Gesture.Kind == FPanelGesture::EKind::Pulled)
		{
			if (PulledSeconds <= 0.0)
			{
				const FWorldView From = Home(1.0f);
				PulledX = FWorldGround::Way(From.X, View.X);
				PulledZ = FWorldGround::Way(From.Z, View.Z);
			}
			PulledX -= Gesture.ByX * View.UnitsPerPixel;
			PulledZ -= Gesture.ByY * View.UnitsPerPixel;
			PulledSeconds = PulledFor;
		}
	}

	void FWorldPage::Update(FGameRun& Game, FPanelHands&, const FPanelTouch& Touch, double DeltaSeconds)
	{
		const double WantedLight = bInHand ? 1.0 : SceneLight;
		const double LightStep = DeltaSeconds / LightSeconds;
		Light = WantedLight > Light ? std::min(Light + LightStep, WantedLight) : std::max(Light - LightStep, WantedLight);
		if (!Chart.IsThere())
		{
			return;
		}
		FWorldView Wanted = Home(Game.FrameAlpha());
		if (!Touch.IsHeld(MapZone) || !Chart.HasParty())
		{
			PulledSeconds = Chart.HasParty() ? std::max(PulledSeconds - DeltaSeconds, 0.0) : 0.0;
		}
		if (PulledSeconds > 0.0)
		{
			Wanted.X = FWorldGround::Within(Wanted.X + PulledX);
			// The whole world is as high as the chart: it only goes round.
			Wanted.Z = bWhole ? Wanted.Z : FWorldGround::Within(Wanted.Z + PulledZ);
		}
		if (!bViewSet)
		{
			View = Wanted;
			bViewSet = true;
			return;
		}
		const float Share = static_cast<float>(1.0 - std::exp(-DeltaSeconds / ViewSeconds));
		View.X = FWorldGround::Within(View.X + FWorldGround::Way(View.X, Wanted.X) * Share);
		View.Z = FWorldGround::Within(View.Z + FWorldGround::Way(View.Z, Wanted.Z) * Share);
		// Evenly to the eye, and all the way, so that the ground's texels come to lie on the display's pixels.
		const float Ratio = Wanted.UnitsPerPixel / View.UnitsPerPixel;
		View.UnitsPerPixel = std::abs(Ratio - 1.0f) < 0.004f ? Wanted.UnitsPerPixel : View.UnitsPerPixel * std::pow(Ratio, Share);
	}

	void FWorldPage::Draw(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch)
	{
		const FGameSession* const Session = Game.Session();
		if (Session == nullptr)
		{
			return;
		}
		const FLayout Parts = Layout();
		const FChapter* const Chapter = Session->Chapters().Find(Session->Game().SavedEventVariable(0));
		if (Chart.IsThere() && bViewSet)
		{
			// The message log and the like take the buttons for themselves.
			const bool bHere = Here && !Game.HoldsGame();
			const PanelParts::FDoor Door = bHere ? PanelParts::FDoor{.Codes = Here->Name, .Word = Here->bBoards ? OptionsText::SecondScreen::Board : OptionsText::SecondScreen::Enter, .Button = Confirm}
				: PanelParts::FDoor{};
			// In the south of the whole world it would lie over the party, and the place it is about.
			const FWorldChart::FParty Party = Chart.Party(Game.FrameAlpha());
			const FPanelRect HereAt = bHere ? PanelParts::DoorRect(Canvas, Parts.Map, Door, FWorldChart::Place(Parts.Map, View, Party.X, Party.Z), bHereAtTop) : FPanelRect();
			if (!bHere)
			{
				bHereAtTop.reset();
			}
			Chart.Draw(Canvas, Parts.Map, View, Home(Game.FrameAlpha()), Game.FrameAlpha(), HereAt.Inset(-6.0f));
			Touch.Zone(MapZone, Parts.Map, EPanelZone::Pulled);
			if (bHere)
			{
				PanelParts::DrawDoor(Canvas, HereAt, Door, Touch.IsHeld(HereZone));
				Touch.Zone(HereZone, HereAt.Inset(-4.0f));
			}
			Canvas.Fill({Parts.Map.X, Parts.Map.Y, Parts.Map.Width, 1.0f}, MapEdge);
			Canvas.Fill({Parts.Map.X, Parts.Map.Bottom() - 1.0f, Parts.Map.Width, 1.0f}, MapEdge);
		}
		// The world has no name, and which chapter it is may say where to go.
		PanelParts::TopLine(Canvas, Parts.Top, *Session, Chapter != nullptr ? FChapterCardDrawing::Text(*Chapter) : std::string(), PlayTime);
		const std::array<FMemberFigures, 3> Members = PartyFiguresOf(*Session);
		const bool bOpens = bFree && !Game.HoldsGame();
		PanelParts::Party(Canvas, Touch, Parts.Party, Members, MemberZone, bOpens);
		PanelParts::Commands(Canvas, Touch, Parts.Commands, Members, CommandZone, bOpens, bOpens);
		if (Light < 1.0)
		{
			Canvas.Dim(static_cast<float>(Light));
		}
	}
}
