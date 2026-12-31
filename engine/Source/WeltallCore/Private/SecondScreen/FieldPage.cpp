#include "SecondScreen/FieldPage.h"

#include "Field/EventContext.h"
#include "Field/FieldRuntime.h"
#include "Game/ChapterCardDrawing.h"
#include "Game/ChapterTitles.h"
#include "Game/FieldProgram.h"
#include "Game/GameLoop.h"
#include "Game/GameRun.h"
#include "Game/GameSession.h"
#include "Menu/OptionsText.h"
#include "SecondScreen/PanelParts.h"
#include "SecondScreen/SecondScreen.h"
#include "SecondScreen/TalkScene.h"

#include <algorithm>
#include <cmath>

namespace Weltall
{
	namespace
	{
		enum EZone : int32
		{
			MapZone,
			CompassZone,
			DoorZone,
			MemberZone = 10,
			CommandZone = 20,
		};

		constexpr FPanelRect WholeScreen{0.0f, 0.0f, static_cast<float>(FSecondScreen::Size.Width), static_cast<float>(FSecondScreen::Size.Height)};

		struct FLayout
		{
			FPanelRect Top;
			FPanelRect Map;
			FPanelRect Party;
			FPanelRect Commands;
			FPanelPoint Compass;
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
			Parts.Compass = {Left.Right() - 22.0f, Left.Y + 22.0f};
			return Parts;
		}

		constexpr float CompassRadius = 13.0f;
		/** Its letter goes round it. */
		constexpr float CompassReach = CompassRadius + 5.5f;
		/** The words on the map keep that far from its edge. */
		constexpr float WordsMargin = 3.0f;
		/** Ways out no farther apart than that say but once where they lead, if that is the same place. */
		constexpr float WordsShared = 20.0f;
		constexpr FDrawColor MapEdge{78, 82, 100};

		/** The world's units a pixel shows near by, and the least it shows when the whole map is smaller than the frame. */
		constexpr float NearScale = 10.0f;
		constexpr float LeastScale = 2.0f;

		/** The part of a view's scale that it may still lack to be where it was going. */
		constexpr float SettledScale = 0.03f;

		/** How long the map stays where it was pulled to, and the seconds in which the view goes most of the way to where it belongs. */
		constexpr double PulledFor = 4.0;
		constexpr double ViewSeconds = 0.18;

		/** What is left of the page's light while a scene has the party, and the ticks after which it counts as one: a blow on the way holds the party for 12. */
		constexpr double SceneLight = 0.45;
		constexpr int32 SceneTicks = 15;
		constexpr double LightSeconds = 0.35;

		/** The map goes at a way out, and the next one comes, in this time each. */
		constexpr double MapSeconds = 0.25;

		/** The place's name goes, and the next one comes, in this time each. */
		constexpr double PlaceSeconds = 0.3;

		/** What is left of the compass over something, and how long it takes to go and to come back. */
		constexpr double CompassLeft = 0.3;
		constexpr double CompassSeconds = 0.3;

		double Towards(double From, double To, double Step)
		{
			return To > From ? std::min(From + Step, To) : std::max(From - Step, To);
		}

		bool Overlap(const FPanelRect& A, const FPanelRect& B)
		{
			return A.X < B.Right() && B.X < A.Right() && A.Y < B.Bottom() && B.Y < A.Bottom();
		}

		FPanelRect About(FPanelPoint Middle, float Reach)
		{
			return {Middle.X - Reach, Middle.Y - Reach, 2.0f * Reach, 2.0f * Reach};
		}

		const FFieldProgram* FieldOf(const FGameRun& Game)
		{
			return Game.Loop() != nullptr ? Game.Loop()->Field() : nullptr;
		}
	}

	void FFieldPage::StartConsole(const FGameRun& Game)
	{
		Map.Forget();
		bViewSet = false;
		bSettled = false;
		MapLight = 0.0;
		bInHand = false;
		HeldTicks = SceneTicks;
		bFree = false;
		bBriefly = false;
		Place.clear();
		ShownPlace.clear();
		Names = FPlaceNames();
		if (const FGameSession* const Session = Game.Session())
		{
			Names.Read(*Session);
		}
	}

