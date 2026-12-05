#include "DelveTownKit.h"

namespace DelveTownKit
{
	using DelveProps::EShape;
	using DelveProps::FPart;
	using DelveSurfaces::ESurface;

	namespace Kit
	{
		struct FMaker
		{
			FProp& P;
			FRandomStream Rng;
			void Add(EShape Shape, const FVector& At, const FVector& Size, const FLinearColor& Color, ESurface Surface, bool bSolid = false, const FRotator& Rot = FRotator::ZeroRotator)
			{
				FPart& Part = P.Parts.AddDefaulted_GetRef();
				Part.Shape = Shape;
				Part.Location = At;
				Part.Size = Size;
				Part.Color = Color;
				Part.Surface = Surface;
				Part.bSolid = bSolid;
				Part.Rotation = Rot;
			}
			void Box(const FVector& At, const FVector& Size, const FLinearColor& C, ESurface S, bool bSolid = false, const FRotator& R = FRotator::ZeroRotator) { Add(EShape::Cube, At, Size, C, S, bSolid, R); }
			void Cyl(const FVector& At, float Dia, float H, const FLinearColor& C, ESurface S, bool bSolid = false, const FRotator& R = FRotator::ZeroRotator) { Add(EShape::Cylinder, At, FVector(Dia, Dia, H), C, S, bSolid, R); }
			void Ball(const FVector& At, const FVector& Size, const FLinearColor& C, ESurface S, bool bSolid = false) { Add(EShape::Sphere, At, Size, C, S, bSolid); }
			void Spike(const FVector& At, const FVector& Size, const FLinearColor& C, ESurface S, const FRotator& R = FRotator::ZeroRotator) { Add(EShape::Cone, At, Size, C, S, false, R); }
			float R(float A, float B) { return Rng.FRandRange(A, B); }
		};

		const FLinearColor Glow(1.f, 0.78f, 0.42f);
		const FLinearColor Iron(0.12f, 0.12f, 0.13f);
		const FLinearColor StoneC(0.36f, 0.35f, 0.33f);
		const FLinearColor Wood(0.32f, 0.2f, 0.11f);
		const FLinearColor DarkWood(0.16f, 0.1f, 0.055f);

		/** A shuttered window (glowing pane, frame, shutters open flat each side) on the +Y face at X, Z. */
		void Window(FMaker& M, float X, float Y, float Z, const FLinearColor& Timber, bool bBox, bool bFrontFacing)
		{
			const float S = bFrontFacing ? 1.f : -1.f;
			M.Box(FVector(X, Y + S * 1.5f, Z), FVector(84.f, 3.f, 76.f), Glow, ESurface::Flame);   // the pane (lit from within after dark)
			M.Box(FVector(X, Y + S * 3.5f, Z), FVector(6.f, 3.f, 76.f), Timber, ESurface::Wood);            // mullion
			for (float DZ : { -42.f, 42.f }) M.Box(FVector(X, Y + S * 4.f, Z + DZ), FVector(104.f, 8.f, 10.f), Timber, ESurface::Wood);
			for (float DX : { -47.f, 47.f }) M.Box(FVector(X + DX, Y + S * 4.f, Z), FVector(10.f, 8.f, 94.f), Timber, ESurface::Wood);
			for (float DX : { -1.f, 1.f })
			{
				M.Box(FVector(X + DX * 76.f, Y + S * 4.f, Z), FVector(46.f, 4.f, 84.f), Wood, ESurface::Wood);   // shutters, open
				M.Box(FVector(X + DX * 76.f, Y + S * 6.5f, Z + 26.f), FVector(40.f, 2.f, 5.f), Iron, ESurface::Metal);
				M.Box(FVector(X + DX * 76.f, Y + S * 6.5f, Z - 26.f), FVector(40.f, 2.f, 5.f), Iron, ESurface::Metal);
			}
			if (bBox)
			{
				M.Box(FVector(X, Y + S * 14.f, Z - 52.f), FVector(100.f, 22.f, 18.f), Wood, ESurface::Wood);
				const FLinearColor Flowers[3] = { FLinearColor(0.7f, 0.08f, 0.1f), FLinearColor(0.85f, 0.65f, 0.1f), FLinearColor(0.45f, 0.15f, 0.6f) };
				for (int32 k = 0; k < 7; ++k)
				{
					M.Ball(FVector(X - 42.f + k * 14.f, Y + S * 14.f, Z - 38.f + M.R(-2.f, 4.f)), FVector(M.R(9.f, 14.f)), Flowers[k % 3], ESurface::Plain);
				}
			}
		}
	}

