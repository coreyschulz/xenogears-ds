#include "SecondScreen/AreaMap.h"

#include "Field/EventActorState.h"
#include "Field/EventContext.h"
#include "Field/FieldMap.h"
#include "Field/FieldRuntime.h"
#include "Field/FieldWalkmesh.h"
#include "Game/FieldProgram.h"
#include "SecondScreen/PlaceNames.h"
#include "Text/MesCharacters.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <numbers>
#include <numeric>

namespace Weltall
{
	namespace
	{
		constexpr float FullTurn = 4096.0f;

		/** A map whose floors measure less may be a stage for a scene. */
		constexpr float LeastArea = 30000.0f;

		/** Floors farther apart than that are other rooms, which the party is put into as through a door. */
		constexpr float RoomsApart = 500.0f;

		/** How far from the floor a way out may be: a door stands in its wall, an area lies past the edge the party walks to. */
		constexpr float DoorReach = 160.0f;

		/** How far above or below the party something is on another storey. */
		constexpr float Storey = 200.0f;

		/** How near the leader comes to a find for the player to have seen it, in the world's units. */
		constexpr float FindReach = 420.0f;

		/** Marks of one place, such as an exit whose areas lie side by side, are one within this distance. */
		constexpr float SameMark = 260.0f;

		/** So are those of areas that lie one upon the other: the middle of one is within the other, or no further out than this. */
		constexpr float SameArea = 100.0f;

		/** The land's shades from the lowest floor to the highest: the world's small map's greys, colder. */
		constexpr std::array<float, 3> LowShade{58.0f, 64.0f, 84.0f};
		constexpr std::array<float, 3> HighShade{132.0f, 142.0f, 168.0f};
		constexpr FDrawColor WallColour{214, 222, 240};
		constexpr FDrawColor FarWallColour{98, 104, 122};

		constexpr float WallWidth = 0.75f;

		/** From a mark's middle to its corners. */
		float ReachOf(EFieldMark Kind)
		{
			switch (Kind)
			{
			case EFieldMark::Exit:
				return 3.75f;
			case EFieldMark::WorldMap:
				return 5.0f;
			case EFieldMark::Save:
			case EFieldMark::Shop:
			case EFieldMark::GearShop:
				return 4.5f;
			case EFieldMark::Find:
				return 2.0f;
			}
			return 0.0f;
		}
		/** The black about each, and about the leader's arrow. */
		constexpr float MarkEdge = 1.0f;
		constexpr float ArrowEdge = 1.25f;

		float Whole(int32 Fixed)
		{
			return static_cast<float>(Fixed) / 65536.0f;
		}

		float Mix(float From, float To, float Share)
		{
			return From + (To - From) * Share;
		}

		/** The angle Share of the shorter way from one to another. */
		float MixAngle(float From, float To, float Share)
		{
			const float Way = std::remainder(To - From, FullTurn);
			return From + Way * Share;
		}

		bool IsOpen(const FFieldWalkmesh& Mesh, uint8 Attribute, uint32 Classes)
		{
			const uint32 Word = Attribute < Mesh.Attributes.size() ? Mesh.Attributes[Attribute] : 0;
			return (Word & FieldFloorAttribute::Closed) == 0 && ((Word >> 5 & 7) & Classes) == 0;
		}

		FDrawColor Shade(const std::array<float, 3>& Low, const std::array<float, 3>& High, float Share, float Light)
		{
			const auto Channel = [&](std::size_t Index) { return static_cast<uint8>(std::clamp(Mix(Low[Index], High[Index], Share) * Light, 0.0f, 255.0f)); };
			return {Channel(0), Channel(1), Channel(2)};
		}
	}

	void FAreaMap::Forget()
	{
		*this = FAreaMap();
	}

	void FAreaMap::Follow(const FFieldProgram& Field, int32 Runs)
	{
		const FFieldRuntime& Runtime = Field.Runtime();
		const FEventContext& Context = Runtime.Context();
		const std::pair Key(Runs, Runtime.MapLoads());
		const bool bNew = Built != Key;
		if (bNew)
		{
			// The scripts set the map up before anyone sees it.
			if (!Context.bInitDone || Context.Walkmesh == nullptr || Context.Scripts == nullptr)
			{
				bThere = false;
				return;
			}
			Renew(Runtime, Key);
		}
		const FEventActorState* const Leader = Context.StateOf(Context.LeaderActor);
		if (Leader == nullptr)
		{
			bThere = false;
			return;
		}
		const float X = Whole(Leader->Position[0]);
		const float Z = Whole(Leader->Position[2]);
		const FMoment Now{{X, Z, static_cast<float>(Leader->Facing & 0xFFF)}, static_cast<float>((Context.Camera.ViewYaw + Context.ViewTurn) & 0xFFF)};
		const bool bJumped = std::hypot(Now.Leader.X - Moments[1].Leader.X, Now.Leader.Z - Moments[1].Leader.Z) > 400.0f;
		Moments[0] = bJumped ? Now : Moments[1];
		Moments[1] = Now;
		LeaderLayer = static_cast<int16>(Leader->Layer);
		if (Attributes != Context.Walkmesh->Attributes || LeaderClasses != (Leader->Flags0 >> 8 & 7))
		{
			LeaderClasses = Leader->Flags0 >> 8 & 7;
			FollowGates(Runtime);
		}
		if (bNew || Found.AreStale(Context.Variables))
		{
			FindMarks(Context);
		}
		if (const std::optional<std::size_t> Under = TriangleAt(X, Z, LeaderLayer))
		{
			const uint16 Floor = Triangles[*Under].Floor;
			bStale |= Floors[Floor].Room != Floors[LeaderFloor].Room;
			LeaderFloor = Floor;
			ShowFloor(Floor);
		}
		PlaceMarks(Context);
		PlacePeople(Context);
		if (bStale)
		{
			Measure();
		}
		bWalked |= Context.bFieldRunning && Context.PlayerLock == 0 && Context.bPlayerControlled;
		bThere = ShownArea >= LeastArea || (bWalked && ShownArea > 0.0f);
	}

