#include "DelveKeys.h"

namespace
{
	using FPiece = TArray<FVector2D>;

	struct FKeyBuilder
	{
		TArray<FPiece> Pieces;

		void Add(FPiece P)
		{
			// Every piece counter-clockwise.
			double A = 0.0;
			for (int32 i = 0; i < P.Num(); ++i)
			{
				const FVector2D& P1 = P[i];
				const FVector2D& P2 = P[(i + 1) % P.Num()];
				A += P1.X * P2.Y - P2.X * P1.Y;
			}
			if (A < 0.0)
			{
				for (int32 i = 0, j = P.Num() - 1; i < j; ++i, --j) P.Swap(i, j);
			}
			if (FMath::Abs(A) > 1e-4) Pieces.Add(P);
		}

		void Rect(double X0, double Y0, double X1, double Y1)
		{
			Add({ FVector2D(X0, Y0), FVector2D(X1, Y0), FVector2D(X1, Y1), FVector2D(X0, Y1) });
		}

		/** A bar from A to B, Width wide. */
		void Bar(const FVector2D& A, const FVector2D& B, double Width)
		{
			const FVector2D D = (B - A).GetSafeNormal();
			const FVector2D N(-D.Y * Width * 0.5, D.X * Width * 0.5);
			Add({ A - N, B - N, B + N, A + N });
		}

		void Disc(const FVector2D& C, double R, int32 Sides = 12)
		{
			FPiece P;
			for (int32 i = 0; i < Sides; ++i)
			{
				const double A = 2.0 * PI * i / Sides;
				P.Add(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R);
			}
			Add(P);
		}

		/** An arc of a ring, as quads. Angles in degrees. */
		void Band(const FVector2D& C, double R, double Thick, double A0, double A1, int32 Segments = 0)
		{
			const int32 N = Segments > 0 ? Segments : FMath::Max(4, FMath::RoundToInt(FMath::Abs(A1 - A0) / 15.0));
			const double RIn = R - Thick * 0.5, ROut = R + Thick * 0.5;
			for (int32 i = 0; i < N; ++i)
			{
				const double T0 = FMath::DegreesToRadians(A0 + (A1 - A0) * i / N);
				const double T1 = FMath::DegreesToRadians(A0 + (A1 - A0) * (i + 1) / N);
				const FVector2D U0(FMath::Cos(T0), FMath::Sin(T0)), U1(FMath::Cos(T1), FMath::Sin(T1));
				Add({ C + U0 * RIn, C + U0 * ROut, C + U1 * ROut, C + U1 * RIn });
			}
		}

		void Ring(const FVector2D& C, double R, double Thick) { Band(C, R, Thick, 0.0, 360.0, 24); }

		/** A band along a curve (points in order), Thick wide. */
		void Stroke(const TArray<FVector2D>& Curve, double Thick, bool bClosed)
		{
			const int32 N = Curve.Num();
			auto Normal = [&](int32 i)
			{
				const FVector2D Prev = Curve[bClosed ? (i + N - 1) % N : FMath::Max(0, i - 1)];
				const FVector2D Next = Curve[bClosed ? (i + 1) % N : FMath::Min(N - 1, i + 1)];
				const FVector2D D = (Next - Prev).GetSafeNormal();
				return FVector2D(-D.Y, D.X) * (Thick * 0.5);
			};
			const int32 Last = bClosed ? N : N - 1;
			for (int32 i = 0; i < Last; ++i)
			{
				const int32 j = (i + 1) % N;
				// Two triangles rather than a quad: at a sharp bend (the dip of a heart) a quad can twist.
				Add({ Curve[i] - Normal(i), Curve[j] - Normal(j), Curve[j] + Normal(j) });
				Add({ Curve[i] - Normal(i), Curve[j] + Normal(j), Curve[i] + Normal(i) });
			}
		}

		/** A wedge: a filled triangle. */
		void Tri(const FVector2D& A, const FVector2D& B, const FVector2D& C) { Add({ A, B, C }); }
	};

	struct FDesign
	{
		const TCHAR* Name;
		double Shank;          // shank length
		double BitW, BitH;     // bit size
		TArray<FVector4> Bit;  // ward pieces: (u0, u1, v0, v1) across the bit's width and down its depth
		TArray<FVector> Collars;   // (x along the shank, half height, width)
	};