	FProp House(const FHouse& H)
	{
		FProp P;
		Kit::FMaker M{ P, FRandomStream(H.Seed) };
		const float L = H.Length, W = H.Depth, Ht = H.WallHeight;
		P.HalfDepth = W * 0.5f;
		P.HalfWidth = L * 0.5f;
		P.bBlocks = true;
		const FLinearColor T = H.Timber;
		const bool bTwoStorey = Ht > 450.f;

		// Plinth and walls.
		M.Box(FVector(0, 0, 20), FVector(L + 24, W + 24, 40), Kit::StoneC * 0.8f, ESurface::Stone, true);
		M.Box(FVector(0, 0, Ht * 0.5f + 20.f), FVector(L, W, Ht - 40.f), H.Wall, H.bStone ? ESurface::Brick : ESurface::Plain, true);
		if (H.bStone)
		{
			M.Box(FVector(0, 0, Ht - 6.f), FVector(L + 18, W + 18, 22), H.Wall * 0.85f, ESurface::Stone);     // cornice
			for (float SX : { -1.f, 1.f }) for (float SY : { -1.f, 1.f })
				for (int32 q = 0; q < FMath::FloorToInt(Ht / 60.f); ++q)
					M.Box(FVector(SX * (L * 0.5f - 20.f), SY * (W * 0.5f - 20.f), 70.f + q * 60.f), FVector((q & 1) ? 60.f : 44.f, (q & 1) ? 44.f : 60.f, 52.f) + FVector(4, 4, 0), H.Wall * 0.9f, ESurface::Stone);   // quoins
		}
		else
		{
			// The timber frame, proud of the plaster: posts, sill, mid rail and wall plate, braces in the end panels.
			const float Proud = 3.f;
			auto FrameFace = [&](bool bAlongX, float Offset, float Span, bool bFront)
			{
				const int32 Bays = FMath::Max(2, FMath::RoundToInt(Span / 170.f));
				for (int32 b = 0; b <= Bays; ++b)
				{
					const float A = -Span * 0.5f + Span * b / Bays;
					if (bFront && FMath::Abs(A) < 80.f) continue;   // the doorway
					const FVector At = bAlongX ? FVector(A, Offset, Ht * 0.5f + 20.f) : FVector(Offset, A, Ht * 0.5f + 20.f);
					M.Box(At, bAlongX ? FVector(15, 8, Ht - 40.f) : FVector(8, 15, Ht - 40.f), T, ESurface::Wood);
				}
				TArray<float> Rails = { 55.f, Ht - 8.f };
				if (bTwoStorey) Rails.Add(Ht * 0.52f);
				for (float Z : Rails)
				{
					if (bFront && Z < 100.f)
					{
						for (float SideX : { -1.f, 1.f })   // the sill stops at the door
							M.Box(FVector(SideX * (Span * 0.25f + 40.f), Offset, Z), FVector(Span * 0.5f - 80.f, 8, 14), T, ESurface::Wood);
						continue;
					}
					M.Box(bAlongX ? FVector(0, Offset, Z) : FVector(Offset, 0, Z), bAlongX ? FVector(Span + 10.f, 8, 14) : FVector(8, Span + 10.f, 14), T, ESurface::Wood);
				}
				// Braces: diagonals in the outermost bays.
				const float Bay = Span / Bays;
				const float Top = bTwoStorey ? Ht * 0.52f : Ht - 8.f;
				const float Rise = Top - 55.f;
				const float Len = FMath::Sqrt(Bay * Bay + Rise * Rise);
				const float Ang = FMath::RadiansToDegrees(FMath::Atan2(Rise, Bay));
				for (float End : { -1.f, 1.f })
				{
					const float C = End * (Span * 0.5f - Bay * 0.5f);
					const FVector At = bAlongX ? FVector(C, Offset, 55.f + Rise * 0.5f) : FVector(Offset, C, 55.f + Rise * 0.5f);
					const FRotator Rot = bAlongX ? FRotator(End * Ang, 0, 0) : FRotator(0, 0, -End * Ang);
					M.Box(At, bAlongX ? FVector(Len, 7, 12) : FVector(7, Len, 12), T, ESurface::Wood, false, Rot);
				}
			};
			FrameFace(true, W * 0.5f + Proud, L, true);
			FrameFace(true, -W * 0.5f - Proud, L, false);
			FrameFace(false, L * 0.5f + Proud, W, false);
			FrameFace(false, -L * 0.5f - Proud, W, false);
		}

		// The door, its frame and a stone step.
		const float FY = W * 0.5f + 4.f;
		for (int32 k = 0; k < 4; ++k) M.Box(FVector(-45.f + k * 30.f, FY, 135.f), FVector(29.f, 8.f, 230.f), Kit::Wood * (0.92f + 0.05f * (k & 1)), ESurface::Wood);
		for (float Z : { 70.f, 200.f }) M.Box(FVector(0, FY + 4.5f, Z), FVector(118.f, 2.f, 8.f), Kit::Iron, ESurface::Metal);
		M.Cyl(FVector(38.f, FY + 7.f, 140.f), 9.f, 3.f, Kit::Iron, ESurface::Metal, false, FRotator(0, 0, 90));
		for (float DX : { -70.f, 70.f }) M.Box(FVector(DX, FY + 2.f, 140.f), FVector(16.f, 12.f, 250.f), T, ESurface::Wood);
		M.Box(FVector(0, FY + 2.f, 268.f), FVector(176.f, 12.f, 20.f), T, ESurface::Wood);
		M.Box(FVector(0, W * 0.5f + 45.f, 9.f), FVector(190.f, 70.f, 18.f), Kit::StoneC, ESurface::Stone, true);

		// Windows: either side of the door (two rows on a two-storey house), and on the back and ends.
		const TArray<float> Rows = bTwoStorey ? TArray<float>{ Ht * 0.3f, Ht * 0.74f } : TArray<float>{ Ht * 0.58f };
		for (float Z : Rows)
		{
			for (float X : { -L * 0.3f, L * 0.3f })
			{
				if (L < 560.f) continue;
				Kit::Window(M, X, FY, Z, T, H.bWindowBoxes && Z < 300.f, true);
				Kit::Window(M, X, -FY, Z, T, false, false);
			}
			if (bTwoStorey || Z > 0.f)
			{
				Kit::Window(M, 0.f, -FY, Z, T, false, false);
			}
		}
		if (bTwoStorey)
		{
			Kit::Window(M, 0.f, FY, Ht * 0.74f, T, H.bWindowBoxes, true);   // over the door
		}

		// The roof: steep (45 degrees), gabled along the length, overhanging all round.
		const float Over = 45.f;
		const float Half = W * 0.5f + Over;
		const float Ridge = Ht + W * 0.5f;
		FLinearColor RoofC;
		ESurface RoofS;
		float Thick;
		switch (H.Roof)
		{
		case ERoof::Slate: RoofC = FLinearColor(0.19f, 0.21f, 0.26f); RoofS = ESurface::Stone; Thick = 12.f; break;
		case ERoof::Tile: RoofC = FLinearColor(0.42f, 0.15f, 0.09f); RoofS = ESurface::Brick; Thick = 12.f; break;
		default: RoofC = FLinearColor(0.42f, 0.33f, 0.17f); RoofS = ESurface::Hair; Thick = 34.f; break;
		}
		const float Slope = Half * FMath::Sqrt(2.f) + Thick * 0.5f;
		for (float Side : { -1.f, 1.f })
		{
			const FVector N(0.f, Side * 0.7071f, 0.7071f);
			const FVector C = FVector(0.f, Side * Half * 0.5f, Ridge - Half * 0.5f) + N * (Thick * 0.5f);
			M.Box(C, FVector(L + 2.f * Over + 20.f, Slope, Thick), RoofC, RoofS, true, FRotator(0.f, 0.f, Side * 45.f));   // (positive roll tips +Y down: each side slopes down and out)
			if (H.Roof == ERoof::Thatch)   // a rounded roll of thatch along the eaves
			{
				M.Cyl(FVector(0.f, Side * (Half - 4.f), Ridge - Half + 6.f), Thick * 1.1f, L + 2.f * Over + 20.f, RoofC * 0.9f, ESurface::Hair, false, FRotator(0, 90, 90));
			}
		}
		if (H.Roof == ERoof::Thatch) M.Cyl(FVector(0.f, 0.f, Ridge + Thick * 0.7f), Thick * 1.8f, L + 2.f * Over + 30.f, RoofC * 0.82f, ESurface::Hair, false, FRotator(0, 90, 90));   // ridge
		else M.Box(FVector(0.f, 0.f, Ridge + Thick * 0.6f), FVector(L + 2.f * Over + 24.f, 22.f, 22.f), RoofC * 0.7f, RoofS, false, FRotator(0, 0, 45));
		// Gable ends: a diamond fills the triangle (its lower half is inside the walls).
		const float Diamond = W / FMath::Sqrt(2.f);
		M.Box(FVector(0.f, 0.f, Ht), FVector(L, Diamond, Diamond), H.Wall, H.bStone ? ESurface::Brick : ESurface::Plain, false, FRotator(0, 0, 45));
		if (!H.bStone)
		{
			for (float End : { -1.f, 1.f })   // a king post and a collar in each gable
			{
				M.Box(FVector(End * (L * 0.5f + 3.f), 0.f, Ht + W * 0.22f), FVector(8, 15, W * 0.44f), T, ESurface::Wood);
				M.Box(FVector(End * (L * 0.5f + 3.f), 0.f, Ht + W * 0.2f), FVector(8, W * 0.58f, 13), T, ESurface::Wood);
			}
		}
		// Chimney, through the roof near one end.
		const float ChimneyTop = Ridge + 110.f;
		M.Box(FVector(L * 0.3f, -W * 0.18f, (Ht + ChimneyTop) * 0.5f), FVector(76.f, 76.f, ChimneyTop - Ht), Kit::StoneC, ESurface::Brick, true);
		M.Box(FVector(L * 0.3f, -W * 0.18f, ChimneyTop + 6.f), FVector(96.f, 96.f, 14.f), Kit::StoneC * 0.8f, ESurface::Stone);
		return P;
	}