	void FAreaMap::Renew(const FFieldRuntime& Runtime, const std::pair<int32, int32>& Key)
	{
		std::map<int32, FKnown> Kept = std::move(Known);
		if (Built)
		{
			FKnown& Left = Kept[MapNumber];
			Left = {{}, std::move(Met), bWalked};
			std::ranges::transform(Floors, std::back_inserter(Left.Floors), &FFloor::bShown);
		}
		Forget();
		Known = std::move(Kept);
		Built = Key;
		MapNumber = Runtime.Context().RunningMap;
		Build(Runtime);
		const auto Before = Known.find(MapNumber);
		if (Before == Known.end() || Before->second.Floors.size() != Floors.size())
		{
			return;
		}
		Met = Before->second.Finds;
		bWalked = Before->second.bWalked;
		for (std::size_t Floor = 0; Floor < Floors.size(); ++Floor)
		{
			if (Before->second.Floors[Floor])
			{
				ShowFloor(static_cast<uint16>(Floor));
			}
		}
	}

	void FAreaMap::Build(const FFieldRuntime& Runtime)
	{
		const FFieldWalkmesh& Mesh = *Runtime.Context().Walkmesh;
		for (std::size_t Layer = 0; Layer + 1 < Mesh.Layers.size(); ++Layer)
		{
			const FWalkmeshLayer& Source = Mesh.Layers[Layer];
			const uint32 FirstCorner = static_cast<uint32>(Corners.size());
			for (const FGteVector& Vertex : Source.Vertices)
			{
				Corners.push_back({static_cast<float>(Vertex[0]), static_cast<float>(Vertex[2]), -static_cast<float>(Vertex[1])});
			}
			const std::size_t FirstTriangle = Triangles.size();
			constexpr uint16 Unfound = 0xFFFF;
			for (const FWalkmeshTriangle& Triangle : Source.Triangles)
			{
				FTriangle& Added = Triangles.emplace_back();
				Added.Floor = Unfound;
				Added.Attribute = Triangle.Attribute;
				for (std::size_t Corner = 0; Corner < 3; ++Corner)
				{
					Added.Corners[Corner] = FirstCorner + std::min<uint32>(Triangle.Vertices[Corner], static_cast<uint32>(Source.Vertices.size()) - 1);
				}
				const auto [Left, Right] = std::minmax({Corners[Added.Corners[0]].X, Corners[Added.Corners[1]].X, Corners[Added.Corners[2]].X});
				const auto [Near, Far] = std::minmax({Corners[Added.Corners[0]].Z, Corners[Added.Corners[1]].Z, Corners[Added.Corners[2]].Z});
				Added.Bounds = {Left, Right, Near, Far};
			}
			std::vector<std::size_t> Pending;
			for (std::size_t Start = 0; Start < Source.Triangles.size(); ++Start)
			{
				if (Triangles[FirstTriangle + Start].Floor != Unfound)
				{
					continue;
				}
				const uint16 Number = static_cast<uint16>(Floors.size());
				FFloor& Floor = Floors.emplace_back();
				Floor.Layer = static_cast<int32>(Layer);
				bool bFirst = true;
				Pending.assign(1, Start);
				Triangles[FirstTriangle + Start].Floor = Number;
				while (!Pending.empty())
				{
					const std::size_t At = Pending.back();
					Pending.pop_back();
					const FTriangle& Triangle = Triangles[FirstTriangle + At];
					const FCorner& A = Corners[Triangle.Corners[0]];
					const FCorner& B = Corners[Triangle.Corners[1]];
					const FCorner& C = Corners[Triangle.Corners[2]];
					for (const FCorner& Corner : {A, B, C})
					{
						Floor.Left = bFirst ? Corner.X : std::min(Floor.Left, Corner.X);
						Floor.Right = bFirst ? Corner.X : std::max(Floor.Right, Corner.X);
						Floor.Near = bFirst ? Corner.Z : std::min(Floor.Near, Corner.Z);
						Floor.Far = bFirst ? Corner.Z : std::max(Floor.Far, Corner.Z);
						bFirst = false;
					}
					for (const int16 Neighbour : Source.Triangles[At].Neighbours)
					{
						if (Neighbour >= 0 && static_cast<std::size_t>(Neighbour) < Source.Triangles.size() && Triangles[FirstTriangle + static_cast<std::size_t>(Neighbour)].Floor == Unfound)
						{
							Triangles[FirstTriangle + static_cast<std::size_t>(Neighbour)].Floor = Number;
							Pending.push_back(static_cast<std::size_t>(Neighbour));
						}
					}
				}
			}
		}
		Order.resize(Triangles.size());
		std::iota(Order.begin(), Order.end(), 0u);
		const auto HeightOf = [&](uint32 Index)
		{
			const std::array<uint32, 3>& Of = Triangles[Index].Corners;
			return Corners[Of[0]].Height + Corners[Of[1]].Height + Corners[Of[2]].Height;
		};
		std::ranges::stable_sort(Order, [&](uint32 A, uint32 B)
		{
			const int32 LayerA = Floors[Triangles[A].Floor].Layer;
			const int32 LayerB = Floors[Triangles[B].Floor].Layer;
			return LayerA != LayerB ? LayerA < LayerB : HeightOf(A) < HeightOf(B);
		});
	}

