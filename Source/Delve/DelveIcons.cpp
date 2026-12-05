#include "DelveIcons.h"

// Named (not anonymous) so unity builds can't mix these helpers up with another file's.
namespace DelveIconsBuild
{
	using V = FVector2D;
	using M = EIconMat;
	using R = EIconProfile;

	struct FIcon
	{
		TArray<FIconPiece> Pieces;
		// Style for the pieces added next.
		M Mat = M::Metal;
		R Profile = R::Bevel;
		float Lift = 1.f;
		float Depth = 1.f;
		float Bevel = 3.f;
		float Grain = -1.f;
		FLinearColor Color = FLinearColor(0.5f, 0.1f, 0.08f);

		FIcon& Set(M InMat, R InProfile, float InLift, float InDepth = 1.f, float InBevel = 3.f)
		{
			Mat = InMat; Profile = InProfile; Lift = InLift; Depth = InDepth; Bevel = InBevel; Grain = -1.f;
			return *this;
		}
		FIconPiece& Add(EIconShape Shape)
		{
			FIconPiece& P = Pieces.AddDefaulted_GetRef();
			P.Shape = Shape; P.Mat = Mat; P.Profile = Profile; P.Lift = Lift; P.Depth = Depth; P.BevelWidth = Bevel; P.Grain = Grain; P.Color = Color;
			return P;
		}
		void Poly(const TArray<V>& Pts)
		{
			FIconPiece& P = Add(EIconShape::Poly);
			P.Points = Pts;
		}
		void Poly(std::initializer_list<V> Pts) { TArray<V> A; for (const V& Pt : Pts) A.Add(Pt); Poly(A); }
		void Box(double X0, double Y0, double X1, double Y1) { Poly({ V(X0, Y0), V(X1, Y0), V(X1, Y1), V(X0, Y1) }); }
		void Circle(const V& C, double Radius, double Squash = 1.0)
		{
			FIconPiece& P = Add(EIconShape::Circle);
			P.A = C; P.R0 = static_cast<float>(Radius); P.SquashY = static_cast<float>(Squash);
		}
		void Rod(const V& From, const V& To, double Radius)
		{
			FIconPiece& P = Add(EIconShape::Capsule);
			P.A = From; P.B = To; P.R0 = static_cast<float>(Radius);
		}
		void Ring(const V& C, double Inner, double Outer, double Squash = 1.0)
		{
			FIconPiece& P = Add(EIconShape::Annulus);
			P.A = C; P.R0 = static_cast<float>(Inner); P.R1 = static_cast<float>(Outer); P.SquashY = static_cast<float>(Squash);
		}
		/** A line whose width changes along it: Pts and Radii pair up. */
		void Stroke(const TArray<V>& Pts, const TArray<double>& Radii)
		{
			FIconPiece& P = Add(EIconShape::Stroke);
			P.Points = Pts;
			for (double Rr : Radii) P.Radii.Add(static_cast<float>(Rr));
		}
		/** Shifts the whole icon. */
		void MoveAll(double Dx, double Dy)
		{
			const V By(Dx, Dy);
			for (FIconPiece& P : Pieces)
			{
				for (V& Pt : P.Points) Pt += By;
				P.A += By;
				P.B += By;
			}
		}
		/** Shrinks (or grows) the whole icon about the middle of the box. */
		void ScaleAll(double K)
		{
			const V Mid(50.0, 50.0);
			for (FIconPiece& P : Pieces)
			{
				for (V& Pt : P.Points) Pt = Mid + (Pt - Mid) * K;
				for (float& Rr : P.Radii) Rr *= static_cast<float>(K);
				P.A = Mid + (P.A - Mid) * K;
				P.B = Mid + (P.B - Mid) * K;
				P.R0 *= static_cast<float>(K);
				P.R1 *= static_cast<float>(K);
				P.Lift *= static_cast<float>(K);
				P.BevelWidth *= static_cast<float>(K);
			}
		}
		void Stroke(std::initializer_list<V> Pts, std::initializer_list<double> Radii)
		{
			TArray<V> A; for (const V& Pt : Pts) A.Add(Pt);
			TArray<double> B; for (double Rr : Radii) B.Add(Rr);
			Stroke(A, B);
		}
	};

	// ---- Curves ----------------------------------------------------------------------------------

	/** Points along a quadratic curve from A to C bending towards B (End included, Start not when bSkipStart). */
	void Curve(TArray<V>& Out, const V& A, const V& B, const V& C, int32 Steps, bool bSkipStart = false)
	{
		for (int32 i = bSkipStart ? 1 : 0; i <= Steps; ++i)
		{
			const double T = static_cast<double>(i) / Steps;
			Out.Add(A * ((1 - T) * (1 - T)) + B * (2 * (1 - T) * T) + C * (T * T));
		}
	}

	/** Points along a circular arc (degrees: 0 = right, 90 = down). */
	void Arc(TArray<V>& Out, const V& C, double Radius, double A0, double A1, int32 Steps, double Squash = 1.0)
	{
		for (int32 i = 0; i <= Steps; ++i)
		{
			const double A = FMath::DegreesToRadians(A0 + (A1 - A0) * i / Steps);
			Out.Add(C + V(FMath::Cos(A) * Radius, FMath::Sin(A) * Radius * Squash));
		}
	}

	/** A rounded rectangle outline. */
	TArray<V> RoundRect(double X0, double Y0, double X1, double Y1, double Rad)
	{
		TArray<V> P;
		Arc(P, V(X1 - Rad, Y0 + Rad), Rad, -90.0, 0.0, 4);
		Arc(P, V(X1 - Rad, Y1 - Rad), Rad, 0.0, 90.0, 4);
		Arc(P, V(X0 + Rad, Y1 - Rad), Rad, 90.0, 180.0, 4);
		Arc(P, V(X0 + Rad, Y0 + Rad), Rad, 180.0, 270.0, 4);
		return P;
	}

	/** Even-odd point-in-outline test (for laying out mail rings inside a shape). */
	bool InOutline(const TArray<V>& Poly, const V& Q)
	{
		bool bIn = false;
		for (int32 i = 0, j = Poly.Num() - 1; i < Poly.Num(); j = i++)
		{
			if (((Poly[i].Y > Q.Y) != (Poly[j].Y > Q.Y)) && (Q.X < (Poly[j].X - Poly[i].X) * (Q.Y - Poly[i].Y) / (Poly[j].Y - Poly[i].Y) + Poly[i].X))
			{
				bIn = !bIn;
			}
		}
		return bIn;
	}

	// Weapons lie along the diagonal: T runs from the handle (bottom-left) to the tip (top-right),
	// O is the distance across it (negative: up and to the left).
	const V Origin(16.0, 84.0);
	const V Along(0.70710678, -0.70710678);
	const V Across(0.70710678, 0.70710678);
	V D(double T, double O = 0.0) { return Origin + Along * T + Across * O; }

	/** An outline given in (T, O) pairs along the diagonal. */
	TArray<V> DiagOutline(std::initializer_list<V> TO)
	{
		TArray<V> Out;
		for (const V& P : TO) Out.Add(D(P.X, P.Y));
		return Out;
	}

	/** A blade outline from (T, half-width) stations, up one side to the point and back down the other. */
	TArray<V> BladeOutline(std::initializer_list<V> Stations)
	{
		TArray<V> Side;
		for (const V& S : Stations) Side.Add(S);
		TArray<V> Out;
		for (int32 i = 0; i < Side.Num(); ++i) Out.Add(D(Side[i].X, -Side[i].Y));
		for (int32 i = Side.Num() - 1; i >= 0; --i)
		{
			if (Side[i].Y > 0.01) Out.Add(D(Side[i].X, Side[i].Y));
		}
		return Out;
	}

	/** A wrapped leather grip (with the cord standing proud) between T0 and T1. */
	void Grip(FIcon& I, double T0, double T1, double R0, double RMid, double R1)
	{
		I.Set(M::Leather, R::Dome, 1.f);
		I.Stroke({ D(T0), D((T0 + T1) * 0.5), D(T1) }, { R0, RMid, R1 });
		I.Set(M::Leather, R::Dome, 1.5f, 0.7f);
		for (double T = T0 + 1.6; T < T1 - 1.0; T += 2.7)
		{
			const double Rr = FMath::Lerp(R0, R1, (T - T0) / (T1 - T0));
			I.Rod(D(T, -Rr * 0.92), D(T + 1.4, Rr * 0.92), 0.65);
		}
	}

	/** A crossguard across the blade at T: straight or drooping quillons with knobbed ends. */
	void Crossguard(FIcon& I, M Mat, double T, double Half, double Droop, double Rad)
	{
		I.Set(Mat, R::Dome, 2.f);
		I.Stroke({ D(T + Droop, -Half), D(T + Droop * 0.3, -Half * 0.5), D(T, 0.0), D(T + Droop * 0.3, Half * 0.5), D(T + Droop, Half) },
			{ Rad * 0.8, Rad * 0.9, Rad * 1.15, Rad * 0.9, Rad * 0.8 });
		I.Set(Mat, R::Dome, 2.2f);
		I.Circle(D(T + Droop, -Half), Rad * 1.25);
		I.Circle(D(T + Droop, Half), Rad * 1.25);
		I.Set(Mat, R::Ridge, 2.8f, 0.45f);
		I.Poly(DiagOutline({ V(T - 1.8, 0.0), V(T + 0.5, -Rad * 1.6), V(T + 4.5, 0.0), V(T + 0.5, Rad * 1.6) }));   // the ecusson (the blade's central diamond)
	}

	/** A fuller (groove) down the middle of a bevelled blade. */
	void Fuller(FIcon& I, double T0, double T1, double R0, double R1, float Top)
	{
		I.Set(M::Metal, R::Dome, Top, -0.6f);
		I.Stroke({ D(T0), D(T1) }, { R0, R1 });
	}

