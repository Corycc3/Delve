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

	FVector LanternPoint()
	{
		return FVector(-140.f, 0.f, 250.f);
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
		P.HalfDepth = 230.f;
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
		Add(FVector(0.f, 0.f, 3.f), FVector(380.f, 280.f, 6.f), FLinearColor(0.01f, 0.01f, 0.02f), ESurface::Plain, false);   // the dark below
		for (int32 i = 0; i < 4; ++i)
		{
			Add(FVector(-150.f + i * 70.f, 0.f, 40.f - i * 10.f), FVector(70.f, 260.f, 80.f - i * 20.f), StepStone * (1.f - i * 0.18f), StepSurface, false);
		}
		Add(FVector(0.f, 160.f, 50.f), FVector(420.f, 40.f, 100.f), WallStone, WallSurface, true);
		Add(FVector(0.f, -160.f, 50.f), FVector(420.f, 40.f, 100.f), WallStone, WallSurface, true);
		Add(FVector(-210.f, 0.f, 50.f), FVector(40.f, 360.f, 100.f), WallStone, WallSurface, true);

		DelveProps::FPropLight& Well = P.Lights.AddDefaulted_GetRef();
		Well.Location = FVector(0.f, 0.f, 120.f);
		Well.Color = Next ? Next->Torch : FLinearColor(0.5f, 0.7f, 1.f);
		Well.Candelas = 250.f;
		Well.Radius = 900.f;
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
		P.HalfDepth = 230.f;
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
		const FVector L = LanternPoint();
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
		return P;
	}
}