	std::optional<std::pair<float, float>> FAreaMap::MiddleOf(const FFieldStretch& Stretch) const
	{
		constexpr int32 Open = FFieldStretch::Open;
		if (Stretch.Left > -Open && Stretch.Right < Open && Stretch.Near > -Open && Stretch.Far < Open)
		{
			return std::pair(static_cast<float>(Stretch.Left + Stretch.Right) * 0.5f, static_cast<float>(Stretch.Near + Stretch.Far) * 0.5f);
		}
		float X = 0.0f;
		float Z = 0.0f;
		float Width = 0.0f;
		for (const FTriangle& Triangle : Triangles)
		{
			// Each of the stretch's lines cuts a floor's triangle along a piece whose ends lie on two of its edges.
			const auto Cut = [&](float FCorner::* Across, float FCorner::* Along, int32 Line, int32 From, int32 To)
			{
				std::array<float, 2> Ends{};
				std::size_t Count = 0;
				for (std::size_t Edge = 0; Edge < 3 && Count < 2; ++Edge)
				{
					const FCorner& A = Corners[Triangle.Corners[Edge]];
					const FCorner& B = Corners[Triangle.Corners[(Edge + 1) % 3]];
					const float At = static_cast<float>(Line);
					if ((A.*Across < At) != (B.*Across < At))
					{
						Ends[Count++] = Mix(A.*Along, B.*Along, (At - A.*Across) / (B.*Across - A.*Across));
					}
				}
				const float Middle = (Ends[0] + Ends[1]) * 0.5f;
				const bool bOn = Count == 2 && Middle > static_cast<float>(From) && Middle < static_cast<float>(To);
				return std::pair(Middle, bOn ? std::abs(Ends[1] - Ends[0]) : 0.0f);
			};
			if (!Triangle.bOpen)
			{
				continue;
			}
			for (const int32 Line : {Stretch.Left, Stretch.Right})
			{
				const auto [Middle, Length] = Cut(&FCorner::X, &FCorner::Z, Line, Stretch.Near, Stretch.Far);
				X += static_cast<float>(Line) * Length;
				Z += Middle * Length;
				Width += Length;
			}
			for (const int32 Line : {Stretch.Near, Stretch.Far})
			{
				const auto [Middle, Length] = Cut(&FCorner::Z, &FCorner::X, Line, Stretch.Left, Stretch.Right);
				X += Middle * Length;
				Z += static_cast<float>(Line) * Length;
				Width += Length;
			}
		}
		return Width > 0.0f ? std::optional(std::pair(X / Width, Z / Width)) : std::nullopt;
	}

	void FAreaMap::FindMarks(const FEventContext& Context)
	{
		Marks.clear();
		Found = FindFieldMarks(*Context.Scripts, &Context.Variables);
		for (const FFieldMark& Mark : Found.Marks)
		{
			// An actor that has the map begin anew is a bed to sleep in, not a door.
			if (Mark.Actor != FFieldMark::None && Mark.Map == Context.RunningMap)
			{
				continue;
			}
			FPlacedMark Placed{.Mark = Mark};
			if (Mark.Label != FFieldMark::None && Context.Messages.Text.Font != nullptr)
			{
				Placed.Label = PlaceWords(Context.Messages.Table.String(Mark.Label), FMesCharacters::Of(Context.Messages.Text.Font->Encoding()));
			}
			if (Mark.Actor == FFieldMark::None && Mark.Zone == FFieldMark::None)
			{
				// Where the leader's own place is asked for a scene waits as often as a way out.
				const std::optional<std::pair<float, float>> Middle = Mark.bOpen ? MiddleOf(Mark.Stretch) : std::nullopt;
				if (!Middle)
				{
					continue;
				}
				Placed.X = Middle->first;
				Placed.Z = Middle->second;
			}
			Marks.push_back(Placed);
		}
	}

	void FAreaMap::FollowGates(const FFieldRuntime& Runtime)
	{
		const FFieldWalkmesh& Mesh = *Runtime.Context().Walkmesh;
		Attributes = Mesh.Attributes;
		for (FTriangle& Triangle : Triangles)
		{
			Triangle.bOpen = IsOpen(Mesh, Triangle.Attribute, LeaderClasses);
		}
		FindRooms();
		BuildEdges(Runtime);
	}

	void FAreaMap::FindRooms()
	{
		constexpr int32 Unfound = -1;
		for (FFloor& Floor : Floors)
		{
			Floor.Room = Unfound;
			Floor.bWalkable = false;
		}
		for (const FTriangle& Triangle : Triangles)
		{
			Floors[Triangle.Floor].bWalkable |= Triangle.bOpen;
		}
		const auto Gap = [](float Low, float High, float OtherLow, float OtherHigh) { return std::max({Low - OtherHigh, OtherLow - High, 0.0f}); };
		int32 Room = 0;
		std::vector<std::size_t> Pending;
		for (std::size_t Start = 0; Start < Floors.size(); ++Start)
		{
			if (Floors[Start].Room != Unfound)
			{
				continue;
			}
			Floors[Start].Room = Room;
			// Floor nobody walks joins no two rooms.
			Pending.assign(Floors[Start].bWalkable ? 1 : 0, Start);
			while (!Pending.empty())
			{
				const FFloor From = Floors[Pending.back()];
				Pending.pop_back();
				for (std::size_t Other = 0; Other < Floors.size(); ++Other)
				{
					FFloor& To = Floors[Other];
					if (To.Room == Unfound && To.bWalkable
						&& std::hypot(Gap(From.Left, From.Right, To.Left, To.Right), Gap(From.Near, From.Far, To.Near, To.Far)) <= RoomsApart)
					{
						To.Room = Room;
						Pending.push_back(Other);
					}
				}
			}
			++Room;
		}
		bStale = true;
	}

