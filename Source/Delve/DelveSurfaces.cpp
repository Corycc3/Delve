#include "DelveSurfaces.h"
#include "Async/Async.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "UObject/UObjectGlobals.h"
#include "Materials/MaterialInterface.h"

namespace DelveSurfaces::Paint
{
	// ---- Seamless noise: value noise on a lattice that wraps, so every texture tiles.

	float Hash(int32 X, int32 Y, uint32 Seed)
	{
		uint32 H = static_cast<uint32>(X) * 374761393u + static_cast<uint32>(Y) * 668265263u + Seed * 2246822519u;
		H = (H ^ (H >> 13)) * 1274126177u;
		H ^= H >> 16;
		return (H & 0xFFFFFF) / static_cast<float>(0x1000000);
	}

	float Smooth(float T)
	{
		return T * T * (3.f - 2.f * T);
	}

	/** Noise at (U, V) in [0, 1): PX x PY lattice cells across the tile, wrapping at the edges. */
	float Value(float U, float V, int32 PX, int32 PY, uint32 Seed)
	{
		const float X = U * PX, Y = V * PY;
		const int32 X0 = FMath::FloorToInt(X), Y0 = FMath::FloorToInt(Y);
		const float FX = Smooth(X - X0), FY = Smooth(Y - Y0);
		auto At = [&](int32 IX, int32 IY) { return Hash(((IX % PX) + PX) % PX, ((IY % PY) + PY) % PY, Seed); };
		const float A = At(X0, Y0), B = At(X0 + 1, Y0), C = At(X0, Y0 + 1), D = At(X0 + 1, Y0 + 1);
		return FMath::Lerp(FMath::Lerp(A, B, FX), FMath::Lerp(C, D, FX), FY);
	}

	/** Fractal noise in [0, 1): each octave doubles the lattice, so it still wraps. */
	float Fbm(float U, float V, int32 PX, int32 PY, int32 Octaves, uint32 Seed)
	{
		float Sum = 0.f, Amp = 0.5f, Norm = 0.f;
		for (int32 o = 0; o < Octaves; ++o)
		{
			Sum += Amp * Value(U, V, PX << o, PY << o, Seed + o * 101u);
			Norm += Amp;
			Amp *= 0.5f;
		}
		return Sum / Norm;
	}

	float Frac(float X)
	{
		return X - FMath::FloorToFloat(X);
	}

	/** Cellular noise, wrapping: distances to the nearest and second-nearest of one jittered point per
	 *  cell (in cell units). F2 - F1 is near zero along the borders between cells: cracks, grain. */
	void Worley(float U, float V, int32 Cells, uint32 Seed, float& OutF1, float& OutF2)
	{
		const float X = U * Cells, Y = V * Cells;
		const int32 CX = FMath::FloorToInt(X), CY = FMath::FloorToInt(Y);
		OutF1 = OutF2 = 9.f;
		for (int32 dy = -1; dy <= 1; ++dy)
		{
			for (int32 dx = -1; dx <= 1; ++dx)
			{
				const int32 IX = CX + dx, IY = CY + dy;
				const int32 WX = ((IX % Cells) + Cells) % Cells, WY = ((IY % Cells) + Cells) % Cells;
				const float PX = IX + 0.1f + 0.8f * Hash(WX, WY, Seed);
				const float PY = IY + 0.1f + 0.8f * Hash(WX, WY, Seed + 7u);
				const float D = FMath::Sqrt(FMath::Square(PX - X) + FMath::Square(PY - Y));
				if (D < OutF1)
				{
					OutF2 = OutF1;
					OutF1 = D;
				}
				else if (D < OutF2)
				{
					OutF2 = D;
				}
			}
		}
	}

	/** Distance to the nearest jittered cell point (cell units) and a 0-1 value belonging to that cell. */
	void WorleyId(float U, float V, int32 Cells, uint32 Seed, float& OutF1, float& OutId)
	{
		const float X = U * Cells, Y = V * Cells;
		const int32 CX = FMath::FloorToInt(X), CY = FMath::FloorToInt(Y);
		OutF1 = 9.f;
		OutId = 0.f;
		for (int32 dy = -1; dy <= 1; ++dy)
		{
			for (int32 dx = -1; dx <= 1; ++dx)
			{
				const int32 IX = CX + dx, IY = CY + dy;
				const int32 WX = ((IX % Cells) + Cells) % Cells, WY = ((IY % Cells) + Cells) % Cells;
				const float D = FMath::Sqrt(FMath::Square(IX + 0.1f + 0.8f * Hash(WX, WY, Seed) - X) + FMath::Square(IY + 0.1f + 0.8f * Hash(WX, WY, Seed + 7u) - Y));
				if (D < OutF1)
				{
					OutF1 = D;
					OutId = Hash(WX, WY, Seed + 13u);
				}
			}
		}
	}

	/** 1 on the border between cells, falling to 0 over Width (in cell units). */
	float CellEdge(float U, float V, int32 Cells, uint32 Seed, float Width)
	{
		float F1, F2;
		Worley(U, V, Cells, Seed, F1, F2);
		return 1.f - FMath::SmoothStep(0.f, Width, F2 - F1);
	}

	struct FTexel
	{
		float Height = 0.5f;
		FLinearColor Tint = FLinearColor(1.f, 1.f, 1.f);   // multiplier on the surface colour
		float Rough = 1.f;                                 // multiplier on the roughness
	};