	FIcon Build(EItemType Type, bool bLeather)
	{
		FIcon I;
		switch (Type)
		{
		case EItemType::ShortSword:
		{
			// An arming sword: wheel pommel, wrapped grip, straight cross, a broad diamond-section blade.
			I.Set(M::Metal, R::Dome, 1.5f);
			I.Circle(D(-4.5), 4.4);
			I.Set(M::Metal, R::Bevel, 2.6f, 0.4f, 1.f);
			I.Circle(D(-4.5), 2.3);
			Grip(I, -0.5, 12.5, 2.4, 2.6, 2.4);
			Crossguard(I, M::Metal, 14.0, 11.0, 1.2, 1.7);
			I.Set(M::Metal, R::Ridge, 1.2f, 0.36f);
			I.Poly(BladeOutline({ V(15.5, 4.3), V(40.0, 4.0), V(60.0, 3.4), V(67.0, 2.4), V(74.0, 0.0) }));
			break;
		}
		case EItemType::Longsword:
		{
			// A longsword: scent-stopper pommel, a long waisted grip, drooping quillons, a long fullered blade.
			I.Set(M::Metal, R::Dome, 1.5f);
			I.Stroke({ D(-13.0), D(-10.5), D(-8.0), D(-6.8) }, { 1.0, 3.3, 2.8, 1.5 });
			Grip(I, -6.8, 19.0, 2.5, 2.1, 2.5);
			I.Set(M::Metal, R::Dome, 2.f);
			I.Rod(D(-6.8, -2.6), D(-6.8, 2.6), 1.0);
			I.Rod(D(19.0, -2.6), D(19.0, 2.6), 1.0);
			Crossguard(I, M::Metal, 21.0, 14.5, 2.2, 1.6);
			I.Set(M::Metal, R::Bevel, 1.2f, 0.45f, 1.7f);
			I.Poly(BladeOutline({ V(22.5, 3.9), V(55.0, 3.5), V(86.0, 2.8), V(94.0, 1.9), V(103.0, 0.0) }));
			Fuller(I, 25.0, 66.0, 1.15, 0.7, 1.2f + 0.45f * 1.7f + 0.1f);
			break;
		}
		case EItemType::BattleAxe:
		{
			// A bearded axe: an ash haft with a leather grip and iron butt, langets down the haft, a deep
			// bearded bit with a curved edge, and a short flat poll at the back.
			I.Set(M::Wood, R::Dome, 1.f);
			I.Stroke({ D(-12.0), D(40.0), D(92.0) }, { 2.4, 2.75, 2.5 });
			I.Set(M::Iron, R::Dome, 1.6f);
			I.Stroke({ D(-13.0), D(-9.0) }, { 2.7, 2.9 });
			Grip(I, -8.0, 12.0, 2.95, 3.0, 2.95);
			I.Set(M::Metal, R::Bevel, 1.8f, 0.4f, 0.8f);
			I.Rod(D(62.0, -1.6), D(76.0, -1.6), 0.9);
			I.Rod(D(62.0, 1.6), D(76.0, 1.6), 0.9);
			// The bit: one curved outline (the edge sweeps from the upper horn down to the beard).
			TArray<V> Bit;
			Bit.Add(D(88.0, -3.0));
			Curve(Bit, D(91.0, -12.0), D(99.0, -15.0), D(100.0, -21.0), 4, true);
			Curve(Bit, D(100.0, -21.0), D(86.0, -40.0), D(58.0, -31.0), 10, true);
			Curve(Bit, D(58.0, -31.0), D(62.0, -20.0), D(74.0, -13.0), 5, true);
			Bit.Add(D(78.0, -3.0));
			I.Set(M::Metal, R::Bevel, 1.6f, 0.45f, 6.f);
			I.Poly(Bit);
			I.Set(M::Metal, R::Bevel, 2.4f, 0.45f, 1.6f);
			I.Poly(DiagOutline({ V(76.0, -4.4), V(90.0, -4.4), V(90.0, 4.0), V(88.0, 8.5), V(78.0, 8.5), V(76.0, 4.0) }));   // eye and poll
			I.Set(M::Iron, R::Dome, 3.f);
			I.Circle(D(80.0, -1.5), 1.2);
			I.Circle(D(86.0, -1.5), 1.2);
			break;
		}
		case EItemType::Halberd:
		{
			// A halberd: a long pole with langets, a long diamond spike, a curved axe blade and a back fluke.
			I.Set(M::Wood, R::Dome, 1.f);
			I.Stroke({ D(-12.0), D(86.0) }, { 2.2, 2.4 });
			I.Set(M::Metal, R::Ridge, 1.4f, 0.5f);
			I.Stroke({ D(-15.0), D(-11.0) }, { 0.0, 2.4 });
			I.Set(M::Metal, R::Bevel, 1.8f, 0.4f, 0.8f);
			I.Rod(D(50.0, -1.5), D(66.0, -1.5), 0.85);
			I.Rod(D(50.0, 1.5), D(66.0, 1.5), 0.85);
			TArray<V> Blade;
			Blade.Add(D(66.0, -2.4));
			Curve(Blade, D(63.0, -9.0), D(60.0, -18.0), D(64.0, -24.0), 5, true);
			Curve(Blade, D(64.0, -24.0), D(76.0, -27.0), D(85.0, -18.0), 6, true);
			Curve(Blade, D(85.0, -18.0), D(81.0, -12.0), D(82.0, -2.4), 4, true);
			I.Set(M::Metal, R::Bevel, 1.6f, 0.45f, 4.f);
			I.Poly(Blade);
			I.Set(M::Metal, R::Ridge, 1.8f, 0.5f);
			I.Stroke({ D(74.0, 1.5), D(73.0, 7.0), D(68.0, 13.0), D(62.0, 16.0) }, { 3.0, 2.1, 1.1, 0.0 });
			I.Set(M::Metal, R::Ridge, 1.6f, 0.45f);
			I.Poly(BladeOutline({ V(84.0, 2.4), V(91.0, 3.6), V(96.0, 2.4), V(106.0, 0.0) }));
			I.Set(M::Metal, R::Bevel, 2.3f, 0.4f, 1.2f);
			I.Stroke({ D(64.0), D(85.0) }, { 3.0, 2.8 });
			I.Set(M::Metal, R::Dome, 2.8f);
			I.Rod(D(64.0, -3.4), D(64.0, 3.4), 1.0);
			I.Rod(D(85.0, -3.2), D(85.0, 3.2), 1.0);
			I.Set(M::Iron, R::Dome, 3.f);
			I.Circle(D(70.0), 1.1);
			I.Circle(D(79.0), 1.1);
			break;
		}
		case EItemType::Mace:
		{
			// A flanged mace: a steel haft with a leather grip and knob, and a head of seven flanges.
			I.Set(M::Metal, R::Dome, 1.f);
			I.Stroke({ D(-6.0), D(62.0) }, { 2.2, 2.4 });
			I.Set(M::Metal, R::Dome, 1.5f);
			I.Circle(D(-7.5), 3.6);
			Grip(I, -4.0, 15.0, 2.9, 3.0, 2.9);
			I.Set(M::Metal, R::Dome, 2.f);
			I.Rod(D(15.5, -3.2), D(15.5, 3.2), 1.1);
			// Side flanges seen in profile, then the ones turned towards you as thin bright edges.
			I.Set(M::Metal, R::Bevel, 1.6f, 0.4f, 2.f);
			I.Poly(DiagOutline({ V(61.0, -3.5), V(64.0, -11.0), V(70.0, -14.0), V(81.0, -14.0), V(87.0, -10.0), V(89.0, -3.5) }));
			I.Poly(DiagOutline({ V(61.0, 3.5), V(64.0, 11.0), V(70.0, 14.0), V(81.0, 14.0), V(87.0, 10.0), V(89.0, 3.5) }));
			I.Set(M::Metal, R::Dome, 2.f, 0.9f);
			I.Stroke({ D(60.0), D(74.0), D(89.0) }, { 4.0, 5.0, 4.0 });
			I.Set(M::Metal, R::Ridge, 3.2f, 0.6f);
			for (double O : { -6.5, 0.0, 6.5 })
			{
				I.Stroke({ D(62.0, O * 0.8), D(68.0, O), D(82.0, O), D(88.0, O * 0.8) }, { 0.6, 1.5, 1.5, 0.6 });
			}
			I.Set(M::Metal, R::Ridge, 2.4f, 0.5f);
			I.Stroke({ D(88.0), D(95.0) }, { 2.6, 0.0 });
			break;
		}
		case EItemType::Warhammer:
		{
			// A war hammer: an ash haft with langets, a crowned hammer face, a curved beak and a top spike.
			I.Set(M::Wood, R::Dome, 1.f);
			I.Stroke({ D(-8.0), D(84.0) }, { 2.2, 2.4 });
			I.Set(M::Iron, R::Dome, 1.6f);
			I.Stroke({ D(-9.0), D(-5.0) }, { 2.6, 2.7 });
			Grip(I, -4.5, 14.0, 2.75, 2.8, 2.75);
			I.Set(M::Metal, R::Bevel, 1.8f, 0.4f, 0.8f);
			I.Rod(D(56.0, -1.5), D(74.0, -1.5), 0.85);
			I.Rod(D(56.0, 1.5), D(74.0, 1.5), 0.85);
			I.Set(M::Metal, R::Ridge, 1.8f, 0.55f);
			I.Stroke({ D(80.0, -3.0), D(80.0, -11.0), D(77.0, -19.0), D(71.0, -26.0) }, { 4.0, 3.0, 1.8, 0.0 });
			I.Set(M::Metal, R::Bevel, 2.f, 0.45f, 2.f);
			I.Poly(DiagOutline({ V(75.0, 2.5), V(85.0, 2.5), V(86.0, 12.0), V(74.0, 12.0) }));
			I.Poly(DiagOutline({ V(72.5, 11.5), V(87.5, 11.5), V(87.5, 15.0), V(72.5, 15.0) }));
			I.Set(M::Metal, R::Ridge, 2.8f, 0.4f);
			for (double T : { 75.0, 80.0, 85.0 })
			{
				I.Poly(DiagOutline({ V(T - 2.2, 15.0), V(T + 2.2, 15.0), V(T, 17.0) }));
			}
			I.Set(M::Metal, R::Bevel, 2.4f, 0.4f, 1.2f);
			I.Stroke({ D(73.0), D(87.0) }, { 3.2, 3.0 });
			I.Set(M::Metal, R::Ridge, 2.4f, 0.5f);
			I.Stroke({ D(86.0), D(98.0) }, { 2.4, 0.0 });
			I.Set(M::Iron, R::Dome, 3.f);
			I.Circle(D(77.0), 1.0);
			I.Circle(D(83.0), 1.0);
			break;
		}
		case EItemType::TwoHandedWarhammer:
		{
			// A great maul: a long haft with a leather grip, and a huge chamfered head with face plates
			// and iron bands.
			I.Set(M::Wood, R::Dome, 1.f);
			I.Stroke({ D(-12.0), D(80.0) }, { 2.8, 3.0 });
			I.Set(M::Iron, R::Dome, 1.6f);
			I.Stroke({ D(-13.0), D(-9.0) }, { 3.1, 3.3 });
			Grip(I, -8.5, 18.0, 3.3, 3.4, 3.3);
			I.Set(M::Metal, R::Bevel, 1.8f, 0.4f, 0.8f);
			I.Rod(D(48.0, -1.8), D(64.0, -1.8), 0.95);
			I.Rod(D(48.0, 1.8), D(64.0, 1.8), 0.95);
			I.Set(M::Metal, R::Bevel, 1.8f, 0.55f, 4.f);
			I.Poly(DiagOutline({ V(63.0, -19.0), V(67.0, -23.0), V(89.0, -23.0), V(93.0, -19.0), V(93.0, 19.0), V(89.0, 23.0), V(67.0, 23.0), V(63.0, 19.0) }));
			I.Set(M::Metal, R::Bevel, 2.6f, 0.45f, 1.5f);
			I.Poly(DiagOutline({ V(65.0, -26.0), V(91.0, -26.0), V(91.0, -22.0), V(65.0, -22.0) }));
			I.Poly(DiagOutline({ V(65.0, 22.0), V(91.0, 22.0), V(91.0, 26.0), V(65.0, 26.0) }));
			I.Set(M::Iron, R::Bevel, 3.2f, 0.45f, 1.f);
			I.Poly(DiagOutline({ V(68.5, -23.5), V(71.5, -23.5), V(71.5, 23.5), V(68.5, 23.5) }));
			I.Poly(DiagOutline({ V(84.5, -23.5), V(87.5, -23.5), V(87.5, 23.5), V(84.5, 23.5) }));
			I.Set(M::Iron, R::Dome, 3.8f);
			for (double O : { -17.0, -6.0, 6.0, 17.0 })
			{
				I.Circle(D(70.0, O), 1.1);
				I.Circle(D(86.0, O), 1.1);
			}
			I.Set(M::Hole, R::Flat, 2.6f);
			I.Stroke({ D(78.0, -18.0), D(78.0, 18.0) }, { 0.35, 0.35 });
			break;
		}
		case EItemType::Trident:
		{
			// A trident: a pole, a socket with gold collars, curving side tines and barbed heads.
			I.Set(M::Wood, R::Dome, 1.f);
			I.Stroke({ D(-12.0), D(70.0) }, { 2.2, 2.3 });
			I.Set(M::Gold, R::Dome, 2.f);
			I.Rod(D(62.0, -2.9), D(62.0, 2.9), 1.0);
			I.Rod(D(65.0, -2.9), D(65.0, 2.9), 1.0);
			I.Set(M::Metal, R::Dome, 1.8f);
			I.Stroke({ D(66.0), D(74.0) }, { 2.7, 3.4 });
			for (double S : { -1.0, 1.0 })
			{
				I.Set(M::Metal, R::Dome, 1.8f);
				I.Stroke({ D(73.0, 0.0), D(75.0, S * 9.0), D(80.0, S * 13.5), D(89.0, S * 14.5), D(92.0, S * 14.5) }, { 2.4, 2.1, 1.9, 1.7, 1.5 });
				I.Set(M::Metal, R::Ridge, 2.2f, 0.5f);
				I.Poly(DiagOutline({ V(98.0, S * 14.5), V(92.0, S * 12.0), V(89.0, S * 11.0), V(91.5, S * 13.6), V(91.5, S * 15.4), V(89.0, S * 18.0), V(92.0, S * 17.0) }));
			}
			I.Set(M::Metal, R::Dome, 1.9f);
			I.Stroke({ D(73.0), D(96.0) }, { 2.1, 1.8 });
			I.Set(M::Metal, R::Ridge, 2.3f, 0.5f);
			I.Poly(DiagOutline({ V(105.0, 0.0), V(98.0, 2.6), V(94.5, 3.6), V(97.0, 0.9), V(97.0, -0.9), V(94.5, -3.6), V(98.0, -2.6) }));
			break;
		}
		case EItemType::SmallShield:
		{
			// A round shield: five boards, an iron rim, a cross strap, rivets and a flanged domed boss.
			I.Set(M::Wood, R::Bevel, 1.f, 0.3f, 3.f);
			I.Grain = static_cast<float>(PI * 0.5);
			I.Circle(V(50.0, 50.0), 31.0);
			I.Set(M::Hole, R::Flat, 1.2f);
			for (double X : { 31.6, 43.9, 56.1, 68.4 })
			{
				const double Half = FMath::Sqrt(FMath::Max(0.0, 30.0 * 30.0 - (X - 50.0) * (X - 50.0)));
				I.Rod(V(X, 50.0 - Half), V(X, 50.0 + Half), 0.4);
			}
			I.Set(M::Iron, R::Bevel, 1.8f, 0.4f, 1.f);
			I.Box(20.0, 46.5, 80.0, 53.5);
			I.Set(M::Metal, R::Dome, 1.6f, 0.9f);
			I.Ring(V(50.0, 50.0), 29.5, 37.0);
			I.Set(M::Iron, R::Dome, 2.6f);
			for (int32 k = 0; k < 14; ++k)
			{
				const double A = k * 2.0 * PI / 14.0;
				I.Circle(V(50.0, 50.0) + V(FMath::Cos(A), FMath::Sin(A)) * 33.2, 1.3);
			}
			I.Circle(V(24.0, 50.0), 1.4);
			I.Circle(V(76.0, 50.0), 1.4);
			I.Set(M::Metal, R::Bevel, 2.2f, 0.35f, 1.6f);
			I.Circle(V(50.0, 50.0), 15.0);
			I.Set(M::Iron, R::Dome, 3.f);
			for (int32 k = 0; k < 6; ++k)
			{
				const double A = k * PI / 3.0 + PI / 6.0;
				I.Circle(V(50.0, 50.0) + V(FMath::Cos(A), FMath::Sin(A)) * 12.8, 1.1);
			}
			I.Set(M::Metal, R::Dome, 2.8f, 0.95f);
			I.Circle(V(50.0, 50.0), 10.5);
			break;
		}
		case EItemType::LargeShield:
		{
			// A heater shield: a steel rim, a painted field (worn through to the wood here and there), a gold
			// chevron and the strap rivets.
			TArray<V> Outer;
			Curve(Outer, V(78.0, 9.0), V(81.0, 62.0), V(50.0, 95.0), 10);
			Curve(Outer, V(50.0, 95.0), V(19.0, 62.0), V(22.0, 9.0), 10, true);
			I.Set(M::Metal, R::Bevel, 1.f, 0.5f, 2.6f);
			I.Poly(Outer);
			TArray<V> Field;
			Curve(Field, V(73.5, 13.0), V(76.0, 61.0), V(50.0, 89.0), 10);
			Curve(Field, V(50.0, 89.0), V(24.0, 61.0), V(26.5, 13.0), 10, true);
			I.Set(M::Paint, R::Bevel, 2.f, 0.25f, 2.f);
			I.Color = FLinearColor(0.48f, 0.07f, 0.05f);
			I.Poly(Field);
			I.Set(M::Gold, R::Bevel, 2.6f, 0.35f, 1.5f);
			I.Poly({ V(27.0, 63.0), V(50.0, 39.0), V(73.0, 63.0), V(72.0, 72.0), V(50.0, 49.0), V(28.0, 72.0) });
			I.Set(M::Iron, R::Dome, 3.f);
			for (const V& P : { V(36.0, 18.0), V(64.0, 18.0), V(36.0, 29.0), V(64.0, 29.0) })
			{
				I.Circle(P, 1.5);
			}
			break;
		}
		case EItemType::TwoHandedSword:
		{
			// A greatsword: a long two-hand grip, a wide guard with side rings, a leather-wrapped ricasso
			// with parrying hooks, and a long fullered blade only a little broader than the longsword's.
			// Drawn a size smaller than the frame so its proportions read true.
			I.Set(M::Metal, R::Dome, 1.5f);
			I.Circle(D(-9.0), 3.7);
			I.Set(M::Metal, R::Bevel, 2.6f, 0.4f, 1.f);
			I.Circle(D(-9.0), 1.9);
			Grip(I, -6.0, 18.0, 2.4, 2.8, 2.4);
			I.Set(M::Metal, R::Dome, 2.f);
			I.Ring(D(21.0, 4.6), 1.3, 2.5);
			I.Ring(D(21.0, -4.6), 1.3, 2.5);
			Crossguard(I, M::Metal, 20.0, 14.0, 2.6, 1.45);
			I.Set(M::Metal, R::Bevel, 1.2f, 0.45f, 1.7f);
			I.Poly(BladeOutline({ V(21.5, 2.6), V(30.0, 2.6), V(31.0, 4.0), V(62.0, 3.7), V(90.0, 3.0), V(101.0, 0.0) }));
			Fuller(I, 33.0, 72.0, 1.2, 0.7, 1.2f + 0.45f * 1.7f + 0.1f);
			I.Set(M::Leather, R::Dome, 2.6f, 0.6f);
			I.Stroke({ D(22.0), D(29.0) }, { 3.0, 3.0 });
			I.Set(M::Metal, R::Ridge, 2.6f, 0.5f);
			I.Poly(DiagOutline({ V(29.5, -2.8), V(31.5, -2.8), V(34.5, -7.2) }));
			I.Poly(DiagOutline({ V(29.5, 2.8), V(31.5, 2.8), V(34.5, 7.2) }));
			I.ScaleAll(0.9);
			break;
		}
		case EItemType::Helmet:
		{
			if (bLeather)
			{
				// A hardened leather cap, side on: a domed skull of stitched panels, a rolled brim, an ear
				// flap and a buckled chin strap.
				TArray<V> Cap;
				Curve(Cap, V(20.0, 66.0), V(14.0, 22.0), V(50.0, 16.0), 8);
				Curve(Cap, V(50.0, 16.0), V(86.0, 22.0), V(80.0, 62.0), 8, true);
				Cap.Add(V(20.0, 66.0));
				I.Set(M::Metal, R::Pillow, 1.f, 0.7f, 2.f);
				I.Poly(Cap);
				I.Set(M::Hole, R::Flat, 1.8f);
				I.Stroke({ V(50.0, 17.0), V(48.0, 40.0), V(46.0, 62.0) }, { 0.35, 0.35, 0.35 });
				I.Stroke({ V(36.0, 21.0), V(28.0, 40.0), V(26.0, 64.0) }, { 0.35, 0.35, 0.35 });
				I.Stroke({ V(64.0, 21.0), V(72.0, 40.0), V(74.0, 60.0) }, { 0.35, 0.35, 0.35 });
				I.Set(M::Metal, R::Dome, 2.f, 0.6f);
				I.Poly({ V(32.0, 60.0), V(48.0, 60.0), V(47.0, 82.0), V(40.0, 87.0), V(33.0, 82.0) });
				I.Set(M::Leather, R::Dome, 3.f, 0.7f);
				I.Stroke({ V(18.0, 64.0), V(50.0, 60.0), V(82.0, 60.0) }, { 3.0, 3.2, 3.0 });
				I.Set(M::Leather, R::Bevel, 2.6f, 0.4f, 0.8f);
				I.Stroke({ V(42.0, 84.0), V(56.0, 88.0), V(66.0, 82.0) }, { 1.5, 1.5, 1.5 });
				I.Set(M::Gold, R::Bevel, 3.4f, 0.4f, 0.6f);
				I.Box(53.0, 85.0, 58.5, 91.0);
				I.Set(M::Gold, R::Dome, 4.f);
				I.Circle(V(50.0, 16.5), 2.0);
				break;
			}
			// A visored bascinet ("hounskull"), side on, facing right: a rounded pointed skull, a snouted
			// visor with an eye slit and breaths, pivoting at the temple, over a curtain of mail.
			TArray<V> Aventail = { V(25.0, 56.0), V(64.0, 60.0) };
			Curve(Aventail, V(64.0, 60.0), V(70.0, 76.0), V(80.0, 88.0), 4, true);
			Curve(Aventail, V(80.0, 88.0), V(50.0, 96.0), V(16.0, 88.0), 6, true);
			Curve(Aventail, V(16.0, 88.0), V(20.0, 72.0), V(25.0, 56.0), 4, true);
			I.Set(M::Mail, R::Pillow, 0.6f, 0.3f, 1.6f);
			I.Poly(Aventail);
			I.Set(M::Leather, R::Dome, 1.4f, 0.6f);
			I.Stroke({ V(24.0, 64.0), V(45.0, 64.5), V(66.0, 62.0) }, { 1.6, 1.6, 1.6 });
			TArray<V> Skull;
			Curve(Skull, V(24.0, 66.0), V(16.0, 38.0), V(36.0, 10.0), 8);
			Curve(Skull, V(36.0, 10.0), V(62.0, 12.0), V(68.0, 40.0), 8, true);
			Skull.Add(V(66.0, 62.0));
			I.Set(M::Metal, R::Pillow, 1.6f, 0.7f, 2.f);
			I.Poly(Skull);
			I.Set(M::Iron, R::Dome, 3.f);
			for (double X = 27.0; X < 66.0; X += 4.6)
			{
				I.Circle(V(X, 62.5 + (X - 27.0) * -0.02), 0.9);
			}
			I.Set(M::Metal, R::Bevel, 3.f, 0.4f, 1.f);
			I.Stroke({ V(40.0, 44.0), V(56.0, 39.0) }, { 2.0, 2.4 });
			TArray<V> Visor = { V(56.0, 26.0), V(66.0, 27.0) };
			Curve(Visor, V(66.0, 27.0), V(80.0, 34.0), V(91.0, 49.0), 4, true);
			Curve(Visor, V(91.0, 49.0), V(80.0, 60.0), V(64.0, 68.0), 4, true);
			Visor.Add(V(56.0, 64.0));
			Curve(Visor, V(56.0, 64.0), V(52.0, 46.0), V(56.0, 26.0), 4, true);
			I.Set(M::Metal, R::Ridge, 3.6f, 0.45f);
			I.Poly(Visor);
			I.Set(M::Hole, R::Flat, 4.2f);
			I.Stroke({ V(58.0, 38.0), V(70.0, 39.5), V(82.0, 44.0) }, { 1.0, 1.0, 0.6 });
			for (const V& P : { V(70.0, 53.0), V(75.0, 51.0), V(80.0, 50.0), V(72.0, 57.0), V(77.0, 55.5) })
			{
				I.Circle(P, 0.8);
			}
			I.Set(M::Metal, R::Dome, 4.4f, 0.6f);
			I.Stroke({ V(57.0, 27.0), V(54.0, 46.0), V(57.0, 64.0) }, { 1.3, 1.3, 1.3 });
			I.Set(M::Gold, R::Dome, 4.6f);
			I.Circle(V(40.0, 44.0), 2.4);
			break;
		}
		case EItemType::PlateArmour:
		{
			// A gothic breastplate, front on: a rounded chest with rolled neck and arm edges, a low pointed
			// placard over it, and three fauld lames flaring at the waist.
			// (At the leather tiers the same cut in hardened leather.)
			for (int32 k = 2; k >= 0; --k)
			{
				const double Y = 57.0 + k * 5.0;
				TArray<V> Lame;
				Curve(Lame, V(31.0 - k * 2.0, Y), V(50.0, Y + 3.0), V(69.0 + k * 2.0, Y), 6);
				Curve(Lame, V(69.5 + k * 2.3, Y + 7.0), V(50.0, Y + 10.0), V(30.5 - k * 2.3, Y + 7.0), 6);
				I.Set(M::Metal, R::Bevel, 1.8f + (2 - k) * 0.3f, 0.4f, 1.4f);
				I.Poly(Lame);
			}
			TArray<V> Breast;
			Curve(Breast, V(28.0, 24.0), V(29.0, 18.0), V(38.0, 16.0), 3);
			Curve(Breast, V(38.0, 16.0), V(50.0, 27.0), V(62.0, 16.0), 5, true);
			Curve(Breast, V(62.0, 16.0), V(71.0, 18.0), V(72.0, 24.0), 3, true);
			Curve(Breast, V(72.0, 24.0), V(67.0, 29.0), V(69.0, 38.0), 4, true);
			Curve(Breast, V(69.0, 38.0), V(70.5, 50.0), V(67.5, 60.0), 4, true);
			Curve(Breast, V(67.5, 60.0), V(50.0, 65.0), V(32.5, 60.0), 4, true);
			Curve(Breast, V(32.5, 60.0), V(29.5, 50.0), V(31.0, 38.0), 4, true);
			Curve(Breast, V(31.0, 38.0), V(33.0, 29.0), V(28.0, 24.0), 4, true);
			I.Set(M::Metal, R::Pillow, 2.8f, 0.45f, 1.6f);
			I.Poly(Breast);
			TArray<V> Placard = { V(34.0, 60.0) };
			Curve(Placard, V(34.0, 60.0), V(42.0, 50.0), V(50.0, 41.0), 5, true);
			Curve(Placard, V(50.0, 41.0), V(58.0, 50.0), V(66.0, 60.0), 5, true);
			Curve(Placard, V(66.0, 60.0), V(50.0, 65.0), V(34.0, 60.0), 4, true);
			I.Set(M::Metal, R::Pillow, 3.6f, 0.4f, 1.2f);
			I.Poly(Placard);
			I.Set(M::Metal, R::Ridge, 5.f, 0.35f);
			for (double X : { 45.0, 50.0, 55.0 })
			{
				I.Stroke({ V(50.0 + (X - 50.0) * 0.2, 47.0), V(X, 61.0) }, { 0.25, 0.6 });
			}
			I.Set(M::Metal, R::Dome, 5.f, 0.85f);
			I.Stroke({ V(38.0, 17.0), V(50.0, 26.5), V(62.0, 17.0) }, { 1.6, 1.7, 1.6 });
			I.Stroke({ V(29.0, 24.5), V(32.0, 29.0), V(31.5, 37.0) }, { 1.3, 1.4, 1.3 });
			I.Stroke({ V(71.0, 24.5), V(68.0, 29.0), V(68.5, 37.0) }, { 1.3, 1.4, 1.3 });
			I.Set(M::Hole, R::Flat, 6.8f);
			for (int32 k = 0; k < 10; ++k)
			{
				const double T = (k + 0.5) / 10.0;
				const V P = V(38.0, 17.0) * ((1 - T) * (1 - T)) + V(50.0, 26.5) * (2 * (1 - T) * T) + V(62.0, 17.0) * (T * T);
				I.Rod(P + V(-0.6, -1.0), P + V(0.6, 1.0), 0.25);   // roping on the neck roll
			}
			I.Set(M::Leather, R::Bevel, 3.6f, 0.4f, 0.8f);
			I.Box(31.0, 15.0, 36.0, 22.0);
			I.Box(64.0, 15.0, 69.0, 22.0);
			I.Set(M::Gold, R::Bevel, 4.4f, 0.4f, 0.6f);
			I.Box(31.3, 16.8, 35.7, 20.0);
			I.Box(64.3, 16.8, 68.7, 20.0);
			I.Set(M::Iron, R::Dome, 5.6f);
			I.Circle(V(50.0, 44.0), 1.1);
			for (const V& P : { V(32.0, 62.0), V(68.0, 62.0), V(30.5, 67.5), V(69.5, 67.5), V(29.5, 72.5), V(70.5, 72.5) })
			{
				I.Circle(P, 0.9);
			}
			I.MoveAll(0.0, 6.0);   // centred in the box now the tassets are gone
			break;
		}
		case EItemType::ChainArmour:
		{
			// A shirt laid out flat: broad shoulders, sleeves angled down to the elbow, a straight body to
			// the hips with a straight hem.
			TArray<V> Shirt = { V(42.0, 17.0), V(58.0, 17.0), V(70.0, 21.0), V(90.0, 41.0), V(83.0, 49.0), V(69.0, 38.0),
				V(71.0, 84.0), V(29.0, 84.0), V(31.0, 38.0), V(17.0, 49.0), V(10.0, 41.0), V(30.0, 21.0) };
			if (bLeather)
			{
				// A quilted leather jack: stitched in channels, with a standing collar and toggles down the front.
				I.Set(M::Hide, R::Pillow, 1.f, 0.35f, 1.6f);
				I.Poly(Shirt);
				I.Set(M::Hole, R::Flat, 1.6f);
				for (double X = 34.0; X < 68.0; X += 4.0)
				{
					if (FMath::Abs(X - 50.0) > 1.5) I.Rod(V(X, 30.0), V(X + 0.3, 81.0), 0.3);
				}
				for (int32 k = 0; k < 4; ++k)
				{
					I.Rod(V(31.0 - k * 4.0, 25.0 + k * 4.0), V(20.0 - k * 2.0, 43.0 + k * 0.5), 0.3);
					I.Rod(V(69.0 + k * 4.0, 25.0 + k * 4.0), V(80.0 + k * 2.0, 43.0 + k * 0.5), 0.3);
				}
				I.Rod(V(50.0, 26.0), V(50.0, 83.0), 0.45);
				I.Set(M::Leather, R::Dome, 3.f, 0.6f);
				I.Poly({ V(40.0, 14.0), V(60.0, 14.0), V(58.0, 24.0), V(42.0, 24.0) });
				I.Set(M::Gold, R::Dome, 3.6f);
				for (double Y = 31.0; Y < 80.0; Y += 9.0)
				{
					I.Circle(V(50.0, Y), 1.3);
				}
				I.MoveAll(0.0, 2.0);
				break;
			}
			// Riveted mail: the fine weave over the whole shirt, a leather-lined collar, brass rings at the
			// hem and cuffs.
			I.Set(M::Mail, R::Pillow, 1.f, 0.3f, 2.f);
			I.Poly(Shirt);
			I.Set(M::MailBrass, R::Bevel, 1.6f, 0.3f, 1.f);
			I.Poly({ V(29.2, 79.5), V(70.8, 79.5), V(71.0, 84.0), V(29.0, 84.0) });
			I.Poly({ V(86.5, 37.5), V(90.0, 41.0), V(83.0, 49.0), V(79.5, 45.8) });
			I.Poly({ V(13.5, 37.5), V(10.0, 41.0), V(17.0, 49.0), V(20.5, 45.8) });
			I.Set(M::Leather, R::Dome, 2.6f, 0.6f);
			I.Stroke({ V(41.0, 17.0), V(50.0, 23.0), V(59.0, 17.0) }, { 2.0, 2.2, 2.0 });
			I.Set(M::Hole, R::Flat, 1.2f);
			I.Poly({ V(43.5, 16.0), V(56.5, 16.0), V(50.0, 21.0) });
			I.MoveAll(0.0, 2.0);
			break;
		}
		case EItemType::PlateLegs:
		{
			// One leg's harness, front on: a long cuisse with a rolled top, lames over the knee, a domed
			// poleyn with a heart-shaped side wing, and a closed greave shaped to the calf.
			TArray<V> Cuisse = { V(34.0, 9.0), V(65.0, 9.0) };
			Curve(Cuisse, V(65.0, 9.0), V(64.0, 30.0), V(60.0, 44.0), 4, true);
			Cuisse.Add(V(40.0, 44.0));
			Curve(Cuisse, V(40.0, 44.0), V(35.0, 28.0), V(34.0, 9.0), 4, true);
			I.Set(M::Metal, R::Pillow, 1.f, 0.55f, 1.6f);
			I.Poly(Cuisse);
			I.Set(M::Metal, R::Dome, 2.f, 0.8f);
			I.Stroke({ V(34.0, 10.0), V(49.5, 12.0), V(65.0, 10.0) }, { 1.6, 1.7, 1.6 });
			TArray<V> Greave = { V(41.0, 61.0), V(59.0, 61.0) };
			Curve(Greave, V(59.0, 61.0), V(63.0, 70.0), V(57.0, 86.0), 4, true);
			Greave.Add(V(58.5, 92.0));
			Greave.Add(V(41.5, 92.0));
			Greave.Add(V(43.0, 86.0));
			Curve(Greave, V(43.0, 86.0), V(37.0, 70.0), V(41.0, 61.0), 4, true);
			I.Set(M::Metal, R::Pillow, 1.f, 0.55f, 1.6f);
			I.Poly(Greave);
			I.Set(M::Metal, R::Ridge, 2.4f, 0.3f);
			I.Stroke({ V(50.0, 63.0), V(50.0, 76.0), V(50.0, 89.0) }, { 1.2, 1.8, 1.2 });
			I.Set(M::Metal, R::Bevel, 1.8f, 0.4f, 1.f);
			I.Poly({ V(39.5, 42.0), V(60.5, 42.0), V(60.0, 47.0), V(40.0, 47.0) });
			I.Poly({ V(40.5, 57.0), V(59.5, 57.0), V(59.0, 62.0), V(41.0, 62.0) });
			TArray<V> Wing = { V(54.0, 47.0) };
			Curve(Wing, V(54.0, 47.0), V(63.0, 43.0), V(66.5, 49.0), 4, true);
			Curve(Wing, V(66.5, 49.0), V(66.0, 53.0), V(62.0, 53.5), 3, true);
			Curve(Wing, V(62.0, 53.5), V(66.0, 54.5), V(65.0, 58.0), 3, true);
			Curve(Wing, V(65.0, 58.0), V(60.0, 60.0), V(54.0, 57.0), 3, true);
			I.Set(M::Metal, R::Bevel, 2.4f, 0.45f, 1.5f);
			I.Poly(Wing);
			I.Set(M::Metal, R::Dome, 3.4f, 0.85f);
			I.Circle(V(50.0, 52.0), 7.2);
			I.Set(M::Leather, R::Bevel, 2.f, 0.4f, 0.8f);
			I.Poly({ V(35.0, 20.0), V(64.5, 20.0), V(64.3, 23.5), V(35.3, 23.5) });
			I.Poly({ V(36.5, 33.0), V(62.5, 33.0), V(62.0, 36.5), V(37.0, 36.5) });
			I.Set(M::Gold, R::Bevel, 2.8f, 0.4f, 0.6f);
			I.Box(58.0, 19.2, 62.0, 24.3);
			I.Box(56.5, 32.2, 60.5, 37.3);
			I.Set(M::Iron, R::Dome, 3.6f);
			for (const V& P : { V(50.0, 45.0), V(50.0, 59.5), V(40.0, 66.0), V(40.5, 80.0), V(37.0, 14.0), V(62.0, 14.0) })
			{
				I.Circle(P, 0.9);
			}
			break;
		}
		case EItemType::Boots:
		{
			if (bLeather)
			{
				// A riding boot: a tall shaft, a folded cuff, two buckled straps, a stitched toe cap, a
				// stacked heel and a sole.
				TArray<V> Boot = { V(31.0, 12.0), V(58.0, 12.0), V(57.0, 40.0), V(58.0, 58.0) };
				Curve(Boot, V(58.0, 58.0), V(66.0, 66.0), V(78.0, 70.0), 4, true);
				Curve(Boot, V(78.0, 70.0), V(87.0, 74.0), V(86.0, 83.0), 4, true);
				Boot.Add(V(29.0, 83.0));
				Boot.Add(V(30.0, 60.0));
				I.Set(M::Metal, R::Pillow, 1.f, 0.5f, 1.6f);
				I.Poly(Boot);
				I.Set(M::Iron, R::Bevel, 1.8f, 0.4f, 1.f);
				I.Poly({ V(28.0, 82.0), V(87.0, 82.0), V(86.5, 87.0), V(28.0, 87.0) });
				I.Set(M::Iron, R::Bevel, 2.4f, 0.4f, 1.f);
				I.Poly({ V(28.0, 80.0), V(41.0, 80.0), V(40.0, 90.0), V(29.0, 90.0) });
				I.Set(M::Hole, R::Flat, 1.6f);
				I.Stroke({ V(64.0, 68.0), V(68.0, 75.0), V(68.0, 81.0) }, { 0.35, 0.35, 0.35 });
				for (double X = 70.0; X < 85.0; X += 2.6)
				{
					I.Circle(V(X, 77.0 - (X - 70.0) * 0.12), 0.35);
				}
				I.Set(M::Leather, R::Bevel, 2.2f, 0.4f, 0.8f);
				I.Poly({ V(30.0, 47.0), V(58.0, 46.0), V(58.0, 50.5), V(30.0, 51.5) });
				I.Poly({ V(30.0, 61.0), V(60.5, 60.0), V(62.0, 64.5), V(30.0, 65.5) });
				I.Set(M::Gold, R::Bevel, 3.f, 0.4f, 0.6f);
				I.Box(51.0, 45.5, 55.5, 51.5);
				I.Box(54.0, 59.5, 58.5, 65.5);
				I.Set(M::Leather, R::Bevel, 2.4f, 0.5f, 1.6f);
				I.Poly({ V(28.0, 9.0), V(61.0, 9.0), V(60.0, 22.0), V(29.0, 22.0) });
				break;
			}
			// An armoured foot, side on, toe to the right: the foot of a greave, a heel plate, a gothic
			// sabaton of overlapping lames running to a pointed toe, a leather sole and a rowel spur.
			TArray<V> Lower = { V(31.0, 18.0), V(51.0, 18.0) };
			Curve(Lower, V(51.0, 18.0), V(50.0, 40.0), V(54.0, 59.0), 4, true);
			Lower.Add(V(29.0, 61.0));
			Curve(Lower, V(29.0, 61.0), V(32.0, 40.0), V(31.0, 18.0), 4, true);
			I.Set(M::Metal, R::Pillow, 1.f, 0.55f, 1.6f);
			I.Poly(Lower);
			I.Set(M::Metal, R::Dome, 1.8f, 0.8f);
			I.Stroke({ V(31.0, 19.0), V(41.0, 20.0), V(51.0, 19.0) }, { 1.4, 1.5, 1.4 });
			I.Set(M::Metal, R::Ridge, 2.4f, 0.3f);
			I.Stroke({ V(49.5, 21.0), V(49.0, 40.0), V(52.0, 57.0) }, { 0.9, 1.3, 0.9 });
			I.Set(M::Iron, R::Dome, 3.f);
			I.Circle(V(33.0, 30.0), 0.9);
			I.Circle(V(32.5, 48.0), 0.9);
			I.Set(M::Leather, R::Bevel, 1.2f, 0.4f, 1.f);
			I.Poly({ V(27.0, 80.0), V(91.0, 80.0), V(91.0, 84.0), V(27.0, 84.0) });
			I.Set(M::Metal, R::Dome, 1.8f, 0.6f);
			I.Poly({ V(29.0, 56.0), V(42.0, 58.0), V(42.0, 81.0), V(28.0, 81.0), V(26.5, 68.0) });
			// The toe cap, then lames stepping back up the instep, each lying over the one in front.
			I.Set(M::Metal, R::Ridge, 2.f, 0.45f);
			I.Poly({ V(74.0, 70.0), V(80.0, 72.5), V(93.0, 80.0), V(74.0, 81.0) });
			const int32 Lames = 6;
			for (int32 k = 0; k < Lames; ++k)
			{
				const double U0 = 1.0 - (k + 1.0) / Lames, U1 = 1.0 - static_cast<double>(k) / Lames;
				auto Instep = [](double U) { return V(42.0 + U * 34.0, 57.0 + U * U * 14.0); };
				const V A = Instep(U0), B = Instep(FMath::Min(1.0, U1 + 0.05));
				I.Set(M::Metal, R::Dome, 2.2f + k * 0.25f, 0.55f);
				I.Poly({ A + V(0.0, -1.0), B + V(0.0, -1.0), V(B.X + 1.0, 81.0), V(A.X, 81.0) });
			}
			I.Set(M::Iron, R::Dome, 4.4f);
			for (int32 k = 0; k < Lames; ++k)
			{
				I.Circle(V(46.0 + k * 5.4, 77.0), 0.7);
			}
			I.Set(M::Gold, R::Bevel, 4.6f, 0.4f, 0.6f);
			I.Stroke({ V(29.0, 70.0), V(19.0, 72.0) }, { 1.2, 1.0 });
			I.Set(M::Gold, R::Ridge, 4.8f, 0.4f);
			for (int32 k = 0; k < 8; ++k)
			{
				const double A = k * PI / 4.0;
				I.Stroke({ V(16.0, 72.0), V(16.0, 72.0) + V(FMath::Cos(A), FMath::Sin(A)) * 4.6 }, { 0.8, 0.0 });
			}
			I.Set(M::Gold, R::Dome, 5.f);
			I.Circle(V(16.0, 72.0), 1.3);
			break;
		}
		case EItemType::Gloves:
		{
			if (bLeather)
			{
				// A leather glove: fingers with seams, a thumb, a flared stitched cuff and a buckled wrist strap.
				for (int32 k = 0; k < 4; ++k)
				{
					const double X = 38.5 + k * 7.6;
					I.Set(M::Metal, R::Dome, 1.f, 0.85f);
					I.Rod(V(X - (k - 1.5) * 0.6, k == 0 || k == 3 ? 23.0 : 16.0), V(X, 50.0), 3.4);
				}
				I.Rod(V(36.0, 64.0), V(19.0, 46.0), 3.8);
				I.Set(M::Metal, R::Dome, 1.4f, 0.45f);
				I.Poly({ V(33.0, 46.0), V(67.0, 46.0), V(66.0, 72.0), V(34.0, 72.0) });
				I.Set(M::Hole, R::Flat, 2.f);
				for (int32 k = 0; k < 3; ++k)
				{
					I.Rod(V(42.3 + k * 7.6, 30.0), V(42.3 + k * 7.6, 50.0), 0.3);
				}
				I.Stroke({ V(36.0, 52.0), V(50.0, 54.0), V(64.0, 52.0) }, { 0.3, 0.3, 0.3 });
				I.Set(M::Metal, R::Bevel, 2.f, 0.4f, 1.8f);
				I.Poly({ V(34.0, 71.0), V(66.0, 71.0), V(73.0, 92.0), V(27.0, 92.0) });
				I.Set(M::Hole, R::Flat, 2.6f);
				for (double X = 30.0; X < 71.0; X += 3.0)
				{
					I.Circle(V(X, 89.0), 0.35);
				}
				I.Set(M::Leather, R::Bevel, 2.8f, 0.4f, 0.8f);
				I.Box(33.0, 72.0, 67.0, 76.0);
				I.Set(M::Gold, R::Bevel, 3.4f, 0.4f, 0.6f);
				I.Box(57.0, 71.4, 62.0, 76.6);
				break;
			}
			// A gothic gauntlet, back of the right hand: fingers of small scales over the glove, a fluted
			// knuckle plate with bosses, overlapping metacarpal lames, and a flared, pointed, fluted cuff.
			for (int32 k = 0; k < 4; ++k)
			{
				const double X0 = 38.5 + k * 7.6;
				const double X1 = X0 + (k - 1.5) * 1.0;
				const double TopY = k == 0 || k == 3 ? 22.0 : 14.0;
				I.Set(M::Leather, R::Dome, 1.f);
				I.Rod(V(X1, TopY), V(X0, 47.0), 2.9);
				const int32 Scales = 5;
				for (int32 s = 0; s < Scales; ++s)
				{
					const double T0 = static_cast<double>(s) / Scales, T1 = (s + 1.0) / Scales;
					const V A(FMath::Lerp(X1, X0, T0), FMath::Lerp(TopY, 47.0, T0));
					const V B(FMath::Lerp(X1, X0, T1), FMath::Lerp(TopY, 47.0, T1));
					I.Set(M::Metal, R::Dome, 1.6f + (Scales - s) * 0.2f, 0.75f);
					I.Rod(A + (B - A) * 0.12, B - (B - A) * 0.18, 2.95 - s * 0.05);
				}
			}
			I.Set(M::Leather, R::Dome, 1.f);
			I.Rod(V(36.0, 64.0), V(19.0, 46.0), 3.5);
			for (int32 s = 0; s < 3; ++s)
			{
				const V A = FMath::Lerp(V(19.0, 46.0), V(36.0, 64.0), s / 3.0 + 0.04);
				const V B = FMath::Lerp(V(19.0, 46.0), V(36.0, 64.0), (s + 1) / 3.0 - 0.06);
				I.Set(M::Metal, R::Dome, 2.f + s * 0.2f, 0.75f);
				I.Rod(A, B, 3.4);
			}
			I.Set(M::Metal, R::Bevel, 2.f, 0.4f, 1.6f);
			for (int32 k = 0; k < 3; ++k)
			{
				const double Y = 50.0 + k * 7.0;
				TArray<V> Lame;
				Curve(Lame, V(33.5, Y), V(50.0, Y - 2.0), V(66.5, Y), 5);
				Curve(Lame, V(66.5, Y + 8.0), V(50.0, Y + 6.0), V(33.5, Y + 8.0), 5);
				I.Set(M::Metal, R::Dome, 2.f + k * 0.35f, 0.5f);
				I.Poly(Lame);
			}
			I.Set(M::Metal, R::Dome, 3.4f, 0.7f);
			I.Stroke({ V(33.0, 48.0), V(50.0, 45.5), V(67.0, 48.0) }, { 2.8, 3.0, 2.8 });
			I.Set(M::Metal, R::Dome, 4.6f, 0.8f);
			for (int32 k = 0; k < 4; ++k)
			{
				I.Circle(V(38.5 + k * 7.6, 47.0 - (k == 1 || k == 2 ? 1.2 : 0.4)), 2.0);
			}
			TArray<V> Cuff = { V(31.0, 72.0), V(69.0, 72.0), V(74.0, 86.0) };
			Curve(Cuff, V(74.0, 86.0), V(62.0, 90.0), V(50.0, 98.0), 3, true);
			Curve(Cuff, V(50.0, 98.0), V(38.0, 90.0), V(26.0, 86.0), 3, true);
			I.Set(M::Metal, R::Bevel, 2.6f, 0.45f, 2.f);
			I.Poly(Cuff);
			I.Set(M::Metal, R::Ridge, 3.6f, 0.6f);
			for (double X : { 36.0, 43.0, 50.0, 57.0, 64.0 })
			{
				const double BottomY = 86.0 + (1.0 - FMath::Abs(X - 50.0) / 24.0) * 10.0;
				I.Stroke({ V(50.0 + (X - 50.0) * 0.7, 74.0), V(X + (X - 50.0) * 0.35, BottomY - 2.0) }, { 0.35, 0.8 });
			}
			I.Set(M::Metal, R::Dome, 4.f, 0.8f);
			I.Stroke({ V(26.5, 86.5), V(38.0, 90.5), V(50.0, 97.5), V(62.0, 90.5), V(73.5, 86.5) }, { 1.3, 1.3, 1.4, 1.3, 1.3 });
			I.Set(M::Iron, R::Dome, 4.4f);
			I.Circle(V(34.0, 75.0), 0.9);
			I.Circle(V(66.0, 75.0), 0.9);
			break;
		}
		case EItemType::Ring:
		{
			// A ring tilted towards you: a domed band (the near side thicker), a gold bezel on top and a cut
			// stone held by four claws.
			I.Set(M::Metal, R::Dome, 1.f, 0.9f);
			I.Ring(V(50.0, 62.0), 17.0, 23.0, 0.78);
			TArray<V> Front;
			Arc(Front, V(50.0, 62.0), 20.0, 15.0, 165.0, 14, 0.78);
			TArray<double> FrontR;
			for (int32 i = 0; i < Front.Num(); ++i) FrontR.Add(3.7);
			I.Set(M::Metal, R::Dome, 2.f, 0.9f);
			I.Stroke(Front, FrontR);
			I.Set(M::Metal, R::Dome, 2.2f, 0.9f);
			I.Stroke({ V(37.0, 50.0), V(42.0, 44.5) }, { 3.4, 2.6 });
			I.Stroke({ V(63.0, 50.0), V(58.0, 44.5) }, { 3.4, 2.6 });
			I.Set(M::Gold, R::Bevel, 2.6f, 0.5f, 1.6f);
			I.Poly({ V(39.0, 36.0), V(61.0, 36.0), V(57.5, 46.0), V(42.5, 46.0) });
			I.Set(M::Gem, R::Ridge, 3.4f, 0.65f);
			I.Poly({ V(43.0, 13.0), V(57.0, 13.0), V(63.0, 23.0), V(57.0, 37.0), V(43.0, 37.0), V(37.0, 23.0) });
			I.Set(M::Gold, R::Ridge, 4.6f, 0.5f);
			for (const V& P : { V(39.5, 18.0), V(60.5, 18.0), V(40.5, 33.0), V(59.5, 33.0) })
			{
				I.Stroke({ P + V(0.0, 3.0), P }, { 1.3, 0.5 });
			}
			break;
		}
		case EItemType::Necklace:
		{
			// A chain of alternating links (one face-on, one edge-on), and a pendant: a gold setting
			// beaded round a stone, hanging from a bail.
			for (int32 k = 0; k < 23; ++k)
			{
				const double A = FMath::DegreesToRadians(12.0 + 156.0 * (k + 0.5) / 23.0);
				const V C = V(50.0, 18.0) + V(FMath::Cos(A), FMath::Sin(A)) * 37.0;
				if (k % 2 == 0)
				{
					I.Set(M::Metal, R::Dome, 1.f, 0.9f);
					I.Ring(C, 1.0, 2.4);
				}
				else
				{
					const V Tangent(-FMath::Sin(A), FMath::Cos(A));
					I.Set(M::Metal, R::Dome, 1.4f, 0.9f);
					I.Rod(C - Tangent * 2.0, C + Tangent * 2.0, 1.0);
				}
			}
			I.Set(M::Gold, R::Dome, 1.6f, 0.9f);
			I.Ring(V(50.0, 57.5), 1.3, 3.2);
			TArray<V> Setting;
			Curve(Setting, V(50.0, 60.0), V(64.0, 66.0), V(61.0, 78.0), 5);
			Curve(Setting, V(61.0, 78.0), V(57.0, 88.0), V(50.0, 93.0), 4, true);
			Curve(Setting, V(50.0, 93.0), V(43.0, 88.0), V(39.0, 78.0), 4, true);
			Curve(Setting, V(39.0, 78.0), V(36.0, 66.0), V(50.0, 60.0), 5, true);
			I.Set(M::Gold, R::Bevel, 1.8f, 0.5f, 1.6f);
			I.Poly(Setting);
			I.Set(M::Gold, R::Dome, 2.6f);
			for (int32 k = 0; k < Setting.Num(); k += 2)
			{
				I.Circle(V(50.0, 76.0) + (Setting[k] - V(50.0, 76.0)) * 0.9, 0.9);
			}
			TArray<V> Stone;
			Curve(Stone, V(50.0, 64.0), V(59.0, 69.0), V(57.0, 78.0), 4);
			Curve(Stone, V(57.0, 78.0), V(54.0, 86.0), V(50.0, 88.0), 3, true);
			Curve(Stone, V(50.0, 88.0), V(46.0, 86.0), V(43.0, 78.0), 3, true);
			Curve(Stone, V(43.0, 78.0), V(41.0, 69.0), V(50.0, 64.0), 4, true);
			I.Set(M::Gem, R::Ridge, 3.f, 0.6f);
			I.Poly(Stone);
			break;
		}
		case EItemType::Bracelet:
		{
			// A bangle seen at a slant: the far side shadowed inside, a thick near side with an engraved
			// band, and three stones in gold settings.
			I.Set(M::Iron, R::Flat, 0.5f);
			I.Ring(V(50.0, 52.0), 22.0, 27.5, 0.55);
			I.Set(M::Metal, R::Dome, 1.f, 0.9f);
			I.Ring(V(50.0, 52.0), 26.5, 35.5, 0.55);
			TArray<V> Near;
			Arc(Near, V(50.0, 52.0), 31.0, 4.0, 176.0, 14, 0.55);
			TArray<double> NearR;
			for (int32 i = 0; i < Near.Num(); ++i) NearR.Add(5.2);
			I.Set(M::Metal, R::Dome, 1.8f, 0.85f);
			I.Stroke(Near, NearR);
			I.Set(M::Hole, R::Flat, 4.8f);
			for (double Off : { -2.6, 2.6 })
			{
				TArray<V> Line;
				Arc(Line, V(50.0, 52.0 + Off), 31.0, 14.0, 166.0, 16, 0.55);
				TArray<double> LineR;
				for (int32 i = 0; i < Line.Num(); ++i) LineR.Add(0.3);
				I.Stroke(Line, LineR);
			}
			for (double Deg : { 55.0, 90.0, 125.0 })
			{
				const double A = FMath::DegreesToRadians(Deg);
				const V P(50.0 + FMath::Cos(A) * 31.0, 52.0 + FMath::Sin(A) * 31.0 * 0.55);
				I.Set(M::Gold, R::Bevel, 5.f, 0.5f, 1.2f);
				I.Circle(P, 4.6);
				I.Set(M::Gem, R::Dome, 6.f, 0.9f);
				I.Circle(P, 3.1);
			}
			break;
		}
		case EItemType::Backpack:
		{
			// A rucksack: a bedroll strapped on top, a dyed leather body, a flap with gold buckles, a front
			// pocket, straps and stitching.
			I.Set(M::Cloth, R::Dome, 1.f, 0.85f);
			I.Color = FLinearColor(0.42f, 0.34f, 0.22f);
			I.Grain = 0.f;
			I.Rod(V(23.0, 17.0), V(77.0, 17.0), 7.0);
			I.Set(M::Hole, R::Flat, 1.4f);
			for (double X : { 30.0, 50.0, 70.0 })
			{
				I.Rod(V(X, 11.0), V(X - 1.0, 23.0), 0.35);
			}
			I.Set(M::Hide, R::Pillow, 1.f, 0.4f, 2.f);
			I.Poly(RoundRect(24.0, 22.0, 76.0, 90.0, 9.0));
			I.Set(M::Leather, R::Bevel, 2.f, 0.45f, 2.f);
			TArray<V> Flap = { V(22.0, 22.0), V(78.0, 22.0), V(78.0, 42.0) };
			Curve(Flap, V(78.0, 42.0), V(77.0, 50.0), V(68.0, 50.0), 4, true);
			Flap.Add(V(32.0, 50.0));
			Curve(Flap, V(32.0, 50.0), V(23.0, 50.0), V(22.0, 42.0), 4, true);
			I.Poly(Flap);
			I.Set(M::Leather, R::Bevel, 2.f, 0.45f, 1.8f);
			I.Poly(RoundRect(33.0, 58.0, 67.0, 84.0, 5.0));
			I.Set(M::Leather, R::Bevel, 2.8f, 0.4f, 1.2f);
			I.Poly(RoundRect(33.0, 58.0, 67.0, 66.0, 3.0));
			I.Set(M::Leather, R::Bevel, 3.4f, 0.4f, 0.8f);
			I.Box(35.5, 10.0, 39.5, 26.0);
			I.Box(60.5, 10.0, 64.5, 26.0);
			I.Box(35.5, 44.0, 39.5, 90.0);
			I.Box(60.5, 44.0, 64.5, 90.0);
			I.Set(M::Gold, R::Bevel, 4.f, 0.4f, 0.8f);
			for (double X : { 37.5, 62.5 })
			{
				I.Box(X - 3.6, 50.0, X + 3.6, 56.0);
				I.Set(M::Hole, R::Flat, 4.6f);
				I.Box(X - 1.8, 51.6, X + 1.8, 54.4);
				I.Set(M::Gold, R::Bevel, 4.f, 0.4f, 0.8f);
			}
			I.Set(M::Hole, R::Flat, 2.6f);
			for (double X = 25.0; X < 76.0; X += 3.2)
			{
				I.Rod(V(X, 45.0), V(X + 1.5, 45.0), 0.3);
			}
			for (double X = 35.0; X < 66.0; X += 3.2)
			{
				I.Rod(V(X, 81.0), V(X + 1.5, 81.0), 0.3);
			}
			break;
		}
		default:
			break;
		}
		return I;
	}