	FVector HouseDoorLight(const FHouse& Spec)
	{
		return FVector(0.f, Spec.Depth * 0.5f + 90.f, 290.f);
	}

	FProp MarketStall(const FLinearColor& Stripe, int32 Seed)
	{
		FProp P;
		Kit::FMaker M{ P, FRandomStream(Seed) };
		P.HalfDepth = 90.f; P.HalfWidth = 150.f; P.bBlocks = true;
		const float W = 280.f, D = 150.f;
		for (float X : { -W * 0.5f, W * 0.5f }) for (float Y : { -D * 0.5f, D * 0.5f })
			M.Box(FVector(X, Y, Y > 0.f ? 115.f : 135.f), FVector(9, 9, Y > 0.f ? 230.f : 270.f), Kit::Wood, ESurface::Wood, true);
		M.Box(FVector(0, D * 0.5f - 25.f, 45.f), FVector(W, 50, 90), Kit::Wood, ESurface::Wood, true);                      // counter
		M.Box(FVector(0, D * 0.5f - 25.f, 92.f), FVector(W + 10, 60, 5), Kit::DarkWood, ESurface::Wood);
		M.Box(FVector(0, -D * 0.5f + 25.f, 70.f), FVector(W - 20, 40, 5), Kit::DarkWood, ESurface::Wood);                // back shelf
		// Striped awning, sloping down to the front.
		const int32 Stripes = 8;
		const FLinearColor Cream(0.85f, 0.8f, 0.68f);
		for (int32 k = 0; k < Stripes; ++k)
		{
			const float X = -W * 0.5f - 20.f + (W + 40.f) * (k + 0.5f) / Stripes;
			M.Box(FVector(X, 10.f, 255.f), FVector((W + 40.f) / Stripes + 0.5f, D + 70.f, 3.f), (k & 1) ? Cream : Stripe, ESurface::Cloth, false, FRotator(0, 0, 15));   // high at the back, low over the counter
			M.Box(FVector(X, D * 0.5f + 43.f, 231.f), FVector((W + 40.f) / Stripes + 0.5f, 3.f, 22.f), (k & 1) ? Cream : Stripe, ESurface::Cloth);   // the valance
		}
		// Goods: baskets and crates of produce on the counter, sacks below.
		const FLinearColor Produce[4] = { FLinearColor(0.6f, 0.06f, 0.05f), FLinearColor(0.25f, 0.5f, 0.1f), FLinearColor(0.8f, 0.45f, 0.05f), FLinearColor(0.5f, 0.4f, 0.25f) };
		for (int32 k = 0; k < 4; ++k)
		{
			const float X = -W * 0.5f + 40.f + k * 66.f;
			M.Box(FVector(X, D * 0.5f - 25.f, 105.f), FVector(50, 40, 22), Kit::Wood * 0.85f, ESurface::Wood);
			for (int32 f = 0; f < 6; ++f) M.Ball(FVector(X + M.R(-16.f, 16.f), D * 0.5f - 25.f + M.R(-12.f, 12.f), 118.f + M.R(0.f, 6.f)), FVector(M.R(9.f, 13.f)), Produce[k], ESurface::Plain);
		}
		for (int32 k = 0; k < 3; ++k) M.Ball(FVector(-W * 0.5f + 50.f + k * 90.f, -D * 0.5f + 25.f, 30.f), FVector(46, 40, 62), FLinearColor(0.36f, 0.28f, 0.17f), ESurface::Cloth);
		return P;
	}