	void FFieldPage::Follow(FGameRun& Game, bool, bool)
	{
		const FFieldProgram* const Field = FieldOf(Game);
		const FGameSession* const Session = Game.Session();
		const bool bTicks = Field != nullptr && Field->TicksField();
		const EFieldFrame Frame = bTicks ? Field->Runtime().LastFrame() : EFieldFrame::Tick;
		if (Session != nullptr && Frame != EFieldFrame::Paused)
		{
			PlayTime = Session->Game().PlayTime();
		}
		bFree = false;
		bBriefly = false;
		Door.reset();
		if (!bTicks)
		{
			bInHand = false;
			HeldTicks = SceneTicks;
			return;
		}
		const FEventContext& Context = Field->Runtime().Context();
		Map.Follow(*Field, Game.Loop()->ProgramRuns());
		bSettled = Context.SettleTicks == 0 && !Context.Requests.bMapChange;
		if (Viewed != Map.Which())
		{
			// Nothing of how the last map was looked at holds for this one.
			Viewed = Map.Which();
			Labels.Forget();
			PulledSeconds = 0.0;
			GoneLight = Gone.empty() ? 0.0 : MapLight;
			MapLight = 0.0;
			bViewSet = false;
		}
		// At once: it is drawn before the next update.
		if (Map.IsThere() && IsViewLoose())
		{
			Goal = WantedView(1.0f);
			View = Goal;
			bViewSet = true;
		}
		if (Session != nullptr)
		{
			FollowPlace(*Session, Context.RunningMap);
			Confirm = Game.Session()->Pad().HasJapaneseCommands() ? EPadButton::Circle : EPadButton::Cross;
		}
		// The pause, Select's picture of a map and the menu's shade leave the party in the player's hands, and open no menu.
		if (Frame == EFieldFrame::Tick)
		{
			// What people say to themselves, and the name of a door, change nothing for the player.
			const FTalkMoment Moment = FTalkMoment::Of(Context);
			bInHand = Moment.bFree && !Moment.bAddressed && !Context.bMenuLocked;
			HeldTicks = bInHand ? 0 : HeldTicks + 1;
			if (const std::optional<FAreaMap::FOpenDoor> Open = Map.OpenDoor(Context))
			{
				Door = FDoorHere{std::string(Open->Label), Open->Kind == EFieldMark::WorldMap};
			}
		}
		bFree = bInHand && Frame == EFieldFrame::Tick;
		bBriefly = !bInHand && HeldTicks < SceneTicks && Frame == EFieldFrame::Tick;
	}

	void FFieldPage::FollowPlace(const FGameSession& Session, int32 MapNumber)
	{
		if (FPlaceNames::IsShared(MapNumber) && !Place.empty())
		{
			return;
		}
		const std::string_view Name = Names.OfFieldMap(Session, MapNumber);
		const FChapter* const Chapter = Session.Chapters().Find(Session.Game().SavedEventVariable(0));
		Place = !Name.empty() ? std::string(Name) : Chapter != nullptr ? FChapterCardDrawing::Text(*Chapter) : std::string();
	}

	void FFieldPage::Open(FGameRun&)
	{
		bViewSet = false;
		PulledSeconds = 0.0;
		MapLight = bSettled ? 1.0 : 0.0;
		Gone.clear();
		GoneLight = 0.0;
		ShownPlace = Place;
		PlaceLight = 1.0;
	}