	void FAreaMap::BuildEdges(const FFieldRuntime& Runtime)
	{
		const FFieldWalkmesh& Mesh = *Runtime.Context().Walkmesh;
		Edges.clear();
		std::size_t First = 0;
		for (std::size_t Layer = 0; Layer + 1 < Mesh.Layers.size(); ++Layer)
		{
			const std::vector<FWalkmeshTriangle>& Source = Mesh.Layers[Layer].Triangles;
			for (std::size_t Index = 0; Index < Source.size(); ++Index)
			{
				const FTriangle& Triangle = Triangles[First + Index];
				if (!Triangle.bOpen)
				{
					continue;
				}
				for (std::size_t Edge = 0; Edge < 3; ++Edge)
				{
					const int16 Neighbour = Source[Index].Neighbours[Edge];
					const bool bWall = Neighbour < 0 || static_cast<std::size_t>(Neighbour) >= Source.size();
					// Floor nobody ever walks (the ground under a house) bounds the way as a wall does.
					if (bWall || !Triangles[First + static_cast<std::size_t>(Neighbour)].bOpen)
					{
						Edges.push_back({{Triangle.Corners[Edge], Triangle.Corners[(Edge + 1) % 3]}, Triangle.Floor});
					}
				}
			}
			First += Source.size();
		}
	}

	std::optional<std::size_t> FAreaMap::TriangleAt(float X, float Z, int32 Layer) const
	{
		for (std::size_t Index = 0; Index < Triangles.size(); ++Index)
		{
			const FTriangle& Triangle = Triangles[Index];
			if (Triangle.Bounds.Reaches(X, Z, 0.0f) && Floors[Triangle.Floor].Layer == Layer && NearestOf(Triangle, X, Z).Away <= 0.0f)
			{
				return Index;
			}
		}
		return std::nullopt;
	}

	std::optional<uint16> FAreaMap::FloorBy(float X, float Z, const std::optional<FBody>& Body) const
	{
		struct FNearest
		{
			std::optional<uint16> Floor;
			float Away = DoorReach;
		};
		FNearest Shown;
		FNearest Other;
		for (const FTriangle& Triangle : Triangles)
		{
			FNearest& Nearest = Floors[Triangle.Floor].bShown ? Shown : Other;
			if (!Triangle.bOpen || !Triangle.Bounds.Reaches(X, Z, Nearest.Away))
			{
				continue;
			}
			// Whoever comes up to a body stands before it: how high the floor runs elsewhere, as a roof's does, says nothing.
			const FNearPoint Point = NearestOf(Triangle, X, Z);
			if (Point.Away < Nearest.Away && (!Body || (Point.Height <= Body->Head && Point.Height + Body->Visitor >= Body->Foot)))
			{
				Nearest = {Triangle.Floor, Point.Away};
			}
		}
		const bool bOther = !Shown.Floor || (Body && Other.Floor && Other.Away < Shown.Away);
		return bOther ? Other.Floor : Shown.Floor;
	}

	FAreaMap::FNearPoint FAreaMap::NearestOf(const std::array<FCorner, 3>& Triangle, float X, float Z)
	{
		bool bLeft = false;
		bool bRight = false;
		/** Twice the size of the triangle between each edge and the point, and with the height of the corner across from it. */
		float Sides = 0.0f;
		float Heights = 0.0f;
		FNearPoint Nearest;
		Nearest.Away = std::numeric_limits<float>::max();
		for (std::size_t Edge = 0; Edge < 3; ++Edge)
		{
			const FCorner& From = Triangle[Edge];
			const FCorner& To = Triangle[(Edge + 1) % 3];
			const float AlongX = To.X - From.X;
			const float AlongZ = To.Z - From.Z;
			const float ByX = X - From.X;
			const float ByZ = Z - From.Z;
			const float Side = AlongX * ByZ - AlongZ * ByX;
			bLeft |= Side > 0.0f;
			bRight |= Side < 0.0f;
			Sides += Side;
			Heights += Side * Triangle[(Edge + 2) % 3].Height;
			const float Square = AlongX * AlongX + AlongZ * AlongZ;
			const float Share = Square > 0.0f ? std::clamp((ByX * AlongX + ByZ * AlongZ) / Square, 0.0f, 1.0f) : 0.0f;
			const float AwayX = ByX - AlongX * Share;
			const float AwayZ = ByZ - AlongZ * Share;
			if (const float Away = AwayX * AwayX + AwayZ * AwayZ; Away < Nearest.Away)
			{
				Nearest = {Away, Mix(From.Height, To.Height, Share), X - AwayX, Z - AwayZ};
			}
		}
		// Within it every edge has the point on the same side.
		if (bLeft != bRight)
		{
			return {0.0f, Heights / Sides, X, Z};
		}
		Nearest.Away = std::sqrt(Nearest.Away);
		return Nearest;
	}

	float FAreaMap::AwayFrom(const FFieldZone& Zone, float X, float Z)
	{
		const auto Corner = [&Zone](std::size_t Index) { return FCorner{static_cast<float>(Zone.Corners[Index][0]), static_cast<float>(Zone.Corners[Index][2])}; };
		const std::array<FCorner, 4> Edge{Corner(0), Corner(1), Corner(2), Corner(3)};
		return std::min(NearestOf(std::array{Edge[0], Edge[1], Edge[2]}, X, Z).Away, NearestOf(std::array{Edge[0], Edge[2], Edge[3]}, X, Z).Away);
	}

	void FAreaMap::ShowFloor(uint16 Floor)
	{
		bStale |= !Floors[Floor].bShown;
		Floors[Floor].bShown = true;
	}

