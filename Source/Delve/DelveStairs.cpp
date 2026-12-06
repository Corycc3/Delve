#include "DelveStairs.h"
#include "EnemyCatalog.h"

namespace DelveStairs
{
	FString StairsName(int32 Theme)
	{
		const TArray<FDungeonTheme>& Themes = EnemyCatalog::Themes();
		if (!Themes.IsValidIndex(Theme))
		{
			return TEXT("Stairs Down");
		}
		const FString& Name = Themes[Theme].Name;
		// "Down to the Ember Forge", but "Down to The Gloam" for a theme whose name has its own article.
		return Name.StartsWith(TEXT("The ")) ? TEXT("Down to ") + Name : TEXT("Down to the ") + Name;
	}

	TArray<FString> BossOmenLines(int32 BossId)
	{
		// One line per variant (EnemyCatalog's order: the Smouldering ... the Unyielding), then one per build.
		static const TCHAR* const ByVariant[] =
		{
			TEXT("Heat rises from below."),
			TEXT("Frost rimes the lower steps."),
			TEXT("The air down there crackles."),
			TEXT("A sour reek of venom drifts up."),
			TEXT("The steps are wet with blood."),
			TEXT("The torchlight dies halfway down."),
			TEXT("Dust of ages hangs on the stair."),
			TEXT("Frantic scraping echoes up."),
			TEXT("Gold glints far below."),
			TEXT("The stones are scarred by heavy blows."),
		};
		static const TCHAR* const ByShape[] =
		{
			TEXT("Footsteps pace the dark."),          // Humanoid
			TEXT("Something wet heaves and slops."),   // Blob
			TEXT("Claws click on stone."),             // Beast
			TEXT("Great wings stir the air."),         // Flyer
			TEXT("Something huge shifts its weight."), // Brute
			TEXT("A thin wail drifts up."),            // Wisp
		};
		if (BossId < 0 || BossId >= EnemyCatalog::NumBosses())
		{
			return TArray<FString>();
		}
		const int32 Variant = FMath::Clamp(EnemyCatalog::BossVariant(BossId), 0, static_cast<int32>(UE_ARRAY_COUNT(ByVariant)) - 1);
		const int32 Shape = FMath::Clamp(static_cast<int32>(EnemyCatalog::Boss(BossId).Shape), 0, static_cast<int32>(UE_ARRAY_COUNT(ByShape)) - 1);
		return { FString(ByVariant[Variant]), FString(ByShape[Shape]) };
	}

	FString BossOmen(int32 BossId)
	{
		const TArray<FString> Lines = BossOmenLines(BossId);
		return Lines.Num() == 2 ? Lines[0] + TEXT(" ") + Lines[1] : FString();
	}

	FLinearColor OmenColor(int32 BossId)
	{
		const FLinearColor Tint = EnemyCatalog::BossTint(BossId);
		// Dark tints (the Gloomwreathed's violet, the Bloodsoaked's red) still have to glow on a lantern.
		const float Peak = FMath::Max3(Tint.R, Tint.G, Tint.B);
		const float Lift = Peak > 0.01f ? 1.f / Peak : 1.f;
		return FLinearColor(Tint.R * Lift, Tint.G * Lift, Tint.B * Lift, 1.f);
	}

	FVector2D FHole::ToLocal(const FVector2D& P) const
	{
		const float C = FMath::Cos(FMath::DegreesToRadians(Yaw));
		const float S = FMath::Sin(FMath::DegreesToRadians(Yaw));
		const FVector2D D = P - Centre;
		return FVector2D(D.X * C + D.Y * S, -D.X * S + D.Y * C);
	}

	FVector2D FHole::ToRoom(const FVector2D& L) const
	{
		const float C = FMath::Cos(FMath::DegreesToRadians(Yaw));
		const float S = FMath::Sin(FMath::DegreesToRadians(Yaw));
		return Centre + FVector2D(L.X * C - L.Y * S, L.X * S + L.Y * C);
	}

	bool FHole::Contains(const FVector2D& P, float Margin) const
	{
		const FVector2D L = ToLocal(P);
		return FMath::Abs(L.X) <= HoleHalf.X + Margin && FMath::Abs(L.Y) <= HoleHalf.Y + Margin;
	}

