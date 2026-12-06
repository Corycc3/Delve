// The floor bot: plays whole generated floors through the real game mode, against the mock's live world
// (UEMock.h, MockWorld().bLive). It only does what a player can: it holds the movement keys with the
// camera turned where it wants to go, presses attack, interact and drink, and reads what's on screen
// (rooms, monsters, pickups, gates, prompts). The walls are the floor plan: a step may not leave the
// rooms, and may only cross into the next room through the doorway of a gate whose blocker is off,
// exactly the collision the gate itself switches. Included by tests.cpp (after the game headers and CHECK).
//
// What it covers: entering the dungeon, every room on the floor waking, sealing and clearing (waves and
// ambushes too), keys dropping and being picked up, every gate unsealed with its key, chests (mimics
// included) and shrines, the boss fight, the hoard, the stairs down to the next floor, the portal home
// (haul banked) and, with god mode off, dying (haul lost, back at the inn).
// What it doesn't: the four hidden secrets (cracked walls, lever torches, rune plates, buried caches,
// trials and hidden rooms), the wandering trader's shop, menus, the HUD, audio, and anything physical the
// mock simplifies (gravity, jumping, bodies pushing each other, turning speed).

#include "DungeonEnemy.h"
#include "DungeonPickup.h"
#include "DungeonCharacterShared.h"

namespace FloorBot
{
	constexpr float Dt = 1.f / 30.f;
	constexpr float BodyRadius = 40.f;

	ADungeonGameMode* GM = nullptr;
	ADungeonCharacter* Hero = nullptr;
	APlayerController* PC = nullptr;

	ADungeonGenerator* Gen() { return GM ? GM->GetGenerator() : nullptr; }

	int32 LedgeRefusals = 0;   // steps refused at the edge of a level (the bot only ever takes the stairs)

	// The floor's height: up on a balcony, down in a pit, partway up the stairs (the room's own floor elsewhere).
	double GroundZ(const FVector& At)
	{
		ADungeonGenerator* G = Gen();
		if (!G || G->GetNodes().Num() == 0 || !GM || GM->IsInTown())
		{
			return At.Z - 92.0;   // town: leave it be (the hero's half height)
		}
		const int32 R = G->RoomIndexAt(At);
		const ADungeonRoom* Room = G->GetNodes().IsValidIndex(R) ? G->GetNodes()[R].Room.Get() : nullptr;
		return Room ? Room->FloorZAt(At) : G->GetActorLocation().Z;
	}