	// ---- Painting ------------------------------------------------------------------------------

	float Hash(int32 X, int32 Y, int32 Seed)
	{
		uint32 H = static_cast<uint32>(X) * 374761393u + static_cast<uint32>(Y) * 668265263u + static_cast<uint32>(Seed) * 2147483647u;
		H = (H ^ (H >> 13)) * 1274126177u;
		H ^= H >> 16;
		return static_cast<float>(H & 0xFFFFFF) / 16777215.f;
	}

	float ValueNoise(float X, float Y, int32 Seed)
	{
		const int32 X0 = FMath::FloorToInt(X), Y0 = FMath::FloorToInt(Y);
		const float FX = X - X0, FY = Y - Y0;
		const float SX = FX * FX * (3.f - 2.f * FX), SY = FY * FY * (3.f - 2.f * FY);
		const float A = Hash(X0, Y0, Seed), B = Hash(X0 + 1, Y0, Seed), C = Hash(X0, Y0 + 1, Seed), E = Hash(X0 + 1, Y0 + 1, Seed);
		return FMath::Lerp(FMath::Lerp(A, B, SX), FMath::Lerp(C, E, SX), SY);
	}

	float Fbm(float X, float Y, int32 Seed)
	{
		return ValueNoise(X, Y, Seed) * 0.55f + ValueNoise(X * 2.1f, Y * 2.1f, Seed + 7) * 0.3f + ValueNoise(X * 4.3f, Y * 4.3f, Seed + 13) * 0.15f;
	}