	void FAreaMap::Measure()
	{
		bStale = false;
		ShownArea = 0.0f;
		std::vector<FCorner> Drawn;
		for (const FTriangle& Triangle : Triangles)
		{
			if (!IsDrawn(Triangle))
			{
				continue;
			}
			const FCorner& A = Corners[Triangle.Corners[0]];
			const FCorner& B = Corners[Triangle.Corners[1]];
			const FCorner& C = Corners[Triangle.Corners[2]];
			ShownArea += std::abs(Turning(A, B, C)) * 0.5f;
			Drawn.insert(Drawn.end(), {A, B, C});
		}
		const auto [Low, High] = std::ranges::minmax_element(Drawn, {}, &FCorner::Height);
		Lowest = Drawn.empty() ? 0.0f : Low->Height;
		Highest = Drawn.empty() ? 0.0f : High->Height;

		// Seen from the left to the right, the corners the outline goes over and those it goes back under.
		std::ranges::sort(Drawn, [](const FCorner& A, const FCorner& B) { return A.X != B.X ? A.X < B.X : A.Z < B.Z; });
		Outline.clear();
		for (int32 Way = 0; Way < 2; ++Way)
		{
			const std::size_t First = Outline.size();
			for (const FCorner& Corner : Drawn)
			{
				while (Outline.size() >= First + 2 && Turning(Outline[Outline.size() - 2], Outline.back(), Corner) <= 0.0f)
				{
					Outline.pop_back();
				}
				Outline.push_back(Corner);
			}
			std::ranges::reverse(Drawn);
		}
	}

	FPanelRect FAreaMap::Extent(float Turn) const
	{
		const FAreaMapView View{1.0f, 0.0f, 0.0f, Turn};
		std::array<float, 4> Ends{0.0f, 0.0f, 0.0f, 0.0f};
		bool bFirst = true;
		const auto Reach = [&](float X, float Z)
		{
			const FPanelPoint At = Place({}, View, X, Z);
			Ends = bFirst ? std::array{At.X, At.X, At.Y, At.Y} : std::array{std::min(Ends[0], At.X), std::max(Ends[1], At.X), std::min(Ends[2], At.Y), std::max(Ends[3], At.Y)};
			bFirst = false;
		};
		for (const FCorner& Corner : Outline)
		{
			Reach(Corner.X, Corner.Z);
		}
		for (const FPlacedMark& Mark : Marks)
		{
			// A door stands in its wall, past the floor before it.
			if (Mark.bShown)
			{
				Reach(Mark.X, Mark.Z);
			}
		}
		return {Ends[0], Ends[2], Ends[1] - Ends[0], Ends[3] - Ends[2]};
	}

	bool FAreaMap::IsThing(int32 Actor) const
	{
		return std::ranges::any_of(Marks, [Actor](const FPlacedMark& Mark)
		{
			return Mark.Mark.Actor == Actor && Mark.Mark.Kind != EFieldMark::Shop && Mark.Mark.Kind != EFieldMark::GearShop;
		});
	}

	std::optional<FAreaMap::FNearPoint> FAreaMap::FloorInto(const FFieldZone& Zone, float X, float Z) const
	{
		FNearPoint Nearest;
		Nearest.Away = std::numeric_limits<float>::max();
		for (const FTriangle& Triangle : Triangles)
		{
			if (Triangle.bOpen && Triangle.Bounds.Reaches(X, Z, Nearest.Away))
			{
				const FNearPoint Point = NearestOf(Triangle, X, Z);
				Nearest = Point.Away < Nearest.Away ? Point : Nearest;
			}
		}
		return AwayFrom(Zone, Nearest.X, Nearest.Z) <= 0.0f ? std::optional(Nearest) : std::nullopt;
	}