	// The walls of the dungeon, as collision would have them: a move must stay in the rooms, and may only
	// pass from one room to the next through the doorway of an open gate.
	bool CanMove(AActor* Mover, const FVector& From, const FVector& To)
	{
		ADungeonGenerator* G = Gen();
		if (!G || G->GetNodes().Num() == 0 || !GM || GM->IsInTown())
		{
			return true;   // town (or between floors): open ground
		}
		const TArray<FDungeonNode>& Nodes = G->GetNodes();
		const int32 A = G->RoomIndexAt(From);
		const int32 B = G->RoomIndexAt(To, A);
		if (B == INDEX_NONE)
		{
			return false;   // into a wall, or out of the dungeon
		}
		if (A == INDEX_NONE || A == B)
		{
			// Within a room: never over the edge of a balcony or a pit, up or down. Only the stairs.
			const ADungeonRoom* Room = A == INDEX_NONE ? nullptr : Nodes[A].Room.Get();
			if (Room && !Room->GetLevels().IsEmpty())
			{
				const FVector2D Base(Room->GetActorLocation().X, Room->GetActorLocation().Y);
				if (Room->GetLevels().Crosses(FVector2D(From.X, From.Y) - Base, FVector2D(To.X, To.Y) - Base))
				{
					++LedgeRefusals;
					return false;
				}
				// Nor onto the edge itself (the pathfinding counts it a thin wall), nor into a balcony's parapet.
				const FVector2D ToRoom = FVector2D(To.X, To.Y) - Base;
				for (const DelveLevels::FCliff& C : Room->GetLevels().Cliffs())
					if (FFloorPlan::PointInPolygon(ToRoom, DelveLevels::CliffStrip(C))) { ++LedgeRefusals; return false; }
				for (const DelveLevels::FFeature& F : Room->GetLevels().Features)
					for (const DelveLevels::FCliff& Run : DelveLevels::Parapets(F))
						if (FFloorPlan::PointInPolygon(FVector2D(To.X, To.Y) - Base, DelveLevels::ParapetStrip(Run))) return false;
			}
			return true;
		}
		const int32 Child = Nodes[B].Parent == A ? B : (Nodes[A].Parent == B ? A : INDEX_NONE);
		if (Child == INDEX_NONE || Nodes[Child].Type == ERoomType::Hidden)
		{
			return false;   // a wall between rooms that share no gate (hidden rooms are behind their secret)
		}
		const ADungeonDoor* Door = Nodes[Child].DoorToParent.Get();
		if (!Door || Door->Blocker->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
		{
			return false;   // a shut or sealed gate
		}
		const FVector2D Mid = ADungeonGenerator::ToPlan((From + To) * 0.5);
		return FVector2D::Distance(Mid, Nodes[Child].DoorMid) <= Dungeon::DoorWidth * 0.5f;
	}

	struct FTotals
	{
		int32 Floors = 0, Rooms = 0, Kills = 0, Gates = 0, Chests = 0, Mimics = 0, Shrines = 0, Bosses = 0;
		int32 Descents = 0, PortalsHome = 0, Deaths = 0, SoftLocks = 0;
		int32 ByStairway[DelveStairs::NumRoutes] = {};   // descents down each of the two stairways
		// Multi-level rooms: rooms with a balcony or pit, levels in them, and time spent up on balconies or down
		// in pits (frames), monsters that appeared up or down there, drops that landed there.
		int32 LevelRooms = 0, Balconies = 0, Pits = 0, FramesUp = 0, FramesDown = 0, MonstersUp = 0, MonstersDown = 0, DropsOnLevels = 0;
		std::set<std::pair<int32, int32>> LevelsStoodOn;   // (floor, room) where the hero stood on a level
		double GameSeconds = 0.0;
		std::set<int32> Themes;
		std::set<int32> Depths;
	};
	FTotals Totals;

	struct FBot
	{
		// What happened on this floor.
		std::string Stuck;
		std::set<const ADungeonEnemy*> SeenEnemies;
		std::set<const ADungeonPickup*> SeenPickups;
		std::set<const ADungeonInteractable*> Tried;   // chests, shrines and hoards already used once
		int32 GatesOpened = 0;
		int32 HaulAtExit = 0;   // the haul's gold as the hero stepped onto the stairs or into the portal
		int32 Stairway = 0;     // which of the boss room's two stairways to take
		// Movement.
		FVector PathGoal = FVector(1e9, 0, 0);
		TArray<FVector> Path;
		int32 PathIndex = 0;
		double NextRepath = 0.0;
		FVector LastSpot;
		double LastProgress = 0.0;
		double FightStart = -1.0;
		int32 FightRoom = INDEX_NONE;
		int32 Hint = INDEX_NONE;
		FVector LastStep;
		struct FErrand
		{
			bool bSet = false;
			FVector Goal;
			int32 Room = INDEX_NONE;
			float Arrive = 60.f;
			TWeakObjectPtr<ADungeonPickup> Pickup;
			TWeakObjectPtr<ADungeonInteractable> Thing;
			TWeakObjectPtr<ADungeonDoor> Door;
			int32 WakeRoom = INDEX_NONE;
			bool bActed = false;
			double Since = 0.0;
		};
		FErrand Errand;
		std::deque<std::pair<FVector, FVector>> Trail;   // (hero, step) once a second, for stuck reports
		double NextTrail = 0.0;
		bool bLastStraight = false;

		static FKey KeyFor(EDelveAction Action) { return Hero->GetSettingsRef().Key(Action, 0); }
		static void Press(EDelveAction Action) { PC->MockPressed.insert(KeyFor(Action).N); }
		static void Hold(EDelveAction Action, bool bDown) { if (bDown) PC->MockDown.insert(KeyFor(Action).N); else PC->MockDown.erase(KeyFor(Action).N); }

		static void Frame()
		{
			MockTickWorld(Dt);
			PC->MockPressed.clear();
			Totals.GameSeconds += Dt;
			// Up on a balcony or down in a pit?
			if (GM && !GM->IsInTown() && Gen())
			{
				const int32 R = Gen()->RoomIndexAt(Hero->GetActorLocation());
				const ADungeonRoom* Room = Gen()->GetNodes().IsValidIndex(R) ? Gen()->GetNodes()[R].Room.Get() : nullptr;
				if (Room && !Room->GetLevels().IsEmpty())
				{
					const double Height = Hero->GetActorLocation().Z - Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - Room->GetActorLocation().Z;
					Totals.FramesUp += Height > 100.0 ? 1 : 0;
					Totals.FramesDown += Height < -100.0 ? 1 : 0;
					if (FMath::Abs(Height) > 100.0) Totals.LevelsStoodOn.insert({ GM->GetFloor(), R });
				}
			}
		}

		static void Face(const FVector& Target)
		{
			const FVector D = Target - Hero->GetActorLocation();
			if (D.Size2D() > 1.0)
			{
				PC->SetControlRotation(FRotator(0.0, FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), 0.0));
			}
		}

		ADungeonRoom* RoomAt(int32 Index) const { return Gen()->GetNodes().IsValidIndex(Index) ? Gen()->GetNodes()[Index].Room.Get() : nullptr; }

		// Rooms the hero can walk to from Here: through gates that aren't locked (a gate shut for a fight
		// opens again when it's over), never into hidden rooms.
		std::vector<int32> RouteTo(int32 From, int32 To) const
		{
			const TArray<FDungeonNode>& Nodes = Gen()->GetNodes();
			std::vector<int32> Prev(Nodes.Num(), -2);
			std::deque<int32> Queue;
			Prev[From] = -1;
			Queue.push_back(From);
			while (!Queue.empty())
			{
				const int32 R = Queue.front();
				Queue.pop_front();
				if (R == To) break;
				TArray<int32> Next;
				if (Nodes[R].Parent != INDEX_NONE) Next.Add(Nodes[R].Parent);
				Next.Append(Nodes[R].Children);
				for (int32 N : Next)
				{
					const int32 Child = Nodes[N].Parent == R ? N : R;
					if (Prev[N] != -2 || Nodes[N].Type == ERoomType::Hidden) continue;
					const ADungeonDoor* Door = Nodes[Child].DoorToParent.Get();
					if (!Door || Door->IsLocked()) continue;
					Prev[N] = R;
					Queue.push_back(N);
				}
			}
			std::vector<int32> Route;
			if (Prev[To] == -2) return Route;
			for (int32 R = To; R != -1; R = Prev[R]) Route.insert(Route.begin(), R);
			return Route;
		}
		bool Reachable(int32 From, int32 To) const { return From == To || !RouteTo(From, To).empty(); }

		int32 HeroRoom()
		{
			Hint = Gen()->RoomIndexAt(Hero->GetActorLocation(), Hint);
			return Hint;
		}

		// Walks one frame toward Goal (in room GoalRoom): through the rooms between, then along the room's
		// own paths. Returns the distance left (flat).
		float WalkTo(const FVector& Goal, int32 GoalRoom, float Arrive)
		{
			const FVector Here = Hero->GetActorLocation();
			const int32 Cur = HeroRoom();
			FVector Target = Goal;
			int32 TargetRoom = GoalRoom;
			bool bStraight = false;
			if (Cur != INDEX_NONE && GoalRoom != INDEX_NONE && Cur != GoalRoom)
			{
				const std::vector<int32> Route = RouteTo(Cur, GoalRoom);
				if (Route.size() >= 2)
				{
					const int32 ChildIndex = Gen()->GetNodes()[Route[1]].Parent == Cur ? Route[1] : Cur;
					const FDungeonNode& Child = Gen()->GetNodes()[ChildIndex];
					const double Into = Route[1] == ChildIndex ? 1.0 : -1.0;   // DoorDir points into the child
					const FVector Mid = ADungeonGenerator::ToWorld(Child.DoorMid, static_cast<float>(Here.Z - Dungeon::DungeonOrigin().Z));
					const FVector Dir(Child.DoorDir.X * Into, Child.DoorDir.Y * Into, 0.0);
					const FVector Before = Mid - Dir * 140.0;
					// Lined up in front of the doorway: straight through. Otherwise to the spot in front of it.
					const FVector Off = Here - Mid;
					const double Along = FVector::DotProduct(Off, Dir);
					const double Across = (Off - Dir * Along).Size2D();
					if (Along > -220.0 && Along < 40.0 && Across < Dungeon::DoorWidth * 0.5 - 70.0)
					{
						Target = Mid + Dir * 160.0;
						bStraight = true;
					}
					else
					{
						Target = Before;
					}
					TargetRoom = Cur;
				}
			}
			const float Left = static_cast<float>(FVector::Dist2D(Here, Goal));
			if (Cur == GoalRoom && Left <= Arrive)
			{
				Hold(EDelveAction::MoveForward, false);
				return Left;
			}
			// Inside a room, follow its paths (pillars, props and corners in the way).
			FVector Step = Target;
			ADungeonRoom* Room = RoomAt(TargetRoom == INDEX_NONE ? Cur : TargetRoom);
			if (!bStraight && Room && Cur == TargetRoom)
			{
				const double Now = MockWorld().Time;
				if (FVector::Dist2D(Target, PathGoal) > 60.0 || Now >= NextRepath)
				{
					Path.Reset();
					PathIndex = 0;
					PathGoal = Target;
					NextRepath = Now + 1.0;
					if (!Room->FindPath(Here, Target, BodyRadius, Path)) Path.Reset();
				}
				while (PathIndex < Path.Num() && FVector::Dist2D(Here, Path[PathIndex]) < 50.0) ++PathIndex;
				if (PathIndex < Path.Num()) Step = Path[PathIndex];
			}
			Face(Step);
			Hold(EDelveAction::MoveForward, true);
			LastStep = Step;
			bLastStraight = bStraight;
			return Left;
		}

		void NoteProgress()
		{
			const FVector Here = Hero->GetActorLocation();
			if (FVector::Dist2D(Here, LastSpot) > 60.0)
			{
				LastSpot = Here;
				LastProgress = MockWorld().Time;
			}
		}

		// Checks every monster and pickup when it first appears: inside its own room, on a spot it can
		// get to (or be got to) from the room's middle.
		void Inspect()
		{
			const TArray<FDungeonNode>& Nodes = Gen()->GetNodes();
			for (TActorIterator<ADungeonEnemy> It(nullptr); It; ++It)
			{
				const ADungeonEnemy* E = *It;
				if (!SeenEnemies.insert(E).second) continue;
				const ADungeonRoom* Room = E->GetRoom();
				const int32 In = Gen()->RoomIndexAt(E->GetActorLocation());
				CHECK(Room && In == Room->GetNodeIndex(), "floor %d: %s appears in room %d, not its own room %d", GM->GetFloor(), *E->GetDisplayName(), In, Room ? Room->GetNodeIndex() : -1);
				if (Room)
				{
					// Standing on the floor where it appears: up on a balcony, down in a pit, or on the room's floor.
					const double Feet = E->GetActorLocation().Z - E->GetHalfHeight();
					CHECK(FMath::Abs(Feet - Room->FloorZAt(E->GetActorLocation())) < 10.0, "floor %d: %s appears %.0f cm off the floor in room %d", GM->GetFloor(), *E->GetDisplayName(), Feet - Room->FloorZAt(E->GetActorLocation()), In);
					const double Up = Room->FloorZAt(E->GetActorLocation()) - Room->GetActorLocation().Z;
					Totals.MonstersUp += Up > 100.0 ? 1 : 0;
					Totals.MonstersDown += Up < -100.0 ? 1 : 0;
				}
			}
			for (TActorIterator<ADungeonPickup> It(nullptr); It; ++It)
			{
				const ADungeonPickup* Pickup = *It;
				if (!SeenPickups.insert(Pickup).second) continue;
				const int32 In = Gen()->RoomIndexAt(Pickup->GetActorLocation());
				CHECK(In != INDEX_NONE, "floor %d: %s dropped outside every room", GM->GetFloor(), *Pickup->GetDisplayName());
				if (const ADungeonRoom* Room = In != INDEX_NONE ? Nodes[In].Room.Get() : nullptr)
				{
					// Lying on the floor where it landed (not buried in a balcony or floating over a pit).
					CHECK(FMath::Abs(Pickup->GetActorLocation().Z - Room->FloorZAt(Pickup->GetActorLocation())) < 1.0, "floor %d: %s lies %.0f cm off the floor in room %d", GM->GetFloor(), *Pickup->GetDisplayName(),
						Pickup->GetActorLocation().Z - Room->FloorZAt(Pickup->GetActorLocation()), In);
					Totals.DropsOnLevels += FMath::Abs(Room->FloorZAt(Pickup->GetActorLocation()) - Room->GetActorLocation().Z) > 100.0 ? 1 : 0;
				}
				if (In != INDEX_NONE && Pickup->GetPickupType() == EPickupType::Key)
				{
					TArray<FVector> Way;
					const ADungeonRoom* Room = Nodes[In].Room.Get();
					CHECK(Room && Room->FindPath(Room->GetActorLocation(), Pickup->GetActorLocation(), BodyRadius, Way), "floor %d: the %s key in room %d can't be walked to", GM->GetFloor(), *Dungeon::KeyName(Pickup->GetKeyIndex()), In);
				}
			}
		}

		// Where a room notices you: the spot nearest its middle that it counts as well inside (clear of
		// its walls, props and doorways). A room with no such spot could never wake, seal or clear.
		std::map<int32, FVector> WakeSpots;
		FVector WakeSpot(int32 Index)
		{
			auto Found = WakeSpots.find(Index);
			if (Found != WakeSpots.end()) return Found->second;
			const ADungeonRoom* R = RoomAt(Index);
			const FVector Center = R->GetActorLocation();
			FVector Best = Center;
			double BestD = 1e30;
			double MinX = 1e30, MinY = 1e30, MaxX = -1e30, MaxY = -1e30;
			for (const FVector2D& P : R->GetOutline()) { MinX = FMath::Min(MinX, P.X); MaxX = FMath::Max(MaxX, P.X); MinY = FMath::Min(MinY, P.Y); MaxY = FMath::Max(MaxY, P.Y); }
			int32 BestRing = -1;
			for (double X = MinX; X <= MaxX; X += 40.0)
			{
				for (double Y = MinY; Y <= MaxY; Y += 40.0)
				{
					const FVector P = Center + FVector(X, Y, 0.0);
					if (!R->IsWellInside(P)) continue;
					// Prefer spots with room to spare all round (standing near one is enough), then the middle.
					int32 Ring = 0;
					for (int32 k = 0; k < 8; ++k) Ring += R->IsWellInside(P + FVector(FMath::Cos(k * PI / 4.f), FMath::Sin(k * PI / 4.f), 0.f) * 60.0) ? 1 : 0;
					const double D = X * X + Y * Y;
					if (Ring > BestRing || (Ring == BestRing && D < BestD)) { BestRing = Ring; BestD = D; Best = P; }
				}
			}
			if (BestD >= 1e29 && getenv("DELVE_BOT_DEBUG"))
			{
				int32 Plain = 0, Stand = 0, Total = 0;
				for (double X = MinX; X <= MaxX; X += 20.0)
					for (double Y = MinY; Y <= MaxY; Y += 20.0)
					{
						const FVector2D P2(X, Y);
						Total += FFloorPlan::PointInPolygon(P2, R->GetOutline()) ? 1 : 0;
						Plain += R->IsWellInside(Center + FVector(X, Y, 0.0)) ? 1 : 0;
						Stand += R->GetNav().CanStand(P2, 200.f) ? 1 : 0;
					}
				std::printf("      room %d: %d of %d spots well inside, %d with 2 m clear of walls and props; %d gaps, %d obstacles, area %.0f m2, heart clearance %.0f\n", Index, Plain, Total, Stand, R->GetGaps().Num(), R->GetNav().GetObstacles().Num(), R->GetShape().Area / 1e4f, R->HeartClearance);
				TArray<FVector> Empty;
				for (const FRoomWallGap& Gap : R->GetGaps()) std::printf("        gap (%.0f,%.0f)-(%.0f,%.0f)%s\n", Gap.A.X, Gap.A.Y, Gap.B.X, Gap.B.Y, Gap.bSecret ? " secret" : "");
				for (const FVector2D& P2 : R->GetOutline()) std::printf("        corner (%.0f,%.0f)\n", P2.X, P2.Y);
			}
			CHECK(BestD < 1e29, "floor %d: room %d (%s) has nowhere to stand that wakes it, so it can never seal or clear", GM->GetFloor(), Index, DelveProps::SetPieceName(R->SetPiece));
			WakeSpots[Index] = Best;
			return Best;
		}

		bool ErrandDone() const
		{
			if (!Errand.bSet || Errand.bActed) return true;
			if (Errand.Pickup.P) return !Errand.Pickup.IsValid();
			if (Errand.Door.P) return !Errand.Door.IsValid() || !Errand.Door->IsLocked();
			if (Errand.Thing.P) return !Errand.Thing.IsValid();
			if (Errand.WakeRoom != INDEX_NONE) return !RoomAt(Errand.WakeRoom) || RoomAt(Errand.WakeRoom)->IsVisited();
			return true;
		}

		// The next errand, by kind, nearest first within each kind.
		bool PickErrand(int32 Cur, int32 BossNode, bool bDescend)
		{
			const TArray<FDungeonNode>& Nodes = Gen()->GetNodes();
			const FVector Here = Hero->GetActorLocation();
			double BestD = 1e30;
			auto Offer = [&](const FVector& At, int32 Room, float Arrive) -> bool
			{
				const double D = FVector::Dist2D(At, Here);
				if (Room == INDEX_NONE || D >= BestD || !Reachable(Cur, Room)) return false;
				BestD = D;
				Errand = FErrand();
				Errand.bSet = true;
				Errand.Goal = At;
				Errand.Room = Room;
				Errand.Arrive = Arrive;
				return true;
			};
			// 1. Keys anywhere, and gold and draughts in this room (collected by walking over them).
			for (TActorIterator<ADungeonPickup> It(nullptr); It; ++It)
			{
				const EPickupType Type = It->GetPickupType();
				if (Type == EPickupType::Gear || (Type == EPickupType::Draught && Hero->Draughts >= DelveHero::MaxDraughts)) continue;
				const int32 In = Gen()->RoomIndexAt(It->GetActorLocation());
				if ((Type == EPickupType::Key || In == Cur) && Offer(It->GetActorLocation(), In, 40.f)) Errand.Pickup = *It;
			}
			if (Errand.bSet) return true;
			// 2. A sealed gate whose key we carry, from whichever side we can reach.
			for (int32 i = 0; i < Nodes.Num(); ++i)
			{
				ADungeonDoor* Door = Nodes[i].DoorToParent.Get();
				if (!Door || !Door->IsLocked() || !Hero->HasKey(Door->GetKeyIndex())) continue;
				const int32 Side = Reachable(Cur, Nodes[i].Parent) ? Nodes[i].Parent : (Reachable(Cur, i) ? i : INDEX_NONE);
				if (Side == INDEX_NONE) continue;
				const FVector Mid = ADungeonGenerator::ToWorld(Nodes[i].DoorMid, static_cast<float>(Here.Z - Dungeon::DungeonOrigin().Z));
				const double Sign = Side == i ? 1.0 : -1.0;
				if (Offer(Mid + FVector(Nodes[i].DoorDir.X, Nodes[i].DoorDir.Y, 0.0) * (Sign * 200.0), Side, 60.f)) Errand.Door = Door;
			}
			if (Errand.bSet) return true;
			// 3. Chests, shrines and hoards in rooms that are safe.
			for (TActorIterator<ADungeonInteractable> It(nullptr); It; ++It)
			{
				ADungeonInteractable* Thing = *It;
				const EInteractKind Kind = Thing->GetKind();
				if ((Kind != EInteractKind::Chest && Kind != EInteractKind::Shrine && Kind != EInteractKind::LootPile) || Tried.count(Thing)) continue;
				if (Thing->GetPrompt(Hero).IsEmpty() || (Kind == EInteractKind::Chest && !Thing->Room->AreChestsUnsealed()) || (Kind == EInteractKind::Shrine && Thing->IsUsed())) continue;
				if (Offer(Thing->GetActorLocation(), Gen()->RoomIndexAt(Thing->GetActorLocation()), Thing->GetRadius() * 0.5f)) Errand.Thing = Thing;
			}
			if (Errand.bSet) return true;
			// 4. Rooms not yet entered, then the boss.
			for (int32 Pass = 0; Pass < 2 && !Errand.bSet; ++Pass)
			{
				for (int32 i = 0; i < Nodes.Num(); ++i)
				{
					const ADungeonRoom* R = Nodes[i].Room.Get();
					if (!R || R->IsVisited() || Nodes[i].Type == ERoomType::Hidden || (Nodes[i].Type == ERoomType::Boss) != (Pass == 1)) continue;
					if (Offer(R->GetActorLocation(), i, 10.f)) { Errand.Goal = WakeSpot(i); Errand.WakeRoom = i; }
				}
			}
			if (Errand.bSet) return true;
			// 5. The way on: the stairs, or the portal home.
			if (RoomAt(BossNode)->IsCleared())
			{
				for (TActorIterator<ADungeonInteractable> It(nullptr); It; ++It)
				{
					if (bDescend && It->GetKind() == EInteractKind::Stairs && It->GetStairsRouteIndex() != Stairway) continue;
					if (It->GetKind() == (bDescend ? EInteractKind::Stairs : EInteractKind::Portal) && Offer(It->GetActorLocation(), Gen()->RoomIndexAt(It->GetActorLocation()), It->GetRadius() * 0.5f))
					{
						Errand.Thing = *It;
					}
				}
			}
			return Errand.bSet;
		}

		bool InCombat(int32 Cur) const
		{
			const ADungeonRoom* Room = RoomAt(Cur);
			return Room && Room->IsInCombat();
		}

		// One frame of fighting: the nearest monster in the room, closed in on and struck.
		void Fight(int32 Cur, bool bHonest)
		{
			Hold(EDelveAction::MoveForward, false);
			const ADungeonRoom* Room = RoomAt(Cur);
			ADungeonEnemy* Best = nullptr;
			double BestD = 1e30;
			for (TActorIterator<ADungeonEnemy> It(nullptr); It; ++It)
			{
				if (It->IsDying() || It->GetRoom() != Room) continue;
				const double D = FVector::Dist2D(It->GetActorLocation(), Hero->GetActorLocation());
				if (D < BestD) { BestD = D; Best = *It; }
			}
			if (FightRoom != Cur) { FightRoom = Cur; FightStart = MockWorld().Time; }
			if (bHonest && Hero->GetHealth() < Hero->GetMaxHealth() * 0.4f && Hero->Draughts > 0 && !Hero->bAttacking)
			{
				Press(EDelveAction::Drink);
			}
			if (!Best)
			{
				return;   // the next wave is still arriving
			}
			const float Reach = Best->GetRadius() + 110.f;
			if (BestD > Reach)
			{
				WalkTo(Best->GetActorLocation(), Cur, Reach * 0.8f);
			}
			else
			{
				Face(Best->GetActorLocation());
				Press(EDelveAction::LightAttack);
			}
		}

		// With DELVE_BOT_DEBUG set: where the hero is, where it's heading and why it isn't getting there.
		void DebugStuck(int32 Cur)
		{
			const TArray<FDungeonNode>& Nodes = Gen()->GetNodes();
			const FVector Goal = Errand.Goal;
			const int32 GoalRoom = Errand.Room;
					if (getenv("DELVE_BOT_DEBUG"))
			{
				const FVector2D H = ADungeonGenerator::ToPlan(Hero->GetActorLocation()), G2 = ADungeonGenerator::ToPlan(Goal);
				TArray<FVector> Way;
				const bool bPath = RoomAt(Cur) && RoomAt(Cur)->FindPath(Hero->GetActorLocation(), Goal, BodyRadius, Way);
				std::printf("      hero (%.0f, %.0f) goal (%.0f, %.0f) in room %d, %.0f away, path %d (%d points), wake %d, step blocked %d\n", H.X, H.Y, G2.X, G2.Y, GoalRoom,
					FVector::Dist2D(Hero->GetActorLocation(), Goal), bPath, Way.Num(), RoomAt(GoalRoom) ? RoomAt(GoalRoom)->IsWellInside(Goal) : -1,
					!CanMove(Hero, Hero->GetActorLocation(), Hero->GetActorLocation() + Hero->GetActorForwardVector() * 20.0));
				const FVector2D S2 = ADungeonGenerator::ToPlan(LastStep);
				std::printf("      step (%.0f, %.0f)%s; route", S2.X, S2.Y, bLastStraight ? " straight through a doorway" : "");
				for (int32 R : RouteTo(Cur, GoalRoom))
				{
					const ADungeonDoor* D = Nodes[R].DoorToParent.Get();
					std::printf(" %d(parent %d%s%s, %s)", R, Nodes[R].Parent, D && D->IsLocked() ? " locked" : "", D && D->Blocker->GetCollisionEnabled() != ECollisionEnabled::NoCollision ? " shut" : "", RoomAt(R) && RoomAt(R)->IsInCombat() ? "fighting" : "quiet");
				}
				std::printf("\n      menu %d, walk speed %.0f, staggered %d, attacking %d, rolling %d, dig %d\n", static_cast<int32>(Hero->ActiveMenu), Hero->GetCharacterMovement()->MaxWalkSpeed, Hero->bStaggered, Hero->bAttacking, Hero->bRolling, Hero->DigTarget.IsValid());
				{
					const FVector Toward = Hero->GetActorLocation() + (LastStep - Hero->GetActorLocation()).GetSafeNormal2D() * 15.0;
					std::printf("      toward step: can move %d, room %d -> %d (hint-free %d); in plan outline of %d: %d\n", CanMove(Hero, Hero->GetActorLocation(), Toward),
						Gen()->RoomIndexAt(Hero->GetActorLocation()), Gen()->RoomIndexAt(Toward, Gen()->RoomIndexAt(Hero->GetActorLocation())), Gen()->RoomIndexAt(Toward),
						Cur, FFloorPlan::PointInPolygon(ADungeonGenerator::ToPlan(Toward), Nodes[Cur].Outline));
				}
				{
					std::string In;
					for (int32 i = 0; i < Nodes.Num(); ++i) if (FFloorPlan::PointInPolygon(ADungeonGenerator::ToPlan(Hero->GetActorLocation()), Nodes[i].Outline)) In += " " + std::to_string(i);
					std::printf("      the generator thinks the hero is in room %d; the hero's spot is inside rooms:%s; well inside its room %d\n", Gen()->GetCurrentRoomIndex(), In.c_str(),
						RoomAt(Cur) ? RoomAt(Cur)->IsWellInside(Hero->GetActorLocation()) : -1);
				}
				std::printf("      move mode %d, tick %d, input held %d, control yaw %.0f, dead %d, health %.0f\n", static_cast<int32>(Hero->GetCharacterMovement()->MockMode), Hero->bMockTickEnabled,
					static_cast<int32>(PC->MockDown.size()), PC->GetControlRotation().Yaw, Hero->IsDead(), Hero->GetHealth());
				{
					Hero->MockInput = FVector();
					const FVector Move = Hero->GetMoveInput(PC);
					Hero->Tick(Dt);
					std::printf("      one tick: move input (%.2f, %.2f), gathered (%.2f, %.2f), speed %.0f, locked %d, blocking %d\n", Move.X, Move.Y, Hero->MockInput.X, Hero->MockInput.Y, Hero->GetCharacterMovement()->MaxWalkSpeed, Hero->bLockedOn, Hero->bBlocking);
					Hero->MockInput = FVector();
					const FVector Next = Hero->GetActorLocation() + Move * 15.0;
					const int32 A = Gen()->RoomIndexAt(Hero->GetActorLocation()), B = Gen()->RoomIndexAt(Next, A);
					std::printf("      along the input: can move %d, room %d -> %d", CanMove(Hero, Hero->GetActorLocation(), Next), A, B);
					if (A != INDEX_NONE && B != INDEX_NONE && A != B)
					{
						const int32 Child = Nodes[B].Parent == A ? B : (Nodes[A].Parent == B ? A : INDEX_NONE);
						if (Child != INDEX_NONE)
						{
							const ADungeonDoor* D = Nodes[Child].DoorToParent.Get();
							std::printf(", gate %s, %.0f from the doorway's middle", D ? (D->Blocker->GetCollisionEnabled() != ECollisionEnabled::NoCollision ? "shut" : "open") : "missing",
								FVector2D::Distance(ADungeonGenerator::ToPlan(Hero->GetActorLocation()), Nodes[Child].DoorMid));
						}
						else std::printf(", rooms not joined");
					}
					std::printf("\n");
				}
				for (const auto& T : Trail) { const FVector2D A2 = ADungeonGenerator::ToPlan(T.first), B2 = ADungeonGenerator::ToPlan(T.second); std::printf("        trail (%.0f, %.0f) -> (%.0f, %.0f)\n", A2.X, A2.Y, B2.X, B2.Y); }
				const FVector Fwd = Hero->GetActorLocation() + Hero->GetActorForwardVector() * 20.0;
				const ADungeonRoom* CR = RoomAt(Cur);
				std::printf("      forward step: room %d -> %d; hero on nav %d (r40 %d), facing %.0f\n", Gen()->RoomIndexAt(Hero->GetActorLocation()), Gen()->RoomIndexAt(Fwd),
					CR ? CR->GetNav().CanStand(CR->ToNav(Hero->GetActorLocation()), 1.f) : -1, CR ? CR->GetNav().CanStand(CR->ToNav(Hero->GetActorLocation()), 40.f) : -1, Hero->GetActorRotation().Yaw);
				for (const FVector& W : Way) { const FVector2D P2 = ADungeonGenerator::ToPlan(W); std::printf("        (%.0f, %.0f) room %d\n", P2.X, P2.Y, Gen()->RoomIndexAt(W)); }
			}
		}

		void Report(const FString& Why)
		{
			Stuck = Why.S;
			const TArray<FDungeonNode>& Nodes = Gen()->GetNodes();
			std::string Rooms;
			for (int32 i = 0; i < Nodes.Num(); ++i)
			{
				const ADungeonRoom* R = Nodes[i].Room.Get();
				if (!R || Nodes[i].Type == ERoomType::Hidden) continue;
				char Buf[96];
				std::snprintf(Buf, sizeof(Buf), " %d%s%s%s%s", i, Nodes[i].Type == ERoomType::Boss ? "B" : "", R->IsVisited() ? "v" : "", R->IsCleared() ? "c" : "",
					Nodes[i].DoorToParent.IsValid() && Nodes[i].DoorToParent->IsLocked() ? "L" : "");
				Rooms += Buf;
			}
			std::printf("    floor %d (%s): %s\n      at room %d, keys held %d, rooms [%s ]\n", GM->GetFloor(), *GM->GetThemeName(), Why.S.c_str(), HeroRoom(), Hero->GetKeys().Num(), Rooms.c_str());
		}

		// Plays the floor the hero is on until it takes the stairs (bDescend) or the portal. Returns false if
		// it got stuck (reported), died, or ran out of time.
		bool PlayFloor(bool bDescend, bool bHonest, double TimeLimit)
		{
			const int32 FloorAtStart = GM->GetFloor();
			const double Start = MockWorld().Time;
			LastSpot = Hero->GetActorLocation();
			LastProgress = Start;
			FightRoom = INDEX_NONE;
			Hint = INDEX_NONE;
			const TArray<FDungeonNode>& Nodes = Gen()->GetNodes();
			int32 BossNode = INDEX_NONE;
			int32 Locks = 0;
			for (int32 i = 0; i < Nodes.Num(); ++i)
			{
				BossNode = Nodes[i].Type == ERoomType::Boss ? i : BossNode;
				Locks += Nodes[i].bLocked ? 1 : 0;
			}
			if (BossNode == INDEX_NONE)
			{
				Report(TEXT("no boss room"));
				return false;
			}
			const int32 KillsBefore = GM->Run().Kills;
			bool bUsedExit = false;
			while (true)
			{
				Inspect();
				if (GM->IsFading() || GM->bTransitionPending)
				{
					Hold(EDelveAction::MoveForward, false);
					Frame();
					if (GM->IsInTown() || GM->GetFloor() != FloorAtStart) break;
					continue;
				}
				if (Hero->IsDead())
				{
					Hold(EDelveAction::MoveForward, false);
					Frame();
					if (GM->IsInTown()) break;
					continue;
				}
				if (GM->IsInTown() || GM->GetFloor() != FloorAtStart) break;
				const double Now = MockWorld().Time;
				if (Now - Start > TimeLimit)
				{
					Report(TEXT("ran out of time"));
					return false;
				}
				const int32 Cur = HeroRoom();
				if (Cur == INDEX_NONE)
				{
					Report(TEXT("the hero is outside every room"));
					return false;
				}
				NoteProgress();
				if (Now >= NextTrail) { NextTrail = Now + 1.0; Trail.emplace_back(Hero->GetActorLocation(), LastStep); if (Trail.size() > 8) Trail.pop_front(); }

				if (InCombat(Cur))
				{
					Fight(Cur, bHonest);
					if (Now - FightStart > 240.0)
					{
						Report(FString::Printf(TEXT("the fight in room %d never ends (%d alive, %d still to come)"), Cur, RoomAt(Cur)->GetAliveCount(), RoomAt(Cur)->QueuedSpawns.Num()));
						return false;
					}
					LastProgress = Now;
					Errand = FErrand();   // a fight interrupts whatever we were doing; choose again after
					Frame();
					continue;
				}
				FightRoom = INDEX_NONE;

				// Keep to one errand until it's done (or it has taken far too long), so the bot never dithers
				// between two goals at a doorway.
				if (!ErrandDone() && (Now - Errand.Since > 240.0 || Now - LastProgress > 20.0))
				{
					Report(FString::Printf(TEXT("%s on an errand in room %d"), Now - LastProgress > 20.0 ? TEXT("stood still for 20 s") : TEXT("4 minutes"), Errand.Room));
					DebugStuck(Cur);
					return false;
				}
				if (ErrandDone())
				{
					Errand = FErrand();
					if (!PickErrand(Cur, BossNode, bDescend))
					{
						Report(RoomAt(BossNode)->IsCleared() ? FString(bDescend ? TEXT("the boss is dead but there are no stairs to reach") : TEXT("the boss is dead but there's no portal to reach"))
							: FString(TEXT("nothing left to do but the boss is out of reach")));
						return false;
					}
					Errand.Since = Now;
				}

				const float Left = WalkTo(Errand.Goal, Errand.Room, Errand.Arrive);
				if (Left <= Errand.Arrive && HeroRoom() == Errand.Room)
				{
					ADungeonDoor* UseDoor = Errand.Door.Get();
					ADungeonInteractable* UseThing = Errand.Thing.Get();
					if (UseDoor && Hero->InteractDoor.Get() == UseDoor)
					{
						Press(EDelveAction::Interact);
						++GatesOpened;
						Errand.bActed = true;
					}
					else if (UseThing && Hero->InteractThing.Get() == UseThing)
					{
						Press(EDelveAction::Interact);
						Errand.bActed = true;
						Tried.insert(UseThing);
						Totals.Chests += UseThing->GetKind() == EInteractKind::Chest ? 1 : 0;
						Totals.Mimics += UseThing->GetKind() == EInteractKind::Chest && UseThing->bMimic ? 1 : 0;
						Totals.Shrines += UseThing->GetKind() == EInteractKind::Shrine ? 1 : 0;
						if (UseThing->GetKind() == EInteractKind::Stairs || UseThing->GetKind() == EInteractKind::Portal)
						{
							CheckFloorDone(Locks, KillsBefore);
							CheckStairways();
							bUsedExit = true;
							HaulAtExit = Hero->GetHaulGold();
						}
					}
					else if (UseDoor || UseThing)
					{
						// Standing there, but it isn't what Interact would use: closer.
						Errand.Goal = UseDoor ? UseDoor->GetActorLocation() : UseThing->GetActorLocation();
						Errand.Arrive = FMath::Max(0.f, Errand.Arrive - 20.f);
					}
				}
				Frame();
			}
			Hold(EDelveAction::MoveForward, false);
			return bUsedExit && !Hero->IsDead();
		}

		// Before taking the way out: the whole floor was done, as a player clearing it would find it.
		// The slain boss left two stairways: one per route, each built for (and named after) where it leads.
		void CheckStairways()
		{
			const int32 F = GM->GetFloor();
			int32 Count[DelveStairs::NumRoutes] = {};
			int32 Others = 0;
			for (TActorIterator<ADungeonInteractable> It(nullptr); It; ++It)
			{
				if (It->GetKind() != EInteractKind::Stairs) continue;
				const int32 R = It->GetStairsRouteIndex();
				if (R < 0 || R >= DelveStairs::NumRoutes) { ++Others; continue; }
				++Count[R];
				const DelveStairs::FRoute& Route = GM->GetStairsRoute(R);
				CHECK(It->GetStairsRoute().Theme == Route.Theme && It->GetStairsRoute().BossId == Route.BossId, "floor %d: stairway %d leads where the game mode says", F, R);
				CHECK(It->GetDisplayName() == DelveStairs::StairsName(Route.Theme) && It->GetSubLabel().Num() == 2, "floor %d: stairway %d is named for its floor and carries an omen", F, R);
				CHECK(It->GetPrompt(Hero).Contains(EnemyCatalog::Themes()[Route.Theme].Name), "floor %d: stairway %d's prompt names its floor", F, R);
				CHECK(Gen()->RoomIndexAt(It->GetActorLocation()) != INDEX_NONE, "floor %d: stairway %d stands in a room", F, R);
			}
			CHECK(Count[0] == 1 && Count[1] == 1 && Others == 0, "floor %d: one of each stairway (%d, %d, plus %d plain)", F, Count[0], Count[1], Others);
			const DelveStairs::FRoute& A = GM->GetStairsRoute(0);
			const DelveStairs::FRoute& B = GM->GetStairsRoute(1);
			CHECK(A.BossId != B.BossId && A.BossId != GM->GetBossId() && B.BossId != GM->GetBossId(), "floor %d: the stairways lead to two different, new bosses", F);
			CHECK(A.Theme != B.Theme && A.Theme != GM->GetThemeIndex() && B.Theme != GM->GetThemeIndex(), "floor %d: two different themes, neither this floor's (%d, %d, here %d)", F, A.Theme, B.Theme, GM->GetThemeIndex());
		}

		void CheckFloorDone(int32 Locks, int32 KillsBefore)
		{
			const TArray<FDungeonNode>& Nodes = Gen()->GetNodes();
			const int32 F = GM->GetFloor();
			int32 Open = 0;
			for (int32 i = 0; i < Nodes.Num(); ++i)
			{
				const ADungeonRoom* R = Nodes[i].Room.Get();
				if (!R || Nodes[i].Type == ERoomType::Hidden) continue;
				CHECK(R->IsVisited() && R->IsCleared(), "floor %d: room %d was never %s", F, i, R->IsVisited() ? "cleared" : "reached");
				CHECK(!Nodes[i].DoorToParent.IsValid() || !Nodes[i].DoorToParent->IsLocked(), "floor %d: the gate into room %d is still sealed", F, i);
				Open += Nodes[i].bLocked && Nodes[i].DoorToParent.IsValid() && !Nodes[i].DoorToParent->IsLocked() ? 1 : 0;
				CHECK(R->GetAliveCount() == 0 && R->GetSecretAliveCount() == 0, "floor %d: room %d is clear but counts %d monsters alive", F, i, R->GetAliveCount() + R->GetSecretAliveCount());
			}
			CHECK(Open == Locks && GatesOpened >= Locks, "floor %d: %d of %d gates unsealed", F, Open, Locks);
			CHECK(Hero->GetKeys().Num() == 0, "floor %d: %d key(s) left over with no gate to open", F, Hero->GetKeys().Num());
			int32 KeysLying = 0;
			for (TActorIterator<ADungeonPickup> It(nullptr); It; ++It) KeysLying += It->GetPickupType() == EPickupType::Key ? 1 : 0;
			CHECK(KeysLying == 0, "floor %d: %d key(s) still on the floor", F, KeysLying);
			CHECK(GM->Run().Kills > KillsBefore, "floor %d: the expedition counted no kills", F);
			for (TActorIterator<ADungeonEnemy> It(nullptr); It; ++It)
			{
				CHECK(It->IsDying(), "floor %d: %s is still alive in room %d after the floor was cleared", F, *It->GetDisplayName(), It->GetRoom() ? It->GetRoom()->GetNodeIndex() : -1);
			}
			Totals.Gates += Open;
		}
	};

