#include "DelveRemains.h"

namespace DelveRemains
{
	using DelveProps::EShape;
	using DelveProps::FPart;
	using DelveProps::FProp;
	using DelveSurfaces::ESurface;

	namespace
	{
		const TCHAR* const Names[NumNames] =
		{
			TEXT("Brannoc Vell"), TEXT("Ysolde Marr"), TEXT("Tamsin Crake"), TEXT("Oswin Hale"),
			TEXT("Edda Thorne"), TEXT("Corvin Ashby"), TEXT("Maelis Dunn"), TEXT("Gareth Rook"),
			TEXT("Ilsa Fenwick"), TEXT("Rowan Kestrel"), TEXT("Hesper Quill"), TEXT("Dagny Holt"),
			TEXT("Aldric Wren"), TEXT("Sable Morrow"), TEXT("Tobin Graves"), TEXT("Neve Callow"),
		};

		void AddPart(FProp& Prop, EShape Shape, const FVector& At, const FVector& Size, const FLinearColor& Color, ESurface Surface,
			const FRotator& Rotation = FRotator::ZeroRotator)
		{
			FPart& P = Prop.Parts.AddDefaulted_GetRef();
			P.Shape = Shape;
			P.Location = At;
			P.Size = Size;
			P.Color = Color;
			P.Surface = Surface;
			P.Rotation = Rotation;
		}

		/** A bone (or any rod) from A to B: a cylinder Dia across, turned to follow the line. */
		void Rod(FProp& Prop, const FVector& A, const FVector& B, float Dia, const FLinearColor& Color, ESurface Surface)
		{
			const FVector D = B - A;
			const double Flat = FMath::Sqrt(D.X * D.X + D.Y * D.Y);
			// A cylinder stands along Z: pitch it down to lie along X, then turn it to the line.
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
			const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(D.Z, Flat)) - 90.f;
			AddPart(Prop, EShape::Cylinder, (A + B) * 0.5f, FVector(Dia, Dia, D.Size()), Color, Surface, FRotator(Pitch, Yaw, 0.f));
		}

