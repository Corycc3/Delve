#include "DelveTownsfolk.h"

namespace DelveTownsfolk
{
	namespace Geometry
	{
		/** Signed distance from a point to a turned rectangle (negative inside). */
		float ToBlock(const FBlock& B, const FVector2D& P)
		{
			const float C = FMath::Cos(FMath::DegreesToRadians(B.Yaw)), S = FMath::Sin(FMath::DegreesToRadians(B.Yaw));
			const FVector2D D = P - B.Centre;
			const double LX = FMath::Abs(D.X * C + D.Y * S) - B.Half.X;
			const double LY = FMath::Abs(-D.X * S + D.Y * C) - B.Half.Y;
			const double OX = FMath::Max(LX, 0.0), OY = FMath::Max(LY, 0.0);
			return static_cast<float>(FMath::Sqrt(OX * OX + OY * OY) + FMath::Min(FMath::Max(LX, LY), 0.0));
		}

		float PointToSegment(const FVector2D& P, const FVector2D& A, const FVector2D& B)
		{
			const FVector2D AB = B - A;
			const double L2 = AB.X * AB.X + AB.Y * AB.Y;
			const double T = L2 > 0.0 ? FMath::Clamp(((P.X - A.X) * AB.X + (P.Y - A.Y) * AB.Y) / L2, 0.0, 1.0) : 0.0;
			return static_cast<float>(FVector2D::Distance(P, A + AB * T));
		}

		/** The clearance of the line A-B from the given blocks, skipping a stretch at either end. */
		float AlongLine(const TArray<FBlock>& Blocks, const FVector2D& A, const FVector2D& B, float SkipStart, float SkipEnd)
		{
			const float Length = static_cast<float>(FVector2D::Distance(A, B));
			// Only the blocks near enough the line to matter are sampled.
			TArray<int32, TInlineAllocator<16>> Near;
			for (int32 i = 0; i < Blocks.Num(); ++i)
			{
				const float Reach = static_cast<float>(Blocks[i].Half.Size());
				if (PointToSegment(Blocks[i].Centre, A, B) < Reach + 200.f) Near.Add(i);
			}
			float Best = 1e9f;
			const int32 Steps = FMath::Max(1, FMath::CeilToInt(Length / 8.f));
			for (int32 k = 0; k <= Steps; ++k)
			{
				const float D = Length * k / Steps;
				if (D < SkipStart || D > Length - SkipEnd) continue;
				const FVector2D P = A + (B - A) * (static_cast<double>(k) / Steps);
				for (const int32 i : Near) Best = FMath::Min(Best, ToBlock(Blocks[i], P));
			}
			return Best;
		}

		float TurnTowards(float From, float To, float MaxStep)
		{
			const float Delta = FMath::Clamp(static_cast<float>(FRotator::NormalizeAxis(To - From)), -MaxStep, MaxStep);
			return static_cast<float>(FRotator::NormalizeAxis(From + Delta));
		}