	/** One texel of a surface's pattern at (U, V) in [0, 1). */
	FTexel Sample(ESurface Surface, float U, float V)
	{
		FTexel T;
		auto Grey = [&T](float M) { T.Tint = FLinearColor(M, M, M); };
		switch (Surface)
		{
		case ESurface::Stone:
		{
			// Rough-hewn rock: broad undulation, a network of fractures (wobbled so they aren't straight),
			// fine pitting and grit.
			const float Big = Fbm(U, V, 4, 4, 5, 11);
			const float WU = U + 0.04f * (Fbm(U, V, 8, 8, 2, 16) - 0.5f), WV = V + 0.04f * (Fbm(U, V, 8, 8, 2, 17) - 0.5f);
			const float Crack = CellEdge(WU, WV, 5, 12, 0.06f) * (0.6f + 0.4f * Fbm(U, V, 6, 6, 2, 18));
			const float Hairline = CellEdge(WU, WV, 13, 19, 0.04f) * 0.35f;
			const float Pits = FMath::Clamp((Fbm(U, V, 32, 32, 2, 13) - 0.68f) * 6.f, 0.f, 1.f);
			const float Grain = Fbm(U, V, 64, 64, 2, 14);
			T.Height = 0.7f * Big - 0.6f * Crack - 0.25f * Hairline - 0.3f * Pits + 0.15f * Grain;
			const float M = 0.86f + 0.34f * (Big - 0.5f) * 2.f * 0.5f - 0.4f * Crack - 0.12f * Hairline - 0.18f * Pits + 0.08f * (Grain - 0.5f);
			const float Hue = (Fbm(U, V, 3, 3, 2, 15) - 0.5f) * 0.08f;
			T.Tint = FLinearColor(M * (1.f + Hue), M, M * (1.f - Hue));
			T.Rough = 1.05f + 0.1f * Crack - 0.1f * (Big - 0.5f);
			break;
		}
		case ESurface::Wood:
		{
			const float Warp = Fbm(U, V, 2, 6, 3, 21);
			const float Rings = Frac(U * 14.f + Warp * 0.7f + 0.15f * Fbm(U, V, 1, 3, 2, 24));
			const float Line = 1.f - FMath::SmoothStep(0.f, 0.12f, Rings) * (1.f - FMath::SmoothStep(0.8f, 1.f, Rings));   // 1 on a ring line
			const float Fibre = Fbm(U, V, 96, 4, 2, 22);
			const float Knot = FMath::Clamp((Fbm(U, V, 3, 3, 2, 23) - 0.72f) * 5.f, 0.f, 1.f);
			T.Height = 0.45f * (1.f - Line) + 0.35f * Fibre - 0.3f * Knot;
			Grey(0.86f - 0.3f * Line + 0.14f * (Fibre - 0.5f) + 0.1f * (Warp - 0.5f) - 0.25f * Knot);
			T.Rough = 1.f + 0.1f * Line;
			break;
		}
		case ESurface::Metal:
		{
			const float Brushed = Fbm(U, V, 2, 128, 2, 31);
			const float Dents = Fbm(U, V, 3, 3, 3, 32);
			// Scratches: thin lines at random angles, wrapping across the tile's edges.
			float Scratch = 0.f;
			for (int32 s = 0; s < 18; ++s)
			{
				const float CX = Hash(s, 0, 33), CY = Hash(s, 1, 33);
				const float A = Hash(s, 2, 33) * PI;
				const float Len = 0.08f + 0.22f * Hash(s, 3, 33);
				float DX = U - CX, DY = V - CY;
				DX -= FMath::RoundToFloat(DX);
				DY -= FMath::RoundToFloat(DY);
				const float Along = DX * FMath::Cos(A) + DY * FMath::Sin(A);
				const float Across = -DX * FMath::Sin(A) + DY * FMath::Cos(A);
				if (FMath::Abs(Along) < Len)
				{
					Scratch = FMath::Max(Scratch, FMath::Clamp(1.f - FMath::Abs(Across) * 900.f, 0.f, 1.f) * (0.5f + 0.5f * Hash(s, 4, 33)));
				}
			}
			T.Height = 0.2f * Brushed + 0.3f * Dents - 0.45f * Scratch;
			Grey(0.95f + 0.08f * (Brushed - 0.5f) * 2.f + 0.06f * (Dents - 0.5f) + 0.08f * Scratch);
			T.Rough = FMath::Max(0.3f, 0.92f + 0.5f * (Fbm(U, V, 4, 4, 3, 34) - 0.5f) - 0.4f * Scratch);
			break;
		}
		case ESurface::Cloth:
		{
			// Plain weave: warp and weft threads passing over and under each other.
			constexpr int32 Threads = 32;
			const int32 IU = FMath::FloorToInt(U * Threads), IV = FMath::FloorToInt(V * Threads);
			const float FU = Frac(U * Threads), FV = Frac(V * Threads);
			const float Warp = FMath::Sqrt(FMath::Max(0.f, FMath::Sin(FU * PI)));
			const float Weft = FMath::Sqrt(FMath::Max(0.f, FMath::Sin(FV * PI)));
			const bool bWarpOver = ((IU + IV) & 1) == 0;
			const float Fuzz = Fbm(U, V, 64, 64, 2, 41);
			T.Height = (bWarpOver ? 0.75f * Warp + 0.2f * Weft : 0.75f * Weft + 0.2f * Warp) + 0.12f * Fuzz;
			const float ThreadDye = Hash(bWarpOver ? IU : IV, bWarpOver ? 0 : 1, 42) - 0.5f;
			Grey(0.88f + 0.16f * (T.Height - 0.5f) + 0.1f * (Fbm(U, V, 4, 4, 3, 43) - 0.5f) + 0.05f * ThreadDye);
			T.Rough = 1.f;
			break;
		}
		case ESurface::Leather:
		{
			float F1, F2;
			Worley(U, V, 28, 51, F1, F2);
			const float Pebble = FMath::SmoothStep(0.f, 0.35f, F2 - F1);   // raised grains with grooves between
			const float WU = U + 0.08f * (Fbm(U, V, 4, 4, 2, 54) - 0.5f);
			const float Crease = CellEdge(WU, V, 3, 52, 0.03f) * 0.45f;
			const float Wear = Fbm(U, V, 4, 4, 4, 53);
			T.Height = 0.35f * Pebble - 0.45f * Crease + 0.2f * Wear;
			Grey(0.86f + 0.2f * (Wear - 0.5f) * 2.f - 0.22f * Crease + 0.06f * (Pebble - 0.5f));
			T.Rough = 1.f + 0.15f * Crease - 0.3f * (Wear - 0.5f);   // worn patches polished
			break;
		}
		case ESurface::Skin:
		{
			const float Pore = FMath::Clamp((Fbm(U, V, 48, 48, 2, 61) - 0.62f) * 5.f, 0.f, 1.f);
			const float Lines = FMath::Square(FMath::Clamp(1.f - FMath::Abs(Fbm(U, V, 6, 12, 3, 62) - 0.5f) * 16.f, 0.f, 1.f)) * 0.5f;
			const float Blotch = (Fbm(U, V, 3, 3, 3, 63) - 0.5f) * 2.f;
			const float Freckle = FMath::Clamp((Fbm(U, V, 20, 20, 2, 64) - 0.74f) * 6.f, 0.f, 1.f);
			T.Height = 0.5f - 0.5f * Pore - 0.3f * Lines + 0.15f * (Fbm(U, V, 16, 16, 3, 65) - 0.5f);
			const float M = 1.f - 0.08f * Pore - 0.1f * Freckle;
			T.Tint = FLinearColor(M * (1.f + 0.08f * Blotch), M * (1.f - 0.02f * Blotch), M * (1.f - 0.05f * Blotch));
			T.Rough = 1.f + 0.25f * Pore - 0.15f * Blotch;
			break;
		}
		case ESurface::Hair:
		{
			const float Strand = Fbm(U, V, 64, 2, 3, 71);
			const float Fine = Fbm(U, V, 128, 4, 2, 72);
			T.Height = 0.6f * Strand + 0.4f * Fine;
			Grey(0.72f + 0.42f * Strand + 0.12f * (Fine - 0.5f));
			T.Rough = 0.9f + 0.25f * (1.f - Strand);
			break;
		}
		case ESurface::Bone:
		{
			const float Pore = FMath::Clamp((Fbm(U, V, 40, 40, 2, 81) - 0.66f) * 5.f, 0.f, 1.f);
			const float Stain = Fbm(U, V, 3, 3, 4, 82);
			const float Crack = FMath::Square(FMath::Clamp(1.f - FMath::Abs(Fbm(U, V, 8, 8, 3, 83) - 0.5f) * 25.f, 0.f, 1.f));
			T.Height = 0.5f - 0.4f * Pore - 0.4f * Crack + 0.2f * (Fbm(U, V, 6, 6, 3, 84) - 0.5f);
			const float M = 1.f - 0.3f * Crack - 0.15f * Pore - 0.2f * FMath::Max(0.f, Stain - 0.45f);
			T.Tint = FLinearColor(M, M * (1.f - 0.06f * Stain), M * (1.f - 0.16f * Stain));   // yellowed where stained
			T.Rough = 1.f + 0.1f * Pore;
			break;
		}
		case ESurface::Brick:
		{
			// Four courses of blocks per repeat, two blocks to a course, every other course staggered.
			const float CV = V * 4.f;
			const int32 Course = FMath::FloorToInt(CV);
			const float FV = Frac(CV);
			const float BU = U * 2.f + ((Course & 1) ? 0.5f : 0.f);
			const int32 Block = ((FMath::FloorToInt(BU) % 2) + 2) % 2;
			const float FU = Frac(BU);
			const float Edge = FMath::Min(FMath::Min(FU, 1.f - FU) * 0.5f, FMath::Min(FV, 1.f - FV) * 0.25f);   // distance to the joint, in repeats
			const float Wear = Fbm(U, V, 16, 16, 3, 91);
			const float Chip = FMath::Clamp((Fbm(U, V, 24, 24, 2, 92) - 0.6f) * 4.f, 0.f, 1.f) * (1.f - FMath::SmoothStep(0.01f, 0.05f, Edge));
			const float Face = FMath::SmoothStep(0.006f, 0.026f, Edge);                      // rounded arrises, mortar sunk between
			const float Mortar = 1.f - FMath::SmoothStep(0.006f, 0.012f, Edge);
			const float BlockTone = (Hash(Block, ((Course % 4) + 4) % 4, 93) - 0.5f) * 0.2f;
			T.Height = 0.7f * Face + 0.2f * Wear - 0.35f * Chip;
			const float M = (0.9f + BlockTone + 0.12f * (Wear - 0.5f)) * (1.f - 0.45f * Mortar) - 0.15f * Chip;
			const float Hue = (Fbm(U, V, 3, 3, 2, 94) - 0.5f) * 0.06f;
			T.Tint = FLinearColor(M * (1.f + Hue), M, M * (1.f - Hue));
			T.Rough = 1.f + 0.12f * Mortar - 0.08f * (Wear - 0.5f);
			break;
		}
		case ESurface::Rock:
		{
			// Natural rock: broad lumps, sharper ridged facets, a few fractures, layered bands, grit.
			const float WU = U + 0.06f * (Fbm(U, V, 3, 3, 3, 106) - 0.5f), WV = V + 0.06f * (Fbm(U, V, 3, 3, 3, 107) - 0.5f);
			const float Big = Fbm(WU, WV, 3, 3, 5, 101);
			const float Ridge = 1.f - FMath::Abs(2.f * Fbm(WU, WV, 6, 6, 3, 102) - 1.f);
			const float Crack = CellEdge(WU, WV, 4, 108, 0.035f) * FMath::Clamp((Fbm(U, V, 3, 3, 2, 109) - 0.45f) * 4.f, 0.f, 1.f);
			const float Strata = 0.5f + 0.5f * FMath::Sin((V * 5.f + 0.5f * Fbm(U, V, 2, 2, 2, 103)) * 2.f * PI);
			const float Grit = Fbm(U, V, 48, 48, 2, 104);
			T.Height = 0.6f * Big + 0.35f * Ridge * Ridge + 0.1f * Strata - 0.5f * Crack + 0.1f * Grit;
			const float M = 0.86f + 0.28f * (Big - 0.5f) + 0.1f * (Ridge - 0.5f) + 0.05f * (Strata - 0.5f) - 0.3f * Crack + 0.06f * (Grit - 0.5f);
			const float Hue = (Fbm(U, V, 2, 2, 2, 105) - 0.5f) * 0.08f;
			T.Tint = FLinearColor(M * (1.f + Hue), M, M * (1.f - Hue * 0.5f));
			T.Rough = 1.05f - 0.08f * (Ridge - 0.5f);
			break;
		}
		case ESurface::Earth:
		{
			float F1, Id;
			WorleyId(U, V, 12, 111, F1, Id);
			const float Pebble = FMath::Clamp(1.f - F1 / (0.18f + 0.22f * Id), 0.f, 1.f) * (Id > 0.55f ? 1.f : 0.f);
			const float Mottle = Fbm(U, V, 4, 4, 4, 113);
			const float Grain = Fbm(U, V, 64, 64, 2, 114);
			T.Height = 0.35f * Mottle + 0.5f * FMath::Sqrt(Pebble) + 0.15f * Grain;
			const float M = 0.82f + 0.3f * (Mottle - 0.5f) + 0.1f * (Grain - 0.5f) + 0.22f * Pebble;
			T.Tint = FLinearColor(M, M * (1.f - 0.04f * Pebble), M * (1.f - 0.08f * (1.f - Pebble)));
			T.Rough = 1.05f - 0.15f * Pebble;
			break;
		}
		case ESurface::Water:
		{
			// Ripples: crossing trains of little waves (whole numbers of waves across the tile, so it
			// tiles), roughened a little.
			const float TwoPi = 2.f * PI;
			const float H = 0.30f * FMath::Sin(TwoPi * (3.f * U + 1.f * V))
				+ 0.25f * FMath::Sin(TwoPi * (-2.f * U + 4.f * V) + 1.3f)
				+ 0.18f * FMath::Sin(TwoPi * (5.f * U - 3.f * V) + 2.1f)
				+ 0.12f * FMath::Sin(TwoPi * (7.f * U + 6.f * V) + 0.4f);
			Grey(1.f);
			T.Height = 0.5f + 0.35f * H + 0.15f * (Fbm(U, V, 8, 8, 3, 307) - 0.5f);
			break;
		}
		case ESurface::Flame:
		{
			// Fire: soft upward streaks, brighter in their cores, no bumps.
			const float Streak = Fbm(U, V, 16, 4, 3, 211);
			Grey(0.85f + 0.3f * Streak);
			T.Height = 0.5f;
			break;
		}
		case ESurface::Scales:
		{
			// Rows of domed, rounded scales, every other row shifted half a scale. V runs up the sides, and
			// like roof tiles each row covers the roots of the row below, so of the scales covering a point
			// the highest row wins and every scale shows its rounded lower edge.
			constexpr int32 Cols = 10, Rows = 14;
			const float X = U * Cols, Y = V * Rows;
			const int32 R0 = FMath::FloorToInt(Y);
			float Best = -1.f, BestD = 1.f, BestId = 0.f;
			for (int32 r = R0 - 1; r <= R0 + 1; ++r)
			{
				const float Shift = (r & 1) ? 0.5f : 0.f;
				const int32 C0 = FMath::FloorToInt(X - Shift);
				for (int32 c = C0 - 1; c <= C0 + 1; ++c)
				{
					const float CX = c + Shift + 0.5f, CY = r + 0.5f;
					const float DX = (X - CX) / 0.64f, DY = (Y - CY) / 0.9f;
					const float D = FMath::Sqrt(DX * DX + DY * DY);
					if (D < 1.f && r > Best)
					{
						Best = static_cast<float>(r);
						BestD = D;
						BestId = Hash(((c % Cols) + Cols) % Cols, ((r % Rows) + Rows) % Rows, 121);
					}
				}
			}
			const float Dome = FMath::Sqrt(FMath::Max(0.f, 1.f - BestD * BestD));
			const float Rim = FMath::SmoothStep(0.72f, 1.f, BestD);
			const float Fleck = Fbm(U, V, 32, 32, 2, 122);
			T.Height = 0.15f + 0.7f * Dome + 0.1f * Fleck;
			const float M = 0.92f + 0.14f * (BestId - 0.5f) - 0.35f * Rim + 0.12f * (Dome - 0.5f) + 0.05f * (Fleck - 0.5f);
			T.Tint = FLinearColor(M, M * (1.f + 0.03f * (BestId - 0.5f)), M);
			T.Rough = 0.85f + 0.3f * Rim;                   // the scale's face shines, the rims are dull
			break;
		}
		case ESurface::Chitin:
		{
			// Hard shell: big plates meeting at thin seams, a sheen that drifts across them, sparse pits and
			// fine growth lines.
			float F1, F2;
			Worley(U, V, 4, 131, F1, F2);
			const float Seam = 1.f - FMath::SmoothStep(0.f, 0.05f, F2 - F1);
			const float Swell = FMath::SmoothStep(0.f, 0.4f, F2 - F1);
			const float Pits = FMath::Clamp((Fbm(U, V, 24, 24, 2, 132) - 0.7f) * 6.f, 0.f, 1.f);
			const float Growth = 0.5f + 0.5f * FMath::Sin((F1 * 9.f + 0.3f * Fbm(U, V, 4, 4, 2, 133)) * 2.f * PI);
			const float Sheen = Fbm(U, V, 3, 3, 3, 134);
			T.Height = 0.35f + 0.35f * Swell - 0.5f * Seam - 0.25f * Pits + 0.02f * Growth;
			Grey(0.95f + 0.16f * (Sheen - 0.5f) - 0.45f * Seam - 0.2f * Pits);
			T.Rough = 0.9f + 0.6f * Seam + 0.5f * Pits - 0.2f * (Sheen - 0.5f);
			break;
		}
		case ESurface::Crystal:
		case ESurface::Gem:
		{
			// Facets: each cell a flat plane tilted its own way (a tone of its own), bright along the edges
			// where facets meet, with faint streaks inside.
			float F1, F2, Id;
			Worley(U, V, 6, 141, F1, F2);
			WorleyId(U, V, 6, 141, F1, Id);
			const float Edge = 1.f - FMath::SmoothStep(0.f, 0.06f, F2 - F1);
			const float Tilt = Hash(FMath::FloorToInt(Id * 997.f), 0, 142);
			const float Streak = Fbm(U, V, 3, 24, 2, 143);
			T.Height = 0.25f + 0.5f * Tilt * (F2 - F1) + 0.25f * Edge;     // planar ramps per facet: crisp normals
			Grey(0.88f + 0.28f * (Tilt - 0.5f) + 0.35f * Edge + 0.1f * (Streak - 0.5f));
			T.Rough = 1.f - 0.4f * Edge;
			break;
		}
		case ESurface::Slime:
		{
			// Wet ooze: slow mottling, little bubbles (raised rings with a dimple) and glossy throughout.
			float F1, Id;
			WorleyId(U, V, 14, 151, F1, Id);
			const float R = 0.12f + 0.2f * Id;
			const float Bubble = (Id > 0.5f) ? FMath::Clamp(1.f - FMath::Abs(F1 - R) / 0.06f, 0.f, 1.f) : 0.f;
			const float Inside = (Id > 0.5f && F1 < R) ? 1.f : 0.f;
			const float Mottle = Fbm(U, V, 3, 3, 4, 152);
			T.Height = 0.4f + 0.25f * Mottle + 0.35f * Bubble - 0.1f * Inside;
			const float M = 0.9f + 0.25f * (Mottle - 0.5f) + 0.25f * Inside + 0.12f * Bubble;
			T.Tint = FLinearColor(M, M * (1.f + 0.06f * (Mottle - 0.5f)), M);
			T.Rough = 0.8f + 0.4f * (1.f - Mottle);
			break;
		}
		case ESurface::Mist:
		{
			// Wisps: long soft streaks hanging downwards (V runs up the sides), slowly mottled; barely any bumps.
			const float Wisp = Fbm(U + 0.1f * Fbm(U, V, 2, 2, 2, 163), V, 10, 2, 4, 161);
			const float Soft = Fbm(U, V, 3, 3, 3, 162);
			T.Height = 0.45f + 0.15f * Wisp;
			Grey(0.75f + 0.55f * (Wisp - 0.5f) * 2.f * 0.5f + 0.2f * (Soft - 0.5f));
			T.Rough = 1.f;
			break;
		}
		case ESurface::Fungus:
		{
			// Spongy flesh: crowded pores, soft lumps and pale flecks.
			float F1, F2;
			Worley(U, V, 24, 171, F1, F2);
			const float Pore = 1.f - FMath::SmoothStep(0.05f, 0.3f, F1);
			const float Lump = Fbm(U, V, 5, 5, 3, 172);
			const float Fleck = FMath::Clamp((Fbm(U, V, 28, 28, 2, 173) - 0.7f) * 6.f, 0.f, 1.f);
			T.Height = 0.55f + 0.3f * Lump - 0.45f * Pore;
			const float M = 0.92f + 0.16f * (Lump - 0.5f) - 0.25f * Pore + 0.2f * Fleck;
			T.Tint = FLinearColor(M, M * (1.f - 0.03f * Pore), M * (1.f - 0.06f * Pore));
			T.Rough = 1.f + 0.1f * Pore;
			break;
		}
		case ESurface::Mail:
		{
			// Riveted mail: rows of rings, every other row shifted half a ring, each ring a rounded band
			// with dark gaps through its middle and between the rings.
			constexpr int32 N = 8;
			const float X = U * N, Y = V * N * 1.5f;     // rings a little closer in rows than across
			float Ring = 0.f;
			for (int32 r = FMath::FloorToInt(Y) - 1; r <= FMath::FloorToInt(Y) + 1; ++r)
			{
				const float Shift = (r & 1) ? 0.5f : 0.f;
				for (int32 c = FMath::FloorToInt(X - Shift) - 1; c <= FMath::FloorToInt(X - Shift) + 1; ++c)
				{
					const float DX = X - (c + Shift + 0.5f), DY = (Y - (r + 0.5f)) / 1.5f;
					const float D = FMath::Sqrt(DX * DX + DY * DY);
					Ring = FMath::Max(Ring, FMath::Clamp(1.f - FMath::Abs(D - 0.42f) / 0.13f, 0.f, 1.f));
				}
			}
			const float Band = FMath::Sqrt(Ring);
			const float Rust = Fbm(U, V, 4, 4, 3, 181);
			T.Height = 0.1f + 0.8f * Band;
			Grey((0.5f + 0.7f * Band) * (0.95f + 0.1f * (Rust - 0.5f)));
			T.Rough = 1.15f - 0.35f * Band;
			break;
		}
		case ESurface::Iron:
		{
			// Hammered iron: shallow dishes left by the hammer (each blow its own depth), dark forge scale
			// in patches, a few file marks, and dull all over.
			float F1, F2, Id;
			Worley(U, V, 9, 191, F1, F2);
			WorleyId(U, V, 9, 191, F1, Id);
			const float Dish = FMath::SmoothStep(0.f, 0.75f, F1) * (0.6f + 0.8f * Id);   // soft-edged dishes
			const float Ridge = 1.f - FMath::SmoothStep(0.f, 0.08f, F2 - F1);
			const float Scale = FMath::Clamp((Fbm(U, V, 5, 5, 4, 192) - 0.52f) * 3.f, 0.f, 1.f);
			const float File = Fbm(U, V, 2, 96, 2, 193);
			T.Height = 0.3f + 0.55f * Dish + 0.03f * Ridge + 0.06f * File;
			Grey(1.05f - 0.45f * Scale + 0.12f * (Dish - 0.3f) + 0.04f * (File - 0.5f));
			T.Rough = 0.85f + 0.35f * Scale - 0.1f * Ridge;
			break;
		}
		default:   // Plain
		{
			T.Height = 0.5f + 0.15f * (Fbm(U, V, 4, 4, 4, 1) - 0.5f);
			Grey(1.f + 0.06f * (Fbm(U, V, 8, 8, 3, 2) - 0.5f) * 2.f);
			T.Rough = 1.f + 0.15f * (Fbm(U, V, 6, 6, 3, 3) - 0.5f) * 2.f;
			break;
		}
		}
		return T;
	}