		/** A flat member from A to B: a box Thick wide and Deep tall, turned to follow the line. */
		void Slat(FProp& Prop, const FVector& A, const FVector& B, float Thick, float Deep, const FLinearColor& Color, ESurface Surface, float Roll = 0.f)
		{
			const FVector D = B - A;
			const double Flat = FMath::Sqrt(D.X * D.X + D.Y * D.Y);
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
			const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(D.Z, Flat));
			AddPart(Prop, EShape::Cube, (A + B) * 0.5f, FVector(D.Size(), Thick, Deep), Color, Surface, FRotator(Pitch, Yaw, Roll));
		}

		const FLinearColor Bone(0.70f, 0.65f, 0.53f);
		const FLinearColor OldBone(0.55f, 0.50f, 0.40f);
		const FLinearColor Rust(0.33f, 0.24f, 0.18f);
		const FLinearColor Steel(0.52f, 0.53f, 0.56f);
		const FLinearColor Leather(0.30f, 0.19f, 0.11f);
		const FLinearColor DarkLeather(0.19f, 0.12f, 0.07f);
		const FLinearColor Cloak(0.22f, 0.20f, 0.26f);
		const FLinearColor Paint(0.42f, 0.14f, 0.11f);   // the shield's faded red
		const FLinearColor Wood(0.36f, 0.24f, 0.14f);
		const FLinearColor Brass(0.62f, 0.46f, 0.18f);
		const FLinearColor Soot(0.08f, 0.07f, 0.07f);
	}

	float Chance(int32 FloorsSince)
	{
		const int32 Next = FMath::Max(0, FloorsSince) + 1;
		if (Next < FirstFloor)
		{
			return 0.f;
		}
		if (Next >= LastFloor)
		{
			return 1.f;
		}
		return 1.f / static_cast<float>(LastFloor - Next + 1);
	}

	int32 KitLevel(int32 Floor, int32 Deepest)
	{
		return Dungeon::FloorItemLevel(FMath::Max(FMath::Max(Floor, Deepest), 1)) + LevelAboveFloor;
	}

	TArray<EGearSlot> ChooseSlots(const TArray<FItemData>& Equipped, int32 Level)
	{
		auto Worn = [&](int32 s) { return Equipped.IsValidIndex(s) ? Equipped[s] : FItemData(); };
		const FItemData Main = Worn(static_cast<int32>(EGearSlot::MainHand));
		const bool bTwoHanded = !Main.IsEmpty() && Dungeon::WeaponProfile(Main.Type).bTwoHanded;
		struct FCandidate { EGearSlot Slot; int32 Gap; float Tie; };
		TArray<FCandidate> Candidates;
		for (int32 s = 0; s < Dungeon::NumGearSlots; ++s)
		{
			const EGearSlot Slot = static_cast<EGearSlot>(s);
			if (Slot == EGearSlot::OffHand && bTwoHanded)
			{
				continue;
			}
			const FItemData Item = Worn(s);
			Candidates.Add({ Slot, Item.IsEmpty() ? 100000 : Level - Item.Level, FMath::FRand() });
		}
		Candidates.Sort([](const FCandidate& A, const FCandidate& B) { return A.Gap != B.Gap ? A.Gap > B.Gap : A.Tie < B.Tie; });
		TArray<EGearSlot> Out;
		for (int32 i = 0; i < Candidates.Num() && Out.Num() < KitPieces; ++i)
		{
			Out.Add(Candidates[i].Slot);
		}
		return Out;
	}

	FItemData KitPiece(const TArray<FItemData>& Equipped, EGearSlot Slot, int32 Level)
	{
		const int32 s = static_cast<int32>(Slot);
		const FItemData Worn = Equipped.IsValidIndex(s) ? Equipped[s] : FItemData();
		auto Make = [&]() { return Worn.IsEmpty() ? Dungeon::RollItemForSlot(Slot, Level, 1.f) : Dungeon::MakeItem(Worn.Type, Level, 1.f); };
		FItemData Best = Make();
		if (Dungeon::IsJewellery(Best.Type))
		{
			auto Score = [](const FItemData& Item)
			{
				int32 Sum = 0;
				for (const FItemProperty& P : Item.Properties) Sum += P.Roll;
				return Item.Properties.Num() * 1000 + Sum;
			};
			for (int32 k = 0; k < 2; ++k)
			{
				const FItemData Other = Dungeon::MakeItem(Best.Type, Level, 1.f);
				if (Score(Other) > Score(Best))
				{
					Best = Other;
				}
			}
		}
		return Best;
	}

	TArray<FItemData> RollKit(const TArray<FItemData>& Equipped, int32 Floor, int32 Deepest)
	{
		const int32 Level = KitLevel(Floor, Deepest);
		TArray<FItemData> Kit;
		for (const EGearSlot Slot : ChooseSlots(Equipped, Level))
		{
			Kit.Add(KitPiece(Equipped, Slot, Level));
		}
		return Kit;
	}

	int32 PurseGold(float Power)
	{
		return FMath::Max(1, FMath::RoundToInt(FMath::FRandRange(220.f, 360.f) * FMath::Max(Power, 0.f)));
	}

	FString DelverName(int32 Index)
	{
		return FString(Names[((Index % NumNames) + NumNames) % NumNames]);
	}

	FProp Bones()
	{
		// Sitting with their back to the wall (its face is at X = -HalfDepth), head fallen forward onto the chest,
		// the left knee drawn up and the right leg out along the floor, on what's left of their cloak.
		FProp P;
		const float Back = -HalfDepth + DelveProps::PlinthDepth + 6.f;   // (in front of the wall's plinth, where it has one)
		AddPart(P, EShape::Cube, FVector(Back + 38.f, 0.f, 1.f), FVector(74.f, 96.f, 2.f), Cloak, ESurface::Cloth, FRotator(0.f, 8.f, 0.f));
		AddPart(P, EShape::Cube, FVector(Back + 4.f, 0.f, 30.f), FVector(4.f, 70.f, 56.f), Cloak * 0.85f, ESurface::Cloth, FRotator(-8.f, 0.f, 0.f));   // up the wall behind
		// Pelvis and spine, leaning back to the wall.
		AddPart(P, EShape::Sphere, FVector(Back + 18.f, 0.f, 10.f), FVector(22.f, 30.f, 14.f), Bone, ESurface::Bone);
		const FVector Hip(Back + 16.f, 0.f, 14.f), Neck(Back + 6.f, 2.f, 66.f);
		for (int32 k = 0; k < 7; ++k)
		{
			const float T = (k + 0.5f) / 7.f;
			AddPart(P, EShape::Cylinder, FMath::Lerp(Hip, Neck, T), FVector(7.f, 7.f, 5.f), k % 2 ? OldBone : Bone, ESurface::Bone, FRotator(-10.f, 0.f, 0.f));
		}
		// Ribs: pairs of arcs round the chest, narrowing towards the bottom.
		for (int32 r = 0; r < 5; ++r)
		{
			const FVector Spine = FMath::Lerp(Hip, Neck, 0.5f + r * 0.09f);
			const float Wide = 12.f + 2.5f * r;
			for (const float Side : { -1.f, 1.f })
			{
				const FVector Mid = Spine + FVector(9.f, Side * Wide, -3.f);
				const FVector Front = Spine + FVector(17.f, Side * Wide * 0.35f, -6.f);
				Slat(P, Spine + FVector(1.f, Side * 2.f, 0.f), Mid, 2.f, 2.5f, Bone, ESurface::Bone);
				Slat(P, Mid, Front, 2.f, 2.5f, Bone, ESurface::Bone);
			}
		}
		// The skull, fallen forward and to one side, the jaw come loose beside the hip.
		AddPart(P, EShape::Sphere, Neck + FVector(8.f, 4.f, 6.f), FVector(17.f, 15.f, 16.f), Bone, ESurface::Bone);
		AddPart(P, EShape::Cube, Neck + FVector(14.f, 4.f, 0.f), FVector(8.f, 10.f, 5.f), Bone, ESurface::Bone, FRotator(-30.f, 10.f, 0.f));
		for (const float Side : { -1.f, 1.f })
		{
			AddPart(P, EShape::Sphere, Neck + FVector(13.f, 4.f + Side * 3.5f, 7.f), FVector(4.f, 4.f, 4.f), Soot, ESurface::Plain);   // eye sockets
		}
		AddPart(P, EShape::Cube, FVector(Back + 30.f, 22.f, 2.f), FVector(9.f, 10.f, 4.f), OldBone, ESurface::Bone, FRotator(0.f, 40.f, 0.f));
		// Arms: shoulders against the wall, one hand in the lap, one fallen to the floor.
		const FVector ShoulderL = Neck + FVector(0.f, 17.f, -6.f), ShoulderR = Neck + FVector(0.f, -17.f, -6.f);
		Slat(P, ShoulderL, ShoulderR, 3.f, 3.f, OldBone, ESurface::Bone);   // collarbones
		const FVector ElbowL = ShoulderL + FVector(10.f, 8.f, -26.f), ElbowR = ShoulderR + FVector(6.f, -10.f, -27.f);
		Rod(P, ShoulderL, ElbowL, 5.f, Bone, ESurface::Bone);
		Rod(P, ShoulderR, ElbowR, 5.f, Bone, ESurface::Bone);
		const FVector HandL = FVector(Back + 34.f, 6.f, 20.f), HandR = FVector(Back + 26.f, -38.f, 3.f);
		Rod(P, ElbowL, HandL, 4.f, OldBone, ESurface::Bone);
		Rod(P, ElbowR, HandR, 4.f, OldBone, ESurface::Bone);
		for (int32 f = 0; f < 3; ++f)
		{
			Slat(P, HandR, HandR + FVector(7.f, -3.f + f * 3.f, -1.f), 1.5f, 1.5f, OldBone, ESurface::Bone);
		}
		// Legs: the left knee up, the right leg out along the floor.
		const FVector HipL = Hip + FVector(2.f, 10.f, -4.f), HipR = Hip + FVector(2.f, -10.f, -4.f);
		const FVector KneeL = HipL + FVector(36.f, 6.f, 26.f), HeelL = KneeL + FVector(24.f, 2.f, -34.f);
		const FVector KneeR = HipR + FVector(40.f, -6.f, -2.f), HeelR = KneeR + FVector(40.f, -4.f, -2.f);
		Rod(P, HipL, KneeL, 6.f, Bone, ESurface::Bone);
		Rod(P, KneeL, HeelL, 5.f, Bone, ESurface::Bone);
		Rod(P, HipR, KneeR, 6.f, Bone, ESurface::Bone);
		Rod(P, KneeR, HeelR, 5.f, Bone, ESurface::Bone);
		AddPart(P, EShape::Sphere, KneeL, FVector(7.f, 7.f, 7.f), OldBone, ESurface::Bone);
		AddPart(P, EShape::Sphere, KneeR, FVector(7.f, 7.f, 7.f), OldBone, ESurface::Bone);
		// What's left of their boots.
		AddPart(P, EShape::Cube, HeelL + FVector(8.f, 0.f, 3.f), FVector(24.f, 11.f, 8.f), DarkLeather, ESurface::Leather);
		AddPart(P, EShape::Cube, HeelR + FVector(6.f, 0.f, 6.f), FVector(10.f, 11.f, 24.f), DarkLeather, ESurface::Leather, FRotator(-15.f, 0.f, 0.f));
		// Their lantern, tipped over and long burnt out.
		const FVector Lamp(Back + 70.f, 44.f, 7.f);
		AddPart(P, EShape::Cylinder, Lamp, FVector(13.f, 13.f, 18.f), Brass * 0.6f, ESurface::Metal, FRotator(90.f, 30.f, 0.f));
		AddPart(P, EShape::Cylinder, Lamp, FVector(10.f, 10.f, 15.f), Soot, ESurface::Plain, FRotator(90.f, 30.f, 0.f));
		AddPart(P, EShape::Cone, Lamp + FVector(-8.f, -5.f, 0.f), FVector(13.f, 13.f, 7.f), Brass * 0.6f, ESurface::Metal, FRotator(90.f, 210.f, 0.f));
		P.HalfDepth = HalfDepth;
		P.HalfWidth = HalfWidth;
		return P;
	}

	FProp Gear()
	{
		FProp P;
		const float Back = -HalfDepth + DelveProps::PlinthDepth + 6.f;   // (in front of the wall's plinth, where it has one)
		// The helmet, rolled off beside them.
		const FVector Helm(Back + 52.f, 66.f, 13.f);
		AddPart(P, EShape::Sphere, Helm, FVector(26.f, 24.f, 24.f), Steel * 0.8f, ESurface::Metal, FRotator(0.f, 0.f, 70.f));
		AddPart(P, EShape::Cylinder, Helm + FVector(0.f, -5.f, -1.f), FVector(27.f, 27.f, 4.f), Rust, ESurface::Metal, FRotator(0.f, 0.f, 70.f));
		AddPart(P, EShape::Cube, Helm + FVector(11.f, 0.f, 0.f), FVector(4.f, 3.f, 18.f), Rust, ESurface::Metal, FRotator(0.f, 0.f, 70.f));   // nasal
		// The shield, propped against the wall at their right, dented and faded.
		const FVector Shield(Back + 10.f, -62.f, 31.f);
		AddPart(P, EShape::Cylinder, Shield, FVector(58.f, 58.f, 5.f), Paint, ESurface::Wood, FRotator(-72.f, 0.f, 0.f));
		AddPart(P, EShape::Cylinder, Shield + FVector(1.f, 0.f, 0.f), FVector(62.f, 62.f, 3.f), Rust, ESurface::Metal, FRotator(-72.f, 0.f, 0.f));   // rim
		AddPart(P, EShape::Sphere, Shield + FVector(3.f, 0.f, 1.f), FVector(13.f, 13.f, 9.f), Steel * 0.7f, ESurface::Metal, FRotator(-72.f, 0.f, 0.f));   // boss
		// The sword across the floor in front of them, snapped a hand's width above the guard.
		const FVector Grip(Back + 62.f, -18.f, 3.f);
		const FVector Along = FVector(0.35f, 0.94f, 0.f);
		Slat(P, Grip - Along * 16.f, Grip, 4.f, 4.f, Leather, ESurface::Leather);   // grip
		AddPart(P, EShape::Sphere, Grip - Along * 18.f, FVector(6.f, 6.f, 6.f), Brass, ESurface::Metal);   // pommel
		Slat(P, Grip + FVector(-0.94f, 0.35f, 0.f) * 12.f, Grip - FVector(-0.94f, 0.35f, 0.f) * 12.f, 3.f, 3.f, Brass, ESurface::Metal);   // guard
		Slat(P, Grip + Along * 2.f, Grip + Along * 26.f, 6.f, 1.5f, Steel, ESurface::Metal);   // what's left of the blade
		Slat(P, Grip + Along * 44.f + FVector(14.f, 6.f, -1.5f), Grip + Along * 82.f + FVector(14.f, 6.f, -1.5f), 6.f, 1.5f, Steel * 0.85f, ESurface::Metal);   // the rest
		// Their pack, slumped at their left, a bedroll strapped across the top.
		const FVector Pack(Back + 13.f, 50.f, 22.f);
		AddPart(P, EShape::Cube, Pack, FVector(26.f, 34.f, 42.f), Leather, ESurface::Leather, FRotator(-12.f, 10.f, 0.f));
		AddPart(P, EShape::Cube, Pack + FVector(6.f, 1.f, 16.f), FVector(20.f, 36.f, 12.f), DarkLeather, ESurface::Leather, FRotator(-30.f, 10.f, 0.f));   // flap
		AddPart(P, EShape::Cylinder, Pack + FVector(-2.f, 0.f, 25.f), FVector(13.f, 13.f, 44.f), Cloak * 1.3f, ESurface::Cloth, FRotator(0.f, 10.f, 90.f));   // bedroll
		AddPart(P, EShape::Cylinder, Pack + FVector(16.f, 14.f, -18.f), FVector(9.f, 9.f, 14.f), Wood, ESurface::Wood, FRotator(90.f, 70.f, 0.f));   // a spilled flask
		P.HalfDepth = HalfDepth;
		P.HalfWidth = HalfWidth;
		return P;
	}
}