	TArray<FVector2D> FHole::Corners(float Margin) const
	{
		const float X = HoleHalf.X + Margin, Y = HoleHalf.Y + Margin;
		return { ToRoom(FVector2D(-X, -Y)), ToRoom(FVector2D(X, -Y)), ToRoom(FVector2D(X, Y)), ToRoom(FVector2D(-X, Y)) };
	}

	namespace
	{
		/** Keeps the part of a convex polygon where A*x + B*y <= C (Sutherland-Hodgman, one edge). */
		TArray<FVector2D> ClipHalf(const TArray<FVector2D>& Poly, double A, double B, double C)
		{
			TArray<FVector2D> Out;
			for (int32 i = 0; i < Poly.Num(); ++i)
			{
				const FVector2D& P = Poly[i];
				const FVector2D& Q = Poly[(i + 1) % Poly.Num()];
				const double DP = A * P.X + B * P.Y - C;
				const double DQ = A * Q.X + B * Q.Y - C;
				if (DP <= 0.0) Out.Add(P);
				if ((DP < 0.0 && DQ > 0.0) || (DP > 0.0 && DQ < 0.0))
				{
					const double T = DP / (DP - DQ);
					Out.Add(P + (Q - P) * T);
				}
			}
			return Out;
		}
	}

	void CutHoles(const TArray<FVector2D>& Verts, const TArray<int32>& Tris, const TArray<FHole>& Holes, TArray<FVector2D>& OutVerts, TArray<int32>& OutTris)
	{
		// Triangle by triangle, hole by hole: what's outside a rectangle is four convex pieces (beyond each
		// end, and beside it on either side between the ends), so each piece of a triangle stays convex and
		// fans into triangles.
		TArray<TArray<FVector2D>> Pieces;
		for (int32 t = 0; t + 2 < Tris.Num(); t += 3)
		{
			Pieces.Add({ Verts[Tris[t]], Verts[Tris[t + 1]], Verts[Tris[t + 2]] });
		}
		for (const FHole& H : Holes)
		{
			TArray<TArray<FVector2D>> Kept;
			for (const TArray<FVector2D>& Piece : Pieces)
			{
				TArray<FVector2D> L;
				for (const FVector2D& P : Piece) L.Add(H.ToLocal(P));
				const double X = HoleHalf.X, Y = HoleHalf.Y;
				TArray<TArray<FVector2D>> Parts;
				Parts.Add(ClipHalf(L, 1.0, 0.0, -X));                                         // x <= -X
				Parts.Add(ClipHalf(L, -1.0, 0.0, -X));                                        // x >= X
				Parts.Add(ClipHalf(ClipHalf(ClipHalf(L, -1.0, 0.0, X), 1.0, 0.0, X), 0.0, 1.0, -Y));   // between, y <= -Y
				Parts.Add(ClipHalf(ClipHalf(ClipHalf(L, -1.0, 0.0, X), 1.0, 0.0, X), 0.0, -1.0, -Y));  // between, y >= Y
				for (const TArray<FVector2D>& Part : Parts)
				{
					if (Part.Num() < 3) continue;
					TArray<FVector2D> Back;
					for (const FVector2D& P : Part) Back.Add(H.ToRoom(P));
					Kept.Add(Back);
				}
			}
			Pieces = Kept;
		}
		OutVerts.Reset();
		OutTris.Reset();
		for (const TArray<FVector2D>& Piece : Pieces)
		{
			const int32 Base = OutVerts.Num();
			OutVerts.Append(Piece);
			for (int32 k = 1; k + 1 < Piece.Num(); ++k)
			{
				// (a sliver can be degenerate; it just adds nothing)
				OutTris.Add(Base); OutTris.Add(Base + k); OutTris.Add(Base + k + 1);
			}
		}
	}

	static float MarkerShift()
	{
		return static_cast<float>(HoleHalf.X) - 190.f;
	}

	FVector LanternPoint()
	{
		return FVector(-140.f - MarkerShift(), 0.f, 250.f);
	}