	const TArray<FDesign>& Designs()
	{
		static const TArray<FDesign> List =
		{
			{ TEXT("Trefoil"),    23.0, 3.8, 4.4, { FVector4(0, 1, 0, 0.45), FVector4(0, 0.3, 0.45, 1), FVector4(0.7, 1, 0.45, 1) },               { FVector(1.4, 1.6, 0.9), FVector(17.0, 1.25, 0.6) } },
			{ TEXT("Quatrefoil"), 25.0, 4.2, 4.0, { FVector4(0, 1, 0, 0.3), FVector4(0, 0.2, 0.3, 1), FVector4(0.4, 0.6, 0.3, 0.8), FVector4(0.8, 1, 0.3, 1) }, { FVector(1.2, 1.4, 0.7), FVector(2.6, 1.7, 0.7) } },
			{ TEXT("Heart"),      22.0, 3.4, 4.6, { FVector4(0, 1, 0, 0.25), FVector4(0, 0.75, 0.25, 0.5), FVector4(0, 0.5, 0.5, 0.75), FVector4(0, 0.25, 0.75, 1) }, { FVector(1.6, 1.5, 1.0) } },
			{ TEXT("Crown"),      24.0, 4.4, 4.2, { FVector4(0, 1, 0, 0.35), FVector4(0, 1, 0.58, 1), FVector4(0.78, 1, 0.35, 0.58) },             { FVector(1.3, 1.9, 0.8), FVector(3.0, 1.4, 0.6), FVector(15.0, 1.3, 0.6) } },
			{ TEXT("Fleur"),      26.0, 4.0, 4.8, { FVector4(0, 1, 0, 0.5), FVector4(0, 0.25, 0.5, 1), FVector4(0.5, 1, 0.5, 0.75) },               { FVector(1.5, 1.5, 1.2) } },
			{ TEXT("Twin-Loop"),  23.0, 3.6, 4.0, { FVector4(0, 0.35, 0, 1), FVector4(0.35, 1, 0.7, 1), FVector4(0.6, 1, 0, 0.32) },               { FVector(1.2, 1.3, 0.6), FVector(2.4, 1.3, 0.6), FVector(3.6, 1.3, 0.6) } },
			{ TEXT("Gothic"),     25.0, 4.0, 4.4, { FVector4(0, 1, 0, 0.3), FVector4(0.35, 0.65, 0.3, 1), FVector4(0, 1, 0.6, 0.76) },              { FVector(1.4, 1.8, 1.1), FVector(16.0, 1.2, 0.5) } },
			{ TEXT("Sunwheel"),   24.0, 4.2, 4.6, { FVector4(0, 1, 0, 0.4), FVector4(0, 0.45, 0.4, 1), FVector4(0.6, 1, 0.4, 0.85), FVector4(0.6, 0.8, 0.85, 1) }, { FVector(1.3, 1.6, 0.8) } },
		};
		return List;
	}