	/** Signed distance inside a piece (positive inside), in icon units. */
	double Inside(const FIconPiece& P, const V& Q)
	{
		switch (P.Shape)
		{
		case EIconShape::Circle:
		{
			const V Dq(Q.X - P.A.X, (Q.Y - P.A.Y) / P.SquashY);
			return P.R0 - Dq.Size();
		}
		case EIconShape::Annulus:
		{
			const V Dq(Q.X - P.A.X, (Q.Y - P.A.Y) / P.SquashY);
			return (P.R1 - P.R0) * 0.5 - FMath::Abs(Dq.Size() - (P.R0 + P.R1) * 0.5);
		}
		case EIconShape::Capsule:
		{
			const V Ab = P.B - P.A;
			const double L2 = FVector2D::DotProduct(Ab, Ab);
			const double T = L2 > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Q - P.A, Ab) / L2, 0.0, 1.0) : 0.0;
			return P.R0 - (Q - (P.A + Ab * T)).Size();
		}
		case EIconShape::Stroke:
		{
			double Best = -1e9;
			for (int32 i = 0; i + 1 < P.Points.Num(); ++i)
			{
				const V A = P.Points[i], Bb = P.Points[i + 1];
				const V Ab = Bb - A;
				const double L2 = FVector2D::DotProduct(Ab, Ab);
				const double T = L2 > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Q - A, Ab) / L2, 0.0, 1.0) : 0.0;
				const double Rad = FMath::Lerp(static_cast<double>(P.Radii[i]), static_cast<double>(P.Radii[i + 1]), T);
				Best = FMath::Max(Best, Rad - (Q - (A + Ab * T)).Size());
			}
			return Best;
		}
		default:
		{
			// Any simple outline: inside by the even-odd rule, distance to the nearest edge.
			const int32 N = P.Points.Num();
			bool bIn = false;
			double Best = 1e9;
			for (int32 i = 0, j = N - 1; i < N; j = i++)
			{
				const V A = P.Points[j], Bb = P.Points[i];
				if (((Bb.Y > Q.Y) != (A.Y > Q.Y)) && (Q.X < (A.X - Bb.X) * (Q.Y - Bb.Y) / (A.Y - Bb.Y) + Bb.X))
				{
					bIn = !bIn;
				}
				const V Ab = Bb - A;
				const double L2 = FVector2D::DotProduct(Ab, Ab);
				const double T = L2 > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Q - A, Ab) / L2, 0.0, 1.0) : 0.0;
				Best = FMath::Min(Best, (Q - (A + Ab * T)).Size());
			}
			return bIn ? Best : -Best;
		}
		}
	}

	/** How deep the piece goes at its deepest (for the dome and ridge profiles). */
	double Thickness(const FIconPiece& P)
	{
		switch (P.Shape)
		{
		case EIconShape::Circle:  return P.R0 * FMath::Min(1.f, P.SquashY);
		case EIconShape::Annulus: return (P.R1 - P.R0) * 0.5 * FMath::Min(1.f, P.SquashY);
		case EIconShape::Capsule: return P.R0;
		case EIconShape::Stroke:
		{
			float Most = 0.f;
			for (float Rr : P.Radii) Most = FMath::Max(Most, Rr);
			return FMath::Max(0.3f, Most);
		}
		default:
		{
			// The deepest point inside the outline, found on a grid.
			FBox2D Box(ForceInit);
			for (const V& Pt : P.Points) Box += Pt;
			double Most = 0.3;
			for (int32 y = 0; y <= 24; ++y)
			{
				for (int32 x = 0; x <= 24; ++x)
				{
					const V Q(FMath::Lerp(Box.Min.X, Box.Max.X, x / 24.0), FMath::Lerp(Box.Min.Y, Box.Max.Y, y / 24.0));
					Most = FMath::Max(Most, Inside(P, Q));
				}
			}
			return Most;
		}
		}
	}

	FBox2D Bounds(const FIconPiece& P)
	{
		switch (P.Shape)
		{
		case EIconShape::Circle:  return FBox2D(P.A - V(P.R0, P.R0 * P.SquashY), P.A + V(P.R0, P.R0 * P.SquashY));
		case EIconShape::Annulus: return FBox2D(P.A - V(P.R1, P.R1 * P.SquashY), P.A + V(P.R1, P.R1 * P.SquashY));
		case EIconShape::Capsule: return FBox2D(V(FMath::Min(P.A.X, P.B.X) - P.R0, FMath::Min(P.A.Y, P.B.Y) - P.R0), V(FMath::Max(P.A.X, P.B.X) + P.R0, FMath::Max(P.A.Y, P.B.Y) + P.R0));
		case EIconShape::Stroke:
		{
			FBox2D Box(ForceInit);
			for (int32 i = 0; i < P.Points.Num(); ++i)
			{
				Box += P.Points[i] - V(P.Radii[i], P.Radii[i]);
				Box += P.Points[i] + V(P.Radii[i], P.Radii[i]);
			}
			return Box;
		}
		default:
		{
			FBox2D Box(ForceInit);
			for (const V& Pt : P.Points)
			{
				Box += Pt;
			}
			return Box;
		}
		}
	}

	/** The way a piece's grain or brushing runs (radians). */
	float GrainOf(const FIconPiece& P)
	{
		if (P.Grain >= 0.f)
		{
			return P.Grain;
		}
		if (P.Shape == EIconShape::Capsule)
		{
			return static_cast<float>(FMath::Atan2(P.B.Y - P.A.Y, P.B.X - P.A.X));
		}
		if (P.Shape == EIconShape::Stroke && P.Points.Num() >= 2)
		{
			const V Dir = P.Points.Last() - P.Points[0];
			return static_cast<float>(FMath::Atan2(Dir.Y, Dir.X));
		}
		if (P.Shape == EIconShape::Poly && P.Points.Num() >= 2)
		{
			double Best = -1.0;
			float Angle = 0.f;
			for (int32 i = 0; i < P.Points.Num(); ++i)
			{
				const V E = P.Points[(i + 1) % P.Points.Num()] - P.Points[i];
				if (E.Size() > Best)
				{
					Best = E.Size();
					Angle = static_cast<float>(FMath::Atan2(E.Y, E.X));
				}
			}
			return Angle;
		}
		return 0.f;
	}

	float Height(const FIconPiece& P, double In, double Thick, const V& Q, const FBox2D& Box)
	{
		if (P.Mat == M::Hole)
		{
			return P.Lift - 1.4f;
		}
		const double W = P.Profile == R::Bevel ? FMath::Min<double>(P.BevelWidth, Thick) : Thick;
		const double T = FMath::Clamp(In / FMath::Max(W, 0.05), 0.0, 1.0);
		double H = 0.0;
		switch (P.Profile)
		{
		case R::Bevel:
		{
			// Rounded edges, and a faint swell across the whole face so its reflection isn't flat.
			const double Swell = FMath::Clamp(In / FMath::Max(Thick, 0.05), 0.0, 1.0);
			H = 1.0 - (1.0 - T) * (1.0 - T) + 0.35 * (Thick / FMath::Max(W, 0.05)) * 0.25 * FMath::Sqrt(FMath::Max(0.0, 1.0 - (1.0 - Swell) * (1.0 - Swell)));
			break;
		}
		case R::Dome:  H = FMath::Sqrt(FMath::Max(0.0, 1.0 - (1.0 - T) * (1.0 - T))); break;
		case R::Ridge: H = T * 0.82 + 0.18 * FMath::Sqrt(FMath::Max(0.0, 1.0 - (1.0 - T) * (1.0 - T))); break;
		case R::Pillow:
		{
			// A rounded edge, plus a smooth swell over the whole shape (no creases where edges meet).
			const V C = Box.GetCenter();
			const V Half = Box.GetSize() * 0.5;
			const double Ex = (Q.X - C.X) / FMath::Max(Half.X, 1.0), Ey = (Q.Y - C.Y) / FMath::Max(Half.Y, 1.0);
			const double Swell = FMath::Sqrt(FMath::Max(0.0, 1.0 - 0.8 * (Ex * Ex + Ey * Ey)));
			const double Edge = FMath::Clamp(In / FMath::Max<double>(P.BevelWidth, 0.05), 0.0, 1.0);
			return P.Lift + static_cast<float>(P.Depth * (P.BevelWidth * (1.0 - (1.0 - Edge) * (1.0 - Edge)) + 0.55 * FMath::Min(Half.X, Half.Y) * Swell * Edge));
		}
		default:       H = 0.0; break;
		}
		return P.Lift + static_cast<float>(H * W * P.Depth);
	}

	FLinearColor ToLinear(const FLinearColor& C)
	{
		return FLinearColor(FMath::Pow(FMath::Max(C.R, 0.f), 2.2f), FMath::Pow(FMath::Max(C.G, 0.f), 2.2f), FMath::Pow(FMath::Max(C.B, 0.f), 2.2f), 1.f);
	}

	float Encode(float L)
	{
		// A soft shoulder so highlights roll off instead of clipping flat, then gamma.
		const float Soft = L < 0.8f ? L : 0.8f + 0.2f * (1.f - FMath::Exp(-(L - 0.8f) / 0.2f));
		return FMath::Pow(FMath::Clamp(Soft, 0.f, 1.f), 1.f / 2.2f);
	}

	/**
	 * Riveted mail: rows of small rings, each row offset by half a ring and every ring overlapping its
	 * neighbours, tilted a little. Returns 0 in the gaps, up to 1 on top of a ring's wire.
	 */
	float MailBump(const V& Q)
	{
		const double RowGap = 1.9, ColGap = 2.3, Radius = 1.18, Wire = 0.44;
		const int32 Row0 = FMath::FloorToInt(Q.Y / RowGap);
		float Best = 0.f;
		for (int32 Row = Row0 - 1; Row <= Row0 + 1; ++Row)
		{
			const double Shift = (Row & 1) ? ColGap * 0.5 : 0.0;
			const int32 Col0 = FMath::FloorToInt((Q.X - Shift) / ColGap);
			for (int32 Col = Col0 - 1; Col <= Col0 + 1; ++Col)
			{
				const V C(Col * ColGap + Shift, Row * RowGap);
				const V Dq((Q.X - C.X), (Q.Y - C.Y) / 0.78);
				const double Dd = FMath::Abs(Dq.Size() - Radius);
				if (Dd < Wire)
				{
					Best = FMath::Max(Best, static_cast<float>(FMath::Sqrt(Wire * Wire - Dd * Dd) / Wire));
				}
			}
		}
		return Best;
	}

	struct FMatLook
	{
		FLinearColor Albedo;
		float Metallic;
		float Shininess;
		float Specular;
	};
}