	// ---- Places on a house ------------------------------------------------------------------------

	FVector ChimneyTop(const FHouse& H)
	{
		return FVector(H.Length * 0.3f, -H.Depth * 0.18f, H.WallHeight + H.Depth * 0.5f + 110.f);
	}

	FVector RidgeTop(const FHouse& H, float AlongX)
	{
		const float Ridge = H.WallHeight + H.Depth * 0.5f;
		const float Lift = H.Roof == ERoof::Thatch ? 56.f : 20.f;   // over the ridge roll, or the ridge tiles
		return FVector(AlongX, 0.f, Ridge + Lift);
	}

	FVector FrontSill(const FHouse& H, float X)
	{
		const bool bTwoStorey = H.WallHeight > 450.f;
		const float Z = bTwoStorey ? H.WallHeight * 0.3f : H.WallHeight * 0.58f;
		return FVector(X, H.Depth * 0.5f + 4.f, Z - 47.f);
	}

	// ---- Creatures ---------------------------------------------------------------------------------

	FProp Hen(const FLinearColor& Feathers)
	{
		FProp P;
		Kit::FMaker M{ P, FRandomStream(21) };
		const FLinearColor Red(0.7f, 0.06f, 0.05f), Beak(0.85f, 0.6f, 0.15f);
		M.Ball(FVector(0, 0, 24), FVector(34, 24, 26), Feathers, ESurface::Hair);                                  // body
		M.Box(FVector(-17, 0, 33), FVector(12, 14, 16), Feathers * 0.85f, ESurface::Hair, false, FRotator(-35, 0, 0)); // tail, cocked up at the back
		M.Ball(FVector(14, 0, 43), FVector(13, 12, 14), Feathers, ESurface::Hair);                                 // head
		M.Box(FVector(15, 0, 51), FVector(8, 2, 6), Red, ESurface::Plain);                                         // comb
		M.Ball(FVector(19, 0, 37), FVector(4, 3, 6), Red, ESurface::Plain);                                        // wattle
		M.Spike(FVector(22, 0, 43), FVector(4, 4, 7), Beak, ESurface::Plain, FRotator(-90, 0, 0));                  // beak
		for (const float Y : { -5.f, 5.f }) M.Cyl(FVector(0, Y, 7), 2.f, 14.f, Beak, ESurface::Plain);             // legs
		return P;
	}