	void BuildBow(FKeyBuilder& K, int32 Design)
	{
		const double T = 0.95;   // the iron's width
		switch (Design)
		{
		case 0: // Trefoil: three rings round a boss
		{
			const FVector2D C(-6.0, 0.0);
			for (const double A : { 180.0, 60.0, -60.0 })
			{
				const double Rad = FMath::DegreesToRadians(A);
				K.Ring(C + FVector2D(FMath::Cos(Rad), FMath::Sin(Rad)) * 2.9, 2.5, T);
			}
			K.Disc(C, 1.2);
			K.Rect(-2.2, -0.75, 0.2, 0.75);    // neck
			break;
		}
		case 1: // Quatrefoil: four rings and a diamond
		{
			const FVector2D C(-6.2, 0.0);
			for (int32 i = 0; i < 4; ++i)
			{
				const double Rad = FMath::DegreesToRadians(90.0 * i);
				K.Ring(C + FVector2D(FMath::Cos(Rad), FMath::Sin(Rad)) * 2.7, 2.2, T * 0.9);
			}
			K.Add({ C + FVector2D(-1.4, 0.0), C + FVector2D(0.0, -1.4), C + FVector2D(1.4, 0.0), C + FVector2D(0.0, 1.4) });
			K.Rect(-3.0, -0.75, 0.2, 0.75);
			break;
		}
		case 2: // Heart, pointing at the shank
		{
			TArray<FVector2D> Curve;
			for (int32 i = 0; i < 40; ++i)
			{
				const double S = 2.0 * PI * i / 40.0;
				const double X = 16.0 * FMath::Pow(FMath::Sin(S), 3.0);
				const double Y = 13.0 * FMath::Cos(S) - 5.0 * FMath::Cos(2 * S) - 2.0 * FMath::Cos(3 * S) - FMath::Cos(4 * S);
				// Turn it so the point faces +X, and size it.
				Curve.Add(FVector2D(-Y * 0.34 - 5.6, X * 0.34));
			}
			K.Stroke(Curve, T * 1.05, true);
			K.Disc(FVector2D(-6.4, 0.0), 0.9, 10);
			K.Rect(-1.2, -0.75, 0.2, 0.75);
			break;
		}
		case 3: // Crown: a ring with three spikes and pearls at the far end
		{
			const FVector2D C(-5.6, 0.0);
			K.Ring(C, 4.0, T);
			for (const double A : { 145.0, 180.0, 215.0 })
			{
				const double Rad = FMath::DegreesToRadians(A);
				const FVector2D Dir(FMath::Cos(Rad), FMath::Sin(Rad));
				const FVector2D Side(-Dir.Y, Dir.X);
				const FVector2D Base = C + Dir * 4.2;
				const FVector2D Tip = C + Dir * (A == 180.0 ? 7.2 : 6.3);
				K.Tri(Base - Side * 0.9, Tip, Base + Side * 0.9);
				K.Disc(Tip, 0.55, 8);
			}
			K.Bar(C + FVector2D(0.0, -4.0), C + FVector2D(0.0, 4.0), 0.7);   // a band across the ring
			K.Rect(-1.8, -0.75, 0.2, 0.75);
			break;
		}
		case 4: // Fleur-de-lis
		{
			// The centre petal: a pointed teardrop outline.
			TArray<FVector2D> Petal;
			for (int32 i = 0; i <= 20; ++i)
			{
				const double S = PI * i / 20.0;
				const double R = FMath::Sin(S) * 2.2;
				Petal.Add(FVector2D(-2.2 - 8.0 * i / 20.0, R));
			}
			for (int32 i = 19; i >= 1; --i)
			{
				const double S = PI * i / 20.0;
				Petal.Add(FVector2D(-2.2 - 8.0 * i / 20.0, -FMath::Sin(S) * 2.2));
			}
			K.Stroke(Petal, T * 0.9, true);
			// Two side petals: out from the band, sweeping away from the shank, then curling back towards
			// it and ending in a little scroll.
			for (const double Side : { 1.0, -1.0 })
			{
				const FVector2D P0(-4.4, Side * 1.6), P1(-9.6, Side * 2.6), P2(-8.4, Side * 6.6), P3(-2.6, Side * 5.0);
				TArray<FVector2D> Curl;
				for (int32 i = 0; i <= 16; ++i)
				{
					const double U = i / 16.0, M = 1.0 - U;
					Curl.Add(P0 * (M * M * M) + P1 * (3 * M * M * U) + P2 * (3 * M * U * U) + P3 * (U * U * U));
				}
				K.Stroke(Curl, T * 0.85, false);
				K.Band(FVector2D(-2.6, Side * 4.0), 1.0, T * 0.7, Side > 0 ? -90.0 : -270.0, Side > 0 ? 160.0 : -20.0);   // the scroll
			}
			K.Rect(-4.6, -3.2, -3.4, 3.2);     // the band that binds the petals
			K.Rect(-2.4, -0.75, 0.2, 0.75);
			break;
		}
		case 5: // Twin loops: a large ring and a small one beyond it, and a pearl
		{
			K.Ring(FVector2D(-4.4, 0.0), 3.4, T);
			K.Ring(FVector2D(-10.0, 0.0), 2.1, T * 0.85);
			K.Disc(FVector2D(-12.9, 0.0), 0.7, 8);
			K.Rect(-1.2, -0.75, 0.2, 0.75);
			break;
		}
		case 6: // Gothic: a lancet arch with a cross inside
		{
			const double BaseX = -1.4, ApexX = -12.0, HalfW = 4.0;
			for (const double Side : { 1.0, -1.0 })
			{
				// Each side is an arc from the base corner to the apex.
				TArray<FVector2D> Arc;
				for (int32 i = 0; i <= 12; ++i)
				{
					const double S = i / 12.0;
					const double X = FMath::Lerp(BaseX, ApexX, S);
					const double Y = Side * HalfW * FMath::Sqrt(FMath::Max(0.0, 1.0 - S * S));
					Arc.Add(FVector2D(X, Y));
				}
				K.Stroke(Arc, T, false);
			}
			K.Rect(BaseX - T * 0.5, -HalfW - T * 0.5, BaseX + T * 0.5, HalfW + T * 0.5);   // the sill
			K.Bar(FVector2D(BaseX, 0.0), FVector2D(-9.5, 0.0), 0.7);                      // the cross
			K.Bar(FVector2D(-5.6, -3.0), FVector2D(-5.6, 3.0), 0.7);
			K.Rect(-1.4, -0.75, 0.2, 0.75);
			break;
		}
		default: // Sunwheel: a ring with spokes, a hub and rays
		{
			const FVector2D C(-6.0, 0.0);
			K.Ring(C, 4.4, T);
			for (int32 i = 0; i < 8; ++i)
			{
				const double Rad = FMath::DegreesToRadians(22.5 + 45.0 * i);
				const FVector2D Dir(FMath::Cos(Rad), FMath::Sin(Rad));
				K.Bar(C + Dir * 1.1, C + Dir * 4.1, 0.5);
				const FVector2D Side(-Dir.Y, Dir.X);
				if (Dir.X < 0.6)   // rays round the rim, but not where it meets the shank
				{
					K.Tri(C + Dir * 4.8 - Side * 0.6, C + Dir * 6.4, C + Dir * 4.8 + Side * 0.6);
				}
			}
			K.Disc(C, 1.3);
			K.Rect(-1.8, -0.75, 0.2, 0.75);
			break;
		}
		}
	}