namespace DelveIcons
{
	const TArray<FIconPiece>& ForType(EItemType Type, bool bLeather)
	{
		static TArray<TArray<FIconPiece>> Cache[2];
		const int32 Count = static_cast<int32>(EItemType::Backpack) + 1;
		TArray<TArray<FIconPiece>>& Set = Cache[bLeather ? 1 : 0];
		if (Set.Num() != Count)
		{
			Set.SetNum(Count);
			for (int32 t = 0; t < Count; ++t)
			{
				Set[t] = DelveIconsBuild::Build(static_cast<EItemType>(t), bLeather).Pieces;
			}
		}
		return Set[FMath::Clamp(static_cast<int32>(Type), 0, Count - 1)];
	}

	FPaintInput InputFor(const FItemData& Item)
	{
		FPaintInput In;
		In.Type = Item.Type;
		const int32 Tier = Dungeon::TierOf(Item.Level);
		In.TierColor = Dungeon::TierColor(Tier);
		In.bLeather = Dungeon::TypeInfo(Item.Type).bHide && (Tier == 0 || Tier == Dungeon::DragonTier);
		if (Item.IsMagical())
		{
			In.GemColor = Dungeon::ItemAccentColor(Item);
		}
		return In;
	}

	void Paint(const FPaintInput& In, int32 Size, TArray<uint8>& OutBGRA)
	{
		using namespace DelveIconsBuild;
		Size = FMath::Clamp(Size, 8, 512);
		const int32 SS = 2;                     // painted at twice the size, then averaged down
		const int32 N = Size * SS;
		const double Unit = 100.0 / N;          // icon units per painted pixel
		const TArray<FIconPiece>& Pieces = ForType(In.Type, In.bLeather);
		const int32 NumPieces = Pieces.Num();

		TArray<double> Thick;
		TArray<FBox2D> Boxes;
		TArray<FBox2D> Shapes;
		TArray<float> Grains;
		for (const FIconPiece& P : Pieces)
		{
			Thick.Add(Thickness(P));
			FBox2D Box = Bounds(P);
			Shapes.Add(Box);
			Box.Min -= V(1.0, 1.0);
			Box.Max += V(1.0, 1.0);
			Boxes.Add(Box);
			Grains.Add(GrainOf(P));
		}

		// 1. Height, the piece on top and the silhouette, per painted pixel.
		TArray<float> H;
		TArray<int32> Top;
		TArray<float> InsideTop;
		H.Init(0.f, N * N);
		Top.Init(INDEX_NONE, N * N);
		InsideTop.Init(0.f, N * N);
		for (int32 Y = 0; Y < N; ++Y)
		{
			for (int32 X = 0; X < N; ++X)
			{
				const V Q((X + 0.5) * Unit, (Y + 0.5) * Unit);
				for (int32 p = NumPieces - 1; p >= 0; --p)
				{
					if (!Boxes[p].IsInside(Q))
					{
						continue;
					}
					const double In0 = Inside(Pieces[p], Q);
					if (In0 > 0.0)
					{
						const int32 Idx = Y * N + X;
						Top[Idx] = p;
						InsideTop[Idx] = static_cast<float>(In0);
						H[Idx] = Height(Pieces[p], In0, Thick[p], Q, Shapes[p]);
						if (Pieces[p].Mat == M::Mail || Pieces[p].Mat == M::MailBrass)
						{
							H[Idx] += MailBump(Q) * 0.55f - 0.25f;
						}
						break;
					}
				}
			}
		}

		// 2. Occlusion: how much higher the neighbourhood is than each pixel (a box blur of height).
		const int32 Blur = FMath::Max(2, N / 40);
		TArray<double> Sum;
		Sum.Init(0.0, (N + 1) * (N + 1));
		for (int32 Y = 0; Y < N; ++Y)
		{
			double Row = 0.0;
			for (int32 X = 0; X < N; ++X)
			{
				Row += H[Y * N + X];
				Sum[(Y + 1) * (N + 1) + X + 1] = Sum[Y * (N + 1) + X + 1] + Row;
			}
		}
		auto BoxMean = [&](int32 X, int32 Y)
		{
			const int32 X0 = FMath::Max(0, X - Blur), Y0 = FMath::Max(0, Y - Blur);
			const int32 X1 = FMath::Min(N, X + Blur + 1), Y1 = FMath::Min(N, Y + Blur + 1);
			const double Total = Sum[Y1 * (N + 1) + X1] - Sum[Y0 * (N + 1) + X1] - Sum[Y1 * (N + 1) + X0] + Sum[Y0 * (N + 1) + X0];
			return Total / FMath::Max(1, (X1 - X0) * (Y1 - Y0));
		};

		// 3. Light every pixel.
		const FVector Light = FVector(-0.52, -0.66, 0.54).GetSafeNormal();
		const FVector View(0.0, 0.0, 1.0);
		const FVector Half = (Light + View).GetSafeNormal();
		const FLinearColor TierLin = ToLinear(In.TierColor);
		const float TierLum = 0.3f * TierLin.R + 0.59f * TierLin.G + 0.11f * TierLin.B;
		// Very dark tiers (obsidian) still need a visible body: lift them towards a cool grey.
		const FLinearColor MetalLin = TierLum < 0.03f ? FMath::Lerp(TierLin, FLinearColor(0.09f, 0.085f, 0.11f), 0.6f) : TierLin;
		const FLinearColor GoldLin = ToLinear(FLinearColor(0.95f, 0.74f, 0.3f));
		const FLinearColor GemLin = ToLinear(In.GemColor);

		TArray<FLinearColor> Color;
		Color.Init(FLinearColor(0.f, 0.f, 0.f, 0.f), N * N);
		for (int32 Y = 0; Y < N; ++Y)
		{
			for (int32 X = 0; X < N; ++X)
			{
				const int32 Idx = Y * N + X;
				const int32 p = Top[Idx];
				if (p == INDEX_NONE)
				{
					continue;
				}
				const FIconPiece& P = Pieces[p];
				const V Q((X + 0.5) * Unit, (Y + 0.5) * Unit);

				// Surface normal from the height field (steep seams between pieces are capped).
				auto HAt = [&](int32 XX, int32 YY) { return H[FMath::Clamp(YY, 0, N - 1) * N + FMath::Clamp(XX, 0, N - 1)]; };
				double Dx = (HAt(X + 1, Y) - HAt(X - 1, Y)) / (2.0 * Unit);
				double Dy = (HAt(X, Y + 1) - HAt(X, Y - 1)) / (2.0 * Unit);
				Dx = FMath::Clamp(Dx, -3.0, 3.0);
				Dy = FMath::Clamp(Dy, -3.0, 3.0);

				// Grain coordinates: along and across the piece.
				const float G = Grains[p];
				const float Cg = FMath::Cos(G), Sg = FMath::Sin(G);
				const float U = static_cast<float>(Q.X * Cg + Q.Y * Sg);
				const float W = static_cast<float>(-Q.X * Sg + Q.Y * Cg);

				M Mat = P.Mat;
				if (Mat == M::Metal && In.bLeather)
				{
					Mat = M::Leather;
				}
				FMatLook Look { MetalLin, 1.f, 38.f, 1.1f };
				float Bump = 0.f;      // small surface relief from the texture (tilts the normal)
				float Tint = 1.f;      // texture brightness
				switch (Mat)
				{
				case M::Metal:
				{
					// Brushed along its length, faint mottling, and a few fine scratches.
					Tint = 0.86f + 0.18f * Fbm(U * 0.12f, W * 3.2f, 11) + 0.1f * Fbm(Q.X * 0.06f, Q.Y * 0.06f, 5);
					const float Line = Hash(FMath::FloorToInt(W * 2.2f), 0, 77 + p);
					if (Line > 0.93f && Fbm(U * 0.05f, W, 3) > 0.5f)
					{
						Tint *= 1.18f;
					}
					Look = { MetalLin, 1.f, 42.f, 1.15f };
					break;
				}
				case M::Mail:
				case M::MailBrass:
				{
					// The wire catches the light; the gaps between rings fall into shadow.
					const float Wire = MailBump(Q);
					Tint = (0.18f + 0.95f * FMath::Sqrt(Wire)) * (0.9f + 0.2f * Fbm(Q.X * 0.15f, Q.Y * 0.15f, 91));
					Look = { Mat == M::Mail ? MetalLin : GoldLin * 0.85f, 1.f, 30.f, 1.f };
					break;
				}
				case M::Gold:
					Tint = 0.95f + 0.08f * Fbm(U * 0.2f, W * 2.f, 21);
					Look = { GoldLin, 1.f, 55.f, 1.2f };
					break;
				case M::Iron:
					Tint = 0.85f + 0.3f * Fbm(Q.X * 0.4f, Q.Y * 0.4f, 31);
					Look = { FLinearColor(0.035f, 0.033f, 0.032f), 1.f, 22.f, 0.6f };
					break;
				case M::Wood:
				{
					// Long rings warped by noise, and fine fibres.
					const float Rings = FMath::Sin(W * 1.7f + Fbm(U * 0.07f, W * 0.5f, 41) * 5.f) * 0.5f + 0.5f;
					const float Fibre = Fbm(U * 0.25f, W * 5.f, 43);
					Look = { FMath::Lerp(FLinearColor(0.085f, 0.032f, 0.01f), FLinearColor(0.24f, 0.11f, 0.035f), Rings * 0.7f + Fibre * 0.3f), 0.f, 10.f, 0.22f };
					Bump = (Fibre - 0.5f) * 0.25f;
					break;
				}
				case M::Leather:
				{
					// Pebbled grain and a few creases.
					const float Pebble = Fbm(Q.X * 0.9f, Q.Y * 0.9f, 51);
					const float Crease = FMath::Abs(Fbm(U * 0.12f, W * 0.6f, 53) - 0.5f) < 0.025f ? 0.75f : 1.f;
					const FLinearColor Base = P.Mat == M::Metal ? TierLin : FLinearColor(0.11f, 0.045f, 0.016f);
					Look = { Base * (0.8f + 0.4f * Pebble) * Crease, 0.f, 14.f, 0.3f };
					Bump = (Pebble - 0.5f) * 0.6f;
					break;
				}
				case M::Gem:
					Look = { GemLin, 0.15f, 120.f, 1.6f };
					break;				case M::Paint:
				{
					// Matte paint, worn: thinner in places, and chipped through to the wood here and there.
					const float Wear = Fbm(Q.X * 0.22f, Q.Y * 0.22f, 71);
					const float Fine = Fbm(Q.X * 1.4f, Q.Y * 1.4f, 73);
					const FLinearColor PaintLin = ToLinear(P.Color) * (0.85f + 0.25f * Fine);
					const FLinearColor WoodLin(0.12f, 0.055f, 0.02f);
					Look = { Wear > 0.7f ? WoodLin * (0.8f + 0.4f * Fine) : PaintLin, 0.f, 9.f, 0.12f };
					Bump = Wear > 0.7f ? -0.6f : (Fine - 0.5f) * 0.2f;
					break;
				}
				case M::Hide:
				{
					const float Pebble = Fbm(Q.X * 0.9f, Q.Y * 0.9f, 55);
					const float Scuff = Fbm(Q.X * 0.12f, Q.Y * 0.12f, 57);
					Look = { TierLin * (0.75f + 0.35f * Pebble) * (0.8f + 0.3f * Scuff), 0.f, 14.f, 0.3f };
					Bump = (Pebble - 0.5f) * 0.6f;
					break;
				}
				case M::Cloth:
				{
					// A woven weave: two crossing fine stripes.
					const float Weave = 0.5f + 0.25f * FMath::Sin(Q.X * 5.5f) + 0.25f * FMath::Sin(Q.Y * 5.5f);
					Look = { ToLinear(P.Color) * (0.75f + 0.35f * Weave) * (0.85f + 0.3f * Fbm(Q.X * 0.2f, Q.Y * 0.2f, 81)), 0.f, 6.f, 0.08f };
					Bump = (Weave - 0.5f) * 0.5f;
					break;
				}

				default:   // a hole
					Look = { FLinearColor(0.008f, 0.007f, 0.006f), 0.f, 4.f, 0.f };
					break;
				}

				const FVector Nrm = FVector(-Dx - Bump * Cg, -Dy - Bump * Sg, 1.0).GetSafeNormal();
				const float NdotL = FMath::Max(0.f, static_cast<float>(FVector::DotProduct(Nrm, Light)));
				const float NdotH = FMath::Max(0.f, static_cast<float>(FVector::DotProduct(Nrm, Half)));
				const float Ambient = 0.22f + 0.2f * static_cast<float>(Nrm.Z);
				const float Occl = FMath::Clamp(1.f - static_cast<float>(BoxMean(X, Y) - H[Idx]) * 0.16f, 0.45f, 1.f);
				const float Spec = FMath::Pow(NdotH, Look.Shininess) * Look.Specular;
				const FLinearColor Albedo = Look.Albedo * Tint;

				FLinearColor Out;
				if (Look.Metallic > 0.5f)
				{
					// Metal: mostly reflection. A studio sky above, a dark floor below and a bright
					// horizon band, all tinted by the metal's colour.
					const FVector Refl = Nrm * (2.0 * Nrm.Z) - View;
					const float Up = static_cast<float>(-Refl.Y * 0.8 - Refl.X * 0.35);
					float Env = FMath::Lerp(0.05f, 0.78f, FMath::Clamp(0.5f + Up * 0.7f, 0.f, 1.f));
					Env += 0.55f * FMath::Exp(-FMath::Square((Up + 0.05f) / 0.2f));
					// Worn metal: the reflection is broken up by smudges and wear, not a clean mirror.
					Env *= 0.72f + 0.42f * Fbm(Q.X * 0.09f + 3.f, Q.Y * 0.09f, 61);
					Out = Albedo * (Env * 0.95f + NdotL * 0.3f + Ambient * 0.25f) * Occl
						+ FMath::Lerp(FLinearColor::White, Albedo / FMath::Max(0.05f, FMath::Max(Albedo.R, FMath::Max(Albedo.G, Albedo.B))), 0.35f) * Spec * Occl;
				}
				else
				{
					Out = Albedo * (Ambient + NdotL * 0.9f) * Occl + FLinearColor::White * Spec * Occl;
					if (Mat == M::Gem)
					{
						// An inner glow where the stone is thickest, and a hard sparkle.
						const float Core = FMath::Clamp(InsideTop[Idx] / static_cast<float>(FMath::Max(Thick[p], 0.1)), 0.f, 1.f);
						Out += GemLin * (0.35f + 0.9f * Core * Core);
						Out += FLinearColor::White * FMath::Pow(NdotH, 400.f) * 3.f;
					}
				}
				Out.A = 1.f;
				Color[Idx] = Out;
			}
		}

		// 4. Average down to the final size, then a dark outline and a soft drop shadow beneath.
		auto UnionInside = [&](const V& Q)
		{
			double Best = -1e9;
			for (int32 p = 0; p < NumPieces; ++p)
			{
				FBox2D Box = Boxes[p];
				Box.Min -= V(4.0, 4.0);
				Box.Max += V(4.0, 4.0);
				if (Box.IsInside(Q))
				{
					Best = FMath::Max(Best, Inside(Pieces[p], Q));
				}
			}
			return Best;
		};
		const double PixelUnits = 100.0 / Size;
		OutBGRA.SetNumUninitialized(Size * Size * 4);
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				FLinearColor Acc(0.f, 0.f, 0.f, 0.f);
				for (int32 Sy = 0; Sy < SS; ++Sy)
				{
					for (int32 Sx = 0; Sx < SS; ++Sx)
					{
						const FLinearColor& C = Color[(Y * SS + Sy) * N + X * SS + Sx];
						Acc.R += C.R * C.A; Acc.G += C.G * C.A; Acc.B += C.B * C.A; Acc.A += C.A;
					}
				}
				const float Cover = Acc.A / (SS * SS);
				FLinearColor Surface = Cover > 0.f ? FLinearColor(Acc.R / Acc.A, Acc.G / Acc.A, Acc.B / Acc.A, 1.f) : FLinearColor(0.f, 0.f, 0.f, 0.f);

				const V Q((X + 0.5) * PixelUnits, (Y + 0.5) * PixelUnits);
				const double Edge = UnionInside(Q) / PixelUnits;                                    // pixels inside the silhouette
				const double Cast = UnionInside(Q - V(2.4, 3.2)) / PixelUnits;                       // the shadow's silhouette
				const float OutlineA = static_cast<float>(FMath::Clamp(Edge + 1.6, 0.0, 1.0)) * 0.9f;
				const float ShadowA = static_cast<float>(FMath::Clamp((Cast + 3.0) / 6.0, 0.0, 1.0)) * 0.5f;

				// Composite (premultiplied): shadow, then outline, then the surface.
				float Ra = 0.f, Ga = 0.f, Ba = 0.f, Aa = ShadowA;
				Ra *= (1.f - OutlineA); Ga *= (1.f - OutlineA); Ba *= (1.f - OutlineA);
				Aa = OutlineA + Aa * (1.f - OutlineA);
				const float Sr = Encode(Surface.R), Sg2 = Encode(Surface.G), Sb = Encode(Surface.B);
				Ra = Sr * Cover + Ra * (1.f - Cover);
				Ga = Sg2 * Cover + Ga * (1.f - Cover);
				Ba = Sb * Cover + Ba * (1.f - Cover);
				Aa = Cover + Aa * (1.f - Cover);

				const int32 O = (Y * Size + X) * 4;
				const float Inv = Aa > 0.001f ? 1.f / Aa : 0.f;   // back to straight alpha
				OutBGRA[O + 0] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Ba * Inv * 255.f), 0, 255));
				OutBGRA[O + 1] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Ga * Inv * 255.f), 0, 255));
				OutBGRA[O + 2] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Ra * Inv * 255.f), 0, 255));
				OutBGRA[O + 3] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Aa * 255.f), 0, 255));
			}
		}
	}
}