	FVector CatNeck() { return FVector(10.f, 0.f, 36.f); }
	FVector CatTailRoot() { return FVector(-18.f, 0.f, 5.f); }

	FProp CatBody(const FLinearColor& Fur)
	{
		FProp P;
		Kit::FMaker M{ P, FRandomStream(22) };
		M.Ball(FVector(-6, 0, 14), FVector(30, 26, 26), Fur, ESurface::Hair);       // haunches
		M.Ball(FVector(6, 0, 25), FVector(20, 18, 30), Fur, ESurface::Hair);        // chest
		for (const float Y : { -5.f, 5.f }) M.Cyl(FVector(12, Y, 8), 5.f, 16.f, Fur * 1.1f, ESurface::Hair);   // front legs
		for (const float Y : { -5.f, 5.f }) M.Ball(FVector(15, Y, 1.5f), FVector(7, 5, 3), Fur * 1.15f, ESurface::Hair);   // paws
		return P;
	}

	FProp CatHead(const FLinearColor& Fur)
	{
		FProp P;
		Kit::FMaker M{ P, FRandomStream(23) };
		const FLinearColor Eye(0.55f, 0.6f, 0.15f), Nose(0.6f, 0.35f, 0.35f);
		M.Ball(FVector(3, 0, 6), FVector(16, 18, 15), Fur, ESurface::Hair);
		for (const float Y : { -5.5f, 5.5f }) M.Spike(FVector(1, Y, 15), FVector(6, 4, 8), Fur, ESurface::Hair);
		M.Ball(FVector(10, 0, 3), FVector(6, 8, 6), Fur * 1.15f, ESurface::Hair);   // muzzle
		M.Ball(FVector(13, 0, 4.5f), FVector(1.5f, 2.5f, 1.5f), Nose, ESurface::Plain);
		for (const float Y : { -4.f, 4.f }) M.Ball(FVector(10, Y, 8), FVector(2, 3, 2.5f), Eye, ESurface::Plain);
		return P;
	}

	FProp CatTail(const FLinearColor& Fur)
	{
		FProp P;
		Kit::FMaker M{ P, FRandomStream(24) };
		// Curled round beside it on the sill.
		M.Cyl(FVector(-6, 2, 0), 5.f, 14.f, Fur, ESurface::Hair, false, FRotator(90, 15, 0));
		M.Cyl(FVector(-12, 9, 0), 4.5f, 14.f, Fur, ESurface::Hair, false, FRotator(90, 75, 0));
		M.Cyl(FVector(-9, 18, 0), 4.f, 12.f, Fur * 0.8f, ESurface::Hair, false, FRotator(90, 130, 0));
		return P;
	}

	FVector BirdShoulder(float Side) { return FVector(1.f, Side * 3.5f, 9.f); }

	FProp BirdBody(const FLinearColor& Feathers)
	{
		FProp P;
		Kit::FMaker M{ P, FRandomStream(25) };
		M.Ball(FVector(0, 0, 7), FVector(15, 9, 9), Feathers, ESurface::Hair);
		M.Ball(FVector(7, 0, 11), FVector(7, 7, 7), Feathers, ESurface::Hair);
		M.Spike(FVector(11, 0, 11), FVector(2.5f, 2.5f, 4.f), FLinearColor(0.2f, 0.18f, 0.12f), ESurface::Plain, FRotator(-90, 0, 0));
		M.Box(FVector(-10, 0, 7), FVector(9, 5, 1.5f), Feathers * 0.8f, ESurface::Hair, false, FRotator(-10, 0, 0));   // tail, tipped up
		for (const float Y : { -2.f, 2.f }) M.Cyl(FVector(0, Y, 1.5f), 0.8f, 3.f, FLinearColor(0.3f, 0.25f, 0.2f), ESurface::Plain);
		return P;
	}

	FProp BirdWing(const FLinearColor& Feathers, float Side)
	{
		FProp P;
		Kit::FMaker M{ P, FRandomStream(26) };
		M.Box(FVector(-2, Side * 7.f, 0), FVector(10, 14, 1.5f), Feathers * 0.9f, ESurface::Hair);
		return P;
	}

	FLinearColor WindowGlow()
	{
		return Kit::Glow;
	}