	// ---- The world, and whole expeditions ------------------------------------------------------

	// Builds the game as Unreal would at launch (minus audio): the game mode's world (town, dungeon
	// generator), then the hero, whose BeginPlay hands it to the game mode (starter kit, into town).
	void Setup()
	{
		MockEndWorld();
		MockWorld().bLive = true;
		MockWorld().CanMove = CanMove;
		MockWorld().GroundZ = GroundZ;
		Totals = FTotals();
		LedgeRefusals = 0;
		GM = new ADungeonGameMode();
		UWorld::MockGameMode = GM;
		MockAddToWorld(GM, false);
		GM->LoadSettings();
		GM->SpawnWorld();
		GM->ApplyGraphics();
		PC = new APlayerController();
		Hero = new ADungeonCharacter();
		Hero->MockController = PC;
		UGameplayStatics::MockPlayerPawn = Hero;
		MockAddToWorld(Hero);
	}

	void Teardown()
	{
		MockEndWorld();
		UGameplayStatics::MockPlayerPawn = nullptr;
		UWorld::MockGameMode = nullptr;
		GM = nullptr;
		Hero = nullptr;
		PC = nullptr;
	}

	// Frames until the floor change (or homecoming) behind the fade has finished.
	void WaitForFade()
	{
		for (int32 i = 0; i < 600 && (GM->IsFading() || GM->bTransitionPending); ++i) FBot::Frame();
	}

