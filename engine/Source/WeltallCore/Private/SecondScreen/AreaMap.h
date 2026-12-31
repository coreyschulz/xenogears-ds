#pragma once

#include "Foundation/Types.h"
#include "SecondScreen/FieldMarks.h"
#include "SecondScreen/PanelCanvas.h"

#include <array>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Weltall
{
	class FFieldProgram;
	class FFieldRuntime;
	struct FEventContext;
	struct FFieldZone;

	/** How a map is looked at: the world's units a pixel shows, the point in the middle, and the view's turn (4096 a turn, FFieldCamera's yaw). */
	struct FAreaMapView
	{
		float UnitsPerPixel = 8.0f;
		float X = 0.0f;
		float Z = 0.0f;
		float Turn = 0.0f;
	};

	/**
	 * The field's map from above, made of what the party can walk on (FFieldWalkmesh): the floors it has reached or can see
	 * into, the higher the lighter, with their walls, the gates shut now, and the marks of what its scripts do there
	 * (FindFieldMarks). Followed after each of the field's ticks and drawn turned as the field's view is. What the player
	 * has seen of a map is known again when the party comes back to it.
	 */
	class FAreaMap
	{
	public:
		/** Forgets the map, and what was seen of every other. */
		void Forget();

		/** Follows the field after a tick; Runs counts the programs the kernel started (FGameLoop::ProgramRuns), whose maps are never the same. */
		void Follow(const FFieldProgram& Field, int32 Runs);

		/** Whether there is a map worth showing: one with next to no floor may be a scene's stage, and is shown once the player walks it. */
		bool IsThere() const { return bThere; }

		/** The leader, Alpha of the way from the tick before to the last. */
		struct FLeader
		{
			float X = 0.0f;
			float Z = 0.0f;
			/** 4096 a turn. */
			float Facing = 0.0f;
		};
		FLeader Leader(float Alpha) const;
		/** The view's turn, between ticks as well. */
		float Turn(float Alpha) const;

		/** A view of all that is shown of the map in Area, turned so; its scale is the least that shows it. */
		FAreaMapView WholeView(const FPanelRect& Area, float Turn) const;
		/** A view brought back within the map where it looks past its edges. */
		FAreaMapView Within(const FPanelRect& Area, FAreaMapView View) const;

		void Draw(FPanelCanvas& Canvas, const FPanelRect& Area, const FAreaMapView& View, float Alpha) const;

		/** A mark as Draw shows it in a view. */
		struct FSeenMark
		{
			/** Tells it from the map's others for as long as the map is there. */
			int32 Key = 0;
			FFieldMark Mark;
			/** Its middle, how far it reaches from there to each side, and the way to it from the middle of what is shown of the map. */
			FPanelPoint At;
			float Reach = 0.0f;
			FPanelPoint Outward;
			/** 1 on the leader's own floor; one on another lies in the dark with that. */
			float Light = 1.0f;
			/** What the game itself writes there as the party comes to it (FFieldMark::Label); empty where it writes nothing. */
			std::string_view Label;
		};
		std::vector<FSeenMark> SeenMarks(const FPanelRect& Area, const FAreaMapView& View) const;

		/** A way out that the player's button takes now: the party stands at it, and its name is written on the first screen. */
		struct FOpenDoor
		{
			std::string_view Label;
			EFieldMark Kind = EFieldMark::Exit;
		};
		std::optional<FOpenDoor> OpenDoor(const FEventContext& Context) const;
		/** The dots of the people, as Draw shows them, and how far each reaches. */
		std::vector<FPanelPoint> SeenPeople(const FPanelRect& Area, const FAreaMapView& View) const;
		static constexpr float PersonReach = 2.25f;
		/** The leader's arrow as Draw shows it: what lies within its corners. */
		FPanelRect SeenLeader(const FPanelRect& Area, const FAreaMapView& View, float Alpha) const;

		/** What it shows: another map for each time one is loaded, and of a map with rooms far apart the one the leader is in. */
		struct FSubject
		{
			int32 Run = 0;
			int32 Load = 0;
			int32 Room = 0;

			bool operator==(const FSubject&) const = default;
		};
		std::optional<FSubject> Which() const;

		/** Where a point of the map is drawn. */
		static FPanelPoint Place(const FPanelRect& Area, const FAreaMapView& View, float X, float Z);

	private:
		/** A corner of a floor, seen from above, and its height (up positive). */
		struct FCorner
		{
			float X = 0.0f;
			float Z = 0.0f;
			float Height = 0.0f;
		};

		/** From where to where something on the map goes, seen from above. */
		struct FBounds
		{
			float Left = 0.0f;
			float Right = 0.0f;
			float Near = 0.0f;
			float Far = 0.0f;

			/** Whether any of it can be as near to a point as Away: no for most of a map, without looking closer (NearestOf). */
			bool Reaches(float X, float Z, float Away) const { return X >= Left - Away && X <= Right + Away && Z >= Near - Away && Z <= Far + Away; }
		};

		struct FTriangle
		{
			std::array<uint32, 3> Corners{};
			FBounds Bounds;
			/** The connected floor it belongs to, by its number. */
			uint16 Floor = 0;
			uint8 Attribute = 0;
			bool bOpen = true;
		};

		/** Where the way ends: at a wall, or before floor nobody may walk now. */
		struct FEdge
		{
			std::array<uint32, 2> Corners{};
			uint16 Floor = 0;
		};

		/** Floors that hang together, walls and gates aside. */
		struct FFloor
		{
			int32 Layer = 0;
			float Left = 0.0f;
			float Right = 0.0f;
			float Near = 0.0f;
			float Far = 0.0f;
			/** Floors near each other have the same: rooms far apart on one map are shown one at a time. */
			int32 Room = 0;
			/** The party may walk some of it: not so the bit of floor under who sits at a table. */
			bool bWalkable = false;
			/** The party has been on it, or a way out leads from it. */
			bool bShown = false;
		};

		struct FPlacedMark
		{
			FFieldMark Mark;
			std::string Label{};
			float X = 0.0f;
			float Z = 0.0f;
			/** The floor it stands by, while it is shown. */
			uint16 Floor = 0;
			bool bShown = false;
		};

		/** The point of a triangle nearest to another seen from above: how far it is, 0 within the triangle, and how high. */
		struct FNearPoint
		{
			float Away = 0.0f;
			float Height = 0.0f;
			float X = 0.0f;
			float Z = 0.0f;
		};

		/** From where to where something reaches in height, up positive, and how tall whoever comes up to it is. */
		struct FBody
		{
			float Foot = 0.0f;
			float Head = 0.0f;
			float Visitor = 0.0f;
		};

		struct FPerson
		{
			float X = 0.0f;
			float Z = 0.0f;
		};

		struct FMoment
		{
			FLeader Leader;
			float Turn = 0.0f;
		};

		/** What the player has seen of a map: of its floors which, by their numbers, the actors of the finds, and whether they walked it. */
		struct FKnown
		{
			std::vector<bool> Floors;
			std::vector<int32> Finds;
			bool bWalked = false;
		};

		/** The leader's arrow, Grown pixels larger: its nose, one end of its tail, the notch between them and the other end. */
		std::array<FPanelPoint, 4> Arrow(const FPanelRect& Area, const FAreaMapView& View, float Alpha, float Grown) const;

		/** Another map, or the same one loaded anew, in place of this one. */
		void Renew(const FFieldRuntime& Runtime, const std::pair<int32, int32>& Key);
		void Build(const FFieldRuntime& Runtime);
		void BuildEdges(const FFieldRuntime& Runtime);
		void FollowGates(const FFieldRuntime& Runtime);
		/** Gives each floor its room. */
		void FindRooms();
		/** Whether a floor is drawn: shown, and in the leader's room. */
		bool IsSeen(const FFloor& Floor) const { return Floor.bShown && Floor.Room == Floors[LeaderFloor].Room; }
		/** Whether a piece of one is: nobody walks the rest of it now. */
		bool IsDrawn(const FTriangle& Triangle) const { return Triangle.bOpen && IsSeen(Floors[Triangle.Floor]); }
		/** How much light a floor and what stands on it lie in: every floor but the leader's in less, so that a bridge over it or a room below it is told from it. */
		float LightOf(uint16 Floor) const { return Floor == LeaderFloor ? 1.0f : Floors[Floor].Layer == LeaderLayer ? 0.8f : 0.55f; }
		void FindMarks(const FEventContext& Context);
		/** Where the floor runs on into a stretch of the map, or the stretch's own middle where it is closed all round; none where no floor reaches it. */
		std::optional<std::pair<float, float>> MiddleOf(const FFieldStretch& Stretch) const;
		void PlaceMarks(const FEventContext& Context);
		/** Where the floor that runs into an area of the scripts comes nearest to a point of it; none where none does. */
		std::optional<FNearPoint> FloorInto(const FFieldZone& Zone, float X, float Z) const;
		void PlacePeople(const FEventContext& Context);
		/** Whether an actor is a mark that is nobody: a find, a door, a place to save. */
		bool IsThing(int32 Actor) const;
		void ShowFloor(uint16 Floor);
		/** The triangle of a layer under a point; none where nothing is. */
		std::optional<std::size_t> TriangleAt(float X, float Z, int32 Layer) const;
		/**
		 * The floor that something stands by, of those open to the party: within a door's reach of it and, if it has a body, one
		 * from which that is reached, as the game tells whom the leader may talk to (FieldTriggers.cpp). Of those the nearest one
		 * where there is a body, or else the nearest of the shown ones if there are any.
		 */
		std::optional<uint16> FloorBy(float X, float Z, const std::optional<FBody>& Body) const;
		FNearPoint NearestOf(const FTriangle& Triangle, float X, float Z) const { return NearestOf(std::array{Corners[Triangle.Corners[0]], Corners[Triangle.Corners[1]], Corners[Triangle.Corners[2]]}, X, Z); }
		static FNearPoint NearestOf(const std::array<FCorner, 3>& Triangle, float X, float Z);
		/** How far a point is from an area of the scripts, seen from above: 0 within it. */
		static float AwayFrom(const FFieldZone& Zone, float X, float Z);
		/** Twice the size of the triangle between three corners seen from above, less than 0 where they go round the other way. */
		static float Turning(const FCorner& A, const FCorner& B, const FCorner& C) { return (B.X - A.X) * (C.Z - A.Z) - (C.X - A.X) * (B.Z - A.Z); }
		void Measure();
		/** Where what is drawn of the map lies, its marks included, turned so about the world's middle with a unit to a pixel. */
		FPanelRect Extent(float Turn) const;
		/** The view with that in its middle which such a turned map has at At. */
		static FAreaMapView LookingAt(FPanelPoint At, float Turn);

		std::optional<std::pair<int32, int32>> Built;
		/** The map's number, and what is known of the maps left, by theirs. */
		int32 MapNumber = -1;
		std::map<int32, FKnown> Known;
		bool bThere = false;
		std::vector<FCorner> Corners;
		std::vector<FTriangle> Triangles;
		std::vector<FEdge> Edges;
		std::vector<FFloor> Floors;
		/** Triangles in the order they are drawn in: the lower ones first. */
		std::vector<uint32> Order;
		/** The walkmesh's attribute words the gates were last told by. */
		std::vector<uint32> Attributes;
		uint32 LeaderClasses = 0;
		/** The marks as the scripts give them, and those of them that have a place on the map. */
		FFieldMarks Found;
		std::vector<FPlacedMark> Marks;
		/** The actors of the finds the leader has come near, so that the player has seen them. */
		std::vector<int32> Met;
		/** The player has had the party in hand here. */
		bool bWalked = false;
		std::vector<FPerson> People;
		int32 LeaderLayer = 0;
		uint16 LeaderFloor = 0;
		/** What is drawn of the map: its size, the corners it has no other beyond, whichever way it is turned, and the heights its shades lie between; stale while other pieces are than were measured. */
		bool bStale = false;
		float ShownArea = 0.0f;
		std::vector<FCorner> Outline;
		float Lowest = 0.0f;
		float Highest = 0.0f;
		std::array<FMoment, 2> Moments{};
	};
}