	FProp LanternPost()
	{
		FProp P;
		Kit::FMaker M{ P, FRandomStream(5) };
		P.HalfDepth = 20.f; P.HalfWidth = 20.f; P.bBlocks = true;
		M.Box(FVector(0, 0, 14), FVector(44, 44, 28), Kit::StoneC, ESurface::Stone, true);
		M.Box(FVector(0, 0, 165), FVector(14, 14, 300), Kit::DarkWood, ESurface::Wood, true);
		M.Box(FVector(0, 34, 300), FVector(8, 70, 8), Kit::Iron, ESurface::Metal);
		M.Box(FVector(0, 20, 284), FVector(6, 40, 6), Kit::Iron, ESurface::Metal, false, FRotator(0, 0, -40));   // brace, from the post up to the arm
		M.Box(FVector(0, 62, 288), FVector(2, 2, 18), Kit::Iron, ESurface::Metal);
		M.Box(FVector(0, 62, 262), FVector(18, 18, 24), Kit::Glow, ESurface::Flame);
		for (float DX : { -1.f, 1.f }) for (float DY : { -1.f, 1.f }) M.Box(FVector(DX * 10.f, 62.f + DY * 10.f, 262.f), FVector(3, 3, 30), Kit::Iron, ESurface::Metal);
		M.Spike(FVector(0, 62, 284), FVector(30, 30, 16), Kit::Iron, ESurface::Metal);
		M.Box(FVector(0, 62, 247), FVector(24, 24, 3), Kit::Iron, ESurface::Metal);
		return P;
	}

	FVector LanternLight()
	{
		return FVector(0.f, 62.f, 262.f);
	}

	FProp Fence(const FVector2D& A, const FVector2D& B, const FLinearColor& WoodC)
	{
		FProp P;
		Kit::FMaker M{ P, FRandomStream(static_cast<int32>(A.X * 7 + B.Y * 13)) };
		const FVector2D D = B - A;
		const float Len = D.Size();
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
		const int32 Posts = FMath::Max(1, FMath::RoundToInt(Len / 180.f));
		for (int32 k = 0; k <= Posts; ++k)
		{
			const FVector2D At = A + D * (static_cast<float>(k) / Posts);
			M.Box(FVector(At.X, At.Y, 55.f), FVector(12, 12, 110 + M.R(-6.f, 6.f)), WoodC * 0.8f, ESurface::Wood, true, FRotator(0, Yaw + M.R(-4.f, 4.f), M.R(-2.f, 2.f)));
		}
		const FVector2D Mid = (A + B) * 0.5f;
		for (float Z : { 45.f, 88.f }) M.Box(FVector(Mid.X, Mid.Y, Z), FVector(Len, 6, 10), WoodC, ESurface::Wood, false, FRotator(M.R(-1.f, 1.f), Yaw, 0));
		return P;
	}

	FProp Tree(bool bConifer, float S, int32 Seed)
	{
		FProp P;
		Kit::FMaker M{ P, FRandomStream(Seed) };
		P.HalfDepth = 40.f * S; P.HalfWidth = 40.f * S; P.bBlocks = true;
		const FLinearColor Bark(0.2f, 0.14f, 0.09f);
		if (bConifer)
		{
			M.Cyl(FVector(0, 0, 160.f * S), 42.f * S, 320.f * S, Bark, ESurface::Wood, true);
			const FLinearColor Needles(0.07f, 0.2f, 0.09f);
			for (int32 k = 0; k < 4; ++k)
			{
				const float W = (300.f - k * 60.f) * S, Hh = (260.f - k * 30.f) * S;
				M.Spike(FVector(M.R(-6.f, 6.f), M.R(-6.f, 6.f), (230.f + k * 140.f) * S), FVector(W, W, Hh), Needles * (0.9f + 0.08f * k), ESurface::Plain, FRotator(M.R(-4.f, 4.f), 0, M.R(-4.f, 4.f)));
			}
		}
		else
		{
			M.Cyl(FVector(0, 0, 120.f * S), 50.f * S, 240.f * S, Bark, ESurface::Wood, true);
			M.Cyl(FVector(0, 0, 18.f * S), 80.f * S, 36.f * S, Bark, ESurface::Wood);                                   // root flare
			for (int32 k = 0; k < 3; ++k)                                                                              // boughs
			{
				const float A = k * 120.f + M.R(-20.f, 20.f);
				const FVector Out(FMath::Cos(FMath::DegreesToRadians(A)), FMath::Sin(FMath::DegreesToRadians(A)), 0.f);
				M.Cyl(Out * 45.f * S + FVector(0, 0, 290.f * S), 26.f * S, 150.f * S, Bark, ESurface::Wood, false, FRotator(-35, A, 0));
			}
			const FLinearColor Leaf1(0.13f, 0.27f, 0.08f), Leaf2(0.17f, 0.33f, 0.1f);
			for (int32 k = 0; k < 7; ++k)
			{
				const float A = M.R(0.f, 360.f), D = k == 0 ? 0.f : M.R(60.f, 130.f) * S;
				const float Rr = (k == 0 ? 230.f : M.R(130.f, 190.f)) * S;
				M.Ball(FVector(FMath::Cos(FMath::DegreesToRadians(A)) * D, FMath::Sin(FMath::DegreesToRadians(A)) * D, (k == 0 ? 420.f : M.R(330.f, 470.f)) * S),
					FVector(Rr, Rr, Rr * 0.8f), (k & 1) ? Leaf1 : Leaf2, ESurface::Plain);
			}
		}
		return P;
	}

