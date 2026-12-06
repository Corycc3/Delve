// Delve logic tests: the game's real C++ (generator, items, scaling, echo drops, catalogue, settings,
// run stats) compiled against a stand-in for the engine and checked across thousands of floors.
// Build and run with:  python3 run_tests.py        (dump floors for the maps: run_tests.py --dump)

#include <future>
#include <array>
#include <sstream>
#include <chrono>
#define private public
#define protected public
#include "DungeonGenerator.h"
#include "DungeonRoom.h"
#include "DelveAudio.h"
#include "DelveThemeScore.h"
#include "DungeonGameMode.h"
#include "DungeonCharacter.h"
#include "DungeonCharacterShared.h"
#include "DelveSettings.h"
#include "EnemyCatalog.h"
#include "DungeonTypes.h"
#include "DelveNav.h"
#include "DelveFloorPlan.h"
#include "DelveKeys.h"
#include "DelveTelegraph.h"
#include "DelveMoves.h"
#include "DelveTrade.h"
#include "DelveIcons.h"
#include "DelveElements.h"
#include "DelveNatives.h"
#include "DelveSounds.h"
#include "DelveSurfaces.h"
#include "DelveRoomProps.h"
#include "DelveSaveGame.h"
#include "DungeonDoor.h"
#include "DelveTown.h"
#include "DungeonInteractable.h"
#include "DelveTownKit.h"
#include "DelveModels.h"
#include "DelveLockOn.h"
#include "DelveEnchanter.h"
#include "DelveStairs.h"
#include "DelveRemains.h"
#include "DungeonRoomShared.h"
#include "DungeonEnemy.h"
#include "DungeonPickup.h"
#undef private
#undef protected

#include <cstdio>
#include <set>
#include <map>
#include <string>
#include <functional>
#include <chrono>
#include <queue>
#include <cstdlib>

static int GChecks = 0, GFailures = 0;
static std::map<std::string, int> GFailuresByTest;
static std::string GCurrent;

#define CHECK(cond, ...) do { ++GChecks; if (!(cond)) { ++GFailures; if (GFailuresByTest[GCurrent]++ < 5) { std::printf("  FAIL %s: ", GCurrent.c_str()); std::printf(__VA_ARGS__); std::printf("   [%s]\n", #cond); } } } while (0)

#include "floor_bot.h"

static void Run(const char* Name, const std::function<void()>& Fn)
{
	// DELVE_ONLY="Ceilings,The town" runs just those.
	if (const char* Only = getenv("DELVE_ONLY"))
	{
		const std::string List = std::string(",") + Only + ",";
		if (List.find(std::string(",") + Name + ",") == std::string::npos) return;
	}
	GCurrent = Name;
	const int Before = GFailures;
	Fn();
	std::printf("%s %s\n", GFailures == Before ? "  ok  " : "  FAIL", Name);
}

// ---------------------------------------------------------------------------------------------
// The generator's floor-building steps, exactly as ADungeonGenerator::Generate runs them (minus
// spawning actors).

static ADungeonGenerator* GGen = nullptr;

static int32 BuildFloorLayout(int32 Floor, int32 Seed)
{
	if (!GGen) GGen = new ADungeonGenerator();
	ADungeonGenerator& G = *GGen;
	G.Floor = Floor;
	G.ThemeIndex = 0;
	G.BossDefId = 0;
	FRandomStream Rng(Seed);
	const int32 TargetRooms = Rng.RandRange(21, 31);
	G.PlanFloor(Rng, TargetRooms);
	G.ChooseBossAndLocks(Rng);
	G.PlaceKeys(Rng);
	G.ChooseSpecialRooms(Rng);
	G.ChooseSecrets(Rng);
	return TargetRooms;
}


// ---------------------------------------------------------------------------------------------
// Room shapes (the floor plan): every room a sensible, fightable shape; rooms sharing walls without
// overlapping; doorways on straight wall both rooms share; every doorway reachable inside its room.

static double SegDist(const FVector2D& P, const FVector2D& A, const FVector2D& B) { return FDelveNav::PointSegmentDistance(P, A, B); }

struct FShapeStats
{
	int32 MinWalls = 99, MaxWalls = 0, Rooms = 0, Shaped = 0;
	float MinArea = 1e9f, MaxArea = 0.f;
	double Shared = 0.0, Perimeter = 0.0;
	std::vector<int> Walls;
};
static FShapeStats GShapeStats;

static void CheckShapes(int32 Floor, int32 Seed)
{
	const TArray<FDungeonNode>& N = GGen->Nodes;
	FShapeStats& St = GShapeStats;
	for (int32 i = 0; i < N.Num(); ++i)
	{
		const FDungeonNode& Node = N[i];
		const TArray<FVector2D>& O = Node.Outline;
		const float Area = FFloorPlan::PolygonArea(O);
		CHECK(O.Num() >= 3 && FFloorPlan::IsSimple(O) && Area > 0.f, "floor %d seed %d: room %d's outline is broken", Floor, Seed, i);
		CHECK(FFloorPlan::PointInPolygon(Node.Heart, O), "floor %d seed %d: room %d's heart is outside it", Floor, Seed, i);
		// The floor's triangles cover the room exactly.
		double TriArea = 0.0;
		for (int32 t = 0; t + 2 < Node.Triangles.Num(); t += 3)
		{
			TriArea += FFloorPlan::PolygonArea({ O[Node.Triangles[t]], O[Node.Triangles[t + 1]], O[Node.Triangles[t + 2]] });
		}
		CHECK(FMath::Abs(TriArea - Area) < Area * 0.005, "floor %d seed %d: room %d's floor triangles cover %.0f of %.0f", Floor, Seed, i, TriArea, Area);
		if (Node.Type == ERoomType::Hidden) continue;

		FPlanRoom R;
		R.Outline = O;
		R.Soft = Node.Soft;
		const int32 Walls = FFloorPlan::ShownWalls(R);
		double Span = 0.0;
		for (const FVector2D& A : O) for (const FVector2D& B : O) Span = FMath::Max(Span, FVector2D::Distance(A, B));
		CHECK(Walls >= 3 && Walls <= 16 && O.Num() <= 48, "floor %d seed %d: room %d has %d walls (%d corners)", Floor, Seed, i, Walls, O.Num());
		CHECK(Area >= 2.0e6f * 0.98f && Area <= 1.5e7f * 1.02f, "floor %d seed %d: room %d is %.0f m2", Floor, Seed, i, Area / 1e4f);
		CHECK(Span <= 5200.0 * 1.01, "floor %d seed %d: room %d is %.0f m across", Floor, Seed, i, Span / 100.0);
		St.MinWalls = FMath::Min(St.MinWalls, Walls); St.MaxWalls = FMath::Max(St.MaxWalls, Walls);
		St.MinArea = FMath::Min(St.MinArea, Area / 1e4f); St.MaxArea = FMath::Max(St.MaxArea, Area / 1e4f);
		St.Walls.push_back(Walls);
		++St.Rooms;
		bool bShaped = Walls != O.Num();
		for (int32 k = 0; k < O.Num() && !bShaped; ++k)
		{
			const FVector2D V1 = O[(k + O.Num() - 1) % O.Num()] - O[k], V2 = O[(k + 1) % O.Num()] - O[k];
			bShaped |= V1.X * V2.Y - V1.Y * V2.X > 0.0;    // an inward corner
		}
		St.Shaped += bShaped ? 1 : 0;

		// No two rooms overlap: the middle of every floor triangle is in this room and no other.
		for (int32 t = 0; t + 2 < Node.Triangles.Num(); t += 3)
		{
			const FVector2D C = (O[Node.Triangles[t]] + O[Node.Triangles[t + 1]] + O[Node.Triangles[t + 2]]) * (1.0 / 3.0);
			if (FMath::Abs(FFloorPlan::PolygonArea({ O[Node.Triangles[t]], O[Node.Triangles[t + 1]], O[Node.Triangles[t + 2]] })) < 100.f)
			{
				continue;   // a sliver along a straight wall (its middle is on the wall)
			}
			for (int32 j = 0; j < N.Num(); ++j)
			{
				if (j != i && FFloorPlan::PointInPolygon(C, N[j].Outline))
				{
					CHECK(false, "floor %d seed %d: rooms %d and %d overlap", Floor, Seed, i, j);
					break;
				}
			}
		}
		double Perim = 0.0, Shared = 0.0;
		for (int32 k = 0; k < O.Num(); ++k) Perim += FVector2D::Distance(O[k], O[(k + 1) % O.Num()]);
		for (int32 j = 0; j < N.Num(); ++j)
		{
			if (j == i) continue;
			for (const auto& Seg : FFloorPlan::SharedSegments(O, N[j].Outline)) Shared += FVector2D::Distance(Seg.Key, Seg.Value);
		}
		St.Shared += Shared;
		St.Perimeter += Perim;

		// The doorway from the parent: on one straight edge of both rooms, with both rooms either side.
		if (Node.Parent != INDEX_NONE)
		{
			const FVector2D Along(-Node.DoorDir.Y, Node.DoorDir.X);
			const FVector2D GA = Node.DoorMid - Along * 210.0, GB = Node.DoorMid + Along * 210.0;
			for (int32 Side : { i, Node.Parent })
			{
				const TArray<FVector2D>& S = N[Side].Outline;
				bool bOnEdge = false;
				for (int32 e = 0; e < S.Num(); ++e) bOnEdge |= SegDist(GA, S[e], S[(e + 1) % S.Num()]) < 2.0 && SegDist(GB, S[e], S[(e + 1) % S.Num()]) < 2.0;
				CHECK(bOnEdge, "floor %d seed %d: doorway into room %d isn't on a straight wall of room %d", Floor, Seed, i, Side);
			}
			CHECK(FFloorPlan::PointInPolygon(Node.DoorMid + Node.DoorDir * 60.0, O), "floor %d seed %d: doorway into room %d opens the wrong way", Floor, Seed, i);
			CHECK(FFloorPlan::PointInPolygon(Node.DoorMid - Node.DoorDir * 60.0, N[Node.Parent].Outline), "floor %d seed %d: doorway into room %d doesn't come from its parent", Floor, Seed, i);
		}

		// Inside the walls (as the room builds its nav), a big monster gets from the middle to every doorway.
		FDelveNav Nav;
		Nav.SetOutline(FFloorPlan::Inset(O, 30.f));
		TArray<FVector2D> Path;
		auto Reach = [&](const FVector2D& Inside)
		{
			CHECK(Nav.FindPath(Node.Heart, Inside, 110.f, Path), "floor %d seed %d: room %d: can't get from the middle to a doorway", Floor, Seed, i);
		};
		if (Node.Parent != INDEX_NONE) Reach(Node.DoorMid + Node.DoorDir * 150.0);
		for (int32 C : Node.Children) Reach(N[C].DoorMid - N[C].DoorDir * 150.0);
	}
}

static void TestGenerator()
{
	const int32 Floors[] = { 1, 2, 3, 5, 8, 12, 18, 25, 40, 80 };
	GShapeStats = FShapeStats();
	int32 Total = 0;
	std::map<int, int> SecretKinds;
	int32 HiddenRooms = 0, Treasures = 0, Shrines = 0;
	for (int32 Floor : Floors)
	{
		for (int32 Seed = 1; Seed <= 150; ++Seed)
		{
			const int32 Target = BuildFloorLayout(Floor, Seed * 7919 + Floor);
			const TArray<FDungeonNode>& N = GGen->Nodes;
			++Total;
			int32 Regular = 0;
			for (const FDungeonNode& Node : N) Regular += Node.Type != ERoomType::Hidden ? 1 : 0;

			// Size and shape.
			// (Knocking rooms together can fall a little short, leaving a room or two more than asked for.)
			CHECK(Regular >= Target && Regular <= Target + 6, "floor %d seed %d: %d rooms, wanted %d", Floor, Seed, Regular, Target);
			CHECK(Target >= 21 && Target <= 31, "target %d", Target);
			CHECK(N[0].Type == ERoomType::Start && N[0].Parent == INDEX_NONE, "start room is room 0");
			for (int32 i = 0; i < N.Num(); ++i)
			{
				const FDungeonNode& Node = N[i];
				if (i == 0) continue;
				const FDungeonNode& P = N[Node.Parent];
				CHECK(Node.Parent < i, "room %d listed before its parent", i);
				CHECK(Node.Depth == P.Depth + 1, "room %d depth", i);
				const bool bListed = P.Children.Contains(i);
				CHECK(bListed == (Node.Type != ERoomType::Hidden), "room %d: child lists out of step with parents", i);
			}
			CheckShapes(Floor, Seed);

			// The boss: exactly one, in a deepest room, a dead end, behind a key.
			int32 Bosses = 0, MaxDepth = 0;
			for (const FDungeonNode& Node : N) if (Node.Type != ERoomType::Hidden) MaxDepth = FMath::Max(MaxDepth, Node.Depth);
			for (int32 i = 0; i < N.Num(); ++i)
			{
				if (N[i].Type != ERoomType::Boss) continue;
				++Bosses;
				CHECK(N[i].Depth == MaxDepth, "floor %d seed %d: boss at depth %d, deepest is %d", Floor, Seed, N[i].Depth, MaxDepth);
				CHECK(FFloorPlan::PolygonArea(N[i].Outline) >= 6.0e6f, "floor %d seed %d: boss arena only %.0f m2", Floor, Seed, FFloorPlan::PolygonArea(N[i].Outline) / 1e4f);
				CHECK(N[i].Children.Num() == 0, "boss room has rooms beyond it");
				CHECK(N[i].bLocked && N[i].LockKey != INDEX_NONE, "boss room isn't locked");
			}
			CHECK(Bosses == 1, "floor %d seed %d: %d boss rooms", Floor, Seed, Bosses);

			// Locks and keys: one key per lock, colours never repeat, and a player can open every door.
			std::set<int> LockColours;
			int32 Locks = 0;
			std::map<int, int> KeyRoomOf;
			for (int32 i = 0; i < N.Num(); ++i)
			{
				for (int32 K : N[i].Keys)
				{
					CHECK(!KeyRoomOf.count(K), "floor %d seed %d: key %d placed twice", Floor, Seed, K);
					KeyRoomOf[K] = i;
				}
				if (!N[i].bLocked) continue;
				++Locks;
				CHECK(N[i].LockKey >= 0 && N[i].LockKey < Dungeon::NumKeyColors, "lock without a key colour");
				CHECK(LockColours.insert(N[i].LockKey).second, "floor %d seed %d: two doors share key colour %d", Floor, Seed, N[i].LockKey);
			}
			const int32 ExpectedLocks = FMath::Clamp(2 + Floor / 3, 2, 5) + 1;
			CHECK(Locks == ExpectedLocks, "floor %d seed %d: %d locks, expected %d", Floor, Seed, Locks, ExpectedLocks);
			CHECK((int)KeyRoomOf.size() == Locks, "floor %d seed %d: %d keys for %d locks", Floor, Seed, (int)KeyRoomOf.size(), Locks);
			// Play it: walk everywhere you can, pick up every key you reach, open doors you hold keys for.
			std::vector<bool> Reached(N.Num(), false), Opened(N.Num(), false);
			std::set<int> Held;
			bool bProgress = true;
			while (bProgress)
			{
				bProgress = false;
				std::vector<int> Stack = { 0 };
				while (!Stack.empty())
				{
					const int Cur = Stack.back(); Stack.pop_back();
					if (Reached[Cur]) continue;
					Reached[Cur] = true; bProgress = true;
					for (int32 K : N[Cur].Keys) Held.insert(K);
					for (int32 C : N[Cur].Children)
						if (!N[C].bLocked || Opened[C]) Stack.push_back(C);
				}
				for (int32 i = 0; i < N.Num(); ++i)
				{
					if (N[i].bLocked && !Opened[i] && Reached[N[i].Parent] && Held.count(N[i].LockKey))
					{
						Opened[i] = true; Held.erase(N[i].LockKey); bProgress = true;
						std::fill(Reached.begin(), Reached.end(), false);   // re-walk with the door open
						for (int32 j = 0; j < N.Num(); ++j) { /* keys already counted stay held */ }
					}
				}
				if (bProgress)
				{
					// Re-walk from scratch but don't re-add keys already used.
					std::set<int> Used;
					for (int32 j = 0; j < N.Num(); ++j) if (Opened[j]) Used.insert(N[j].LockKey);
					std::vector<bool> R2(N.Num(), false);
					std::vector<int> S2 = { 0 };
					while (!S2.empty())
					{
						const int Cur = S2.back(); S2.pop_back();
						if (R2[Cur]) continue;
						R2[Cur] = true;
						for (int32 K : N[Cur].Keys) if (!Used.count(K)) Held.insert(K);
						for (int32 C : N[Cur].Children) if (!N[C].bLocked || Opened[C]) S2.push_back(C);
					}
					bProgress = (R2 != Reached);
					Reached = R2;
				}
			}
			for (int32 i = 0; i < N.Num(); ++i)
			{
				if (N[i].Type == ERoomType::Hidden) continue;
				CHECK(Reached[i], "floor %d seed %d: room %d (%s) can't be reached", Floor, Seed, i, N[i].Type == ERoomType::Boss ? "boss" : "room");
			}

			// Special rooms: treasure and shrines are keyless dead ends at depth 2 or more.
			int32 T = 0, S = 0;
			for (const FDungeonNode& Node : N)
			{
				if (Node.Type == ERoomType::Treasure || Node.Type == ERoomType::Shrine)
				{
					CHECK(Node.Children.Num() == 0 && Node.Keys.Num() == 0 && Node.Depth >= 2, "special room isn't a keyless dead end");
				}
				T += Node.Type == ERoomType::Treasure;
				S += Node.Type == ERoomType::Shrine;
			}
			CHECK(T <= 2, "floor %d seed %d: %d treasure rooms", Floor, Seed, T);   // (none, now and then, if every dead end holds a key)
			CHECK(S <= 1, "%d shrines", S);
			Treasures += T; Shrines += S;

			// Secrets: at most four, only in ordinary rooms; at most one hidden chamber, beside its host.
			int32 Secrets = 0, Hidden = 0;
			for (int32 i = 0; i < N.Num(); ++i)
			{
				const FDungeonNode& Node = N[i];
				if (Node.Secret != ESecretKind::None)
				{
					++Secrets;
					++SecretKinds[(int)Node.Secret];
					CHECK(Node.Type == ERoomType::Normal, "secret in a special room");
					if (Node.Secret == ESecretKind::CrackedWall || Node.Secret == ESecretKind::HiddenEntrance)
					{
						// The gap sits on one straight outside wall, clear of doorways, with nothing behind it.
						bool bOnWall = false;
						for (int32 e = 0; e < Node.Outline.Num(); ++e)
						{
							const FVector2D& A = Node.Outline[e];
							const FVector2D& B = Node.Outline[(e + 1) % Node.Outline.Num()];
							bOnWall |= SegDist(Node.SecretA, A, B) < 2.0 && SegDist(Node.SecretB, A, B) < 2.0;
						}
						CHECK(bOnWall, "floor %d seed %d: room %d's secret wall isn't on its wall", Floor, Seed, i);
						const FVector2D Mid = (Node.SecretA + Node.SecretB) * 0.5;
						for (int32 j = 0; j < N.Num(); ++j)
						{
							if (j == i || N[j].Type == ERoomType::Hidden) continue;
							CHECK(!FFloorPlan::PointInPolygon(Mid + Node.SecretOut * 60.0, N[j].Outline), "floor %d seed %d: room %d's secret wall opens into room %d", Floor, Seed, i, j);
							if (N[j].Parent != INDEX_NONE)
								CHECK(FVector2D::Distance(N[j].DoorMid, Mid) > 500.0, "floor %d seed %d: secret wall next to a doorway", Floor, Seed);
						}
					}
				}
				if (Node.Type == ERoomType::Hidden)
				{
					++Hidden;
					CHECK(N[Node.Parent].Secret == ESecretKind::HiddenEntrance, "hidden chamber without an entrance");
					CHECK(FFloorPlan::SharedSegments(N[Node.Parent].Outline, Node.Outline).Num() == 1, "floor %d seed %d: hidden chamber isn't against its host's wall", Floor, Seed);
					CHECK(FFloorPlan::PointInPolygon((N[Node.Parent].SecretA + N[Node.Parent].SecretB) * 0.5 + N[Node.Parent].SecretOut * 60.0, Node.Outline), "hidden chamber isn't behind the secret wall");
				}
			}
			CHECK(Secrets <= 4, "%d secrets", Secrets);
			CHECK(Hidden <= 1, "%d hidden chambers", Hidden);
			HiddenRooms += Hidden;
		}
	}
	std::printf("        %d floors built: %.2f treasure rooms, %.2f shrines, %.2f hidden chambers per floor\n",
		Total, Treasures / (double)Total, Shrines / (double)Total, HiddenRooms / (double)Total);
	FShapeStats& St = GShapeStats;
	std::sort(St.Walls.begin(), St.Walls.end());
	std::printf("        rooms: %d-%d walls (median %d), %.0f-%.0f m2, %.0f%% of wall shared, %.0f%% with an inward corner or curve\n",
		St.MinWalls, St.MaxWalls, St.Walls.empty() ? 0 : St.Walls[St.Walls.size() / 2], St.MinArea, St.MaxArea,
		100.0 * St.Shared / FMath::Max(1.0, St.Perimeter), 100.0 * St.Shaped / FMath::Max(1, St.Rooms));
}

// ---------------------------------------------------------------------------------------------

static void TestItems()
{
	for (int32 Level = 0; Level < 160; ++Level)
	{
		CHECK(Dungeon::TierOf(Level) >= 0 && Dungeon::TierOf(Level) < Dungeon::NumTiers, "tier of %d", Level);
		CHECK(Dungeon::RatingOf(Level) >= 0, "rating of %d", Level);
		for (int32 s = 0; s < Dungeon::NumGearSlots; ++s)
		{
			const EGearSlot Slot = static_cast<EGearSlot>(s);
			for (int32 k = 0; k < 6; ++k)
			{
				const FItemData Item = Dungeon::RollItemForSlot(Slot, Level, 0.f);
				CHECK(!Item.IsEmpty() && Dungeon::FitsSlot(Item.Type, Slot), "slot %d level %d: rolled an item that doesn't fit", s, Level);
				CHECK(Item.Level == Level, "slot roll changed the level");
			}
		}
		for (int32 t = 1; t < Dungeon::NumItemTypes; ++t)
		{
			const EItemType Type = static_cast<EItemType>(t);
			// Jewellery rolls random bonus properties (which multiply the price), so compare plain items.
			FItemData A = Dungeon::MakeItem(Type, Level, 0.f);
			FItemData B = Dungeon::MakeItem(Type, Level + 1, 0.f);
			A.Properties.Reset(); B.Properties.Reset();
			CHECK(Dungeon::ItemValue(A) > 0, "type %d level %d has no value", t, Level);
			CHECK(Dungeon::ItemValue(B) >= Dungeon::ItemValue(A), "type %d: worth less at level %d than %d", t, Level + 1, Level);
			CHECK(Dungeon::TemperCost(A) > Dungeon::ItemValue(A), "type %d level %d: tempering cheaper than selling", t, Level);
		}
	}
	// Better gear means better stats.
	for (int32 Level = 0; Level < 150; Level += 3)
	{
		auto Kit = [](int32 L)
		{
			TArray<FItemData> E;
			E.SetNum(Dungeon::NumGearSlots);
			E[(int)EGearSlot::MainHand] = Dungeon::MakeItem(EItemType::Longsword, L, 0.f);
			E[(int)EGearSlot::OffHand] = Dungeon::MakeItem(EItemType::SmallShield, L, 0.f);
			E[(int)EGearSlot::Head] = Dungeon::MakeItem(EItemType::Helmet, L, 0.f);
			E[(int)EGearSlot::Body] = Dungeon::MakeItem(EItemType::PlateArmour, L, 0.f);
			E[(int)EGearSlot::Legs] = Dungeon::MakeItem(EItemType::PlateLegs, L, 0.f);
			return Dungeon::ComputeStats(E);
		};
		const FPlayerStats A = Kit(Level), B = Kit(Level + 3);
		CHECK(B.Damage > A.Damage && B.Armor > A.Armor && B.MaxHealth > A.MaxHealth, "level %d -> %d: stats didn't all improve", Level, Level + 3);
	}
}

static void TestCombatMaths()
{
	for (float Armor = 0.f; Armor < 2000.f; Armor += 17.f)
	{
		float Prev = -1.f;
		for (float Damage = 1.f; Damage < 4000.f; Damage *= 1.1f)
		{
			const float Taken = Dungeon::ApplyArmor(Damage, Armor);
			CHECK(Taken >= 0.f && Taken <= Damage + 0.001f, "armour %.0f damage %.0f: took %.2f", Armor, Damage, Taken);
			CHECK(Taken >= Prev - 0.001f, "armour %.0f: a bigger hit did less damage", Armor);
			Prev = Taken;
		}
		if (Armor > 0.f)
		{
			// The two formulas meet at damage = 2 x armour, with no jump.
			const float Below = Dungeon::ApplyArmor(2.f * Armor - 0.01f, Armor), Above = Dungeon::ApplyArmor(2.f * Armor + 0.01f, Armor);
			CHECK(FMath::Abs(Above - Below) < 0.05f, "armour %.0f: jump of %.3f where the formulas meet", Armor, Above - Below);
		}
	}
	for (int32 Floor = 1; Floor < 200; ++Floor)
	{
		CHECK(Dungeon::FloorItemLevel(Floor + 1) >= Dungeon::FloorItemLevel(Floor), "item level fell on floor %d", Floor + 1);
		CHECK(Dungeon::EnemyPower(Floor + 1, 0) > Dungeon::EnemyPower(Floor, 0), "monsters weaker on floor %d", Floor + 1);
		CHECK(Dungeon::EnemyPower(Floor, 10) > Dungeon::EnemyPower(Floor, 0), "deep rooms not harder on floor %d", Floor);
	}
}

static void TestUpgradesAndEchoes()
{
	for (int32 Floor = 1; Floor < 120; ++Floor)
	{
		const int32 Ceiling = Dungeon::FloorItemLevel(Floor) + Dungeon::UpgradeCapAboveFloor;
		for (int32 Current = 0; Current < Ceiling + 20; ++Current)
		{
			for (int32 Bonus = 1; Bonus <= 2; ++Bonus)
			{
				const int32 L = Dungeon::CappedUpgradeLevel(Current, Bonus, Floor);
				CHECK(L <= FMath::Max(Ceiling, Current), "floor %d: upgrade %d+%d went past the cap", Floor, Current, Bonus);
				CHECK(Current >= Ceiling || L > Current, "floor %d: upgrade of %d+%d wasn't an upgrade", Floor, Current, Bonus);
			}
		}
	}
	// Echo drops: about EchoTargetPerDescent of them on the way back down (kills, chests, bosses).
	for (int32 Deepest = 3; Deepest <= 100; ++Deepest)
	{
		double Expected = 0.0;
		for (int32 Floor = 1; Floor <= Deepest - Dungeon::EchoMinFloorGap; ++Floor)
		{
			Expected += Dungeon::EchoChance(Dungeon::EEchoSource::Kill, Deepest) * Dungeon::EchoKillsPerFloor
				+ Dungeon::EchoChance(Dungeon::EEchoSource::Chest, Deepest) * Dungeon::EchoChestsPerFloor
				+ Dungeon::EchoChance(Dungeon::EEchoSource::Boss, Deepest);
		}
		for (int32 s = 0; s < 3; ++s)
		{
			const float C = Dungeon::EchoChance(static_cast<Dungeon::EEchoSource>(s), Deepest);
			CHECK(C >= 0.f && C <= 1.f, "deepest %d: chance %.3f", Deepest, C);
		}
		const double Want = FMath::Min((double)Dungeon::EchoTargetPerDescent, (double)Dungeon::EchoMaxPerFloor * FMath::Max(1, Deepest - Dungeon::EchoMinFloorGap));
		CHECK(Expected > Want * 0.85 && Expected < Want * 1.15, "deepest %d: %.1f echoes expected per descent, aimed for %.1f", Deepest, Expected, Want);
	}
}

static void TestCatalogue()
{
	CHECK(EnemyCatalog::NumBosses() == 250, "%d bosses", EnemyCatalog::NumBosses());
	std::set<std::string> Names;
	for (int32 i = 0; i < EnemyCatalog::NumBosses(); ++i)
	{
		const FEnemyDef& B = EnemyCatalog::Boss(i);
		CHECK(B.Health > 0 && B.Damage > 0 && B.Speed > 0 && B.Radius > 0, "boss %d has a zero stat", i);
		Names.insert(std::string(*B.Name) + " " + *B.Title);
	}
	CHECK((int)Names.size() == EnemyCatalog::NumBosses(), "only %d distinct boss names of %d", (int)Names.size(), EnemyCatalog::NumBosses());
	// Every boss is archetype x variant: a variant scales health, damage and stagger by the same factor
	// whatever the archetype. Tools/BalanceSim/boss_sim.py's what-if tuning relies on this.
	for (int32 v = 0; v < 10; ++v)
	{
		const FEnemyDef& First = EnemyCatalog::Boss(v);
		const FEnemyDef& FirstPlain = EnemyCatalog::Boss(8);    // the Gilded: health, damage and stagger all 1.0
		for (int32 a = 1; a < 25; ++a)
		{
			const FEnemyDef& B = EnemyCatalog::Boss(a * 10 + v);
			const FEnemyDef& Plain = EnemyCatalog::Boss(a * 10 + 8);
			CHECK(FMath::Abs(B.Health / Plain.Health - First.Health / FirstPlain.Health) < 1e-4f
				&& FMath::Abs(B.Damage / Plain.Damage - First.Damage / FirstPlain.Damage) < 1e-4f
				&& FMath::Abs(B.StaggerThreshold / Plain.StaggerThreshold - First.StaggerThreshold / FirstPlain.StaggerThreshold) < 1e-4f
				&& B.BossId == a * 10 + v,
				"boss %d (%s): variant %d doesn't scale it like the others", a * 10 + v, *B.Name, v);
		}
	}
	for (const FEnemyDef& R : EnemyCatalog::Regulars())
	{
		CHECK(R.Health > 0 && R.Damage > 0 && R.Speed > 0, "%s has a zero stat", *R.Name);
	}
	for (const FDungeonTheme& Theme : EnemyCatalog::Themes())
	{
		CHECK(Theme.Enemies.Num() > 0 && Theme.Enemies.Num() == Theme.Weights.Num(), "theme %s: monsters and weights don't line up", *Theme.Name);
		for (int32 Index : Theme.Enemies)
		{
			CHECK(EnemyCatalog::Regulars().IsValidIndex(Index), "theme %s lists monster %d, which doesn't exist", *Theme.Name, Index);
		}
	}
}

static void TestSettings()
{
	// First launch: the hardware benchmark picks the preset.
	CHECK(FDelveSettings::QualityForBenchmark(-1.f, -1.f) == 2, "no benchmark: High");
	CHECK(FDelveSettings::QualityForBenchmark(120.f, 30.f) == 0 && FDelveSettings::QualityForBenchmark(120.f, 60.f) == 1
		&& FDelveSettings::QualityForBenchmark(120.f, 80.f) == 2 && FDelveSettings::QualityForBenchmark(120.f, 150.f) == 3, "the GPU sets the preset");
	CHECK(FDelveSettings::QualityForBenchmark(30.f, 150.f) == 2 && FDelveSettings::QualityForBenchmark(30.f, 30.f) == 0, "a weak CPU drops it a step");
	FDelveSettings A;
	A.MouseSensitivity = 1.7f;
	A.GraphicsQuality = 1;
	A.FrameRateCapIndex = 3;
	A.bDynamicResolution = false;
	UDelveSettingsSave Save;
	Save.From(A);
	FDelveSettings B;
	Save.To(B);
	CHECK(FMath::Abs(B.MouseSensitivity - 1.7f) < 0.001f && B.GraphicsQuality == 1 && B.FrameRateCapIndex == 3 && !B.bDynamicResolution, "settings didn't survive a save");
	// A save from before the Map action existed still loads, and Map keeps its default.
	Save.Bindings.SetNum((static_cast<int32>(EDelveAction::Num) - 1) * FDelveSettings::NumColumns);
	FDelveSettings C;
	Save.To(C);
	CHECK(C.Key(EDelveAction::Map, 0) == EKeys::M, "an old save broke the new Map binding");
	CHECK(C.Key(EDelveAction::Pause, 0) == EKeys::Escape, "an old save lost its other bindings");
	CHECK(FDelveSettings::FrameRateCap(FDelveSettings::NumFrameRateCaps - 1) == 0, "last frame-cap option isn't unlimited");
	for (int32 i = 0; i + 1 < FDelveSettings::NumFrameRateCaps - 1; ++i)
	{
		CHECK(FDelveSettings::FrameRateCap(i) < FDelveSettings::FrameRateCap(i + 1), "frame caps out of order");
	}
}

static void TestRunStats()
{
	FRunStats R;
	R.DeepestFloor = 7; R.Kills = 80; R.EliteKills = 4; R.BossesSlain = { TEXT("A"), TEXT("B") }; R.SecretsFound = 3; R.HaulGold = 400;
	const int32 Alive = R.ComputeRenown();
	R.bDied = true;
	CHECK(R.ComputeRenown() == Alive / 2, "dying didn't halve renown");
	CHECK(Alive > 0, "no renown");
	CHECK(!R.Verdict().IsEmpty(), "no verdict");
}

// ---------------------------------------------------------------------------------------------
// --dump: a few floors as JSON, for drawing maps.

static void Dump(const char* Path)
{
	FILE* F = std::fopen(Path, "w");
	struct FPick { int32 Floor; int32 Seed; int32 Theme; int32 Boss; };
	const FPick Picks[] = { { 1, 4242, 2, 3 }, { 8, 1337, 4, 61 }, { 20, 90210, 7, 188 } };
	std::fprintf(F, "[\n");
	for (int32 p = 0; p < 3; ++p)
	{
		const FPick& Pick = Picks[p];
		BuildFloorLayout(Pick.Floor, Pick.Seed);
		const TArray<FDungeonNode>& N = GGen->Nodes;
		const FDungeonTheme& Theme = EnemyCatalog::Themes()[Pick.Theme % EnemyCatalog::Themes().Num()];
		const FEnemyDef& Boss = EnemyCatalog::Boss(Pick.Boss);
		std::fprintf(F, " {\"floor\": %d, \"seed\": %d, \"theme\": \"%s\", \"boss\": \"%s, %s\", \"boss_health\": %.0f, \"power\": %.3f, \"item_level\": %d,\n  \"monsters\": [",
			Pick.Floor, Pick.Seed, *Theme.Name, *Boss.Name, *Boss.Title, Boss.Health * Dungeon::EnemyPower(Pick.Floor, 12), Dungeon::EnemyPower(Pick.Floor, 6), Dungeon::FloorItemLevel(Pick.Floor));
		for (int32 m = 0; m < Theme.Enemies.Num(); ++m)
		{
			std::fprintf(F, "%s\"%s\"", m ? ", " : "", *EnemyCatalog::Regulars()[Theme.Enemies[m]].Name);
		}
		std::fprintf(F, "],\n  \"rooms\": [\n");
		for (int32 i = 0; i < N.Num(); ++i)
		{
			const FDungeonNode& Node = N[i];
			std::fprintf(F, "   {\"i\": %d, \"parent\": %d, \"depth\": %d, \"type\": %d, \"locked\": %s, \"lock\": %d, \"keys\": [",
				i, Node.Parent, Node.Depth, (int)Node.Type, Node.bLocked ? "true" : "false", Node.LockKey);
			for (int32 k = 0; k < Node.Keys.Num(); ++k) std::fprintf(F, "%s%d", k ? ", " : "", Node.Keys[k]);
			std::fprintf(F, "], \"secret\": %d, \"outline\": [", (int)Node.Secret);
			for (int32 k = 0; k < Node.Outline.Num(); ++k) std::fprintf(F, "%s[%.1f, %.1f]", k ? ", " : "", Node.Outline[k].X, Node.Outline[k].Y);
			FPlanRoom R; R.Outline = Node.Outline; R.Soft = Node.Soft;
			std::fprintf(F, "], \"walls\": %d, \"heart\": [%.1f, %.1f], \"door\": [%.1f, %.1f, %.3f, %.3f], \"secret_gap\": [%.1f, %.1f, %.1f, %.1f], \"behind\": [",
				FFloorPlan::ShownWalls(R), Node.Heart.X, Node.Heart.Y, Node.DoorMid.X, Node.DoorMid.Y, Node.DoorDir.X, Node.DoorDir.Y,
				Node.SecretA.X, Node.SecretA.Y, Node.SecretB.X, Node.SecretB.Y);
			for (int32 k = 0; k < Node.SecretBehind.Num(); ++k) std::fprintf(F, "%s[%.1f, %.1f]", k ? ", " : "", Node.SecretBehind[k].X, Node.SecretBehind[k].Y);
			std::fprintf(F, "]}%s\n", i + 1 < N.Num() ? "," : "");
		}
		std::fprintf(F, "  ]}%s\n", p < 2 ? "," : "");
	}
	std::fprintf(F, "]\n");
	std::fclose(F);
	std::printf("wrote %s\n", Path);
}


// ---------------------------------------------------------------------------------------------
// Pathfinding: random rooms with inward corners and obstacles. Every route must stay inside, keep its
// distance from walls, and exist whenever a fine grid search finds a way; and it should be about as
// short as that grid route.

struct FNavCase
{
	FDelveNav Nav;
	TArray<FVector2D> Outline;
	float MinX = 0, MinY = 0, MaxX = 0, MaxY = 0;
};

static void MakeNavCase(FRandomStream& Rng, FNavCase& C)
{
	// A star-shaped outline: corners at random radii round a centre, so many of them point inwards.
	const int32 N = Rng.RandRange(5, 12);
	C.Outline.Reset();
	for (int32 i = 0; i < N; ++i)
	{
		const float A = 2.f * PI * (i + Rng.FRandRange(-0.25f, 0.25f)) / N;
		const float R = Rng.FRandRange(900.f, 2600.f);
		C.Outline.Add(FVector2D(FMath::Cos(A) * R, FMath::Sin(A) * R));
	}
	C.Nav.SetOutline(C.Outline);
	C.MinX = C.MinY = 1e9f; C.MaxX = C.MaxY = -1e9f;
	for (const FVector2D& P : C.Outline)
	{
		C.MinX = FMath::Min(C.MinX, (float)P.X); C.MaxX = FMath::Max(C.MaxX, (float)P.X);
		C.MinY = FMath::Min(C.MinY, (float)P.Y); C.MaxY = FMath::Max(C.MaxY, (float)P.Y);
	}
	// Pillars and props, wherever they fit clear of the walls.
	const int32 NumObstacles = Rng.RandRange(0, 7);
	for (int32 i = 0; i < NumObstacles; ++i)
	{
		const FVector2D P(Rng.FRandRange(C.MinX, C.MaxX), Rng.FRandRange(C.MinY, C.MaxY));
		if (!C.Nav.CanStand(P, 320.f)) continue;
		if (Rng.FRand() < 0.5f) C.Nav.AddCircle(P, Rng.FRandRange(50.f, 140.f));
		else C.Nav.AddBox(P, FVector2D(Rng.FRandRange(60.f, 260.f), Rng.FRandRange(40.f, 200.f)));
	}
}

static FVector2D RandomStandable(FRandomStream& Rng, const FNavCase& C, float Radius)
{
	for (int32 Try = 0; Try < 400; ++Try)
	{
		const FVector2D P(Rng.FRandRange(C.MinX, C.MaxX), Rng.FRandRange(C.MinY, C.MaxY));
		if (C.Nav.CanStand(P, Radius)) return P;
	}
	return FVector2D(1e9, 1e9);
}

/** Grid search (8-way, 40 cm cells) for a slightly fatter body: if it finds a way, the pathfinder must. */
static float GridRoute(const FNavCase& C, FVector2D From, FVector2D To, float Radius)
{
	const float Cell = 40.f;
	const int32 W = (int32)((C.MaxX - C.MinX) / Cell) + 2, H = (int32)((C.MaxY - C.MinY) / Cell) + 2;
	auto At = [&](int32 x, int32 y) { return FVector2D(C.MinX + x * Cell, C.MinY + y * Cell); };
	auto Snap = [&](FVector2D P) { return std::pair<int32,int32>((int32)FMath::RoundToFloat((P.X - C.MinX) / Cell), (int32)FMath::RoundToFloat((P.Y - C.MinY) / Cell)); };
	std::vector<char> Free(W * H);
	for (int32 y = 0; y < H; ++y) for (int32 x = 0; x < W; ++x) Free[y * W + x] = C.Nav.CanStand(At(x, y), Radius);
	auto [sx, sy] = Snap(From); auto [gx, gy] = Snap(To);
	if (sx < 0 || sy < 0 || sx >= W || sy >= H || gx < 0 || gy < 0 || gx >= W || gy >= H) return -1.f;
	if (!Free[sy * W + sx] || !Free[gy * W + gx]) return -1.f;
	if (!C.Nav.IsClear(From, At(sx, sy), Radius) || !C.Nav.IsClear(To, At(gx, gy), Radius)) return -1.f;
	std::vector<float> Dist(W * H, 1e30f);
	using Item = std::pair<float, int32>;
	std::priority_queue<Item, std::vector<Item>, std::greater<Item>> Open;
	Dist[sy * W + sx] = 0; Open.push({ 0.f, sy * W + sx });
	while (!Open.empty())
	{
		auto [d, i] = Open.top(); Open.pop();
		if (d > Dist[i]) continue;
		if (i == gy * W + gx) break;
		const int32 x = i % W, y = i / W;
		for (int32 dy = -1; dy <= 1; ++dy) for (int32 dx = -1; dx <= 1; ++dx)
		{
			const int32 nx = x + dx, ny = y + dy;
			if ((!dx && !dy) || nx < 0 || ny < 0 || nx >= W || ny >= H || !Free[ny * W + nx]) continue;
			if (dx && dy && (!Free[y * W + nx] || !Free[ny * W + x])) continue;
			const float nd = d + Cell * (dx && dy ? 1.41421f : 1.f);
			if (nd < Dist[ny * W + nx]) { Dist[ny * W + nx] = nd; Open.push({ nd, ny * W + nx }); }
		}
	}
	const float D = Dist[gy * W + gx];
	return D >= 1e29f ? -1.f : D + (float)FVector2D::Distance(From, At(sx, sy)) + (float)FVector2D::Distance(To, At(gx, gy));
}

static void TestNavigation()
{
	FRandomStream Rng(1337);
	int32 Queries = 0, Found = 0, GridFound = 0, Missed = 0, Detours = 0;
	double TotalMs = 0, WorstMs = 0, WorstRatio = 0;
	for (int32 Room = 0; Room < 2000; ++Room)
	{
		FNavCase C;
		MakeNavCase(Rng, C);
		for (int32 q = 0; q < 12; ++q)
		{
			const float Radius = Rng.FRandRange(35.f, 130.f);
			const FVector2D From = RandomStandable(Rng, C, Radius), To = RandomStandable(Rng, C, Radius);
			if (From.X > 1e8 || To.X > 1e8) continue;
			++Queries;
			TArray<FVector2D> Path;
			const auto T0 = std::chrono::steady_clock::now();
			const bool bOk = C.Nav.FindPath(From, To, Radius, Path);
			const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
			TotalMs += Ms; WorstMs = FMath::Max(WorstMs, Ms);

			if (bOk)
			{
				++Found;
				CHECK(Path.Num() >= 1 && FVector2D::Distance(Path.Last(), To) < 1.f, "room %d: route doesn't end at the goal", Room);
				FVector2D Prev = From;
				float Length = 0.f;
				for (const FVector2D& P : Path)
				{
					CHECK(C.Nav.CanStand(P, Radius * 0.85f), "room %d: waypoint (%.0f, %.0f) too close to a wall for r=%.0f", Room, P.X, P.Y, Radius);
					CHECK(C.Nav.IsClear(Prev, P, Radius * 0.85f), "room %d: leg (%.0f,%.0f)->(%.0f,%.0f) clips something, r=%.0f", Room, Prev.X, Prev.Y, P.X, P.Y, Radius);
					Length += (float)FVector2D::Distance(Prev, P);
					Prev = P;
				}
				if (Path.Num() > 1) ++Detours;
				const float Grid = GridRoute(C, From, To, Radius * 1.25f);
				if (Grid > 0.f)
				{
					// The grid route is for a fatter body and zig-zags, so it's never much shorter than the real shortest way.
					const double Ratio = Length / Grid;
					WorstRatio = FMath::Max(WorstRatio, Ratio);
					CHECK(Length <= Grid * 1.03f + 60.f, "room %d: route %.0f cm vs grid %.0f cm", Room, Length, Grid);
					if (Length > Grid * 1.03f + 60.f && getenv("NAVDUMP"))
					{
						std::printf("DUMP r=%.1f from %.1f %.1f to %.1f %.1f\nWALLS", Radius, From.X, From.Y, To.X, To.Y);
						for (auto& W : C.Nav.Walls) std::printf(" %.1f,%.1f,%.1f,%.1f", W.A.X, W.A.Y, W.B.X, W.B.Y);
						std::printf("\nPATH"); for (auto& P : Path) std::printf(" %.1f,%.1f", P.X, P.Y);
						const auto& G = C.Nav.GraphFor(Radius);
						std::printf("\nNODES"); for (auto& P : G.Corners) std::printf(" %.1f,%.1f", P.X, P.Y);
						std::printf("\nCAND"); for (auto& P : C.Nav.CornerPoints) std::printf(" %.1f,%.1f", P.X, P.Y);
						std::printf("\n");
					}
				}
			}
			// Whenever a fatter body can get through on the grid, the pathfinder must find a way too.
			if (GridRoute(C, From, To, Radius * 1.25f) > 0.f)
			{
				++GridFound;
				if (!bOk) ++Missed;
			}
		}
	}
	CHECK(Missed == 0, "%d of %d reachable goals had no route", Missed, GridFound);
	CHECK(Queries > 18000, "only %d queries ran", Queries);
	CHECK(TotalMs / FMath::Max(1, Queries) < 1.0, "average search %.3f ms", TotalMs / FMath::Max(1, Queries));
	std::printf("        %d routes in 2,000 random rooms (%d around something), %.3f ms average, %.2f ms worst, longest vs grid %.2fx\n",
		Found, Detours, TotalMs / FMath::Max(1, Queries), WorstMs, WorstRatio);

	// A square room with pillars and a long prop.
	{
		FDelveNav Nav;
		const float Inner = 2400.f * 0.5f - Dungeon::WallThickness;   // a 24 m square room
		Nav.SetOutline({ FVector2D(-Inner, -Inner), FVector2D(Inner, -Inner), FVector2D(Inner, Inner), FVector2D(-Inner, Inner) });
		Nav.AddBox(FVector2D(0, 0), FVector2D(600, 50));    // a long table across the middle
		Nav.AddCircle(FVector2D(600, 520), 85.f);
		TArray<FVector2D> Path;
		CHECK(Nav.FindPath(FVector2D(0, -500), FVector2D(0, 500), 45.f, Path) && Path.Num() >= 2, "no way round the table");
		float Length = 0.f; FVector2D Prev(0, -500);
		for (const FVector2D& P : Path) { Length += (float)FVector2D::Distance(Prev, P); Prev = P; }
		CHECK(Length > 1000.f && Length < 1900.f, "round the table took %.0f cm", Length);
		// Straight across open floor needs no waypoints.
		CHECK(Nav.FindPath(FVector2D(-900, -900), FVector2D(-900, 900), 45.f, Path) && Path.Num() == 1, "detoured on open floor");
		// A goal inside a pillar ends up beside it.
		CHECK(Nav.FindPath(FVector2D(-900, 900), FVector2D(600, 520), 45.f, Path) && Nav.CanStand(Path.Last(), 44.f), "goal inside a pillar");
		// Too fat for a gap: a wall with a 150 cm slot stops a 100 cm-radius body but not a 40 cm one.
		FDelveNav Slot;
		Slot.SetOutline({ FVector2D(-Inner, -Inner), FVector2D(Inner, -Inner), FVector2D(Inner, Inner), FVector2D(-Inner, Inner) });
		Slot.AddBox(FVector2D(-Inner * 0.5f - 75.f, 0), FVector2D(Inner * 0.5f, 40));
		Slot.AddBox(FVector2D(Inner * 0.5f + 75.f, 0), FVector2D(Inner * 0.5f, 40));
		CHECK(Slot.FindPath(FVector2D(0, -600), FVector2D(300, 600), 40.f, Path), "small body can't use the slot");
		CHECK(!Slot.FindPath(FVector2D(0, -600), FVector2D(300, 600), 100.f, Path), "big body squeezed through a 150 cm slot");
	}
}

/** For the room-shape previews: reads rooms and route requests, answers with the pathfinder's routes.
 *  In:  R x y x y ... (a room outline)   C x y radius (a pillar)   Q radius fromX fromY toX toY
 *  Out: one line per Q:  ok x y x y ...  or  none */
static int Routes(const char* InPath, const char* OutPath)
{
	FILE* In = std::fopen(InPath, "r");
	FILE* Out = std::fopen(OutPath, "w");
	if (!In || !Out) return 2;
	FDelveNav Nav;
	char Line[65536];
	while (std::fgets(Line, sizeof(Line), In))
	{
		char* P = Line + 1;
		auto Next = [&](double& V) { char* E; V = std::strtod(P, &E); bool Ok = E != P; P = E; return Ok; };
		if (Line[0] == 'R')
		{
			TArray<FVector2D> Outline; double X, Y;
			while (Next(X) && Next(Y)) Outline.Add(FVector2D(X, Y));
			Nav.SetOutline(Outline);
		}
		else if (Line[0] == 'C')
		{
			double X, Y, R; Next(X); Next(Y); Next(R);
			Nav.AddCircle(FVector2D(X, Y), (float)R + 10.f, 8);
		}
		else if (Line[0] == 'Q')
		{
			double R, FX, FY, TX, TY; Next(R); Next(FX); Next(FY); Next(TX); Next(TY);
			TArray<FVector2D> Path;
			if (Nav.FindPath(FVector2D(FX, FY), FVector2D(TX, TY), (float)R, Path))
			{
				std::fprintf(Out, "ok");
				for (const FVector2D& Q : Path) std::fprintf(Out, " %.1f %.1f", Q.X, Q.Y);
				std::fprintf(Out, "\n");
			}
			else std::fprintf(Out, "none\n");
		}
	}
	std::fclose(In); std::fclose(Out);
	return 0;
}

// ---------------------------------------------------------------------------------------------
// Rooms building themselves from their outlines (walls, doorways, torches, layouts, secrets), for every
// room of a spread of floors: nothing crashes, walls go up, the light is there, and props never cut a
// doorway off.

static void TestRoomBuilding()
{
	int32 Rooms = 0, Slabs = 0, Torchless = 0, Props = 0;
	std::map<int, int> ByType;
	for (int32 Seed = 1; Seed <= 60; ++Seed)
	{
		const int32 Floor = 1 + (Seed % 20);
		BuildFloorLayout(Floor, Seed * 104729 + 7);
		const TArray<FDungeonNode>& N = GGen->Nodes;
		for (int32 i = 0; i < N.Num(); ++i)
		{
			ADungeonRoom* Room = new ADungeonRoom();
			GGen->Nodes[i].Room = Room;
			Room->Setup(GGen, i, Floor, Seed % 8, N[i].Type == ERoomType::Boss ? 0 : INDEX_NONE);
			++Rooms;
			++ByType[(int)N[i].Type];
			CHECK(Room->Nav.HasOutline(), "floor %d seed %d: room %d has no walkable area", Floor, Seed, i);
			int32 Pieces = 0;
			for (UInstancedStaticMeshComponent* S : Room->Slabs) Pieces += S ? S->GetInstanceCount() : 0;
			Slabs += Pieces;
			CHECK(Pieces >= N[i].Outline.Num(), "floor %d seed %d: room %d built %d wall pieces for %d walls", Floor, Seed, i, Pieces, N[i].Outline.Num());
			// Every fixed piece is instanced: one mesh per shape, colour, surface and collision, never one per piece.
			CHECK(Room->Slabs.Num() <= 90 && Room->Slabs.Num() * 3 <= Pieces + 60, "floor %d seed %d: room %d uses %d meshes for %d pieces", Floor, Seed, i, Room->Slabs.Num(), Pieces);
			for (int32 a = 0; a < Room->SlabKeys.Num(); ++a)
				for (int32 b = a + 1; b < Room->SlabKeys.Num(); ++b)
				{
					const ADungeonRoom::FSlabKey& KA = Room->SlabKeys[a];
					const ADungeonRoom::FSlabKey& KB = Room->SlabKeys[b];
					CHECK(!(KA.Mesh == KB.Mesh && KA.Color.Equals(KB.Color) && KA.Surface == KB.Surface && KA.bCollide == KB.bCollide && KA.bCastShadow == KB.bCastShadow),
						"floor %d seed %d: room %d has two meshes for the same pieces", Floor, Seed, i);
				}
			Torchless += Room->TorchLightIndices.Num() == 0 && Room->RoomType != ERoomType::Hidden ? 1 : 0;
			CHECK(Room->Lights.Num() >= 1, "floor %d seed %d: room %d is dark", Floor, Seed, i);
			CHECK(Room->FloorMesh && Room->CeilingMesh, "floor %d seed %d: room %d has no floor or ceiling", Floor, Seed, i);
			CHECK(Room->GetCeilingParts() > 0, "floor %d seed %d: room %d has a bare ceiling", Floor, Seed, i);
			Props += Room->UsedSpots.Num();
			// Every gap in the walls is a doorway or secret this room knows about.
			int32 Expected = (N[i].Parent != INDEX_NONE && N[i].Type != ERoomType::Hidden ? 1 : 0) + N[i].Children.Num()
				+ ((N[i].Secret == ESecretKind::CrackedWall || N[i].Secret == ESecretKind::HiddenEntrance) ? 1 : 0) + (N[i].Type == ERoomType::Hidden ? 1 : 0);
			CHECK(Room->Gaps.Num() == Expected, "floor %d seed %d: room %d has %d openings, expected %d", Floor, Seed, i, Room->Gaps.Num(), Expected);
			// With its pillars and props in, a big monster still gets from the middle to every doorway.
			TArray<FVector2D> Path;
			for (const FRoomWallGap& Gap : Room->Gaps)
			{
				if (Gap.bSecret) continue;
				const FVector2D U = (Gap.B - Gap.A).GetSafeNormal();
				const FVector2D Inside = (Gap.A + Gap.B) * 0.5 + FVector2D(-U.Y, U.X) * 150.0;
				CHECK(Room->Nav.FindPath(FVector2D(0.0, 0.0), Inside, 110.f, Path), "floor %d seed %d: room %d: props cut off a doorway", Floor, Seed, i);
			}
		}
	}
	CHECK(Torchless <= Rooms / 50, "%d of %d rooms have no torches", Torchless, Rooms);
	// The in-game self-test (DelveSelfTest) agrees, on a few whole floors.
	for (int32 Seed = 1; Seed <= 10; ++Seed)
	{
		BuildFloorLayout(2 + Seed, Seed * 31337);
		for (int32 i = 0; i < GGen->Nodes.Num(); ++i)
		{
			ADungeonRoom* Room = new ADungeonRoom();
			GGen->Nodes[i].Room = Room;
			Room->Setup(GGen, i, 2 + Seed, 1, GGen->Nodes[i].Type == ERoomType::Boss ? 0 : INDEX_NONE);
		}
		TArray<FString> Lines;
		const int32 Problems = GGen->SelfTest(Lines);
		// (No gates exist here - the test build spawns no actors - so those complaints are expected.)
		int32 Real = 0;
		for (const FString& L : Lines) Real += L.Contains(TEXT("no gate")) ? 0 : 1;
		CHECK(Real == 0, "self-test on floor seed %d: %d problem(s), first: %s", Seed, Real, Lines.Num() ? Lines[0].S.c_str() : "");
		(void)Problems;
	}
	std::printf("        %d rooms built (%d wall pieces, %.1f per room), %d with no torch, %.1f props and chests per room\n",
		Rooms, Slabs, Slabs / (double)FMath::Max(1, Rooms), Torchless, Props / (double)FMath::Max(1, Rooms));
}

// ---------------------------------------------------------------------------------------------
// Multi-level rooms: balconies and pits. Their heights and edges, the hole in the floor, the floor's
// collision around pits, and over hundreds of rooms: every part of every level can be walked to from every
// doorway (stairs, never only a drop), each step low enough, and nothing else in the room buried in a level
// or floating over a pit. Then who can hit whom across a height.

static void TestLevels()
{
	using namespace DelveLevels;
	// A pit with one flight down from its +V edge.
	const FFeature Pit = MakePit(FVector2D(0.0, 0.0), FVector2D(1.0, 0.0), 400.f, 300.f, 1);
	FLevels L;
	L.Features.Add(Pit);
	CHECK(Pit.Flights.Num() == 1 && Pit.Flights[0].Steps == StepsFor(PitDepth), "a pit gets its flight of %d steps", StepsFor(PitDepth));
	CHECK(FMath::Abs(L.HeightAt(FVector2D(0.0, -200.0)) + PitDepth) < 0.01f, "a pit's floor is %.0f down (%.1f)", PitDepth, L.HeightAt(FVector2D(0.0, -200.0)));
	CHECK(L.HeightAt(FVector2D(900.0, 900.0)) == 0.f, "the room's own floor is at 0");
	const FFlight& Down = Pit.Flights[0];
	const float MidZ = L.HeightAt(Down.Area.C);
	CHECK(MidZ < -20.f && MidZ > -PitDepth + 20.f, "half way down the stairs is half way down (%.0f)", MidZ);
	CHECK(Down.Rise() <= MaxRise + 0.01f, "each step rises %.1f cm", Down.Rise());
	// Its edges: a step off the rim crosses a drop, a step down the stairs doesn't.
	CHECK(L.Crosses(FVector2D(-200.0, -320.0), FVector2D(-200.0, -280.0)), "stepping off the rim of a pit is a drop");
	CHECK(!L.Crosses(Down.LowEnd() - Down.Area.U * 20.0, Down.LowEnd() + Down.Area.U * 20.0) && !L.Crosses(Down.HighEnd() - Down.Area.U * 20.0, Down.HighEnd() + Down.Area.U * 20.0),
		"walking onto either end of the stairs is no drop");
	CHECK(L.Crosses(Down.Area.At(0.f, Down.Area.HV - 20.f), Down.Area.At(0.f, Down.Area.HV + 20.f)), "stepping off the side of the stairs is a drop");
	CHECK(L.Approaches().Num() == 1 && L.Approaches()[0].Size() > 300.0 && L.HeightAt(L.Approaches()[0]) == 0.f, "the way onto the stairs is on the room's floor");
	// The floor gets a hole of exactly the pit's size.
	TArray<FVector2D> Verts = { FVector2D(-1000.0, -1000.0), FVector2D(1000.0, -1000.0), FVector2D(1000.0, 1000.0), FVector2D(-1000.0, 1000.0) };
	TArray<int32> Tris = { 0, 1, 2, 0, 2, 3 }, OutTris;
	TArray<FVector2D> OutVerts;
	CutHoles(Verts, Tris, L.Holes(), OutVerts, OutTris);
	double Area = 0.0;
	for (int32 t = 0; t + 2 < OutTris.Num(); t += 3)
	{
		const FVector2D A = OutVerts[OutTris[t]], B = OutVerts[OutTris[t + 1]], C = OutVerts[OutTris[t + 2]];
		Area += FMath::Abs((B - A).X * (C - A).Y - (B - A).Y * (C - A).X) * 0.5;
	}
	CHECK(FMath::Abs(Area - (2000.0 * 2000.0 - 800.0 * 600.0)) < 1.0, "the floor less its pit is %.0f cm2 (should be %.0f)", Area, 2000.0 * 2000.0 - 800.0 * 600.0);
	// A balcony along a wall running +X (the room on its left, +Y): 1.8 m up, stairs along the wall.
	const FFeature Bal = MakeBalcony(FVector2D(-1500.0, 0.0), FVector2D(1500.0, 0.0), 20.f, 600.f, 1600.f, 360.f, 1, 0.f);
	FLevels LB;
	LB.Features.Add(Bal);
	CHECK(FMath::Abs(LB.HeightAt(FVector2D(-400.0, 150.0)) - LedgeHeight) < 0.01f, "a balcony stands %.0f up (%.1f)", LedgeHeight, LB.HeightAt(FVector2D(-400.0, 150.0)));
	CHECK(LB.HeightAt(FVector2D(-400.0, 700.0)) == 0.f, "in front of it is the floor");
	CHECK(LB.Crosses(FVector2D(-400.0, 360.0), FVector2D(-400.0, 420.0)), "stepping off the front of a balcony is a drop");
	CHECK(Bal.Flights.Num() == 1 && Bal.Flights[0].Rise() <= MaxRise + 0.01f && Bal.Flights[0].HighZ == LedgeHeight, "a balcony's stairs climb to it in steps of %.1f", Bal.Flights.Num() ? Bal.Flights[0].Rise() : 0.f);
	bool bBackIsWall = true;
	for (const FCliff& C : LB.Cliffs()) bBackIsWall &= !(C.bRim && FMath::Abs(C.A.Y - 20.0) < 2.0 && FMath::Abs(C.B.Y - 20.0) < 2.0);   // (a flight's side may run along the wall: that is a wall either way)
	CHECK(bBackIsWall, "a balcony's back is its wall, not a drop");
	// Its low parapet runs along the drop with gaps to drop through, and never across the stairs' top.
	{
		const TArray<FCliff> Runs = Parapets(Bal);
		double Walled = 0.0, Rim = 0.0;
		for (const FCliff& C : Runs) Walled += FVector2D::Distance(C.A, C.B);
		for (const FCliff& C : LB.Cliffs()) Rim += C.bRim ? FVector2D::Distance(C.A, C.B) : 0.0;
		CHECK(Runs.Num() >= 2 && Walled < Rim - ParapetGap * 0.9 && Walled > Rim * 0.5, "a balcony's parapet has gaps (%d runs, %.0f of %.0f cm walled)", Runs.Num(), Walled, Rim);
		bool bStairsOpen = true;
		for (const FCliff& C : Runs)
			for (int32 k = 0; k <= 10; ++k) bStairsOpen &= !Bal.Flights[0].Area.Contains(FMath::Lerp(C.A, C.B, k / 10.0), -1.f);
		CHECK(bStairsOpen, "no parapet across the stairs");
		CHECK(Parapets(Pit).Num() == 0, "pits have a kerb, not a parapet");
	}

	// The floor's collision: boxes everywhere but over the pits, for random pits kept apart.
	FRandomStream Rng(424242);
	int32 Layouts = 0, Bad = 0;
	for (int32 Try = 0; Try < 200; ++Try)
	{
		TArray<FRect> Holes;
		for (int32 k = 0; k < 4; ++k)
		{
			FRect R;
			R.C = FVector2D(Rng.FRandRange(-6000.f, 6000.f), Rng.FRandRange(-6000.f, 6000.f));
			const float A = Rng.FRandRange(0.f, 2.f * PI);
			R.U = FVector2D(FMath::Cos(A), FMath::Sin(A));
			R.HU = Rng.FRandRange(300.f, 480.f); R.HV = Rng.FRandRange(260.f, 400.f);
			bool bApart = true;
			for (const FRect& O : Holes) bApart &= PitsApart(R, O);
			if (bApart) Holes.Add(R);
		}
		const TArray<FFloorBox> Boxes = FloorPieces(FVector2D(-8000.0, -8000.0), FVector2D(8000.0, 8000.0), Holes);
		++Layouts;
		for (int32 n = 0; n < 400; ++n)
		{
			const FVector2D P(Rng.FRandRange(-7990.f, 7990.f), Rng.FRandRange(-7990.f, 7990.f));
			bool bInPit = false, bNearPit = false, bSolid = false;
			for (const FRect& H : Holes) { bInPit |= H.Contains(P, -1.f); bNearPit |= H.Contains(P, 1.f); }
			for (const FFloorBox& B : Boxes) bSolid |= B.Contains(P);
			if (bNearPit && !bInPit) continue;   // (on the very edge)
			Bad += bSolid == bInPit ? 1 : 0;
		}
		// Right round each pit's rim, too.
		for (const FRect& H : Holes)
			for (int32 a = 0; a < 64; ++a)
			{
				const float T = a * 2.f * PI / 64.f;
				const FVector2D Dir(FMath::Cos(T), FMath::Sin(T));
				const double Scale = 1.0 / FMath::Max(FMath::Abs(Dir.X) / H.HU, FMath::Abs(Dir.Y) / H.HV);
				const FVector2D In = H.At(Dir.X * Scale * 0.97, Dir.Y * Scale * 0.97), Out = H.At(Dir.X * (Scale + 8.0), Dir.Y * (Scale + 8.0));
				bool bIn = false, bOut = false;
				for (const FFloorBox& B : Boxes) { bIn |= B.Contains(In); bOut |= B.Contains(Out); }
				Bad += (bIn || !bOut) ? 1 : 0;
			}
	}
	CHECK(Bad == 0, "the floor's collision is wrong at %d spots over %d floors (solid over a pit, or open beside one)", Bad, Layouts);

	// Hundreds of rooms: placed where they should be, every part reachable, every step low enough, and the
	// room's other pieces kept off them.
	int32 Rooms = 0, Normal = 0, WithLevels = 0, Balconies = 0, Pits = 0, Flights = 0, Unreachable = 0, WrongRooms = 0, Stairless = 0, Steep = 0, Buried = 0, LevelPieces = 0, Parapeted = 0, NoGap = 0;
	for (int32 Seed = 0; Seed < 60; ++Seed)
	{
		const int32 Floor = 2 + Seed % 40;
		BuildFloorLayout(Floor, 9001 + Seed * 7);
		for (int32 i = 0; i < GGen->Nodes.Num(); ++i)
		{
			ADungeonRoom* Room = new ADungeonRoom();
			GGen->Nodes[i].Room = Room;
			Room->Setup(GGen, i, Floor, Seed % EnemyCatalog::Themes().Num(), GGen->Nodes[i].Type == ERoomType::Boss ? 0 : INDEX_NONE);
			++Rooms;
			Normal += GGen->Nodes[i].Type == ERoomType::Normal && Room->SetPiece == DelveProps::ESetPiece::None ? 1 : 0;
			const FLevels& Lv = Room->Levels;
			if (Lv.IsEmpty()) continue;
			++WithLevels;
			WrongRooms += GGen->Nodes[i].Type != ERoomType::Normal || Room->SetPiece != DelveProps::ESetPiece::None ? 1 : 0;
			Balconies += Lv.Count(EKind::Balcony); Pits += Lv.Count(EKind::Pit);
			for (const FFeature& F : Lv.Features)
			{
				if (F.Kind == EKind::Balcony)
				{
					Parapeted += Parapets(F).Num() > 0 ? 1 : 0;
					double Front = 0.0, Walled = 0.0;
					for (const FCliff& C : Parapets(F)) Walled += FVector2D::Distance(C.A, C.B);
					FLevels Just; Just.Features.Add(F);
					for (const FCliff& C : Just.Cliffs()) Front += C.bRim ? FVector2D::Distance(C.A, C.B) : 0.0;
					NoGap += Walled > Front - ParapetGap * 0.9 ? 1 : 0;   // (somewhere to drop off every balcony)
				}
				Stairless += F.Flights.Num() == 0 ? 1 : 0;
				Flights += F.Flights.Num();
				for (const FFlight& Fl : F.Flights)
					Steep += Fl.Rise() > MaxRise + 0.01f || (F.Kind == EKind::Balcony ? Fl.HighZ != F.Z || Fl.LowZ != 0.f : Fl.LowZ != F.Z || Fl.HighZ != 0.f) ? 1 : 0;
			}
			TArray<FString> Problems;
			if (!Room->LevelsReachable(&Problems))
			{
				++Unreachable;
				CHECK(false, "floor %d seed %d room %d: %s", Floor, Seed, i, Problems.Num() ? *Problems[0] : "");
			}
			// Nothing else stands on a level, or in it, or floats over a pit (only things up by the ceiling).
			std::set<std::pair<int32, int32>> Own;
			for (const FIntPoint& P : Room->LevelParts) Own.insert({ P.X, P.Y });
			LevelPieces += (int32)Own.size();
			for (int32 sl = 0; sl < Room->Slabs.Num(); ++sl)
			{
				if (!Room->Slabs[sl]) continue;
				const std::vector<FTransform>& Inst = Room->Slabs[sl]->Instances;
				for (int32 k = 0; k < (int32)Inst.size(); ++k)
				{
					if (Own.count({ sl, k })) continue;
					const FVector2D P(Inst[k].T.X, Inst[k].T.Y);
					if (!Lv.IsOver(P, -15.f)) continue;
					const double Bottom = Inst[k].T.Z - FMath::Abs(Inst[k].S.Z) * 50.0;
					if (Bottom < Lv.HeightAt(P) + 150.0)
					{
						++Buried;
						if (Buried <= 5) std::printf("        floor %d seed %d room %d: piece at (%.0f, %.0f, %.0f) size (%.0f, %.0f, %.0f) over a level at %.0f\n", Floor, Seed, i,
							Inst[k].T.X, Inst[k].T.Y, Inst[k].T.Z, Inst[k].S.X * 100.0, Inst[k].S.Y * 100.0, Inst[k].S.Z * 100.0, Lv.HeightAt(P));
					}
				}
			}
		}
	}
	CHECK(Unreachable == 0, "%d of %d rooms with levels have a part you can't walk to", Unreachable, WithLevels);
	CHECK(WrongRooms == 0, "%d special rooms or set pieces got levels", WrongRooms);
	CHECK(Stairless == 0 && Steep == 0, "%d levels without stairs, %d flights too steep or not meeting their level", Stairless, Steep);
	CHECK(Buried == 0, "%d room pieces stand on, in or over a level", Buried);
	CHECK(NoGap == 0 && Parapeted * 10 >= Balconies * 8, "balconies get parapets (%d of %d), each with a gap to drop through (%d without)", Parapeted, Balconies, NoGap);
	CHECK(WithLevels * 100 >= Normal * 12 && WithLevels * 100 <= Normal * 40, "about a quarter of plain fighting rooms have levels (%d of %d)", WithLevels, Normal);
	CHECK(Balconies > 0 && Pits > 0 && LevelPieces > 0, "both balconies (%d) and pits (%d) turn up, and get built (%d pieces)", Balconies, Pits, LevelPieces);
	std::printf("        %d rooms: %d of %d plain fighting rooms with levels (%d balconies, %d pits, %d flights), all reachable\n", Rooms, WithLevels, Normal, Balconies, Pits, Flights);

	// Height and reach: a rat on the floor can't bite you up on a balcony, an ogre's club can; nobody
	// picks up what lies on another level.
	CHECK(!Dungeon::WithinReachHeight(0.f, 60.f, LedgeHeight, 180.f), "a rat can't reach a balcony");
	CHECK(Dungeon::WithinReachHeight(0.f, 300.f, LedgeHeight, 180.f), "an ogre reaches over a balcony's edge");
	CHECK(Dungeon::WithinReachHeight(0.f, 180.f, 0.f, 180.f) && Dungeon::WithinReachHeight(LedgeHeight, 180.f, LedgeHeight, 180.f), "on the same level, everyone reaches");
	CHECK(LedgeHeight > Dungeon::SameLevelHeight && PitDepth > Dungeon::SameLevelHeight, "a balcony and a pit are both another level for picking things up");
	ADungeonEnemy* Rat = new ADungeonEnemy();
	ADungeonCharacter* Hero = new ADungeonCharacter();
	int32 BlowsOnly = INDEX_NONE;
	for (int32 r = 0; r < EnemyCatalog::Regulars().Num() && BlowsOnly == INDEX_NONE; ++r)
	{
		bool bAll = EnemyCatalog::Regular(r).Attacks.Num() > 0;
		for (const FEnemyAttack& A : EnemyCatalog::Regular(r).Attacks) bAll &= A.Kind == EAttackKind::Melee || A.Kind == EAttackKind::Sweep || A.Kind == EAttackKind::Slam || A.Kind == EAttackKind::Charge;
		if (bAll) BlowsOnly = r;
	}
	CHECK(BlowsOnly != INDEX_NONE, "some monster only fights hand to hand");
	if (BlowsOnly != INDEX_NONE)
	{
		Rat->Def = EnemyCatalog::Regular(BlowsOnly);
		const float Half = Rat->GetHalfHeight(), HeroHalf = Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		Rat->MockActorLocation = FVector(0.0, 0.0, Half);
		Hero->MockActorLocation = FVector(80.0, 0.0, HeroHalf);
		CHECK(Rat->CanReachByHeight(Hero), "%s reaches you on the same floor", *Rat->Def.Name);
		Hero->MockActorLocation.Z = LedgeHeight + HeroHalf;
		CHECK(Rat->CanReachByHeight(Hero) == (Half * 2.f + Dungeon::ReachHeightGap >= LedgeHeight), "%s's reach up to a balcony is decided by its height", *Rat->Def.Name);
		Hero->MockActorLocation.Z = 400.0 + HeroHalf;
		CHECK(!Rat->CanReachByHeight(Hero), "%s can't reach you 4 m up", *Rat->Def.Name);
		const float In = (Rat->Def.Attacks[0].MinRange + Rat->Def.Attacks[0].MaxRange) * 0.5f;
		Rat->NextAttackTime = 0.f;
		CHECK(!Rat->TryChooseAttack(In, 10.f, false), "%s doesn't swing at you out of its reach", *Rat->Def.Name);
		CHECK(Rat->TryChooseAttack(In, 10.f, true), "%s swings when it can reach", *Rat->Def.Name);
	}
}

// ---------------------------------------------------------------------------------------------
// Where fights start: by the room's shape and where you come in. Every start is somewhere a big monster
// fits, away from you, spread out; "far side" fights start further off than scattered ones, "hiding"
// ones mostly out of sight, and in galleries the archers take the far end.

static void TestEncounters()
{
	double FarSum = 0, ScatterSum = 0, RangedAlong = 0, MeleeAlong = 0;
	int32 FarN = 0, ScatterN = 0, HiddenPicked = 0, HiddenTotal = 0, Galleries = 0, Rooms = 0, Close = 0, Crowded = 0, Picks = 0;
	const FEnemyDef* Archer = nullptr;
	const FEnemyDef* Brute = nullptr;
	for (int32 r = 0; r < EnemyCatalog::Regulars().Num(); ++r)
	{
		const FEnemyDef& D = EnemyCatalog::Regulars()[r];
		if (!Archer && D.Behavior == EEnemyBehavior::Ranged) Archer = &D;
		if (!Brute && D.Behavior == EEnemyBehavior::Melee) Brute = &D;
	}
	CHECK(Archer && Brute, "no archer or brute in the catalogue");
	if (!Archer || !Brute) return;
	for (int32 Seed = 1; Seed <= 40; ++Seed)
	{
		BuildFloorLayout(3, Seed * 6007 + 11);
		const TArray<FDungeonNode>& N = GGen->Nodes;
		for (int32 i = 1; i < N.Num(); ++i)
		{
			if (N[i].Type != ERoomType::Normal) continue;
			ADungeonRoom* Room = new ADungeonRoom();
			GGen->Nodes[i].Room = Room;
			Room->Setup(GGen, i, 3, 0, INDEX_NONE);
			if (Room->SpawnSpots.Num() < 12) continue;
			++Rooms;
			// The player has just come through the doorway from the parent, facing in.
			const FRoomWallGap& Entry = Room->Gaps[0];
			const FVector2D U = (Entry.B - Entry.A).GetSafeNormal();
			const FVector2D In(-U.Y, U.X);
			const FVector2D At = (Entry.A + Entry.B) * 0.5 + In * 350.0;
			const FVector PlayerAt(At.X, At.Y, 0.0), Facing(In.X, In.Y, 0.0);
			auto Wave = [&](ERoomFormation F, const FEnemyDef& Def, int32 Count, TArray<FVector2D>& Out)
			{
				Room->LastPicks.Reset();
				Out.Reset();
				for (int32 k = 0; k < Count; ++k)
				{
					const FVector W = Room->PickSpawnSpot(Def, PlayerAt, Facing, F, false);
					Out.Add(FVector2D(W.X, W.Y));
				}
			};
			TArray<FVector2D> Spots;
			for (ERoomFormation F : { ERoomFormation::FarSide, ERoomFormation::Scattered, ERoomFormation::Hiding })
			{
				Wave(F, *Brute, 6, Spots);
				for (int32 a = 0; a < Spots.Num(); ++a)
				{
					++Picks;
					CHECK(Room->Nav.CanStand(Spots[a], 100.f), "seed %d room %d: a monster starts where it can't stand", Seed, i);
					const double D = FVector2D::Distance(Spots[a], At);
					Close += D < 500.0 ? 1 : 0;
					for (int32 b = 0; b < a; ++b) Crowded += FVector2D::Distance(Spots[a], Spots[b]) < 150.0 ? 1 : 0;
					if (F == ERoomFormation::FarSide) { FarSum += D; ++FarN; }
					if (F == ERoomFormation::Scattered) { ScatterSum += D; ++ScatterN; }
					if (F == ERoomFormation::Hiding)
					{
						++HiddenTotal;
						HiddenPicked += Room->Nav.IsClear(At, Spots[a], 5.f) ? 0 : 1;
					}
				}
			}
			if (Room->Shape.bGallery)
			{
				++Galleries;
				const double From = At.X * Room->Shape.Axis.X + At.Y * Room->Shape.Axis.Y;
				Room->LastPicks.Reset();
				for (int32 k = 0; k < 6; ++k)
				{
					const bool bArcher = k % 2 == 0;
					const FVector W = Room->PickSpawnSpot(bArcher ? *Archer : *Brute, PlayerAt, Facing, ERoomFormation::Gallery, false);
					const double Along = FMath::Abs(W.X * Room->Shape.Axis.X + W.Y * Room->Shape.Axis.Y - From);
					(bArcher ? RangedAlong : MeleeAlong) += Along;
				}
			}
		}
	}
	CHECK(Rooms > 300, "only %d rooms tried", Rooms);
	CHECK(Close <= Picks / 50, "%d of %d starts are right beside the player", Close, Picks);
	CHECK(Crowded <= Picks / 100, "%d of %d starts on top of each other", Crowded, Picks);
	CHECK(FarSum / FMath::Max(1, FarN) > ScatterSum / FMath::Max(1, ScatterN) * 1.1, "far-side fights don't start further off (%.0f vs %.0f)", FarSum / FMath::Max(1, FarN), ScatterSum / FMath::Max(1, ScatterN));
	CHECK(Galleries == 0 || RangedAlong > MeleeAlong * 1.15, "gallery archers aren't at the far end (%.0f vs %.0f)", RangedAlong, MeleeAlong);
	std::printf("        %d rooms: far-side starts %.0f m off, scattered %.0f m; hiding: %.0f%% out of sight; %d galleries (archers %.0f%% further down)\n",
		Rooms, FarSum / FMath::Max(1, FarN) / 100.0, ScatterSum / FMath::Max(1, ScatterN) / 100.0, 100.0 * HiddenPicked / FMath::Max(1, HiddenTotal),
		Galleries, Galleries ? 100.0 * (RangedAlong / FMath::Max(1.0, MeleeAlong) - 1.0) : 0.0);
}

// ---------------------------------------------------------------------------------------------
// How rooms sound: bigger rooms ring longer, galleries flutter, outdoors is nearly dry.

static void TestAcoustics()
{
	double SmallDecay = 0, HugeDecay = 0, GalleryDiff = 0, OtherDiff = 0;
	int32 Small = 0, Huge = 0, Gal = 0, Other = 0;
	float LastArea = 0.f, LastDecay = 0.f;
	bool bMonotonic = true;
	for (float M2 = 200.f; M2 <= 1500.f; M2 += 50.f)
	{
		FRoomShape S;
		S.Area = M2 * 1e4f; S.Span = FMath::Sqrt(S.Area) * 1.4f; S.Width = FMath::Sqrt(S.Area); S.Length = S.Width;
		const UDelveAudio::FAcoustics A = UDelveAudio::AcousticsFor(&S);
		if (LastArea > 0.f && A.DecayTime < LastDecay) bMonotonic = false;
		LastArea = S.Area; LastDecay = A.DecayTime;
		CHECK(A.DecayTime >= 0.5f && A.DecayTime <= 3.f && A.Gain > 0.f && A.Gain < 0.6f, "%.0f m2: odd echo (%.2f s, gain %.2f)", M2, A.DecayTime, A.Gain);
	}
	CHECK(bMonotonic, "a bigger room echoes for less time");
	for (int32 Seed = 1; Seed <= 30; ++Seed)
	{
		BuildFloorLayout(5, Seed * 911 + 3);
		for (const FDungeonNode& Node : GGen->Nodes)
		{
			const FRoomShape S = FFloorPlan::Analyse(Node.Outline, Node.Soft);
			const UDelveAudio::FAcoustics A = UDelveAudio::AcousticsFor(&S);
			if (S.SizeClass == 0) { SmallDecay += A.DecayTime; ++Small; }
			if (S.SizeClass == 3) { HugeDecay += A.DecayTime; ++Huge; }
			if (S.bGallery) { GalleryDiff += A.Diffusion; ++Gal; } else { OtherDiff += A.Diffusion; ++Other; }
		}
	}
	const UDelveAudio::FAcoustics Out = UDelveAudio::AcousticsFor(nullptr);
	CHECK(Out.Gain < 0.1f, "outdoors echoes (gain %.2f)", Out.Gain);
	CHECK(Huge == 0 || HugeDecay / Huge > SmallDecay / FMath::Max(1, Small) + 0.6, "great halls don't ring longer than small rooms");
	CHECK(Gal == 0 || GalleryDiff / Gal < OtherDiff / FMath::Max(1, Other), "galleries don't flutter");
	std::printf("        echo: small rooms %.2f s, great halls %.2f s; galleries flutter (diffusion %.2f vs %.2f)\n",
		SmallDecay / FMath::Max(1, Small), HugeDecay / FMath::Max(1, Huge), GalleryDiff / FMath::Max(1, Gal), OtherDiff / FMath::Max(1, Other));
}

/** For the room previews: builds every room of one floor and writes what they built (walls, lights, props). */
static void DumpRooms(const char* Path, int32 Floor, int32 Seed)
{
	BuildFloorLayout(Floor, Seed);
	FILE* F = std::fopen(Path, "w");
	const TArray<FDungeonNode>& N = GGen->Nodes;
	std::fprintf(F, "{\"rooms\": [\n");
	for (int32 i = 0; i < N.Num(); ++i)
	{
		ADungeonRoom* Room = new ADungeonRoom();
		GGen->Nodes[i].Room = Room;
		Room->Setup(GGen, i, Floor, 3, N[i].Type == ERoomType::Boss ? 0 : INDEX_NONE);
		const FVector2D H = N[i].Heart;
		std::fprintf(F, "%s{\"type\": %d, \"secret\": %d, \"locked\": %s, \"lock\": %d, \"heart\": [%.1f, %.1f], \"outline\": [", i ? ",\n" : "", (int)N[i].Type, (int)N[i].Secret,
			N[i].bLocked ? "true" : "false", N[i].LockKey, H.X, H.Y);
		for (int32 k = 0; k < N[i].Outline.Num(); ++k) std::fprintf(F, "%s[%.1f, %.1f]", k ? ", " : "", N[i].Outline[k].X, N[i].Outline[k].Y);
		std::fprintf(F, "], \"slabs\": [");
		bool bFirst = true;
		for (int32 c = 0; c < Room->Slabs.Num(); ++c)
		{
			if (Room->SlabKeys[c].Mesh != Dungeon::CubePath) continue;   // the map draws wall boxes only
			for (const FTransform& T : Room->Slabs[c]->Instances)
			{
				const FLinearColor& Col = Room->SlabKeys[c].Color;
				std::fprintf(F, "%s[%.1f, %.1f, %.1f, %.2f, %.1f, %.1f, %.1f, %d, %d, %d, %d]", bFirst ? "" : ", ", T.T.X + H.X, T.T.Y + H.Y, T.T.Z, T.R.Yaw, T.S.X * 100, T.S.Y * 100, T.S.Z * 100,
					Room->Slabs[c]->GetCollisionEnabled() == ECollisionEnabled::NoCollision ? 0 : 1,
					FMath::Clamp((int)(Col.R * 255 * 1.6f), 0, 255), FMath::Clamp((int)(Col.G * 255 * 1.6f), 0, 255), FMath::Clamp((int)(Col.B * 255 * 1.6f), 0, 255));
				bFirst = false;
			}
		}
		std::fprintf(F, "], \"lights\": [");
		for (int32 l = 0; l < Room->Lights.Num(); ++l)
		{
			const FVector L = Room->Lights[l]->GetRelativeLocation();
			std::fprintf(F, "%s[%.1f, %.1f, %.1f, %d]", l ? ", " : "", L.X + H.X, L.Y + H.Y, L.Z, Room->TorchLightIndices.Contains(l) ? 1 : 0);
		}
		std::fprintf(F, "], \"props\": [");
		for (int32 o = 0; o < Room->Nav.Obstacles.Num(); ++o)
		{
			std::fprintf(F, "%s[", o ? ", " : "");
			for (int32 k = 0; k < Room->Nav.Obstacles[o].Num(); ++k) std::fprintf(F, "%s[%.1f, %.1f]", k ? ", " : "", Room->Nav.Obstacles[o][k].X + H.X, Room->Nav.Obstacles[o][k].Y + H.Y);
			std::fprintf(F, "]");
		}
		std::fprintf(F, "], \"spots\": [");
		for (int32 u = 0; u < Room->UsedSpots.Num(); ++u) std::fprintf(F, "%s[%.1f, %.1f]", u ? ", " : "", Room->UsedSpots[u].X + H.X, Room->UsedSpots[u].Y + H.Y);
		std::fprintf(F, "], \"door\": [%.1f, %.1f, %.3f, %.3f], \"parent\": %d}", N[i].DoorMid.X, N[i].DoorMid.Y, N[i].DoorDir.X, N[i].DoorDir.Y, N[i].Parent);
	}
	std::fprintf(F, "\n]}\n");
	std::fclose(F);
	std::printf("wrote %s\n", Path);
}

// ---------------------------------------------------------------------------------------------
// The keys: eight designs, each well made (every piece a proper convex shape, about 40 cm long), and
// different enough in silhouette to tell apart without their colours.


static bool ConvexCCW(const TArray<FVector2D>& P)
{
	if (P.Num() < 3) return false;
	double Area = 0.0;
	for (int32 i = 0; i < P.Num(); ++i)
	{
		const FVector2D& A = P[i]; const FVector2D& B = P[(i + 1) % P.Num()]; const FVector2D& C = P[(i + 2) % P.Num()];
		const double Cross = (B.X - A.X) * (C.Y - B.Y) - (B.Y - A.Y) * (C.X - B.X);
		if (Cross < -1.0) return false;
		Area += A.X * B.Y - B.X * A.Y;
	}
	return Area > 0.0;
}

static void CheckTelegraph(const FEnemyDef& Def)
{
	for (const FEnemyAttack& Att : Def.Attacks)
	{
		TArray<float> Angles;
		for (int32 i = 0; i < Att.Count; ++i) Angles.Add(i * 360.f / FMath::Max(1, Att.Count));
		const DelveTelegraph::FShape S = DelveTelegraph::Build(Att, Def.Radius, 15.f, Angles);
		CHECK(!S.IsEmpty(), "%s: attack kind %d paints nothing", Def.Name.S.c_str(), (int)Att.Kind);
		for (const TArray<FVector2D>& Piece : S.Outline)
			CHECK(ConvexCCW(Piece), "%s: attack kind %d has a bad outline piece", Def.Name.S.c_str(), (int)Att.Kind);
		for (const TArray<FVector2D>& Piece : S.Fill)
			CHECK(ConvexCCW(Piece), "%s: attack kind %d has a bad fill piece", Def.Name.S.c_str(), (int)Att.Kind);
		if (Att.Kind == EAttackKind::Melee || Att.Kind == EAttackKind::Sweep)
		{
			// The painted area should reach as far as the blow does, give or take the outline's rim.
			double Far = 0.0;
			for (const TArray<FVector2D>& Piece : S.Fill) for (const FVector2D& V : Piece) Far = FMath::Max(Far, (double)V.Size());
			const double Want = DelveTelegraph::Reach(Att.HitRange, Def.Radius);
			CHECK(FMath::Abs(Far - Want) < 30.0, "%s: marks reach %.0f, blow reaches %.0f", Def.Name.S.c_str(), Far, Want);
		}
		CHECK(S.bOnPlayer == (Att.Kind == EAttackKind::Leap || Att.Kind == EAttackKind::Blink), "%s: kind %d anchored wrong", Def.Name.S.c_str(), (int)Att.Kind);
	}
}

static void TestTelegraphs()
{
	for (const FEnemyDef& Def : EnemyCatalog::Regulars()) CheckTelegraph(Def);
	for (int32 i = 0; i < EnemyCatalog::NumBosses(); ++i) CheckTelegraph(EnemyCatalog::Boss(i));
}

static double Loudness(const TArray<int16>& Pcm)
{
	double Sum = 0.0;
	for (int16 V : Pcm) Sum += double(V) * V;
	return Pcm.Num() ? FMath::Sqrt(Sum / Pcm.Num()) : 0.0;
}

static void TestAtmosphere()
{
	const int32 NumThemes = EnemyCatalog::Themes().Num();
	CHECK(NumThemes == 15, "%d themes", NumThemes);
	std::set<int> Seen;
	for (int32 t = 0; t < NumThemes; ++t)
	{
		const EAmbience A = DelveSounds::AmbienceForTheme(t);
		CHECK(A != EAmbience::None && A != EAmbience::Num, "theme %d has no ambience", t);
		Seen.insert((int)A);
		const TArray<int16> Pcm = DelveSounds::RenderAmbience(A);
		CHECK(Pcm.Num() > 22050 * 4 && Loudness(Pcm) > 150.0, "theme %d ambience is silent or short (%d samples, rms %.0f)", t, Pcm.Num(), Loudness(Pcm));
		const ESfx Step = DelveSounds::FootstepForTheme(t);
		for (int32 v = 0; v < DelveSounds::NumVariants(Step); ++v)
			CHECK(Loudness(DelveSounds::Render(Step, v)) > 300.0, "theme %d footstep take %d is silent", t, v);
	}
	CHECK((int)Seen.size() == NumThemes, "themes share ambience loops");
	for (ESfx S : {ESfx::WindupSwing, ESfx::WindupSlam, ESfx::WindupDraw, ESfx::WindupCast, ESfx::WindupCharge, ESfx::WindupLeap, ESfx::Glint,
		ESfx::FootstepGravel, ESfx::FootstepSoft, ESfx::FootstepWet, ESfx::FootstepHollow})
		for (int32 v = 0; v < DelveSounds::NumVariants(S); ++v)
			CHECK(Loudness(DelveSounds::Render(S, v)) > 300.0, "sound %d take %d is silent", (int)S, v);
}

// Torches: a proper sconce and torch, flames that lick about their base and sparks that rise and die,
// every room's fires animated, and the lever torch built and moving exactly like the rest.
static void TestTorches()
{
	using namespace DelveProps;
	const FStyle Style = MakeStyle(EnemyCatalog::Themes()[0]);
	const FProp Sconce = TorchSconce(Style), Handle = TorchHandle(Style, FLinearColor(1.f, 0.6f, 0.2f));
	int32 Living = 0, Sparks = 0, Glowing = 0;
	for (const FPart& P : Handle.Parts) { Living += IsLivingFlame(P) ? 1 : 0; Sparks += IsSpark(P) ? 1 : 0; Glowing += P.Surface == DelveSurfaces::ESurface::Flame ? 1 : 0; }
	CHECK(Sconce.Parts.Num() >= 6 && Handle.Parts.Num() >= 10, "a sconce (%d parts) and a torch (%d)", Sconce.Parts.Num(), Handle.Parts.Num());
	CHECK(Living >= 4 && Sparks >= 2 && Glowing > Living, "layered flames (%d), sparks (%d) and glowing embers", Living, Sparks);
	for (const FPart& P : Sconce.Parts) CHECK(P.Location.X >= 0.f && P.Location.X < 40.f, "the sconce stands off the wall, not in it (%.1f)", P.Location.X);
	CHECK(DelveSurfaces::Info(DelveSurfaces::ESurface::Flame).Glow > 1.f && DelveSurfaces::Info(DelveSurfaces::ESurface::Stone).Glow == 0.f, "fire glows; stone doesn't");
	// A flame licks about its base: the base stays put (but for a little sway) while it stretches.
	const FTransform Rest(FRotator::ZeroRotator, FVector(0.0, 0.0, 13.0), FVector(0.11, 0.11, 0.26));
	float MinH = 1e9f, MaxH = 0.f;
	for (float T = 0.f; T < 3.f; T += 0.05f)
	{
		const FTransform A = AnimateFlame(Rest, false, 0.3f, T);
		const float H = (float)A.GetScale3D().Z * 100.f;
		MinH = std::min(MinH, H); MaxH = std::max(MaxH, H);
		CHECK(FMath::Abs((A.GetLocation().Z - H * 0.5f) - 0.0) < 0.01, "a flame's base stays on the torch");
	}
	CHECK(MaxH > MinH * 1.25f, "flames stretch and shrink (%.1f to %.1f cm)", MinH, MaxH);
	const FTransform Spark(FRotator::ZeroRotator, FVector(0.0, 0.0, 30.0), FVector(0.018, 0.018, 0.018));
	const FTransform Early = AnimateFlame(Spark, true, 0.f, 0.1f), Late = AnimateFlame(Spark, true, 0.f, 1.2f);
	CHECK(Late.GetLocation().Z > Early.GetLocation().Z + 20.0 && Late.GetScale3D().X < Early.GetScale3D().X, "sparks rise and die away");
	// Rooms animate their fires; the lever torch is built and moves like any torch.
	int32 Rooms = 0, WithFlames = 0;
	BuildFloorLayout(5, 4242);
	for (int32 i = 0; i < GGen->Nodes.Num(); ++i)
	{
		ADungeonRoom* Room = new ADungeonRoom();
		GGen->Nodes[i].Room = Room;
		Room->Setup(GGen, i, 5, i % 10, GGen->Nodes[i].Type == ERoomType::Boss ? 0 : INDEX_NONE);
		++Rooms;
		WithFlames += (Room->TorchLightIndices.Num() == 0 || Room->Flames.Num() >= Room->TorchLightIndices.Num() * 4) ? 1 : 0;
		const int32 Before = Room->Flames.Num() ? Room->Slabs[Room->Flames[0].Slab]->Instances[Room->Flames[0].Instance].S.Z * 1000 : 0;
		(void)Before;
	}
	CHECK(WithFlames == Rooms, "every torch's flames are animated (%d of %d rooms)", WithFlames, Rooms);
	ADungeonInteractable* Lever = new ADungeonInteractable();
	Lever->Configure(nullptr, 0, false, false, FLinearColor(1.f, 0.5f, 0.2f));
	Lever->Init(EInteractKind::LeverTorch, TEXT("Torch"), 170.f, true);
	CHECK(Lever->Parts.Num() == Sconce.Parts.Num() + Handle.Parts.Num(), "the lever torch has a wall torch's pieces (%d vs %d)", Lever->Parts.Num(), Sconce.Parts.Num() + Handle.Parts.Num());
	CHECK(Lever->FlameParts.Num() == Living, "and its flames move too (%d of %d)", Lever->FlameParts.Num(), Living);
	CHECK(Lever->TorchBase == 380.f, "and its light is as bright as a torch's");
}

// Wear: every theme ages in its own way, the secret wall's hairline cracks stay the only cracks on a wall
// (nothing is laid on or near it), and the floor's stains keep off the rune plates.
static void TestWear()
{
	using namespace DelveProps;
	const FLinearColor Blood = Dungeon::Opaque(FLinearColor(0.085f, 0.022f, 0.016f));
	std::map<std::string, int> Moss, Damp, Bloods, Rime;
	int32 NearSecret = 0, OnRunes = 0, Rooms = 0, SecretRooms = 0, BannerClash = 0, Banners = 0, FlagsByRunes = 0, OnFlats = 0;
	for (int32 ThemeIndex = 0; ThemeIndex < EnemyCatalog::Themes().Num(); ++ThemeIndex)
	{
		const FDungeonTheme& T = EnemyCatalog::Themes()[ThemeIndex];
		const FStyle Style = MakeStyle(T);
		const FLinearColor GrimeC = Grime(Style), MossC = Dungeon::Opaque(Style.Plant * 0.6f);
		const FLinearColor RimeC = Dungeon::Opaque(FMath::Lerp(Style.Stone, FLinearColor(0.85f, 0.92f, 1.f), 0.35f));
		for (int32 Seed = 1; Seed <= 4; ++Seed)
		{
			BuildFloorLayout(3 + Seed * 2, Seed * 131 + ThemeIndex * 17);
			for (int32 i = 0; i < GGen->Nodes.Num(); ++i)
			{
				ADungeonRoom* Room = new ADungeonRoom();
				GGen->Nodes[i].Room = Room;
				Room->Setup(GGen, i, 3 + Seed * 2, ThemeIndex, GGen->Nodes[i].Type == ERoomType::Boss ? 0 : INDEX_NONE);
				++Rooms;
				SecretRooms += Room->bHasSecretGap ? 1 : 0;
				// Banners hang clear of where the ceiling's ribs and struts come down to the walls.
				for (const FVector2D& B : Room->BannerSpots)
					for (const FVector2D& Foot : Room->CeilingFeet) BannerClash += FVector2D::Distance(B, Foot) <= 125.0 ? 1 : 0;
				Banners += Room->BannerSpots.Num();
				// No flagstone by the rune plates (a lighter one there would pass for a plate).
				for (int32 k = 0; k < Room->SlabKeys.Num(); ++k)
					if (Room->Secret == ESecretKind::RunePlates && Room->SlabKeys[k].Surface == Room->FloorSurface)
						for (const FTransform& X : Room->Slabs[k]->Instances)
							FlagsByRunes += (FMath::Abs(X.T.Z - 0.6) < 0.01 && FMath::Abs(X.S.Z - 0.012) < 1e-4 && FVector2D(X.T.X, X.T.Y).Size() < 600.0 + X.S.X * 50.0) ? 1 : 0;
				for (int32 k = 0; k < Room->SlabKeys.Num(); ++k)
				{
					const FLinearColor C = Room->SlabKeys[k].Color;
					const bool bGrime = C.Equals(GrimeC), bMoss = C.Equals(MossC), bBlood = C.Equals(Blood), bRime = C.Equals(RimeC) && Room->SlabKeys[k].Surface == DelveSurfaces::ESurface::Plain;
					const int32 Count = Room->Slabs[k]->GetInstanceCount();
					Damp[T.Name.S] += bGrime ? Count : 0;
					Moss[T.Name.S] += bMoss ? Count : 0;
					Bloods[T.Name.S] += bBlood ? Count : 0;
					Rime[T.Name.S] += bRime ? Count : 0;
					if (!(bGrime || bMoss || bBlood)) continue;
					for (const FTransform& X : Room->Slabs[k]->Instances)
					{
						const FVector2D P(X.T.X, X.T.Y);
						if (Room->bHasSecretGap)
						{
							const FVector2D AB = Room->SecretB - Room->SecretA;
							const double U = FMath::Clamp(((P - Room->SecretA).X * AB.X + (P - Room->SecretA).Y * AB.Y) / FMath::Max(1.0, AB.X * AB.X + AB.Y * AB.Y), 0.0, 1.0);
							NearSecret += FVector2D::Distance(P, Room->SecretA + AB * U) < 120.0 ? 1 : 0;
						}
						OnRunes += (Room->Secret == ESecretKind::RunePlates && bBlood && P.Size() < 600.0) ? 1 : 0;
						// Stains and cracks on the floor keep off rugs, puddles and ritual circles.
						if ((bBlood || bGrime) && X.T.Z < 2.5)
							for (const FVector& F : Room->FlatSpots) OnFlats += FVector2D::Distance(P, FVector2D(F.X, F.Y)) < F.Z ? 1 : 0;
					}
				}
			}
		}
	}
	CHECK(SecretRooms > 5, "secret walls were tried (%d)", SecretRooms);
	CHECK(NearSecret == 0, "%d marks of wear on or by a secret wall (its cracks must stand out)", NearSecret);
	CHECK(OnRunes == 0, "%d bloodstains over rune plates", OnRunes);
	CHECK(Banners > 20 && BannerClash == 0, "%d of %d banners where a rib or strut comes down", BannerClash, Banners);
	CHECK(FlagsByRunes == 0, "%d flagstones among the rune plates", FlagsByRunes);
	CHECK(OnFlats == 0, "%d stains or cracks on a rug, puddle or ritual circle", OnFlats);
	CHECK(Moss["Overgrown Halls"] > 50 && Moss["Fungal Caverns"] > 50 && Moss["Flooded Ruins"] > 30, "moss in the overgrown halls, fungal caves and flooded ruins (%d, %d, %d)", Moss["Overgrown Halls"], Moss["Fungal Caverns"], Moss["Flooded Ruins"]);
	CHECK(Moss["Ember Forge"] == 0 && Moss["Frost Hollows"] == 0, "no moss in the forge or the frost");
	CHECK(Rime["Frost Hollows"] > 20, "seeping water freezes in the frost (%d)", Rime["Frost Hollows"]);
	CHECK(Bloods["Cultist Sanctum"] > Bloods["Fungal Caverns"], "more blood in the sanctum than the fungal caves (%d vs %d)", Bloods["Cultist Sanctum"], Bloods["Fungal Caverns"]);
	CHECK(Damp["Flooded Ruins"] > Damp["Ember Forge"], "the flooded ruins are damper than the forge (%d vs %d)", Damp["Flooded Ruins"], Damp["Ember Forge"]);
	// Wall pieces of wear keep to the wall face (no cracks among them: the walls' only cracks are the secret's).
	const FStyle S0 = MakeStyle(EnemyCatalog::Themes()[0]);
	for (const FProp& P : { DampPatch(S0, 200.f, true), Seep(S0, Dungeon::WallHeight, false), MissingStones(S0, Dungeon::WallHeight) })
		for (const FPart& Part : P.Parts) CHECK(Part.Location.X > 0.f && Part.Location.Z < Dungeon::WallHeight, "a mark of wear inside the wall or above it");
	// ...and round the plinth at its foot: nothing buried in it, so the moss and the damp show.
	for (int32 Rep = 0; Rep < 40; ++Rep)
		for (const FProp& P : { DampPatch(S0, 200.f, true), Seep(S0, Dungeon::WallHeight, Rep % 2 == 0), MissingStones(S0, Dungeon::WallHeight) })
			for (const FPart& Part : P.Parts)
			{
				const FVector Lo = Part.Location - Part.Size * 0.5f, Hi = Part.Location + Part.Size * 0.5f;
				const bool bBuried = Hi.X < PlinthDepth + 0.5f && Hi.Z < PlinthTop + 0.5f;
				CHECK(!bBuried, "a mark of wear hidden inside the plinth (at %.0f, %.0f)", Part.Location.X, Part.Location.Z);
				if (Part.Shape == EShape::Cube && Lo.X < PlinthDepth && Part.Size.X < 1.f) CHECK(Lo.Z > PlinthTop - 0.5f, "a stain on the wall running down behind the plinth");
			}
	// Water and paint on the floor lie over the flagstones (whose tops are at 1.2).
	for (const EKind K : { EKind::Puddle, EKind::RitualCircle })
		for (const FPart& Part : Make(K, S0).Parts)
			if (Part.Size.Z < 2.f) CHECK(Part.Location.Z + Part.Size.Z * 0.5f > 1.5f, "a %s under the flagstones (top %.2f)", K == EKind::Puddle ? "puddle" : "ritual circle", Part.Location.Z + Part.Size.Z * 0.5f);
	std::printf("        %d rooms; blood in the sanctum %d, moss in the overgrown halls %d, rime in the frost %d\n", Rooms, Bloods["Cultist Sanctum"], Moss["Overgrown Halls"], Rime["Frost Hollows"]);
}

// Town sounds: the smithy, the inn and the dock each loop seamlessly where they belong, and fade in town only.
static void TestTownSounds()
{
	const TArray<FDelveSpot> Spots = ADelveTown::SoundSpots();
	CHECK(Spots.Num() == 3, "three places make their own sounds (%d)", Spots.Num());
	std::set<int> Tracks;
	for (const FDelveSpot& S : Spots)
	{
		Tracks.insert((int)S.Track);
		CHECK(FVector2D(S.Location.X, S.Location.Y).Size() < 5200.0, "track %d plays off the island", (int)S.Track);
		CHECK(S.Radius >= 1200.f && S.Radius <= 3000.f && S.Volume > 0.f, "track %d: reach %.0f", (int)S.Track, S.Radius);
		const TArray<int16> Pcm = DelveSounds::RenderAmbience(S.Track);
		CHECK(Pcm.Num() >= 22050 * 15 && Loudness(Pcm) > 400.0, "track %d is silent or short (%d samples, rms %.0f)", (int)S.Track, Pcm.Num(), Loudness(Pcm));
		// Seamless: the end runs into the start without a jump.
		int32 Jump = 0;
		if (Pcm.Num() > 1) Jump = std::abs((int32)Pcm[0] - (int32)Pcm[Pcm.Num() - 1]);
		CHECK(Jump < 3000, "track %d clicks where it loops (%d)", (int)S.Track, Jump);
		// Busy: something happens throughout (no long dead stretches) - count the loud half-seconds.
		int32 Lively = 0, Halves = 0;
		for (int32 i = 0; i + 11025 <= Pcm.Num(); i += 11025, ++Halves)
		{
			double E = 0.0;
			for (int32 k = i; k < i + 11025; ++k) E += (double)Pcm[k] * Pcm[k];
			Lively += std::sqrt(E / 11025.0) > 250.0 ? 1 : 0;
		}
		CHECK(Lively * 10 >= Halves * 9, "track %d goes quiet too often (%d of %d half-seconds)", (int)S.Track, Lively, Halves);
	}
	CHECK(Tracks.count((int)EAmbience::TownForge) && Tracks.count((int)EAmbience::TownInn) && Tracks.count((int)EAmbience::TownDock), "the forge, the inn and the dock");
	auto Near = [&](EAmbience T, const FVector& P, double Reach)
	{
		for (const FDelveSpot& S : Spots) if (S.Track == T) return FVector::Dist2D(S.Location, P) < Reach;
		return false;
	};
	CHECK(Near(EAmbience::TownForge, FVector(-2100.f, -1300.f, 0.f), 500.0) && Near(EAmbience::TownInn, FVector(0.f, -2400.f, 0.f), 600.0) && Near(EAmbience::TownDock, FVector(-5000.f, 0.f, 0.f), 600.0),
		"each sound plays at its place");
	// The fall-off: full volume close by, gone at the reach, muffled on the way.
	USoundAttenuation* A = new USoundAttenuation();
	UDelveAudio::ConfigureSpotAttenuation(A, 2000.f);
	CHECK(A->Attenuation.bSpatialize && A->Attenuation.AttenuationShapeExtents.X + A->Attenuation.FalloffDistance == 2000.f, "a place sound fades out at its reach");
	CHECK(A->Attenuation.bAttenuateWithLPF && A->Attenuation.LPFFrequencyAtMax < 3000.f, "and muffles as it fades");
}

static void TestMoves()
{
	const EItemType Weapons[] = { EItemType::ShortSword, EItemType::Longsword, EItemType::TwoHandedSword, EItemType::BattleAxe, EItemType::Halberd,
		EItemType::Mace, EItemType::Warhammer, EItemType::TwoHandedWarhammer, EItemType::Trident };
	const float BaseDps = (1.f + 1.f + 1.6f) / (0.55f + 0.55f + 0.75f);     // the old shared combo
	const float BaseStamina = (10.f + 10.f + 14.f) / (0.55f + 0.55f + 0.75f);
	std::set<std::string> Heavies;
	for (EItemType W : Weapons)
	{
		const FMoveSet& Set = DelveMoves::ForWeapon(W);
		const std::string WName = FString(Dungeon::TypeInfo(W).Name).S;
		CHECK(Set.Light.Num() >= 2 && Set.Light.Num() <= 4, "%s: %d moves in the combo", WName.c_str(), Set.Light.Num());
		TArray<FWeaponMove> All = Set.Light;
		All.Add(Set.Heavy);
		for (const FWeaponMove& M : All)
		{
			CHECK(0.f < M.ActiveStart && M.ActiveStart < M.ActiveEnd && M.ActiveEnd < M.Duration, "%s %s: bad timing", WName.c_str(), FString(M.Name).S.c_str());
			CHECK(M.Hits >= 1 && M.Hits <= 3 && M.DamageMult > 0.f && M.StaminaCost > 0.f && M.Reach > 0.f && M.HalfArc > 0.f, "%s %s: bad numbers", WName.c_str(), FString(M.Name).S.c_str());
			CHECK(M.Lunge == 0.f || (M.GetLungeStart() < M.ActiveEnd && M.Lunge <= 400.f), "%s %s: bad lunge", WName.c_str(), FString(M.Name).S.c_str());
		}
		// Keep the balance work valid: every combo deals about what the old one did, for about the same stamina.
		const float Dps = DelveMoves::ComboDamagePerSecond(Set);
		const float Stam = DelveMoves::ComboStaminaPerSecond(Set);
		CHECK(FMath::Abs(Dps / BaseDps - 1.f) < 0.12f, "%s: combo damage %.2f/s vs %.2f/s", WName.c_str(), Dps, BaseDps);
		CHECK(FMath::Abs(Stam / BaseStamina - 1.f) < 0.15f, "%s: combo stamina %.1f/s vs %.1f/s", WName.c_str(), Stam, BaseStamina);
		// The heavy is worth its cost: well above an average light hit, and dearer.
		float LightAvg = 0.f, LightCost = 0.f;
		for (const FWeaponMove& M : Set.Light) { LightAvg += M.DamageMult * M.Hits / Set.Light.Num(); LightCost += M.StaminaCost / Set.Light.Num(); }
		CHECK(Set.Heavy.DamageMult * Set.Heavy.Hits >= 1.7f * LightAvg && Set.Heavy.StaminaCost > LightCost * 1.5f, "%s: heavy too weak or too cheap", WName.c_str());
		Heavies.insert(FString(Set.Heavy.Name).S);
		// Scaling by the weapon's handling.
		const FWeaponProfile Prof = Dungeon::WeaponProfile(W);
		const FWeaponMove Sc = DelveMoves::Scaled(Set.Light[0], Prof, 1.f, 1.f);
		CHECK(FMath::IsNearlyEqual(Sc.Duration, Set.Light[0].Duration / Prof.Speed, 0.001f) && FMath::IsNearlyEqual(Sc.Reach, Set.Light[0].Reach * Prof.Reach, 0.01f), "%s: scaling", WName.c_str());
	}
	CHECK((int)Heavies.size() == 9, "heavy attacks share names (%d distinct)", (int)Heavies.size());

	// Shapes.
	const FVector2D O(0.f, 0.f), F(1.f, 0.f);
	FWeaponMove Arc; Arc.Shape = EMoveShape::Arc; Arc.Reach = 200.f; Arc.HalfArc = 60.f;
	CHECK(DelveMoves::InShape(Arc, O, F, FVector2D(150.f, 50.f), 30.f), "arc: in front");
	CHECK(!DelveMoves::InShape(Arc, O, F, FVector2D(-150.f, 0.f), 30.f), "arc: behind");
	CHECK(!DelveMoves::InShape(Arc, O, F, FVector2D(300.f, 0.f), 30.f), "arc: too far");
	FWeaponMove Line = Arc; Line.Shape = EMoveShape::Line; Line.HalfArc = 40.f; Line.Reach = 300.f;
	CHECK(DelveMoves::InShape(Line, O, F, FVector2D(280.f, 50.f), 30.f), "line: along");
	CHECK(!DelveMoves::InShape(Line, O, F, FVector2D(100.f, 120.f), 30.f), "line: off to the side");
	CHECK(!DelveMoves::InShape(Line, O, F, FVector2D(-100.f, 0.f), 30.f), "line: behind");
	FWeaponMove Spin = Arc; Spin.Shape = EMoveShape::Spin;
	CHECK(DelveMoves::InShape(Spin, O, F, FVector2D(-150.f, 20.f), 30.f), "spin: behind");
	FWeaponMove Slam = Arc; Slam.Shape = EMoveShape::Slam; Slam.Reach = 150.f; Slam.HalfArc = 200.f;
	CHECK(DelveMoves::InShape(Slam, O, F, FVector2D(150.f, 220.f), 30.f), "slam: around the impact");
	CHECK(!DelveMoves::InShape(Slam, O, F, FVector2D(-150.f, -200.f), 30.f), "slam: far from the impact");
	FWeaponMove Flurry = Line; Flurry.ActiveStart = 0.2f; Flurry.ActiveEnd = 0.8f; Flurry.Hits = 3;
	CHECK(DelveMoves::HitWindow(Flurry, 0.1f) == INDEX_NONE && DelveMoves::HitWindow(Flurry, 0.25f) == 0 && DelveMoves::HitWindow(Flurry, 0.5f) == 1 && DelveMoves::HitWindow(Flurry, 0.8f) == 2, "hit windows");
}

// Highest point (cm, capsule-centred) of a model's triangles in one role, with every piece at rest.
static float ModelTop(int32 ModelId, EModelRole Role)
{
	const DelveModels::FModelData& M = DelveModels::GetModel(ModelId);
	float Top = -1e9f;
	for (int32 p = M.FirstPiece; p < M.FirstPiece + M.NumPieces; ++p)
	{
		const DelveModels::FPieceData& Piece = DelveModels::GetPiece(p);
		for (int32 sct = Piece.FirstSection; sct < Piece.FirstSection + Piece.NumSections; ++sct)
		{
			const DelveModels::FSectionData& Sec = DelveModels::GetSection(sct);
			if (Sec.Role != static_cast<uint8>(Role)) continue;
			for (int32 t = 0; t < Sec.NumTris; ++t)
				for (int32 v = 0; v < 3; ++v)
					Top = std::max(Top, Sec.Data[t * 9 + v * 3 + 2] * 0.1f + Piece.PivotZ);
		}
	}
	return Top;
}

static bool ModelHasPiece(int32 ModelId, const char* Slot)
{
	const DelveModels::FModelData& M = DelveModels::GetModel(ModelId);
	for (int32 p = M.FirstPiece; p < M.FirstPiece + M.NumPieces; ++p)
		if (std::string(DelveModels::GetPiece(p).Slot) == Slot) return true;
	return false;
}

// Every generated model: sections point at real data and baked shading, creases are sane, no model passes the 20,000
// triangle budget, nothing is baked black and the sections tile the chunked data without gaps or overlaps.
static void TestModelData()
{
	int64 Total = 0;
	for (int32 Id = 0; Id < DelveModels::NumModels(); ++Id)
	{
		const DelveModels::FModelData& M = DelveModels::GetModel(Id);
		int64 Tris = 0, Sky = 0;
		for (int32 p = M.FirstPiece; p < M.FirstPiece + M.NumPieces; ++p)
		{
			const DelveModels::FPieceData& Piece = DelveModels::GetPiece(p);
			for (int32 s = Piece.FirstSection; s < Piece.FirstSection + Piece.NumSections; ++s)
			{
				const DelveModels::FSectionData& Sec = DelveModels::GetSection(s);
				CHECK(Sec.NumTris > 0 && Sec.Data != nullptr, "%s: empty section", M.Name);
				CHECK(Sec.Shade != nullptr, "%s: section without baked shading", M.Name);
				if (Sec.Shade)
					for (int32 c = 0; c < Sec.NumTris * 3; ++c) Sky += Sec.Shade[c * 3];
				CHECK(Sec.Crease >= 10 && Sec.Crease <= 90, "%s: crease %d", M.Name, (int)Sec.Crease);
				CHECK(Sec.Role <= static_cast<uint8>(EModelRole::Wood), "%s: role %d", M.Name, (int)Sec.Role);
				Tris += Sec.NumTris;
			}
		}
		CHECK(Tris > 0 && Tris <= 20000, "%s has %lld triangles", M.Name, (long long)Tris);
		// Baked shading lights a model on the whole (parts that open are baked on their own, so a shut lid
		// doesn't leave the mimic's teeth black): the average sky visibility is well above zero.
		CHECK(Tris > 0 && Sky / (Tris * 3) > 80, "%s is baked too dark (%lld)", M.Name, (long long)(Tris > 0 ? Sky / (Tris * 3) : 0));
		Total += Tris;
	}
	int64 SectionTris = 0;
	for (int32 s = 0; s < DelveModels::NumSections(); ++s) SectionTris += DelveModels::GetSection(s).NumTris;
	CHECK(SectionTris == Total, "every section belongs to one model (%lld vs %lld)", (long long)SectionTris, (long long)Total);

	// The mimic's lid teeth were baked black while the lid was shut; the lid is now baked on its own.
	const DelveModels::FModelData& Mimic = DelveModels::GetModel(EDelveModel::Mimic);
	for (int32 p = Mimic.FirstPiece; p < Mimic.FirstPiece + Mimic.NumPieces; ++p)
	{
		const DelveModels::FPieceData& Piece = DelveModels::GetPiece(p);
		if (std::string(Piece.Slot) != "Lid") continue;
		for (int32 s = Piece.FirstSection; s < Piece.FirstSection + Piece.NumSections; ++s)
		{
			const DelveModels::FSectionData& Sec = DelveModels::GetSection(s);
			if (Sec.Role != static_cast<uint8>(EModelRole::Bone) || !Sec.Shade) continue;
			int64 Sky = 0;
			for (int32 c = 0; c < Sec.NumTris * 3; ++c) Sky += Sec.Shade[c * 3];
			CHECK(Sky / (Sec.NumTris * 3) > 120, "the mimic's lid teeth are baked dark (%lld)", (long long)(Sky / (Sec.NumTris * 3)));
		}
	}
}

static void TestNatives()
{
	using namespace DelveNatives;
	using EnemyCatalog::Regular;

	// Each native lives on exactly one floor, its own, and nobody else has an ability.
	struct FNative { int32 Id; const char* Theme; ENativeAbility Ability; int32 Model; };
	const FNative Natives[] = {
		{ EnemyCatalog::Slagback, "Ember Forge", ENativeAbility::SlagShell, EDelveModel::Slagback },
		{ EnemyCatalog::RimeLurker, "Frost Hollows", ENativeAbility::Ambush, EDelveModel::RimeLurker },
		{ EnemyCatalog::PrismWarden, "Crystal Grotto", ENativeAbility::PrismWard, EDelveModel::PrismWarden },
		{ EnemyCatalog::ArcSentry, "Engine Halls", ENativeAbility::ArcLink, EDelveModel::ArcSentry },
		{ EnemyCatalog::GloamStalker, "The Gloam", ENativeAbility::Gloam, EDelveModel::GloamStalker },
		{ EnemyCatalog::Stonewatch, "Petrified Court", ENativeAbility::Stonewatch, EDelveModel::Stonewatch },
		{ EnemyCatalog::VeinLeech, "Heartstone Deep", ENativeAbility::Latch, EDelveModel::VeinLeech },
		{ EnemyCatalog::Echo, "Unmade Deep", ENativeAbility::Echo, EDelveModel::Echo },
	};
	for (const FNative& N : Natives)
	{
		const FEnemyDef& D = Regular(N.Id);
		CHECK(D.Native == N.Ability, "%s has the wrong ability", *D.Name);
		CHECK(DelveModels::EnemyModel(D) == N.Model, "%s uses model %d", *D.Name, DelveModels::EnemyModel(D));
		CHECK(std::string(Describe(N.Ability)).size() > 20, "%s ability has no description", *D.Name);
		int32 Homes = 0;
		for (const FDungeonTheme& T : EnemyCatalog::Themes())
		{
			for (int32 i = 0; i < T.Enemies.Num(); ++i)
			{
				if (T.Enemies[i] != N.Id) continue;
				++Homes;
				CHECK(T.Name.S == N.Theme, "%s turns up in %s", *D.Name, *T.Name);
				float Total = 0.f;
				for (float W : T.Weights) Total += W;
				const float Share = T.Weights[i] / Total;
				CHECK(Share > 0.12f && Share < 0.35f, "%s is %.0f%% of %s: a regular sight, not the whole floor", *D.Name, Share * 100.f, *T.Name);
			}
		}
		CHECK(Homes == 1, "%s lives on %d floors", *D.Name, Homes);
		for (const FEnemyAttack& A : D.Attacks)
		{
			CHECK(A.Kind != EAttackKind::Summon, "%s summons: natives fight alone", *D.Name);
		}
	}
	for (int32 r = 0; r < EnemyCatalog::NumRegular; ++r)
	{
		bool bNative = false;
		for (const FNative& N : Natives) bNative |= N.Id == r;
		CHECK(bNative == (Regular(r).Native != ENativeAbility::None), "%s ability", *Regular(r).Name);
	}
	for (int32 b = 0; b < EnemyCatalog::NumBosses(); ++b)
	{
		CHECK(EnemyCatalog::Boss(b).Native == ENativeAbility::None, "boss %d has a native ability", b);
	}
	// The old roster keeps its ids (saves and the debug console know them by number and name).
	CHECK(EnemyCatalog::Mimic == 15 && EnemyCatalog::Slagback == 16 && EnemyCatalog::PrismWarden == 18, "regular ids moved");
	CHECK(EnemyCatalog::ArcSentry == 19 && EnemyCatalog::Echo == 23 && EnemyCatalog::NumRegular == 24, "deep natives appended after the old roster");
	CHECK(EnemyCatalog::Regulars().Num() == EnemyCatalog::NumRegular, "regular list size");
	CHECK(Regular(EnemyCatalog::Slagback).bHeavy, "a shelled slagback is too heavy to shove (and kept off the first rooms)");
	CHECK(DelveSurfaces::ForMonster(TEXT("Prism Warden")) == DelveSurfaces::ESurface::Crystal, "the warden is faceted crystal");

	// Slag Shell: heavy blows, frost (weapon or proc) and staggers crack it; ordinary blows don't.
	CHECK(!CracksShell(false, EEnchant::None, EEnchant::None, false), "a light blow cracks the shell");
	CHECK(!CracksShell(false, EEnchant::Fire, EEnchant::Poison, false), "fire and poison crack the shell");
	CHECK(CracksShell(true, EEnchant::None, EEnchant::None, false), "a heavy blow doesn't crack the shell");
	CHECK(CracksShell(false, EEnchant::Ice, EEnchant::None, false), "frost doesn't crack the shell");
	CHECK(CracksShell(false, EEnchant::Fire, EEnchant::Ice, false), "a frost proc doesn't crack the shell");
	CHECK(CracksShell(false, EEnchant::None, EEnchant::None, true), "a stagger doesn't crack the shell");
	CHECK(DamageTakenMult(ENativeAbility::SlagShell, true, false, false) == ShellDamageMult && ShellDamageMult == 0.5f, "shell halves damage");
	CHECK(DamageTakenMult(ENativeAbility::SlagShell, false, false, false) == 1.f, "cracked shell: full damage");
	CHECK(ShellRegrowSeconds >= 4.f && ShellRegrowSeconds <= 10.f, "shell regrows in %.1f s", ShellRegrowSeconds);

	// Ambush: wakes on a hit, on approach, when the room is otherwise asleep, or after a long wait.
	CHECK(!ShouldWake(AmbushWakeRadius + 1.f, false, 2, 1.f), "woke with the player far away");
	CHECK(ShouldWake(AmbushWakeRadius - 1.f, false, 2, 1.f), "didn't wake with the player close");
	CHECK(ShouldWake(3000.f, true, 2, 1.f), "didn't wake when hit");
	CHECK(ShouldWake(3000.f, false, 0, 1.f), "stayed buried with nothing else awake: the room would never clear");
	CHECK(ShouldWake(3000.f, false, 3, AmbushMaxSeconds), "stayed buried forever");
	CHECK(DamageTakenMult(ENativeAbility::Ambush, false, true, false) == AmbushBonus && AmbushBonus > 1.f, "buried bonus");
	CHECK(DamageTakenMult(ENativeAbility::Ambush, false, false, false) == 1.f, "awake: normal damage");
	// Buried, only the ice shows: the hide, head and limbs are all under the floor; the spikes stand above it.
	{
		const DelveModels::FModelData& M = DelveModels::GetModel(EDelveModel::RimeLurker);
		const float Floor = -M.RefHalfHeight;
		const float Sink = M.RefHalfHeight * 2.f * AmbushSink;
		for (EModelRole Role : { EModelRole::Body, EModelRole::Bone, EModelRole::Eye, EModelRole::Dark })
		{
			CHECK(ModelTop(EDelveModel::RimeLurker, Role) - Sink < Floor, "buried lurker shows role %d above the floor (%.1f over)", (int)Role,
				ModelTop(EDelveModel::RimeLurker, Role) - Sink - Floor);
		}
		const float Ice = ModelTop(EDelveModel::RimeLurker, EModelRole::Accent) - Sink - Floor;
		CHECK(Ice > 15.f && Ice < 60.f, "buried lurker's ice stands %.1f cm above the floor", Ice);
	}

	// Prism Ward: down, a clear tell, up for a while, down again, repeating; never up most of the time.
	CHECK(WardPhaseAt(-0.1f) == EWardPhase::Down, "ward before the first cycle");
	CHECK(WardPhaseAt(0.f) == EWardPhase::Tell && WardPhaseAt(WardTell - 0.01f) == EWardPhase::Tell, "the tell opens the cycle");
	CHECK(WardPhaseAt(WardTell + 0.01f) == EWardPhase::Up && WardPhaseAt(WardTell + WardSeconds - 0.01f) == EWardPhase::Up, "ward up after the tell");
	CHECK(WardPhaseAt(WardTell + WardSeconds + 0.01f) == EWardPhase::Down, "ward drops");
	CHECK(WardPhaseAt(WardEvery + 0.01f) == EWardPhase::Tell && WardPhaseAt(3.f * WardEvery + WardTell + 0.5f) == EWardPhase::Up, "ward repeats");
	CHECK(WardTell >= 0.5f, "ward tell %.2f s is too short to read", WardTell);
	CHECK(WardSeconds / WardEvery < 0.45f, "ward up %.0f%% of the time", 100.f * WardSeconds / WardEvery);
	{
		int32 Up = 0, Tell = 0;
		for (int32 i = 0; i < 7000; ++i)
		{
			const EWardPhase Ph = WardPhaseAt(i * 0.01f);
			Up += Ph == EWardPhase::Up; Tell += Ph == EWardPhase::Tell;
		}
		CHECK(std::abs(Up - 7000 * WardSeconds / WardEvery) < 30 && std::abs(Tell - 7000 * WardTell / WardEvery) < 30, "ward timeline (%d up, %d tell)", Up, Tell);
	}
	CHECK(DamageTakenMult(ENativeAbility::PrismWard, false, false, true) == WardDamageMult && WardDamageMult < 0.5f, "ward soaks blows");
	CHECK(DamageTakenMult(ENativeAbility::PrismWard, false, false, false) == 1.f, "no ward: normal damage");
	CHECK(ReflectShards >= 1 && ReflectCooldown > 0.f && ReflectDamageMult > 0.f, "reflection tuning");
	CHECK(DamageTakenMult(ENativeAbility::None, true, true, true) == 1.f, "ordinary monsters ignore native rules");

	// The parts the game hides and shows exist in the models.
	CHECK(ModelHasPiece(EDelveModel::Slagback, "Shell"), "slagback model has no Shell piece");
	CHECK(ModelHasPiece(EDelveModel::PrismWarden, "Ward"), "warden model has no Ward piece");
	CHECK(ModelHasPiece(EDelveModel::Slagback, "Leg3") && ModelHasPiece(EDelveModel::RimeLurker, "Leg3"), "four-legged natives trot");
	CHECK(!ModelHasPiece(EDelveModel::PrismWarden, "LegL"), "the warden floats");
	// The shell covers the molten back: its top stands over the hide's.
	CHECK(ModelTop(EDelveModel::Slagback, EModelRole::Trim) > ModelTop(EDelveModel::Slagback, EModelRole::Accent) + 2.f, "shell doesn't cover the molten back");
}

static void TestDeepNatives()
{
	using namespace DelveNatives;
	using EnemyCatalog::Regular;

	// Arc Link: closest pairs first, everyone else paired too, the odd one out alone.
	{
		const TArray<FVector> Four = { FVector(0, 0, 0), FVector(1000, 0, 0), FVector(100, 0, 0), FVector(1100, 0, 0) };
		const TArray<int32> P = PairUp(Four);
		CHECK(P.Num() == 4 && P[0] == 2 && P[2] == 0 && P[1] == 3 && P[3] == 1, "sentries standing together pair with each other");
		const TArray<FVector> Three = { FVector(0, 0, 0), FVector(50, 0, 0), FVector(900, 0, 0) };
		const TArray<int32> Q = PairUp(Three);
		CHECK(Q[0] == 1 && Q[1] == 0 && Q[2] == INDEX_NONE, "the odd sentry stands alone");
		CHECK(PairUp(TArray<FVector>()).Num() == 0 && PairUp({ FVector::ZeroVector })[0] == INDEX_NONE, "no partners for one or none");
		for (int32 Trial = 0; Trial < 200; ++Trial)
		{
			TArray<FVector> Pts;
			const int32 N = 1 + Trial % 7;
			for (int32 i = 0; i < N; ++i) Pts.Add(FVector(FMath::FRandRange(0.f, 2000.f), FMath::FRandRange(0.f, 2000.f), 0.f));
			const TArray<int32> R = PairUp(Pts);
			int32 Alone = 0;
			for (int32 i = 0; i < N; ++i)
			{
				Alone += R[i] == INDEX_NONE;
				CHECK(R[i] == INDEX_NONE || (R[i] != i && R[R[i]] == i), "pairing isn't mutual (%d sentries)", N);
			}
			CHECK(Alone == N % 2, "%d sentries, %d alone", N, Alone);
		}
	}
	CHECK(FMath::Abs(DistanceToArc(FVector(500, 40, 0), FVector(0, 0, 0), FVector(1000, 0, 0)) - 40.f) < 0.01f, "distance to the arc's middle");
	CHECK(FMath::Abs(DistanceToArc(FVector(-30, 40, 0), FVector(0, 0, 0), FVector(1000, 0, 0)) - 50.f) < 0.01f, "beyond the end: distance to the sentry");
	CHECK(FMath::Abs(DistanceToArc(FVector(500, 40, 300), FVector(0, 0, 0), FVector(1000, 0, 0)) - 40.f) < 0.01f, "a jump doesn't clear the arc (it's checked flat)");
	CHECK(TouchesArc(FVector(500, 60, 0), 34.f, FVector(0, 0, 0), FVector(1000, 0, 0)), "standing in the arc");
	CHECK(!TouchesArc(FVector(500, 200, 0), 34.f, FVector(0, 0, 0), FVector(1000, 0, 0)), "clear of the arc");
	CHECK(!TouchesArc(FVector(800, 0, 0), 34.f, FVector(0, 0, 0), FVector(ArcMaxLength + 10.f, 0, 0)), "an arc too long to hold doesn't shock");
	CHECK(ArcHolds(FVector(0, 0, 0), FVector(ArcMaxLength, 0, 0)) && !ArcHolds(FVector(0, 0, 0), FVector(ArcMaxLength + 1.f, 0, 0)), "arc length limit");
	CHECK(ArcDamageMult > 0.f && ArcDamageMult < 1.f && ArcShockCooldown >= 0.5f, "a shock stings less than a blow, and not every frame");
	{
		const int32 S = EnemyCatalog::ArcSentry, F = EnemyCatalog::Golem;
		TArray<int32> Odd = { S, F, S, EnemyCatalog::Imp, S };
		PairSentries(Odd, S, F);
		int32 Count = 0; for (int32 Id : Odd) Count += Id == S;
		CHECK(Odd.Num() == 5 && Count == 4, "odd sentries get a partner (%d)", Count);
		TArray<int32> Even = { S, F, S };
		PairSentries(Even, S, F);
		CHECK(Even[0] == S && Even[1] == F && Even[2] == S, "an even wave is left alone");
		TArray<int32> Lone = { S };
		PairSentries(Lone, S, F);
		CHECK(Lone[0] == F, "a lone sentry with nobody to turn becomes the fallback");
		TArray<int32> None = { F, F };
		PairSentries(None, S, F);
		CHECK(None[0] == F && None[1] == F, "a wave without sentries is left alone");
	}
	CHECK(Regular(EnemyCatalog::ArcSentry).bHeavy, "a sentry is too heavy to shove");

	// Gloam: solid near a flame or while burning; in the dark blows pass through and it isn't staggered.
	{
		const TArray<FVector> Lights = { FVector(0, 0, 200), FVector(2000, 0, 200) };
		CHECK(IsLit(FVector(GloamLightReach - 1.f, 0, 0), Lights), "near a torch is lit (height doesn't matter)");
		CHECK(!IsLit(FVector(1000, 0, 0), Lights), "between torches is dark");
		CHECK(!IsLit(FVector(0, 0, 0), TArray<FVector>()), "no lights: dark");
		CHECK(IsSolid(true, false) && IsSolid(false, true) && !IsSolid(false, false), "lit or burning makes it solid");
		CHECK(DamageTakenMult(ENativeAbility::Gloam, false, false, false, false) == GloamDarkMult && GloamDarkMult == 0.f, "blows pass through in the dark");
		CHECK(DamageTakenMult(ENativeAbility::Gloam, false, false, false, true) == 1.f, "solid: full damage");
		CHECK(DamageTakenMult(ENativeAbility::SlagShell, false, false, false, false) == 1.f, "only the gloam cares about light");
		CHECK(GloamLightReach > 250.f && GloamLightReach < 700.f, "light reach %.0f", GloamLightReach);
	}

	// Stonewatch: watched when it's on screen (inside the cone) or locked on, wherever it is.
	{
		const FVector Cam(0, 0, 200), Fwd(1, 0, 0);
		CHECK(IsWatched(Cam, Fwd, FVector(800, 0, 0), false), "straight ahead is watched");
		CHECK(IsWatched(Cam, Fwd, FVector(800, 600, 0), false), "off to the side, still on screen");
		CHECK(!IsWatched(Cam, Fwd, FVector(0, 800, 0), false), "beside the camera is unwatched");
		CHECK(!IsWatched(Cam, Fwd, FVector(-800, 0, 0), false), "behind is unwatched");
		CHECK(IsWatched(Cam, Fwd, FVector(-800, 0, 0), true), "locked on: always watched");
		CHECK(IsWatched(Cam, Fwd, Cam, false), "right on the camera counts as seen");
		CHECK(WatchHalfAngle > 35.f && WatchHalfAngle < 70.f, "watch cone %.0f", WatchHalfAngle);
		int32 Seen = 0;
		for (int32 a = 0; a < 360; ++a)
		{
			const float R = FMath::DegreesToRadians(static_cast<float>(a));
			Seen += IsWatched(FVector::ZeroVector, Fwd, FVector(FMath::Cos(R), FMath::Sin(R), 0.f) * 500.f, false) ? 1 : 0;
		}
		CHECK(std::abs(Seen - (2 * (int)WatchHalfAngle + 1)) <= 2, "watched over %d of 360 degrees", Seen);
	}
	CHECK(Regular(EnemyCatalog::Stonewatch).bHeavy, "a statue is too heavy to shove");

	// Latch: one leech at a time, never onto a rolling player; drains steadily and lets go on a roll,
	// a stagger or freeze, death, or after a while on its own.
	CHECK(CanLatch(false, false) && !CanLatch(true, false) && !CanLatch(false, true), "latch rules");
	CHECK(FMath::Abs(LatchDrain(10.f, 1.f) - 10.f * LatchDrainMult) < 1e-4f && LatchDrain(10.f, 0.f) == 0.f && LatchDrain(-5.f, 1.f) == 0.f, "drain");
	{
		float Total = 0.f;
		for (int32 i = 0; i < 600; ++i) Total += LatchDrain(Regular(EnemyCatalog::VeinLeech).Damage, 1.f / 60.f);
		const float Bite = Regular(EnemyCatalog::VeinLeech).Damage;
		CHECK(Total > 2.f * Bite && Total < 6.f * Bite, "ten seconds latched drains %.1f (%.1f bites): worth rolling off, not a death sentence", Total, Total / Bite);
		CHECK(LatchDrain(Bite, 1.f) < Bite, "a second latched drinks less than a bite");
	}
	CHECK(ShouldLetGo(true, 0.f, false, false) && ShouldLetGo(false, 0.f, true, false) && ShouldLetGo(false, 0.f, false, true), "let go on roll, stagger, death");
	CHECK(!ShouldLetGo(false, LatchMaxSeconds - 0.1f, false, false) && ShouldLetGo(false, LatchMaxSeconds, false, false), "let go by itself");
	CHECK(ThrownOffStagger > 0.5f && ThrownOffDistance > 100.f, "rolling it off pays off");

	// Echo: a ring of the player's recent positions; the blink goes to where they stood EchoDelay ago.
	{
		TArray<FVector> Ring; int32 Next = 0, Count = 0;
		FVector Out;
		CHECK(!PastPosition(Ring, Next, Count, EchoDelay, Out), "nothing recorded yet");
		for (int32 i = 0; i < 100; ++i) RecordPosition(Ring, Next, Count, FVector(i * 10.f, 0, 0));
		CHECK(Ring.Num() == EchoSamples && Count == EchoSamples, "ring stays at %d samples", Ring.Num());
		CHECK(PastPosition(Ring, Next, Count, EchoSampleEvery, Out) && Out.X == 990.f, "the latest sample");
		CHECK(PastPosition(Ring, Next, Count, EchoDelay, Out) && FMath::Abs(Out.X - (990.f - (EchoDelay / EchoSampleEvery - 1.f) * 10.f)) < 0.5f, "three seconds back is %.0f", Out.X);
		CHECK(PastPosition(Ring, Next, Count, 100.f, Out) && Out.X == 600.f, "further back than the ring: the oldest");
		TArray<FVector> Short; int32 N2 = 0, C2 = 0;
		for (int32 i = 0; i < 5; ++i) RecordPosition(Short, N2, C2, FVector(i, 0, 0));
		CHECK(PastPosition(Short, N2, C2, EchoDelay, Out) && Out.X == 0.f, "early on: where it first saw you");
	}
	CHECK(EchoSamples * EchoSampleEvery >= EchoDelay, "the ring holds %.1f s, needs %.1f", EchoSamples * EchoSampleEvery, EchoDelay);
	CHECK(ShouldBlink(10.f, 10.f - EchoCooldown, false) && !ShouldBlink(10.f, 9.f, false) && !ShouldBlink(10.f, -100.f, true), "blink cooldown");
	CHECK(EchoTell >= 0.3f && EchoTell < EchoCooldown, "echo tell %.2f", EchoTell);

	// Models: the parts the game hides and shows, and the shapes they move with.
	CHECK(ModelHasPiece(EDelveModel::GloamStalker, "Head") && ModelTop(EDelveModel::GloamStalker, EModelRole::Eye) > -999.f, "the gloam's eyes ride on its head");
	{
		const DelveModels::FModelData& M = DelveModels::GetModel(EDelveModel::GloamStalker);
		for (int32 p = M.FirstPiece; p < M.FirstPiece + M.NumPieces; ++p)
		{
			const DelveModels::FPieceData& Piece = DelveModels::GetPiece(p);
			if (std::string(Piece.Slot) == "Head") continue;
			for (int32 s = Piece.FirstSection; s < Piece.FirstSection + Piece.NumSections; ++s)
				CHECK(DelveModels::GetSection(s).Role != static_cast<uint8>(EModelRole::Eye), "a gloam eye off the head would show in the dark");
		}
	}
	CHECK(ModelHasPiece(EDelveModel::ArcSentry, "Leg3") && ModelHasPiece(EDelveModel::GloamStalker, "Leg3"), "four-legged deep natives trot");
	CHECK(ModelHasPiece(EDelveModel::Stonewatch, "LegL") && ModelHasPiece(EDelveModel::Stonewatch, "ArmR"), "the stonewatch walks on two legs");
	CHECK(!ModelHasPiece(EDelveModel::Echo, "LegL") && ModelHasPiece(EDelveModel::Echo, "ArmL"), "the echo floats");
	CHECK(!ModelHasPiece(EDelveModel::VeinLeech, "Head"), "the leech is all body");
	CHECK(ModelTop(EDelveModel::ArcSentry, EModelRole::Eye) > ModelTop(EDelveModel::ArcSentry, EModelRole::Body) + 20.f, "the coil's ball stands over the hull");
	CHECK(DelveSurfaces::ForMonster(TEXT("Stonewatch")) == DelveSurfaces::ESurface::Stone && DelveSurfaces::ForMonster(TEXT("Arc Sentry")) == DelveSurfaces::ESurface::Metal
		&& DelveSurfaces::ForMonster(TEXT("Echo")) == DelveSurfaces::ESurface::Mist && DelveSurfaces::ForMonster(TEXT("Vein Leech")) == DelveSurfaces::ESurface::Slime
		&& DelveSurfaces::ForMonster(TEXT("Gloam Stalker")) == DelveSurfaces::ESurface::Chitin, "deep native surfaces");
}

static void TestDeepThemes()
{
	using namespace EnemyCatalog;
	const TArray<FDungeonTheme>& All = Themes();
	struct FDeep { const char* Name; int32 MinFloor; };
	const FDeep Deep[] = { { "Engine Halls", 25 }, { "The Gloam", 50 }, { "Petrified Court", 75 }, { "Heartstone Deep", 100 }, { "Unmade Deep", 150 } };
	for (int32 i = 0; i < 5; ++i)
	{
		const int32 t = 10 + i;
		CHECK(All[t].Name.S == Deep[i].Name && All[t].MinFloor == Deep[i].MinFloor, "deep theme %d is %s from %d", t, *All[t].Name, All[t].MinFloor);
		CHECK(ThemeWeight(t, Deep[i].MinFloor - 1) == 0.f && ThemeWeight(t, Deep[i].MinFloor) == 1.f, "%s opens on floor %d", Deep[i].Name, Deep[i].MinFloor);
		CHECK(ThemeWeight(t, Deep[i].MinFloor + DeepRamp) == 2.f && ThemeWeight(t, 100000) == DeepMaxWeight, "%s ramps up", Deep[i].Name);
		CHECK(DebutTheme(Deep[i].MinFloor) == t, "%s debuts on floor %d", Deep[i].Name, Deep[i].MinFloor);
		for (float U : { 0.f, 0.5f, 0.999f }) CHECK(PickTheme(Deep[i].MinFloor, INDEX_NONE, U) == t, "the debut floor is always %s", Deep[i].Name);
		CHECK(PickTheme(Deep[i].MinFloor, t, 0.5f) != t, "a debut never repeats last floor's theme");
	}
	for (int32 t = 0; t < 10; ++t)
		CHECK(All[t].MinFloor <= 1 && ThemeWeight(t, 1) == 1.f && ThemeWeight(t, 500) == 1.f, "base theme %d always open at weight 1", t);
	CHECK(DebutTheme(1) == INDEX_NONE && DebutTheme(24) == INDEX_NONE && DebutTheme(26) == INDEX_NONE, "no debut on ordinary floors");
	CHECK(ThemeWeight(-1, 10) == 0.f && ThemeWeight(All.Num(), 10) == 0.f, "bad theme index");

	// Walk the floors as the game does: never the same theme twice running, nothing deep before its floor,
	// and the deep themes take a growing share as you go down.
	int32 Prev = PickTheme(1, INDEX_NONE, FMath::FRand());
	int32 DeepEarly = 0, DeepLate = 0, Late = 0;
	std::set<int32> SeenLate;
	for (int32 Run = 0; Run < 20; ++Run)
	{
		for (int32 Floor = 1; Floor <= 400; ++Floor)
		{
			const int32 T = PickTheme(Floor, Prev, FMath::FRand());
			CHECK(T != Prev, "floor %d repeats theme %d", Floor, T);
			CHECK(Floor >= All[T].MinFloor, "%s on floor %d", *All[T].Name, Floor);
			if (Floor >= 26 && Floor < 50) DeepEarly += T >= 10;
			if (Floor >= 300) { DeepLate += T >= 10; ++Late; SeenLate.insert(T); }
			Prev = T;
		}
	}
	const float EarlyShare = DeepEarly / (20.f * 24.f), LateShare = DeepLate / static_cast<float>(Late);
	CHECK(EarlyShare > 0.03f && EarlyShare < 0.2f, "Engine Halls is %.0f%% of floors 26-49", EarlyShare * 100.f);
	CHECK(LateShare > 0.45f && LateShare < 0.75f, "deep themes are %.0f%% of floors past 300", LateShare * 100.f);
	CHECK((int)SeenLate.size() == All.Num(), "only %d themes seen deep down: the old ones should still turn up", (int)SeenLate.size());

	// Each deep theme has its own ceiling look or masonry rules, music and ambience.
	using namespace DelveProps;
	CHECK(CeilingFor(TEXT("Engine Halls")) == ECeiling::Millframe && CeilingFor(TEXT("The Gloam")) == ECeiling::BasaltColumns
		&& CeilingFor(TEXT("Heartstone Deep")) == ECeiling::Sinews && CeilingFor(TEXT("Unmade Deep")) == ECeiling::Drift
		&& CeilingFor(TEXT("Petrified Court")) == ECeiling::Ribs, "deep theme ceilings");
	CHECK(DelveThemeScore::NumThemes == All.Num(), "a score for every theme (%d of %d)", DelveThemeScore::NumThemes, All.Num());
	CHECK(LightScale(TEXT("The Gloam")) < 0.8f && LightScale(TEXT("Forgotten Crypt")) == 1.f, "the Gloam is darker");
}

static void TestElements()
{
	using namespace DelveElements;
	FTargetState Dry;
	FTargetState Wet; Wet.bWet = true;
	FTargetState Chilled; Chilled.bChilled = true;
	FTargetState Burning; Burning.bBurning = true;
	FTargetState Venom; Venom.PoisonStacks = 3;
	FTargetState OneDose; OneDose.PoisonStacks = 1;
	FTargetState Cut; Cut.bBleeding = true;
	FTargetState Frozen; Frozen.bFrozen = true; Frozen.bWet = true;
	FTargetState Thawed = Wet; Thawed.bCanFreeze = false;
	FTargetState WetChilled = Wet; WetChilled.bChilled = true;

	CHECK(Find(EEnchant::Fire, Chilled) == EElementCombo::Steam, "fire on chill: steam");
	CHECK(Find(EEnchant::Ice, Burning) == EElementCombo::Steam, "frost on fire: steam");
	CHECK(Find(EEnchant::Fire, WetChilled) == EElementCombo::Steam, "steam beats douse");
	CHECK(Find(EEnchant::Fire, Frozen) == EElementCombo::Steam, "fire thaws the frozen with steam");
	CHECK(Find(EEnchant::Ice, Wet) == EElementCombo::Freeze, "frost on wet: freeze");
	CHECK(Find(EEnchant::Ice, Thawed) == EElementCombo::None, "no refreezing straight after a thaw");
	CHECK(Find(EEnchant::Ice, Frozen) == EElementCombo::None, "already frozen");
	CHECK(Find(EEnchant::Lightning, Wet) == EElementCombo::Conduct, "lightning on wet: conduct");
	CHECK(Find(EEnchant::Lightning, Dry) == EElementCombo::None, "lightning on dry: nothing");
	CHECK(Find(EEnchant::Fire, Wet) == EElementCombo::Douse, "fire on wet: douse");
	CHECK(Find(EEnchant::Fire, Venom) == EElementCombo::Flare, "fire on venom: flare");
	CHECK(Find(EEnchant::Fire, OneDose) == EElementCombo::None, "one dose isn't enough to flare");
	CHECK(Find(EEnchant::Fire, Cut) == EElementCombo::Cauterise, "fire on a wound: cauterise");
	CHECK(Find(EEnchant::Fire, Dry) == EElementCombo::None && Find(EEnchant::None, Chilled) == EElementCombo::None, "nothing to react with");
	for (EEnchant E : { EEnchant::Poison, EEnchant::Bloody, EEnchant::Vampiric, EEnchant::Light })
		CHECK(Find(E, Wet) == EElementCombo::None && Find(E, Burning) == EElementCombo::None && Find(E, Chilled) == EElementCombo::None, "element %d reacts", (int)E);
	CHECK(Shatters(true, Frozen) && !Shatters(false, Frozen) && !Shatters(true, Wet), "shatter needs a heavy blow on ice");
	CHECK(FromElement(EElement::Fire) == EEnchant::Fire && FromElement(EElement::Ice) == EEnchant::Ice && FromElement(EElement::Lightning) == EEnchant::Lightning
		&& FromElement(EElement::Blood) == EEnchant::Bloody && FromElement(EElement::Shadow) == EEnchant::None, "monster elements");
	CHECK(!KeepsStatus(EElementCombo::Steam) && !KeepsStatus(EElementCombo::Douse) && KeepsStatus(EElementCombo::Flare) && KeepsStatus(EElementCombo::Conduct), "which reactions keep the status");
	for (int c = 1; c <= (int)EElementCombo::Douse; ++c)
	{
		CHECK(FString(Callout((EElementCombo)c)).Len() > 0 && FString(Describe((EElementCombo)c)).Len() > 10, "combo %d unnamed", c);
		CHECK(Loudness(DelveSounds::Render(Delve::ComboSound((EElementCombo)c), 0)) > 300.0, "combo %d silent", c);
	}
	CHECK(EnemyCatalog::Themes()[5].Name.S.find("Flooded") != std::string::npos && IsFloodedTheme(5) && !IsFloodedTheme(4), "flooded theme index");
	CHECK(EnemyCatalog::Regular(EnemyCatalog::BogCorpse).bWet && !EnemyCatalog::Regular(EnemyCatalog::Skeleton).bWet, "wet bodies");
}

static void TestTrade()
{
	// The schedule: every 3-5 floors early on, stretching deeper down.
	for (int32 i = 0; i <= 100; ++i)
	{
		const float R = i / 100.f;
		const int32 Early = DelveTrade::FloorsUntilNext(1, R);
		CHECK(Early >= 3 && Early <= 5, "floor 1 gap %d", Early);
		CHECK(DelveTrade::FirstFloor(R) >= 3 && DelveTrade::FirstFloor(R) <= 5, "first trader floor %d", DelveTrade::FirstFloor(R));
		int32 Last = 0;
		for (int32 F : { 1, 10, 31, 61, 100, 200 })
		{
			const int32 Gap = DelveTrade::FloorsUntilNext(F, R);
			CHECK(Gap >= Last, "gap shrank going deeper (floor %d: %d < %d)", F, Gap, Last);
			Last = Gap;
		}
		const int32 Deep = DelveTrade::FloorsUntilNext(31, R);
		CHECK(Deep >= 6 && Deep <= 10, "floor 31 gap %d", Deep);
		const int32 Stock = DelveTrade::RollStock(R);
		CHECK(Stock >= 2 && Stock <= 4, "stock %d", Stock);
	}
	CHECK(DelveTrade::FloorsUntilNext(1, 0.f) == 3 && DelveTrade::FloorsUntilNext(1, 1.f) == 5, "gap ends");
	// Over a long expedition, traders thin out with depth.
	FRandomStream Rng(77);
	int32 Shallow = 0, Deeper = 0, Trials = 400;
	for (int32 t = 0; t < Trials; ++t)
	{
		for (int32 F = DelveTrade::FirstFloor(Rng.FRand()); F <= 150; F += DelveTrade::FloorsUntilNext(F, Rng.FRand()))
		{
			Shallow += F <= 30 ? 1 : 0;
			Deeper += F > 120 && F <= 150 ? 1 : 0;
		}
	}
	CHECK(Shallow > Deeper * 3, "traders don't thin out (%d shallow vs %d deep)", Shallow, Deeper);
	CHECK(Shallow / (float)Trials > 5.5f && Shallow / (float)Trials < 8.5f, "%.1f traders in the first 30 floors", Shallow / (float)Trials);
	// Prices.
	CHECK(DelveTrade::DraughtPrice(20) == 30 && DelveTrade::DraughtPrice(21) == 32, "draught markup");
	CHECK(DelveTrade::SellPrice(100) == 50 && DelveTrade::SellPrice(1) == 1 && DelveTrade::SellPrice(0) == 0, "half price");

	// Placement: asked for, a floor gets exactly one camp, in a safe keyless room; otherwise none.
	for (int32 Seed = 0; Seed < 300; ++Seed)
	{
		GGen = GGen ? GGen : new ADungeonGenerator();
		GGen->SetWantTrader(Seed % 3 != 0);
		BuildFloorLayout(1 + Seed % 60, 9000 + Seed);
		int32 Camps = 0;
		for (int32 i = 0; i < GGen->Nodes.Num(); ++i)
		{
			if (GGen->Nodes[i].Type == ERoomType::Trader)
			{
				++Camps;
				CHECK(i != 0 && GGen->Nodes[i].Keys.Num() == 0, "seed %d: trader camp in room %d (start or holds keys)", Seed, i);
			}
		}
		CHECK(Camps == (Seed % 3 != 0 ? 1 : 0), "seed %d: %d trader camps", Seed, Camps);
		CHECK(GGen->HasTrader() == (Camps > 0), "HasTrader");
	}
	GGen->SetWantTrader(false);
}

static void TestIcons()
{
	std::set<std::string> Shapes;
	for (int32 t = 1; t <= (int32)EItemType::Backpack; ++t)
	{
		const EItemType Type = (EItemType)t;
		const std::string Name = FString(Dungeon::TypeInfo(Type).Name).S;
		std::string Key;
		for (int32 Variant = 1; Variant >= 0; --Variant)
		{
		const TArray<FIconPiece>& Pieces = DelveIcons::ForType(Type, Variant == 1);
		CHECK(Pieces.Num() >= 3, "%s: icon has %d pieces", Name.c_str(), Pieces.Num());
		bool bHasMetal = false;
		Key.clear();
		for (const FIconPiece& Piece : Pieces)
		{
			bHasMetal |= Piece.Mat == EIconMat::Metal || Piece.Mat == EIconMat::Hide || Piece.Mat == EIconMat::Mail;
			if (Piece.Shape == EIconShape::Poly || Piece.Shape == EIconShape::Stroke)
			{
				CHECK(Piece.Points.Num() >= (Piece.Shape == EIconShape::Poly ? 3 : 2), "%s: shape with %d points", Name.c_str(), Piece.Points.Num());
				CHECK(Piece.Shape == EIconShape::Poly || Piece.Radii.Num() == Piece.Points.Num(), "%s: stroke radii don't match its points", Name.c_str());
				for (const FVector2D& A : Piece.Points)
				{
					CHECK(A.X >= -2.0 && A.X <= 102.0 && A.Y >= -2.0 && A.Y <= 102.0, "%s: point (%.1f, %.1f) outside the box", Name.c_str(), A.X, A.Y);
				}
				for (float Rr : Piece.Radii)
				{
					CHECK(Rr >= 0.f && Rr < 12.f, "%s: stroke radius %.1f", Name.c_str(), Rr);
				}
			}
			else
			{
				CHECK(Piece.R0 > 0.f && (Piece.Shape != EIconShape::Annulus || Piece.R1 > Piece.R0), "%s: bad radius", Name.c_str());
			}
			char Buf[64];
			std::snprintf(Buf, sizeof Buf, "%d%d:%.0f,%.0f;", (int)Piece.Shape, (int)Piece.Mat, Piece.Shape == EIconShape::Poly ? Piece.Points[0].X : Piece.A.X, Piece.Shape == EIconShape::Poly ? Piece.Points[0].Y : Piece.A.Y);
			Key += Buf;
		}
		CHECK(bHasMetal, "%s: nothing in the tier colour", Name.c_str());
		}
		Shapes.insert(Key);

		// Painted: a visible, mostly opaque picture in the middle, transparent corners, not one flat colour.
		for (int32 Tier : { 0, 4, 7, 10 })
		{
			DelveIcons::FPaintInput In;
			In.Type = Type;
			In.TierColor = Dungeon::TierColor(Tier);
			In.bLeather = Dungeon::TypeInfo(Type).bHide && (Tier == 0 || Tier == Dungeon::DragonTier);
			TArray<uint8> Px;
			DelveIcons::Paint(In, 48, Px);
			CHECK(Px.Num() == 48 * 48 * 4, "%s: painted %d bytes", Name.c_str(), Px.Num());
			int32 Opaque = 0, MinL = 255, MaxL = 0;
			for (int32 i = 0; i < 48 * 48; ++i)
			{
				if (Px[i * 4 + 3] > 200)
				{
					++Opaque;
					const int32 L = (Px[i * 4] + Px[i * 4 + 1] * 2 + Px[i * 4 + 2]) / 4;
					MinL = FMath::Min(MinL, L);
					MaxL = FMath::Max(MaxL, L);
				}
			}
			CHECK(Opaque > 48 * 48 / 12, "%s tier %d: only %d opaque pixels", Name.c_str(), Tier, Opaque);
			CHECK(Px[3] == 0 && Px[(48 * 48 - 1) * 4 + 3] < 140, "%s tier %d: corners not clear", Name.c_str(), Tier);
			CHECK(MaxL - MinL > 60, "%s tier %d: flat shading (%d..%d)", Name.c_str(), Tier, MinL, MaxL);
		}
	}
	CHECK((int)Shapes.size() == (int)EItemType::Backpack, "item icons repeat (%d distinct)", (int)Shapes.size());
	CHECK(DelveIcons::ForType(EItemType::None).Num() == 0, "an empty slot draws no icon");
}

static void TestWeaponSounds()
{
	const EItemType Weapons[] = { EItemType::ShortSword, EItemType::Longsword, EItemType::TwoHandedSword, EItemType::BattleAxe, EItemType::Halberd,
		EItemType::Mace, EItemType::Warhammer, EItemType::TwoHandedWarhammer, EItemType::Trident };
	std::set<int> Used;
	for (EItemType W : Weapons)
	{
		const FMoveSet& Set = DelveMoves::ForWeapon(W);
		TArray<FWeaponMove> All = Set.Light;
		All.Add(Set.Heavy);
		for (int32 i = 0; i < All.Num(); ++i)
		{
			const bool bHeavy = i == All.Num() - 1;
			const ESfx Swing = Delve::WeaponSwingSound(W, All[i], bHeavy);
			const ESfx Hit = Delve::WeaponHitSound(W, All[i]);
			CHECK(Swing != ESfx::Swing && Swing != ESfx::SwingHeavy && Swing != ESfx::Num, "weapon %d move %d uses the plain swing", (int)W, i);
			CHECK(Hit != ESfx::Num, "weapon %d move %d has no hit layer", (int)W, i);
			if (All[i].Spin > 0.f) CHECK(Swing == ESfx::SwingSpin, "spins whirl");
			if (All[i].IsStab()) CHECK(Swing == ESfx::SwingThrust && Hit == ESfx::HitPierce, "stabs hiss and pierce");
			Used.insert((int)Swing);
			Used.insert((int)Hit);
		}
	}
	CHECK(Delve::WeaponSwingSound(EItemType::Mace, DelveMoves::ForWeapon(EItemType::Mace).Light[0], false) != Delve::WeaponSwingSound(EItemType::Longsword, DelveMoves::ForWeapon(EItemType::Longsword).Light[0], false), "a mace and a sword sound alike");
	CHECK(Delve::WeaponHitSound(EItemType::Warhammer, DelveMoves::ForWeapon(EItemType::Warhammer).Light[0]) == ESfx::HitBlunt, "hammers thud");
	CHECK(Delve::WeaponHitSound(EItemType::None, DelveMoves::ForWeapon(EItemType::None).Light[0]) == ESfx::Num, "fists add no weapon layer");
	CHECK((int)Used.size() >= 8, "only %d different weapon sounds in use", (int)Used.size());
	for (ESfx S : { ESfx::SwingBlade, ESfx::SwingBladeHeavy, ESfx::SwingAxe, ESfx::SwingBlunt, ESfx::SwingBluntHeavy, ESfx::SwingThrust, ESfx::SwingSpin, ESfx::SwingRush, ESfx::ImpactSlam, ESfx::HitBlade, ESfx::HitBlunt, ESfx::HitPierce })
		for (int32 v = 0; v < DelveSounds::NumVariants(S); ++v)
			CHECK(Loudness(DelveSounds::Render(S, v)) > 300.0, "sound %d take %d is silent", (int)S, v);
}

static void TestReactiveMusic()
{
	// Every layer is exactly as long as the music under it, so they stay in step forever.
	for (EMusic Base : { EMusic::Dungeon, EMusic::Boss })
	{
		const int32 BaseLen = DelveSounds::RenderMusic(Base).Num();
		for (int32 Layer = 1; Layer <= 3; ++Layer)
		{
			const EMusic Over = UDelveAudio::LayerFor(Base, Layer);
			if (Over == EMusic::None) continue;
			const TArray<int16> Pcm = DelveSounds::RenderMusic(Over);
			CHECK(Pcm.Num() == BaseLen, "layer %d over music %d is %d samples, the music %d", Layer, (int)Base, Pcm.Num(), BaseLen);
			CHECK(Loudness(Pcm) > 400.0, "layer %d over music %d is silent", Layer, (int)Base);
		}
	}
	CHECK(UDelveAudio::LayerFor(EMusic::Dungeon, 1) == EMusic::DungeonTension && UDelveAudio::LayerFor(EMusic::Dungeon, 2) == EMusic::DungeonCombat
		&& UDelveAudio::LayerFor(EMusic::Dungeon, 3) == EMusic::DungeonDanger, "dungeon layers");
	CHECK(UDelveAudio::LayerFor(EMusic::Boss, 1) == EMusic::None && UDelveAudio::LayerFor(EMusic::Boss, 3) == EMusic::BossDanger, "boss layers");
	CHECK(UDelveAudio::LayerFor(EMusic::Town, 2) == EMusic::None, "town has no fight layers");
	CHECK(Loudness(DelveSounds::Render(ESfx::MusicAlarm, 0)) > 400.0, "alarm sting");

	// The score renders the same on worker threads (music is prewarmed in the background), side by side.
	{
		auto A = Async(EAsyncExecution::ThreadPool, [] { return DelveSounds::RenderMusic(EMusic::DungeonCombat); });
		auto B = Async(EAsyncExecution::ThreadPool, [] { return DelveSounds::RenderMusic(EMusic::Dungeon); });
		const TArray<int16> Combat = DelveSounds::RenderMusic(EMusic::DungeonCombat);
		const TArray<int16>& Threaded = A.Get();
		bool bSame = Threaded.Num() == Combat.Num();
		for (int32 i = 0; bSame && i < Combat.Num(); ++i) bSame = Threaded[i] == Combat[i];
		CHECK(bSame && B.Get().Num() == Combat.Num(), "background renders match");
	}

	// The mood: quiet when alone, tension with monsters about, combat only while fighting them,
	// danger with low health (fainter when alone).
	auto Mood = [](int32 Near, bool bFight, float Hp) { return Delve::FightMood(Near, bFight, Hp); };
	CHECK(Mood(0, false, 1.f).Tension == 0.f && Mood(0, false, 1.f).Combat == 0.f && Mood(0, false, 1.f).Danger == 0.f, "alone and healthy: just the music");
	CHECK(Mood(3, false, 1.f).Tension == 1.f && Mood(3, false, 1.f).Combat == 0.f, "monsters about: tension");
	CHECK(Mood(3, true, 1.f).Combat == 1.f, "fighting: combat");
	CHECK(Mood(0, true, 1.f).Combat == 0.f, "the last one's dead: the fight's over");
	CHECK(Mood(2, true, 0.6f).Danger == 0.f && Mood(2, true, 0.3f).Danger > 0.5f && Mood(2, true, 0.15f).Danger == 1.f, "danger with low health");
	CHECK(Mood(0, false, 0.15f).Danger == 0.5f, "alone and hurt: fainter");
}

static void TestThemeScores()
{
	using namespace DelveThemeScore;
	TArray<TArray<int32>> FirstPhrases;
	for (int32 Theme = 0; Theme < NumThemes; ++Theme)
	{
		const FStyle& S = Style(Theme);
		const int32 Length = FMath::RoundToInt(LoopSeconds(Theme) * 22050.f);
		TArray<int16> Parts[NumParts];
		for (int32 Part = 0; Part < NumParts; ++Part)
		{
			Parts[Part] = RenderPart(Theme, Part);
			CHECK(Parts[Part].Num() == Length, "theme %d part %d is %d samples, not %d", Theme, Part, Parts[Part].Num(), Length);
			CHECK(Loudness(Parts[Part]) > 400.0, "theme %d part %d is silent", Theme, Part);
			int32 Peak = 0;
			for (int32 i = 0; i < Parts[Part].Num(); ++i) Peak = std::max(Peak, std::abs((int32)Parts[Part][i]));
			CHECK(Peak < 26000, "theme %d part %d too hot (%d)", Theme, Part, Peak);
		}
		// Tunes land on a chord tone, stay in a singable range and actually move.
		for (int32 Fight = 0; Fight < 2; ++Fight)
		{
			int32 Lo = 1000, Hi = -1000;
			for (int32 c = 0; c < 12; ++c)
			{
				const TArray<int32> Notes = Tune(Theme, Fight == 1, c);
				const int32 R = ((Notes.Last() - S.Chords[c]) % 7 + 7) % 7;
				CHECK(R == 0 || R == 2 || R == 4, "theme %d chord %d: the phrase ends off the chord", Theme, c);
				for (int32 N : Notes) { Lo = std::min(Lo, N); Hi = std::max(Hi, N); }
				if (c == 0 && Fight == 0) FirstPhrases.Add(Notes);
			}
			CHECK(Hi - Lo >= 4 && Hi - Lo <= 14, "theme %d tune spans %d degrees", Theme, Hi - Lo);
		}
	}
	int32 Same = 0;
	for (int32 a = 0; a < FirstPhrases.Num(); ++a)
		for (int32 b = a + 1; b < FirstPhrases.Num(); ++b)
		{
			bool bEq = FirstPhrases[a].Num() == FirstPhrases[b].Num();
			for (int32 i = 0; bEq && i < FirstPhrases[a].Num(); ++i) bEq = FirstPhrases[a][i] - FirstPhrases[a][0] == FirstPhrases[b][i] - FirstPhrases[b][0];
			Same += bEq;
		}
	CHECK(Same <= 2, "%d pairs of themes open with the same tune shape", Same);

	// The audio player: each floor's dungeon music plays that theme's parts, renders ahead in the
	// background, and only a few themes stay cached.
	UDelveAudio* Audio = NewObject<UDelveAudio>();
	CHECK(Audio->MusicCode(EMusic::Dungeon) == UDelveAudio::ThemeCodeBase, "no theme yet: the crypt's music");
	Audio->SetMusicTheme(4);
	CHECK(Audio->MusicCode(EMusic::Dungeon) == UDelveAudio::ThemeCodeBase + 40 && Audio->MusicCode(EMusic::DungeonCombat) == UDelveAudio::ThemeCodeBase + 42
		&& Audio->MusicCode(EMusic::DungeonDanger) == UDelveAudio::ThemeCodeBase + 43, "frost's parts");
	CHECK(Audio->MusicCode(EMusic::Boss) == (int32)EMusic::Boss && Audio->MusicCode(EMusic::Town) == (int32)EMusic::Town, "boss and town untouched");
	Audio->PrewarmTheme(7);
	const TArray<int16> Direct = RenderPart(7, 2);
	const TArray<uint8>& Warm = Audio->LoopBytes(true, UDelveAudio::ThemeCodeBase + 72);
	CHECK(Warm.Num() == Direct.Num() * 2, "the prewarmed crystal fight is the full loop (%d bytes)", Warm.Num());
	Audio->LoopBytes(true, UDelveAudio::ThemeCodeBase + 40);
	Audio->LoopBytes(true, UDelveAudio::ThemeCodeBase + 10);   // a theme nobody needs any more
	Audio->EvictThemes();
	CHECK(Audio->LoopCache.Find(UDelveAudio::ThemeCodeBase + 40) && Audio->LoopCache.Find(UDelveAudio::ThemeCodeBase + 72)
		&& !Audio->LoopCache.Find(UDelveAudio::ThemeCodeBase + 10), "keeps the floor's and the next floor's music, drops the rest");
	// Regression: the background render slots were sized for ten themes, so prewarming or evicting a
	// deep theme ran off the end of the array.
	Audio->PrewarmTheme(NumThemes - 1);
	const TArray<uint8>& Deep = Audio->LoopBytes(true, UDelveAudio::ThemeCodeBase + (NumThemes - 1) * 10 + 1);
	CHECK(Deep.Num() == RenderPart(NumThemes - 1, 1).Num() * 2, "the last deep theme prewarms in full (%d bytes)", Deep.Num());
	Audio->SetMusicTheme(NumThemes - 2);
	Audio->EvictThemes();
	CHECK(true, "evicting with deep themes about doesn't crash");
}


static void TestSurfaces()
{
	using namespace DelveSurfaces;
	auto Linear = [](uint8 B) { const float X = B / 255.f; return X <= 0.04045f ? X / 12.92f : std::pow((X + 0.055f) / 1.055f, 2.4f); };
	for (int32 s = 0; s < static_cast<int32>(ESurface::Num); ++s)
	{
		const ESurface Surface = static_cast<ESurface>(s);
		const FSurfaceInfo& I = Info(Surface);
		CHECK(I.Name && I.Roughness > 0.f && I.Roughness <= 1.f, "surface %d roughness %f", s, I.Roughness);
		CHECK(I.Metallic == 0.f || I.Metallic == 1.f, "surface %d metallic", s);
		CHECK(I.TileCm > 1.f && I.NormalStrength > 0.f, "surface %d tiling", s);
		CHECK(I.bSkin == (Surface == ESurface::Skin), "only skin scatters light (%d)", s);

		constexpr int32 N = 64;
		TArray<uint8> D, Nm;
		PaintDetail(Surface, N, D);
		PaintNormal(Surface, N, Nm);
		CHECK(D.Num() == N * N * 4 && Nm.Num() == N * N * 4, "surface %d sizes", s);
		// Averages near x1, so a surface keeps the colour and roughness it was given.
		double Tint = 0.0, Rough = 0.0, Tint2 = 0.0, NZ = 0.0;
		for (int32 p = 0; p < N * N; ++p)
		{
			const float T = Linear(D[p * 4 + 1]) * 2.f;
			Tint += T; Tint2 += T * T;
			Rough += D[p * 4 + 3] / 255.0 * 2.0;
			const float X = Nm[p * 4 + 2] / 127.5f - 1.f, Y = Nm[p * 4 + 1] / 127.5f - 1.f, Z = Nm[p * 4 + 0] / 127.5f - 1.f;
			const float Len = std::sqrt(X * X + Y * Y + Z * Z);
			CHECK(Len > 0.95f && Len < 1.05f, "surface %d normal length %f", s, Len);
			CHECK(Z > 0.f, "surface %d normal faces out", s);
			NZ += Z;
		}
		Tint /= N * N; Rough /= N * N; NZ /= N * N;
		const double Spread = std::sqrt(std::max(0.0, Tint2 / (N * N) - Tint * Tint));
		CHECK(Tint > 0.7 && Tint < 1.15, "surface %d average tint %f", s, Tint);
		CHECK(Rough > 0.8 && Rough < 1.25, "surface %d average roughness x%f", s, Rough);
		CHECK(NZ > 0.75, "surface %d isn't all bumps (%f)", s, NZ);
		CHECK(Spread > (Surface == ESurface::Plain ? 0.002 : Surface == ESurface::Water ? -1.0 : 0.02), "surface %d has some pattern (%f)", s, Spread);
		// Seamless: the step across the wrap is no bigger than steps inside the texture.
		double Inside = 0.0, Across = 0.0;
		for (int32 y = 0; y < N; ++y)
		{
			for (int32 x = 0; x + 1 < N; ++x)
			{
				Inside += std::abs(D[(y * N + x) * 4 + 1] - D[(y * N + x + 1) * 4 + 1]);
			}
			Across += std::abs(D[(y * N + N - 1) * 4 + 1] - D[(y * N) * 4 + 1]);
		}
		Inside /= N * (N - 1); Across /= N;
		CHECK(Across <= Inside * 2.5 + 1.0, "surface %d tiles seamlessly (across %f, inside %f)", s, Across, Inside);
		// Mips: half size, normals still unit length.
		TArray<uint8> Half;
		Downsample(Nm, N, true, Half);
		CHECK(Half.Num() == (N / 2) * (N / 2) * 4, "surface %d mip size", s);
		const float HX = Half[2] / 127.5f - 1.f, HY = Half[1] / 127.5f - 1.f, HZ = Half[0] / 127.5f - 1.f;
		CHECK(std::abs(std::sqrt(HX * HX + HY * HY + HZ * HZ) - 1.f) < 0.05f, "surface %d mip normals", s);
	}
	// The same surface paints the same texture every time (the game makes them on any machine).
	TArray<uint8> A, B;
	PaintDetail(ESurface::Stone, 32, A);
	PaintDetail(ESurface::Stone, 32, B);
	bool bSame = true;
	for (int32 i = 0; i < A.Num(); ++i) bSame &= A[i] == B[i];
	CHECK(bSame, "textures are deterministic");

	CHECK(GuessFromColor(FLinearColor(0.3f, 0.3f, 0.32f)) == ESurface::Stone, "greys are stone");
	CHECK(GuessFromColor(FLinearColor(0.35f, 0.22f, 0.12f)) == ESurface::Wood, "browns are wood");
	CHECK(GuessFromColor(FLinearColor(1.f, 0.8f, 0.3f)) == ESurface::Plain, "bright glows stay plain");
	CHECK(ForMonster(TEXT("Skeleton Archer")) == ESurface::Bone, "skeletons are bone");
	CHECK(ForMonster(TEXT("Stone Golem")) == ESurface::Stone, "golems are stone");
	CHECK(ForMonster(TEXT("Giant Rat")) == ESurface::Hair, "rats are furry");
	CHECK(ForMonster(TEXT("Bat Matriarch")) == ESurface::Hair, "bats are furry");
	CHECK(ForMonster(TEXT("Grave Knight")) == ESurface::Metal, "knights are armour");
	CHECK(ForMonster(TEXT("Mimic")) == ESurface::Wood, "mimics are chests");
	// Creature surfaces: each kind of monster gets the skin that fits it, bosses included by name.
	CHECK(ForMonster(TEXT("Mire Serpent")) == ESurface::Scales && ForMonster(TEXT("Slagback")) == ESurface::Scales, "serpents and slagbacks are scaled");
	CHECK(ForMonster(TEXT("Giant Spider")) == ESurface::Chitin && ForMonster(TEXT("Broodmother")) == ESurface::Chitin, "spiders are shelled");
	CHECK(ForMonster(TEXT("Ooze Tyrant")) == ESurface::Slime && ForMonster(TEXT("Crystal Sentinel")) == ESurface::Crystal, "oozes are slime, crystal things are crystal");
	CHECK(ForMonster(TEXT("Wraith")) == ESurface::Mist && ForMonster(TEXT("Fungal Behemoth")) == ESurface::Fungus && ForMonster(TEXT("Mushroom Brute")) == ESurface::Fungus, "spirits are mist, mushrooms are fungus");
	CHECK(ForMonster(TEXT("Dusk Moth Queen")) == ESurface::Hair, "moths stay furry");
	{
		FItemData Chain; Chain.Type = EItemType::ChainArmour;
		FItemData Plate; Plate.Type = EItemType::PlateArmour;
		CHECK(DelveModels::ItemPalette(Chain).Surface(EModelRole::Metal) == ESurface::Mail && DelveModels::ItemPalette(Plate).Surface(EModelRole::Metal) == ESurface::Metal,
			"mail armour shows rings, plate stays plain metal");
		FItemData Sword; Sword.Type = EItemType::Longsword;
		const FModelPalette SP = DelveModels::ItemPalette(Sword);
		CHECK(SP.Surface(EModelRole::Trim) == ESurface::Iron && SP.Surface(EModelRole::Gem) == ESurface::Gem && SP.Surface(EModelRole::Metal) == ESurface::Metal,
			"gear: hammered iron fittings and cut gems, bright metal blades");
		CHECK(FModelPalette().Surface(EModelRole::Gem) == ESurface::Plain && FModelPalette().Surface(EModelRole::Trim) == ESurface::Metal,
			"other models (potions, monsters) keep their gem and trim surfaces");
		CHECK(Info(ESurface::Gem).TileCm < 10.f && Info(ESurface::Gem).Glow > 0.f, "gem facets are jeweller-sized and glint");
	}
	CHECK(ForMonster(TEXT("Slime Monarch")) == ESurface::Slime, "slimes are wet ooze");
	CHECK(ForMonster(TEXT("Zombie")) == ESurface::Skin, "zombies are skin");
	CHECK(ForMonster(TEXT("Rotting Abomination")) == ESurface::Skin, "abominations are skin");
	for (const FEnemyDef& Def : EnemyCatalog::Regulars())
	{
		const FModelPalette P = DelveModels::EnemyPalette(Def);
		CHECK(P.Surface(EModelRole::Body) == ForMonster(Def.Name), "%s body surface", Def.Name.S.c_str());
		CHECK(P.Surface(EModelRole::Metal) == ESurface::Metal, "monster weapons are metal");
	}
	const FModelPalette Hero = DelveModels::AdventurerPalette();
	CHECK(Hero.Surface(EModelRole::Body) == ESurface::Cloth, "the gambeson is cloth");
	CHECK(Hero.Surface(EModelRole::Skin) == ESurface::Skin && Hero.Surface(EModelRole::Hair) == ESurface::Hair, "hero skin and hair");
	CHECK(Hero.Surface(EModelRole::Leather) == ESurface::Leather && Hero.Surface(EModelRole::Grip) == ESurface::Leather, "hero leather");

	// Runtime textures: a full mip chain, linear for normals.
	UTexture2D* Detail = Texture(ESurface::Wood, false);
	UTexture2D* Bumps = Texture(ESurface::Wood, true);
	CHECK(Detail && Bumps && Detail != Bumps, "textures made");
	if (Detail && Bumps)
	{
		CHECK(Detail->GetPlatformData()->Mips.Num() == 9, "256 down to 1 is 9 mips (%d)", Detail->GetPlatformData()->Mips.Num());
		CHECK(Detail->GetPlatformData()->Mips[8].BulkData.Bytes.size() == 4, "last mip is one texel");
		CHECK(Detail->SRGB && !Bumps->SRGB, "detail sRGB, normals linear");
		CHECK(Texture(ESurface::Wood, false) == Detail, "textures are made once");
	}
	// No master materials in the mock: no material, no crash.
	CHECK(Dungeon::ApplySurface(nullptr, FLinearColor::White, ESurface::Stone) == nullptr, "null component");
	UStaticMeshComponent Mesh;
	CHECK(Dungeon::ApplySurface(&Mesh, FLinearColor::White, ESurface::Skin, 0, true, false) == nullptr, "falls back quietly");
}


// Room pieces: every theme dresses its rooms with its own kit, nothing blocks a doorway, pieces stay
// inside the room, lights stay within budget, and instancing keeps the mesh count down.
static void TestRoomDressing()
{
	using namespace DelveProps;
	// Every piece builds, with sensible parts.
	FDungeonTheme Theme = EnemyCatalog::Themes()[0];
	const FStyle Style = MakeStyle(Theme);
	for (int32 k = 0; k < static_cast<int32>(EKind::Num); ++k)
	{
		for (int32 Rep = 0; Rep < 20; ++Rep)
		{
			const FProp P = Make(static_cast<EKind>(k), Style);
			CHECK(P.Parts.Num() >= 1 && P.Parts.Num() <= 400, "%s has %d parts", Name(static_cast<EKind>(k)), P.Parts.Num());
			for (const FPart& Part : P.Parts)
			{
				CHECK(Part.Size.X > 0.f && Part.Size.Y > 0.f && Part.Size.Z > 0.f, "%s: a part with no size", Name(P.Kind));
				CHECK(Part.Location.Z > -20.f && Part.Location.Z < Dungeon::WallHeight, "%s: a part below the floor or above the ceiling (%.0f)", Name(P.Kind), Part.Location.Z);
			}
			CHECK(P.HalfDepth > 0.f && P.HalfWidth > 0.f, "%s has no footprint", Name(P.Kind));
		}
	}
	// Placing: a part placed with yaw 90 swings its position round.
	FPart Part;
	Part.Location = FVector(10.0, 0.0, 5.0);
	const FTransform T = PlacePart(Part, FVector(100.0, 0.0, 0.0), 90.f);
	CHECK(FMath::Abs(T.T.X - 100.0) < 0.01 && FMath::Abs(T.T.Y - 10.0) < 0.01 && FMath::Abs(T.R.Yaw - 90.0) < 0.01, "placing turns parts with the piece");
	const FVector Up = RotateBy(FRotator(90.0, 0.0, 0.0), FVector(1.0, 0.0, 0.0));
	CHECK(FMath::Abs(Up.Z - 1.0) < 1e-6, "pitch lifts the nose");
	const FVector Right = RotateBy(FRotator(0.0, 90.0, 0.0), FVector(1.0, 0.0, 0.0));
	CHECK(FMath::Abs(Right.Y - 1.0) < 1e-6, "yaw turns right");

	// Whole floors in every theme.
	std::map<std::string, std::set<std::string>> ByTheme;
	std::map<std::string, int> Webs, Banners;
	int32 Rooms = 0, Pieces = 0, Parts = 0, NormalRooms = 0, SetPieces = 0, SetPieceFull = 0, ChapelsAndLibraries = 0, Runners = 0, RunesUnderRugs = 0;
	std::set<int> SetPieceKinds;
	for (int32 ThemeIndex = 0; ThemeIndex < EnemyCatalog::Themes().Num(); ++ThemeIndex)
	{
		for (int32 Seed = 1; Seed <= 6; ++Seed)
		{
			const int32 Floor = 2 + Seed * 3;
			BuildFloorLayout(Floor, Seed * 7919 + ThemeIndex * 31);
			const TArray<FDungeonNode>& N = GGen->Nodes;
			for (int32 i = 0; i < N.Num(); ++i)
			{
				ADungeonRoom* Room = new ADungeonRoom();
				GGen->Nodes[i].Room = Room;
				Room->Setup(GGen, i, Floor, ThemeIndex, N[i].Type == ERoomType::Boss ? 0 : INDEX_NONE);
				++Rooms;
				Pieces += Room->PropNames.Num();
				if (N[i].Type == ERoomType::Normal) { ++NormalRooms; if (Room->SetPiece != ESetPiece::None) { ++SetPieces; SetPieceKinds.insert((int)Room->SetPiece);
					auto Count = [&](const char* Kind) { int32 C = 0; for (const FString& S : Room->PropNames) C += S.S == Kind ? 1 : 0; return C; };
					switch (Room->SetPiece)
					{
					case ESetPiece::Library: SetPieceFull += Count("Bookshelf") >= 3 ? 1 : 0; break;
					case ESetPiece::Chapel: case ESetPiece::FloodedChapel: SetPieceFull += Count("Pew") >= 3 ? 1 : 0; break;
					case ESetPiece::MessHall: SetPieceFull += Count("Long table") >= 1 ? 1 : 0; break;
					case ESetPiece::Armoury: SetPieceFull += Count("Weapon rack") + Count("Armour stand") >= 3 ? 1 : 0; break;
					case ESetPiece::BoneVault: SetPieceFull += Count("Skull niche") + Count("Bones") >= 5 ? 1 : 0; break;
					default: SetPieceFull += Room->PropNames.Num() >= 6 ? 1 : 0; break;
					} } }
				const std::string ThemeName = EnemyCatalog::Themes()[ThemeIndex].Name.S;
				for (const FString& Name : Room->PropNames)
				{
					ByTheme[ThemeName].insert(Name.S);
					Webs[ThemeName] += Name.S == "Cobweb" ? 1 : 0;
					Banners[ThemeName] += Name.S == "Banner" ? 1 : 0;
				}
				const bool bRug = std::find_if(Room->PropNames.V.begin(), Room->PropNames.V.end(), [](const FString& S) { return S.S == "Rug"; }) != Room->PropNames.V.end();
				if (Room->SetPiece == ESetPiece::Chapel || Room->SetPiece == ESetPiece::Library) { ++ChapelsAndLibraries; Runners += bRug ? 1 : 0; }
				RunesUnderRugs += bRug && Room->Secret == ESecretKind::RunePlates ? 1 : 0;
				CHECK(Room->PropLights <= 2, "room has %d piece lights", Room->PropLights);
				int32 Instances = 0;
				for (UInstancedStaticMeshComponent* S : Room->Slabs) Instances += S ? S->GetInstanceCount() : 0;
				Parts += Instances;
				// Every instance sits inside the room's outline (grown by the wall's thickness).
				const TArray<FVector2D>& O = Room->Outline;
				auto InRoom = [&O](const FVector2D& P)
				{
					if (FFloorPlan::PointInPolygon(P, O)) return true;
					for (int32 e = 0; e < O.Num(); ++e)
					{
						const FVector2D A = O[e], B = O[(e + 1) % O.Num()], AB = B - A;
						const double T = FMath::Clamp(((P - A).X * AB.X + (P - A).Y * AB.Y) / FMath::Max(1e-9, AB.X * AB.X + AB.Y * AB.Y), 0.0, 1.0);
						if (FVector2D::Distance(P, A + AB * T) < Dungeon::WallThickness + 5.0) return true;
					}
					return false;
				};
				int32 Outside = 0, UnderWalls = 0;
				for (UInstancedStaticMeshComponent* S : Room->Slabs)
					for (const FTransform& X : S->Instances)
					{
						Outside += InRoom(FVector2D(X.T.X, X.T.Y)) ? 0 : 1;
						// Thin marks on the floor (stains, cracks, soot, puddles): wholly on the floor,
						// never running in under a wall, judged by the far reach of each piece.
						if (X.T.Z > 1.3 && X.T.Z < 2.5 && X.S.Z < 0.0065 && Room->Secret != ESecretKind::CrackedWall && Room->Secret != ESecretKind::HiddenEntrance)
						{
							const double Far = FMath::Max(X.S.X, X.S.Y) * 50.0;
							double Near = 1e30;
							for (int32 e = 0; e < O.Num(); ++e)
							{
								const FVector2D A = O[e], B = O[(e + 1) % O.Num()], AB = B - A, P(X.T.X, X.T.Y);
								const double T = FMath::Clamp(((P - A).X * AB.X + (P - A).Y * AB.Y) / FMath::Max(1e-9, AB.X * AB.X + AB.Y * AB.Y), 0.0, 1.0);
								Near = FMath::Min(Near, FVector2D::Distance(P, A + AB * T));
							}
							const bool bUnder = !FFloorPlan::PointInPolygon(FVector2D(X.T.X, X.T.Y), O) || Near - Far < Dungeon::WallThickness * 0.5 - 6.0;
							UnderWalls += bUnder ? 1 : 0;
							if (bUnder && getenv("DELVE_DEBUG")) printf("UNDER at %.0f %.0f %.1f size %.2f %.2f %.3f (near %.0f)\n", X.T.X, X.T.Y, X.T.Z, X.S.X, X.S.Y, X.S.Z, Near);
						}
					}
				CHECK(Outside == 0 || Room->Secret == ESecretKind::CrackedWall, "theme %d floor %d room %d: %d pieces outside the room", ThemeIndex, Floor, i, Outside);   // (the secret alcove lies beyond its wall)
				CHECK(UnderWalls == 0, "theme %d floor %d room %d: %d marks on the floor run in under a wall", ThemeIndex, Floor, i, UnderWalls);
				// Doorways stay reachable for a big monster.
				TArray<FVector2D> Path;
				for (const FRoomWallGap& Gap : Room->Gaps)
				{
					if (Gap.bSecret) continue;
					const FVector2D U = (Gap.B - Gap.A).GetSafeNormal();
					const FVector2D Inside = (Gap.A + Gap.B) * 0.5 + FVector2D(-U.Y, U.X) * 150.0;
					CHECK(Room->Nav.FindPath(FVector2D(0.0, 0.0), Inside, 110.f, Path), "theme %d floor %d room %d: pieces cut off a doorway", ThemeIndex, Floor, i);
				}
			}
		}
	}
	CHECK(Pieces >= Rooms * 4, "rooms are sparsely dressed: %d pieces in %d rooms", Pieces, Rooms);
	CHECK(ByTheme["Fungal Caverns"].count("Mushrooms") && ByTheme["Frost Hollows"].count("Icicles") && ByTheme["Crystal Grotto"].count("Crystals")
		&& ByTheme["Bone Ossuary"].count("Bones") && ByTheme["Ember Forge"].count("Anvil") && ByTheme["Forgotten Crypt"].count("Sarcophagus")
		&& ByTheme["Cultist Sanctum"].count("Altar") && ByTheme["Overgrown Halls"].count("Roots") && ByTheme["Flooded Ruins"].count("Puddle")
		&& ByTheme["Rat Warrens"].count("Hay"), "every theme shows its own pieces");
	CHECK(!ByTheme["Fungal Caverns"].count("Pilaster") && ByTheme["Forgotten Crypt"].count("Pilaster"), "caves have rough walls, halls have pilasters");
	CHECK(SetPieces > NormalRooms / 6 && SetPieces < NormalRooms / 3, "about a quarter of combat rooms are set pieces (%d of %d)", SetPieces, NormalRooms);
	CHECK((int)SetPieceKinds.size() == static_cast<int32>(ESetPiece::Num) - 1, "every set piece turns up (%d kinds)", (int)SetPieceKinds.size());
	CHECK(SetPieceFull >= SetPieces * 8 / 10, "set pieces are properly furnished (%d of %d)", SetPieceFull, SetPieces);
	std::printf("        %d of %d combat rooms were set pieces, %d fully furnished\n", SetPieces, NormalRooms, SetPieceFull);
	// Finishing touches: cobwebs where spiders would live, banners everywhere, runners down chapels and libraries.
	CHECK(Webs["Forgotten Crypt"] > 20 && Webs["Bone Ossuary"] > 20 && Webs["Rat Warrens"] > 10, "cobwebs in the crypt, ossuary and warrens (%d, %d, %d)", Webs["Forgotten Crypt"], Webs["Bone Ossuary"], Webs["Rat Warrens"]);
	CHECK(Webs["Ember Forge"] == 0 && Webs["Frost Hollows"] == 0 && Webs["Crystal Grotto"] == 0, "no spiders in the forge, the frost or the crystal halls");
	for (const auto& KV : Banners) CHECK(KV.second > 10, "%s hangs banners (%d)", KV.first.c_str(), KV.second);
	CHECK(ChapelsAndLibraries == 0 || Runners * 10 >= ChapelsAndLibraries * 7, "runners down most chapels and libraries (%d of %d)", Runners, ChapelsAndLibraries);
	CHECK(RunesUnderRugs == 0, "%d rugs hide rune plates", RunesUnderRugs);
	std::printf("        cobwebs: %d in the crypt, %d in the ossuary; runners in %d of %d chapels and libraries\n", Webs["Forgotten Crypt"], Webs["Bone Ossuary"], Runners, ChapelsAndLibraries);
	int32 Kinds = 0;
	for (auto& KV : ByTheme) Kinds = std::max<int32>(Kinds, (int32)KV.second.size());
	std::printf("        %d rooms dressed with %d pieces (%.1f a room, %.0f instanced parts a room)\n", Rooms, Pieces, Pieces / (double)Rooms, Parts / (double)Rooms);
}



// --surfaces DIR: the surface textures as raw BGRA (s<surface>_<0 detail, 1 normal>.raw), for the previews.
static void DumpSurfaces(const char* Dir)
{
	using namespace DelveSurfaces;
	for (int32 k = 0; k < static_cast<int32>(ESurface::Num); ++k)
	{
		for (int32 n = 0; n < 2; ++n)
		{
			TArray<uint8> B;
			if (n) PaintNormal(static_cast<ESurface>(k), TextureSize, B); else PaintDetail(static_cast<ESurface>(k), TextureSize, B);
			const std::string Path = std::string(Dir) + "/s" + std::to_string(k) + "_" + std::to_string(n) + ".raw";
			FILE* F = std::fopen(Path.c_str(), "wb");
			if (!F) return;
			for (int32 i = 0; i < B.Num(); ++i) std::fputc(B[i], F);
			std::fclose(F);
		}
	}
}

// --pieces: every room piece on its own, for the catalogue sheet.
static void DumpPieces(const char* Path)
{
	using namespace DelveProps;
	FILE* F = std::fopen(Path, "w");
	std::fprintf(F, "{\"pieces\": [\n");
	FMath::Gen().seed(77);
	for (int32 k = 0; k < static_cast<int32>(EKind::Num); ++k)
	{
		const EKind Kind = static_cast<EKind>(k);
		// Each piece in a theme that uses it.
		int32 ThemeIndex = 0;
		const char* Prefer = Kind == EKind::Mushrooms ? "Fungal" : Kind == EKind::Crystals ? "Crystal" : Kind == EKind::Icicles ? "Frost" : Kind == EKind::Roots ? "Overgrown"
			: Kind == EKind::Altar || Kind == EKind::RitualCircle ? "Cultist" : Kind == EKind::Anvil || Kind == EKind::Brazier || Kind == EKind::Workbench ? "Ember"
			: Kind == EKind::Puddle ? "Flooded" : Kind == EKind::Hay || Kind == EKind::Sacks ? "Rat" : Kind == EKind::Bones || Kind == EKind::SkullNiche ? "Ossuary"
			: Kind == EKind::Gearwork || Kind == EKind::Piston || Kind == EKind::Pipes || Kind == EKind::Coil || Kind == EKind::Scrap ? "Engine"
			: Kind == EKind::Basalt || Kind == EKind::Mirror || Kind == EKind::Ash ? "Gloam"
			: Kind == EKind::Statue || Kind == EKind::Fountain || Kind == EKind::Throne ? "Petrified"
			: Kind == EKind::Veins || Kind == EKind::HeartMass ? "Heartstone" : Kind == EKind::FloatingStones || Kind == EKind::BrokenArch ? "Unmade" : "Crypt";
		for (int32 t = 0; t < EnemyCatalog::Themes().Num(); ++t) if (EnemyCatalog::Themes()[t].Name.S.find(Prefer) != std::string::npos) ThemeIndex = t;
		const FDungeonTheme& Theme = EnemyCatalog::Themes()[ThemeIndex];
		const FProp P = Make(Kind, MakeStyle(Theme));
		std::fprintf(F, "%s{\"name\": \"%s\", \"place\": %d, \"wall\": [%.3f, %.3f, %.3f], \"floor\": [%.3f, %.3f, %.3f], \"torch\": [%.3f, %.3f, %.3f], \"depth\": %.1f, \"width\": %.1f, \"parts\": [",
			k ? ",\n" : "", Name(Kind), (int)PlaceOf(Kind), Theme.Wall.R, Theme.Wall.G, Theme.Wall.B, Theme.Floor.R, Theme.Floor.G, Theme.Floor.B, Theme.Torch.R, Theme.Torch.G, Theme.Torch.B, P.HalfDepth, P.HalfWidth);
		for (int32 i = 0; i < P.Parts.Num(); ++i)
		{
			const FPart& Q = P.Parts[i];
			std::fprintf(F, "%s[%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d]", i ? "," : "", (int)Q.Shape, Q.Location.X, Q.Location.Y, Q.Location.Z,
				Q.Rotation.Pitch, Q.Rotation.Yaw, Q.Rotation.Roll, Q.Size.X / 100.0, Q.Size.Y / 100.0, Q.Size.Z / 100.0, Q.Color.R, Q.Color.G, Q.Color.B, (int)Q.Surface);
		}
		std::fprintf(F, "]}");
	}
	std::fprintf(F, "\n]}\n");
	std::fclose(F);
}


static void WriteRoom3D(FILE* F, ADungeonRoom* Room, int32 ThemeIndex, bool bFirstRoom, const char* Label);

// --setpieces: one room of each set piece, for the previews.
static void DumpSetPieces(const char* Path)
{
	using namespace DelveProps;
	FILE* F = std::fopen(Path, "w");
	std::fprintf(F, "{\"rooms\": [\n");
	bool bFirstRoom = true;
	for (int32 P = 1; P < static_cast<int32>(ESetPiece::Num); ++P)
	{
		bool bDone = false;
		for (int32 ThemeIndex = 0; ThemeIndex < EnemyCatalog::Themes().Num() && !bDone; ++ThemeIndex)
		{
			if (!SetPiecesFor(EnemyCatalog::Themes()[ThemeIndex].Name).Contains(static_cast<ESetPiece>(P))) continue;
			for (int32 Seed = 1; Seed < 60 && !bDone; ++Seed)
			{
				BuildFloorLayout(6, Seed * 977 + ThemeIndex);
				const TArray<FDungeonNode>& N = GGen->Nodes;
				for (int32 i = 0; i < N.Num() && !bDone; ++i)
				{
					ADungeonRoom* Room = new ADungeonRoom();
					GGen->Nodes[i].Room = Room;
					Room->Setup(GGen, i, 6, ThemeIndex, N[i].Type == ERoomType::Boss ? 0 : INDEX_NONE);
					const double A = FFloorPlan::Analyse(N[i].Outline, TArray<bool>()).Area;
					if (Room->SetPiece == static_cast<ESetPiece>(P) && A < 2.6e6 && Room->PropNames.Num() >= 8)
					{
						WriteRoom3D(F, Room, ThemeIndex, bFirstRoom, std::string(SetPieceName(Room->SetPiece)).c_str());
						bFirstRoom = false;
						bDone = true;
					}
				}
			}
		}
	}
	std::fprintf(F, "\n]}\n");
	std::fclose(F);
}

// --room3d: rooms of every theme, every instance, for the 3D previews.
static double DoorOpenness = 1.0;

static void WriteRoom3D(FILE* F, ADungeonRoom* Room, int32 ThemeIndex, bool bFirstRoom, const char* Label)
{
	std::fprintf(F, "%s{\"theme\": \"%s\", \"label\": \"%s\", \"floor\": [%.3f, %.3f, %.3f], \"outline\": [", bFirstRoom ? "" : ",\n", EnemyCatalog::Themes()[ThemeIndex].Name.S.c_str(), Label,
		Room->RoomFloorColor.R, Room->RoomFloorColor.G, Room->RoomFloorColor.B);
	for (int32 k = 0; k < Room->Outline.Num(); ++k) std::fprintf(F, "%s[%.1f, %.1f]", k ? ", " : "", Room->Outline[k].X, Room->Outline[k].Y);
	std::fprintf(F, "], \"pieces\": [");
	for (int32 k = 0; k < Room->PropNames.Num(); ++k) std::fprintf(F, "%s\"%s\"", k ? ", " : "", Room->PropNames[k].S.c_str());
	const FDungeonTheme& Th = EnemyCatalog::Themes()[ThemeIndex];
	std::fprintf(F, "], \"floorSurf\": %d, \"ceiling\": [%.3f, %.3f, %.3f], \"ceilSurf\": %d", (int)Room->FloorSurface, Th.Ceiling.R, Th.Ceiling.G, Th.Ceiling.B, (int)Room->CeilingSurface);
	std::fprintf(F, ", \"torch\": [%.3f, %.3f, %.3f], \"parts\": [", Room->RoomTorchColor.R, Room->RoomTorchColor.G, Room->RoomTorchColor.B);
	bool bFirst = true;
	// Doors in this room's doorways, opening into it (built here, since the test world spawns no actors).
	const double Openness = DoorOpenness;
	std::vector<std::array<double, 4>> DoorMarks;
	for (const FRoomWallGap& Gap : Room->Gaps)
	{
		if (Gap.bSecret) continue;
		ADungeonDoor* Door = new ADungeonDoor();
		Door->Setup(Room, Room, INDEX_NONE);
		const FVector2D U = (Gap.B - Gap.A).GetSafeNormal();
		DoorMarks.push_back({ (Gap.A.X + Gap.B.X) * 0.5, (Gap.A.Y + Gap.B.Y) * 0.5, -U.Y, U.X });
		const FVector2D In(-U.Y, U.X);
		const float DoorYaw = FMath::RadiansToDegrees(FMath::Atan2(In.Y, In.X));
		const FVector DoorAt((Gap.A.X + Gap.B.X) * 0.5, (Gap.A.Y + Gap.B.Y) * 0.5, Dungeon::DoorHeight * 0.5f);
		const float Ease = Openness * Openness * (3.0 - 2.0 * Openness);
		for (int32 c = 0; c < Door->LeafParts.Num(); ++c)
		{
			const bool bLeft = Door->PartSide[c] == 0;
			USceneComponent* Hinge = bLeft ? Door->HingeL.Get() : Door->HingeR.Get();
			const float HingeYaw = (bLeft ? -1.f : 1.f) * ADungeonDoor::OpenAngle * Ease;
			const FVector HingeAt = DelveProps::PlacePoint(Hinge->GetRelativeLocation(), FVector::ZeroVector, DoorYaw) + DoorAt;
			const FLinearColor Col = Door->PartColor[c];
			const int Shape = Door->PartMesh[c];
			for (const FTransform& X : Door->LeafParts[c]->Instances)
			{
				const FVector P = DelveProps::PlacePoint(DelveProps::PlacePoint(X.T, FVector::ZeroVector, HingeYaw), HingeAt, DoorYaw);
				std::fprintf(F, "%s[%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d]", bFirst ? "" : ",", Shape, P.X, P.Y, P.Z,
					X.R.Pitch, X.R.Yaw + HingeYaw + DoorYaw, X.R.Roll, X.S.X, X.S.Y, X.S.Z, Col.R, Col.G, Col.B, Door->PartSurface[c]);
				bFirst = false;
			}
		}
	}
	for (int32 c = 0; c < Room->Slabs.Num(); ++c)
	{
		const ADungeonRoom::FSlabKey& K = Room->SlabKeys[c];
		const int Shape = K.Mesh == Dungeon::CubePath ? 0 : K.Mesh == Dungeon::CylinderPath ? 1 : K.Mesh == Dungeon::SpherePath ? 2 : 3;
		for (const FTransform& X : Room->Slabs[c]->Instances)
		{
			std::fprintf(F, "%s[%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d]", bFirst ? "" : ",", Shape, X.T.X, X.T.Y, X.T.Z, X.R.Pitch, X.R.Yaw, X.R.Roll,
				X.S.X, X.S.Y, X.S.Z, K.Color.R, K.Color.G, K.Color.B, (int)K.Surface);
			bFirst = false;
		}
	}
	std::fprintf(F, "], \"doors\": [");
	for (size_t k = 0; k < DoorMarks.size(); ++k) std::fprintf(F, "%s[%.1f, %.1f, %.3f, %.3f]", k ? ", " : "", DoorMarks[k][0], DoorMarks[k][1], DoorMarks[k][2], DoorMarks[k][3]);
	std::fprintf(F, "], \"holes\": [");
	{
		const TArray<DelveLevels::FRect> Holes = Room->Levels.Holes();
		for (int32 h = 0; h < Holes.Num(); ++h)
		{
			const TArray<FVector2D> Q = Holes[h].Poly();
			std::fprintf(F, "%s[[%.1f, %.1f], [%.1f, %.1f], [%.1f, %.1f], [%.1f, %.1f]]", h ? ", " : "", Q[0].X, Q[0].Y, Q[1].X, Q[1].Y, Q[2].X, Q[2].Y, Q[3].X, Q[3].Y);
		}
	}
	std::fprintf(F, "], \"levels\": [");
	for (int32 l = 0; l < Room->Levels.Features.Num(); ++l)
	{
		const DelveLevels::FFeature& Ft = Room->Levels.Features[l];
		std::fprintf(F, "%s{\"kind\": \"%s\", \"c\": [%.1f, %.1f], \"u\": [%.4f, %.4f], \"hu\": %.1f, \"hv\": %.1f, \"z\": %.1f}", l ? ", " : "",
			Ft.Kind == DelveLevels::EKind::Pit ? "pit" : "balcony", Ft.Area.C.X, Ft.Area.C.Y, Ft.Area.U.X, Ft.Area.U.Y, Ft.Area.HU, Ft.Area.HV, Ft.Z);
	}
	std::fprintf(F, "], \"lights\": [");
	for (int32 l = 0; l < Room->Lights.Num(); ++l)
	{
		const FVector L = Room->Lights[l]->GetRelativeLocation();
		std::fprintf(F, "%s[%.1f, %.1f, %.1f]", l ? ", " : "", L.X, L.Y, L.Z);
	}
	std::fprintf(F, "]}");
}


static void DumpRooms3D(const char* Path)
{
	FILE* F = std::fopen(Path, "w");
	std::fprintf(F, "{\"rooms\": [\n");
	bool bFirstRoom = true;
	for (int32 ThemeIndex = 0; ThemeIndex < EnemyCatalog::Themes().Num(); ++ThemeIndex)
	{
		BuildFloorLayout(6, 4242 + ThemeIndex * 17);
		const TArray<FDungeonNode>& N = GGen->Nodes;
		int32 Best = -1;
		double BestArea = 1e30;
		for (int32 i = 0; i < N.Num(); ++i)
		{
			if (N[i].Type != ERoomType::Normal) continue;
			const double A = FFloorPlan::Analyse(N[i].Outline, TArray<bool>()).Area;
			if (FMath::Abs(A - 1.8e6) < BestArea) { BestArea = FMath::Abs(A - 1.8e6); Best = i; }   // a middling room, about 180 square metres
		}
		for (int32 i = 0; i < N.Num(); ++i)
		{
			ADungeonRoom* Room = new ADungeonRoom();
			GGen->Nodes[i].Room = Room;
			Room->Setup(GGen, i, 6, ThemeIndex, N[i].Type == ERoomType::Boss ? 0 : INDEX_NONE);
			if (i != Best) continue;
			WriteRoom3D(F, Room, ThemeIndex, bFirstRoom, "");
			bFirstRoom = false;
		}
	}
	std::fprintf(F, "\n]}\n");
	std::fclose(F);
}


// --stairs: boss rooms with their two stairways (each built for its route), for the choose-your-stairs preview.
static void DumpStairs(const char* Path)
{
	FILE* F = std::fopen(Path, "w");
	std::fprintf(F, "{\"scenes\": [\n");
	// (room theme, then each stairway's theme and boss)
	const int32 Scenes[][5] = { { 0, 3, 8 * 10 + 8, 4, 21 * 10 + 1 }, { 6, 7, 13 * 10 + 5, 9, 2 * 10 + 4 }, { 5, 8, 0 * 10 + 6, 1, 18 * 10 + 0 } };
	for (int32 s = 0; s < 3; ++s)
	{
		const int32 ThemeIndex = Scenes[s][0];
		BuildFloorLayout(9, 777 + s * 31);
		const TArray<FDungeonNode>& N = GGen->Nodes;
		ADungeonRoom* Boss = nullptr;
		for (int32 i = 0; i < N.Num(); ++i)
		{
			ADungeonRoom* Room = new ADungeonRoom();
			GGen->Nodes[i].Room = Room;
			Room->Setup(GGen, i, 9, ThemeIndex, N[i].Type == ERoomType::Boss ? 0 : INDEX_NONE);
			Boss = N[i].Type == ERoomType::Boss ? Room : Boss;
		}
		std::fprintf(F, "%s{\"floorTris\": [", s ? ",\n" : "");
		{
			const TArray<FVector>& V = Boss->FloorMesh->MockVerts;
			const TArray<int32>& T = Boss->FloorMesh->MockTris;
			for (int32 t = 0; t + 2 < T.Num() / 2; t += 3)   // (one winding)
				std::fprintf(F, "%s[%.1f,%.1f,%.1f,%.1f,%.1f,%.1f]", t ? "," : "", V[T[t]].X, V[T[t]].Y, V[T[t + 1]].X, V[T[t + 1]].Y, V[T[t + 2]].X, V[T[t + 2]].Y);
		}
		std::fprintf(F, "], \"room\": ");
		WriteRoom3D(F, Boss, ThemeIndex, true, "boss");
		FVector Spots[DelveStairs::NumRoutes];
		FVector Portal;
		FRotator Facing;
		Boss->BossExitSpots(Spots, Portal, Facing);
		const FVector Origin = Boss->GetActorLocation();
		std::fprintf(F, ", \"portal\": [%.1f, %.1f], \"stairs\": [", Portal.X - Origin.X, Portal.Y - Origin.Y);
		for (int32 r = 0; r < DelveStairs::NumRoutes; ++r)
		{
			const DelveStairs::FRoute Route{ Scenes[s][1 + r * 2], Scenes[s][2 + r * 2] };
			const DelveProps::FProp Well = DelveStairs::Stairwell(Route);
			const FLinearColor Omen = DelveStairs::OmenColor(Route.BossId);
			std::fprintf(F, "%s{\"at\": [%.1f, %.1f], \"yaw\": %.2f, \"name\": \"%s\", \"omen\": [\"%s\", \"%s\"], \"omenColor\": [%.3f, %.3f, %.3f], \"boss\": \"%s (%s)\", \"parts\": [",
				r ? ", " : "", Spots[r].X - Origin.X, Spots[r].Y - Origin.Y, Facing.Yaw, *DelveStairs::StairsName(Route.Theme), *DelveStairs::BossOmenLines(Route.BossId)[0], *DelveStairs::BossOmenLines(Route.BossId)[1],
				Omen.R, Omen.G, Omen.B, *EnemyCatalog::Boss(Route.BossId).Name, *EnemyCatalog::Boss(Route.BossId).Title);
			for (int32 k = 0; k < Well.Parts.Num(); ++k)
			{
				const DelveProps::FPart& P = Well.Parts[k];
				std::fprintf(F, "%s[%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d]", k ? "," : "", (int)P.Shape, P.Location.X, P.Location.Y, P.Location.Z,
					P.Rotation.Pitch, P.Rotation.Yaw, P.Rotation.Roll, P.Size.X / 100.f, P.Size.Y / 100.f, P.Size.Z / 100.f, P.Color.R, P.Color.G, P.Color.B, (int)P.Surface);
			}
			std::fprintf(F, "], \"lights\": [");
			for (int32 l = 0; l < Well.Lights.Num(); ++l) std::fprintf(F, "%s[%.1f, %.1f, %.1f]", l ? ", " : "", Well.Lights[l].Location.X, Well.Lights[l].Location.Y, Well.Lights[l].Location.Z);
			std::fprintf(F, "]}");
		}
		std::fprintf(F, "]}");
	}
	std::fprintf(F, "\n]}\n");
	std::fclose(F);
}

// --levels3d: rooms with balconies and pits, a few per theme, for the previews (render_levels.py).
static void DumpLevels3D(const char* Path, int32 PerTheme)
{
	FILE* F = std::fopen(Path, "w");
	std::fprintf(F, "{\"rooms\": [\n");
	bool bFirstRoom = true;
	for (int32 ThemeIndex = 0; ThemeIndex < EnemyCatalog::Themes().Num(); ++ThemeIndex)
	{
		int32 Found = 0, Pits = 0, Balconies = 0;
		for (int32 Seed = 0; Seed < 60 && Found < PerTheme; ++Seed)
		{
			BuildFloorLayout(6, 9100 + ThemeIndex * 131 + Seed);
			const TArray<FDungeonNode>& N = GGen->Nodes;
			for (int32 i = 0; i < N.Num() && Found < PerTheme; ++i)
			{
				ADungeonRoom* Room = new ADungeonRoom();
				GGen->Nodes[i].Room = Room;
				Room->Setup(GGen, i, 6, ThemeIndex, N[i].Type == ERoomType::Boss ? 0 : INDEX_NONE);
				if (Room->Levels.IsEmpty()) continue;
				const bool bPit = Room->Levels.Count(DelveLevels::EKind::Pit) > 0, bBalcony = Room->Levels.Count(DelveLevels::EKind::Balcony) > 0;
				// Alternate: a balcony, then a pit, then whatever comes.
				if (Found == 0 && !bBalcony) continue;
				if (Found == 1 && !bPit) continue;
				WriteRoom3D(F, Room, ThemeIndex, bFirstRoom, bPit && bBalcony ? "balcony and pit" : bPit ? "pit" : "balcony");
				bFirstRoom = false;
				++Found;
				Pits += bPit; Balconies += bBalcony;
			}
		}
	}
	std::fprintf(F, "\n]}\n");
	std::fclose(F);
}

// Save backups: three slots in rotation, the newest good one restored.
static void TestSaveBackups()
{
	CHECK(UDelveSaveGame::NumBackups == 3, "three backups kept");
	std::set<std::string> Names;
	for (int32 i = 0; i < UDelveSaveGame::NumBackups; ++i) Names.insert(UDelveSaveGame::BackupSlot(i).S);
	CHECK((int32)Names.size() == 3 && !Names.count(UDelveSaveGame::SlotName.S), "each backup has its own slot, apart from the main save");
	// Writing round the slots: 0, 1, 2, 0, 1...
	int32 Next = 0;
	std::vector<int32> Order;
	for (int32 k = 0; k < 7; ++k) { Order.push_back(Next); Next = UDelveSaveGame::NextBackupAfter(Next); }
	CHECK((Order == std::vector<int32>{ 0, 1, 2, 0, 1, 2, 0 }), "backups rotate, overwriting the oldest");
	CHECK(UDelveSaveGame::NextBackupAfter(-5) == 1 && UDelveSaveGame::NextBackupAfter(2) == 0, "a bad index can't escape the slots");
	// Restoring: the newest that exists and reads.
	CHECK(UDelveSaveGame::NewestBackup({ 0, 0, 0 }) == INDEX_NONE, "no backups: nothing to restore");
	CHECK(UDelveSaveGame::NewestBackup({ 100, 300, 200 }) == 1, "newest backup chosen");
	CHECK(UDelveSaveGame::NewestBackup({ 500, 0, 200 }) == 0, "a missing or broken backup is skipped");
	CHECK(UDelveSaveGame::NewestBackup({ 0, 0, 7 }) == 2, "even an old backup beats none");

	// Review fix: the save holds the worn slots and then the second weapon set (GetEquippedForSave), but
	// loading only took a list exactly as long as the worn slots, so every save (and every backup) was
	// thrown away and you started again with the starter kit.
	UDelveSaveGame Save;
	for (int32 s = 0; s < Dungeon::NumGearSlots + 2; ++s) Save.Equipped.Add(FItemData());   // as ADungeonCharacter writes it (SecondSet has 2)
	CHECK(UDelveSaveGame::SecondSetCells == 2, "the second set is a main hand and an off hand");
	CHECK(Save.HasReadableGear(), "a save as the game writes it (worn gear + second set) loads");
	Save.Equipped.SetNum(Dungeon::NumGearSlots);
	CHECK(Save.HasReadableGear(), "a save from before the second weapon set still loads");
	Save.Equipped.SetNum(5);
	CHECK(!Save.HasReadableGear(), "a damaged gear list falls back to a backup");
	Save.Equipped.Reset();
	CHECK(!Save.HasReadableGear(), "an empty gear list falls back to a backup");
}

// Review fix: dying while the screen fades for the stairs or the portal. The death timer stands aside for
// a transition that's already running, and the transition then carried on as if you were alive: you came
// home (or went down) still dead, with nothing left to wake you, and through the portal the haul was kept.
static void TestDeathDuringFade()
{
	ADungeonGameMode* GM = new ADungeonGameMode();
	ADungeonCharacter* Player = new ADungeonCharacter();
	GM->Generator = new ADungeonGenerator();   // so a wrongful descent builds a floor instead of crashing
	UGameplayStatics::MockPlayerPawn = Player;
	UWorld::MockGameMode = GM;
	auto StartDead = [&]()
	{
		Player->GiveStarterKit();
		Player->Gold = 100;
		Player->bInTown = false;
		GM->bInTown = false;
		GM->bTransitionPending = true;
		GM->CurrentRun = FRunStats();
		GM->CurrentRun.bActive = true;
		GM->Floor = 4;
		Player->HaulGold = 60;
		FItemData Haul = Dungeon::MakeItem(EItemType::Mace, 9, 0.f);
		Haul.bUnbanked = true;
		Player->Pack[2] = Haul;
		Player->bDead = true;   // a bleed ticked you out after you stepped onto the stairs or into the portal
	};

	StartDead();
	GM->ReturnToTownSafe();
	CHECK(GM->bInTown && Player->bInTown, "through the portal: home");
	CHECK(!Player->IsDead(), "killed on the way through the portal, you still wake up at the inn");
	CHECK(Player->Gold == 100 && Player->HaulGold == 0 && Player->Pack[2].IsEmpty(), "and the haul is lost, as with any death (gold %d)", Player->Gold);
	CHECK(GM->LastRun.bDied, "the expedition counts as a death");

	StartDead();
	GM->AdvanceFloor();
	CHECK(GM->bInTown && Player->bInTown && GM->Floor == 4, "killed on the stairs: home, not one floor down");
	CHECK(!Player->IsDead() && Player->HaulGold == 0, "awake, haul lost");
	CHECK(!GM->bTransitionPending, "nothing left pending");

	UGameplayStatics::MockPlayerPawn = nullptr;
	UWorld::MockGameMode = nullptr;
}

// Choose your stairs: a slain boss leaves two stairways, each leading to its own theme and boss, marked with the
// theme's name and an omen of the boss (never its name).
static void TestStairsChoice()
{
	// Omens: one sentence per variant and one per build, never naming the boss or its kind.
	std::set<std::string> First, Second;
	for (int32 Id = 0; Id < EnemyCatalog::NumBosses(); ++Id)
	{
		const FEnemyDef& Boss = EnemyCatalog::Boss(Id);
		const FString Omen = DelveStairs::BossOmen(Id);
		const std::string O = *Omen;
		const size_t Split = O.find(". ");
		CHECK(Split != std::string::npos && O.back() == '.', "boss %d's omen is two sentences: %s", Id, O.c_str());
		if (Split == std::string::npos) continue;
		First.insert(O.substr(0, Split));
		Second.insert(O.substr(Split + 2));
		const std::string Proper = std::string(*Boss.Name).substr(0, std::string(*Boss.Name).find(' '));
		CHECK(!Omen.Contains(Proper.c_str(), ESearchCase::IgnoreCase) && !Omen.Contains(*Boss.Title, ESearchCase::IgnoreCase), "boss %d's omen gives its name away: %s", Id, O.c_str());
		// The variant line follows the boss's epithet.
		static const char* const Epithets[] = { "Smouldering", "Frostbound", "Stormcalled", "Venomous", "Bloodsoaked", "Gloomwreathed", "Ancient", "Frenzied", "Gilded", "Unyielding" };
		const int32 V = EnemyCatalog::BossVariant(Id);
		CHECK(V >= 0 && V < 10 && std::string(*Boss.Name).find(Epithets[V]) != std::string::npos, "boss %d (%s) is variant %d", Id, *Boss.Name, V);
		const FLinearColor C = DelveStairs::OmenColor(Id);
		CHECK(FMath::IsNearlyEqual(FMath::Max3(C.R, C.G, C.B), 1.f, 0.001f), "boss %d's lantern colour is lit to full", Id);
	}
	CHECK(First.size() == 10 && Second.size() == 6, "10 variant omens and 6 build omens (%zu, %zu)", First.size(), Second.size());
	CHECK(DelveStairs::BossOmen(-1).IsEmpty() && DelveStairs::BossOmen(EnemyCatalog::NumBosses()).IsEmpty(), "no omen for no boss");

	// Names: "Down to the Ember Forge".
	const TArray<FDungeonTheme>& Themes = EnemyCatalog::Themes();
	for (int32 t = 0; t < Themes.Num(); ++t)
	{
		const FString Name = DelveStairs::StairsName(t);
		CHECK(Name.Contains(Themes[t].Name) && Name.StartsWith(TEXT("Down to ")) && !Name.Contains(TEXT("the The "), ESearchCase::IgnoreCase), "stairway name for theme %d: %s", t, *Name);
	}
	CHECK(DelveStairs::StairsName(-1) == TEXT("Stairs Down"), "a stairway to nowhere is just stairs");
	CHECK(FString(TEXT("The Gloam")).StartsWith(TEXT("The ")) && !FString(TEXT("Thermal")).StartsWith(TEXT("The ")), "(the mock's StartsWith)");

	// The marker sits on the stairwell: the arch over its back wall, everything inside its footprint.
	for (int32 Id : { 0, 77, 249 })
	{
		const DelveProps::FProp Marker = DelveStairs::Marker({ Id % Themes.Num(), Id });
		bool bInside = Marker.Parts.Num() > 10 && Marker.Lights.Num() == 1;
		for (const DelveProps::FPart& P : Marker.Parts)
		{
			bInside &= FMath::Abs(P.Location.X) + P.Size.X * 0.5f <= DelveStairs::HoleHalf.X + 55.0 && FMath::Abs(P.Location.Y) + P.Size.Y * 0.5f <= 205.f && P.Location.Z - P.Size.Z * 0.5f >= -0.01f && P.Location.Z + P.Size.Z * 0.5f <= 365.f;
			bInside &= P.Location.X <= -DelveStairs::HoleHalf.X + 90.0;   // all of it at the back, clear of the steps you walk down
		}
		CHECK(bInside, "stairway marker %d stays on the stairwell's back wall", Id);
	}


	// Down into the floor: holes cut from the floor's triangles, exactly the stairwells' size.
	{
		const TArray<FVector2D> Square = { FVector2D(-1000, -1000), FVector2D(1000, -1000), FVector2D(1000, 1000), FVector2D(-1000, 1000) };
		TArray<int32> Tris;
		FFloorPlan::Triangulate(Square, Tris);
		TArray<DelveStairs::FHole> Holes;
		DelveStairs::FHole H1; H1.Centre = FVector2D(300, 200); H1.Yaw = 33.f; Holes.Add(H1);
		DelveStairs::FHole H2; H2.Centre = FVector2D(-400, -300); H2.Yaw = -90.f; Holes.Add(H2);
		TArray<FVector2D> V;
		TArray<int32> T;
		DelveStairs::CutHoles(Square, Tris, Holes, V, T);
		double Area = 0.0;
		bool bOutside = true;
		for (int32 t = 0; t + 2 < T.Num(); t += 3)
		{
			const FVector2D A = V[T[t]], B = V[T[t + 1]], C = V[T[t + 2]];
			Area += FMath::Abs((B.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (B.Y - A.Y)) * 0.5;
			const FVector2D Mid = (A + B + C) / 3.0;
			for (const DelveStairs::FHole& H : Holes) bOutside &= !H.Contains(Mid, -1.f);
		}
		const double HoleArea = 4.0 * DelveStairs::HoleHalf.X * DelveStairs::HoleHalf.Y;
		CHECK(FMath::Abs(Area - (4e6 - 2.0 * HoleArea)) < 1.0, "the floor less two holes: %.0f cm2 (expected %.0f)", Area, 4e6 - 2.0 * HoleArea);
		CHECK(bOutside, "no floor left over a hole");
		CHECK(H1.Contains(H1.ToRoom(DelveStairs::HoleHalf - FVector2D(1, 1))) && !H1.Contains(H1.ToRoom(FVector2D(DelveStairs::HoleHalf.X + 1, 0))) && !H1.Contains(H1.ToRoom(FVector2D(0, DelveStairs::HoleHalf.Y + 1))), "a hole is its stairwell's size, turned with it");
		// The stairwell goes down: steps below the floor from the lip, each lower than the last; the shaft is lined.
		const DelveProps::FProp Well = DelveStairs::Stairwell({ 3, 88 });
		float LastTop = 0.f;
		int32 Steps = 0, Below = 0;
		bool bDown = true;
		for (const DelveProps::FPart& P : Well.Parts)
		{
			const float Top = P.Location.Z + P.Size.Z * 0.5f;
			Below += Top <= 0.5f ? 1 : 0;
			if (FMath::IsNearlyEqual(P.Size.X, DelveStairs::StepTread) && P.Size.Z > 10.f && Top < 0.f)
			{
				bDown &= Top < LastTop && FMath::Abs(P.Location.X) + P.Size.X * 0.5f <= DelveStairs::HoleHalf.X + 0.5f;
				LastTop = Top;
				++Steps;
			}
		}
		CHECK(Steps == DelveStairs::NumSteps && bDown && FMath::IsNearlyEqual(LastTop, DelveStairs::BottomZ, 0.5f) && LastTop <= -340.f, "%d steps going down from the lip to %.0f cm below the floor", Steps, LastTop);
		// At the foot: a landing, and a doorway in the far wall with a passage beyond it into the dark.
		int32 Landing = 0, Beyond = 0, Wall = 0;
		bool bOpening = true;
		const float DoorTop = DelveStairs::BottomZ + DelveStairs::DoorHeight;
		for (const DelveProps::FPart& P : Well.Parts)
		{
			const float Top = P.Location.Z + P.Size.Z * 0.5f, Bottom = P.Location.Z - P.Size.Z * 0.5f;
			const float Back = P.Location.X - P.Size.X * 0.5f, Front = P.Location.X + P.Size.X * 0.5f;
			Landing += FMath::IsNearlyEqual(Top, DelveStairs::BottomZ, 0.5f) && Back <= -DelveStairs::HoleHalf.X + 0.5f && P.Size.Y >= DelveStairs::HoleHalf.Y * 2.0 - 1.0 ? 1 : 0;
			Beyond += Front <= -DelveStairs::HoleHalf.X - 20.f + 0.5f && Back < -DelveStairs::HoleHalf.X - 100.f ? 1 : 0;
			// Nothing in the far wall's plane fills the doorway itself.
			if (FMath::Abs(P.Location.X - (-DelveStairs::HoleHalf.X - 10.0)) < 1.0)
			{
				++Wall;
				const bool bAcross = FMath::Abs(P.Location.Y) - P.Size.Y * 0.5f < DelveStairs::DoorWidth * 0.5f - 1.f;
				bOpening &= !(bAcross && Bottom < DoorTop - 1.f && Top > DelveStairs::BottomZ + 1.f);
			}
		}
		CHECK(Landing == 1 && Beyond >= 4 && Wall >= 3 && bOpening, "a landing (%d), a far wall (%d pieces) with an open doorway, and a passage beyond it (%d)", Landing, Wall, Beyond);
		CHECK(Below >= Steps + 10, "the steps and the lined shaft are all below the floor (%d parts)", Below);
	}
	// Boss rooms: two holes, clear of the walls, the doorways and each other, nothing lying over them, and lids on
	// them until the boss falls.
	for (int32 Seed = 0; Seed < 30; ++Seed)
	{
		BuildFloorLayout(5 + Seed, 9100 + Seed * 13);
		const TArray<FDungeonNode>& N = GGen->Nodes;
		for (int32 i = 0; i < N.Num(); ++i)
		{
			if (N[i].Type != ERoomType::Boss) continue;
			ADungeonRoom* Room = new ADungeonRoom();
			GGen->Nodes[i].Room = Room;
			Room->Setup(GGen, i, 5 + Seed, Seed % Themes.Num(), 0);
			const TArray<DelveStairs::FHole>& Holes = Room->GetFloorHoles();
			CHECK(Holes.Num() == 2 && Room->HoleLids.Num() == 2, "boss room %d: two holes with lids", Seed);
			if (Holes.Num() != 2) continue;
			const TArray<FVector2D> Inside = Room->Nav.GetOutline();   // (the walkable outline: inside the walls)
			bool bClear = true;
			for (const DelveStairs::FHole& H : Holes)
			{
				for (const FVector2D& C : H.Corners(45.f)) bClear &= FDelveNav::PointInPolygon(C, Inside);
				for (const FRoomWallGap& Gap : Room->Gaps) bClear &= FDelveNav::PointSegmentDistance(H.Centre, Gap.A, Gap.B) >= 470.f;
			}
			for (const FVector2D& C : Holes[0].Corners(45.f)) bClear &= !Holes[1].Contains(C, 45.f);
			if (!bClear && getenv("DELVE_DEBUG"))
			{
				for (const DelveStairs::FHole& H : Holes)
				{
					int32 In = 0; for (const FVector2D& C : H.Corners(45.f)) In += FDelveNav::PointInPolygon(C, Inside) ? 1 : 0;
					double Door = 1e9; for (const FRoomWallGap& Gap : Room->Gaps) Door = FMath::Min(Door, (double)FDelveNav::PointSegmentDistance(H.Centre, Gap.A, Gap.B));
					std::printf("      hole at %.0f,%.0f yaw %.0f: %d/4 corners inside, nearest door %.0f; room area %.0f m2\n", H.Centre.X, H.Centre.Y, H.Yaw, In, Door, FFloorPlan::Analyse(Room->Outline, TArray<bool>()).Area / 1e4);
				}
			}
			CHECK(bClear, "boss room %d: the stairwells stand inside the walls, clear of every doorway and of each other", Seed);
			int32 Over = 0;
			for (int32 c = 0; c < Room->Slabs.Num(); ++c)
				for (const FTransform& X : Room->Slabs[c]->Instances)
					for (const DelveStairs::FHole& H : Holes)
						Over += X.T.Z - X.S.Z * 50.f < 40.f && H.Contains(FVector2D(X.T.X, X.T.Y), 0.f) ? 1 : 0;
			CHECK(Over == 0, "boss room %d: %d things stand or lie over a hole", Seed, Over);
			double Area = 0.0;
			const TArray<FVector>& V = Room->FloorMesh->MockVerts;
			const TArray<int32>& T = Room->FloorMesh->MockTris;
			for (int32 t = 0; t + 2 < T.Num() / 2; t += 3)   // (the mesh holds each triangle twice, once per winding)
				Area += FMath::Abs((V[T[t + 1]].X - V[T[t]].X) * (V[T[t + 2]].Y - V[T[t]].Y) - (V[T[t + 2]].X - V[T[t]].X) * (V[T[t + 1]].Y - V[T[t]].Y)) * 0.5;
			const double Want = FFloorPlan::Analyse(Room->Outline, TArray<bool>()).Area - 8.0 * DelveStairs::HoleHalf.X * DelveStairs::HoleHalf.Y;
			CHECK(FMath::Abs(Area - Want) < 10.0, "boss room %d: the floor has its two holes (%.0f cm2, expected %.0f)", Seed, Area, Want);
			FVector Spots[DelveStairs::NumRoutes]; FVector Portal; FRotator Facing;
			Room->BossExitSpots(Spots, Portal, Facing);
			const FVector2D Rel(Spots[1].X - Room->GetActorLocation().X, Spots[1].Y - Room->GetActorLocation().Y);
			CHECK(FVector2D::Distance(Rel, Holes[1].Centre) < 1.0 && FMath::IsNearlyEqual(static_cast<float>(Facing.Yaw), Holes[1].Yaw, 0.01f), "boss room %d: the stairs go where the holes are (%.0f,%.0f vs %.0f,%.0f; yaw %.1f vs %.1f)", Seed, Rel.X, Rel.Y, Holes[1].Centre.X, Holes[1].Centre.Y, Facing.Yaw, Holes[1].Yaw);
			for (UStaticMeshComponent* Lid : Room->HoleLids) CHECK(!Lid->bHiddenInGame, "boss room %d: a lid covers each hole during the fight", Seed);
			Room->OpenFloorHoles();
			for (UStaticMeshComponent* Lid : Room->HoleLids) CHECK(Lid->bHiddenInGame, "boss room %d: the lids go once the boss falls", Seed);
			break;
		}
	}

	// The game mode rolls two routes: two themes, neither this floor's, and two fresh, different bosses.
	ADungeonGameMode* GM = new ADungeonGameMode();
	ADungeonCharacter* Player = new ADungeonCharacter();
	GM->Generator = new ADungeonGenerator();
	UGameplayStatics::MockPlayerPawn = Player;
	UWorld::MockGameMode = GM;
	GM->Floor = 7;
	GM->ThemeIndex = 3;
	for (int32 b = 0; b < 40; ++b) GM->BossesThisExpedition.Add(b * 5);
	std::set<int32> ThemesSeen[2];
	bool bOk = true;
	for (int32 i = 0; i < 400; ++i)
	{
		GM->RollStairsRoutes();
		const DelveStairs::FRoute& A = GM->GetStairsRoute(0);
		const DelveStairs::FRoute& B = GM->GetStairsRoute(1);
		bOk &= A.IsSet() && B.IsSet() && A.Theme != B.Theme && A.Theme != 3 && B.Theme != 3;
		bOk &= A.BossId != B.BossId && !GM->BossesThisExpedition.Contains(A.BossId) && !GM->BossesThisExpedition.Contains(B.BossId);
		ThemesSeen[0].insert(A.Theme);
		ThemesSeen[1].insert(B.Theme);
	}
	CHECK(bOk, "every roll: two different themes (not this floor's) and two different bosses not met this expedition");
	int32 OpenThemes = 0;   // (themes open on floor 8 other than this floor's: the deep ones wait for their depth)
	for (int32 t = 0; t < Themes.Num(); ++t) OpenThemes += t != 3 && EnemyCatalog::ThemeWeight(t, 8) > 0.f;
	bool bShallow = true;
	for (const std::set<int32>& Seen : ThemesSeen)
	{
		for (const int32 t : Seen) bShallow &= EnemyCatalog::ThemeWeight(t, 8) > 0.f;
	}
	CHECK(bShallow, "no stairway leads to a deep theme before its depth");
	CHECK(static_cast<int32>(ThemesSeen[0].size()) == OpenThemes && static_cast<int32>(ThemesSeen[1].size()) == OpenThemes, "either stairway can lead to any other open theme (%zu, %zu of %d)", ThemesSeen[0].size(), ThemesSeen[1].size(), OpenThemes);

	// Deep themes: on the floor above a debut, one of the stairways always leads to it.
	const TSet<int32> MetBefore = GM->BossesThisExpedition;
	for (int32 t = 0; t < Themes.Num(); ++t)
	{
		const int32 DebutFloor = Themes[t].MinFloor;
		if (DebutFloor <= 1 || EnemyCatalog::DebutTheme(DebutFloor) != t) continue;
		GM->Floor = DebutFloor - 1;
		GM->ThemeIndex = t == 0 ? 1 : 0;
		bool bOffered = true, bOther = false;
		for (int32 i = 0; i < 50; ++i)
		{
			GM->RollStairsRoutes();
			const int32 TA = GM->GetStairsRoute(0).Theme, TB = GM->GetStairsRoute(1).Theme;
			bOffered &= TA == t || TB == t;
			bOther |= (TA == t ? TB : TA) != t && TA != TB;
		}
		CHECK(bOffered && bOther, "floor %d: one stairway always leads to %s's debut, the other somewhere else", DebutFloor - 1, *Themes[t].Name);
		// Reached without a stairway (the first floor of a jump), the debut floor still shows it.
		GM->Floor = DebutFloor - 1;
		GM->UpcomingTheme = GM->ThemeIndex;
		GM->UpcomingBoss = -1;
		GM->RequestAdvanceFloor();
		GM->AdvanceFloor();
		CHECK(GM->Floor == DebutFloor && GM->ThemeIndex == t, "floor %d reached without a stairway is still %s (got %d)", DebutFloor, *Themes[t].Name, GM->ThemeIndex);
		GM->bTransitionPending = false;
	}
	GM->BossesThisExpedition = MetBefore;
	GM->Floor = 7;
	GM->ThemeIndex = 3;
	GM->RollStairsRoutes();

	// Taking a stairway: the next floor gets that route's theme and boss, and new routes are rolled.
	GM->bInTown = false;
	Player->bInTown = false;
	GM->CurrentRun = FRunStats();
	GM->CurrentRun.bActive = true;
	for (int32 Pick = 0; Pick < 2; ++Pick)
	{
		const DelveStairs::FRoute Route = GM->GetStairsRoute(Pick);
		GM->ChooseStairs(Pick);
		CHECK(GM->bTransitionPending && GM->UpcomingTheme == Route.Theme && GM->UpcomingBoss == Route.BossId, "stairway %d chosen: its theme and boss are next", Pick);
		const int32 FloorBefore = GM->Floor;
		GM->AdvanceFloor();
		CHECK(GM->Floor == FloorBefore + 1 && GM->ThemeIndex == Route.Theme && GM->BossId == Route.BossId, "down stairway %d: floor %d is theme %d with boss %d (got %d, %d)", Pick, GM->Floor, Route.Theme, Route.BossId, GM->ThemeIndex, GM->BossId);
		CHECK(GM->UpcomingBoss == -1 && GM->BossesThisExpedition.Contains(Route.BossId), "the chosen boss is used up");
		CHECK(GM->GetStairsRoute(0).Theme != GM->ThemeIndex && GM->GetStairsRoute(1).Theme != GM->ThemeIndex && GM->UpcomingTheme == GM->GetStairsRoute(0).Theme, "fresh routes for the floor below");
		GM->bTransitionPending = false;
	}
	// A boss already met (a stale choice) is never fought twice in one expedition.
	GM->UpcomingBoss = GM->BossId;
	GM->BuildFloor();
	CHECK(GM->BossesThisExpedition.Num() == 43, "a stale boss choice is ignored: a fresh boss instead (%d met)", GM->BossesThisExpedition.Num());
	// A plain descent (no stairway chosen, the debug console) still works.
	const int32 FloorBefore = GM->Floor;
	const DelveStairs::FRoute Plain = GM->GetStairsRoute(0);
	GM->RequestAdvanceFloor();
	GM->AdvanceFloor();
	CHECK(GM->Floor == FloorBefore + 1 && GM->ThemeIndex == Plain.Theme && !GM->BossesThisExpedition.Contains(-1), "a plain descent takes the first route's theme, with a boss picked fresh");
	// Nothing happens from town.
	GM->bInTown = true;
	GM->bTransitionPending = false;
	GM->UpcomingBoss = -1;
	GM->ChooseStairs(1);
	CHECK(!GM->bTransitionPending && GM->UpcomingBoss == -1, "no stairways in town");
	// A new expedition forgets the last one's choice.
	GM->UpcomingBoss = 12;
	GM->bInTown = true;
	GM->EnterDungeonNow();
	CHECK(GM->UpcomingBoss == -1 && GM->Floor == 1, "a new expedition starts with no boss chosen");

	UGameplayStatics::MockPlayerPawn = nullptr;
	UWorld::MockGameMode = nullptr;
}

// Review fixes in the loot code: a mimic's luck, the boss hoard's spare gear deep down, draughts in a hoard
// when you're full, and echo drops once you've caught up.
static void TestLootFixes()
{
	// Spare gear in the boss hoard: the nine levels holding the floor's level, at any depth. (TierOf stops at
	// the last tier, so from about floor 80 it was stuck at 117-125.)
	for (int32 Floor = 1; Floor <= 400; ++Floor)
	{
		const int32 Level = Dungeon::FloorItemLevel(Floor);
		const int32 Base = Dungeon::SpareGearBase(Floor);
		CHECK(Base <= Level && Level < Base + Dungeon::RatingsPerTier && Base % Dungeon::RatingsPerTier == 0,
			"floor %d: spare gear %d-%d holds the floor's level %d", Floor, Base, Base + 8, Level);
		if (Level < Dungeon::LastTierStart) CHECK(Base == Dungeon::TierOf(Level) * Dungeon::RatingsPerTier, "floor %d: the floor's own tier, as before", Floor);
	}

	ADungeonGameMode* GM = new ADungeonGameMode();
	ADungeonCharacter* Player = new ADungeonCharacter();
	UGameplayStatics::MockPlayerPawn = Player;
	UWorld::MockGameMode = GM;
	Player->GiveStarterKit();
	ADungeonRoom* Room = new ADungeonRoom();
	Room->Floor = 1;

	// A mimic's hoard: luck rolled once. At 60% luck, 1 and 2 extra items are each 30% likely (it was
	// rolled again before every item, so two extras came only 18% of the time).
	Player->Stats.Luck = 0.6f;
	const FEnemyDef& Mimic = EnemyCatalog::Regular(EnemyCatalog::Mimic);
	CHECK(Mimic.BonusLoot > 0, "the mimic has bonus loot");
	int32 Counts[3] = { 0, 0, 0 }, Odd = 0;
	const int32 Trials = 6000;
	for (int32 t = 0; t < Trials; ++t)
	{
		const int32 Extra = Room->RollMimicHoard(Mimic).Num() - Mimic.BonusLoot;
		if (Extra >= 0 && Extra <= 2) ++Counts[Extra]; else ++Odd;
	}
	CHECK(Odd == 0, "a mimic leaves its bonus loot plus 0-2 extras");
	CHECK(FMath::Abs(Counts[1] / float(Trials) - 0.3f) < 0.03f && FMath::Abs(Counts[2] / float(Trials) - 0.3f) < 0.03f,
		"luck adds 1 or 2 items 30%% of the time each (got %.2f and %.2f)", Counts[1] / float(Trials), Counts[2] / float(Trials));
	Player->Stats.Luck = 0.f;
	CHECK(Room->RollMimicHoard(Mimic).Num() == Mimic.BonusLoot, "no luck, no extras");

	// Echoes: a boss echo always rolls with your deepest at 4 on floor 1; caught up everywhere, there's none.
	GM->DeepestFloor = 4;
	for (int32 s = 0; s < Dungeon::NumGearSlots; ++s)
	{
		const EGearSlot Slot = static_cast<EGearSlot>(s);
		EItemType Type = EItemType::None;
		for (int32 t = 1; t < Dungeon::NumItemTypes && Type == EItemType::None; ++t)
		{
			if (Dungeon::FitsSlot(static_cast<EItemType>(t), Slot) && !(Slot == EGearSlot::MainHand && Dungeon::WeaponProfile(static_cast<EItemType>(t)).bTwoHanded)) Type = static_cast<EItemType>(t);
		}
		Player->Equipped[s] = Dungeon::MakeItem(Type, 30, 0.f);
	}
	int32 Echoes = 0;
	FItemData Echo;
	for (int32 t = 0; t < 200; ++t) Echoes += Room->RollEcho(Dungeon::EEchoSource::Boss, Echo) ? 1 : 0;
	CHECK(Echoes == 0, "caught up in every slot: no echo (got %d of 200)", Echoes);
	Player->Equipped[static_cast<int32>(EGearSlot::Neck)] = FItemData();
	bool bAllNeck = true;
	for (int32 t = 0; t < 50; ++t)
	{
		const bool bGot = Room->RollEcho(Dungeon::EEchoSource::Boss, Echo);
		bAllNeck &= bGot && Echo.Type == EItemType::Necklace;
	}
	CHECK(bAllNeck, "behind in one slot: the echo is for that slot");

	// A hoard's draughts when you're nearly full: what you can't carry stays behind.
	Player->Draughts = DelveHero::MaxDraughts - 1;
	TArray<FItemData> Left;
	const int32 DraughtsLeft = Player->GatherLoot(TArray<FItemData>(), 0, 2, Left);
	CHECK(Player->Draughts == DelveHero::MaxDraughts && DraughtsLeft == 1, "one draught taken, one left in the hoard (left %d)", DraughtsLeft);
	CHECK(Player->GatherLoot(TArray<FItemData>(), 0, 1, Left) == 1, "full: the draught stays");

	UGameplayStatics::MockPlayerPawn = nullptr;
	UWorld::MockGameMode = nullptr;
}

// Review fix: the controls reminder on the HUD was fixed text, so after rebinding it still named the old keys
// (the interaction prompts already followed the bindings).
static void TestControlsLine()
{
	FDelveSettings Settings;
	auto Has = [](const FString& Line, const char* Part) { return Line.S.find(Part) != std::string::npos; };
	const FString Dungeon0 = DelveInput::ControlsLine(Settings, false);
	const FString Town0 = DelveInput::ControlsLine(Settings, true);
	CHECK(Has(Dungeon0, "LMB attack") && Has(Dungeon0, "Q draught") && Has(Dungeon0, "E use") && Has(Dungeon0, "I inventory"), "default dungeon line: %s", Dungeon0.S.c_str());
	CHECK(Has(Town0, "WASD move") && Has(Town0, "E talk"), "default town line: %s", Town0.S.c_str());
	Settings.Bindings[static_cast<int32>(EDelveAction::Drink)][0] = EKeys::R;
	Settings.Bindings[static_cast<int32>(EDelveAction::Interact)][0] = EKeys::F;
	Settings.Bindings[static_cast<int32>(EDelveAction::MoveForward)][0] = EKeys::Up;
	const FString Dungeon1 = DelveInput::ControlsLine(Settings, false);
	const FString Town1 = DelveInput::ControlsLine(Settings, true);
	CHECK(Has(Dungeon1, "R draught") && !Has(Dungeon1, "Q draught"), "rebinding the draught changes the reminder: %s", Dungeon1.S.c_str());
	CHECK(Has(Dungeon1, "F use") && Has(Town1, "F talk"), "rebinding interact changes both reminders");
	CHECK(!Has(Town1, "WASD"), "rebinding a move key changes the move hint: %s", Town1.S.c_str());
}

// The whole profile, saved by the real ADungeonGameMode::SaveProfile and read back by LoadProfile (through
// the mock's save slots): gold, worn gear, both weapon sets, the pack's layout, the bank, records; the
// expedition's haul isn't saved; a damaged main save falls back to the newest backup.
static void TestSaveRoundTrip()
{
	ADungeonGameMode* GM = new ADungeonGameMode();
	ADungeonCharacter* Player = new ADungeonCharacter();
	UGameplayStatics::MockPlayerPawn = Player;
	UWorld::MockGameMode = GM;
	UGameplayStatics::MockNewSave = [] { return static_cast<USaveGame*>(new UDelveSaveGame()); };
	UGameplayStatics::MockSlots().clear();

	Player->GiveStarterKit();
	Player->bInTown = true;
	Player->Gold = 1234;
	Player->Draughts = 4;
	Player->Equipped[static_cast<int32>(EGearSlot::Head)] = Dungeon::MakeItem(EItemType::Helmet, 21, 0.f);
	Player->SecondSet[0] = Dungeon::MakeItem(EItemType::Halberd, 17, 0.f);
	FItemData Kept = Dungeon::MakeItem(EItemType::Gloves, 12, 0.f);
	FItemData Haul = Dungeon::MakeItem(EItemType::Mace, 30, 0.f);
	Haul.bUnbanked = true;
	Player->Pack[3] = Kept;
	Player->Pack[5] = Haul;
	Player->Bank[40] = Dungeon::MakeItem(EItemType::Ring, 8, 0.f);
	GM->DeepestFloor = 11;
	GM->Expeditions = 6;
	GM->Lifetime.Kills = 321;
	GM->SaveProfile(false, true);
	CHECK(UGameplayStatics::DoesSaveGameExist(UDelveSaveGame::SlotName, 0), "the profile is written");

	// A fresh start, then load.
	Player->GiveStarterKit();
	GM->DeepestFloor = 0;
	GM->Expeditions = 0;
	GM->Lifetime.Kills = 0;
	CHECK(GM->LoadProfile(Player), "the profile the game just wrote loads");
	CHECK(Player->Gold == 1234 && Player->Draughts == 4, "gold and draughts come back (gold %d)", Player->Gold);
	CHECK(Player->Equipped[static_cast<int32>(EGearSlot::Head)].Type == EItemType::Helmet && Player->Equipped[static_cast<int32>(EGearSlot::Head)].Level == 21, "worn gear comes back");
	CHECK(Player->SecondSet[0].Type == EItemType::Halberd && Player->SecondSet[0].Level == 17, "the second weapon set comes back");
	CHECK(Player->Pack.IsValidIndex(3) && Player->Pack[3].Type == EItemType::Gloves && Player->Pack[3].Level == 12, "the pack keeps its layout");
	CHECK(Player->Pack.IsValidIndex(5) && Player->Pack[5].IsEmpty(), "the expedition's haul isn't saved");
	CHECK(Player->Bank.IsValidIndex(40) && Player->Bank[40].Type == EItemType::Ring && Player->Bank[40].Properties.Num() > 0, "the bank comes back, jewellery properties too");
	CHECK(GM->DeepestFloor == 11 && GM->Expeditions == 6 && GM->Lifetime.Kills == 321, "progress and records come back");
	CHECK(GM->RestoredBackupFrom == 0, "the main save was used, not a backup");

	// The main save damaged: the backup written alongside it is used.
	UDelveSaveGame* Broken = new UDelveSaveGame();
	UGameplayStatics::MockSlots()[UDelveSaveGame::SlotName.S] = Broken;
	Player->GiveStarterKit();
	CHECK(GM->LoadProfile(Player) && Player->Gold == 1234, "a damaged main save falls back to the backup");
	CHECK(GM->RestoredBackupFrom > 0, "and says a backup was restored");

	UGameplayStatics::MockSlots().clear();
	UGameplayStatics::MockNewSave = nullptr;
	UGameplayStatics::MockPlayerPawn = nullptr;
	UWorld::MockGameMode = nullptr;
}


// Save versions: older saves are upgraded step by step, never wiped.
static UDelveSaveGame* OldStyleSave()
{
	// What an unversioned DelveProfile_v3 file reads back as: SaveVersion is missing, so it keeps its default.
	UDelveSaveGame* Save = new UDelveSaveGame();
	Save->Gold = 1234;
	Save->Draughts = 3;
	Save->Equipped.SetNum(Dungeon::NumGearSlots + 2);   // worn gear, then the second weapon set
	FItemData Sword;
	Sword.Type = EItemType::ShortSword;
	Sword.Level = 40;
	Sword.Enchant = EEnchant::Fire;
	Save->Equipped[0] = Sword;
	FItemData Ring;
	Ring.Type = EItemType::Ring;
	Ring.Level = 22;
	FItemProperty Luck;
	Luck.Type = EItemProperty::Luck;
	Luck.Roll = 77;
	Ring.Properties.Add(Luck);
	Save->Pack.SetNum(6);
	Save->Pack[4] = Ring;
	Save->Bank.SetNum(3);
	Save->Bank[2] = Sword;
	Save->DeepestFloor = 9;
	Save->Expeditions = 17;
	Save->BossesDefeated.Add(42);
	Save->BossesDefeated.Add(117);
	Save->LifetimeKills = 900;
	Save->LifetimeDeaths = 6;
	Save->LifetimeGold = 55000;
	Save->BestRenown = 3100;
	Save->LifetimeSecrets = 11;
	Save->SavedAt = 638000000000000000LL;
	Save->NextBackup = 2;
	return Save;
}

static void TestSaveVersions()
{
	CHECK(UDelveSaveGame::CurrentVersion >= 1, "versioned saves start at 1");
	UDelveSaveGame Fresh;
	CHECK(Fresh.SaveVersion == 0, "a missing version field reads as 0, the unversioned format");
	CHECK(UDelveSaveGame::SlotName.S == std::string("DelveProfile_v3"), "the slot keeps its name, so existing saves are still found");

	// Today's unversioned saves load with everything intact.
	UDelveSaveGame* Old = OldStyleSave();
	CHECK(Old->UpgradeToCurrent(), "an unversioned save loads");
	CHECK(Old->SaveVersion == UDelveSaveGame::CurrentVersion, "and is brought up to the current version");
	CHECK(Old->Gold == 1234 && Old->Draughts == 3, "gold and draughts kept");
	CHECK(Old->Equipped.Num() == Dungeon::NumGearSlots + 2 && Old->Equipped[0].Type == EItemType::ShortSword && Old->Equipped[0].Level == 40 && Old->Equipped[0].Enchant == EEnchant::Fire, "gear kept");
	CHECK(Old->Pack.Num() == 6 && Old->Pack[3].IsEmpty() && Old->Pack[4].Type == EItemType::Ring, "pack kept, gaps and all");
	CHECK(Old->Pack[4].Properties.Num() == 1 && Old->Pack[4].Properties[0].Type == EItemProperty::Luck && Old->Pack[4].Properties[0].Roll == 77, "jewellery properties kept");
	CHECK(Old->Bank.Num() == 3 && Old->Bank[2].Type == EItemType::ShortSword, "bank kept");
	CHECK(Old->DeepestFloor == 9 && Old->Expeditions == 17 && Old->BossesDefeated.Num() == 2 && Old->BossesDefeated[1] == 117, "progress kept");
	CHECK(Old->LifetimeKills == 900 && Old->LifetimeDeaths == 6 && Old->LifetimeGold == 55000 && Old->BestRenown == 3100 && Old->LifetimeSecrets == 11, "lifetime records kept");
	CHECK(Old->SavedAt == 638000000000000000LL && Old->NextBackup == 2, "backup bookkeeping kept, so the rotation carries on");
	CHECK(Old->BenchPieces == 0, "an older save starts with none of the enchanter's tools");
	CHECK(Old->UpgradeToCurrent() && Old->SaveVersion == UDelveSaveGame::CurrentVersion && Old->Gold == 1234, "upgrading twice changes nothing");
	delete Old;

	// Every version from the unversioned format up has a step to the current one.
	for (int32 V = 0; V <= UDelveSaveGame::CurrentVersion; ++V)
	{
		UDelveSaveGame* S = OldStyleSave();
		S->SaveVersion = V;
		CHECK(S->UpgradeToCurrent() && S->SaveVersion == UDelveSaveGame::CurrentVersion, "every older version upgrades");
		delete S;
	}

	// A save from a newer build is kept, not refused (refusing it would end in a fresh profile written over it).
	UDelveSaveGame* Newer = OldStyleSave();
	Newer->SaveVersion = UDelveSaveGame::CurrentVersion + 3;
	CHECK(Newer->UpgradeToCurrent() && Newer->SaveVersion == UDelveSaveGame::CurrentVersion + 3 && Newer->Gold == 1234, "a newer save still loads what this build knows");
	delete Newer;

	// A damaged version is caught, so the loader falls back to a backup.
	UDelveSaveGame* Bad = OldStyleSave();
	Bad->SaveVersion = -1;
	CHECK(!Bad->UpgradeToCurrent(), "a negative version is damage: try a backup");
	delete Bad;
}

// Doors and room colours: wooden doors in every archway; walls, floors and ceilings each their own.
static void TestDoorsAndRoomColours()
{
	ADungeonDoor* Open = new ADungeonDoor();
	Open->Setup(nullptr, nullptr, INDEX_NONE);
	CHECK(Open->LeafParts.Num() >= 8, "two leaves of planks, battens, iron and round iron (%d parts)", Open->LeafParts.Num());
	int32 Instances = 0;
	for (UInstancedStaticMeshComponent* C : Open->LeafParts) Instances += C ? C->GetInstanceCount() : 0;
	CHECK(Instances >= 80, "the doors are properly built up (%d pieces)", Instances);
	CHECK(Open->GetOpenness() == 1.f && Open->GetTargetOpenness() == 1.f, "an unlocked door starts open");
	CHECK(ADungeonDoor::OpenAngle > 150.f && ADungeonDoor::OpenAngle < 180.f, "open doors stand back against the wall");
	ADungeonDoor* Locked = new ADungeonDoor();
	Locked->Setup(nullptr, nullptr, 2);
	CHECK(Locked->IsLocked() && Locked->GetOpenness() == 0.f, "a locked door starts shut");
	Locked->Unlock();
	CHECK(Locked->GetTargetOpenness() == 1.f, "unlocking swings it open");
	Locked->Tick(0.1f);
	CHECK(Locked->GetOpenness() == 1.f, "and it gets there");

	std::set<std::string> DoorLooks;
	for (const FDungeonTheme& T : EnemyCatalog::Themes())
	{
		const ADungeonDoor::FDoorLook L = ADungeonDoor::LookFor(T.Name);
		char Key[96];
		std::snprintf(Key, sizeof(Key), "%.2f %.2f %.2f %d%d%d%d%d%d%d%d", L.Wood.R, L.Wood.G, L.Wood.B, L.bMoss, L.bIcicles, L.bSigil, L.bBoneStuds, L.bBroken, L.bVines, L.bHeavyIron, L.bAlgae);
		DoorLooks.insert(Key);
	}
	CHECK(DoorLooks.size() == (size_t)EnemyCatalog::Themes().Num(), "every floor has its own doors (%d looks)", (int)DoorLooks.size());
	CHECK(ADungeonDoor::LookFor(TEXT("Frost Hollows")).bIcicles && ADungeonDoor::LookFor(TEXT("Ember Forge")).bHeavyIron && ADungeonDoor::LookFor(TEXT("Cultist Sanctum")).bSigil, "frosted, iron-clad and painted doors");
	for (const FDungeonTheme& T : EnemyCatalog::Themes())
	{
		auto Lum = [](const FLinearColor& C) { return C.R * 0.3f + C.G * 0.59f + C.B * 0.11f; };
		const float W = Lum(T.Wall), F = Lum(T.Floor), C = Lum(T.Ceiling);
		CHECK(C < W && C < F, "%s: the ceiling is the darkest", T.Name.S.c_str());
		CHECK(FMath::Abs(W - F) > 0.012f || T.WallSurface != T.FloorSurface, "%s: floor and walls look different", T.Name.S.c_str());
		CHECK(T.WallSurface != T.FloorSurface, "%s: floor and walls are different materials", T.Name.S.c_str());
		const bool bCave = T.Name.Contains(TEXT("Fungal")) || T.Name.Contains(TEXT("Frost")) || T.Name.Contains(TEXT("Crystal"))
			|| T.Name.Contains(TEXT("Gloam")) || T.Name.Contains(TEXT("Heartstone"));
		CHECK(bCave == (T.WallSurface == DelveSurfaces::ESurface::Rock), "%s: caves are rough rock, halls dressed masonry", T.Name.S.c_str());
	}
}


// Ceilings: beams, ribs or stalactites in every theme, all inside the room, up near the ceiling, clear of
// heads (and of a boss's), and no rib foot hanging down into a doorway.
static bool InsidePoly(const TArray<FVector2D>& O, const FVector2D& P)
{
	bool bIn = false;
	for (int32 i = 0, j = O.Num() - 1; i < O.Num(); j = i++)
		if ((O[i].Y > P.Y) != (O[j].Y > P.Y) && P.X < (O[j].X - O[i].X) * (P.Y - O[i].Y) / (O[j].Y - O[i].Y) + O[i].X) bIn = !bIn;
	return bIn;
}

static void TestCeilings()
{
	using namespace DelveProps;
	// The line clipper: an L-shaped room cut through both wings gives two spans.
	const TArray<FVector2D> L = { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 400), FVector2D(400, 400), FVector2D(400, 1000), FVector2D(0, 1000) };
	const TArray<TPair<double, double>> Cut = InsideAlong(L, FVector2D(-100, 200), FVector2D(1, 0));
	CHECK(Cut.Num() == 1 && FMath::Abs(Cut[0].Key - 100.0) < 0.01 && FMath::Abs(Cut[0].Value - 1100.0) < 0.01, "a line across one wing: one span");
	const TArray<FVector2D> U = { FVector2D(0, 0), FVector2D(1200, 0), FVector2D(1200, 1000), FVector2D(800, 1000), FVector2D(800, 400), FVector2D(400, 400), FVector2D(400, 1000), FVector2D(0, 1000) };
	CHECK(InsideAlong(U, FVector2D(-50, 700), FVector2D(1, 0)).Num() == 2, "a line across both arms of a U: two spans");
	CHECK(CeilingFor(TEXT("Forgotten Crypt")) == ECeiling::Ribs && CeilingFor(TEXT("Ember Forge")) == ECeiling::Beams && CeilingFor(TEXT("Frost Hollows")) == ECeiling::Icicles
		&& CeilingFor(TEXT("Crystal Grotto")) == ECeiling::CrystalSpires && CeilingFor(TEXT("Fungal Caverns")) == ECeiling::Stalactites, "each theme its own ceiling");

	const float H = Dungeon::WallHeight;
	std::map<int, int> PartsByKind, RoomsByKind;
	int32 Outside = 0, Low = 0, DoorClash = 0, Rooms = 0, TorchClash = 0;
	for (int32 Seed = 1; Seed <= 30; ++Seed)
	{
		const int32 Floor = 1 + (Seed % 20);
		BuildFloorLayout(Floor, Seed * 7919 + 3);
		for (int32 i = 0; i < GGen->Nodes.Num(); ++i)
		{
			const int32 Theme = (Seed + i) % EnemyCatalog::Themes().Num();
			ADungeonRoom* Room = new ADungeonRoom();
			GGen->Nodes[i].Room = Room;
			Room->Setup(GGen, i, Floor, Theme, GGen->Nodes[i].Type == ERoomType::Boss ? 0 : INDEX_NONE);
			const FDungeonTheme& T = EnemyCatalog::Themes()[Theme];
			TArray<TPair<FVector2D, FVector2D>> Doors;
			for (const FRoomWallGap& G : Room->GetGaps()) Doors.Add(TPair<FVector2D, FVector2D>(G.A, G.B));
			const bool bBoss = Room->RoomType == ERoomType::Boss;
			const ECeiling Kind = CeilingFor(T.Name);
			const FProp C = Ceiling(Kind, Room->GetOutline(), Room->GetShape().Axis, Doors, Dungeon::WallThickness * 0.5f, H, MakeStyle(T), bBoss, Room->TorchSpots);
			++Rooms;
			// Nothing of the ceiling comes down onto a torch's flame (corbels and struts keep off the torches).
			for (const FPart& P : C.Parts)
				for (const FVector2D& Torch : Room->TorchSpots)
					TorchClash += (P.Location.Z - P.Size.Z * 0.5f < 360.f && FVector2D::Distance(FVector2D(P.Location.X, P.Location.Y), Torch) < 100.0) ? 1 : 0;
			++RoomsByKind[(int)Kind];
			PartsByKind[(int)Kind] += C.Parts.Num();
			for (const FPart& P : C.Parts)
			{
				Outside += InsidePoly(Room->GetOutline(), FVector2D(P.Location.X, P.Location.Y)) ? 0 : 1;
				// Corbels and struts sit against the walls; anything out over the floor stays well up. Long
				// members are checked at both ends, each against its own distance from the wall.
				const TArray<FVector2D>& O = Room->GetOutline();
				auto ToWall = [&](const FVector& Q)
				{
					float Best = 1e9f;
					for (int32 e = 0; e < O.Num(); ++e)
					{
						const FVector2D A = O[e], AB = O[(e + 1) % O.Num()] - A;
						const double T2 = FMath::Clamp(((Q.X - A.X) * AB.X + (Q.Y - A.Y) * AB.Y) / FMath::Max(1.0, AB.X * AB.X + AB.Y * AB.Y), 0.0, 1.0);
						Best = FMath::Min(Best, static_cast<float>(FVector2D::Distance(FVector2D(Q.X, Q.Y), A + AB * T2)));
					}
					return Best;
				};
				TArray<FVector> Ends;
				if (P.Shape == EShape::Cube)
				{
					const FVector Half = RotateBy(P.Rotation, FVector(P.Size.X * 0.5f, 0.f, 0.f));
					Ends.Add(P.Location + Half);
					Ends.Add(P.Location - Half);
				}
				else Ends.Add(P.Location);
				const float Hang = P.Shape == EShape::Cone ? P.Size.Z * 0.5f : P.Size.Z * 0.5f;
				for (const FVector& E : Ends)
				{
					const float Bottom = E.Z - Hang;
					const bool bLow = (Bottom < (bBoss ? 420.f : 360.f) && ToWall(E) > 110.f) || Bottom < 280.f;
					Low += bLow ? 1 : 0;
					if (bLow && getenv("CEILDUMP")) std::printf("low: kind %d boss %d shape %d z %.0f size %.0f %.0f %.0f pitch %.0f bottom %.0f wall %.0f\n", (int)Kind, bBoss, (int)P.Shape, E.Z, P.Size.X, P.Size.Y, P.Size.Z, P.Rotation.Pitch, Bottom, ToWall(E));
				}
				if (P.Location.Z < Dungeon::DoorHeight + 70.f)
					for (const TPair<FVector2D, FVector2D>& D : Doors)
					{
						const FVector2D AB = D.Value - D.Key;
						const double T2 = FMath::Clamp(((P.Location.X - D.Key.X) * AB.X + (P.Location.Y - D.Key.Y) * AB.Y) / FMath::Max(1.0, AB.X * AB.X + AB.Y * AB.Y), 0.0, 1.0);
						DoorClash += FVector2D::Distance(FVector2D(P.Location.X, P.Location.Y), D.Key + AB * T2) < 60.0 ? 1 : 0;
					}
			}
			CHECK(C.Parts.Num() >= 8, "seed %d room %d (%s): a sparse ceiling (%d parts)", Seed, i, T.Name.S.c_str(), C.Parts.Num());
		}
	}
	CHECK(Outside == 0, "%d ceiling parts outside their rooms", Outside);
	CHECK(Low == 0, "%d ceiling parts hang low enough to hit", Low);
	CHECK(DoorClash == 0, "%d ceiling parts hang down into a doorway", DoorClash);
	CHECK(TorchClash == 0, "%d corbels or struts come down onto a torch", TorchClash);
	for (const auto& K : RoomsByKind) CHECK(K.second > 20, "ceiling kind %d seen in %d rooms", K.first, K.second);
	std::printf("        %d rooms: about %d beam, %d rib, %d stalactite, %d icicle and %d crystal parts a room\n", Rooms,
		PartsByKind[1] / FMath::Max(1, RoomsByKind[1]), PartsByKind[2] / FMath::Max(1, RoomsByKind[2]), PartsByKind[3] / FMath::Max(1, RoomsByKind[3]),
		PartsByKind[4] / FMath::Max(1, RoomsByKind[4]), PartsByKind[5] / FMath::Max(1, RoomsByKind[5]));
}

// The town: built from instanced pieces, everything on the island, the houses properly made.
static void TestTown()
{
	ADelveTown* Town = new ADelveTown();
	Town->BuildScenery();
	int32 Instances = 0, Outside = 0;
	for (int32 c = 0; c < Town->Scenery.Num(); ++c)
		for (const FTransform& X : Town->Scenery[c]->Instances)
		{
			++Instances;
			const double R = FVector2D(X.T.X, X.T.Y).Size();
			const bool bDock = X.T.X < -4300.0 && FMath::Abs(X.T.Y) < 800.0;
			Outside += (R > 5900.0 && !bDock) ? 1 : 0;   // (the shore shelves away under the water to 58 m)
		}
	// The shore: flat on the island, sloping down through the grass bank and the beach into the sea, the
	// slabs' top faces lying on that slope, and the invisible walls out in the shallows.
	CHECK(ADelveTown::ShoreHeight(0.f) == 0.f && ADelveTown::ShoreHeight(3900.f) == 0.f, "the island is flat");
	float PrevH = 1.f;
	for (float R = 3800.f; R < 6000.f; R += 25.f)
	{
		const float H = ADelveTown::ShoreHeight(R);
		CHECK(H <= PrevH + 1e-3f, "the shore never climbs on the way out (%.0f at %.0f m)", H, R / 100.f);
		CHECK(PrevH > 0.5f || PrevH - H < 25.f * 0.2f, "no cliffs (%.1f cm down in 25 cm at %.0f)", PrevH - H, R);
		PrevH = H;
	}
	CHECK(ADelveTown::ShoreHeight(4600.f) > -60.f && ADelveTown::ShoreHeight(5100.f) < -60.f, "the beach runs down under the water");
	CHECK(ADelveTown::ShoreHeight(5250.f) > -150.f, "you can wade out to the bounds, no deeper than your waist");
	int32 Slabs = 0, OffSlope = 0;
	for (int32 c = 0; c < Town->Scenery.Num(); ++c)
	{
		if (Town->SceneryKeys[c].Mesh != Dungeon::CubePath) continue;
		for (const FTransform& X : Town->Scenery[c]->Instances)
		{
			const double R = FVector2D(X.T.X, X.T.Y).Size();
			if (R < 4050.0 || R > 5800.0 || FMath::Abs(X.R.Pitch) < 0.5f || X.S.Y < 1.f || (X.T.X < -4300.0 && FMath::Abs(X.T.Y) < 600.0)) continue;
			++Slabs;
			const FVector Up = DelveProps::RotateBy(X.R, FVector(0.f, 0.f, X.S.Z * 50.0));
			const FVector Top = X.T + Up;
			OffSlope += FMath::Abs(Top.Z - ADelveTown::ShoreHeight((float)FVector2D(Top.X, Top.Y).Size())) > 4.0 ? 1 : 0;
		}
	}
	CHECK(Slabs >= 300, "the shore is built of sloping slabs (%d)", Slabs);
	CHECK(OffSlope == 0, "%d shore slabs whose top isn't on the slope", OffSlope);
	CHECK(Instances > 2000, "the town is richly built (%d pieces)", Instances);
	CHECK(Town->Scenery.Num() < 160, "instanced: %d meshes for %d pieces", Town->Scenery.Num(), Instances);
	CHECK(Outside == 0, "%d pieces off the island", Outside);
	for (int32 a = 0; a < Town->SceneryKeys.Num(); ++a)
		for (int32 b = a + 1; b < Town->SceneryKeys.Num(); ++b)
		{
			const auto& KA = Town->SceneryKeys[a];
			const auto& KB = Town->SceneryKeys[b];
			CHECK(!(std::string(KA.Mesh) == KB.Mesh && KA.Color.Equals(KB.Color) && KA.Surface == KB.Surface && KA.bCollide == KB.bCollide && KA.bMoving == KB.bMoving), "two meshes for the same town pieces");
		}
	// Whatever moves each frame sits in meshes of its own, holding nothing that stands still (so animating it never
	// re-uploads the still town), and nothing that moves is solid.
	{
		TMap<int32, int32> Movers;
		int32 Refs = 0, Stray = 0;
		auto Count = [&](int32 Mesh) { ++Refs; Stray += Town->SceneryKeys[Mesh].bMoving ? 0 : 1; Movers.FindOrAdd(Mesh) += 1; };
		for (const auto& F : Town->Foam) Count(F.Ref.Mesh);
		for (const auto& F : Town->Floaters) for (const auto& R : F.Parts) Count(R.Mesh);
		for (const auto& W : Town->Swingers) for (const auto& R : W.Parts) Count(R.Mesh);
		for (const auto& S : Town->Smoke) for (const auto& R : S.Puffs) Count(R.Mesh);
		for (const auto& F : Town->Flames) Count(F.Mesh);
		CHECK(Refs > 100 && Stray == 0, "%d of %d moving pieces share a mesh with still ones", Stray, Refs);
		int32 Mixed = 0, Solid = 0;
		for (int32 c = 0; c < Town->SceneryKeys.Num(); ++c)
		{
			if (!Town->SceneryKeys[c].bMoving) continue;
			const int32* N = Movers.Find(c);
			Mixed += (N && *N == (int32)Town->Scenery[c]->Instances.size()) ? 0 : 1;
			Solid += Town->SceneryKeys[c].bCollide ? 1 : 0;
		}
		CHECK(Mixed == 0 && Solid == 0, "moving meshes hold only moving pieces (%d mixed, %d solid)", Mixed, Solid);
	}
	// The invisible ring is closed right up to the dock's rails: nowhere beside the dock to walk off into the sea.
	{
		TArray<FTransform> Walls;
		for (int32 c = 0; c < Town->SceneryKeys.Num(); ++c)
			if (Town->SceneryKeys[c].Color.Equals(FLinearColor(1.f, 0.f, 1.f)))
				for (const FTransform& X : Town->Scenery[c]->Instances) Walls.Add(X);
		auto Blocked = [&](const FVector& P)
		{
			for (const FTransform& W : Walls)
			{
				const float Yaw = FMath::DegreesToRadians(W.R.Yaw);
				const FVector D = P - W.T;
				const float LX = D.X * FMath::Cos(Yaw) + D.Y * FMath::Sin(Yaw), LY = -D.X * FMath::Sin(Yaw) + D.Y * FMath::Cos(Yaw);
				if (FMath::Abs(LX) <= 50.f * W.S.X + 1.f && FMath::Abs(LY) <= 50.f * W.S.Y + 1.f) return true;
			}
			return false;
		};
		int32 Holes = 0;
		for (const float Side : { -1.f, 1.f })
			for (float Y = 180.f; Y <= 900.f; Y += 10.f)
			{
				// Walk straight out to sea along x at this y: some wall must stop you before 5600.
				bool bStopped = false;
				for (float X = -5000.f; X >= -5600.f && !bStopped; X -= 10.f) bStopped = Blocked(FVector(X, Side * Y, 50.f));
				Holes += bStopped ? 0 : 1;
			}
		CHECK(Holes == 0, "%d gaps in the ring beside the dock", Holes);
	}
	// A house has its parts: walls, frame, door, windows, roof, chimney.
	DelveTownKit::FHouse H;
	const DelveProps::FProp House = DelveTownKit::House(H);
	CHECK(House.Parts.Num() > 80, "a house is built up properly (%d parts)", House.Parts.Num());
	int32 High = 0;
	for (const DelveProps::FPart& P : House.Parts) High += P.Location.Z > H.WallHeight ? 1 : 0;
	CHECK(High >= 5, "the house has a roof and chimney");
	for (int32 Roof = 0; Roof < 3; ++Roof)
	{
		H.Roof = static_cast<DelveTownKit::ERoof>(Roof);
		H.bStone = Roof == 1;
		CHECK(DelveTownKit::House(H).Parts.Num() > 30, "house with roof %d builds", Roof);
	}
	std::printf("        the town: %d pieces in %d instanced meshes, %d lights\n", Instances, Town->Scenery.Num(), Town->Lights.Num());
	// Nothing stands across the way from the plaza to any door: stalls, lanterns, barrels and benches keep
	// to the gaps between the paths. (The last few metres before a door are its own: the trader's stall
	// is meant to stand before the trading post.)
	{
		ADelveTown* Built = new ADelveTown();
		Built->Build();
		for (const FVector2D& D : ADelveTown::PathTargets())
		{
			TArray<FVector2D> Way = ADelveTown::PathRoute(D);
			Way.Insert(Way[0].GetSafeNormal() * 650.0, 0);   // from the inner ring of the plaza
			for (int32 k = 1; k < Way.Num(); ++k)
			{
				FVector2D From = Way[k - 1], To = Way[k];
				if (k == Way.Num() - 1)
				{
					const FVector2D Dir = (To - From).GetSafeNormal();
					if (FVector2D::Distance(From, To) <= 450.0) continue;
					To = To - Dir * 450.0;
				}
				const float Clear = Built->Planner.Clearance(From, To);
				CHECK(Clear > 60.f, "something stands in the way to (%.0f, %.0f), leg %d: %.0f cm clear", D.X, D.Y, k, Clear);
			}
		}
		// Roofs slope down and out on both sides: the ridge is the highest point of every roof slab.
		using DelveProps::FProp; using DelveProps::FPart; using DelveProps::RotateBy;
		const FProp House = DelveTownKit::House(DelveTownKit::FHouse());
		int32 Slabs = 0;
		for (const FPart& P : House.Parts)
		{
			if (FMath::Abs(FMath::Abs(P.Rotation.Roll) - 45.f) > 0.1f || P.Size.Y < 200.f || FMath::Abs(P.Location.Y) < 1.f) continue;   // (not the gable fill)
			++Slabs;
			// Its outer edge (away from the middle) must be lower than its inner edge.
			const FVector Half = RotateBy(P.Rotation, FVector(0.f, P.Size.Y * 0.5f, 0.f));
			const FVector Outer = P.Location + (P.Location.Y * Half.Y > 0.f ? Half : -Half), Inner = P.Location + (P.Location.Y * Half.Y > 0.f ? -Half : Half);
			CHECK(Outer.Z < Inner.Z - 50.f, "a roof slab slopes up and out (outer %.0f, inner %.0f)", Outer.Z, Inner.Z);
		}
		CHECK(Slabs == 2, "a house has two roof slabs (%d)", Slabs);
		// A market stall's awning is high at the back and low over the counter (+Y).
		const FProp Stall = DelveTownKit::MarketStall(FLinearColor(0.5f, 0.1f, 0.1f), 1);
		for (const FPart& P : Stall.Parts)
		{
			if (P.Surface != DelveSurfaces::ESurface::Cloth || FMath::Abs(P.Rotation.Roll) < 1.f) continue;
			const FVector Front = P.Location + RotateBy(P.Rotation, FVector(0.f, P.Size.Y * 0.5f, 0.f));
			CHECK(Front.Z < P.Location.Z, "a stall's awning rises over the counter");
		}
	}

}

// Townsfolk: every walk between posts and places is clear of everything solid, they go out and come
// back, never share a spot, sit on benches and hurry home to greet you.
static void TestTownsfolk()
{
	using namespace DelveTownsfolk;
	ADelveTown* Town = new ADelveTown();
	Town->Build();
	int32 Keepers = 0, Kids = 0;
	for (const FPerson& P : Town->Folk) { Keepers += P.bVillager ? 0 : 1; Kids += P.Doing == EActivity::Playing ? 1 : 0; }
	CHECK(Keepers == 4 && Town->Folk.Num() == 8 && Town->NPCAnchors.Num() == 8 && Kids == 2, "four keepers, a fisherman, a gardener and two children (%d in all)", Town->Folk.Num());
	const FPlanner& Plan = Town->Planner;
	CHECK(Town->Blocks.Num() > 100, "the town's solid footprints are known (%d)", Town->Blocks.Num());
	const TArray<FSpot>& Spots = Plan.GetSpots();
	CHECK(Spots.Num() >= 10, "places to go (%d)", Spots.Num());
	std::set<int> Kinds;
	for (const FSpot& S : Spots) Kinds.insert((int)S.Activity);
	CHECK(Kinds.count((int)EActivity::Browsing) && Kinds.count((int)EActivity::Sitting) && Kinds.count((int)EActivity::AtWell) && Kinds.count((int)EActivity::LookingAbout), "browsing, sitting, the well and looking about");
	// Every way there and back is clear (but for a step at either end: posts stand at counters, seats in benches).
	auto CheckWay = [&](const TArray<FVector2D>& Way, const char* What, int32 a, int32 b)
	{
		CHECK(Way.Num() >= 2, "%s %d -> %d: no way", What, a, b);
		float Worst = 1e9f;
		float Done = 0.f, Total = 0.f;
		for (int32 k = 1; k < Way.Num(); ++k) Total += (float)FVector2D::Distance(Way[k - 1], Way[k]);
		for (int32 k = 1; k < Way.Num(); ++k)
		{
			const float L = (float)FVector2D::Distance(Way[k - 1], Way[k]);
			for (float d = 0.f; d <= L; d += 10.f)
			{
				const float At = Done + d;
				if (At < 60.f || At > Total - 60.f) continue;
				Worst = std::min(Worst, Plan.Clearance(Way[k - 1] + (Way[k] - Way[k - 1]) * (L > 0.f ? d / L : 0.f)));
			}
			Done += L;
		}
		CHECK(Worst >= FPlanner::Keep - 4.f, "%s %d -> %d: passes %.0f cm from something solid", What, a, b, Worst);
		for (const FVector2D& P : Way) CHECK(P.Size() < 5600.0, "%s %d -> %d: off the island", What, a, b);
	};
	for (int32 p = 0; p < Town->Folk.Num(); ++p)
		for (int32 s2 = 0; s2 < Spots.Num(); ++s2)
		{
			if (Town->Folk[p].bHomebody || Town->Folk[p].Doing == EActivity::Playing) continue;
			CheckWay(Plan.Route(Town->Folk[p].Post, Spots[s2].Approach), "post to spot", p, s2);
			CheckWay(Plan.Route(Spots[s2].Approach, Town->Folk[p].Post), "spot to post", s2, p);
		}
	for (const FSpot& S : Spots)
		if (S.Activity != EActivity::Sitting) CHECK(Plan.Clearance(S.Stand) > FPlanner::BodyRadius, "a spot to stand in something solid (%.0f, %.0f)", S.Stand.X, S.Stand.Y);

	// A day with you away: everyone goes out, they never share a spot, and they keep out of the walls.
	TArray<FPerson>& Folk = Town->Folk;
	FRandomStream Rng(99);
	std::set<int> Done;
	std::vector<int> Outings(Folk.Num(), 0);
	int32 Shared = 0, Inside = 0;
	for (int32 Step = 0; Step < 20 * 600; ++Step)
	{
		Plan.Step(Folk, 0.05f, nullptr, Rng);
		for (int32 i = 0; i < Folk.Num(); ++i)
		{
			const FPerson& P = Folk[i];
			Done.insert((int)P.Doing);
			if (P.Doing != EActivity::AtPost && P.Doing != EActivity::Walking && Step % 20 == 0) ++Outings[i];
			for (int32 j = i + 1; j < Folk.Num(); ++j) Shared += (P.Spot != INDEX_NONE && P.Spot == Folk[j].Spot) ? 1 : 0;
			// (The step onto or off a seat, or up to a counter, is let off.)
			bool bNearEnd = FVector2D::Distance(P.Location, P.Post) < 70.0;
			for (const FSpot& S : Spots) bNearEnd |= FVector2D::Distance(P.Location, S.Stand) < 100.0 || FVector2D::Distance(P.Location, S.Approach) < 70.0;
			if (!bNearEnd && Plan.Clearance(P.Location) < FPlanner::BodyRadius)
			{
				++Inside;
				if (getenv("FOLKDEBUG") && Inside < 30) std::printf("inside: person %d at (%.0f, %.0f) doing %d spot %d leg %d/%d clear %.0f\n", i, P.Location.X, P.Location.Y, (int)P.Doing, P.Spot, P.Leg, P.Route.Num(), Plan.Clearance(P.Location));
			}
		}
	}
	for (int32 i = 0; i < Folk.Num(); ++i) if (!Folk[i].bHomebody) CHECK(Outings[i] > 0, "townsperson %d never leaves their post", i);
	CHECK(Done.count((int)EActivity::Sitting) && Done.count((int)EActivity::Browsing) && Done.count((int)EActivity::Walking), "they sit, browse and walk");
	CHECK(Shared == 0, "two people at one spot %d times", Shared);
	CHECK(Inside == 0, "someone walked into something solid %d times", Inside);

	// You come near: each keeper heads home and turns to greet you.
	for (int32 i = 0; i < Folk.Num(); ++i)
	{
		if (Folk[i].bVillager) continue;
		const FVector2D You = Folk[i].Post + FVector2D(250.0, 120.0);
		for (int32 Step = 0; Step < 20 * 40; ++Step) Plan.Step(Folk, 0.05f, &You, Rng);
		CHECK(Folk[i].Doing == EActivity::AtPost && FVector2D::Distance(Folk[i].Location, Folk[i].Post) < 1.0, "townsperson %d comes back to their post", i);
		CHECK(Folk[i].bGreeting, "townsperson %d turns to greet you", i);
		CHECK(FMath::Abs(FRotator::NormalizeAxis(Folk[i].Yaw - (float)FMath::RadiansToDegrees(FMath::Atan2(You.Y - Folk[i].Post.Y, You.X - Folk[i].Post.X)))) < 5.f, "townsperson %d faces you", i);
	}
	// However the town's loose pieces fall (barrels and benches vary a little each time), every keeper can
	// still get everywhere.
	for (uint32 Seed = 1; Seed <= 6; ++Seed)
	{
		FMath::Gen().seed(Seed * 7777);
		ADelveTown* Other = new ADelveTown();
		Other->Build();
		int32 Missing = 0;
		for (const FPerson& P : Other->Folk)
		{
			if (P.bHomebody || P.Doing == EActivity::Playing) continue;
			for (const FSpot& S : Other->Planner.GetSpots()) Missing += (Other->Planner.Route(P.Post, S.Approach).Num() < 2 || Other->Planner.Route(S.Approach, P.Post).Num() < 2) ? 1 : 0;
		}
		CHECK(Missing == 0, "town %u: %d walks with no way", Seed, Missing);
	}
	// Poses: seated is lower, walking swings the legs.
	FPerson Sitter;
	Sitter.Doing = EActivity::Sitting;
	Sitter.SitBlend = 1.f;
	CHECK(PoseOf(Sitter, 0.f).Location.Z < -35.f && PoseOf(Sitter, 0.f).LegL > 70.f, "seated: lower, thighs forward");
	FPerson Walker;
	Walker.Doing = EActivity::Walking;
	Walker.Speed = FPlanner::StrollSpeed;
	Walker.WalkPhase = 1.2f;
	CHECK(FMath::Abs(PoseOf(Walker, 0.f).LegL) > 15.f && !PoseOf(Walker, 0.f).bSolid, "walking: legs swing, and you can pass");
	// The villagers: the fisherman fishes (and sometimes strolls), the gardener tends his patch, the children run round the well.
	int32 Fishing = 0, Gardening = 0, ChildOff = 0, ChildMoved = 0;
	const FVector2D KidStart = Folk[6].Location;
	for (int32 Step = 0; Step < 20 * 600; ++Step)
	{
		Plan.Step(Folk, 0.05f, nullptr, Rng);
		Fishing += Folk[4].Doing == EActivity::Fishing ? 1 : 0;
		Gardening += Folk[5].Doing == EActivity::Gardening ? 1 : 0;
		for (int32 k = 6; k < 8; ++k) ChildOff += FMath::Abs((float)FVector2D::Distance(Folk[k].Location, Folk[k].OrbitCentre) - Folk[k].OrbitRadius) > 1.f ? 1 : 0;
	}
	ChildMoved = FVector2D::Distance(KidStart, Folk[6].Location) > 1.0 ? 1 : 0;
	CHECK(Fishing > 20 * 300 && Gardening == 20 * 600, "the fisherman fishes, the gardener gardens (%d, %d)", Fishing, Gardening);
	CHECK(ChildOff == 0 && ChildMoved, "the children chase round the well");
	CHECK(Plan.Clearance(Folk[5].Post) > FPlanner::BodyRadius && Plan.Clearance(Folk[4].Post) > FPlanner::BodyRadius, "the gardener and the fisherman stand in the clear");
	for (float A = 0.f; A < 2.f * PI; A += 0.1f) CHECK(Plan.Clearance(Folk[6].OrbitCentre + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Folk[6].OrbitRadius) > 20.f, "the children's ring runs into something at %.1f", A);
	std::printf("        %d waypoints, %d places; of ten minutes, the four keepers spent %d, %d, %d and %d seconds out and about\n", Plan.NumNodes(), Spots.Num(), Outings[0], Outings[1], Outings[2], Outings[3]);
}

// --folk PATH: the townsfolk's network (blocks, waypoints, links, spots, posts) and a day of their walks, for the map.
static void DumpFolk(const char* Path)
{
	using namespace DelveTownsfolk;
	ADelveTown* Town = new ADelveTown();
	Town->Build();
	const FPlanner& Plan = Town->Planner;
	FILE* F = std::fopen(Path, "w");
	std::fprintf(F, "{\"blocks\": [");
	for (int32 i = 0; i < Plan.GetBlocks().Num(); ++i) { const FBlock& B = Plan.GetBlocks()[i]; std::fprintf(F, "%s[%.1f,%.1f,%.1f,%.1f,%.1f]", i ? "," : "", B.Centre.X, B.Centre.Y, B.Half.X, B.Half.Y, B.Yaw); }
	std::fprintf(F, "], \"nodes\": [");
	for (int32 i = 0; i < Plan.GetNodes().Num(); ++i) std::fprintf(F, "%s[%.1f,%.1f]", i ? "," : "", Plan.GetNodes()[i].X, Plan.GetNodes()[i].Y);
	std::fprintf(F, "], \"links\": [");
	bool bFirst = true;
	for (int32 a = 0; a < Plan.GetLinks().Num(); ++a) for (const int32 b : Plan.GetLinks()[a]) if (b > a) { std::fprintf(F, "%s[%d,%d]", bFirst ? "" : ",", a, b); bFirst = false; }
	std::fprintf(F, "], \"spots\": [");
	for (int32 i = 0; i < Plan.GetSpots().Num(); ++i) { const FSpot& S = Plan.GetSpots()[i]; std::fprintf(F, "%s[%.1f,%.1f,%.1f,%d,%.1f,%.1f]", i ? "," : "", S.Stand.X, S.Stand.Y, S.Yaw, (int)S.Activity, S.Approach.X, S.Approach.Y); }
	std::fprintf(F, "], \"posts\": [");
	for (int32 i = 0; i < Town->Folk.Num(); ++i) std::fprintf(F, "%s[%.1f,%.1f]", i ? "," : "", Town->Folk[i].Post.X, Town->Folk[i].Post.Y);
	std::fprintf(F, "], \"trails\": [");
	FRandomStream Rng(7);
	TArray<FPerson>& Folk = Town->Folk;
	for (int32 i = 0; i < Folk.Num(); ++i) { Folk[i].Timer = 2.f + i; }
	std::vector<std::string> Trails(Folk.Num());
	for (int32 Step = 0; Step < 20 * 300; ++Step)
	{
		Plan.Step(Folk, 0.05f, nullptr, Rng);
		if (Step % 10 == 0) for (int32 i = 0; i < Folk.Num(); ++i) { char Buf[64]; std::snprintf(Buf, sizeof(Buf), "%s[%.0f,%.0f,%d]", Trails[i].empty() ? "" : ",", Folk[i].Location.X, Folk[i].Location.Y, (int)Folk[i].Doing); Trails[i] += Buf; }
	}
	for (int32 i = 0; i < Folk.Num(); ++i) std::fprintf(F, "%s[%s]", i ? "," : "", Trails[i].c_str());
	std::fprintf(F, "]}\n");
	std::fclose(F);
}

// Day and night: the clock, a sky that changes smoothly through the day, lamps lit after dusk, villagers
// indoors at night and keepers staying at their stations.
static void TestDayNight()
{
	using namespace DelveDayNight;
	CHECK(FMath::Abs(HourAt(0.0) - StartHour) < 1e-4f && FMath::Abs(HourAt(SecondsPerHour) - (StartHour + 1.f)) < 1e-3f, "the clock starts in the morning and runs an hour a minute");
	CHECK(FMath::Abs(HourAt(SecondsPerHour * 24.0 * 3.0 + SecondsPerHour * 2.0) - (StartHour + 2.f)) < 1e-2f, "and wraps round each day");
	const FSky Noon = SkyAt(12.f), Midnight = SkyAt(0.f), Dusk = SkyAt(18.3f), Dawn = SkyAt(6.2f);
	CHECK(!Noon.bMoon && Noon.LightIntensity > 7.f && Noon.LightPitch < -55.f && Noon.Lamps < 0.01f, "noon: a high bright sun, lamps out");
	CHECK(Midnight.bMoon && Midnight.LightIntensity < 1.f && Midnight.Lamps > 0.99f && Midnight.ExposureBias < -0.8f && Midnight.LightColor.B > Midnight.LightColor.R, "midnight: a cool moon, lamps lit, darker");
	CHECK(Dusk.Lamps > 0.5f && Dawn.LightColor.R > Dawn.LightColor.B * 1.5f, "lamps come on at dusk; dawn is golden");
	CHECK(Noon.LightYaw > SkyAt(9.f).LightYaw && SkyAt(15.f).LightYaw > Noon.LightYaw, "the sun moves across the sky");
	// Smooth: no jumps from one moment to the next, all day round.
	float WorstLight = 0.f, WorstLamps = 0.f, WorstFog = 0.f;
	FSky Prev = SkyAt(0.f);
	for (float H = 0.02f; H <= 24.f; H += 0.02f)
	{
		const FSky S = SkyAt(H);
		WorstLight = std::max(WorstLight, FMath::Abs(S.LightIntensity - Prev.LightIntensity));
		WorstLamps = std::max(WorstLamps, FMath::Abs(S.Lamps - Prev.Lamps));
		WorstFog = std::max(WorstFog, FMath::Abs(S.FogColor.R - Prev.FogColor.R) + FMath::Abs(S.FogColor.B - Prev.FogColor.B));
		Prev = S;
	}
	CHECK(WorstLight < 0.25f && WorstLamps < 0.05f && WorstFog < 0.05f, "the light changes smoothly (worst steps %.3f, %.3f, %.3f)", WorstLight, WorstLamps, WorstFog);
	CHECK(FString(PartOfDay(8.f)) == TEXT("Morning") && FString(PartOfDay(19.f)) == TEXT("Evening") && FString(PartOfDay(2.f)) == TEXT("Night"), "parts of the day");

	// The town by the hour.
	ADelveTown* Town = new ADelveTown();
	Town->Build();
	CHECK(Town->NightLights.Num() >= 6 + 8, "lanterns and doorway lights burn after dark (%d)", Town->NightLights.Num());
	Town->ApplyHour(23.f);
	int32 Indoors = 0;
	for (const DelveTownsfolk::FPerson& P : Town->Folk) Indoors += P.bIndoors ? 1 : 0;
	CHECK(Indoors == 4, "at night the four villagers are indoors (%d)", Indoors);
	FRandomStream Rng(5);
	int32 Wandered = 0;
	for (int32 Step = 0; Step < 20 * 300; ++Step)
	{
		Town->Planner.Step(Town->Folk, 0.05f, nullptr, Rng, KeepersWander(23.f));
		for (const DelveTownsfolk::FPerson& P : Town->Folk) Wandered += (!P.bVillager && !P.IsAtPost()) ? 1 : 0;
	}
	CHECK(Wandered == 0, "keepers stay at their stations at night");
	Town->ApplyHour(10.f);
	Indoors = 0;
	for (const DelveTownsfolk::FPerson& P : Town->Folk) Indoors += P.bIndoors ? 1 : 0;
	CHECK(Indoors == 0, "and in the morning everyone's out again");
	CHECK(VillagerOut(EVillager::Fisherman, 5.5f) && !VillagerOut(EVillager::Child, 5.5f) && !VillagerOut(EVillager::Gardener, 20.f), "the fisherman's up first; the children and gardener keep shorter days");
}

// Water: its own rippling surface on the sea, the well and puddles; foam running up and down the beach at
// the waterline; boats rocking together as one.
static void TestWater()
{
	using DelveSurfaces::ESurface;
	CHECK(DelveSurfaces::Info(ESurface::Water).bWater && DelveSurfaces::Info(ESurface::Water).Roughness < 0.15f, "water is glossy and uses the water material");
	const DelveProps::FStyle S = DelveProps::MakeStyle(EnemyCatalog::Themes()[5]);
	int32 WellWater = 0, PuddleWater = 0;
	for (const DelveProps::FPart& P : DelveProps::Make(DelveProps::EKind::Well, S).Parts) WellWater += P.Surface == ESurface::Water ? 1 : 0;
	for (const DelveProps::FPart& P : DelveProps::Make(DelveProps::EKind::Puddle, S).Parts) PuddleWater += P.Surface == ESurface::Water ? 1 : 0;
	CHECK(WellWater == 1 && PuddleWater > 0, "the well and puddles hold water (%d, %d)", WellWater, PuddleWater);

	ADelveTown* Town = new ADelveTown();
	Town->Build();
	const float Line = ADelveTown::ShoreLine();
	CHECK(Line > 4500.f && Line < 5000.f, "the sea meets the sand on the beach (%.0f)", Line);
	CHECK(Town->Foam.Num() >= 90, "foam all round the island (%d)", Town->Foam.Num());
	CHECK(Town->Floaters.Num() == 2 && Town->Floaters[1].Parts.Num() > 10, "two boats ride the water");
	float MinR = 1e9f, MaxR = 0.f;
	int32 Under = 0, Apart = 0, Moved = 0;
	auto Pos = [&](const ADelveTown::FInstanceRef& R) { return Town->Scenery[R.Mesh]->Instances[R.Instance].T; };
	const FVector A0 = Pos(Town->Floaters[1].Parts[0]), B0 = Pos(Town->Floaters[1].Parts[5]);
	for (float T = 0.f; T < 20.f; T += 0.25f)
	{
		Town->AnimateWater(T);
		for (const ADelveTown::FFoam& F : Town->Foam)
		{
			const FVector P = Pos(F.Ref);
			const float R = (float)FVector2D(P.X, P.Y).Size();
			MinR = std::min(MinR, R); MaxR = std::max(MaxR, R);
			Under += (P.Z < -60.f || P.Z < ADelveTown::ShoreHeight(R)) ? 1 : 0;
		}
		const FVector A = Pos(Town->Floaters[1].Parts[0]), B = Pos(Town->Floaters[1].Parts[5]);
		Apart += FMath::Abs((A - B).Size() - (A0 - B0).Size()) > 2.0 ? 1 : 0;
		Moved += (A - A0).Size() > 0.5 ? 1 : 0;
	}
	CHECK(MaxR - MinR > 100.f && MinR > Line - 200.f && MaxR < Line + 50.f, "foam runs up the sand and back at the waterline (%.0f to %.0f)", MinR, MaxR);
	CHECK(Under == 0, "foam never sinks under the water or the sand (%d)", Under);
	CHECK(Moved > 40 && Apart == 0, "the boat rocks, all of a piece (%d, %d)", Moved, Apart);
}

// Signs and small life: four shop signs swinging on their rings; hens that keep to their gardens and
// scatter from you; birds that take off as you come near and come back; a cat that watches you; smoke
// rising from every chimney.
static void TestTownLife()
{
	using namespace DelveTownLife;
	ADelveTown* Town = new ADelveTown();
	Town->Build();
	auto Pos = [&](const ADelveTown::FInstanceRef& R) { return Town->Scenery[R.Mesh]->Instances[R.Instance].T; };
	// Signs: one at each shop, its board swinging but never leaving its hinge.
	CHECK(Town->Swingers.Num() == 4, "signs at the inn, smithy, trading post and bank (%d)", Town->Swingers.Num());
	int32 Detached = 0, Swung = 0;
	std::vector<double> Rest;
	for (const auto& Sw : Town->Swingers) for (const auto& P : Sw.Parts) Rest.push_back((Pos(P) - Sw.Hinge).Size());
	for (float T = 0.3f; T < 6.f; T += 0.3f)
	{
		Town->AnimateWater(T);
		size_t k = 0;
		for (const auto& Sw : Town->Swingers)
			for (const auto& P : Sw.Parts)
			{
				Detached += FMath::Abs((Pos(P) - Sw.Hinge).Size() - Rest[k]) > 0.5 ? 1 : 0;
				Swung += (Pos(P) - P.Rest.GetLocation()).Size() > 0.5 ? 1 : 0;
				++k;
			}
	}
	CHECK(Detached == 0 && Swung > 0, "signs swing on their hinges (%d moved, %d came loose)", Swung, Detached);
	for (const DelveTownKit::ESign E : { DelveTownKit::ESign::Tankard, DelveTownKit::ESign::Anvil, DelveTownKit::ESign::CoinPurse, DelveTownKit::ESign::Coins })
		CHECK(DelveTownKit::HangingSign(FLinearColor(0.3f, 0.2f, 0.1f), E).Parts.Num() >= 12, "sign %d has a carved emblem", (int)E);

	// Hens.
	CHECK(Town->Hens.Num() == 5 && Town->HenRigs.Num() == 5, "five hens (%d)", Town->Hens.Num());
	FRandomStream Rng(3);
	int32 Strayed = 0, Pecked = 0;
	for (int32 Step = 0; Step < 20 * 120; ++Step)
	{
		StepHens(Town->Hens, 0.05f, nullptr, Rng);
		for (const FHen& H : Town->Hens) { Strayed += FVector2D::Distance(H.Pos, H.Home) > H.Radius + 1.f ? 1 : 0; Pecked += H.Peck > 0.5f ? 1 : 0; }
	}
	CHECK(Strayed == 0 && Pecked > 100, "hens keep to their gardens and peck (%d strays, %d pecks)", Strayed, Pecked);
	const FVector2D Near = Town->Hens[0].Pos + FVector2D(100.0, 0.0);
	const float Before = (float)FVector2D::Distance(Town->Hens[0].Pos, Near);
	for (int32 Step = 0; Step < 20; ++Step) StepHens(Town->Hens, 0.05f, &Near, Rng);
	CHECK(FVector2D::Distance(Town->Hens[0].Pos, Near) > Before + 30.0 || FVector2D::Distance(Town->Hens[0].Pos, Town->Hens[0].Home) > Town->Hens[0].Radius - 5.0, "a hen scatters from you");

	// Birds.
	CHECK(Town->Birds.Num() == 5, "birds on the ridges (%d)", Town->Birds.Num());
	for (const FBird& B : Town->Birds) CHECK(B.Perch.Z > 550.f, "a bird perched up on a roof (%.0f)", B.Perch.Z);
	const FVector Below = Town->Birds[0].Perch - FVector(200.f, 0.f, Town->Birds[0].Perch.Z);
	for (int32 Step = 0; Step < 10; ++Step) StepBirds(Town->Birds, 0.05f, &Below, Rng);
	CHECK(Town->Birds[0].State == EBirdState::Flying && Town->Birds[0].Pos.Z > Town->Birds[0].Perch.Z, "birds take off as you come near");
	const FVector FarAway(-9000.f, 9000.f, 0.f);
	float Lowest = 1e9f;
	for (int32 Step = 0; Step < 20 * 60; ++Step)
	{
		StepBirds(Town->Birds, 0.05f, &FarAway, Rng);
		for (const FBird& B : Town->Birds)
			if (B.State == EBirdState::Landing) Lowest = FMath::Min(Lowest, (float)(B.Pos.Z - B.Perch.Z));
	}
	CHECK(Lowest > -1.f && Lowest < 1e8f, "birds glide down onto the ridge, never up through the roof (lowest %.0f)", Lowest);
	CHECK(Town->Birds[0].State == EBirdState::Perched && (Town->Birds[0].Pos - Town->Birds[0].Perch).Size() < 1.0, "and come back to their perch once you're gone");

	// The cat watches you, and dozes when no one's about.
	CHECK(Town->CatRig != nullptr && Town->Cat.Sill.Z > 50.f, "a cat on a windowsill");
	FCat& Cat = Town->Cat;
	const FVector Side = Cat.Sill + FVector(FMath::Cos(FMath::DegreesToRadians(Cat.Yaw + 60.f)), FMath::Sin(FMath::DegreesToRadians(Cat.Yaw + 60.f)), 0.f) * 400.f - FVector(0.f, 0.f, Cat.Sill.Z);
	for (int32 Step = 0; Step < 40; ++Step) StepCat(Cat, 0.05f, &Side, Step * 0.05f);
	CHECK(FMath::Abs(Cat.HeadYaw - 60.f) < 8.f, "the cat turns its head to watch you (%.0f)", Cat.HeadYaw);
	for (int32 Step = 0; Step < 20 * 40; ++Step) StepCat(Cat, 0.05f, nullptr, Step * 0.05f);
	CHECK(Cat.bDozing, "and dozes when no one's about");

	// Smoke: every chimney, rising above it and drifting off.
	CHECK(Town->Smoke.Num() == Town->Houses.Num() && Town->Houses.Num() == 8, "smoke from all eight chimneys");
	for (float T = 0.f; T < 20.f; T += 0.5f)
		for (int32 k = 0; k < PuffsPerChimney; ++k)
		{
			const FTransform P = SmokePuff(FVector(0.f, 0.f, 1000.f), k, T, 0.2f);
			CHECK(P.GetLocation().Z >= 1000.f && P.GetLocation().Z < 1400.f && P.GetScale3D().X < 1.5f, "smoke rises from the chimney pot and thins away");
		}
}

// --town: every piece of the town, for the previews.
static void DumpTown(const char* Path)
{
	ADelveTown* Town = new ADelveTown();
	Town->Build();
	Town->FolkTime = 4.f;
	Town->AnimateWater(2.f);           // foam and boats mid-swell, signs mid-swing
	Town->AnimateLife(0.05f, nullptr); // smoke on its way up
	FILE* F = std::fopen(Path, "w");
	std::fprintf(F, "{\"sky\": {");
	bool bFirstHour = true;
	for (const float H : { 7.f, 12.f, 17.6f, 23.f })
	{
		const DelveDayNight::FSky S = DelveDayNight::SkyAt(H);
		std::fprintf(F, "%s\"%.1f\": [%.2f, %.2f, %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, %d]", bFirstHour ? "" : ", ", H, S.LightPitch, S.LightYaw, S.LightIntensity,
			S.LightColor.R, S.LightColor.G, S.LightColor.B, S.SkyIntensity, S.FogColor.R, S.FogColor.G, S.FogColor.B, S.Lamps, S.bMoon ? 1 : 0);
		bFirstHour = false;
	}
	std::fprintf(F, "}, \"folk\": [");
	for (int32 i = 0; i < Town->Folk.Num(); ++i)
	{
		const DelveTownsfolk::FPerson& P = Town->Folk[i];
		std::fprintf(F, "%s[%.1f, %.1f, %.2f, %d, %.1f, %d]", i ? ", " : "", P.Location.X, P.Location.Y, P.Scale, (int)P.Doing, P.Yaw, (int)Town->VillagerKinds[i]);
	}
	std::fprintf(F, "], \"window\": [%.3f, %.3f, %.3f]", DelveTownKit::WindowGlow().R, DelveTownKit::WindowGlow().G, DelveTownKit::WindowGlow().B);
	std::fprintf(F, ", \"parts\": [");
	bool bFirst = true;
	for (int32 c = 0; c < Town->Scenery.Num(); ++c)
	{
		const auto& K = Town->SceneryKeys[c];
		const int Shape = K.Mesh == Dungeon::CubePath ? 0 : K.Mesh == Dungeon::CylinderPath ? 1 : K.Mesh == Dungeon::SpherePath ? 2 : 3;
		for (const FTransform& X : Town->Scenery[c]->Instances)
		{
			std::fprintf(F, "%s[%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d]", bFirst ? "" : ",", Shape, X.T.X, X.T.Y, X.T.Z, X.R.Pitch, X.R.Yaw, X.R.Roll,
				X.S.X, X.S.Y, X.S.Z, K.Color.R, K.Color.G, K.Color.B, (int)K.Surface);
			bFirst = false;
		}
	}
	// The little creatures (components, not instances): their pieces, placed where they are.
	auto Emit = [&](const DelveProps::FProp& P, const FVector& At, float Yaw)
	{
		for (const DelveProps::FPart& Part : P.Parts)
		{
			const FTransform X = DelveProps::PlacePart(Part, At, Yaw);
			const int Shape = Part.Shape == DelveProps::EShape::Cube ? 0 : Part.Shape == DelveProps::EShape::Cylinder ? 1 : Part.Shape == DelveProps::EShape::Sphere ? 2 : 3;
			std::fprintf(F, ",[%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d]", Shape, X.T.X, X.T.Y, X.T.Z, X.R.Pitch, X.R.Yaw, X.R.Roll, X.S.X, X.S.Y, X.S.Z,
				Part.Color.R, Part.Color.G, Part.Color.B, (int)Part.Surface);
		}
	};
	for (const DelveTownLife::FHen& H : Town->Hens) Emit(DelveTownKit::Hen(FLinearColor(0.86f, 0.82f, 0.74f)), FVector(H.Pos.X, H.Pos.Y, ADelveTown::GroundHeight(H.Pos)), H.Yaw);
	for (const DelveTownLife::FBird& B : Town->Birds)
	{
		Emit(DelveTownKit::BirdBody(FLinearColor(0.1f, 0.1f, 0.12f)), B.Perch, B.PerchYaw);
		for (const float Side : { -1.f, 1.f }) Emit(DelveTownKit::BirdWing(FLinearColor(0.1f, 0.1f, 0.12f), Side), DelveProps::PlacePoint(DelveTownKit::BirdShoulder(Side), B.Perch, B.PerchYaw), B.PerchYaw);
	}
	if (Town->CatRig)
	{
		const FLinearColor Fur(0.72f, 0.4f, 0.14f);
		Emit(DelveTownKit::CatBody(Fur), Town->Cat.Sill, Town->Cat.Yaw);
		Emit(DelveTownKit::CatHead(Fur), DelveProps::PlacePoint(DelveTownKit::CatNeck(), Town->Cat.Sill, Town->Cat.Yaw), Town->Cat.Yaw + 30.f);
		Emit(DelveTownKit::CatTail(Fur), DelveProps::PlacePoint(DelveTownKit::CatTailRoot(), Town->Cat.Sill, Town->Cat.Yaw), Town->Cat.Yaw);
	}
	std::fprintf(F, "], \"lights\": [");
	for (int32 l = 0; l < Town->Lights.Num(); ++l)
	{
		const FVector L = Town->Lights[l]->GetRelativeLocation();
		const bool bNight = Town->NightLights.Contains(Town->Lights[l]);
		std::fprintf(F, "%s[%.1f, %.1f, %.1f, %d]", l ? ", " : "", L.X, L.Y, L.Z, bNight ? 1 : 0);
	}
	std::fprintf(F, "]}\n");
	std::fclose(F);
}

static void TestKeys()
{
	std::vector<std::vector<char>> Masks;
	const double Cell = 0.5, X0 = -22.0, Y0 = -12.0;
	const int32 W = 88, H = 48;
	std::set<std::string> Names;
	for (int32 k = 0; k < DelveKeys::NumDesigns; ++k)
	{
		Names.insert(Dungeon::KeyName(k).S);
		const FBox2D Box = DelveKeys::Bounds(k);
		CHECK(FMath::Abs(Box.GetSize().X - 40.0) < 0.5, "key %d is %.1f cm long", k, Box.GetSize().X);
		CHECK(Box.GetSize().Y > 8.0 && Box.GetSize().Y < 24.0, "key %d is %.1f cm tall", k, Box.GetSize().Y);
		std::vector<char> Mask(W * H, 0);
		for (const TArray<FVector2D>& P : DelveKeys::Silhouette(k))
		{
			CHECK(P.Num() >= 3 && FFloorPlan::PolygonArea(P) > 0.f, "key %d has a broken piece", k);
			for (int32 i = 0; i < P.Num(); ++i)
			{
				const FVector2D A = P[i], B = P[(i + 1) % P.Num()], C = P[(i + 2) % P.Num()];
				CHECK((B - A).X * (C - B).Y - (B - A).Y * (C - B).X >= -1e-6, "key %d has a piece that isn't convex", k);
			}
			for (int32 y = 0; y < H; ++y) for (int32 x = 0; x < W; ++x)
			{
				if (FFloorPlan::PointInPolygon(FVector2D(X0 + (x + 0.5) * Cell, Y0 + (y + 0.5) * Cell), P)) Mask[y * W + x] = 1;
			}
		}
		Masks.push_back(Mask);
		TArray<FVector> V, N;
		TArray<int32> T;
		DelveKeys::BuildSolid(k, 1.f, 2.f, V, T, N);
		CHECK(T.Num() % 3 == 0 && V.Num() == N.Num() && T.Num() > 0, "key %d's solid is broken", k);
	}
	CHECK((int32)Names.size() == DelveKeys::NumDesigns, "two keys share a name");
	// Every pair differs over a good share of their combined silhouette.
	double Closest = 1.0;
	for (int32 a = 0; a < DelveKeys::NumDesigns; ++a)
	{
		for (int32 b = a + 1; b < DelveKeys::NumDesigns; ++b)
		{
			int32 Both = 0, Either = 0;
			for (int32 i = 0; i < W * H; ++i) { Both += Masks[a][i] && Masks[b][i]; Either += Masks[a][i] || Masks[b][i]; }
			const double Differ = 1.0 - Both / (double)FMath::Max(1, Either);
			Closest = FMath::Min(Closest, Differ);
			CHECK(Differ > 0.25, "keys %d and %d look too alike (%.0f%% different)", a, b, Differ * 100.0);
		}
	}
	std::printf("        8 key designs; the two most alike still differ over %.0f%% of their silhouettes\n", Closest * 100.0);
}

/** For the key sheet: every key design's silhouette. */
static void DumpKeys(const char* Path)
{
	FILE* F = std::fopen(Path, "w");
	std::fprintf(F, "[\n");
	for (int32 k = 0; k < DelveKeys::NumDesigns; ++k)
	{
		std::fprintf(F, "%s {\"name\": \"%s\", \"colour\": \"%s\", \"pieces\": [", k ? ",\n" : "", FString(DelveKeys::DesignName(k)).S.c_str(), Dungeon::KeyName(k).S.c_str());
		const auto& Pieces = DelveKeys::Silhouette(k);
		for (int32 p = 0; p < Pieces.Num(); ++p)
		{
			std::fprintf(F, "%s[", p ? ", " : "");
			for (int32 v = 0; v < Pieces[p].Num(); ++v) std::fprintf(F, "%s[%.2f, %.2f]", v ? ", " : "", Pieces[p][v].X, Pieces[p][v].Y);
			std::fprintf(F, "]");
		}
		std::fprintf(F, "]}");
	}
	std::fprintf(F, "\n]\n");
	std::fclose(F);
	std::printf("wrote %s\n", Path);
}

static void DumpIcons(const char* Path)
{
	// Painted icons, exactly as the HUD paints them: each type large in steel, and at cell size in
	// several tiers. Raw BGRA after a JSON index (the .bin file sits beside the .json).
	const std::string BinPath = std::string(Path) + ".bin";
	FILE* F = std::fopen(Path, "w");
	FILE* B = std::fopen(BinPath.c_str(), "wb");
	long Offset = 0;
	std::fprintf(F, "[\n");
	const int Tiers[] = { 4, 0, 3, 6, 7, 10 };
	for (int32 t = 1; t <= (int32)EItemType::Backpack; ++t)
	{
		std::fprintf(F, "%s {\"name\": \"%s\", \"short\": \"%s\", \"images\": [", t > 1 ? ",\n" : "", FString(Dungeon::TypeInfo((EItemType)t).Name).S.c_str(), Dungeon::ItemShortName((EItemType)t).S.c_str());
		bool bFirst = true;
		for (int k = 0; k < 6; ++k)
		{
			for (int32 Size : { 160, 40, 56 })
			{
				const bool bArmour = Dungeon::TypeInfo((EItemType)t).bHide && (EItemType)t != EItemType::Backpack;
				if (k == 0 ? Size != 160 && Size != 56 : (Size == 160 && !(k == 1 && bArmour))) continue;
				DelveIcons::FPaintInput In;
				In.Type = (EItemType)t;
				In.TierColor = Dungeon::TierColor(Tiers[k]);
				In.bLeather = Dungeon::TypeInfo((EItemType)t).bHide && (Tiers[k] == 0 || Tiers[k] == Dungeon::DragonTier);
				TArray<uint8> Px;
				DelveIcons::Paint(In, Size, Px);
				for (int32 i = 0; i < Px.Num(); ++i) std::fputc(Px[i], B);
				const FLinearColor T = In.TierColor;
				std::fprintf(F, "%s{\"tier\": %d, \"rgb\": [%.3f, %.3f, %.3f], \"size\": %d, \"offset\": %ld}", bFirst ? "" : ", ", Tiers[k], T.R, T.G, T.B, Size, Offset);
				Offset += Px.Num();
				bFirst = false;
			}
		}
		std::fprintf(F, "]}");
	}
	std::fprintf(F, "\n]\n");
	std::fclose(F);
	std::fclose(B);
	std::printf("wrote %s\n", Path);
}

static void DumpThemes(const char* Dir)
{
	// Every theme's four parts as raw 22,050 Hz mono 16-bit PCM, for the preview mixes.
	for (int32 Theme = 0; Theme < DelveThemeScore::NumThemes; ++Theme)
	{
		for (int32 Part = 0; Part < DelveThemeScore::NumParts; ++Part)
		{
			const auto Started = std::chrono::steady_clock::now();
			const TArray<int16> Pcm = DelveThemeScore::RenderPart(Theme, Part);
			int32 Peak = 0;
			for (int32 i = 0; i < Pcm.Num(); ++i) Peak = std::max(Peak, std::abs((int32)Pcm[i]));
			const std::string Path = std::string(Dir) + "/theme" + std::to_string(Theme) + "_" + std::to_string(Part) + ".pcm";
			FILE* F = std::fopen(Path.c_str(), "wb");
			for (int32 i = 0; i < Pcm.Num(); ++i) { const int16 V = Pcm[i]; std::fwrite(&V, 2, 1, F); }
			std::fclose(F);
			std::printf("theme %d part %d: %.1f s, peak %d, %.2f s\n", Theme, Part, Pcm.Num() / 22050.0, Peak,
				std::chrono::duration<double>(std::chrono::steady_clock::now() - Started).count());
		}
	}
}

static void DumpMusic(const char* Dir)
{
	// The dungeon music and its fight layers as raw 22,050 Hz mono 16-bit PCM (the demo script mixes them).
	for (EMusic M : { EMusic::Town, EMusic::Dungeon, EMusic::DungeonTension, EMusic::DungeonCombat, EMusic::DungeonDanger, EMusic::Boss, EMusic::BossDanger })
	{
		const auto Started = std::chrono::steady_clock::now();
		const TArray<int16> Pcm = DelveSounds::RenderMusic(M);
		int32 Peak = 0;
		for (int32 i = 0; i < Pcm.Num(); ++i) Peak = std::max(Peak, std::abs((int32)Pcm[i]));
		std::printf("music %d: %.1f s, peak %d, rendered in %.2f s\n", (int)M, Pcm.Num() / 22050.0, Peak, std::chrono::duration<double>(std::chrono::steady_clock::now() - Started).count());
		const std::string Path = std::string(Dir) + "/music_" + std::to_string((int)M) + ".pcm";
		FILE* F = std::fopen(Path.c_str(), "wb");
		for (int32 i = 0; i < Pcm.Num(); ++i) { const int16 V = Pcm[i]; std::fwrite(&V, 2, 1, F); }
		std::fclose(F);
	}
	const TArray<int16> Sting = DelveSounds::Render(ESfx::MusicAlarm, 0);
	FILE* F = std::fopen((std::string(Dir) + "/alarm.pcm").c_str(), "wb");
	for (int32 i = 0; i < Sting.Num(); ++i) { const int16 V = Sting[i]; std::fwrite(&V, 2, 1, F); }
	std::fclose(F);
	std::printf("wrote music to %s\n", Dir);
}

// --townsounds DIR: the town's place sounds as raw PCM (town_<track>.pcm), for the walk-through preview.
static void DumpTownSounds(const char* Dir)
{
	for (const FDelveSpot& Spot : ADelveTown::SoundSpots())
	{
		const TArray<int16> Pcm = DelveSounds::RenderAmbience(Spot.Track);
		const std::string Path = std::string(Dir) + "/town_" + std::to_string((int)Spot.Track) + ".pcm";
		FILE* F = std::fopen(Path.c_str(), "wb");
		for (int32 i = 0; i < Pcm.Num(); ++i) { const int16 V = Pcm[i]; std::fwrite(&V, 2, 1, F); }
		std::fclose(F);
		std::printf("%d %.1f %.1f %.1f %.0f %.2f\n", (int)Spot.Track, Spot.Location.X, Spot.Location.Y, Spot.Location.Z, Spot.Radius, Spot.Volume);
	}
	const TArray<int16> Shore = DelveSounds::RenderAmbience(EAmbience::Shore);   // the bed under it all
	FILE* F = std::fopen((std::string(Dir) + "/town_shore.pcm").c_str(), "wb");
	for (int32 i = 0; i < Shore.Num(); ++i) { const int16 V = Shore[i]; std::fwrite(&V, 2, 1, F); }
	std::fclose(F);
}

// ---------------------------------------------------------------------------------------------
// Lock-on: which foe the toggle picks, switching left and right, the camera's aim and turn, the
// mouse and stick flick, when the lock lets go, and the rebindable control.

static void TestLockOn()
{
	using namespace DelveLockOn;
	auto Near = [](float A, float B, float Tol) { return FMath::Abs(A - B) <= Tol; };
	const FVector O(0.f, 0.f, 0.f);
	auto At = [](float YawDeg, float Dist) { const float R = FMath::DegreesToRadians(YawDeg); return FVector(FMath::Cos(R) * Dist, FMath::Sin(R) * Dist, 0.f); };
	auto Cand = [](const FVector& L, bool bValid = true) { FCandidate C; C.Location = L; C.bValid = bValid; return C; };

	// Angles round the view, wrapping at 180.
	CHECK(Near(YawOffset(O, 0.f, FVector(0.f, 100.f, 0.f)), 90.f, 0.01f), "a foe on +Y is 90 degrees right");
	CHECK(Near(YawOffset(O, 350.f, FVector(100.f, 0.f, 0.f)), 10.f, 0.01f), "the offset doesn't wrap: %f", YawOffset(O, 350.f, FVector(100.f, 0.f, 0.f)));
	CHECK(Near(YawOffset(O, -170.f, At(170.f, 500.f)), -20.f, 0.01f), "the offset doesn't wrap across 180");

	// The toggle: in front, in range, nearest the centre; nearer wins at the same angle.
	{
		TArray<FCandidate> C;
		CHECK(PickTarget(O, 0.f, C) == INDEX_NONE, "picked a target from nobody");
		C.Add(Cand(At(50.f, 600.f)));    // off to the side
		C.Add(Cand(At(5.f, 900.f)));     // almost dead ahead
		C.Add(Cand(At(0.f, 2500.f)));    // dead ahead but out of range
		C.Add(Cand(At(180.f, 300.f)));   // behind
		C.Add(Cand(At(0.f, 400.f), false));   // in another room
		CHECK(PickTarget(O, 0.f, C) == 1, "didn't pick the foe in front: %d", PickTarget(O, 0.f, C));
		C.Add(Cand(At(5.f, 500.f)));
		CHECK(PickTarget(O, 0.f, C) == 5, "at the same angle the nearer foe should win");
		// Turn round and the one behind is the target.
		CHECK(PickTarget(O, 180.f, C) == 3, "the view yaw is ignored");
		// Nobody in range and in front.
		TArray<FCandidate> Far;
		Far.Add(Cand(At(0.f, LockRange + 10.f)));
		Far.Add(Cand(At(LockHalfAngle + 5.f, 300.f)));
		CHECK(PickTarget(O, 0.f, Far) == INDEX_NONE, "locked a foe out of range or outside the view");
	}

	// Switching: nearest round the view in the asked direction, staying put at the end of the line.
	{
		TArray<FCandidate> C;
		C.Add(Cand(At(-30.f, 700.f)));   // left
		C.Add(Cand(At(0.f, 700.f)));     // centre (current)
		C.Add(Cand(At(40.f, 700.f)));    // right
		C.Add(Cand(At(15.f, 700.f), false));   // not lockable: skipped
		C.Add(Cand(At(20.f, LockRange + 50.f)));   // out of range: skipped
		C.Add(Cand(At(90.f, 700.f)));    // further right
		CHECK(SwitchTarget(O, 0.f, C, 1, 1) == 2, "switching right didn't take the next foe right: %d", SwitchTarget(O, 0.f, C, 1, 1));
		CHECK(SwitchTarget(O, 0.f, C, 1, -1) == 0, "switching left didn't take the foe on the left");
		CHECK(SwitchTarget(O, 0.f, C, 2, 1) == 5, "switching right again didn't move on");
		CHECK(SwitchTarget(O, 0.f, C, 0, -1) == 0, "switching past the end should stay put");
		CHECK(SwitchTarget(O, 0.f, C, 1, 0) == 1 && SwitchTarget(O, 0.f, C, INDEX_NONE, 1) == INDEX_NONE, "no direction or no target should change nothing");
		// Across the back of the view (yaw 180): the foe at 190 is just to the right of the one at 160.
		TArray<FCandidate> W;
		W.Add(Cand(At(160.f, 700.f)));
		W.Add(Cand(At(-170.f, 700.f)));
		W.Add(Cand(At(100.f, 700.f)));
		CHECK(SwitchTarget(O, 175.f, W, 0, 1) == 1, "switching right broke where the angle wraps");
		CHECK(SwitchTarget(O, 175.f, W, 1, -1) == 0, "switching left broke where the angle wraps");
	}

	// The camera's aim: level, and clamped when the foe is right below or towering above.
	{
		const FRotator Level = AimAt(FVector(0.f, 0.f, 100.f), FVector(0.f, 500.f, 100.f));
		CHECK(Near(static_cast<float>(Level.Yaw), 90.f, 0.01f) && Near(static_cast<float>(Level.Pitch), 0.f, 0.01f), "level aim is off: %f %f", Level.Yaw, Level.Pitch);
		const FRotator Down = AimAt(FVector(0.f, 0.f, 100.f), FVector(500.f, 0.f, -100.f));
		CHECK(Down.Pitch < -20.f && Down.Pitch >= MinPitch, "looking down at a foe: %f", Down.Pitch);
		CHECK(Near(static_cast<float>(AimAt(FVector(0.f, 0.f, 500.f), FVector(10.f, 0.f, 0.f)).Pitch), MinPitch, 0.01f), "a foe at your feet should clamp the pitch");
		CHECK(Near(static_cast<float>(AimAt(FVector(0.f, 0.f, 0.f), FVector(100.f, 0.f, 900.f)).Pitch), MaxPitch, 0.01f), "a towering foe should clamp the pitch");
		CHECK(Near(static_cast<float>(AimAt(O, O).Pitch), 0.f, 0.01f), "aiming at your own position should be harmless");
	}

	// Turning the camera: eases in, the short way round, never overshooting, and settles.
	{
		const FRotator Desired(-10.f, -170.f, 0.f);
		FRotator R(0.f, 170.f, 5.f);
		const FRotator First = TurnToward(R, Desired, 1.f / 60.f);
		CHECK(First.Yaw > 170.f && First.Yaw < 190.f, "the camera turned the long way round: %f", First.Yaw);
		CHECK(First.Roll == 0.f, "the camera rolled");
		CHECK(TurnToward(R, Desired, 0.f) .Yaw == R.Yaw, "no time passed but the camera moved");
		for (int32 i = 0; i < 120; ++i)
		{
			R = TurnToward(R, Desired, 1.f / 60.f);
		}
		CHECK(Near(static_cast<float>(FRotator::NormalizeAxis(R.Yaw - Desired.Yaw)), 0.f, 0.05f) && Near(static_cast<float>(R.Pitch), -10.f, 0.05f), "the camera didn't settle on the target: %f %f", R.Yaw, R.Pitch);
		// A long frame lands on the target rather than past it.
		const FRotator Long = TurnToward(FRotator(0.f, 0.f, 0.f), FRotator(0.f, 60.f, 0.f), 5.f);
		CHECK(Long.Yaw > 59.9f && Long.Yaw <= 60.f, "a long frame overshot: %f", Long.Yaw);
		// Pitch stored as 350 (Unreal's 0-360 form) means -10.
		CHECK(Near(static_cast<float>(TurnToward(FRotator(350.f, 0.f, 0.f), FRotator(-10.f, 0.f, 0.f), 1.f).Pitch), -10.f, 0.01f), "pitch in 0-360 form confused the turn");
	}

	// Flicks: one switch per stick push; a quick mouse flick switches, slow drift never does.
	{
		FFlick F;
		CHECK(F.Update(0.f, 0.8f, 0.016f) == 1, "pushing the stick right didn't switch");
		CHECK(F.Update(0.f, 0.9f, 0.016f) == 0, "holding the stick switched again");
		CHECK(F.Update(0.f, 0.45f, 0.016f) == 0 && F.Update(0.f, 0.8f, 0.016f) == 0, "easing off only half-way re-armed the stick");
		CHECK(F.Update(0.f, 0.1f, 0.016f) == 0 && F.Update(0.f, -0.7f, 0.016f) == -1, "pushing the stick left after letting go didn't switch left");
		F.Reset();
		CHECK(F.Update(MouseFlick + 1.f, 0.f, 0.016f) == 1, "a quick mouse flick right didn't switch");
		CHECK(F.Update(0.f, 0.f, 0.016f) == 0, "a flick switched twice");
		CHECK(F.Update(-(MouseFlick * 0.6f), 0.f, 0.016f) == 0 && F.Update(-(MouseFlick * 0.6f), 0.f, 0.016f) == -1, "a two-frame flick left didn't switch");
		F.Reset();
		int32 Switches = 0;
		for (int32 i = 0; i < 600; ++i)
		{
			Switches += FMath::Abs(F.Update(0.25f, 0.f, 1.f / 60.f));   // 15 degrees a second of drift
		}
		CHECK(Switches == 0, "slow mouse drift switched target %d times", Switches);
	}

	// Letting go.
	CHECK(!ShouldBreak(O, At(30.f, BreakRange - 10.f)) && ShouldBreak(O, At(30.f, BreakRange + 10.f)), "the lock breaks at the wrong distance");
	CHECK(BreakRange > LockRange, "a foe could be locked and let go at once");

	// The control: rebindable, its own key, and older settings saves pick up its default.
	CHECK(FDelveSettings::DefaultKey(EDelveAction::LockOn, 0) == EKeys::R && FDelveSettings::DefaultKey(EDelveAction::LockOn, FDelveSettings::GamepadColumn) == EKeys::Gamepad_RightThumbstick, "lock-on defaults changed");
	CHECK(!FDelveSettings::ActionName(EDelveAction::LockOn).IsEmpty(), "lock-on has no name in the controls menu");
	for (int32 a = 0; a < static_cast<int32>(EDelveAction::Num); ++a)
	{
		for (int32 c = 0; c < FDelveSettings::NumColumns; ++c)
		{
			const FKey K = FDelveSettings::DefaultKey(EDelveAction::LockOn, c);
			if (a != static_cast<int32>(EDelveAction::LockOn) && K.IsValid())
			{
				for (int32 c2 = 0; c2 < FDelveSettings::NumColumns; ++c2)
				{
					CHECK(!(FDelveSettings::DefaultKey(static_cast<EDelveAction>(a), c2) == K), "lock-on's default key is shared with action %d", a);
				}
			}
		}
	}
	{
		FDelveSettings Custom;
		Custom.Bindings[static_cast<int32>(EDelveAction::LockOn)][0] = EKeys::X;
		UDelveSettingsSave Save;
		Save.From(Custom);
		FDelveSettings Back;
		Save.To(Back);
		CHECK(Back.Key(EDelveAction::LockOn, 0) == EKeys::X, "a rebound lock-on key didn't survive a save");
		Save.Bindings.SetNum(static_cast<int32>(EDelveAction::LockOn) * FDelveSettings::NumColumns);   // saved before lock-on existed
		FDelveSettings Old;
		Save.To(Old);
		CHECK(Old.Key(EDelveAction::LockOn, 0) == EKeys::R && Old.Key(EDelveAction::SwapWeapons, 0) == EKeys::C, "an older settings save broke the lock-on default");
	}
}

// The floor bot (floor_bot.h) plays whole floors through the real game mode in the mock's live world:
// every room cleared, keys taken, gates unsealed, chests and shrines used, the boss killed, the hoard
// gathered, then the stairs or the portal home. DELVE_BOT_FLOORS=N plays N floors per theme instead of
// the quick default (a heavier sweep; see README).
static void TestFloorBot()
{
	using namespace FloorBot;
	const auto Started = std::chrono::steady_clock::now();
	Setup();
	const int32 NumThemes = EnemyCatalog::Themes().Num();
	const char* Env = getenv("DELVE_BOT_FLOORS");
	const int32 PerTheme = Env ? FMath::Max(1, std::atoi(Env)) : 0;
	if (const char* Survey = getenv("DELVE_WAKE_SURVEY"))
	{
		const FWakeSurvey W = SurveyWake(std::atoi(Survey), 4.f);
		std::printf("    %d rooms: %d never wake, %d wake only on under 4 m2, smallest %.2f m2\n", W.Rooms, W.None, W.Tiny, W.Smallest);
		for (const auto& KV : W.TinyBySetPiece) std::printf("      %s: %d\n", KV.first.empty() ? "(plain)" : KV.first.c_str(), KV.second);
	}
	if (PerTheme == 0)
	{
		// Quick: floors 1-3, down each of the two stairways in turn, and home through the portal, then a
		// deeper floor played without god mode (it may end in death, which is checked too).
		FPlan Plan;
		Plan.Themes = Themes(0, 3);
		RunExpedition(Plan);
		FPlan Honest;
		Honest.StartFloor = 6;
		Honest.Themes = Themes(5, 1);
		Honest.bHonest = true;
		RunExpedition(Honest);
	}
	else
	{
		// Sweep: an expedition per theme, starting deeper each time (floors 1 to 28 and on down), then
		// one honest floor per theme.
		for (int32 t = 0; t < NumThemes; ++t)
		{
			FPlan Plan;
			Plan.StartFloor = 1 + t * 3;
			Plan.Themes = Themes(t, PerTheme);
			RunExpedition(Plan);
		}
		for (int32 t = 0; t < NumThemes; ++t)
		{
			FPlan Honest;
			Honest.StartFloor = 2 + t * 2;
			Honest.Themes = Themes(t, 1);
			Honest.bHonest = true;
			RunExpedition(Honest);
		}
	}
	// Every room wakes on a decent stretch of floor, however it's furnished (it used to count 2 m from every
	// prop as well as the walls, so about one room in a hundred woke only on a sliver, or nowhere).
	{
		FDelveNav Nav;
		Nav.SetOutline({ FVector2D(-800, -800), FVector2D(800, -800), FVector2D(800, 800), FVector2D(-800, 800) });
		Nav.AddBox(FVector2D(150, 0), FVector2D(50, 50));
		CHECK(Nav.IsDeepInside(FVector2D(0, 0), 200.f) && !Nav.CanStand(FVector2D(0, 0), 200.f), "a metre from a crate, far from the walls: deep inside");
		CHECK(!Nav.IsDeepInside(FVector2D(150, 0), 200.f), "not inside the crate");
		CHECK(!Nav.IsDeepInside(FVector2D(700, 0), 200.f) && !Nav.IsDeepInside(FVector2D(0, 900), 200.f), "not near or beyond the walls");
		const FWakeSurvey W = SurveyWake(16, 8.f, 50.0);
		CHECK(W.Tiny == 0, "%d of %d rooms wake only on under 8 m2 of floor (smallest %.2f m2)", W.Tiny, W.Rooms, W.Smallest);
	}
	// Multi-level rooms: the bot only takes stairs (a step over a drop is refused), so standing on a level
	// means it walked there. Every key and every monster up there was reached (the floor checks above).
	std::printf("    levels: %d rooms with %d balconies and %d pits; stood on %zu of them (%.0f s up, %.0f s down); %d monsters started up high, %d down low; %d drops landed on levels; %d steps refused at an edge\n",
		Totals.LevelRooms, Totals.Balconies, Totals.Pits, Totals.LevelsStoodOn.size(), Totals.FramesUp * Dt, Totals.FramesDown * Dt, Totals.MonstersUp, Totals.MonstersDown, Totals.DropsOnLevels, LedgeRefusals);
	CHECK(Totals.LevelRooms > 0, "the bot's floors had no balconies or pits to try");
	CHECK(Totals.LevelsStoodOn.size() > 0, "the bot never stood on a balcony or in a pit");
	const double Wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - Started).count();
	std::printf("    %d floors (%zu themes, depths %d-%d): %d rooms cleared, %d kills, %d gates, %d chests (%d mimics), %d shrines, %d bosses, %d descents, %d portals home, %d deaths, %d stuck; %.0f game min in %.0f s\n",
		Totals.Floors, Totals.Themes.size(), Totals.Depths.empty() ? 0 : *Totals.Depths.begin(), Totals.Depths.empty() ? 0 : *Totals.Depths.rbegin(),
		Totals.Rooms, Totals.Kills, Totals.Gates, Totals.Chests, Totals.Mimics, Totals.Shrines, Totals.Bosses, Totals.Descents, Totals.PortalsHome, Totals.Deaths, Totals.SoftLocks,
		Totals.GameSeconds / 60.0, Wall);
	CHECK(Totals.ByStairway[0] > 0 && Totals.ByStairway[1] > 0, "the bot went down both stairways (%d and %d times)", Totals.ByStairway[0], Totals.ByStairway[1]);
	Teardown();
}

static void DumpBosses(const char* Path)
{
	// Every boss exactly as the game builds it, plus the regular monsters they summon, as JSON for
	// Tools/BalanceSim/boss_sim.py (so the boss balance sim never drifts from the C++ tables).
	FILE* F = std::fopen(Path, "w");
	if (!F)
	{
		std::printf("can't write %s\n", Path);
		return;
	}
	auto Attack = [F](const FEnemyAttack& A, bool bLast)
	{
		std::fprintf(F, "{\"kind\":%d,\"windup\":%.4f,\"recover\":%.4f,\"min_range\":%.1f,\"max_range\":%.1f,\"hit_range\":%.1f,"
			"\"damage\":%.4f,\"count\":%d,\"duration\":%.4f,\"weight\":%.4f,\"element\":%d}%s",
			(int)A.Kind, A.Windup, A.Recover, A.MinRange, A.MaxRange, A.HitRange, A.DamageMult, (int)A.Count, A.Duration, A.Weight, (int)A.Element, bLast ? "" : ",");
	};
	std::fprintf(F, "{\"regulars\":[\n");
	const TArray<FEnemyDef>& Regs = EnemyCatalog::Regulars();
	for (int32 i = 0; i < Regs.Num(); ++i)
	{
		const FEnemyDef& R = Regs[i];
		std::fprintf(F, "{\"id\":%d,\"name\":\"%s\",\"health\":%.4f,\"damage\":%.4f,\"attacks\":[", i, *R.Name, R.Health, R.Damage);
		for (int32 k = 0; k < R.Attacks.Num(); ++k) Attack(R.Attacks[k], k == R.Attacks.Num() - 1);
		std::fprintf(F, "]}%s\n", i == Regs.Num() - 1 ? "" : ",");
	}
	std::fprintf(F, "],\"bosses\":[\n");
	for (int32 i = 0; i < EnemyCatalog::NumBosses(); ++i)
	{
		const FEnemyDef& B = EnemyCatalog::Boss(i);
		std::fprintf(F, "{\"id\":%d,\"name\":\"%s\",\"title\":\"%s\",\"health\":%.4f,\"damage\":%.4f,\"speed\":%.4f,\"stagger\":%.4f,"
			"\"undead\":%s,\"gold\":%.4f,\"radius\":%.1f,\"summons\":[", B.BossId, *B.Name, *B.Title,
			B.Health, B.Damage, B.Speed, B.StaggerThreshold, B.bUndead ? "true" : "false", B.GoldMult, B.Radius);
		for (int32 k = 0; k < B.SummonPool.Num(); ++k) std::fprintf(F, "%d%s", B.SummonPool[k], k == B.SummonPool.Num() - 1 ? "" : ",");
		std::fprintf(F, "],\"attacks\":[");
		for (int32 k = 0; k < B.Attacks.Num(); ++k) Attack(B.Attacks[k], k == B.Attacks.Num() - 1);
		std::fprintf(F, "]}%s\n", i == EnemyCatalog::NumBosses() - 1 ? "" : ",");
	}
	std::fprintf(F, "]}\n");
	std::fclose(F);
	std::printf("wrote %d bosses to %s\n", EnemyCatalog::NumBosses(), Path);
}


// The Enchanter's Bench: its eight tools (drops, haul, saving), its two services, and the pavilion in town.
static void TestEnchanter()
{
	using namespace DelveEnchanter;
	// ---- The tools ----
	CHECK(NumPieces == 8 && AllPieces == 255, "eight tools");
	CHECK(Count(0) == 0 && Count(0b1011) == 3 && Count(AllPieces) == 8 && IsComplete(AllPieces) && !IsComplete(127), "counting tools");
	for (int32 k = 0; k < NumPieces; ++k)
	{
		CHECK(!PieceName(k).IsEmpty() && PieceProp(k).Parts.Num() >= 3, "tool %d has a name and a model", k);
		float Top = 0.f, Bottom = 1e9f, Wide = 0.f;
		for (const DelveProps::FPart& P : PieceProp(k).Parts)
		{
			for (int32 c = 0; c < 8; ++c)
			{
				// Each corner of the part's box, turned as the part is.
				const FVector Corner((c & 1 ? 0.5 : -0.5) * P.Size.X, (c & 2 ? 0.5 : -0.5) * P.Size.Y, (c & 4 ? 0.5 : -0.5) * P.Size.Z);
				const FVector W = P.Location + DelveProps::RotateBy(P.Rotation, Corner);
				Top = FMath::Max(Top, (float)W.Z);
				Bottom = FMath::Min(Bottom, (float)W.Z);
				Wide = FMath::Max(Wide, (float)FMath::Max(FMath::Abs(W.X), FMath::Abs(W.Y)));
			}
		}
		CHECK(Top > 2.f && Top < 25.f && Bottom > -2.f && Wide < 15.f, "tool %d is hand-sized and stands on the bench (top %.1f, bottom %.1f)", k, Top, Bottom);
	}
	CHECK(DropChance(ESource::Mimic) > DropChance(ESource::Boss) && DropChance(ESource::Boss) >= DropChance(ESource::HiddenChest) && DropChance(ESource::HiddenChest) > DropChance(ESource::OrnateChest)
		&& DropChance(ESource::OrnateChest) > 0.f, "mimics the likeliest, then bosses and hidden chambers, then any ornate chest");
	{
		int32 Hits[NumPieces] = {}, Wrong = 0, Rolls = 0;
		FRandomStream R(77);
		for (int32 i = 0; i < 200000; ++i)
		{
			const int32 Owned = R.RandRange(0, AllPieces - 1);
			const int32 Got = RollPiece(ESource::Mimic, Owned, R.FRand(), R.FRand());
			if (Got == INDEX_NONE) continue;
			++Rolls;
			Wrong += Has(Owned, Got) ? 1 : 0;
		}
		for (int32 i = 0; i < 40000; ++i)
		{
			const int32 Got = RollPiece(ESource::Mimic, 0, 0.f, R.FRand());
			if (Got != INDEX_NONE) ++Hits[Got];
		}
		CHECK(Wrong == 0, "%d drops brought a tool already owned, carried or lying on the floor", Wrong);
		const float Rate = Rolls / 200000.f;
		CHECK(FMath::Abs(Rate - DropChance(ESource::Mimic)) < 0.01f, "drops come at their chance (%.3f)", Rate);
		int32 Lo = 1 << 30, Hi = 0;
		for (int32 k = 0; k < NumPieces; ++k) { Lo = FMath::Min(Lo, Hits[k]); Hi = FMath::Max(Hi, Hits[k]); }
		CHECK(Lo > 0 && Hi < Lo * 1.5f, "each missing tool is as likely as the next (%d-%d)", Lo, Hi);
		CHECK(RollPiece(ESource::Mimic, AllPieces, 0.f, 0.5f) == INDEX_NONE, "nothing drops once every tool is accounted for");
		CHECK(RollPiece(ESource::Boss, 0, DropChance(ESource::Boss), 0.5f) == INDEX_NONE && RollPiece(ESource::Boss, 0, 0.f, 0.999f) == NumPieces - 1, "the roll edges");
		CHECK(RollPiece(ESource::Boss, AllPieces & ~(1 << 5), 0.f, 0.999f) == 5, "the last missing tool is the one that drops");
	}
	// Pacing: from how often floors hold mimics and hidden chambers (measured on real floors) plus a boss each and
	// some ornate chests elsewhere, losing nothing to deaths, the set should take dozens of floors, not a handful or hundreds.
	{
		int32 Mimics = 0, Hidden = 0, Floors = 0;
		for (int32 f = 0; f < 300; ++f)
		{
			BuildFloorLayout(1 + f % 60, 9000 + f);
			++Floors;
			for (const FDungeonNode& N : GGen->Nodes)
			{
				Mimics += N.Secret == ESecretKind::Mimic ? 1 : 0;
				Hidden += N.Type == ERoomType::Hidden ? 1 : 0;
			}
		}
		const float MimicsPerFloor = (float)Mimics / Floors, HiddenPerFloor = (float)Hidden / Floors;
		constexpr float OrnatePerFloor = 0.5f;   // (an estimate: ornate chests in ordinary rooms, vaults and caches)
		FRandomStream R(4242);
		double Total = 0.0;
		constexpr int32 Players = 2000;
		for (int32 p = 0; p < Players; ++p)
		{
			int32 Owned = 0, Floor = 0;
			while (!IsComplete(Owned) && Floor < 1000)
			{
				++Floor;
				auto Try = [&](ESource Src, float Expected)
				{
					for (float Left = Expected; Left > 0.f; Left -= 1.f)
					{
						if (R.FRand() >= FMath::Min(Left, 1.f)) break;
						const int32 Got = RollPiece(Src, Owned, R.FRand(), R.FRand());
						if (Got != INDEX_NONE) Owned |= 1 << Got;
					}
				};
				Try(ESource::Boss, 1.f);
				Try(ESource::Mimic, MimicsPerFloor);
				Try(ESource::HiddenChest, HiddenPerFloor * 1.3f);   // a hidden chamber's sure ornate chest, and sometimes its second
				Try(ESource::OrnateChest, OrnatePerFloor);
			}
			Total += Floor;
		}
		const double Mean = Total / Players;
		std::printf("        tools: %.2f mimics and %.2f hidden chambers a floor; the whole set takes %.0f floors on average\n", MimicsPerFloor, HiddenPerFloor, Mean);
		CHECK(Mean > 25.0 && Mean < 55.0, "the set takes about 30-50 floors (%.0f)", Mean);
	}

	// ---- Rerolling a property ----
	{
		int32 Bad = 0, Changed = 0, Tried = 0;
		for (int32 i = 0; i < 3000; ++i)
		{
			FItemData Ring = Dungeon::MakeItem(i % 3 == 0 ? EItemType::Ring : i % 3 == 1 ? EItemType::Necklace : EItemType::Bracelet, 80 + i % 40, 0.f);
			if (Ring.Properties.Num() < 2) continue;
			++Tried;
			const FItemData Before = Ring;
			const int32 Line = i % Ring.Properties.Num();
			if (!Dungeon::RerollProperty(Ring, Line)) { ++Bad; continue; }
			for (int32 l = 0; l < Ring.Properties.Num(); ++l)
			{
				if (l != Line)
				{
					Bad += (Ring.Properties[l].Type != Before.Properties[l].Type || Ring.Properties[l].Roll != Before.Properties[l].Roll || Ring.Properties[l].Element != Before.Properties[l].Element) ? 1 : 0;
					Bad += Ring.Properties[l].Type == Ring.Properties[Line].Type ? 1 : 0;   // no duplicates
				}
			}
			Bad += Ring.Properties.Num() != Before.Properties.Num() || Ring.Level != Before.Level ? 1 : 0;
			Changed += (Ring.Properties[Line].Type != Before.Properties[Line].Type || Ring.Properties[Line].Roll != Before.Properties[Line].Roll) ? 1 : 0;
		}
		CHECK(Tried > 300 && Bad == 0, "%d rerolls touched another line, duplicated a property or failed (of %d)", Bad, Tried);
		CHECK(Changed > Tried * 0.95f, "a reroll nearly always changes the line (%d of %d)", Changed, Tried);
		FItemData Sword = Dungeon::MakeItem(EItemType::Longsword, 20, 0.f);
		FItemData Ring = Dungeon::MakeItem(EItemType::Ring, 20, 0.f);
		CHECK(!Dungeon::RerollProperty(Sword, 0) && !Dungeon::RerollProperty(Ring, 5) && !Dungeon::RerollProperty(Ring, -1), "only jewellery, and only a line it has");
		CHECK(!CanReroll(Sword, 0) && CanReroll(Ring, 0) && !CanReroll(Ring, Ring.Properties.Num()), "CanReroll agrees");
		Ring.Rerolls = 0;
		const int32 C0 = RerollCost(Ring);
		Ring.Rerolls = 1;
		const int32 C1 = RerollCost(Ring);
		Ring.Rerolls = 50;
		const int32 CMax = RerollCost(Ring);
		Ring.Rerolls = RerollGrowthCap;
		CHECK(C0 >= 25 && C1 > C0 && FMath::Abs(C1 - C0 * RerollGrowth) <= 2 && CMax == RerollCost(Ring), "each reroll costs half as much again, up to a cap (%d, %d)", C0, C1);
		FItemData Deep = Dungeon::MakeItem(EItemType::Ring, 100, 0.f);
		CHECK(RerollCost(Deep) > C0, "deeper jewellery costs more to reroll");
	}

	// ---- Moving an enchantment ----
	{
		FItemData Fire = Dungeon::MakeItem(EItemType::Mace, 30, 0.f); Fire.Enchant = EEnchant::Fire;
		FItemData Plain = Dungeon::MakeItem(EItemType::PlateArmour, 40, 0.f);
		FItemData Other = Dungeon::MakeItem(EItemType::Helmet, 40, 0.f); Other.Enchant = EEnchant::Ice;
		FItemData Ring = Dungeon::MakeItem(EItemType::Ring, 40, 0.f);
		CHECK(CheckMove(Fire, Plain, false) == EMoveCheck::Ok, "an enchantment can go onto an unenchanted piece");
		CHECK(CheckMove(Plain, Fire, false) == EMoveCheck::NoEnchant, "nothing to move from a plain item");
		CHECK(CheckMove(Fire, Fire, true) == EMoveCheck::SameItem, "not onto itself");
		CHECK(CheckMove(Fire, FItemData(), false) == EMoveCheck::NoTarget, "not onto an empty cell");
		CHECK(CheckMove(Fire, Other, false) == EMoveCheck::TargetEnchanted, "not onto an enchanted item");
		CHECK(CheckMove(Fire, Ring, false) == EMoveCheck::TargetJewellery, "jewellery carries properties, never enchantments");
		for (int32 c = 1; c <= (int32)EMoveCheck::TargetJewellery; ++c) CHECK(!MoveCheckText((EMoveCheck)c).IsEmpty(), "every refusal says why");
		CHECK(MoveCost(Fire, Plain) >= 100 && MoveCost(Fire, Dungeon::MakeItem(EItemType::PlateArmour, 100, 0.f)) > MoveCost(Fire, Plain), "moving costs more on deeper gear");
	}

	// ---- At the bench, with the character ----
	ADungeonGameMode* GM = new ADungeonGameMode();
	ADungeonCharacter* Player = new ADungeonCharacter();
	UGameplayStatics::MockPlayerPawn = Player;
	UWorld::MockGameMode = GM;
	UGameplayStatics::MockNewSave = [] { return static_cast<USaveGame*>(new UDelveSaveGame()); };
	UGameplayStatics::MockSlots().clear();
	Player->GiveStarterKit();
	Player->bInTown = true;
	GM->bInTown = true;
	{
		// Rerolling a worn ring's second line: gold spent, the count goes up, the first line untouched.
		FItemData Ring;
		do { Ring = Dungeon::MakeItem(EItemType::Ring, 90, 0.f); } while (Ring.Properties.Num() < 2);
		Player->Equipped[(int32)EGearSlot::Ring1] = Ring;
		Player->RecalcStats();
		const int32 Cost = RerollCost(Ring);
		Player->Gold = Cost + 5;
		CHECK(Player->BenchReroll(0, (int32)EGearSlot::Ring1, 1), "the bench rerolls a worn ring");
		const FItemData& After = Player->Equipped[(int32)EGearSlot::Ring1];
		CHECK(Player->Gold == 5 && After.Rerolls == 1, "for its price (gold %d), and counts it", Player->Gold);
		CHECK(After.Properties[0].Type == Ring.Properties[0].Type && After.Properties[0].Roll == Ring.Properties[0].Roll, "the other line is untouched");
		const FItemData Snapshot = After;
		CHECK(!Player->BenchReroll(0, (int32)EGearSlot::Ring1, 1) && Player->Gold == 5 && Player->Equipped[(int32)EGearSlot::Ring1].Properties[1].Roll == Snapshot.Properties[1].Roll
			&& Player->Equipped[(int32)EGearSlot::Ring1].Rerolls == 1, "too poor: nothing changes");
		Player->Gold = 1000000;
		CHECK(!Player->BenchReroll(0, (int32)EGearSlot::MainHand, 0) && Player->Gold == 1000000, "a sword has no properties to reroll, and costs nothing");
		CHECK(!Player->BenchReroll(1, 0, 0), "an empty cell can't be rerolled");
		// Its stats follow the new line.
		const FPlayerStats Expected = Dungeon::ComputeStats(Player->Equipped);
		CHECK(FMath::IsNearlyEqual(Player->GetStats().Luck, Expected.Luck) && FMath::IsNearlyEqual(Player->GetStats().AttackSpeedMult, Expected.AttackSpeedMult)
			&& FMath::IsNearlyEqual(Player->GetStats().MaxHealth, Expected.MaxHealth), "worn stats follow a reroll");
	}
	{
		// Moving a pack mace's fire onto the worn body armour: the mace crumbles, the armour wards fire.
		FItemData Mace = Dungeon::MakeItem(EItemType::Mace, 20, 0.f); Mace.Enchant = EEnchant::Fire;
		Player->Pack[2] = Mace;
		Player->Equipped[(int32)EGearSlot::Body] = Dungeon::MakeItem(EItemType::PlateArmour, 25, 0.f);
		Player->Pack[4] = Dungeon::MakeItem(EItemType::Ring, 25, 0.f);
		Player->Gold = 0;
		CHECK(!Player->BenchChooseDonor(1, 3), "an empty cell has nothing to give");
		CHECK(Player->BenchChooseDonor(1, 2) && Player->GetBenchDonor() && Player->GetBenchDonor()->Enchant == EEnchant::Fire, "the mace's enchantment is chosen");
		CHECK(Player->CheckBenchMove(1, 2) == EMoveCheck::SameItem && Player->CheckBenchMove(1, 4) == EMoveCheck::TargetJewellery
			&& Player->CheckBenchMove(0, (int32)EGearSlot::Body) == EMoveCheck::Ok, "the screen's checks");
		CHECK(!Player->BenchBind(0, (int32)EGearSlot::Body) && Player->Pack[2].Enchant == EEnchant::Fire, "no gold, no binding: the mace keeps it");
		Player->Gold = MoveCost(Mace, Player->Equipped[(int32)EGearSlot::Body]) + 7;
		CHECK(Player->BenchBind(0, (int32)EGearSlot::Body), "bound for its price");
		CHECK(Player->Gold == 7 && Player->Pack[2].IsEmpty() && Player->Equipped[(int32)EGearSlot::Body].Enchant == EEnchant::Fire, "the mace is gone and the armour carries fire (gold %d)", Player->Gold);
		CHECK(Player->GetBenchDonor() == nullptr, "and the bench is ready for the next");
		CHECK(Dungeon::ComputeStats(Player->Equipped).Armor == Player->GetStats().Armor, "worn stats are recalculated");
		CHECK(!Player->BenchBind(1, 4), "with nothing chosen, nothing is bound");
		// A worn weapon given up as the donor leaves an empty hand and stats to match.
		FItemData Sword = Dungeon::MakeItem(EItemType::Longsword, 30, 0.f); Sword.Enchant = EEnchant::Lightning;
		Player->Equipped[(int32)EGearSlot::MainHand] = Sword;
		Player->SecondSet[1] = Dungeon::MakeItem(EItemType::SmallShield, 30, 0.f);
		Player->RecalcStats();
		Player->Gold = 1000000;
		CHECK(Player->BenchChooseDonor(0, (int32)EGearSlot::MainHand) && Player->BenchBind(2, 1), "a worn sword's lightning onto the second set's shield");
		CHECK(Player->Equipped[(int32)EGearSlot::MainHand].IsEmpty() && Player->SecondSet[1].Enchant == EEnchant::Lightning, "the sword is gone, the shield wards lightning");
		CHECK(Player->GetStats().WeaponType == EItemType::None, "and you're empty-handed");
		CHECK(UGameplayStatics::DoesSaveGameExist(UDelveSaveGame::SlotName, 0), "the bench's work is saved straight away");
	}
	{
		// The tools as haul: lost if you fall, the bench's once you're home, and only the bench's are saved.
		Player->GiveStarterKit();
		CHECK(Player->BenchPieces == 0 && Player->HaulPieces == 0, "a fresh profile has none");
		Player->bInTown = false;
		GM->bInTown = false;
		Player->OnEnterDungeon();
		Player->NoteFloorPiece(3);
		CHECK(Player->GetPiecesAccountedFor() == (1 << 3), "a tool dropped on the floor can't drop again");
		CHECK(Player->CollectBenchPiece(3) && Player->HaulPieces == (1 << 3) && Player->BenchPieces == 0 && Player->FloorPieces == 0, "picked up, it's haul");
		Player->ArriveInTown(true, false);
		CHECK(Player->HaulPieces == 0 && Player->BenchPieces == 0, "fall, and the dungeon keeps it");
		Player->bInTown = false;
		Player->OnEnterDungeon();
		Player->CollectBenchPiece(3);
		Player->CollectBenchPiece(6);
		Player->NoteFloorPiece(1);
		Player->OnNewFloor(2);
		CHECK(Player->FloorPieces == 0, "one left lying on the last floor can turn up again");
		Player->ArriveInTown(false, false);
		CHECK(Player->BenchPieces == ((1 << 3) | (1 << 6)) && Player->HaulPieces == 0, "home through the portal: the bench has them");
		Player->bInTown = false;
		Player->OnEnterDungeon();
		Player->CollectBenchPiece(0);
		GM->SaveProfile();
		Player->BenchPieces = 0;
		CHECK(GM->LoadProfile(Player) && Player->BenchPieces == ((1 << 3) | (1 << 6)), "the bench's tools are saved, the one being carried isn't");
		Player->SetBenchPieces(0x7FFF);
		CHECK(Player->BenchPieces == AllPieces, "a damaged mask is trimmed to the eight tools");

		// Where tools drop: never one in hand, on the bench or on the floor, and nothing once all are accounted for.
		ADungeonRoom* Room = new ADungeonRoom();
		Player->SetBenchPieces(0b01011010);
		Player->HaulPieces = 0b00000100;
		Player->FloorPieces = 0;
		int32 Drops = 0, Wrong = 0;
		for (int32 i = 0; i < 4000 && !IsComplete(Player->GetPiecesAccountedFor()); ++i)
		{
			const int32 Before = Player->GetPiecesAccountedFor();
			const int32 Got = Room->MaybeDropBenchPiece(ESource::Mimic, FVector::ZeroVector);
			if (Got == INDEX_NONE) continue;
			++Drops;
			Wrong += Has(Before, Got) || !Has(Player->FloorPieces, Got) ? 1 : 0;
		}
		CHECK(Drops == 3 && Wrong == 0 && IsComplete(Player->GetPiecesAccountedFor()), "the three missing tools drop once each (%d drops, %d wrong)", Drops, Wrong);
		CHECK(Room->MaybeDropBenchPiece(ESource::Mimic, FVector::ZeroVector) == INDEX_NONE, "then nothing");
		Player->CollectBenchPiece(0);
		CHECK(Has(Player->HaulPieces, 0) && !Has(Player->FloorPieces, 0), "picking one up takes it off the floor");
	}
	{
		// The bench in town: its prompt and what pressing E does.
		ADungeonInteractable* Bench = new ADungeonInteractable();
		Bench->Init(EInteractKind::Enchanter, TEXT("The Enchanter's Bench"), 380.f, false);
		CHECK(Bench->ShowsLabel(), "the bench is labelled");
		Player->bInTown = true;
		Player->SetBenchPieces(0b111);
		Player->CloseMenu();
		CHECK(Bench->GetPrompt(Player).S.find("3 of 8") != std::string::npos, "the prompt counts its tools (%s)", Bench->GetPrompt(Player).S.c_str());
		Bench->Interact(Player);
		CHECK(Player->GetMenu() == EDelveMenu::None, "an unfinished bench opens nothing");
		Player->SetBenchPieces(AllPieces);
		Bench->Interact(Player);
		CHECK(Player->GetMenu() == EDelveMenu::Enchanter && Player->GetBenchDonor() == nullptr, "a whole bench opens its screen");
		CHECK(!Player->GetMenuTitle().IsEmpty() && !Player->GetMenuFooter().IsEmpty(), "with a title and key hints");
		Player->CloseMenu();
	}
	{
		// A tool lying in the dungeon is named, and collected by walking over it like a key.
		ADungeonPickup* Tool = new ADungeonPickup();
		Tool->InitPickup(EPickupType::BenchPiece, FItemData(), 4, INDEX_NONE);
		CHECK(Tool->GetDisplayName().S == std::string("The Lodestone"), "named (%s)", Tool->GetDisplayName().S.c_str());
		Player->bInTown = false;
		Player->SetBenchPieces(0);
		Player->HaulPieces = 0;
		CHECK(Player->TryCollect(Tool) && Has(Player->HaulPieces, 4), "collected as haul");
	}
	UGameplayStatics::MockSlots().clear();
	UGameplayStatics::MockNewSave = nullptr;
	UGameplayStatics::MockPlayerPawn = nullptr;
	UWorld::MockGameMode = nullptr;

	// ---- The pavilion in town ----
	{
		ADelveTown* Town = new ADelveTown();
		Town->Build();
		const FVector At = ADelveTown::BenchAt();
		CHECK(Town->BenchParts.Num() > 30 && Town->BenchParts.Num() == Town->BenchPartTags.Num(), "the bench's tools and glow are built (%d parts)", Town->BenchParts.Num());
		auto Shown = [&](int32 Tag) { int32 N = 0; for (int32 i = 0; i < Town->BenchParts.Num(); ++i) N += (Town->BenchPartTags[i] == Tag && !Town->BenchParts[i]->bHiddenInGame) ? 1 : 0; return N; };
		bool bAllHidden = true;
		for (UStaticMeshComponent* M : Town->BenchParts) bAllHidden &= M->bHiddenInGame;
		CHECK(bAllHidden && Town->BenchLight && Town->BenchLight->Intensity == 0.f, "a new town: the bench is bare and dark");
		Town->ShowBenchPieces(0b00100101);
		CHECK(Shown(0) > 0 && Shown(2) > 0 && Shown(5) > 0 && Shown(1) == 0 && Shown(7) == 0 && Shown(-1) == 0, "the tools brought home lie on the bench, no others");
		Town->ShowBenchPieces(AllPieces);
		CHECK(Shown(-1) > 0 && Shown(7) > 0 && Town->BenchLight->Intensity > 0.f, "all eight: it wakes");
		Town->ShowBenchPieces(0);
		CHECK(Shown(-1) == 0 && Shown(0) == 0 && Town->BenchLight->Intensity == 0.f, "and goes dark again with a fresh profile");
		// (The mock spawns no actors, so the station itself can't be counted here: check where it goes.)
		const FVector Use = DelveProps::PlacePoint(DelveEnchanter::UsePoint(), At, ADelveTown::BenchYaw());
		CHECK(FVector::Dist2D(Use, At) < 200.f && FVector2D(Use.X, Use.Y).Size() < FVector2D(At.X, At.Y).Size(), "you work it standing in front of the bench, on the plaza side");
		// Clear of the paths, the buildings and the trees.
		for (const FVector2D& End : ADelveTown::PathTargets())
		{
			const TArray<FVector2D> Way = ADelveTown::PathRoute(End);
			for (int32 k = 1; k < Way.Num(); ++k)
			{
				const double D = SegDist(FVector2D(At.X, At.Y), Way[k - 1], Way[k]);
				CHECK(D > 350.0 + 115.0, "the pavilion stands clear of the path to (%.0f, %.0f) (%.0f cm)", End.X, End.Y, D);
			}
		}
		int32 Crowded = 0;
		for (int32 c = 0; c < Town->Scenery.Num(); ++c)
		{
			const auto& K = Town->SceneryKeys[c];
			for (const FTransform& X : Town->Scenery[c]->Instances)
			{
				const double D = FVector2D(X.T.X - At.X, X.T.Y - At.Y).Size();
				// Anything tall inside the pavilion's ring that isn't the pavilion itself (its parts are at most 3.5 m out).
				if (D < 600.0 && D > 360.0 && X.T.Z + X.S.Z * 50.0 > 60.0) ++Crowded;
			}
		}
		CHECK(Crowded == 0, "%d things stand crowding the pavilion", Crowded);
		int32 Blocking = 0;
		for (const DelveTownsfolk::FBlock& B : Town->Blocks) Blocking += FVector2D::Distance(B.Centre, FVector2D(At.X, At.Y)) < 360.0 ? 1 : 0;
		CHECK(Blocking >= 6, "the townsfolk walk round its columns and bench (%d blocks)", Blocking);
		// Its tools sit on the bench top, inside its edges.
		for (int32 i = 0; i < Town->BenchParts.Num(); ++i)
		{
			if (Town->BenchPartTags[i] < 0) continue;
			const FVector L = Town->BenchPartWhere[i].GetLocation() - At;
			const float Yaw = FMath::DegreesToRadians(-ADelveTown::BenchYaw());
			const float LX = L.X * FMath::Cos(Yaw) - L.Y * FMath::Sin(Yaw), LY = L.X * FMath::Sin(Yaw) + L.Y * FMath::Cos(Yaw);
			CHECK(L.Z > 95.f && L.Z < 140.f && FMath::Abs(LX + 60.f) < 50.f && FMath::Abs(LY) < 115.f, "tool part %d lies on the bench top (%.0f, %.0f, %.0f)", i, LX, LY, L.Z);
		}
	}
}

// --bench: the Enchanter's Bench and the town round it, its tools (tagged 0-7) and its glow (tag -1), and each tool
// on its own, for the previews.
static void DumpBench(const char* Path)
{
	ADelveTown* Town = new ADelveTown();
	Town->Build();
	FILE* F = std::fopen(Path, "w");
	const FVector At = ADelveTown::BenchAt();
	std::fprintf(F, "{\"at\": [%.1f, %.1f], \"yaw\": %.2f, \"use\": [%.1f, %.1f], \"scenery\": [", At.X, At.Y, ADelveTown::BenchYaw(),
		DelveProps::PlacePoint(DelveEnchanter::UsePoint(), At, ADelveTown::BenchYaw()).X, DelveProps::PlacePoint(DelveEnchanter::UsePoint(), At, ADelveTown::BenchYaw()).Y);
	bool bFirst = true;
	auto Shape = [](const TCHAR* Mesh) { return Mesh == Dungeon::CubePath ? 0 : Mesh == Dungeon::CylinderPath ? 1 : Mesh == Dungeon::SpherePath ? 2 : 3; };
	for (int32 c = 0; c < Town->Scenery.Num(); ++c)
	{
		const auto& K = Town->SceneryKeys[c];
		if (K.Color.Equals(FLinearColor(1.f, 0.f, 1.f))) continue;   // the invisible bounds
		for (const FTransform& X : Town->Scenery[c]->Instances)
		{
			if (FVector2D(X.T.X - At.X, X.T.Y - At.Y).Size() > 3000.0) continue;
			std::fprintf(F, "%s[%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d]", bFirst ? "" : ",", Shape(K.Mesh), X.T.X, X.T.Y, X.T.Z, X.R.Pitch, X.R.Yaw, X.R.Roll,
				X.S.X, X.S.Y, X.S.Z, K.Color.R, K.Color.G, K.Color.B, (int)K.Surface);
			bFirst = false;
		}
	}
	std::fprintf(F, "], \"bench\": [");
	for (int32 i = 0; i < Town->BenchParts.Num(); ++i)
	{
		const FTransform& W = Town->BenchPartWhere[i];
		const FVector T = W.GetLocation(), Sc = W.GetScale3D();
		const FRotator R = W.Rotator();
		std::fprintf(F, "%s[%d,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.4f,%.4f,%.4f]", i ? "," : "", (int)Town->BenchPartTags[i], 0, T.X, T.Y, T.Z, R.Pitch, R.Yaw, R.Roll, Sc.X, Sc.Y, Sc.Z);
	}
	std::fprintf(F, "], \"benchlook\": [");
	{
		// The same parts again, as shape, colour and surface (in build order).
		int32 n = 0;
		auto Look = [&](const DelveProps::FProp& P)
		{
			for (const DelveProps::FPart& Part : P.Parts)
			{
				std::fprintf(F, "%s[%d,%.3f,%.3f,%.3f,%d]", n++ ? "," : "", (int)Part.Shape, Part.Color.R, Part.Color.G, Part.Color.B, (int)Part.Surface);
			}
		};
		for (int32 k = 0; k < DelveEnchanter::NumPieces; ++k) Look(DelveEnchanter::PieceProp(k));
		Look(DelveEnchanter::Awakened());
	}
	std::fprintf(F, "], \"pieces\": [");
	for (int32 k = 0; k < DelveEnchanter::NumPieces; ++k)
	{
		std::fprintf(F, "%s{\"name\": \"%s\", \"parts\": [", k ? "," : "", DelveEnchanter::PieceName(k).S.c_str());
		const DelveProps::FProp P = DelveEnchanter::PieceProp(k);
		for (int32 j = 0; j < P.Parts.Num(); ++j)
		{
			const DelveProps::FPart& Part = P.Parts[j];
			std::fprintf(F, "%s[%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.4f,%.4f,%.4f,%.3f,%.3f,%.3f,%d]", j ? "," : "", (int)Part.Shape, Part.Location.X, Part.Location.Y, Part.Location.Z,
				Part.Rotation.Pitch, Part.Rotation.Yaw, Part.Rotation.Roll, Part.Size.X / 100.f, Part.Size.Y / 100.f, Part.Size.Z / 100.f, Part.Color.R, Part.Color.G, Part.Color.B, (int)Part.Surface);
		}
		std::fprintf(F, "]}");
	}
	std::fprintf(F, "]}\n");
	std::fclose(F);
}

// Fallen delvers: how rarely they turn up (and that it's saved), where they lie, what they carried, and searching them.
static void TestFallenDelver()
{
	using namespace DelveRemains;
	// ---- How rarely ----
	for (int32 n = 0; n < FirstFloor - 1; ++n) CHECK(Chance(n) == 0.f, "none on floor %d since the last find", n + 1);
	CHECK(FMath::IsNearlyEqual(Chance(FirstFloor - 1), 1.f / (LastFloor - FirstFloor + 1)), "the %dth floor has its share (%.4f)", FirstFloor, Chance(FirstFloor - 1));
	CHECK(Chance(LastFloor - 1) == 1.f && Chance(LastFloor + 40) == 1.f && Chance(-5) == 0.f, "certain by the %dth floor", LastFloor);
	for (int32 n = FirstFloor - 1; n < LastFloor - 1; ++n) CHECK(Chance(n + 1) > Chance(n), "likelier with every floor (%d)", n);
	{
		// Players descending floor after floor, finding the remains wherever they turn up: the gaps between finds.
		FRandomStream R(5151);
		int32 Counts[LastFloor + 2] = {}, Outside = 0;
		double Sum = 0.0;
		constexpr int32 Finds = 200000;
		for (int32 f = 0; f < Finds; ++f)
		{
			int32 Since = 0;
			while (true)
			{
				const float C = Chance(Since);
				++Since;
				if (C >= 1.f || (C > 0.f && R.FRand() < C)) break;
				if (Since > 1000) break;
			}
			Sum += Since;
			if (Since < FirstFloor || Since > LastFloor) ++Outside; else ++Counts[Since];
		}
		int32 Lo = 1 << 30, Hi = 0;
		for (int32 n = FirstFloor; n <= LastFloor; ++n) { Lo = FMath::Min(Lo, Counts[n]); Hi = FMath::Max(Hi, Counts[n]); }
		const double Mean = Sum / Finds;
		std::printf("        fallen delvers: one every %.1f floors on average (each of floors %d-%d: %d-%d finds of %d)\n", Mean, FirstFloor, LastFloor, Lo, Hi, Finds);
		CHECK(Outside == 0, "%d finds came sooner than %d floors or later than %d", Outside, FirstFloor, LastFloor);
		CHECK(Mean > 73.0 && Mean < 77.0, "about one every 75 floors (%.1f)", Mean);
		CHECK(Lo > 0 && Hi < Lo * 1.15, "every floor from %d to %d as likely as the next (%d-%d)", FirstFloor, LastFloor, Lo, Hi);
	}

	// ---- Where they lie ----
	{
		int32 Floors = 0, Placed = 0, InQuiet = 0, Wrong = 0, Changed = 0, Unwanted = 0;
		for (int32 f = 0; f < 120; ++f)
		{
			BuildFloorLayout(1 + f % 90, 7300 + f * 13);
			TArray<FDungeonNode> Before = GGen->Nodes;
			GGen->bWantRemains = false;
			GGen->ChooseRemains(*new FRandomStream(f));
			for (const FDungeonNode& N : GGen->Nodes) Unwanted += N.bRemains ? 1 : 0;
			GGen->bWantRemains = true;
			FRandomStream Rng(f);
			GGen->ChooseRemains(Rng);
			GGen->bWantRemains = false;
			++Floors;
			int32 Here = 0;
			for (int32 i = 0; i < GGen->Nodes.Num(); ++i)
			{
				const FDungeonNode& N = GGen->Nodes[i];
				Changed += (N.Type != Before[i].Type || N.Secret != Before[i].Secret || N.Keys.Num() != Before[i].Keys.Num() || N.bLocked != Before[i].bLocked) ? 1 : 0;
				if (!N.bRemains) continue;
				++Here;
				Wrong += (i == 0 || N.Type != ERoomType::Normal || N.Depth < 1) ? 1 : 0;
				InQuiet += N.Secret == ESecretKind::None ? 1 : 0;
			}
			Placed += Here == 1 ? 1 : 0;
			Wrong += Here > 1 ? 1 : 0;
		}
		CHECK(Unwanted == 0, "no remains unless asked for (%d)", Unwanted);
		CHECK(Placed == Floors && Wrong == 0, "asked for, every floor has exactly one, in an ordinary combat room past the first (%d of %d, %d wrong)", Placed, Floors, Wrong);
		CHECK(InQuiet > Floors * 0.95f, "in a room with no secret of its own (%d of %d)", InQuiet, Floors);
		CHECK(Changed == 0, "the rest of the floor is laid out exactly as it would be without them (%d rooms differ)", Changed);
	}
	{
		// The rooms themselves: the remains find a stretch of wall, against it and clear of doorways, every time.
		const DelveProps::FProp Body = Bones(), Kit = Gear();
		float MinX = 1e9f, MaxX = -1e9f, MaxY = 0.f, MinZ = 1e9f, MaxZ = 0.f;
		auto Extent = [&](const DelveProps::FProp& P)
		{
			for (const DelveProps::FPart& Part : P.Parts)
			{
				for (int32 c = 0; c < 8; ++c)
				{
					const FVector Corner((c & 1 ? 0.5 : -0.5) * Part.Size.X, (c & 2 ? 0.5 : -0.5) * Part.Size.Y, (c & 4 ? 0.5 : -0.5) * Part.Size.Z);
					const FVector W = Part.Location + DelveProps::RotateBy(Part.Rotation, Corner);
					MinX = FMath::Min(MinX, (float)W.X); MaxX = FMath::Max(MaxX, (float)W.X); MaxY = FMath::Max(MaxY, (float)FMath::Abs(W.Y));
					MinZ = FMath::Min(MinZ, (float)W.Z); MaxZ = FMath::Max(MaxZ, (float)W.Z);
				}
			}
		};
		Extent(Body);
		Extent(Kit);
		std::printf("        remains: %d bones parts, %d kit parts; x %.0f to %.0f, y +-%.0f, z %.0f to %.0f\n", Body.Parts.Num(), Kit.Parts.Num(), MinX, MaxX, MaxY, MinZ, MaxZ);
		CHECK(Body.Parts.Num() > 40 && Kit.Parts.Num() >= 12, "bones and kit are built (%d, %d parts)", Body.Parts.Num(), Kit.Parts.Num());
		CHECK(MinX > -HalfDepth + DelveProps::PlinthDepth - 1.f, "nothing goes into the wall or its plinth behind them (%.1f)", MinX);
		CHECK(MaxX < FrontReach && MaxY < HalfWidth + 5.f, "they keep to their footprint (x up to %.0f, y +-%.0f)", MaxX, MaxY);
		CHECK(MinZ > -3.f && MaxZ < 110.f, "lying on the floor, slumped low (z %.1f to %.1f)", MinZ, MaxZ);
		int32 Rooms = 0, Placed = 0, Bad = 0, Crowded = 0;
		for (int32 f = 0; f < 60; ++f)
		{
			BuildFloorLayout(3 + f, 8800 + f * 31);
			GGen->bWantRemains = true;
			FRandomStream Rng(f);
			GGen->ChooseRemains(Rng);
			GGen->bWantRemains = false;
			for (int32 i = 0; i < GGen->Nodes.Num(); ++i)
			{
				if (!GGen->Nodes[i].bRemains) continue;
				ADungeonRoom* Room = new ADungeonRoom();
				GGen->Nodes[i].Room = Room;
				Room->Setup(GGen, i, 3 + f, f % EnemyCatalog::Themes().Num(), INDEX_NONE);
				++Rooms;
				if (!Room->bRemainsPlaced) continue;
				++Placed;
				const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Room->RemainsFacing.Y, Room->RemainsFacing.X));
				// Every part's centre stands on the room's floor, and their back is to the wall.
				for (const DelveProps::FProp* P : { &Body, &Kit })
				{
					for (const DelveProps::FPart& Part : P->Parts)
					{
						const FVector W = DelveProps::PlacePoint(Part.Location, Room->RemainsSpot, Yaw);
						const bool bOff = !FFloorPlan::PointInPolygon(FVector2D(W.X, W.Y), Room->Outline);
						Bad += bOff ? 1 : 0;
						if (bOff) std::printf("        floor %d: a part of the remains is off the floor at (%.0f, %.0f)\n", 3 + f, W.X, W.Y);
					}
				}
				const FVector Wall = DelveProps::PlacePoint(FVector(-HalfDepth - DelveRoomGeo::HalfWall - 5.f, 0.f, 0.f), Room->RemainsSpot, Yaw);
				const bool bNoWall = FFloorPlan::PointInPolygon(FVector2D(Wall.X, Wall.Y), Room->Outline);
				Bad += bNoWall ? 1 : 0;
				if (bNoWall) std::printf("        floor %d: the remains aren't against a wall (spot %.0f, %.0f, yaw %.0f)\n", 3 + f, Room->RemainsSpot.X, Room->RemainsSpot.Y, Yaw);
				for (const FRoomWallGap& Gap : Room->Gaps)
				{
					const float Near = DelveRoomGeo::PointSegDist(FVector2D(Room->RemainsSpot.X, Room->RemainsSpot.Y), Gap.A, Gap.B);
					Bad += Near < 250.f ? 1 : 0;
					if (Near < 250.f) std::printf("        floor %d: the remains are %.0f cm from a doorway%s\n", 3 + f, Near, Gap.bSecret ? " (a secret one)" : "");
				}
				// Nothing the room is dressed with stands in their footprint (only flat things on the floor, like wear and rugs).
				const float C = FMath::Cos(FMath::DegreesToRadians(Yaw)), S = FMath::Sin(FMath::DegreesToRadians(Yaw));
				for (int32 c = 0; c < Room->Slabs.Num(); ++c)
				{
					for (const FTransform& X : Room->Slabs[c]->Instances)
					{
						const double DX = X.T.X - Room->RemainsSpot.X, DY = X.T.Y - Room->RemainsSpot.Y;
						const double LX = DX * C + DY * S, LY = -DX * S + DY * C;
						if (LX > -HalfDepth + DelveProps::PlinthDepth && LX < FrontReach + 5.0 && FMath::Abs(LY) < HalfWidth + 10.0 && X.T.Z > 3.0 && X.T.Z < 160.0)
						{
							if (Crowded++ < 12) std::printf("        crowded: setpiece %d surf %d room %d slab %d mesh %d at local (%.0f, %.0f, %.0f) size (%.2f %.2f %.2f)\n", (int)Room->SetPiece, (int)Room->SlabKeys[c].Surface, f, c, (int)(Room->SlabKeys[c].Mesh == Dungeon::CubePath ? 0 : Room->SlabKeys[c].Mesh == Dungeon::CylinderPath ? 1 : Room->SlabKeys[c].Mesh == Dungeon::SpherePath ? 2 : 3), LX, LY, X.T.Z, X.S.X, X.S.Y, X.S.Z);
						}
					}
				}
			}
		}
		CHECK(Rooms == 60 && Placed >= 58, "the remains find a place in their room (%d of %d)", Placed, Rooms);
		CHECK(Bad == 0, "%d problems: parts off the floor, not against a wall, or by a doorway", Bad);
		CHECK(Crowded == 0, "%d pieces of the rooms' dressing stand where the remains lie", Crowded);
	}

	// ---- What they carried ----
	{
		CHECK(KitLevel(10, 4) == Dungeon::FloorItemLevel(10) + LevelAboveFloor && KitLevel(10, 30) == Dungeon::FloorItemLevel(30) + LevelAboveFloor, "at the deeper of this floor and your deepest");
		CHECK(LevelAboveFloor > Dungeon::UpgradeCapAboveFloor, "better than any boss or chest upgrade can be for the floor");
		TArray<FItemData> Worn;
		Worn.SetNum(Dungeon::NumGearSlots);
		Worn[(int32)EGearSlot::MainHand] = Dungeon::MakeItem(EItemType::Halberd, 40, 0.f);   // two-handed
		Worn[(int32)EGearSlot::Head] = Dungeon::MakeItem(EItemType::Helmet, 44, 0.f);
		Worn[(int32)EGearSlot::Body] = Dungeon::MakeItem(EItemType::PlateArmour, 30, 0.f);
		Worn[(int32)EGearSlot::Legs] = Dungeon::MakeItem(EItemType::PlateLegs, 41, 0.f);
		Worn[(int32)EGearSlot::Feet] = Dungeon::MakeItem(EItemType::Boots, 42, 0.f);
		Worn[(int32)EGearSlot::Hands] = Dungeon::MakeItem(EItemType::Gloves, 43, 0.f);
		Worn[(int32)EGearSlot::Ring1] = Dungeon::MakeItem(EItemType::Ring, 39, 0.f);
		Worn[(int32)EGearSlot::Ring2] = Dungeon::MakeItem(EItemType::Ring, 44, 0.f);
		Worn[(int32)EGearSlot::Neck] = Dungeon::MakeItem(EItemType::Necklace, 44, 0.f);
		Worn[(int32)EGearSlot::Wrist] = Dungeon::MakeItem(EItemType::Bracelet, 44, 0.f);
		Worn[(int32)EGearSlot::Back] = Dungeon::MakeItem(EItemType::Backpack, 44, 0.f);
		const int32 Level = 45;
		const TArray<EGearSlot> Slots = ChooseSlots(Worn, Level);
		CHECK(Slots.Num() == KitPieces, "%d pieces", Slots.Num());
		CHECK(!Slots.Contains(EGearSlot::OffHand), "no off hand behind a two-handed weapon");
		CHECK(Slots.Contains(EGearSlot::Body) && Slots.Contains(EGearSlot::Ring1) && Slots.Contains(EGearSlot::MainHand), "the slots furthest behind first");
		Worn[(int32)EGearSlot::MainHand] = Dungeon::MakeItem(EItemType::Longsword, 40, 0.f);
		CHECK(ChooseSlots(Worn, Level)[0] == EGearSlot::OffHand, "an empty slot comes first");
		int32 Bad = 0, Enchanted = 0, Pieces = 0, KitLines = 0, KitRings = 0, PlainLines = 0;
		for (int32 t = 0; t < 400; ++t)
		{
			const TArray<FItemData> Kit = RollKit(Worn, 20, 25);
			std::set<int32> Seen;
			for (int32 k = 0; k < Kit.Num(); ++k)
			{
				const FItemData& Item = Kit[k];
				++Pieces;
				Bad += Item.Level != KitLevel(20, 25) ? 1 : 0;
				Bad += Item.IsEmpty() ? 1 : 0;
				if (Dungeon::IsJewellery(Item.Type)) { KitLines += Item.Properties.Num(); ++KitRings; PlainLines += Dungeon::MakeItem(Item.Type, Item.Level, 0.f).Properties.Num(); }
				else Enchanted += Item.Enchant != EEnchant::None ? 1 : 0, Bad += Item.Enchant == EEnchant::None ? 1 : 0;
			}
			const TArray<EGearSlot> S = ChooseSlots(Worn, KitLevel(20, 25));
			for (int32 k = 0; k < S.Num(); ++k)
			{
				Bad += Seen.count((int32)S[k]) ? 1 : 0;
				Seen.insert((int32)S[k]);
				const FItemData& Had = Worn[(int32)S[k]];
				if (!Had.IsEmpty()) Bad += Dungeon::FitsSlot(Had.Type, S[k]) ? 0 : 1;
			}
		}
		CHECK(Pieces == 400 * KitPieces && Bad == 0, "every piece at the kit's level, in its own slot, weapons and armour enchanted (%d problems)", Bad);
		CHECK(KitRings > 50 && KitLines > PlainLines * 1.1, "their jewellery carries more than most (%d lines vs %d on %d pieces)", KitLines, PlainLines, KitRings);
		// The same kind of item you wear in the slot.
		TArray<FItemData> Kit2 = { };
		for (const EGearSlot S : ChooseSlots(Worn, 99))
		{
			const FItemData Piece = KitPiece(Worn, S, 99);
			if (!Worn[(int32)S].IsEmpty()) CHECK(Piece.Type == Worn[(int32)S].Type, "a %s for your %s", Dungeon::ItemName(Piece).S.c_str(), Dungeon::ItemName(Worn[(int32)S]).S.c_str());
			else CHECK(Dungeon::FitsSlot(Piece.Type, S), "something for the empty slot");
		}
		int32 Lo = 1 << 30, Hi = 0;
		for (int32 i = 0; i < 2000; ++i) { const int32 G = PurseGold(1.f); Lo = FMath::Min(Lo, G); Hi = FMath::Max(Hi, G); }
		CHECK(Lo >= 220 && Hi <= 360 && Lo > 3 * 70, "a heavy purse: more than three ornate chests' best (%d-%d)", Lo, Hi);
		CHECK(PurseGold(4.f) > PurseGold(1.f) * 2, "deeper, heavier");
		CHECK(Draughts == 2, "and two draughts");
		std::set<std::string> Names;
		for (int32 i = 0; i < NumNames; ++i) Names.insert(DelverName(i).S);
		CHECK((int32)Names.size() == NumNames && DelverName(-1) == DelverName(NumNames - 1), "every delver has their own name");
	}

	// ---- Saved, counted, found ----
	ADungeonGameMode* GM = new ADungeonGameMode();
	ADungeonCharacter* Player = new ADungeonCharacter();
	UGameplayStatics::MockPlayerPawn = Player;
	UWorld::MockGameMode = GM;
	UGameplayStatics::MockNewSave = [] { return static_cast<USaveGame*>(new UDelveSaveGame()); };
	UGameplayStatics::MockSlots().clear();
	Player->GiveStarterKit();
	{
		GM->Generator = new ADungeonGenerator();
		GM->bInTown = false;
		GM->Floor = 7;
		GM->BuildFloor();
		CHECK(GM->GetFloorsSinceRemains() == 1 && !GM->Generator->HasRemains(), "the first floor: counted, and no remains");
		GM->DebugSetFloorsSinceRemains(LastFloor - 1);
		++GM->Floor;
		GM->BuildFloor();
		CHECK(GM->Generator->HasRemains() && GM->GetFloorsSinceRemains() == LastFloor, "the %dth floor surely has them", LastFloor);
		++GM->Floor;
		GM->BuildFloor();
		CHECK(GM->Generator->HasRemains(), "left unfound, they keep turning up");
		GM->DebugSetFloorsSinceRemains(10);
		++GM->Floor;
		GM->BuildFloor();
		CHECK(!GM->Generator->HasRemains(), "not soon after a find");
		// Saved and loaded with the profile (an older profile starts counting from nothing).
		GM->DebugSetFloorsSinceRemains(63);
		GM->bInTown = true;
		Player->bInTown = true;
		GM->SaveProfile();
		GM->DebugSetFloorsSinceRemains(0);
		CHECK(GM->LoadProfile(Player) && GM->GetFloorsSinceRemains() == 63, "the count is saved (%d)", GM->GetFloorsSinceRemains());
		UDelveSaveGame* Old = new UDelveSaveGame();
		Old->SaveVersion = 2;
		Old->FloorsSinceRemains = 77;
		CHECK(UDelveSaveGame::CurrentVersion == 3 && Old->UpgradeToCurrent() && Old->SaveVersion == 3 && Old->FloorsSinceRemains == 0, "a version 2 save upgrades, counting from nothing");
	}
	{
		// Searching: not while the room fights, then once; the kit vanishes from the bones and the count starts again.
		ADungeonRoom* Room = new ADungeonRoom();
		Room->Floor = 12;
		Room->bActivated = true;
		Room->bCleared = false;
		ADungeonInteractable* Remains = new ADungeonInteractable();
		Remains->Configure(Room, 0, false, false, FLinearColor::White);
		Remains->Init(EInteractKind::FallenDelver, TEXT("Fallen Delver"), 220.f, true);
		CHECK(Remains->ShowsLabel() && Remains->Parts.Num() == Bones().Parts.Num() + Gear().Parts.Num() && Remains->GearFrom == Bones().Parts.Num(), "built from the bones and the kit, and labelled");
		GM->DebugSetFloorsSinceRemains(80);
		Player->bInTown = false;
		CHECK(Remains->GetPrompt(Player).S.find("Clear") != std::string::npos, "sealed while the room fights (%s)", Remains->GetPrompt(Player).S.c_str());
		Remains->Interact(Player);
		CHECK(!Remains->IsUsed() && GM->GetFloorsSinceRemains() == 80, "pressing E does nothing yet");
		Room->bCleared = true;
		CHECK(Remains->GetPrompt(Player).S.find("Search") != std::string::npos, "then it can be searched (%s)", Remains->GetPrompt(Player).S.c_str());
		Remains->Interact(Player);
		CHECK(Remains->IsUsed() && GM->GetFloorsSinceRemains() == 0, "searched: the count starts again");
		int32 Hidden = 0, Shown = 0;
		for (int32 i = 0; i < Remains->Parts.Num(); ++i) (i >= Remains->GearFrom ? Hidden : Shown) += (Remains->Parts[i]->bHiddenInGame == (i >= Remains->GearFrom)) ? 1 : 0;
		CHECK(Hidden == Gear().Parts.Num() && Shown == Bones().Parts.Num(), "their kit is gone, their bones stay");
		CHECK(Remains->GetPrompt(Player).IsEmpty(), "nothing more to do");
		GM->DebugSetFloorsSinceRemains(5);
		Remains->Interact(Player);
		CHECK(GM->GetFloorsSinceRemains() == 5, "searching twice finds nothing more");
	}
	UGameplayStatics::MockSlots().clear();
	UGameplayStatics::MockNewSave = nullptr;
	UGameplayStatics::MockPlayerPawn = nullptr;
	UWorld::MockGameMode = nullptr;
}

// --fallen: rooms with a fallen delver in them (PATH as for --room3d), and where each lies with its bones and kit
// (PATH.remains.json), for the previews.
static void DumpFallen(const char* Path)
{
	FILE* F = std::fopen(Path, "w");
	FILE* R = std::fopen((std::string(Path) + ".remains.json").c_str(), "w");
	std::fprintf(F, "{\"rooms\": [\n");
	std::fprintf(R, "{\"spots\": [");
	bool bFirstRoom = true;
	const int32 Themes[4] = { 0, 2, 5, 8 };
	for (int32 t = 0; t < 4; ++t)
	{
		const int32 ThemeIndex = FMath::Min(Themes[t], EnemyCatalog::Themes().Num() - 1);
		for (int32 Seed = 0; Seed < 40; ++Seed)
		{
			BuildFloorLayout(60, 6100 + ThemeIndex * 101 + Seed);
			GGen->bWantRemains = true;
			FRandomStream Rng(Seed);
			GGen->ChooseRemains(Rng);
			GGen->bWantRemains = false;
			bool bDone = false;
			for (int32 i = 0; i < GGen->Nodes.Num(); ++i)
			{
				if (!GGen->Nodes[i].bRemains) continue;
				ADungeonRoom* Room = new ADungeonRoom();
				GGen->Nodes[i].Room = Room;
				Room->Setup(GGen, i, 60, ThemeIndex, INDEX_NONE);
				if (!Room->bRemainsPlaced || FFloorPlan::Analyse(GGen->Nodes[i].Outline, TArray<bool>()).Area > 2.4e6) continue;
				WriteRoom3D(F, Room, ThemeIndex, bFirstRoom, "");
				std::fprintf(R, "%s[%.1f, %.1f, %.2f]", bFirstRoom ? "" : ", ", Room->RemainsSpot.X, Room->RemainsSpot.Y,
					FMath::RadiansToDegrees(FMath::Atan2(Room->RemainsFacing.Y, Room->RemainsFacing.X)));
				bFirstRoom = false;
				bDone = true;
			}
			if (bDone) break;
		}
	}
	std::fprintf(F, "\n]}\n");
	auto Parts = [&](const char* Key, const DelveProps::FProp& P)
	{
		std::fprintf(R, "], \"%s\": [", Key);
		for (int32 j = 0; j < P.Parts.Num(); ++j)
		{
			const DelveProps::FPart& Part = P.Parts[j];
			std::fprintf(R, "%s[%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.4f,%.4f,%.4f,%.3f,%.3f,%.3f,%d]", j ? "," : "", (int)Part.Shape, Part.Location.X, Part.Location.Y, Part.Location.Z,
				Part.Rotation.Pitch, Part.Rotation.Yaw, Part.Rotation.Roll, Part.Size.X / 100.f, Part.Size.Y / 100.f, Part.Size.Z / 100.f, Part.Color.R, Part.Color.G, Part.Color.B, (int)Part.Surface);
		}
	};
	Parts("bones", DelveRemains::Bones());
	Parts("gear", DelveRemains::Gear());
	std::fprintf(R, "]}\n");
	std::fclose(F);
	std::fclose(R);
}

int main(int argc, char** argv)
{
	if (argc > 2 && std::string(argv[1]) == "--bosses")
	{
		DumpBosses(argv[2]);
		return 0;
	}
	if (argc > 2 && std::string(argv[1]) == "--folk")
	{
		DumpFolk(argv[2]);
		return 0;
	}
	if (argc > 2 && std::string(argv[1]) == "--townsounds")
	{
		DumpTownSounds(argv[2]);
		return 0;
	}
	if (argc > 2 && std::string(argv[1]) == "--themes")
	{
		DumpThemes(argv[2]);
		return 0;
	}
	if (argc > 2 && std::string(argv[1]) == "--music")
	{
		DumpMusic(argv[2]);
		return 0;
	}
	if (argc > 2 && std::string(argv[1]) == "--icons")
	{
		DumpIcons(argv[2]);
		return 0;
	}
	if (argc > 2 && std::string(argv[1]) == "--keys")
	{
		DumpKeys(argv[2]);
		return 0;
	}
	if (argc > 2 && std::string(argv[1]) == "--surfaces")
	{
		DumpSurfaces(argv[2]);
		return 0;
	}
	if (argc > 2 && std::string(argv[1]) == "--pieces")
	{
		DumpPieces(argv[2]);
		return 0;
	}
	if (argc > 2 && std::string(argv[1]) == "--stairs")
	{
		DumpStairs(argv[2]);
		return 0;
	}
	if (argc > 2 && std::string(argv[1]) == "--fallen")
	{
		DumpFallen(argv[2]);
		return 0;
	}
	if (argc > 2 && std::string(argv[1]) == "--bench")
	{
		DumpBench(argv[2]);
		return 0;
	}
	if (argc > 2 && std::string(argv[1]) == "--town")
	{
		DumpTown(argv[2]);
		return 0;
	}
	if (argc > 2 && std::string(argv[1]) == "--setpieces")
	{
		DumpSetPieces(argv[2]);
		return 0;
	}
	if (argc > 2 && std::string(argv[1]) == "--room3d")
	{
		if (argc > 3) DoorOpenness = std::atof(argv[3]);
		DumpRooms3D(argv[2]);
		return 0;
	}
	if (argc > 2 && std::string(argv[1]) == "--levels3d")
	{
		DumpLevels3D(argv[2], argc > 3 ? std::atoi(argv[3]) : 2);
		return 0;
	}
	if (argc > 2 && std::string(argv[1]) == "--rooms")
	{
		DumpRooms(argv[2], 8, 1337);
		return 0;
	}
	if (argc > 3 && std::string(argv[1]) == "--routes")
	{
		return Routes(argv[2], argv[3]);
	}
	if (argc > 2 && std::string(argv[1]) == "--dump")
	{
		Dump(argv[2]);
		return 0;
	}
	std::printf("Delve logic tests\n");
	Run("Floor generation (1,500 floors)", TestGenerator);
	Run("Items, prices and stats", TestItems);
	Run("Armour and scaling maths", TestCombatMaths);
	Run("Upgrade cap and echo drops", TestUpgradesAndEchoes);
	Run("Monster and boss catalogue", TestCatalogue);
	Run("Settings save and load", TestSettings);
	Run("Save backups", TestSaveBackups);
	Run("Save versions", TestSaveVersions);
	Run("Expedition stats", TestRunStats);
	Run("Pathfinding (2,000 random rooms)", TestNavigation);
	Run("Rooms building from their shapes", TestRoomBuilding);
	Run("Room pieces", TestRoomDressing);
	Run("Multi-level rooms", TestLevels);
	Run("Doors and room colours", TestDoorsAndRoomColours);
	Run("Ceilings", TestCeilings);
	Run("The town", TestTown);
	Run("Townsfolk", TestTownsfolk);
	Run("Day and night", TestDayNight);
	Run("Water", TestWater);
	Run("Signs and small life", TestTownLife);
	Run("Where fights start", TestEncounters);
	Run("Room echo", TestAcoustics);
	Run("Keys", TestKeys);
	Run("Telegraphs", TestTelegraphs);
	Run("Atmosphere", TestAtmosphere);
	Run("Town sounds", TestTownSounds);
	Run("Torches", TestTorches);
	Run("Wear", TestWear);
	Run("Moves", TestMoves);
	Run("Elements", TestElements);
	Run("Model data", TestModelData);
	Run("Native monsters", TestNatives);
	Run("Deep native monsters", TestDeepNatives);
	Run("Deep themes", TestDeepThemes);
	Run("Trade", TestTrade);
	Run("Icons", TestIcons);
	Run("Weapon sounds", TestWeaponSounds);
	Run("Reactive music", TestReactiveMusic);
	Run("Theme music", TestThemeScores);
	Run("Surfaces", TestSurfaces);
	Run("Save round trip", TestSaveRoundTrip);
	Run("Death during a fade", TestDeathDuringFade);
	Run("Choose your stairs", TestStairsChoice);
	Run("Lock-on", TestLockOn);
	Run("Loot fixes", TestLootFixes);
	Run("Controls reminder", TestControlsLine);
	Run("The Enchanter's Bench", TestEnchanter);
	Run("Fallen delvers", TestFallenDelver);
	Run("Floor bot", TestFloorBot);   // last: it runs the live world and moves the shared random stream a lot
	std::printf("\n%d checks, %d failed\n", GChecks, GFailures);
	return GFailures == 0 ? 0 : 1;
}