	void FFieldPage::Take(const FPanelGesture& Gesture, FGameRun& Game, FPanelHands& Hands)
	{
		if (Gesture.Zone == MapZone)
		{
			if (Gesture.Kind == FPanelGesture::EKind::Tapped)
			{
				bWhole = !bWhole;
				bDoorAtTop.reset();
				PulledSeconds = 0.0;
				Hands.Sound(Game, EPanelSound::Cursor);
			}
			else if (Gesture.Kind == FPanelGesture::EKind::Pulled)
			{
				const float Angle = View.Turn / 4096.0f * 6.2831853f;
				const float ByX = Gesture.ByX * View.UnitsPerPixel;
				const float ByY = Gesture.ByY * View.UnitsPerPixel;
				if (PulledSeconds <= 0.0)
				{
					const FAreaMap::FLeader Leader = Map.Leader(1.0f);
					PulledX = View.X - Leader.X;
					PulledZ = View.Z - Leader.Z;
				}
				PulledX -= ByX * std::cos(Angle) + ByY * std::sin(Angle);
				PulledZ -= ByX * std::sin(Angle) - ByY * std::cos(Angle);
				PulledSeconds = PulledFor;
			}
			return;
		}
		if (Gesture.Zone == DoorZone)
		{
			if (Gesture.Kind == FPanelGesture::EKind::Tapped && Door && !Game.HoldsGame())
			{
				Hands.PressLong(Confirm);
			}
			return;
		}
		if (PanelParts::OpenMenu(Gesture, MemberZone, CommandZone, Game, Hands))
		{
			return;
		}
		if (Gesture.Zone == CompassZone && Gesture.Kind == FPanelGesture::EKind::Tapped)
		{
			bTurns = !bTurns;
			Hands.Sound(Game, EPanelSound::Cursor);
		}
	}

	void FFieldPage::Update(FGameRun& Game, FPanelHands&, const FPanelTouch& Touch, double DeltaSeconds)
	{
		Light = Towards(Light, HeldTicks < SceneTicks ? 1.0 : SceneLight, DeltaSeconds / LightSeconds);
		PlaceLight = std::clamp(PlaceLight + (ShownPlace == Place ? DeltaSeconds : -DeltaSeconds) / PlaceSeconds, 0.0, 1.0);
		if (PlaceLight <= 0.0)
		{
			ShownPlace = Place;
		}
		GoneLight = Towards(GoneLight, 0.0, DeltaSeconds / MapSeconds);
		MapLight = Map.IsThere() && GoneLight <= 0.0 ? Towards(MapLight, bSettled ? 1.0 : 0.0, DeltaSeconds / MapSeconds) : 0.0;
		if (!Map.IsThere())
		{
			return;
		}
		PulledSeconds = Touch.IsHeld(MapZone) ? PulledSeconds : std::max(PulledSeconds - DeltaSeconds, 0.0);
		const FAreaMapView Wanted = WantedView(Game.FrameAlpha());
		Goal = Wanted;
		const FLayout Parts = Layout();
		const FPanelRect Compass = About(Parts.Compass, CompassReach);
		const std::vector<FAreaMap::FSeenMark> Marks = Map.SeenMarks(Parts.Map, bViewSet ? View : Goal);
		const bool bOver = Overlap(Compass, Map.SeenLeader(Parts.Map, bViewSet ? View : Goal, Game.FrameAlpha()))
			|| std::ranges::any_of(Marks, [&](const FAreaMap::FSeenMark& Mark) { return Overlap(Compass, About(Mark.At, Mark.Reach)); });
		const double WantedCompass = bOver ? CompassLeft : 1.0;
		CompassLight = bViewSet ? Towards(CompassLight, WantedCompass, DeltaSeconds / CompassSeconds) : WantedCompass;
		if (IsViewLoose())
		{
			View = Wanted;
			bViewSet = true;
			return;
		}
		const float Share = static_cast<float>(1.0 - std::exp(-DeltaSeconds / ViewSeconds));
		View.X += (Wanted.X - View.X) * Share;
		View.Z += (Wanted.Z - View.Z) * Share;
		View.UnitsPerPixel += (Wanted.UnitsPerPixel - View.UnitsPerPixel) * Share;
		// The field's own turn is already smooth: only the change between turning and standing is eased.
		const float Way = std::remainder(Wanted.Turn - View.Turn, 4096.0f);
		View.Turn = std::abs(Way) < 200.0f && bTurns ? Wanted.Turn : View.Turn + Way * Share;
	}