	FProp Boat()
	{
		FProp P;
		Kit::FMaker M{ P, FRandomStream(9) };
		P.HalfDepth = 70.f; P.HalfWidth = 170.f;
		const FLinearColor Hull(0.3f, 0.2f, 0.12f);
		M.Box(FVector(0, 0, 8), FVector(110, 280, 12), Hull, ESurface::Wood);
		for (float Side : { -1.f, 1.f })
		{
			M.Box(FVector(Side * 62.f, 0, 32), FVector(8, 290, 52), Hull, ESurface::Wood, false, FRotator(-Side * 22.f, 0, 0));   // sides flaring outward
			M.Box(FVector(Side * 70.f, 0, 58), FVector(10, 292, 6), Hull * 0.7f, ESurface::Wood);                   // gunwale
			for (float End : { -1.f, 1.f })
				M.Box(FVector(Side * 34.f, End * 160.f, 32), FVector(8, 80, 52), Hull, ESurface::Wood, false, FRotator(-Side * 15.f, -Side * End * 38.f, 0));   // bow and stern
		}
		for (float Y : { -70.f, 50.f }) M.Box(FVector(0, Y, 40), FVector(130, 26, 5), Hull * 1.1f, ESurface::Wood);   // thwarts
		for (float Side : { -1.f, 1.f }) M.Cyl(FVector(Side * 40.f, 0, 50), 5.f, 260.f, FLinearColor(0.4f, 0.28f, 0.15f), ESurface::Wood, false, FRotator(0, Side * 8.f, 90));   // oars
		return P;
	}

	FProp Forge()
	{
		FProp P;
		Kit::FMaker M{ P, FRandomStream(11) };
		P.HalfDepth = 130.f; P.HalfWidth = 140.f; P.bBlocks = true;
		const FLinearColor Brick(0.32f, 0.18f, 0.12f), Soot(0.07f, 0.06f, 0.06f);
		M.Box(FVector(0, 0, 45), FVector(270, 230, 90), Brick, ESurface::Brick, true);                              // hearth
		M.Box(FVector(0, 0, 92), FVector(200, 160, 6), Soot, ESurface::Stone);
		M.Ball(FVector(0, 0, 98), FVector(150, 110, 40), FLinearColor(1.f, 0.42f, 0.06f), ESurface::Flame);           // the fire bed
		for (int32 k = 0; k < 6; ++k)   // tongues of flame licking up from it, and sparks
		{
			const float H = M.R(28.f, 60.f);
			M.Spike(FVector(M.R(-50.f, 50.f), M.R(-35.f, 35.f), 108.f + H * 0.5f), FVector(H * 0.45f, H * 0.45f, H), FLinearColor(1.f, 0.55f, 0.15f), ESurface::Flame);
		}
		for (int32 k = 0; k < 5; ++k) M.Ball(FVector(M.R(-30.f, 30.f), M.R(-20.f, 20.f), 150.f), FVector(2.4f), FLinearColor(1.f, 0.6f, 0.2f), ESurface::Flame);
		for (int32 k = 0; k < 8; ++k) M.Ball(FVector(M.R(-80.f, 80.f), M.R(-55.f, 55.f), 104.f), FVector(M.R(16.f, 28.f)), Soot, ESurface::Stone);   // coals
		M.Box(FVector(0, -40, 270), FVector(250, 150, 70), Brick * 0.9f, ESurface::Brick);                           // hood
		M.Box(FVector(0, -40, 335), FVector(150, 100, 70), Brick * 0.9f, ESurface::Brick);
		M.Box(FVector(0, -40, 540), FVector(90, 80, 360), Brick, ESurface::Brick, true);                              // chimney
		for (float X : { -110.f, 110.f }) M.Box(FVector(X, -80, 180), FVector(26, 26, 180), Brick, ESurface::Brick, true);   // hood piers
		// Bellows at the side, a quench tub in front.
		M.Box(FVector(175, -20, 70), FVector(80, 50, 30), Kit::Wood, ESurface::Wood, false, FRotator(0, 0, 8));
		M.Box(FVector(175, -20, 78), FVector(78, 46, 4), FLinearColor(0.25f, 0.16f, 0.1f), ESurface::Leather, false, FRotator(0, 0, 8));
		M.Spike(FVector(130, -20, 70), FVector(20, 20, 40), Kit::Iron, ESurface::Metal, FRotator(90, 0, 0));   // the nozzle, pointing into the fire (-X)
		M.Cyl(FVector(-180, 110, 30), 80.f, 60.f, Kit::Wood, ESurface::Wood, true);
		M.Cyl(FVector(-180, 110, 61), 70.f, 2.f, FLinearColor(0.03f, 0.05f, 0.06f), ESurface::Plain);
		for (float Z : { 12.f, 48.f }) M.Cyl(FVector(-180, 110, Z), 83.f, 5.f, Kit::Iron, ESurface::Metal);
		return P;
	}

	FProp Path(const FVector2D& A, const FVector2D& B, float Width)
	{
		FProp P;
		Kit::FMaker M{ P, FRandomStream(static_cast<int32>(A.X + B.Y)) };
		const FVector2D D = B - A, Mid = (A + B) * 0.5f;
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
		M.Box(FVector(Mid.X, Mid.Y, 1.5f), FVector(D.Size(), Width, 2.f), FLinearColor(0.3f, 0.24f, 0.16f), ESurface::Earth, false, FRotator(0, Yaw, 0));
		return P;
	}