	TArray<TArray<FVector2D>> BuildKey(int32 Design)
	{
		const FDesign& D = Designs()[Design];
		FKeyBuilder K;
		BuildBow(K, Design);
		// The shank, ending in a rounded pin.
		K.Rect(0.0, -0.75, D.Shank, 0.75);
		K.Disc(FVector2D(D.Shank, 0.0), 0.75, 8);
		for (const FVector& C : D.Collars)
		{
			K.Rect(C.X - C.Z * 0.5, -C.Y, C.X + C.Z * 0.5, C.Y);
		}
		// The bit, hanging under the end of the shank.
		const double X0 = D.Shank - D.BitW - 0.5, Y0 = -0.75;
		for (const FVector4& W : D.Bit)
		{
			K.Rect(X0 + W.X * D.BitW, Y0 - W.W * D.BitH, X0 + W.Y * D.BitW, Y0 - W.Z * D.BitH);
		}
		// Centre it on the middle of the shank.
		double MinX = 1e9, MaxX = -1e9;
		for (const FPiece& P : K.Pieces) for (const FVector2D& V : P) { MinX = FMath::Min(MinX, V.X); MaxX = FMath::Max(MaxX, V.X); }
		const double Mid = (MinX + MaxX) * 0.5;
		// And scale it to about 40 cm long.
		const double Scale = 40.0 / FMath::Max(1.0, MaxX - MinX);
		for (FPiece& P : K.Pieces) for (FVector2D& V : P) V = FVector2D((V.X - Mid) * Scale, V.Y * Scale);
		return K.Pieces;
	}
}

namespace DelveKeys
{
	const TArray<TArray<FVector2D>>& Silhouette(int32 KeyIndex)
	{
		static TArray<TArray<TArray<FVector2D>>> Cache;
		if (Cache.Num() == 0)
		{
			for (int32 d = 0; d < NumDesigns; ++d) Cache.Add(BuildKey(d));
		}
		return Cache[FMath::Abs(KeyIndex) % NumDesigns];
	}

	const TCHAR* DesignName(int32 KeyIndex)
	{
		return Designs()[FMath::Abs(KeyIndex) % NumDesigns].Name;
	}

	FBox2D Bounds(int32 KeyIndex)
	{
		FBox2D Box(ForceInit);
		for (const TArray<FVector2D>& P : Silhouette(KeyIndex)) for (const FVector2D& V : P) Box += V;
		return Box;
	}

	void BuildSolid(int32 KeyIndex, float Scale, float Thickness, TArray<FVector>& V, TArray<int32>& T, TArray<FVector>& N)
	{
		V.Reset(); T.Reset(); N.Reset();
		const float H = Thickness * 0.5f;
		auto Face = [&](const TArray<FVector>& Corners, const FVector& Normal)
		{
			const int32 Base = V.Num();
			for (const FVector& C : Corners) { V.Add(C); N.Add(Normal); }
			for (int32 i = 1; i + 1 < Corners.Num(); ++i)
			{
				T.Add(Base); T.Add(Base + i); T.Add(Base + i + 1);       // both windings
				T.Add(Base); T.Add(Base + i + 1); T.Add(Base + i);
			}
		};
		for (const TArray<FVector2D>& P : Silhouette(KeyIndex))
		{
			TArray<FVector> Top, Bottom;
			for (const FVector2D& Q : P)
			{
				Top.Add(FVector(Q.X * Scale, Q.Y * Scale, H));
				Bottom.Add(FVector(Q.X * Scale, Q.Y * Scale, -H));
			}
			Face(Top, FVector(0.f, 0.f, 1.f));
			Face(Bottom, FVector(0.f, 0.f, -1.f));
			for (int32 i = 0; i < P.Num(); ++i)
			{
				const int32 j = (i + 1) % P.Num();
				const FVector2D E = (P[j] - P[i]).GetSafeNormal();
				Face({ Bottom[i], Bottom[j], Top[j], Top[i] }, FVector(E.Y, -E.X, 0.f));
			}
		}
	}
}