	void FAreaMap::PlaceMarks(const FEventContext& Context)
	{
		const FLeader& Leader = Moments[1].Leader;
		const FEventActorState& Party = *Context.StateOf(Context.LeaderActor);
		for (std::size_t Index = 0; Index < Marks.size(); ++Index)
		{
			FPlacedMark& Mark = Marks[Index];
			Mark.bShown = false;
			std::optional<FBody> Body;
			bool bOnStorey = true;
			if (Mark.Mark.Actor != FFieldMark::None)
			{
				if (!IsFieldActorThere(Context, Mark.Mark.Actor))
				{
					continue;
				}
				const FEventActorState& State = *Context.StateOf(Mark.Mark.Actor);
				Mark.X = Whole(State.Position[0]) + static_cast<float>(State.InteractX);
				Mark.Z = Whole(State.Position[2]) + static_cast<float>(State.InteractZ);
				const float Foot = -Whole(State.Position[1]) - static_cast<float>(State.Word62);
				Body = FBody{Foot, Foot + static_cast<float>(State.Height), static_cast<float>(Party.Height)};
				bOnStorey = std::abs(Whole(State.Position[1]) - Whole(Party.Position[1])) < Storey;
			}
			else if (Mark.Mark.Zone != FFieldMark::None)
			{
				if (static_cast<std::size_t>(Mark.Mark.Zone) >= Context.Zones.size())
				{
					continue;
				}
				const FFieldZone& Zone = Context.Zones[static_cast<std::size_t>(Mark.Mark.Zone)];
				Mark.X = 0.0f;
				Mark.Z = 0.0f;
				for (const FGteVector& Corner : Zone.Corners)
				{
					Mark.X += static_cast<float>(Corner[0]) * 0.25f;
					Mark.Z += static_cast<float>(Corner[2]) * 0.25f;
				}
				if (Mark.Mark.bOneStorey)
				{
					const float Height = -static_cast<float>(Zone.Corners[0][1]);
					Body = FBody{Height, Height, static_cast<float>(Party.Height)};
				}
			}
			std::optional<uint16> Floor = FloorBy(Mark.X, Mark.Z, Body);
			if (!Floor && Body)
			{
				// A lift's way out may be anywhere in its shaft, and what is in a room far above or below that while the party is not.
				Floor = FloorBy(Mark.X, Mark.Z, std::nullopt);
			}
			if (!Floor && Mark.Mark.Zone != FFieldMark::None)
			{
				// An area that reaches far past the floor is entered where that ends.
				if (const std::optional<FNearPoint> End = FloorInto(Context.Zones[static_cast<std::size_t>(Mark.Mark.Zone)], Mark.X, Mark.Z))
				{
					Mark.X = End->X;
					Mark.Z = End->Z;
					Floor = FloorBy(Mark.X, Mark.Z, std::nullopt);
				}
			}
			if (Mark.Mark.Kind == EFieldMark::Find)
			{
				bool bMet = std::ranges::find(Met, Mark.Mark.Actor) != Met.end();
				if (!bMet && std::hypot(Mark.X - Leader.X, Mark.Z - Leader.Z) < FindReach && bOnStorey)
				{
					Met.push_back(Mark.Mark.Actor);
					bMet = true;
				}
				if (Floor && !IsSeen(Floors[*Floor]))
				{
					Floor = FloorBy(Mark.X, Mark.Z, std::nullopt);
				}
				if (bMet && Floor && IsSeen(Floors[*Floor]))
				{
					Mark.Floor = *Floor;
					Mark.bShown = true;
				}
				continue;
			}
			const auto LiesIn = [&Context](const FPlacedMark& Of, const FPlacedMark& Other)
			{
				return Of.Mark.Zone != FFieldMark::None && Other.Mark.Zone != FFieldMark::None && AwayFrom(Context.Zones[static_cast<std::size_t>(Other.Mark.Zone)], Of.X, Of.Z) < SameArea;
			};
			const bool bTold = std::any_of(Marks.begin(), Marks.begin() + static_cast<std::ptrdiff_t>(Index), [&](const FPlacedMark& Other)
			{
				return Other.bShown && Other.Mark.Kind == Mark.Mark.Kind && Other.Mark.Map == Mark.Mark.Map && Other.Mark.Entrance == Mark.Mark.Entrance
					&& (std::hypot(Other.X - Mark.X, Other.Z - Mark.Z) < SameMark || LiesIn(Mark, Other) || LiesIn(Other, Mark));
			});
			if (Floor && !bTold)
			{
				// Where the way ends there is floor to be seen, though the party has not been on it.
				ShowFloor(*Floor);
				Mark.Floor = *Floor;
				Mark.bShown = IsSeen(Floors[*Floor]);
			}
		}
	}

	void FAreaMap::PlacePeople(const FEventContext& Context)
	{
		People.clear();
		for (int32 Actor = 0; Actor < static_cast<int32>(Context.States.size()); ++Actor)
		{
			// Some doors have a sprite, as people have, and so has what lies there to be picked up, which is nothing to the player before they have seen it.
			if (!IsFieldPerson(Context, Actor) || IsThing(Actor))
			{
				continue;
			}
			const FEventActorState& State = *Context.StateOf(Actor);
			const float X = Whole(State.Position[0]);
			const float Z = Whole(State.Position[2]);
			const float Height = -Whole(State.Position[1]);
			// Behind a counter or at a table there is floor by them, though theirs is none for the party. Whoever is far above or below any is kept out of sight there.
			std::optional<uint16> Floor;
			if (const std::optional<std::size_t> On = TriangleAt(X, Z, static_cast<int16>(State.Layer)); !On || !Floors[Triangles[*On].Floor].bWalkable)
			{
				Floor = FloorBy(X, Z, FBody{Height - Storey, Height + Storey});
			}
			else if (std::abs(NearestOf(Triangles[*On], X, Z).Height - Height) < Storey)
			{
				Floor = Triangles[*On].Floor;
			}
			if (Floor && IsSeen(Floors[*Floor]))
			{
				People.push_back({X, Z});
			}
		}
	}

	std::optional<FAreaMap::FSubject> FAreaMap::Which() const
	{
		return Built ? std::optional(FSubject{Built->first, Built->second, Floors.empty() ? 0 : Floors[LeaderFloor].Room}) : std::nullopt;
	}

	FAreaMap::FLeader FAreaMap::Leader(float Alpha) const
	{
		const FLeader& From = Moments[0].Leader;
		const FLeader& To = Moments[1].Leader;
		return {Mix(From.X, To.X, Alpha), Mix(From.Z, To.Z, Alpha), MixAngle(From.Facing, To.Facing, Alpha)};
	}

	float FAreaMap::Turn(float Alpha) const
	{
		return MixAngle(Moments[0].Turn, Moments[1].Turn, Alpha);
	}

	FPanelPoint FAreaMap::Place(const FPanelRect& Area, const FAreaMapView& View, float X, float Z)
	{
		const float Angle = View.Turn / FullTurn * 2.0f * std::numbers::pi_v<float>;
		const float DX = (X - View.X) / View.UnitsPerPixel;
		const float DZ = (Z - View.Z) / View.UnitsPerPixel;
		return {Area.MiddleX() + DX * std::cos(Angle) + DZ * std::sin(Angle), Area.MiddleY() + DX * std::sin(Angle) - DZ * std::cos(Angle)};
	}

	FAreaMapView FAreaMap::LookingAt(FPanelPoint At, float Turn)
	{
		const float Angle = Turn / FullTurn * 2.0f * std::numbers::pi_v<float>;
		return {1.0f, At.X * std::cos(Angle) + At.Y * std::sin(Angle), At.X * std::sin(Angle) - At.Y * std::cos(Angle), Turn};
	}