	DelveProps::FProp Stairwell(const FRoute& Route)
	{
		using DelveProps::EShape;
		using DelveSurfaces::ESurface;
		const TArray<FDungeonTheme>& Themes = EnemyCatalog::Themes();
		const FDungeonTheme* Next = Route.IsSet() && Themes.IsValidIndex(Route.Theme) ? &Themes[Route.Theme] : nullptr;
		const FLinearColor Grey(0.35f, 0.34f, 0.32f);
		const FLinearColor WallStone = Next ? Next->Wall * 1.25f : Grey;
		const FLinearColor StepStone = Next ? Next->Floor * 1.6f : Grey;
		const ESurface WallSurface = Next ? Next->WallSurface : ESurface::Stone;
		const ESurface StepSurface = Next ? Next->FloorSurface : ESurface::Stone;

		DelveProps::FProp P;
		P.HalfDepth = static_cast<float>(HoleHalf.X) + 40.f;
		P.HalfWidth = 200.f;
		auto Add = [&P](const FVector& At, const FVector& Size, const FLinearColor& Color, ESurface Surface, bool bSolid)
		{
			DelveProps::FPart& Part = P.Parts.AddDefaulted_GetRef();
			Part.Shape = EShape::Cube;
			Part.Location = At;
			Part.Size = Size;
			Part.Color = Color;
			Part.Surface = Surface;
			Part.bSolid = bSolid;
		};
		// Down into the floor: the boss room leaves a hole (HoleHalf) where the stairwell stands. Steps go down
		// from the lip at the open end (+X, towards the hoard), each darker than the last, between lined walls
		// that fade to black, to a landing and an arched doorway in the far wall, glowing faintly with the
		// next floor's torchlight.
		const float HX = HoleHalf.X;
		const float HY = HoleHalf.Y;
		auto Dark = [](const FLinearColor& C, float Depth01) { return C * FMath::Lerp(0.85f, 0.03f, FMath::Sqrt(FMath::Clamp(Depth01, 0.f, 1.f))); };
		for (int32 i = 0; i < NumSteps; ++i)
		{
			const float Top = -StepRise * (i + 1);
			const float X = HX - StepTread * (i + 0.5f);
			Add(FVector(X, 0.f, (Top - ShaftDepth) * 0.5f), FVector(StepTread, HY * 2.f, Top + ShaftDepth), Dark(StepStone, (i + 0.5f) / NumSteps), StepSurface, false);
		}
		// The landing at the foot of the stairs.
		const float Landing = HX - StepTread * NumSteps;
		Add(FVector((Landing - HX) * 0.5f, 0.f, (BottomZ - ShaftDepth) * 0.5f), FVector(Landing + HX, HY * 2.f, BottomZ + ShaftDepth), Dark(StepStone, 1.f), StepSurface, false);
		const int32 Bands = 4;   // the shaft's lining, in bands that darken with depth
		const float BandH = -BottomZ / Bands;
		for (int32 b = 0; b < Bands; ++b)
		{
			const float Z = -BandH * (b + 0.5f);
			const FLinearColor Lining = Dark(WallStone * 0.7f, (b + 0.5f) / Bands);
			Add(FVector(0.f, HY + 10.f, Z), FVector(HX * 2.f, 20.f, BandH), Lining, WallSurface, false);
			Add(FVector(0.f, -HY - 10.f, Z), FVector(HX * 2.f, 20.f, BandH), Lining, WallSurface, false);
		}
		// The far wall: solid above the doorway, and either side of it down to the landing.
		const float DoorTop = BottomZ + DoorHeight;
		const float BackX = -HX - 10.f;
		const FLinearColor Far = Dark(WallStone * 0.7f, 0.5f);
		Add(FVector(BackX, 0.f, DoorTop * 0.5f), FVector(20.f, HY * 2.f + 40.f, -DoorTop), Far, WallSurface, false);
		const float JambW = HY + 20.f - DoorWidth * 0.5f;
		for (const float Side : { -1.f, 1.f })
		{
			Add(FVector(BackX, Side * (DoorWidth * 0.5f + JambW * 0.5f), (BottomZ + DoorTop) * 0.5f), FVector(20.f, JambW, DoorHeight), Dark(WallStone * 0.7f, 0.85f), WallSurface, false);
			// The doorway's dressed frame: a jamb post either side.
			Add(FVector(BackX + 14.f, Side * (DoorWidth * 0.5f + 12.f), (BottomZ + DoorTop) * 0.5f), FVector(12.f, 24.f, DoorHeight), Dark(WallStone * 1.1f, 0.6f), WallSurface, false);
		}
		Add(FVector(BackX + 14.f, 0.f, DoorTop + 14.f), FVector(14.f, DoorWidth + 70.f, 28.f), Dark(WallStone * 1.1f, 0.55f), WallSurface, false);    // lintel
		Add(FVector(BackX + 18.f, 0.f, DoorTop + 18.f), FVector(10.f, 34.f, 40.f), Dark(WallStone * 1.25f, 0.5f), WallSurface, false);             // keystone
		// Beyond the doorway: a short passage into the dark, and the next floor's torchlight somewhere along it.
		const FLinearColor Void(0.003f, 0.003f, 0.004f);
		Add(FVector(BackX - 70.f, 0.f, BottomZ - 2.f), FVector(120.f, DoorWidth + 20.f, 4.f), Dark(StepStone, 1.f), StepSurface, false);
		Add(FVector(BackX - 130.f, 0.f, (BottomZ + DoorTop) * 0.5f), FVector(10.f, DoorWidth + 20.f, DoorHeight), Void, ESurface::Plain, false);
		for (const float Side : { -1.f, 1.f })
		{
			Add(FVector(BackX - 70.f, Side * (DoorWidth * 0.5f + 10.f), (BottomZ + DoorTop) * 0.5f), FVector(120.f, 10.f, DoorHeight), Void, ESurface::Plain, false);
		}
		Add(FVector(BackX - 70.f, 0.f, DoorTop + 5.f), FVector(120.f, DoorWidth + 20.f, 10.f), Void, ESurface::Plain, false);
		// A low parapet round three sides on the floor, the open end towards the hoard.
		Add(FVector(0.f, HY + 20.f, 45.f), FVector(HX * 2.f + 40.f, 40.f, 90.f), WallStone, WallSurface, true);
		Add(FVector(0.f, -HY - 20.f, 45.f), FVector(HX * 2.f + 40.f, 40.f, 90.f), WallStone, WallSurface, true);
		Add(FVector(-HX - 20.f, 0.f, 45.f), FVector(40.f, HY * 2.f + 80.f, 90.f), WallStone, WallSurface, true);
		for (const float Side : { -1.f, 1.f })
		{
			Add(FVector(HX, Side * (HY + 20.f), 50.f), FVector(52.f, 52.f, 100.f), WallStone * 1.1f, WallSurface, true);   // newel posts at the lip
		}

		DelveProps::FPropLight& Well = P.Lights.AddDefaulted_GetRef();
		Well.Location = FVector(40.f, 0.f, 80.f);
		Well.Color = Next ? Next->Torch : FLinearColor(0.5f, 0.7f, 1.f);
		Well.Candelas = 250.f;
		Well.Radius = 900.f;
		DelveProps::FPropLight& Beyond = P.Lights.AddDefaulted_GetRef();
		Beyond.Location = FVector(-HX - 80.f, 0.f, BottomZ + 120.f);
		Beyond.Color = Well.Color;
		Beyond.Candelas = 60.f;
		Beyond.Radius = 450.f;
		if (Next)
		{
			const DelveProps::FProp Arch = Marker(Route);
			P.Parts.Append(Arch.Parts);
			P.Lights.Append(Arch.Lights);
		}
		return P;
	}