	float NormalSlope(ESurface Surface)
	{
		switch (Surface)
		{
		case ESurface::Stone: return 6.f;
		case ESurface::Wood: return 3.f;
		case ESurface::Metal: return 2.f;
		case ESurface::Cloth: return 4.f;
		case ESurface::Leather: return 4.f;
		case ESurface::Skin: return 2.5f;
		case ESurface::Hair: return 4.f;
		case ESurface::Bone: return 3.f;
		case ESurface::Brick: return 6.f;
		case ESurface::Rock: return 6.f;
		case ESurface::Earth: return 4.f;
		case ESurface::Scales: return 3.f;
		case ESurface::Chitin: return 3.f;
		case ESurface::Crystal: return 4.f;
		case ESurface::Slime: return 2.5f;
		case ESurface::Mist: return 1.f;
		case ESurface::Fungus: return 3.f;
		case ESurface::Mail: return 5.f;
		case ESurface::Iron: return 3.f;
		case ESurface::Gem: return 4.f;
		default: return 1.5f;
		}
	}

	uint8 ToByte(float X)
	{
		return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(X * 255.f), 0, 255));
	}

	/** Linear 0-1 to the sRGB curve. */
	float EncodeSRGB(float X)
	{
		X = FMath::Clamp(X, 0.f, 1.f);
		return X <= 0.0031308f ? X * 12.92f : 1.055f * FMath::Pow(X, 1.f / 2.4f) - 0.055f;
	}
}