	FAreaMapView FAreaMap::WholeView(const FPanelRect& Area, float Turn) const
	{
		const FPanelRect Shown = Extent(Turn);
		FAreaMapView View = LookingAt({Shown.MiddleX(), Shown.MiddleY()}, Turn);
		View.UnitsPerPixel = std::max({Shown.Width / Area.Width, Shown.Height / Area.Height, 1.0f / Area.Width});
		return View;
	}

	FAreaMapView FAreaMap::Within(const FPanelRect& Area, FAreaMapView View) const
	{
		// The middle stays half a screen inside what is shown of the map as it lies there, or on the middle of that where it is smaller.
		const FPanelRect Shown = Extent(View.Turn);
		const FPanelPoint Middle = Place({}, {1.0f, 0.0f, 0.0f, View.Turn}, View.X, View.Z);
		const auto Held = [&View](float At, float Low, float High, float Screen)
		{
			const float Half = Screen * 0.5f * View.UnitsPerPixel;
			return High - Low <= 2.0f * Half ? (Low + High) * 0.5f : std::clamp(At, Low + Half, High - Half);
		};
		FAreaMapView Kept = LookingAt({Held(Middle.X, Shown.X, Shown.Right(), Area.Width), Held(Middle.Y, Shown.Y, Shown.Bottom(), Area.Height)}, View.Turn);
		Kept.UnitsPerPixel = View.UnitsPerPixel;
		return Kept;
	}

	std::vector<FAreaMap::FSeenMark> FAreaMap::SeenMarks(const FPanelRect& Area, const FAreaMapView& View) const
	{
		// An actor and an area keep their numbers as the marks are found again; what has neither is told by its order.
		constexpr int32 FirstArea = 0x1000;
		constexpr int32 FirstOther = 0x2000;
		const FPanelRect Shown = Extent(View.Turn);
		const FAreaMapView All = LookingAt({Shown.MiddleX(), Shown.MiddleY()}, View.Turn);
		const FPanelPoint Middle = Place(Area, View, All.X, All.Z);
		std::vector<FSeenMark> Seen;
		for (std::size_t Index = 0; Index < Marks.size(); ++Index)
		{
			const FPlacedMark& Mark = Marks[Index];
			const FPanelPoint At = Place(Area, View, Mark.X, Mark.Z);
			if (!Mark.bShown || !Area.Contains(At.X, At.Y))
			{
				continue;
			}
			const int32 Key = Mark.Mark.Actor != FFieldMark::None ? Mark.Mark.Actor : Mark.Mark.Zone != FFieldMark::None ? FirstArea + Mark.Mark.Zone : FirstOther + static_cast<int32>(Index);
			Seen.push_back({Key, Mark.Mark, At, ReachOf(Mark.Mark.Kind) + MarkEdge, {At.X - Middle.X, At.Y - Middle.Y}, LightOf(Mark.Floor), Mark.Label});
		}
		return Seen;
	}

	std::optional<FAreaMap::FOpenDoor> FAreaMap::OpenDoor(const FEventContext& Context) const
	{
		for (const FFieldMessageWindow& Window : Context.Messages.Windows)
		{
			if (!IsFieldLabel(Context, Window) || !Window.Text || !Window.Text->IsStopped())
			{
				continue;
			}
			// The window has its message from there to the table's end, as the table gives it.
			const auto Named = std::ranges::find_if(Marks, [&](const FPlacedMark& Mark)
			{
				return Mark.Mark.bOpen && !Mark.Label.empty() && Context.Messages.Table.String(Mark.Mark.Label).data() == Window.Message.data();
			});
			if (Named != Marks.end())
			{
				return FOpenDoor{Named->Label, Named->Mark.Kind};
			}
		}
		return std::nullopt;
	}

	std::vector<FPanelPoint> FAreaMap::SeenPeople(const FPanelRect& Area, const FAreaMapView& View) const
	{
		std::vector<FPanelPoint> Seen;
		std::ranges::transform(People, std::back_inserter(Seen), [&](const FPerson& Person) { return Place(Area, View, Person.X, Person.Z); });
		return Seen;
	}

	std::array<FPanelPoint, 4> FAreaMap::Arrow(const FPanelRect& Area, const FAreaMapView& View, float Alpha, float Grown) const
	{
		const FLeader Party = Leader(Alpha);
		const FPanelPoint At = Place(Area, View, Party.X, Party.Z);
		const float Angle = (Party.Facing + View.Turn) / FullTurn * 2.0f * std::numbers::pi_v<float>;
		const auto Tip = [&](float Along, float Across)
		{
			return FPanelPoint{At.X + std::cos(Angle) * Along - std::sin(Angle) * Across, At.Y + std::sin(Angle) * Along + std::cos(Angle) * Across};
		};
		return {Tip(7.0f + Grown * 1.6f, 0.0f), Tip(-5.0f - Grown, -4.5f - Grown), Tip(-2.5f - Grown * 0.6f, 0.0f), Tip(-5.0f - Grown, 4.5f + Grown)};
	}

	FPanelRect FAreaMap::SeenLeader(const FPanelRect& Area, const FAreaMapView& View, float Alpha) const
	{
		const std::array<FPanelPoint, 4> Points = Arrow(Area, View, Alpha, ArrowEdge);
		const auto [Left, Right] = std::ranges::minmax(Points, {}, &FPanelPoint::X);
		const auto [Top, Bottom] = std::ranges::minmax(Points, {}, &FPanelPoint::Y);
		return {Left.X, Top.Y, Right.X - Left.X, Bottom.Y - Top.Y};
	}