	struct FPlan
	{
		int32 StartFloor = 1;
		std::vector<int32> Themes;   // one per floor, no two in a row the same
		bool bHonest = false;        // god mode off, starting kit closer to the floor: dying is allowed
	};

	// One expedition: in at the gate, down floor by floor, home through the portal (or carried home dead).
	void RunExpedition(const FPlan& Plan)
	{
		CHECK(GM->IsInTown() && Hero->IsInTown(), "an expedition starts in town");
		const int32 Floors = static_cast<int32>(Plan.Themes.size());
		GM->UpcomingTheme = Plan.StartFloor > 1 ? (Plan.Themes[0] + 1) % EnemyCatalog::Themes().Num() : Plan.Themes[0];
		GM->EnterDungeon();
		WaitForFade();
		CHECK(!GM->IsInTown() && !Hero->IsInTown() && GM->GetFloor() == 1, "through the gate onto floor 1 (floor %d)", GM->GetFloor());
		if (Plan.StartFloor > 1)
		{
			// (Floor 1 was given a different theme above, as the game never repeats one floor to the next.)
			GM->UpcomingTheme = Plan.Themes[0];
			GM->DebugJumpToFloor(Plan.StartFloor);   // the debug console's DelveFloor
		}
		const int32 GoldAtStart = Hero->Gold;
		for (int32 f = 0; f < Floors; ++f)
		{
			const int32 Floor = GM->GetFloor();
			CHECK(Floor == Plan.StartFloor + f, "on floor %d, expected %d", Floor, Plan.StartFloor + f);
			CHECK(GM->GetThemeIndex() == Plan.Themes[f], "floor %d is themed %d, asked for %d", Floor, GM->GetThemeIndex(), Plan.Themes[f]);
			CHECK(Gen()->GetNodes().Num() >= 21, "floor %d has %d rooms", Floor, Gen()->GetNodes().Num());
			Totals.Themes.insert(GM->GetThemeIndex());
			Totals.Depths.insert(Floor);
			for (const FDungeonNode& Node : Gen()->GetNodes())
			{
				const ADungeonRoom* Room = Node.Room.Get();
				if (!Room || Room->GetLevels().IsEmpty()) continue;
				++Totals.LevelRooms;
				Totals.Balconies += Room->GetLevels().Count(DelveLevels::EKind::Balcony);
				Totals.Pits += Room->GetLevels().Count(DelveLevels::EKind::Pit);
				// The floor's collision has a hole over every pit (you can walk down into it) and nowhere else.
				const FVector2D Heart = Node.Heart;
				auto Solid = [](const FVector2D& P) { for (const DelveLevels::FFloorBox& B : Gen()->FloorBoxes) if (B.Contains(P)) return true; return false; };
				for (const DelveLevels::FRect& Pit : Room->GetLevels().Holes())
					for (int32 a = -4; a <= 4; ++a)
						for (int32 b = -4; b <= 4; ++b)
						{
							const FVector2D In = Heart + Pit.At(Pit.HU * a / 4.6f, Pit.HV * b / 4.6f), Out = Heart + Pit.At((Pit.HU + 15.f) * (a / 4.f), (Pit.HV + 15.f) * (b / 4.f));
							CHECK(!Solid(In), "floor %d: the floor's collision covers a pit at (%.0f, %.0f)", Floor, In.X, In.Y);
							if (FMath::Abs(a) == 4 || FMath::Abs(b) == 4) CHECK(Solid(Out), "floor %d: a hole in the floor's collision beside a pit at (%.0f, %.0f)", Floor, Out.X, Out.Y);
						}
			}
			// Kitted for the depth with the debug console's DelveGear.
			Hero->DelveGear(Dungeon::FloorItemLevel(Floor) + (Plan.bHonest ? 1 : 6));
			Hero->bDebugGod = !Plan.bHonest;
			Hero->Draughts = FMath::Max(Hero->Draughts, 3);
			const bool bDescend = f + 1 < Floors;
			// Down alternate stairways, the plan's next theme put on whichever one is taken (as if the dungeon had
			// rolled it), so every theme still gets played.
			const int32 Stairway = Totals.Descents % DelveStairs::NumRoutes;
			DelveStairs::FRoute Taken;
			if (bDescend)
			{
				DelveStairs::FRoute& Route = GM->StairsRoutes[Stairway];
				if (GM->StairsRoutes[1 - Stairway].Theme == Plan.Themes[f + 1])
				{
					Swap(GM->StairsRoutes[0].Theme, GM->StairsRoutes[1].Theme);
				}
				Route.Theme = Plan.Themes[f + 1];
				Taken = Route;
			}
			const int32 KillsBefore = GM->Run().Kills;
			const int32 RoomsBefore = GM->Run().RoomsCleared;
			FBot Bot;
			Bot.Stairway = Stairway;
			const bool bDone = Bot.PlayFloor(bDescend, Plan.bHonest, 3600.0);
			Totals.Kills += GM->Run().Kills - KillsBefore;
			Totals.Rooms += GM->Run().RoomsCleared - RoomsBefore;
			if (Hero->IsDead() || (GM->IsInTown() && GM->GetLastRun().bDied))
			{
				// Carried home: haul lost, awake at the inn.
				for (int32 i = 0; i < 900 && !GM->IsInTown(); ++i) FBot::Frame();
				WaitForFade();
				++Totals.Deaths;
				CHECK(GM->IsInTown() && Hero->IsInTown() && !Hero->IsDead(), "after dying on floor %d: back in town and awake", Floor);
				CHECK(GM->GetLastRun().bDied && Hero->GetHaulGold() == 0 && Hero->Gold == GoldAtStart, "the haul is lost (gold %d, was %d)", Hero->Gold, GoldAtStart);
				CHECK(Hero->GetHealth() == Hero->GetMaxHealth(), "and healed");
				return;
			}
			if (!bDone)
			{
				++Totals.SoftLocks;
				CHECK(false, "floor %d (%s, seed run) could not be finished: %s", Floor, *GM->GetThemeName(), Bot.Stuck.c_str());
				GM->ReturnToTown(false);   // abandon the expedition so the next one starts clean
				WaitForFade();
				return;
			}
			++Totals.Floors;
			++Totals.Bosses;
			const int32 HaulGold = Bot.HaulAtExit;
			WaitForFade();
			if (bDescend)
			{
				++Totals.Descents;
				++Totals.ByStairway[Stairway];
				CHECK(!GM->IsInTown() && GM->GetFloor() == Floor + 1, "the stairs lead to floor %d (now %d)", Floor + 1, GM->GetFloor());
				CHECK(GM->GetThemeIndex() == Taken.Theme && GM->GetBossId() == Taken.BossId, "stairway %d leads to its floor and boss (theme %d boss %d, expected %d and %d)",
					Stairway, GM->GetThemeIndex(), GM->GetBossId(), Taken.Theme, Taken.BossId);
				CHECK(Hero->GetKeys().Num() == 0, "keys don't follow you down");
				CHECK(Gen()->RoomIndexAt(Hero->GetActorLocation()) == 0, "you arrive in the entrance room");
			}
			else
			{
				++Totals.PortalsHome;
				CHECK(GM->IsInTown() && Hero->IsInTown(), "the portal leads home");
				CHECK(!GM->GetLastRun().bDied && GM->GetLastRun().FloorsDescended == Floors - 1, "the expedition summary: survived, %d floors descended", GM->GetLastRun().FloorsDescended);
				CHECK(Hero->Gold == GoldAtStart + HaulGold && Hero->GetHaulGold() == 0, "the haul's gold is banked (%d, expected %d)", Hero->Gold, GoldAtStart + HaulGold);
				int32 Unbanked = 0;
				for (const FItemData& Item : Hero->Pack) Unbanked += Item.bUnbanked ? 1 : 0;
				CHECK(Unbanked == 0, "every hauled item is banked (%d not)", Unbanked);
				CHECK(Gen()->GetNodes().Num() == 0, "the dungeon is gone");
				int32 Left = 0;
				for (TActorIterator<AActor> It(nullptr); It; ++It) Left += dynamic_cast<ADungeonRoom*>(*It) || dynamic_cast<ADungeonEnemy*>(*It) || dynamic_cast<ADungeonDoor*>(*It) ? 1 : 0;
				CHECK(Left == 0, "nothing of the dungeon is left in the world (%d actors)", Left);
			}
		}
	}