	FAreaMapView FFieldPage::WantedView(float Alpha)
	{
		const FPanelRect Area = Layout().Map;
		const FAreaMap::FLeader Leader = Map.Leader(Alpha);
		const float Turn = bTurns ? Map.Turn(Alpha) : 0.0f;
		FAreaMapView Wanted = Map.WholeView(Area.Inset(10.0f), Turn);
		Wanted.UnitsPerPixel = std::max(Wanted.UnitsPerPixel, LeastScale);
		if (!bWhole && Wanted.UnitsPerPixel > NearScale)
		{
			Wanted = {NearScale, Leader.X, Leader.Z, Turn};
		}
		const bool bPulled = PulledSeconds > 0.0;
		if (bPulled)
		{
			Wanted.X = Leader.X + PulledX;
			Wanted.Z = Leader.Z + PulledZ;
		}
		Wanted = Map.Within(Area.Inset(6.0f), Wanted);
		if (bPulled)
		{
			// Else a pull back from the map's edge would first have to make up for all that went past it.
			PulledX = Wanted.X - Leader.X;
			PulledZ = Wanted.Z - Leader.Z;
		}
		return Wanted;
	}

	std::string_view FFieldPage::WordsFor(const FGameSession& Session, const FAreaMap::FSeenMark& Seen) const
	{
		const FFieldMark& Mark = Seen.Mark;
		if (!Mark.bOpen)
		{
			return {};
		}
		if (Seen.Label.empty() && Mark.Kind == EFieldMark::WorldMap)
		{
			return OptionsText::SecondScreen::WorldMap;
		}
		const std::string_view Name = !Seen.Label.empty() ? Seen.Label : Mark.Kind == EFieldMark::Exit ? Names.OfFieldMap(Session, Mark.Map) : std::string_view();
		return Name != Place ? Name : std::string_view();
	}

	FPanelLabelPlan FFieldPage::PlanWords(const FGameSession& Session, FPanelCanvas& Canvas, const FAreaMapView& Of, const FPanelRect& Button, float Alpha) const
	{
		const FLayout Parts = Layout();
		FPanelLabelPlan Plan;
		Plan.Taken = {About(Parts.Compass, CompassReach), Map.SeenLeader(Parts.Map, Of, Alpha)};
		if (Button.Width > 0.0f)
		{
			Plan.Taken.push_back(Button.Inset(-3.0f));
		}
		for (const FAreaMap::FSeenMark& Seen : Map.SeenMarks(Parts.Map, Of))
		{
			const std::string_view Words = WordsFor(Session, Seen);
			const bool bSaid = std::ranges::any_of(Plan.Labels, [&](const FPanelLabel& Other)
			{
				return Other.Words == Words && std::hypot(Other.Mark.X - Seen.At.X, Other.Mark.Y - Seen.At.Y) <= WordsShared;
			});
			if (!Words.empty() && !bSaid)
			{
				Plan.Labels.push_back({Seen.Key, Seen.At, Seen.Reach, Seen.Outward, Words, Canvas.TextWidth(Words, FPanelLabels::Scale)});
			}
			else
			{
				Plan.Taken.push_back(About(Seen.At, Seen.Reach));
			}
		}
		for (const FPanelPoint& Person : Map.SeenPeople(Parts.Map, Of))
		{
			Plan.Avoided.push_back(About(Person, FAreaMap::PersonReach));
		}
		return Plan;
	}

	void FFieldPage::DrawWords(const FGameSession& Session, FPanelCanvas& Canvas, const FPanelRect& Button, float Alpha)
	{
		const FPanelRect Frame = Layout().Map.Inset(WordsMargin);
		// As the view widens or closes in the words are set for where that ends, or they would go from side to side on the way.
		const FPanelLabelPlan Now = PlanWords(Session, Canvas, View, Button, Alpha);
		const bool bZooms = std::abs(Goal.UnitsPerPixel / View.UnitsPerPixel - 1.0f) > SettledScale;
		Labels.Set(Frame, bZooms ? PlanWords(Session, Canvas, Goal, Button, Alpha) : Now, Canvas.Seconds(), bLabelledWhole != bWhole);
		bLabelledWhole = bWhole;
		Labels.Draw(Canvas, Frame, Now.Labels);
	}