namespace DelveSurfaces
{
	const FSurfaceInfo& Info(ESurface Surface)
	{
		static const FSurfaceInfo Table[static_cast<int32>(ESurface::Num)] = {
			{ TEXT("Plain"),   0.55f, 0.f, 40.f,  0.6f, false },
			{ TEXT("Stone"),   0.88f, 0.f, 140.f, 1.0f, false },
			{ TEXT("Wood"),    0.72f, 0.f, 70.f,  0.8f, false },
			{ TEXT("Metal"),   0.38f, 1.f, 45.f,  0.7f, false },
			{ TEXT("Cloth"),   0.92f, 0.f, 9.f,   0.9f, false },
			{ TEXT("Leather"), 0.58f, 0.f, 22.f,  0.9f, false },
			{ TEXT("Skin"),    0.5f,  0.f, 8.f,   0.5f, true },
			{ TEXT("Hair"),    0.45f, 0.f, 6.f,   1.0f, false },
			{ TEXT("Bone"),    0.62f, 0.f, 28.f,  0.8f, false },
			{ TEXT("Brick"),   0.85f, 0.f, 120.f, 1.0f, false },
			{ TEXT("Rock"),    0.9f,  0.f, 170.f, 1.0f, false },
			{ TEXT("Earth"),   0.95f, 0.f, 90.f,  0.9f, false },
			{ TEXT("Flame"),   1.0f,  0.f, 30.f,  0.1f, false, 6.f },
			{ TEXT("Water"),   0.05f, 0.f, 400.f, 0.8f, false, 0.f, true },
			{ TEXT("Scales"),  0.5f,  0.f, 80.f,  0.9f, false },
			{ TEXT("Chitin"),  0.18f, 0.f, 90.f,  0.9f, false },
			{ TEXT("Crystal"), 0.07f, 0.f, 100.f,  0.8f, false, 0.25f },
			{ TEXT("Slime"),   0.07f, 0.f, 90.f,  0.8f, false, 0.08f },
			{ TEXT("Mist"),    0.9f,  0.f, 60.f,  0.3f, false, 0.3f },
			{ TEXT("Fungus"),  0.8f,  0.f, 40.f,  0.9f, false },
			{ TEXT("Mail"),    0.45f, 1.f, 16.f,  1.0f, false },
			{ TEXT("Iron"),    0.6f,  1.f, 24.f,  0.9f, false },
			{ TEXT("Gem"),     0.07f, 0.f, 4.f,   0.9f, false, 0.35f },
		};
		return Table[FMath::Clamp(static_cast<int32>(Surface), 0, static_cast<int32>(ESurface::Num) - 1)];
	}