	void FAreaMap::Draw(FPanelCanvas& Canvas, const FPanelRect& Area, const FAreaMapView& View, float Alpha) const
	{
		const FPanelCanvas::FClip Clip(Canvas, Area);
		std::vector<FPanelPoint> Placed(Corners.size());
		std::ranges::transform(Corners, Placed.begin(), [&](const FCorner& Corner) { return Place(Area, View, Corner.X, Corner.Z); });
		const float Span = std::max(Highest - Lowest, 1.0f);
		const auto IsOut = [&Area](const FPanelPoint& A, const FPanelPoint& B, const FPanelPoint& C)
		{
			return std::max({A.X, B.X, C.X}) < Area.X || std::min({A.X, B.X, C.X}) > Area.Right() || std::max({A.Y, B.Y, C.Y}) < Area.Y
				|| std::min({A.Y, B.Y, C.Y}) > Area.Bottom();
		};
		for (const uint32 Index : Order)
		{
			const FTriangle& Triangle = Triangles[Index];
			const std::array<uint32, 3>& Of = Triangle.Corners;
			if (!IsDrawn(Triangle) || IsOut(Placed[Of[0]], Placed[Of[1]], Placed[Of[2]]))
			{
				continue;
			}
			const float Light = LightOf(Triangle.Floor);
			const auto ColourOf = [&](uint32 Corner)
			{
				return Shade(LowShade, HighShade, std::clamp((Corners[Corner].Height - Lowest) / Span, 0.0f, 1.0f), Light);
			};
			Canvas.Triangle({Placed[Of[0]], Placed[Of[1]], Placed[Of[2]]}, {ColourOf(Of[0]), ColourOf(Of[1]), ColourOf(Of[2])});
		}
		for (const FEdge& Edge : Edges)
		{
			const FPanelPoint& From = Placed[Edge.Corners[0]];
			const FPanelPoint& To = Placed[Edge.Corners[1]];
			if (IsSeen(Floors[Edge.Floor]) && !IsOut(From, To, To))
			{
				Canvas.Line(From, To, WallWidth, Edge.Floor == LeaderFloor ? WallColour : FarWallColour);
			}
		}
		for (const FPerson& Person : People)
		{
			const FPanelPoint At = Place(Area, View, Person.X, Person.Z);
			Canvas.Disc(At, PersonReach, PanelColour::Black);
			Canvas.Disc(At, 1.5f, {120, 190, 255});
		}
		const float Glow = Canvas.Pulse(1.6);
		for (const FPlacedMark& Mark : Marks)
		{
			if (!Mark.bShown)
			{
				continue;
			}
			const FPanelPoint At = Place(Area, View, Mark.X, Mark.Z);
			const float Radius = ReachOf(Mark.Mark.Kind);
			const auto Lit = [Light = LightOf(Mark.Floor)](float Red, float Green, float Blue)
			{
				return FDrawColor{static_cast<uint8>(Red * Light), static_cast<uint8>(Green * Light), static_cast<uint8>(Blue * Light)};
			};
			const auto Diamond = [&](float Out, FDrawColor Colour)
			{
				Canvas.Triangle({{{At.X - Out, At.Y}, {At.X, At.Y - Out}, {At.X + Out, At.Y}}}, Colour);
				Canvas.Triangle({{{At.X - Out, At.Y}, {At.X, At.Y + Out}, {At.X + Out, At.Y}}}, Colour);
			};
			switch (Mark.Mark.Kind)
			{
			case EFieldMark::Exit:
			case EFieldMark::WorldMap:
			{
				const float Bright = 170.0f + 85.0f * Glow;
				Diamond(Radius + MarkEdge, PanelColour::Black);
				Diamond(Radius, Lit(Bright, Bright * 0.75f, 48.0f));
				break;
			}
			case EFieldMark::Save:
				Diamond(Radius + MarkEdge, PanelColour::Black);
				Diamond(Radius, Lit(40.0f + 60.0f * Glow, 150.0f + 60.0f * Glow, 255.0f));
				Diamond(2.0f, Lit(220.0f, 244.0f, 255.0f));
				break;
			case EFieldMark::Shop:
			case EFieldMark::GearShop:
				Canvas.Disc(At, Radius + MarkEdge, PanelColour::Black);
				Canvas.Disc(At, Radius, Mark.Mark.Kind == EFieldMark::Shop ? Lit(60.0f, 150.0f, 70.0f) : Lit(150.0f, 84.0f, 44.0f));
				Canvas.Silver(At.X - 4.0f, At.Y - 4.0f, "G");
				break;
			case EFieldMark::Find:
				Canvas.Fill(FPanelRect{At.X, At.Y, 0.0f, 0.0f}.Inset(-Radius - MarkEdge), PanelColour::Black);
				Canvas.Fill(FPanelRect{At.X, At.Y, 0.0f, 0.0f}.Inset(-Radius), Lit(244.0f, 210.0f, 96.0f));
				break;
			}
		}
		// The leader, as the world's small map has the party: a red arrow the way they face, glowing.
		const auto DrawArrow = [&](float Grown, FDrawColor Colour)
		{
			const auto [Nose, Left, Notch, Right] = Arrow(Area, View, Alpha, Grown);
			Canvas.Triangle({Nose, Left, Notch}, Colour);
			Canvas.Triangle({Nose, Notch, Right}, Colour);
		};
		DrawArrow(ArrowEdge, PanelColour::Black);
		DrawArrow(0.0f, {static_cast<uint8>(200.0f + 55.0f * Glow), static_cast<uint8>(24.0f + 40.0f * Glow), static_cast<uint8>(16.0f + 30.0f * Glow)});
	}
}