	DelveProps::FProp Marker(const FRoute& Route)
	{
		using DelveProps::EShape;
		using DelveSurfaces::ESurface;
		const TArray<FDungeonTheme>& Themes = EnemyCatalog::Themes();
		const FDungeonTheme& Theme = Themes[FMath::Clamp(Route.Theme, 0, Themes.Num() - 1)];
		const FLinearColor Stone = Theme.Wall * 1.25f;
		const FLinearColor Iron(0.06f, 0.06f, 0.065f);
		const FLinearColor Omen = OmenColor(Route.BossId);

		DelveProps::FProp P;
		P.HalfDepth = static_cast<float>(HoleHalf.X) + 40.f;
		P.HalfWidth = 200.f;
		auto Add = [&P](EShape Shape, const FVector& At, const FVector& Size, const FLinearColor& Color, ESurface Surface, const FRotator& Rot = FRotator::ZeroRotator)
		{
			DelveProps::FPart& Part = P.Parts.AddDefaulted_GetRef();
			Part.Shape = Shape;
			Part.Location = At;
			Part.Size = Size;
			Part.Color = Color;
			Part.Surface = Surface;
			Part.Rotation = Rot;
		};

		// The arch: two pillars on the back corners of the stairwell, a lintel and a keystone.
		for (const float Side : { -1.f, 1.f })
		{
			Add(EShape::Cube, FVector(-210.f, Side * 160.f, 160.f), FVector(56.f, 56.f, 320.f), Stone, Theme.WallSurface);
			Add(EShape::Cube, FVector(-210.f, Side * 160.f, 8.f), FVector(70.f, 70.f, 16.f), Stone * 0.8f, Theme.WallSurface);   // plinth
		}
		Add(EShape::Cube, FVector(-210.f, 0.f, 338.f), FVector(64.f, 400.f, 44.f), Stone, Theme.WallSurface);
		Add(EShape::Cube, FVector(-178.f, 0.f, 336.f), FVector(10.f, 50.f, 50.f), Stone * 1.2f, Theme.WallSurface);

		// The banner in the next floor's torch colour, hanging over the back wall on the lintel's face.
		const FLinearColor Cloth = Theme.Torch * 0.55f;
		Add(EShape::Cube, FVector(-176.f, 0.f, 316.f), FVector(6.f, 170.f, 6.f), Iron, ESurface::Metal);                     // rod
		for (const float Side : { -1.f, 1.f })
		{
			Add(EShape::Cube, FVector(-174.f, Side * 45.f, 222.f), FVector(4.f, 50.f, 180.f), Cloth, ESurface::Cloth);
			Add(EShape::Cube, FVector(-174.f, Side * 45.f, 128.f), FVector(4.f, 36.f, 16.f), Cloth, ESurface::Cloth, FRotator(0.f, 0.f, Side * 35.f));   // swallowtail
		}
		// The lantern hangs in front of the banner's middle.
		const FVector L = LanternPoint() + FVector(MarkerShift(), 0.f, 0.f);   // (unshifted here: the whole marker moves back below)
		Add(EShape::Cylinder, FVector(L.X, 0.f, 297.f), FVector(3.f, 3.f, 42.f), Iron, ESurface::Metal);                      // chain
		Add(EShape::Cube, FVector(L.X, 0.f, L.Z + 26.f), FVector(38.f, 38.f, 6.f), Iron, ESurface::Metal);                     // cap
		Add(EShape::Cube, FVector(L.X, 0.f, L.Z - 26.f), FVector(38.f, 38.f, 6.f), Iron, ESurface::Metal);                     // base
		for (const float X : { -1.f, 1.f })
		{
			for (const float Y : { -1.f, 1.f })
			{
				Add(EShape::Cube, FVector(L.X + X * 17.f, Y * 17.f, L.Z), FVector(4.f, 4.f, 48.f), Iron, ESurface::Metal);   // corner bars
			}
		}
		Add(EShape::Cube, FVector(L.X, 0.f, L.Z), FVector(30.f, 30.f, 46.f), Omen, ESurface::Flame);                         // the glowing glass

		DelveProps::FPropLight& Glow = P.Lights.AddDefaulted_GetRef();
		Glow.Location = L;
		Glow.Color = Omen;
		Glow.Candelas = 160.f;
		Glow.Radius = 700.f;
		// (Laid out for a 190 cm half-length; moved back to stand on the far end of the longer stairwell.)
		for (DelveProps::FPart& Part : P.Parts) Part.Location.X -= MarkerShift();
		for (DelveProps::FPropLight& Light : P.Lights) Light.Location.X -= MarkerShift();
		return P;
	}
}