	// Themes for a run of floors: each floor a different theme from the last, cycling from First.
	std::vector<int32> Themes(int32 First, int32 Count)
	{
		const int32 N = EnemyCatalog::Themes().Num();
		std::vector<int32> Out;
		for (int32 i = 0; i < Count; ++i) Out.push_back((First + i * (N > 2 ? 3 : 1)) % N);
		return Out;
	}
}

namespace FloorBot
{
	// How much of each room counts as "well inside" (where it wakes, seals and fights): measured on a 25 cm
	// grid, for every room of Floors built floors. Returns the rooms with less than MinArea square metres.
	struct FWakeSurvey { int32 Rooms = 0, None = 0, Tiny = 0; float Smallest = 1e9f; std::map<std::string, int32> TinyBySetPiece; };
	float WakeArea(const ADungeonRoom* R, double Step = 25.0)
	{
		double MinX = 1e30, MinY = 1e30, MaxX = -1e30, MaxY = -1e30;
		for (const FVector2D& P : R->GetOutline()) { MinX = FMath::Min(MinX, P.X); MaxX = FMath::Max(MaxX, P.X); MinY = FMath::Min(MinY, P.Y); MaxY = FMath::Max(MaxY, P.Y); }
		int32 Count = 0;
		for (double X = MinX; X <= MaxX; X += Step)
			for (double Y = MinY; Y <= MaxY; Y += Step)
				Count += R->IsWellInside(R->GetActorLocation() + FVector(X, Y, 0.0)) ? 1 : 0;
		return static_cast<float>(Count * Step * Step / 1e4);
	}
	FWakeSurvey SurveyWake(int32 Floors, float MinArea, double Step = 25.0)
	{
		FWakeSurvey Out;
		GM->UpcomingTheme = 0;
		GM->EnterDungeon();
		WaitForFade();
		for (int32 f = 0; f < Floors; ++f)
		{
			GM->DebugJumpToFloor(1 + f % 30);
			const TArray<FDungeonNode>& Nodes = Gen()->GetNodes();
			for (int32 i = 0; i < Nodes.Num(); ++i)
			{
				const ADungeonRoom* R = Nodes[i].Room.Get();
				if (!R || Nodes[i].Type == ERoomType::Hidden) continue;
				const float Area = WakeArea(R, Step);
				++Out.Rooms;
				Out.None += Area <= 0.f ? 1 : 0;
				Out.Tiny += Area < MinArea ? 1 : 0;
				Out.Smallest = FMath::Min(Out.Smallest, Area);
				if (Area < MinArea)
				{
					++Out.TinyBySetPiece[DelveProps::SetPieceName(R->SetPiece)];
					if (getenv("DELVE_BOT_DEBUG"))
					{
						// What shrinks it: the walls and doorways alone, or the props too?
						int32 Shape = 0, NoGaps = 0;
						double MinX = 1e30, MinY = 1e30, MaxX = -1e30, MaxY = -1e30;
						for (const FVector2D& P : R->GetOutline()) { MinX = FMath::Min(MinX, P.X); MaxX = FMath::Max(MaxX, P.X); MinY = FMath::Min(MinY, P.Y); MaxY = FMath::Max(MaxY, P.Y); }
						const TArray<FVector2D>& O = R->GetNav().GetOutline();
						for (double X = MinX; X <= MaxX; X += 25.0)
							for (double Y = MinY; Y <= MaxY; Y += 25.0)
							{
								const FVector2D P(X, Y);
								NoGaps += R->GetNav().CanStand(P, 200.f) ? 1 : 0;
								if (!FDelveNav::PointInPolygon(P, O)) continue;
								bool bOk = true;
								for (int32 k = 0; k < O.Num() && bOk; ++k) bOk = FDelveNav::PointSegmentDistance(P, O[k], O[(k + 1) % O.Num()]) >= 200.f;
								for (const FRoomWallGap& Gap : R->GetGaps()) bOk = bOk && FVector2D::Distance(P, (Gap.A + Gap.B) * 0.5) >= 420.0;
								Shape += bOk ? 1 : 0;
							}
						std::printf("      floor %d room %d (%s, %s): wakes on %.2f m2; %.1f m2 if props didn't count; %.1f m2 2 m clear of walls and props ignoring doorways; area %.0f m2, %d doorways, %d props\n",
							GM->GetFloor(), i, DelveProps::SetPieceName(R->SetPiece), Nodes[i].Type == ERoomType::Boss ? "boss" : Nodes[i].Type == ERoomType::Start ? "start" : "room", Area, Shape * 0.0625f, NoGaps * 0.0625f,
							R->GetShape().Area / 1e4f, R->GetGaps().Num(), R->GetNav().GetObstacles().Num());
					}
				}
			}
		}
		GM->ReturnToTown(false);
		WaitForFade();
		return Out;
	}
}