		float YawOf(const FVector2D& V)
		{
			return FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X));
		}
	}

	void FPlanner::Init(const TArray<FBlock>& InBlocks, const TArray<FSpot>& InSpots, const TArray<FVector2D>& Posts, const TArray<FVector2D>& Waypoints)
	{
		Blocks = InBlocks;
		Spots = InSpots;
		Nodes.Reset();
		// Waypoints that stand in something solid are no use.
		for (const FVector2D& W : Waypoints)
		{
			if (Clearance(W) >= Keep) Nodes.Add(W);
		}
		const int32 FirstEnd = Nodes.Num();   // from here on, spots and posts
		for (const FSpot& S : Spots) Nodes.Add(S.Approach);
		for (const FVector2D& P : Posts) Nodes.Add(P);
		Links.Reset();
		Links.SetNum(Nodes.Num());
		for (int32 a = 0; a < Nodes.Num(); ++a)
		{
			for (int32 b = a + 1; b < Nodes.Num(); ++b)
			{
				if (FVector2D::Distance(Nodes[a], Nodes[b]) > 1100.0) continue;
				// Posts and spots may stand close to a counter or a stall: their first steps are let off.
				// Waypoints are in the clear, so the whole of a line between them must be.
				const float SkipA = a >= FirstEnd ? 50.f : 0.f, SkipB = b >= FirstEnd ? 50.f : 0.f;
				if (Geometry::AlongLine(Blocks, Nodes[a], Nodes[b], SkipA, SkipB) >= Keep)
				{
					Links[a].Add(b);
					Links[b].Add(a);
				}
			}
		}
	}

	float FPlanner::Clearance(const FVector2D& P) const
	{
		float Best = 1e9f;
		for (const FBlock& B : Blocks) Best = FMath::Min(Best, Geometry::ToBlock(B, P));
		return Best;
	}

	float FPlanner::Clearance(const FVector2D& A, const FVector2D& B) const
	{
		return Geometry::AlongLine(Blocks, A, B, 0.f, 0.f);
	}

	TArray<FVector2D> FPlanner::Route(const FVector2D& A, const FVector2D& B) const
	{
		constexpr float Skip = 50.f;
		if (Geometry::AlongLine(Blocks, A, B, Skip, Skip) >= Keep)
		{
			return { A, B };
		}
		// Dijkstra over the network, with A and B joined to every node they can see.
		const int32 N = Nodes.Num();
		const int32 Start = N, Goal = N + 1;
		TArray<float> Cost;
		Cost.Init(1e18f, N + 2);
		TArray<int32> From;
		From.Init(INDEX_NONE, N + 2);
		TArray<bool> Done;
		Done.Init(false, N + 2);
		auto Pos = [&](int32 i) { return i == Start ? A : i == Goal ? B : Nodes[i]; };
		TArray<bool> SeesGoal;
		SeesGoal.Init(false, N);
		for (int32 i = 0; i < N; ++i)
		{
			SeesGoal[i] = FVector2D::Distance(Nodes[i], B) < 1100.0 && Geometry::AlongLine(Blocks, Nodes[i], B, 0.f, Skip) >= Keep;
		}
		Cost[Start] = 0.f;
		for (;;)
		{
			int32 Cur = INDEX_NONE;
			for (int32 i = 0; i < N + 2; ++i)
			{
				if (!Done[i] && Cost[i] < 1e17f && (Cur == INDEX_NONE || Cost[i] < Cost[Cur])) Cur = i;
			}
			if (Cur == INDEX_NONE || Cur == Goal) break;
			Done[Cur] = true;
			auto Relax = [&](int32 Next)
			{
				const float C = Cost[Cur] + static_cast<float>(FVector2D::Distance(Pos(Cur), Pos(Next)));
				if (C < Cost[Next]) { Cost[Next] = C; From[Next] = Cur; }
			};
			if (Cur == Start)
			{
				for (int32 i = 0; i < N; ++i)
				{
					if (FVector2D::Distance(A, Nodes[i]) < 1100.0 && Geometry::AlongLine(Blocks, A, Nodes[i], Skip, 0.f) >= Keep) Relax(i);
				}
				continue;
			}
			for (const int32 Next : Links[Cur]) if (!Done[Next]) Relax(Next);
			if (SeesGoal[Cur]) Relax(Goal);
		}
		if (From[Goal] == INDEX_NONE)
		{
			return TArray<FVector2D>();
		}
		TArray<FVector2D> Way;
		for (int32 i = Goal; i != INDEX_NONE; i = From[i]) Way.Insert(Pos(i), 0);
		return Way;
	}

	void FPlanner::StartWalk(FPerson& P, const TArray<FVector2D>& Way, EActivity Then, int32 SpotIndex) const
	{
		P.Route = Way;
		P.Leg = 1;
		P.Doing = EActivity::Walking;
		P.Next = Then;
		P.Spot = SpotIndex;
	}

	TArray<FVector2D> FPlanner::RouteFrom(const FPerson& P, const FVector2D& Dest) const
	{
		const bool bAtSpot = P.Doing != EActivity::Walking && !P.IsAtPost() && P.Spot >= 0 && P.Spot < Spots.Num();
		const FVector2D Origin = bAtSpot ? Spots[P.Spot].Approach : P.Location;
		TArray<FVector2D> Way = Route(Origin, Dest);
		if (Way.Num() && FVector2D::Distance(Origin, P.Location) > 1.0) Way.Insert(P.Location, 0);
		return Way;
	}

	bool FPlanner::PickOuting(FPerson& P, const TArray<FPerson>& People, FRandomStream& Rng) const
	{
		TArray<int32> Free;
		for (int32 s = 0; s < Spots.Num(); ++s)
		{
			bool bTaken = s == P.Spot;
			for (const FPerson& O : People) bTaken |= (&O != &P && O.Spot == s);
			if (!bTaken) Free.Add(s);
		}
		while (Free.Num())
		{
			const int32 Pick = Rng.RandRange(0, Free.Num() - 1);
			const int32 s = Free[Pick];
			Free.RemoveAtSwap(Pick);
			TArray<FVector2D> Way = RouteFrom(P, Spots[s].Approach);
			if (Way.Num() == 0) continue;
			if (FVector2D::Distance(Spots[s].Approach, Spots[s].Stand) > 1.0) Way.Add(Spots[s].Stand);
			StartWalk(P, Way, Spots[s].Activity, s);
			return true;
		}
		return false;
	}

	void FPlanner::Step(TArray<FPerson>& People, float Dt, const FVector2D* Player, FRandomStream& Rng, bool bKeepersWander) const
	{
		for (FPerson& P : People)
		{
			if (P.bIndoors)
			{
				P.Speed = 0.f;
				continue;
			}
			if (P.Doing == EActivity::Playing)
			{
				// Round and round, now and then stopping for breath or turning to be chased the other way.
				P.Timer -= Dt;
				if (P.Timer <= 0.f)
				{
					if (P.Speed > 0.f && Rng.FRand() < 0.4f) { P.Speed = 0.f; P.Timer = Rng.FRandRange(1.5f, 3.f); }
					else { P.Speed = RunSpeed; P.Timer = Rng.FRandRange(5.f, 11.f); if (Rng.FRand() < 0.35f) P.Dir = -P.Dir; }
				}
				const float Radius = FMath::Max(P.OrbitRadius, 50.f);
				P.Angle += P.Dir * P.Speed * Dt / Radius;
				P.Location = P.OrbitCentre + FVector2D(FMath::Cos(P.Angle), FMath::Sin(P.Angle)) * Radius;
				const float Tangent = FMath::RadiansToDegrees(P.Angle) + (P.Dir > 0.f ? 90.f : -90.f);
				P.Yaw = P.Speed > 0.f ? Geometry::TurnTowards(P.Yaw, Tangent, 400.f * Dt) : P.Yaw;
				P.WalkPhase += Dt * P.Speed * 0.06f;
				continue;
			}
			const bool bNear = !P.bVillager && Player && (FVector2D::Distance(*Player, P.Post) < CallRadius || FVector2D::Distance(*Player, P.Location) < 500.0);
			// Called back: whatever they're doing, they head home.
			if (bNear && !P.bCalled && !(P.IsAtPost() || (P.Doing == EActivity::Walking && P.Next == EActivity::AtPost)))
			{
				TArray<FVector2D> Way = RouteFrom(P, P.Post);
				if (Way.Num() == 0) Way = { P.Location, P.Post };   // (never expected: posts are on the network)
				StartWalk(P, Way, EActivity::AtPost, INDEX_NONE);
			}
			P.bCalled = bNear;
			P.bGreeting = false;

			switch (P.Doing)
			{
			case EActivity::Walking:
			{
				// Get up first.
				if (P.SitBlend > 0.f)
				{
					P.SitBlend = FMath::Max(0.f, P.SitBlend - Dt * 1.6f);
					P.Speed = 0.f;
					break;
				}
				const float Want = P.bCalled ? HurrySpeed : StrollSpeed;
				// Step aside for no one, but wait rather than walk into you.
				const bool bBlocked = Player && FVector2D::Distance(*Player, P.Location) < 90.0;
				P.Speed = FMath::FInterpConstantTo(P.Speed, bBlocked ? 0.f : Want, Dt, 300.f);
				float Move = P.Speed * Dt;
				while (Move > 0.f && P.Leg < P.Route.Num())
				{
					const FVector2D To = P.Route[P.Leg];
					const FVector2D Delta = To - P.Location;
					const float Left = static_cast<float>(Delta.Size());
					if (Left > 1.f) P.Yaw = Geometry::TurnTowards(P.Yaw, Geometry::YawOf(Delta), 320.f * Dt);
					if (Left <= Move)
					{
						P.Location = To;
						Move -= Left;
						++P.Leg;
					}
					else
					{
						P.Location += Delta / Left * Move;
						Move = 0.f;
					}
				}
				P.WalkPhase += Dt * P.Speed * 0.05f;
				if (P.Leg >= P.Route.Num())
				{
					P.Doing = P.Next == EActivity::AtPost ? P.PostActivity : P.Next;
					P.Speed = 0.f;
					P.Route.Reset();
					P.Timer = P.IsAtPost() ? Rng.FRandRange(10.f, 22.f) * (P.bVillager ? 4.f : 1.f) : P.Doing == EActivity::Sitting ? Rng.FRandRange(14.f, 26.f) : Rng.FRandRange(8.f, 16.f);
				}
				break;
			}
			case EActivity::AtPost:
			case EActivity::Fishing:
			case EActivity::Gardening:
			{
				if (!P.IsAtPost())
				{
					break;
				}
				P.Spot = INDEX_NONE;
				float Face = P.PostYaw;
				if (!P.bVillager && Player && FVector2D::Distance(*Player, P.Location) < 700.0)
				{
					Face = Geometry::YawOf(*Player - P.Location);
					P.bGreeting = true;
					P.GreetYaw = Face;
				}
				P.Yaw = Geometry::TurnTowards(P.Yaw, Face, 200.f * Dt);
				if (!bNear && !P.bHomebody && (bKeepersWander || P.bVillager))
				{
					P.Timer -= Dt;
					// (A villager mostly keeps at their work: the fisherman wanders up to the plaza only now and then.)
					if (P.Timer <= 0.f && P.bVillager && Rng.FRand() > 0.3f) P.Timer = Rng.FRandRange(40.f, 90.f);
					else if (P.Timer <= 0.f && !PickOuting(P, People, Rng)) P.Timer = 5.f;
				}
				break;
			}
			default:
			{
				// At a spot: face it (and sit, on a bench), then after a while go somewhere else or home.
				if (P.Spot >= 0 && P.Spot < Spots.Num()) P.Yaw = Geometry::TurnTowards(P.Yaw, Spots[P.Spot].Yaw, 200.f * Dt);
				if (P.Doing == EActivity::Sitting) P.SitBlend = FMath::Min(1.f, P.SitBlend + Dt * 1.4f);
				P.Timer -= Dt;
				if (P.Timer <= 0.f)
				{
					if ((bKeepersWander || P.bVillager) && Rng.FRand() < 0.45f && PickOuting(P, People, Rng)) break;
					TArray<FVector2D> Way = RouteFrom(P, P.Post);
					if (Way.Num()) StartWalk(P, Way, EActivity::AtPost, INDEX_NONE);
					else P.Timer = 5.f;
				}
				break;
			}
			}
		}
	}

	FPose PoseOf(const FPerson& P, float Time)
	{
		FPose Pose;
		Pose.Location = FVector(P.Location.X, P.Location.Y, 0.f);
		Pose.Yaw = P.Yaw;
		Pose.bSolid = P.Doing != EActivity::Walking;
		// Each person moves to their own time, so they don't idle in step.
		const float T = Time + static_cast<float>(P.Post.X * 0.0007 + P.Post.Y * 0.0011);
		const float Stride = FMath::Clamp(P.Speed / FPlanner::StrollSpeed, 0.f, 1.3f);
		if (Stride > 0.01f && P.Doing == EActivity::Walking)
		{
			const float Swing = FMath::Sin(P.WalkPhase) * 26.f * Stride;
			Pose.LegL = Swing;
			Pose.LegR = -Swing;
			Pose.ArmL = 6.f - Swing * 0.7f;    // arms swing against the legs
			Pose.ArmR = 6.f + Swing * 0.7f;
			Pose.Location.Z -= FMath::Abs(FMath::Sin(P.WalkPhase)) * 2.5f * Stride;
			Pose.BodyPitch = -3.f * Stride;
			Pose.HeadYaw = FMath::Sin(T * 0.5f) * 8.f;
		}
		switch (P.Doing)
		{
		case EActivity::Browsing:
			// Looking over the goods: head down and turning, now and then reaching for something.
			Pose.HeadPitch = -14.f;
			Pose.HeadYaw = FMath::Sin(T * 0.7f) * 28.f;
			Pose.ArmR = 18.f + FMath::Max(0.f, FMath::Sin(T * 0.9f)) * 45.f;
			Pose.BodyPitch = -6.f;
			break;
		case EActivity::AtWell:
			// Hauling the bucket up, hand over hand.
			Pose.ArmL = 55.f + FMath::Sin(T * 2.4f) * 18.f;
			Pose.ArmR = 55.f - FMath::Sin(T * 2.4f) * 18.f;
			Pose.BodyPitch = -10.f;
			Pose.HeadPitch = -18.f;
			break;
		case EActivity::LookingAbout:
			Pose.HeadYaw = FMath::Sin(T * 0.35f) * 45.f;
			Pose.HeadPitch = 4.f;
			Pose.ArmL = Pose.ArmR = 8.f;
			break;
		case EActivity::Fishing:
			// Rod held out over the water; now and then a flick of the wrists.
			Pose.ArmL = 52.f;
			Pose.ArmR = 58.f + FMath::Max(0.f, FMath::Sin(T * 0.8f) - 0.92f) * 300.f;
			Pose.HeadPitch = -8.f;
			Pose.HeadYaw = FMath::Sin(T * 0.2f) * 12.f;
			break;
		case EActivity::Gardening:
			// Bent over the rows, working a hoe.
			Pose.BodyPitch = -32.f;
			Pose.ArmL = Pose.ArmR = 55.f + FMath::Sin(T * 2.2f) * 28.f;
			Pose.HeadPitch = -10.f;
			break;
		case EActivity::Playing:
			if (P.Speed > 0.f)
			{
				// Running: big strides, arms pumping.
				const float Swing = FMath::Sin(P.WalkPhase) * 42.f;
				Pose.LegL = Swing;
				Pose.LegR = -Swing;
				Pose.ArmL = 10.f - Swing;
				Pose.ArmR = 10.f + Swing;
				Pose.BodyPitch = -10.f;
				Pose.Location.Z = -FMath::Abs(FMath::Sin(P.WalkPhase)) * 5.f;
			}
			else
			{
				Pose.BodyPitch = -18.f;   // hands on knees, catching breath
				Pose.ArmL = Pose.ArmR = 35.f;
				Pose.Location.Z = FMath::Sin(T * 5.f) * 1.2f;
			}
			Pose.bSolid = false;
			break;
		case EActivity::AtPost:
			Pose.HeadYaw = P.bGreeting ? FMath::Clamp(static_cast<float>(FRotator::NormalizeAxis(P.GreetYaw - P.Yaw)), -50.f, 50.f) : FMath::Sin(T * 0.3f) * 15.f;
			break;
		default:
			break;
		}
		if (P.SitBlend > 0.f)
		{
			// Seated: lower, thighs forward, hands in the lap.
			Pose.Location.Z -= 42.f * P.SitBlend;
			Pose.LegL = FMath::Lerp(Pose.LegL, 82.f, P.SitBlend);
			Pose.LegR = FMath::Lerp(Pose.LegR, 82.f, P.SitBlend);
			Pose.ArmL = FMath::Lerp(Pose.ArmL, 38.f, P.SitBlend);
			Pose.ArmR = FMath::Lerp(Pose.ArmR, 38.f, P.SitBlend);
			Pose.HeadYaw = FMath::Lerp(Pose.HeadYaw, FMath::Sin(T * 0.25f) * 30.f, P.SitBlend);
			Pose.BodyPitch = FMath::Lerp(Pose.BodyPitch, 4.f, P.SitBlend);
		}
		// Breathing.
		Pose.Location.Z += FMath::Sin(T * 1.6f) * 0.6f;
		return Pose;
	}
}
