#pragma once

#include "CoreMinimal.h"

/**
 * The townsfolk's day. While you're away from their stations they leave them: to browse the market
 * stalls, sit on the plaza's benches, draw water at the well, or stand looking out to sea from the dock.
 * As you come near their post they walk back to it and turn to greet you.
 *
 * Plain logic with no engine objects, so it can be tested on its own; ADelveTown feeds it the town's
 * solid footprints and its places to go, steps it each frame and poses the models from it.
 */
namespace DelveTownsfolk
{
	enum class EActivity : uint8 { AtPost, Walking, Browsing, Sitting, AtWell, LookingAbout, Fishing, Gardening, Playing };

	/** Something solid on the ground to walk round: a footprint, centre and half-size, turned to Yaw (degrees). */
	struct FBlock
	{
		FVector2D Centre = FVector2D(0.0, 0.0);
		FVector2D Half = FVector2D(0.0, 0.0);
		float Yaw = 0.f;
	};

	/** A place to go and what to do there. */
	struct FSpot
	{
		/** Where to stand (or sit), and which way to face. */
		FVector2D Stand = FVector2D(0.0, 0.0);
		float Yaw = 0.f;
		EActivity Activity = EActivity::LookingAbout;
		/** The last clear point on the way (a seat is inside its bench's footprint, so the last step is taken straight). */
		FVector2D Approach = FVector2D(0.0, 0.0);
	};

	struct FPerson
	{
		FVector2D Post = FVector2D(0.0, 0.0);
		float PostYaw = 0.f;
		FVector2D Location = FVector2D(0.0, 0.0);
		float Yaw = 0.f;
		EActivity Doing = EActivity::AtPost;
		/** What they'll do when they get where they're going. */
		EActivity Next = EActivity::AtPost;
		/** The spot they're at or heading for (INDEX_NONE: their post). */
		int32 Spot = INDEX_NONE;
		TArray<FVector2D> Route;
		int32 Leg = 0;
		/** Until they move on (seconds). */
		float Timer = 0.f;
		float WalkPhase = 0.f;
		/** 0 standing, 1 seated. */
		float SitBlend = 0.f;
		/** Walking speed just now (cm/s). */
		float Speed = 0.f;
		/** Heading back because you came near. */
		bool bCalled = false;
		/** Turned to the player (at their post, with you close). */
		bool bGreeting = false;
		float GreetYaw = 0.f;

		/** What they do at their post: keep a station (AtPost), fish, or tend a garden. */
		EActivity PostActivity = EActivity::AtPost;
		/** Villagers keep no station: they aren't called back and don't turn to greet you. */
		bool bVillager = false;
		/** Never leaves their post (the gardener's patch is fenced in). */
		bool bHomebody = false;
		/** Children are smaller. */
		float Scale = 1.f;
		/** Children chasing round something: the centre, how far out, where they are round it and which way they're going. */
		FVector2D OrbitCentre = FVector2D(0.0, 0.0);
		float OrbitRadius = 0.f;
		float Angle = 0.f;
		float Dir = 1.f;
		/** Indoors (at night): not drawn, not moving. */
		bool bIndoors = false;

		bool IsAtPost() const { return Doing == PostActivity; }
	};

	/** How a person looks at a moment: where, which way, and the swing of each limb (degrees). */
	struct FPose
	{
		FVector Location = FVector::ZeroVector;   // the feet
		float Yaw = 0.f;
		float LegL = 0.f, LegR = 0.f, ArmL = 18.f, ArmR = 18.f;
		float HeadYaw = 0.f, HeadPitch = 0.f, BodyPitch = 0.f;
		/** Standing still (solid to walk into); walkers let you pass. */
		bool bSolid = true;
	};

	class FPlanner
	{
	public:
		static constexpr float BodyRadius = 32.f;
		/** Clearance a walker keeps from anything solid. */
		static constexpr float Keep = 42.f;
		static constexpr float StrollSpeed = 115.f;
		static constexpr float HurrySpeed = 185.f;
		/** You coming this close to their post calls someone back to it. */
		static constexpr float CallRadius = 1400.f;
		static constexpr float RunSpeed = 260.f;

		/**
		 * Blocks: everything solid. Spots: places to go. Nodes: extra waypoints along the ways between
		 * them (the plaza's rings, the paths); the posts and spots join the network themselves.
		 */
		void Init(const TArray<FBlock>& InBlocks, const TArray<FSpot>& InSpots, const TArray<FVector2D>& Posts, const TArray<FVector2D>& Waypoints);

		/** A clear way from A to B (both included), or empty if there is none. */
		TArray<FVector2D> Route(const FVector2D& A, const FVector2D& B) const;
		/** How close a point, or the line A-B, comes to anything solid (negative: inside it). */
		float Clearance(const FVector2D& P) const;
		float Clearance(const FVector2D& A, const FVector2D& B) const;

		const TArray<FSpot>& GetSpots() const { return Spots; }
		int32 NumNodes() const { return Nodes.Num(); }
		const TArray<FVector2D>& GetNodes() const { return Nodes; }
		const TArray<TArray<int32>>& GetLinks() const { return Links; }
		const TArray<FBlock>& GetBlocks() const { return Blocks; }

		/** Moves everyone on by Dt seconds. Player: where you are (null: not in town). Keepers only set out
		 *  on outings when bKeepersWander (not at night). */
		void Step(TArray<FPerson>& People, float Dt, const FVector2D* Player, FRandomStream& Rng, bool bKeepersWander = true) const;

	private:
		void StartWalk(FPerson& P, const TArray<FVector2D>& Way, EActivity Then, int32 SpotIndex) const;
		/** A way from where someone is to Dest: off a seat or away from a stall by its approach first. */
		TArray<FVector2D> RouteFrom(const FPerson& P, const FVector2D& Dest) const;
		bool PickOuting(FPerson& P, const TArray<FPerson>& People, FRandomStream& Rng) const;

		TArray<FBlock> Blocks;
		TArray<FSpot> Spots;
		TArray<FVector2D> Nodes;
		TArray<TArray<int32>> Links;
	};

	/** The pose for a person at a moment (Time: seconds, for idle movement). */
	FPose PoseOf(const FPerson& P, float Time);
}