	FProp HangingSign(const FLinearColor& Board, ESign Emblem)
	{
		FProp P;
		Kit::FMaker M{ P, FRandomStream(13) };
		P.HalfDepth = 10.f; P.HalfWidth = 50.f;
		// The arm, a brace under it, a scroll at its end, and the rings the board hangs from.
		M.Box(FVector(0, 62, 0), FVector(7, 124, 7), Kit::Iron, ESurface::Metal);
		M.Box(FVector(0, 22, -26), FVector(5, 56, 5), Kit::Iron, ESurface::Metal, false, FRotator(0, 0, -42));
		M.Ball(FVector(0, 124, 0), FVector(8, 12, 12), Kit::Iron, ESurface::Metal);
		for (float Y : { 30.f, 94.f }) M.Box(FVector(0, Y, -14), FVector(2, 2, 24), Kit::Iron, ESurface::Metal);
		// The board in a dark frame, with a carved notch at the top corners.
		const FVector Mid(0, 62, -62);
		M.Box(Mid, FVector(7, 100, 74), Kit::DarkWood, ESurface::Wood);
		M.Box(Mid, FVector(8, 90, 64), Board, ESurface::Wood);
		// The emblem, carved standing proud on both faces.
		for (const float Face : { -1.f, 1.f })
		{
			const float X = Face * 5.f;
			switch (Emblem)
			{
			case ESign::Tankard:
			{
				const FLinearColor Pewter(0.62f, 0.6f, 0.56f), Ale(0.85f, 0.6f, 0.2f), Foam(0.92f, 0.9f, 0.82f);
				M.Box(Mid + FVector(X, -4, -4), FVector(3, 30, 38), Pewter, ESurface::Metal);                    // the mug
				M.Box(Mid + FVector(X, -4, -2), FVector(3.4f, 22, 30), Ale, ESurface::Plain);                     // the ale in it
				M.Box(Mid + FVector(X, 16, -2), FVector(3, 8, 24), Pewter, ESurface::Metal);                      // the handle
				M.Ball(Mid + FVector(X, -4, 17), FVector(3.6f, 36, 14), Foam, ESurface::Cloth);                   // the head of foam
				break;
			}
			case ESign::Anvil:
			{
				const FLinearColor Steel(0.32f, 0.33f, 0.36f), Haft(0.45f, 0.3f, 0.16f);
				M.Box(Mid + FVector(X, -4, -20), FVector(3, 26, 8), Steel, ESurface::Metal);                      // foot
				M.Box(Mid + FVector(X, -4, -12), FVector(3, 12, 10), Steel, ESurface::Metal);                     // waist
				M.Box(Mid + FVector(X, -2, -2), FVector(3, 44, 10), Steel, ESurface::Metal);                      // face
				M.Spike(Mid + FVector(X, -30, -2), FVector(3, 10, 14), Steel, ESurface::Metal, FRotator(0, 0, -90));   // horn, pointing out
				M.Box(Mid + FVector(X, 8, 18), FVector(3, 5, 34), Haft, ESurface::Wood, false, FRotator(0, 0, 35));   // a hammer laid across
				M.Box(Mid + FVector(X, 16, 30), FVector(3.4f, 18, 9), Steel, ESurface::Metal, false, FRotator(0, 0, 35));
				break;
			}
			case ESign::CoinPurse:
			{
				const FLinearColor Leather(0.42f, 0.27f, 0.14f), Gold(0.95f, 0.72f, 0.22f);
				M.Ball(Mid + FVector(X, -6, -6), FVector(3.4f, 38, 34), Leather, ESurface::Leather);              // the purse
				M.Box(Mid + FVector(X, -6, 12), FVector(3.6f, 16, 6), Leather * 0.7f, ESurface::Leather);         // tied at the neck
				M.Ball(Mid + FVector(X, -6, 18), FVector(3.4f, 14, 8), Leather, ESurface::Leather);
				for (int32 k = 0; k < 3; ++k) M.Add(EShape::Cylinder, Mid + FVector(X, 18.f + k * 3.f, -18.f + k * 9.f), FVector(10, 10, 2.5f), Gold, ESurface::Metal, false, FRotator(90, 0, 0));   // coins spilling
				break;
			}
			default:   // Coins: a stack and one standing on edge
			{
				const FLinearColor Gold(0.95f, 0.72f, 0.22f);
				for (int32 k = 0; k < 4; ++k) M.Box(Mid + FVector(X, -14, -20.f + k * 7.f), FVector(3, 24, 6), Gold * (k % 2 ? 0.9f : 1.f), ESurface::Metal);
				M.Add(EShape::Cylinder, Mid + FVector(X, 14, -4), FVector(30, 30, 3), Gold, ESurface::Metal, false, FRotator(90, 0, 0));
				M.Add(EShape::Cylinder, Mid + FVector(X * 1.15f, 14, -4), FVector(18, 18, 3), Gold * 0.8f, ESurface::Metal, false, FRotator(90, 0, 0));
				break;
			}
			}
		}
		return P;
	}
}