	void PaintDetail(ESurface Surface, int32 Size, TArray<uint8>& OutBGRA)
	{
		OutBGRA.SetNumUninitialized(Size * Size * 4);
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const Paint::FTexel T = Paint::Sample(Surface, (X + 0.5f) / Size, (Y + 0.5f) / Size);
				// Colour multipliers 0-2 are stored as 0-1 linear (x1 = 0.5), then sRGB-encoded so the
				// texture keeps its precision where the eye needs it; the material multiplies by 2.
				const int32 i = (Y * Size + X) * 4;
				OutBGRA[i + 0] = Paint::ToByte(Paint::EncodeSRGB(T.Tint.B * 0.5f));
				OutBGRA[i + 1] = Paint::ToByte(Paint::EncodeSRGB(T.Tint.G * 0.5f));
				OutBGRA[i + 2] = Paint::ToByte(Paint::EncodeSRGB(T.Tint.R * 0.5f));
				OutBGRA[i + 3] = Paint::ToByte(T.Rough * 0.5f);
			}
		}
	}

	void PaintNormal(ESurface Surface, int32 Size, TArray<uint8>& OutBGRA)
	{
		TArray<float> H;
		H.SetNumUninitialized(Size * Size);
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				H[Y * Size + X] = Paint::Sample(Surface, (X + 0.5f) / Size, (Y + 0.5f) / Size).Height;
			}
		}
		const float Slope = Paint::NormalSlope(Surface) * Size / 256.f;
		OutBGRA.SetNumUninitialized(Size * Size * 4);
		auto At = [&](int32 X, int32 Y) { return H[((Y + Size) % Size) * Size + ((X + Size) % Size)]; };
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const float DX = (At(X + 1, Y) - At(X - 1, Y)) * 0.5f * Slope;
				const float DY = (At(X, Y + 1) - At(X, Y - 1)) * 0.5f * Slope;
				const FVector N = FVector(-DX, -DY, 1.f).GetSafeNormal();
				const int32 i = (Y * Size + X) * 4;
				OutBGRA[i + 0] = Paint::ToByte(N.Z * 0.5f + 0.5f);
				OutBGRA[i + 1] = Paint::ToByte(N.Y * 0.5f + 0.5f);
				OutBGRA[i + 2] = Paint::ToByte(N.X * 0.5f + 0.5f);
				OutBGRA[i + 3] = 255;
			}
		}
	}

	void Downsample(const TArray<uint8>& In, int32 Size, bool bNormal, TArray<uint8>& Out)
	{
		const int32 Half = FMath::Max(1, Size / 2);
		Out.SetNumUninitialized(Half * Half * 4);
		for (int32 Y = 0; Y < Half; ++Y)
		{
			for (int32 X = 0; X < Half; ++X)
			{
				float Sum[4] = { 0.f, 0.f, 0.f, 0.f };
				for (int32 dy = 0; dy < 2; ++dy)
				{
					for (int32 dx = 0; dx < 2; ++dx)
					{
						const int32 i = ((FMath::Min(Y * 2 + dy, Size - 1)) * Size + FMath::Min(X * 2 + dx, Size - 1)) * 4;
						for (int32 c = 0; c < 4; ++c)
						{
							Sum[c] += In[i + c] / 255.f;
						}
					}
				}
				for (float& S : Sum)
				{
					S *= 0.25f;
				}
				if (bNormal)
				{
					const FVector N = FVector(Sum[2] * 2.f - 1.f, Sum[1] * 2.f - 1.f, Sum[0] * 2.f - 1.f).GetSafeNormal();
					Sum[2] = N.X * 0.5f + 0.5f;
					Sum[1] = N.Y * 0.5f + 0.5f;
					Sum[0] = N.Z * 0.5f + 0.5f;
				}
				const int32 o = (Y * Half + X) * 4;
				for (int32 c = 0; c < 4; ++c)
				{
					Out[o + c] = Paint::ToByte(Sum[c]);
				}
			}
		}
	}

	ESurface GuessFromColor(const FLinearColor& Color)
	{
		const float Max = FMath::Max3(Color.R, Color.G, Color.B);
		const float Min = FMath::Min3(Color.R, Color.G, Color.B);
		const float Saturation = Max > 0.001f ? (Max - Min) / Max : 0.f;
		if (Saturation < 0.18f)
		{
			return ESurface::Stone;   // greys
		}
		if (Color.R >= Color.G && Color.G >= Color.B && Saturation > 0.3f && Max < 0.6f)
		{
			return ESurface::Wood;    // browns
		}
		return ESurface::Plain;
	}

	ESurface ForMonster(const FString& Name)
	{
		struct FRule { const TCHAR* Word; ESurface Surface; };
		static const FRule Rules[] = {
			{ TEXT("Crystal"), ESurface::Crystal }, { TEXT("Prism"), ESurface::Crystal }, { TEXT("Slime"), ESurface::Slime }, { TEXT("Ooze"), ESurface::Slime },
			{ TEXT("Leech"), ESurface::Slime },
			{ TEXT("Wraith"), ESurface::Mist }, { TEXT("Spectre"), ESurface::Mist }, { TEXT("Ghost"), ESurface::Mist }, { TEXT("Echo"), ESurface::Mist },
			{ TEXT("Fungal"), ESurface::Fungus }, { TEXT("Mushroom"), ESurface::Fungus }, { TEXT("Ember"), ESurface::Plain },
			{ TEXT("Skeleton"), ESurface::Bone }, { TEXT("Bone"), ESurface::Bone }, { TEXT("Lich"), ESurface::Bone },
			{ TEXT("Golem"), ESurface::Stone }, { TEXT("Titan"), ESurface::Stone }, { TEXT("Gargoyle"), ESurface::Stone }, { TEXT("Stonewatch"), ESurface::Stone },
			{ TEXT("Knight"), ESurface::Metal }, { TEXT("Iron"), ESurface::Metal }, { TEXT("Juggernaut"), ESurface::Metal }, { TEXT("Sentry"), ESurface::Metal },
			{ TEXT("Mimic"), ESurface::Wood },
			{ TEXT("Rat"), ESurface::Hair }, { TEXT("Hound"), ESurface::Hair }, { TEXT("Wolf"), ESurface::Hair },
			{ TEXT("Bat"), ESurface::Hair }, { TEXT("Moth"), ESurface::Hair },
			{ TEXT("Spider"), ESurface::Chitin }, { TEXT("Brood"), ESurface::Chitin }, { TEXT("Gloam"), ESurface::Chitin },
			{ TEXT("Serpent"), ESurface::Scales }, { TEXT("Slagback"), ESurface::Scales }, { TEXT("Wyrm"), ESurface::Scales }, { TEXT("Headsman"), ESurface::Leather },
			{ TEXT("Cultist"), ESurface::Cloth }, { TEXT("Monk"), ESurface::Cloth }, { TEXT("Herald"), ESurface::Cloth },
		};

		for (const FRule& Rule : Rules)
		{
			if (Name.Contains(Rule.Word, ESearchCase::CaseSensitive))   // whole capitalised words: "Rat" not "Matriarch"
			{
				return Rule.Surface;
			}
		}
		return ESurface::Skin;   // zombies, goblins, ogres, imps, cultists...
	}

	// ---- Engine side -------------------------------------------------------------------------------

	namespace Gpu
	{
		/** Every surface's mip chains: [surface * 2 + (normal ? 1 : 0)][mip]. */
		using FMipChains = TArray<TArray<TArray<uint8>>>;

		FMipChains PaintAll()
		{
			FMipChains All;
			All.SetNum(static_cast<int32>(ESurface::Num) * 2);
			for (int32 s = 0; s < static_cast<int32>(ESurface::Num); ++s)
			{
				for (int32 n = 0; n < 2; ++n)
				{
					TArray<TArray<uint8>>& Chain = All[s * 2 + n];
					Chain.AddDefaulted();
					if (n)
					{
						PaintNormal(static_cast<ESurface>(s), TextureSize, Chain[0]);
					}
					else
					{
						PaintDetail(static_cast<ESurface>(s), TextureSize, Chain[0]);
					}
					for (int32 Size = TextureSize; Size > 1; Size /= 2)
					{
						TArray<uint8> Smaller;
						Downsample(Chain.Last(), Size, n == 1, Smaller);
						Chain.Add(MoveTemp(Smaller));
					}
				}
			}
			return All;
		}

		TFuture<FMipChains>& Pending()
		{
			static TFuture<FMipChains> Future;
			return Future;
		}

		UTexture2D* MakeTexture(const TArray<TArray<uint8>>& Chain, bool bNormal)
		{
			UTexture2D* Texture = UTexture2D::CreateTransient(TextureSize, TextureSize, PF_B8G8R8A8);
			if (!Texture)
			{
				return nullptr;
			}
			Texture->SRGB = !bNormal;
			if (bNormal)
			{
				Texture->CompressionSettings = TC_VectorDisplacementmap;   // plain linear bytes: the material unpacks it
			}
			Texture->AddressX = TA_Wrap;
			Texture->AddressY = TA_Wrap;
			FTexturePlatformData* Data = Texture->GetPlatformData();
			if (!Data || Data->Mips.Num() == 0)
			{
				return nullptr;
			}
			for (int32 Mip = 0; Mip < Chain.Num(); ++Mip)
			{
				const int32 Size = FMath::Max(1, TextureSize >> Mip);
				if (Mip >= Data->Mips.Num())
				{
					FTexture2DMipMap* NewMip = new FTexture2DMipMap();
					NewMip->SizeX = Size;
					NewMip->SizeY = Size;
					Data->Mips.Add(NewMip);
				}
				FTexture2DMipMap& Target = Data->Mips[Mip];
				void* Bytes = Target.BulkData.Lock(LOCK_READ_WRITE);
				if (Mip > 0)
				{
					Bytes = Target.BulkData.Realloc(Chain[Mip].Num());
				}
				if (Bytes)
				{
					FMemory::Memcpy(Bytes, Chain[Mip].GetData(), Chain[Mip].Num());
				}
				Target.BulkData.Unlock();
			}
			Texture->UpdateResource();
			Texture->AddToRoot();   // shared by every material for the rest of the session
			return Texture;
		}
	}

	void Prewarm()
	{
		if (!Gpu::Pending().IsValid())
		{
			Gpu::Pending() = Async(EAsyncExecution::ThreadPool, []() { return Gpu::PaintAll(); });
		}
	}

	UMaterialInterface* MasterMaterial(bool bSkin)
	{
		static TWeakObjectPtr<UMaterialInterface> Cached[2];
		static bool bMissing[2] = { false, false };
		const int32 i = bSkin ? 1 : 0;
		if (!Cached[i].IsValid() && !bMissing[i])
		{
			Cached[i] = LoadObject<UMaterialInterface>(nullptr, bSkin ? TEXT("/Game/Delve/Materials/M_DelveSkin.M_DelveSkin")
				: TEXT("/Game/Delve/Materials/M_DelveSurface.M_DelveSurface"));
			bMissing[i] = !Cached[i].IsValid();   // not made yet: don't keep looking, the flat fallback is used
		}
		return Cached[i].Get();
	}

	UMaterialInterface* MasterFor(ESurface Surface)
	{
		const FSurfaceInfo& I = Info(Surface);
		if (I.bWater)
		{
			static TWeakObjectPtr<UMaterialInterface> Water;
			static bool bMissing = false;
			if (!Water.IsValid() && !bMissing)
			{
				Water = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Delve/Materials/M_DelveWater.M_DelveWater"));
				bMissing = !Water.IsValid();
			}
			if (Water.IsValid()) return Water.Get();
			return MasterMaterial(false);   // (not built yet: still-looking water)
		}
		return MasterMaterial(I.bSkin);
	}

	UTexture2D* Texture(ESurface Surface, bool bNormal)
	{
		static UTexture2D* Made[static_cast<int32>(ESurface::Num) * 2] = {};
		static Gpu::FMipChains Chains;
		const int32 i = static_cast<int32>(Surface) * 2 + (bNormal ? 1 : 0);
		if (i < 0 || i >= static_cast<int32>(ESurface::Num) * 2)
		{
			return nullptr;
		}
		if (!Made[i])
		{
			if (Chains.Num() == 0)
			{
				Prewarm();
				Chains = Gpu::Pending().Get();   // usually long finished; otherwise wait for it
			}
			Made[i] = Gpu::MakeTexture(Chains[i], bNormal);
		}
		return Made[i];
	}
}