	void FFieldPage::DrawMap(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch)
	{
		const FLayout Parts = Layout();
		const std::size_t Before = Canvas.Drawn();
		if (GoneLight > 0.0)
		{
			Canvas.Repeat(Gone);
			Canvas.Dim(static_cast<float>(GoneLight), Before);
			return;
		}
		Canvas.Gradient(Parts.Map, {24, 25, 33}, {15, 16, 22});
		Map.Draw(Canvas, Parts.Map, View, Game.FrameAlpha());
		const PanelParts::FDoor Way = Door ? PanelParts::FDoor{.Name = Door->Name, .Word = Door->bLeaves ? OptionsText::SecondScreen::Leave : OptionsText::SecondScreen::Enter, .Button = Confirm}
			: PanelParts::FDoor{};
		// The message log and the like take the buttons for themselves.
		const bool bDoor = Door && !Game.HoldsGame();
		const FPanelRect Leader = Map.SeenLeader(Parts.Map, View, Game.FrameAlpha());
		const FPanelRect DoorAt = bDoor ? PanelParts::DoorRect(Canvas, Parts.Map, Way, {Leader.MiddleX(), Leader.MiddleY()}, bDoorAtTop) : FPanelRect();
		if (!bDoor)
		{
			bDoorAtTop.reset();
		}
		DrawWords(*Game.Session(), Canvas, DoorAt, Game.FrameAlpha());
		PanelParts::Compass(Canvas, Parts.Compass, CompassRadius, View.Turn, static_cast<float>(CompassLight));
		Gone.clear();
		if (!bSettled)
		{
			// Another map may take its place before it is dark.
			const std::span<const FDrawPrimitive> Drawing = Canvas.Since(Before);
			Gone.assign(Drawing.begin(), Drawing.end());
		}
		if (MapLight < 1.0)
		{
			Canvas.Dim(static_cast<float>(MapLight), Before);
		}
		Touch.Zone(MapZone, Parts.Map, EPanelZone::Pulled);
		Touch.Zone(CompassZone, {Parts.Compass.X - 19.0f, Parts.Compass.Y - 19.0f, 38.0f, 38.0f});
		if (bDoor)
		{
			PanelParts::DrawDoor(Canvas, DoorAt, Way, Touch.IsHeld(DoorZone));
			Touch.Zone(DoorZone, DoorAt.Inset(-4.0f));
		}
	}

	void FFieldPage::Draw(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch)
	{
		const FGameSession* const Session = Game.Session();
		if (Session == nullptr)
		{
			return;
		}
		const FLayout Parts = Layout();
		if (GoneLight > 0.0 || (Map.IsThere() && bViewSet))
		{
			DrawMap(Game, Canvas, Touch);
			Canvas.Fill({Parts.Map.X, Parts.Map.Y, Parts.Map.Width, 1.0f}, MapEdge);
			Canvas.Fill({Parts.Map.X, Parts.Map.Bottom() - 1.0f, Parts.Map.Width, 1.0f}, MapEdge);
		}
		const uint8 Ink = static_cast<uint8>(PlaceLight * PanelInk::Plain.R);
		PanelParts::TopLine(Canvas, Parts.Top, *Session, ShownPlace, PlayTime, {Ink, Ink, Ink});
		const std::array<FMemberFigures, 3> Members = PartyFiguresOf(*Session);
		const bool bOpens = bFree && !Game.HoldsGame();
		PanelParts::Party(Canvas, Touch, Parts.Party, Members, MemberZone, bOpens);
		PanelParts::Commands(Canvas, Touch, Parts.Commands, Members, CommandZone, bOpens, bOpens || (bBriefly && !Game.HoldsGame()));
		if (Light < 1.0)
		{
			Canvas.Dim(static_cast<float>(Light));
		}
	}
}
