#include "DungeonHUD.h"
#include "Kismet/GameplayStatics.h"
#include "DungeonFX.h"
#include "UObject/UObjectIterator.h"
#include "ProceduralMeshComponent.h"
#include "DungeonCharacter.h"
#include "DungeonDoor.h"
#include "DungeonEnemy.h"
#include "DungeonGameMode.h"
#include "DungeonGenerator.h"
#include "DungeonInteractable.h"
#include "DungeonPickup.h"
#include "DungeonRoom.h"
#include "DungeonTypes.h"
#include "DelveKeys.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "EnemyCatalog.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "RenderUtils.h"
#include "DelveSettings.h"

namespace
{
	FLinearColor Dimmed(const FLinearColor& C, bool bDim)
	{
		return bDim ? FLinearColor(C.R * 0.4f, C.G * 0.4f, C.B * 0.4f, C.A) : C;
	}

	/** Sets the HUD's text-fitting limit for a block of drawing, and puts the old one back after. */
	struct FTextFitScope
	{
		float& Limit;
		float Old;
		FTextFitScope(float& InLimit, float Value) : Limit(InLimit), Old(InLimit) { Limit = Value; }
		~FTextFitScope() { Limit = Old; }
	};

	FLinearColor ItemTextColor(const FItemData& Item)
	{
		return Item.IsMagical() ? Dungeon::ItemAccentColor(Item)
			: FMath::Lerp(Dungeon::TierColor(Dungeon::TierOf(Item.Level)), FLinearColor::White, 0.35f);
	}
}

void ADungeonHUD::DrawHUD()
{
	Super::DrawHUD();
	IconsPaintedThisFrame = 0;
	if (!Canvas || !GEngine)
	{
		return;
	}

	ADungeonCharacter* Player = Cast<ADungeonCharacter>(GetOwningPawn());
	UWorld* World = GetWorld();
	ADungeonGameMode* GM = World ? World->GetAuthGameMode<ADungeonGameMode>() : nullptr;
	if (!Player || !GM)
	{
		return;
	}

	const float S = FMath::Max(Canvas->ClipY / 1080.f, 0.6f);

	DrawScreenEffects(Player, S);
	DrawWorldLabels(Player, S);
	DrawDamageNumbers(GM, S);
	DrawVitals(Player, S);
	DrawInfoPanel(Player, GM, S);
	if (!GM->IsInTown())
	{
		if (!Player->IsMapOpen())
		{
			DrawMinimap(GM->GetGenerator(), Player, GM, S);
		}
		DrawBossBar(GM, S);
	}
	else
	{
		bMinimapCentered = false;
	}
	DrawPromptAndMessages(Player, S);
	DrawCenterText(Player, GM, S);
	if (Player->IsMapOpen())
	{
		DrawFullMap(GM->GetGenerator(), Player, GM, S);
	}
	if (Player->IsDebugStatsOn())
	{
		DrawDebugStats(GM, S);
	}
	if (Player->IsMenuOpen())
	{
		if (Player->GetMenu() == EDelveMenu::RunSummary)
		{
			DrawRunSummary(Player, GM, S);
		}
		else
		{
			DrawMenu(Player, S);
		}
	}

	// The floor-change fade covers everything, while the next floor builds behind it.
	const float Fade = GM->GetFadeAlpha();
	if (Fade > 0.f)
	{
		DrawRect(FLinearColor(0.f, 0.f, 0.f, Fade), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
		if (!GM->GetFadeCaption().IsEmpty())
		{
			DrawCenteredText(GM->GetFadeCaption(), FLinearColor(0.85f, 0.78f, 0.62f, Fade * Fade), Canvas->ClipX * 0.5f, Canvas->ClipY * 0.46f,
				GEngine->GetLargeFont(), 1.4f * S);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Helpers

void ADungeonHUD::DrawBar(float X, float Y, float W, float H, float Pct, const FLinearColor& Fill)
{
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.7f), X - 2.f, Y - 2.f, W + 4.f, H + 4.f);
	DrawRect(FLinearColor(0.12f, 0.12f, 0.12f, 0.9f), X, Y, W, H);
	DrawRect(Fill, X, Y, W * FMath::Clamp(Pct, 0.f, 1.f), H);
}

void ADungeonHUD::DrawShadowText(const FString& Text, const FLinearColor& Color, float X, float Y, UFont* Font, float Scale)
{
	if (TextFitRight > 0.f && !Text.IsEmpty())
	{
		float TW = 0.f, TH = 0.f;
		GetTextSize(Text, TW, TH, Font, Scale);
		const float Room = TextFitRight - X;
		if (TW > Room && Room > 1.f)
		{
			Scale *= Room / TW;   // shrink it to fit rather than run off the panel
		}
	}
	DrawText(Text, FLinearColor(0.f, 0.f, 0.f, Color.A * 0.8f), X + 2.f, Y + 2.f, Font, Scale);
	DrawText(Text, Color, X, Y, Font, Scale);
}

void ADungeonHUD::DrawFittedText(const FString& Text, const FLinearColor& Color, float X, float Y, UFont* Font, float Scale, float MaxWidth, bool bCentred)
{
	float TW = 0.f, TH = 0.f;
	GetTextSize(Text, TW, TH, Font, Scale);
	if (TW > MaxWidth && MaxWidth > 1.f)
	{
		Scale *= MaxWidth / TW;
		TW = MaxWidth;
	}
	DrawText(Text, Color, bCentred ? X + (MaxWidth - TW) * 0.5f : X, Y, Font, Scale);
}

UTexture2D* ADungeonHUD::GetIconTexture(const FItemData& Item, int32 Size)
{
	const int64 Key = static_cast<int64>(Item.Type)
		| (static_cast<int64>(Dungeon::TierOf(Item.Level)) << 8)
		| (static_cast<int64>(Item.IsMagical() ? static_cast<uint8>(Item.Enchant) + 1 : 0) << 16)
		| (static_cast<int64>(Size) << 24);
	if (TObjectPtr<UTexture2D>* Found = IconTextures.Find(Key))
	{
		return *Found;
	}
	TFuture<TArray<uint8>>* Pending = PendingIcons.Find(Key);
	if (!Pending)
	{
		// Paint it on a worker thread; it appears a frame or two later.
		if (PendingIcons.Num() < 48)
		{
			const DelveIcons::FPaintInput Input = DelveIcons::InputFor(Item);
			PendingIcons.Add(Key, Async(EAsyncExecution::ThreadPool, [Input, Size]()
			{
				TArray<uint8> Painted;
				DelveIcons::Paint(Input, Size, Painted);
				return Painted;
			}));
		}
		return nullptr;
	}
	if (!Pending->IsReady() || IconsPaintedThisFrame >= 8)
	{
		return nullptr;
	}
	++IconsPaintedThisFrame;
	const TArray<uint8> Pixels = Pending->Get();
	PendingIcons.Remove(Key);
	if (IconTextures.Num() > 400)
	{
		IconTextures.Reset();   // a resolution change or a long session: start afresh
	}
	if (Pixels.Num() != Size * Size * 4)
	{
		return nullptr;
	}
	UTexture2D* Texture = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
	if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.Num() == 0)
	{
		return nullptr;
	}
	Texture->SRGB = true;
	Texture->Filter = TF_Bilinear;
	FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
	void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num());
	Mip.BulkData.Unlock();
	Texture->UpdateResource();
	IconTextures.Add(Key, Texture);
	return Texture;
}

void ADungeonHUD::DrawItemIcon(const FItemData& Item, float X, float Y, float Size, bool bDimmed)
{
	const int32 Pixels = FMath::Clamp(FMath::RoundToInt(Size), 8, 256);
	if (UTexture2D* Texture = GetIconTexture(Item, Pixels))
	{
		DrawTexture(Texture, FMath::RoundToFloat(X), FMath::RoundToFloat(Y), Pixels, Pixels, 0.f, 0.f, 1.f, 1.f,
			bDimmed ? FLinearColor(0.4f, 0.4f, 0.4f, 1.f) : FLinearColor::White, BLEND_Translucent);
	}
}

void ADungeonHUD::DrawCenteredText(const FString& Text, const FLinearColor& Color, float CenterX, float Y, UFont* Font, float Scale)
{
	float W = 0.f, H = 0.f;
	GetTextSize(Text, W, H, Font, Scale);
	DrawShadowText(Text, Color, CenterX - W * 0.5f, Y, Font, Scale);
}

// ---------------------------------------------------------------------------------------------

void ADungeonHUD::DrawDamageNumbers(ADungeonGameMode* GM, float S)
{
	const float Now = GetWorld()->GetTimeSeconds();
	constexpr float Life = 0.95f;
	GM->DamageNumbers.RemoveAll([Now](const FDamageNumber& N) { return Now - N.Time > Life; });
	if (!GM->AreDamageNumbersEnabled())
	{
		return;
	}
	UFont* Font = GEngine->GetLargeFont();
	for (const FDamageNumber& N : GM->DamageNumbers)
	{
		const float Age = Now - N.Time;
		const float Rise = 1.f - (1.f - Age / Life) * (1.f - Age / Life);
		const FVector Projected = Project(N.Location + N.Drift * Age + FVector(0.f, 0.f, 80.f * Rise));
		if (Projected.Z <= 0.f)
		{
			continue;
		}
		// Pops in big, settles, then fades.
		const float Pop = Age < 0.12f ? FMath::Lerp(1.6f, 1.f, Age / 0.12f) : 1.f;
		FLinearColor Color = N.Color;
		Color.A = FMath::Clamp((Life - Age) / 0.3f, 0.f, 1.f);
		DrawCenteredText(N.Text, Color, static_cast<float>(Projected.X), static_cast<float>(Projected.Y), Font, S * 0.75f * N.Scale * Pop);
	}
}

void ADungeonHUD::DrawScreenEffects(ADungeonCharacter* Player, float S)
{
	const float Now = GetWorld()->GetTimeSeconds();

	const float Hurt = FMath::Clamp(1.f - (Now - Player->GetLastHurtTime()) / 0.35f, 0.f, 1.f);
	if (Hurt > 0.f)
	{
		DrawRect(FLinearColor(0.6f, 0.f, 0.f, 0.3f * Hurt), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	}
	const float Parry = FMath::Clamp(1.f - (Now - Player->GetLastParryTime()) / 0.25f, 0.f, 1.f);
	if (Parry > 0.f)
	{
		DrawRect(FLinearColor(1.f, 0.9f, 0.5f, 0.2f * Parry), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	}

	if (!Player->IsDead() && !Player->IsMenuOpen() && !Player->IsInTown())
	{
		const float D = 4.f * S;
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), Canvas->ClipX * 0.5f - D * 0.5f - 1.f, Canvas->ClipY * 0.5f - D * 0.5f - 1.f, D + 2.f, D + 2.f);
		DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.8f), Canvas->ClipX * 0.5f - D * 0.5f, Canvas->ClipY * 0.5f - D * 0.5f, D, D);
	}
}

void ADungeonHUD::DrawWorldLabels(ADungeonCharacter* Player, float S)
{
	UFont* Font = GEngine->GetSmallFont();
	const FVector PlayerLocation = Player->GetActorLocation();

	// Enemy health/stagger bars, status pips, and names for champions.
	for (TActorIterator<ADungeonEnemy> It(GetWorld()); It; ++It)
	{
		ADungeonEnemy* Enemy = *It;
		if (Enemy->IsBoss() || Enemy->IsDying() || FVector::Dist2D(Enemy->GetActorLocation(), PlayerLocation) > 2200.f)
		{
			continue;
		}
		const bool bDamaged = Enemy->GetHealthPct() < 0.999f || Enemy->GetStaggerPct() > 0.f || Enemy->IsStaggered();
		if (!bDamaged && !Enemy->IsElite())
		{
			continue;
		}
		const FVector Projected = Project(Enemy->GetActorLocation() + FVector(0.f, 0.f, Enemy->GetHalfHeight() + 40.f));
		if (Projected.Z <= 0.f)
		{
			continue;
		}
		const float X = static_cast<float>(Projected.X);
		const float Y = static_cast<float>(Projected.Y);
		DrawBar(X - 40.f * S, Y, 80.f * S, 7.f * S, Enemy->GetHealthPct(), FLinearColor(0.85f, 0.12f, 0.1f));
		DrawBar(X - 40.f * S, Y + 10.f * S, 80.f * S, 3.f * S, Enemy->GetStaggerPct(), FLinearColor(1.f, 0.85f, 0.2f));

		const uint8 Mask = Enemy->GetStatusMask();
		const FLinearColor PipColors[6] = { FLinearColor(1.f, 0.4f, 0.05f), FLinearColor(0.6f, 0.85f, 1.f), FLinearColor(0.35f, 0.9f, 0.15f), FLinearColor(0.85f, 0.05f, 0.05f),
			FLinearColor(0.3f, 0.6f, 0.85f), FLinearColor(0.92f, 0.97f, 1.f) };
		float PipX = X - 40.f * S;
		for (int32 b = 0; b < 6; ++b)
		{
			if (Mask & (1 << b))
			{
				DrawRect(PipColors[b], PipX, Y + 16.f * S, 8.f * S, 8.f * S);
				PipX += 11.f * S;
			}
		}

		if (Enemy->IsElite())
		{
			DrawCenteredText(Enemy->GetDisplayName(), FLinearColor(1.f, 0.85f, 0.4f), X, Y - 22.f * S, Font, S);
		}
		else if (Enemy->IsFrozen())
		{
			DrawCenteredText(TEXT("FROZEN"), FLinearColor(0.85f, 0.95f, 1.f), X, Y - 22.f * S, Font, S);
		}
		else if (Enemy->IsStaggered())
		{
			DrawCenteredText(TEXT("STAGGERED"), FLinearColor(0.5f, 0.7f, 1.f), X, Y - 22.f * S, Font, S);
		}
	}

	// The lock-on mark: a small diamond of four pips on the locked foe's chest.
	if (const ADungeonEnemy* Locked = Player->GetLockTarget())
	{
		const FVector Projected = Project(Locked->GetActorLocation() + FVector(0.f, 0.f, Locked->GetHalfHeight() * 0.3f));
		if (Projected.Z > 0.f)
		{
			const float X = static_cast<float>(Projected.X);
			const float Y = static_cast<float>(Projected.Y);
			const FLinearColor Mark(1.f, 0.82f, 0.35f);
			const float Pip = 5.f * S, Gap = 9.f * S;
			DrawRect(Mark, X - Pip * 0.5f, Y - Gap - Pip, Pip, Pip);
			DrawRect(Mark, X - Pip * 0.5f, Y + Gap, Pip, Pip);
			DrawRect(Mark, X - Gap - Pip, Y - Pip * 0.5f, Pip, Pip);
			DrawRect(Mark, X + Gap, Y - Pip * 0.5f, Pip, Pip);
		}
	}

	// Item names, so you can see whether something is an upgrade before you grab it.
	for (TActorIterator<ADungeonPickup> It(GetWorld()); It; ++It)
	{
		ADungeonPickup* Pickup = *It;
		if (FVector::Dist2D(Pickup->GetActorLocation(), PlayerLocation) > 900.f || Pickup->GetPickupType() == EPickupType::Gold)
		{
			continue;
		}
		FString Label = Pickup->GetDisplayName();
		FLinearColor Color = FLinearColor::White;
		switch (Pickup->GetPickupType())
		{
		case EPickupType::Gear:
		{
			const FItemData& Item = Pickup->GetItem();
			const FItemData& Current = Player->GetComparisonItem(Item);
			const bool bUpgrade = Current.IsEmpty() || (Current.Type == Item.Type && Item.Level > Current.Level);
			Color = ItemTextColor(Item);
			Label += bUpgrade ? TEXT("  (upgrade)") : TEXT("");
			break;
		}
		case EPickupType::Key:     Color = Dungeon::KeyColor(Pickup->GetKeyIndex()); break;
		case EPickupType::Draught: Color = FLinearColor(1.f, 0.45f, 0.45f); break;
		default: break;
		}
		const FVector Projected = Project(Pickup->GetActorLocation() + FVector(0.f, 0.f, 170.f));
		if (Projected.Z > 0.f)
		{
			DrawCenteredText(Label, Color, static_cast<float>(Projected.X), static_cast<float>(Projected.Y), Font, S);
		}
	}

	// Names over townsfolk and dungeon features.
	UFont* Medium = GEngine->GetMediumFont();
	for (TActorIterator<ADungeonInteractable> It(GetWorld()); It; ++It)
	{
		ADungeonInteractable* Thing = *It;
		if (!Thing->ShowsLabel() || (Thing->IsUsed() && Thing->GetKind() != EInteractKind::Shrine))
		{
			continue;
		}
		if (FVector::Dist(Thing->GetActorLocation(), PlayerLocation) > 2000.f)
		{
			continue;
		}
		const FVector Projected = Project(Thing->GetLabelLocation());
		if (Projected.Z > 0.f)
		{
			DrawCenteredText(Thing->GetDisplayName(), FLinearColor(1.f, 0.92f, 0.75f), static_cast<float>(Projected.X), static_cast<float>(Projected.Y), Medium, S * 0.85f);
			// A stairway's omen of the boss below, so both can be weighed from across the room.
			const TArray<FString> Sub = Thing->GetSubLabel();
			for (int32 Line = 0; Line < Sub.Num(); ++Line)
			{
				DrawCenteredText(Sub[Line], Thing->GetSubLabelColor(), static_cast<float>(Projected.X), static_cast<float>(Projected.Y) + (22.f + 16.f * Line) * S, Medium, S * 0.65f);
			}
		}
	}
}

void ADungeonHUD::DrawVitals(ADungeonCharacter* Player, float S)
{
	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();
	const float Now = GetWorld()->GetTimeSeconds();
	const float X = 30.f * S;
	const float W = 380.f * S;
	float Y = Canvas->ClipY - 130.f * S;

	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.4f), X - 12.f * S, Y - 40.f * S, W + 24.f * S, 150.f * S);

	// Status effects above the bars.
	struct FStatusInfo { EPlayerStatus Status; const TCHAR* Name; FLinearColor Color; };
	const FStatusInfo Statuses[8] =
	{
		{ EPlayerStatus::Burning,  TEXT("Burning"),  FLinearColor(1.f, 0.4f, 0.05f) },
		{ EPlayerStatus::Chilled,  TEXT("Chilled"),  FLinearColor(0.6f, 0.85f, 1.f) },
		{ EPlayerStatus::Shocked,  TEXT("Shocked"),  FLinearColor(0.8f, 0.75f, 1.f) },
		{ EPlayerStatus::Poisoned, TEXT("Poisoned"), FLinearColor(0.35f, 0.9f, 0.15f) },
		{ EPlayerStatus::Bleeding, TEXT("Bleeding"), FLinearColor(0.9f, 0.05f, 0.05f) },
		{ EPlayerStatus::Withered, TEXT("Withered"), FLinearColor(0.55f, 0.3f, 0.75f) },
		{ EPlayerStatus::Frozen,   TEXT("Frozen"),   FLinearColor(0.85f, 0.95f, 1.f) },
		{ EPlayerStatus::Wet,      TEXT("Wet"),      FLinearColor(0.3f, 0.6f, 0.85f) }
	};
	float SX = X;
	for (const FStatusInfo& Info : Statuses)
	{
		const float Remaining = Player->GetStatusRemaining(Info.Status);
		// On a flooded floor you're wet for as long as you're down there: no countdown.
		const bool bLasting = Info.Status == EPlayerStatus::Wet && Remaining <= 0.f && Player->IsWet();
		if (Remaining > 0.f || bLasting)
		{
			const FString Text = bLasting ? FString(Info.Name) : FString::Printf(TEXT("%s %.0f"), Info.Name, FMath::CeilToFloat(Remaining));
			DrawRect(Info.Color, SX, Y - 30.f * S, 10.f * S, 18.f * S);
			DrawShadowText(Text, Info.Color, SX + 14.f * S, Y - 32.f * S, Small, S);
			float TW = 0.f, TH = 0.f;
			GetTextSize(Text, TW, TH, Small, S);
			SX += TW + 30.f * S;
		}
	}

	const float MaxHealth = Player->GetMaxHealth();
	DrawBar(X, Y, W, 26.f * S, Player->GetHealth() / MaxHealth, FLinearColor(0.75f, 0.08f, 0.08f));
	DrawShadowText(FString::Printf(TEXT("%d / %d"), FMath::CeilToInt(Player->GetHealth()), FMath::RoundToInt(MaxHealth)),
		FLinearColor::White, X + 10.f * S, Y + 2.f * S, Font, S * 0.9f);
	Y += 36.f * S;

	const bool bFail = Now - Player->GetLastStaminaFailTime() < 0.4f && FMath::Frac(Now * 10.f) > 0.5f;
	DrawBar(X, Y, W, 16.f * S, Player->GetStamina() / Player->GetMaxStamina(), bFail ? FLinearColor(1.f, 0.3f, 0.1f) : FLinearColor(0.95f, 0.75f, 0.15f));
	Y += 24.f * S;

	const ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	const FString DrinkKey = GM ? DelveInput::Hint(GM->GetSettings(), EDelveAction::Drink) : FString(TEXT("Q"));
	DrawShadowText(FString::Printf(TEXT("Dmg %.0f   Armour %.0f   Block %.0f   Draughts %d [%s]"),
		Player->GetDamage(), Player->GetArmor(), Player->GetBlockPower(), Player->GetDraughts(), *DrinkKey),
		FLinearColor(0.8f, 0.8f, 0.8f), X, Y, Small, S);
	Y += 20.f * S;
	if (Player->GetBlessing() != EBlessing::None)
	{
		DrawShadowText(Player->GetBlessingText(), FLinearColor(1.f, 0.9f, 0.55f), X, Y, Small, S);
	}
}

void ADungeonHUD::DrawInfoPanel(ADungeonCharacter* Player, ADungeonGameMode* GM, float S)
{
	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();
	const float X = 30.f * S;
	float Y = 28.f * S;
	const float W = 470.f * S;

	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.4f), X - 12.f * S, Y - 12.f * S, W + 24.f * S, 180.f * S);

	if (GM->IsInTown())
	{
		DrawShadowText(TEXT("Lanternrest"), FLinearColor(0.95f, 0.85f, 0.65f), X, Y, Font, S * 1.1f);
		Y += 32.f * S;
		DrawShadowText(FString::Printf(TEXT("Gold %d"), Player->GetGold()), FLinearColor(1.f, 0.82f, 0.3f), X, Y, Font, S);
	}
	else
	{
		DrawShadowText(FString::Printf(TEXT("Floor %d  -  %s"), GM->GetFloor(), *GM->GetThemeName()), FLinearColor(0.95f, 0.85f, 0.65f), X, Y, Font, S * 1.05f);
		Y += 32.f * S;
		DrawShadowText(FString::Printf(TEXT("Haul %d gold"), Player->GetHaulGold()), FLinearColor(1.f, 0.82f, 0.3f), X, Y, Font, S);

		float KeyX = X + 250.f * S;
		for (int32 Key : Player->GetKeys())
		{
			DrawKeyIcon(FVector2f(KeyX, Y + 12.f * S), 46.f * S, Key, Dungeon::KeyColor(Key));
			KeyX += 54.f * S;
		}
	}
	Y += 36.f * S;

	{
	const FTextFitScope HandsFit(TextFitRight, X + W + 8.f * S);   // long item names shrink to fit the panel
	// Hands, then a summary; the full set of 12 slots is in the inventory (I).
	for (EGearSlot Slot : { EGearSlot::MainHand, EGearSlot::OffHand })
	{
		const FItemData& Item = Player->GetEquippedItem(Slot);
		if (Item.IsEmpty())
		{
			continue;
		}
		DrawRect(Dungeon::TierColor(Dungeon::TierOf(Item.Level)), X, Y + 4.f * S, 14.f * S, 14.f * S);
		DrawShadowText(FString::Printf(TEXT("%s  -  %s"), *Dungeon::ItemName(Item), *Dungeon::ItemStatText(Item)), ItemTextColor(Item), X + 24.f * S, Y, Font, S * 0.75f);
		Y += 30.f * S;
	}
	{
		// The other weapon set, dimmed, with its key.
		const FItemData& Spare = Player->GetSecondSetItem(0);
		const FItemData& SpareOff = Player->GetSecondSetItem(1);
		if (!Spare.IsEmpty() || !SpareOff.IsEmpty())
		{
			FString Text = FString::Printf(TEXT("[%s] %s"), *DelveInput::Hint(GM->GetSettings(), EDelveAction::SwapWeapons),
				Spare.IsEmpty() ? TEXT("bare hands") : *Dungeon::ItemName(Spare));
			if (!SpareOff.IsEmpty())
			{
				Text += TEXT(" + ") + Dungeon::ItemName(SpareOff);
			}
			DrawShadowText(Text, FLinearColor(0.6f, 0.6f, 0.6f), X + 24.f * S, Y, Small, S);
			Y += 22.f * S;
		}
	}
	int32 Worn = 0;
	for (int32 i = 0; i < Dungeon::NumGearSlots; ++i)
	{
		Worn += Player->GetEquippedItem(static_cast<EGearSlot>(i)).IsEmpty() ? 0 : 1;
	}
	DrawShadowText(FString::Printf(TEXT("Gear %d/%d slots     Pack %d/%d     [%s] inventory"), Worn, Dungeon::NumGearSlots, Player->GetPackCount(), Player->GetPackCapacity(),
		*DelveInput::Hint(GM->GetSettings(), EDelveAction::Inventory)),
		Player->IsPackFull() ? FLinearColor(1.f, 0.6f, 0.4f) : FLinearColor(0.75f, 0.75f, 0.75f), X, Y + 4.f * S, Small, S);

	}
	const FString Controls = DelveInput::ControlsLine(GM->GetSettings(), GM->IsInTown());   // follows your bindings
	float TW = 0.f, TH = 0.f;
	GetTextSize(Controls, TW, TH, Small, S);
	DrawShadowText(Controls, FLinearColor(0.7f, 0.7f, 0.7f, 0.75f), Canvas->ClipX - TW - 24.f * S, Canvas->ClipY - 32.f * S, Small, S);
}

// ---------------------------------------------------------------------------------------------
// Maps

namespace
{
	/** Map units are 24 m (about one room across); X east, Y north. */
	constexpr float MapUnit = 2400.f;

	FVector2f PlanToMap(const FVector2D& Plan)
	{
		return FVector2f(static_cast<float>(Plan.Y / MapUnit), static_cast<float>(Plan.X / MapUnit));
	}

	/** World location -> map coordinates. */
	FVector2f WorldToGrid(const FVector& World)
	{
		return PlanToMap(ADungeonGenerator::ToPlan(World));
	}

	/** Which rooms the map shows: every room you've stood in, plus the doorways leading off them. */
	void KnownRooms(const TArray<FDungeonNode>& Nodes, TArray<bool>& OutKnown, TArray<bool>& OutVisited, bool bRevealAll = false)
	{
		OutKnown.Init(false, Nodes.Num());
		OutVisited.Init(false, Nodes.Num());
		for (int32 i = 0; i < Nodes.Num(); ++i)
		{
			const ADungeonRoom* Room = Nodes[i].Room.Get();
			if (Room && (Room->IsVisited() || bRevealAll))
			{
				// (Hidden rooms aren't anyone's child, so they only appear once you've stepped inside.)
				OutVisited[i] = true;
				OutKnown[i] = true;
				if (Nodes[i].Parent != INDEX_NONE)
				{
					OutKnown[Nodes[i].Parent] = true;
				}
				for (int32 Child : Nodes[i].Children)
				{
					OutKnown[Child] = true;
				}
			}
		}
	}

	FLinearColor RoomIconColor(ERoomType Type)
	{
		switch (Type)
		{
		case ERoomType::Boss:     return FLinearColor(0.95f, 0.15f, 0.12f);
		case ERoomType::Treasure: return FLinearColor(1.f, 0.82f, 0.2f);
		case ERoomType::Shrine:   return FLinearColor(0.85f, 0.9f, 1.f);
		case ERoomType::Hidden:   return FLinearColor(0.75f, 0.45f, 1.f);
		case ERoomType::Trader:   return FLinearColor(1.f, 0.55f, 0.2f);
		case ERoomType::Start:    return FLinearColor(0.45f, 0.85f, 0.5f);
		default:                  return FLinearColor::Transparent;
		}
	}
}

void ADungeonHUD::DrawKeyIcon(const FVector2f& Center, float Length, int32 KeyIndex, const FLinearColor& Color, const FBox2f* Clip)
{
	const FBox2D Box = DelveKeys::Bounds(KeyIndex);
	const float Scale = Length / static_cast<float>(FMath::Max(1.0, Box.GetSize().X));
	const FVector2D Mid = Box.GetCenter();
	auto ToScreen = [&](const FVector2D& P) { return FVector2f(Center.X + static_cast<float>(P.X - Mid.X) * Scale, Center.Y - static_cast<float>(P.Y - Mid.Y) * Scale); };
	// A dark outline first (each piece drawn slightly fatter), so it reads on any background.
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		const FLinearColor Ink = Pass == 0 ? FLinearColor(0.f, 0.f, 0.f, 0.85f) : Color;
		for (const TArray<FVector2D>& Piece : DelveKeys::Silhouette(KeyIndex))
		{
			FVector2D PieceMid(0.0, 0.0);
			for (const FVector2D& P : Piece) PieceMid += P;
			PieceMid /= FMath::Max(1, Piece.Num());
			TArray<FVector2f> Pts;
			for (const FVector2D& P : Piece)
			{
				FVector2f Q = ToScreen(P);
				if (Pass == 0)
				{
					// Pushed out from the piece's middle by about a pixel.
					const FVector2f From = ToScreen(PieceMid);
					FVector2f D = Q - From;
					const float L = FMath::Sqrt(D.X * D.X + D.Y * D.Y);
					if (L > 0.01f) Q = Q + D * (1.2f / L);
				}
				Pts.Add(Q);
			}
			for (int32 i = 1; i + 1 < Pts.Num(); ++i)
			{
				if (Clip) DrawClippedTriangle(Pts[0], Pts[i], Pts[i + 1], Ink, *Clip);
				else DrawTriangle(Pts[0], Pts[i], Pts[i + 1], Ink);
			}
		}
	}
}

void ADungeonHUD::DrawClippedTriangle(const FVector2f& A, const FVector2f& B, const FVector2f& C, const FLinearColor& Color, const FBox2f& Clip)
{
	// Clip to the box (one edge at a time), then fan out what's left.
	TArray<FVector2f> Poly = { A, B, C };
	auto ClipEdge = [&](int32 Axis, float Value, bool bKeepGreater)
	{
		TArray<FVector2f> Out;
		auto Get = [Axis](const FVector2f& P) { return Axis == 0 ? P.X : P.Y; };
		for (int32 i = 0; i < Poly.Num(); ++i)
		{
			const FVector2f& P = Poly[i];
			const FVector2f& Q = Poly[(i + 1) % Poly.Num()];
			const bool bPIn = bKeepGreater ? Get(P) >= Value : Get(P) <= Value;
			const bool bQIn = bKeepGreater ? Get(Q) >= Value : Get(Q) <= Value;
			if (bPIn) Out.Add(P);
			if (bPIn != bQIn)
			{
				const float T = (Value - Get(P)) / (Get(Q) - Get(P));
				Out.Add(FVector2f(P.X + (Q.X - P.X) * T, P.Y + (Q.Y - P.Y) * T));
			}
		}
		Poly = Out;
	};
	ClipEdge(0, Clip.Min.X, true);
	if (Poly.Num() >= 3) ClipEdge(0, Clip.Max.X, false);
	if (Poly.Num() >= 3) ClipEdge(1, Clip.Min.Y, true);
	if (Poly.Num() >= 3) ClipEdge(1, Clip.Max.Y, false);
	for (int32 i = 1; i + 1 < Poly.Num(); ++i)
	{
		DrawTriangle(Poly[0], Poly[i], Poly[i + 1], Color);
	}
}

void ADungeonHUD::DrawClippedLine(const FVector2f& A, const FVector2f& B, float Thickness, const FLinearColor& Color, const FBox2f& Clip)
{
	FVector2f D = B - A;
	const float L = FMath::Sqrt(D.X * D.X + D.Y * D.Y);
	if (L < 0.01f)
	{
		return;
	}
	D = D * (1.f / L);
	const FVector2f N(-D.Y * Thickness * 0.5f, D.X * Thickness * 0.5f);
	const FVector2f Ext = D * (Thickness * 0.5f);   // square caps, so corners join up
	DrawClippedTriangle(A - Ext + N, B + Ext + N, B + Ext - N, Color, Clip);
	DrawClippedTriangle(A - Ext + N, B + Ext - N, A - Ext - N, Color, Clip);
}

void ADungeonHUD::DrawTriangle(const FVector2f& A, const FVector2f& B, const FVector2f& C, const FLinearColor& Color)
{
	FCanvasTriangleItem Tri(FVector2D(A.X, A.Y), FVector2D(B.X, B.Y), FVector2D(C.X, C.Y), GWhiteTexture);
	Tri.SetColor(Color);
	Tri.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Tri);
}

void ADungeonHUD::DrawMapView(ADungeonGenerator* Generator, ADungeonCharacter* Player, const FBox2f& Area, float Cell, const FVector2f& CenterGrid, bool bFull, float S)
{
	const TArray<FDungeonNode>& Nodes = Generator->GetNodes();
	TArray<bool> Known, Visited;
	KnownRooms(Nodes, Known, Visited, Player->IsMapRevealed());
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector2f Mid = Area.GetCenter();
	auto ToScreen = [&](const FVector2f& G)
	{
		return FVector2f(Mid.X + (G.X - CenterGrid.X) * Cell, Mid.Y - (G.Y - CenterGrid.Y) * Cell);
	};
	auto Inside = [&](const FVector2f& P, float Margin)
	{
		return P.X >= Area.Min.X + Margin && P.X <= Area.Max.X - Margin && P.Y >= Area.Min.Y + Margin && P.Y <= Area.Max.Y - Margin;
	};
	const int32 Current = Generator->GetCurrentRoomIndex();
	auto MapPoint = [&](const FVector2D& Plan) { return ToScreen(PlanToMap(Plan)); };

	// Rooms, in their real shapes.
	for (int32 i = 0; i < Nodes.Num(); ++i)
	{
		if (!Known[i])
		{
			continue;
		}
		const FDungeonNode& Node = Nodes[i];
		const ADungeonRoom* Room = Node.Room.Get();
		TArray<FVector2f> Pts;
		FVector2f Lo(1e9f, 1e9f), Hi(-1e9f, -1e9f);
		for (const FVector2D& P : Node.Outline)
		{
			const FVector2f Q = MapPoint(P);
			Pts.Add(Q);
			Lo.X = FMath::Min(Lo.X, Q.X); Lo.Y = FMath::Min(Lo.Y, Q.Y);
			Hi.X = FMath::Max(Hi.X, Q.X); Hi.Y = FMath::Max(Hi.Y, Q.Y);
		}
		if (Hi.X < Area.Min.X || Lo.X > Area.Max.X || Hi.Y < Area.Min.Y || Lo.Y > Area.Max.Y)
		{
			continue;
		}
		const bool bCurrent = i == Current;
		FLinearColor Fill(0.12f, 0.11f, 0.10f, 0.9f);                       // seen through a doorway, not entered
		if (Visited[i] && Room && Room->IsInCombat()) Fill = FLinearColor(0.42f, 0.12f, 0.1f, 1.f);
		else if (Visited[i] && Room && Room->IsCleared()) Fill = FLinearColor(0.36f, 0.34f, 0.31f, 1.f);
		else if (Visited[i]) Fill = FLinearColor(0.28f, 0.24f, 0.22f, 1.f);
		if (bCurrent)
		{
			const float Pulse = 0.5f + 0.5f * FMath::Sin(Now * 4.f);
			Fill = FMath::Lerp(Fill, FLinearColor(0.75f, 0.68f, 0.5f, 1.f), 0.35f + 0.15f * Pulse);
		}
		for (int32 t = 0; t + 2 < Node.Triangles.Num(); t += 3)
		{
			DrawClippedTriangle(Pts[Node.Triangles[t]], Pts[Node.Triangles[t + 1]], Pts[Node.Triangles[t + 2]], Fill, Area);
		}
		const float Border = FMath::Max(1.5f, (bCurrent ? 3.f : 2.f) * S);
		const FLinearColor Edge = bCurrent ? FLinearColor(1.f, 0.9f, 0.6f, 1.f) : FLinearColor(0.05f, 0.04f, 0.04f, 1.f);
		for (int32 k = 0; k < Pts.Num(); ++k)
		{
			DrawClippedLine(Pts[k], Pts[(k + 1) % Pts.Num()], Border, Edge, Area);
		}
	}

	// Doorways between known rooms: grey when open, red while a fight seals them, key-coloured when locked.
	for (int32 i = 0; i < Nodes.Num(); ++i)
	{
		const FDungeonNode& Node = Nodes[i];
		if (Node.Parent == INDEX_NONE || Node.Type == ERoomType::Hidden || !Known[i] || !Known[Node.Parent])
		{
			continue;
		}
		const ADungeonDoor* Door = Node.DoorToParent.Get();
		const ADungeonRoom* RoomA = Node.Room.Get();
		const ADungeonRoom* RoomB = Nodes[Node.Parent].Room.Get();
		const bool bLocked = Door && Door->IsLocked();
		const bool bSealed = (RoomA && RoomA->IsInCombat()) || (RoomB && RoomB->IsInCombat());
		FLinearColor Color(0.62f, 0.58f, 0.52f, 1.f);
		if (bSealed) Color = FLinearColor(0.8f, 0.2f, 0.15f, 1.f);
		if (bLocked) Color = Dungeon::KeyColor(Door->GetKeyIndex());
		const FVector2D Along(-Node.DoorDir.Y, Node.DoorDir.X);
		const FVector2f A = MapPoint(Node.DoorMid - Along * (Dungeon::DoorWidth * 0.65f));
		const FVector2f B = MapPoint(Node.DoorMid + Along * (Dungeon::DoorWidth * 0.65f));
		DrawClippedLine(A, B, FMath::Max(3.f * S, Cell * (bLocked ? 0.12f : 0.08f)), Color, Area);
		if (bLocked)
		{
			// The key it wants, drawn beside the gate.
			DrawKeyIcon((A + B) * 0.5f, FMath::Max(18.f * S, Cell * 0.45f), Door->GetKeyIndex(), Color, &Area);
		}
	}

	// What kind of room, if you know, and what's left to do there.
	for (int32 i = 0; i < Nodes.Num(); ++i)
	{
		if (!Known[i])
		{
			continue;
		}
		const FDungeonNode& Node = Nodes[i];
		const ADungeonRoom* Room = Node.Room.Get();
		const FVector2f C = MapPoint(Node.Heart);
		const FLinearColor Icon = RoomIconColor(Node.Type);
		if (Icon.A > 0.f && (Visited[i] || Node.Type == ERoomType::Boss || Node.Type == ERoomType::Start))
		{
			const float IS = Cell * 0.2f;
			if (Inside(C, IS))
			{
				// A diamond for the boss, squares for the rest.
				if (Node.Type == ERoomType::Boss)
				{
					DrawTriangle(C + FVector2f(0.f, -IS), C + FVector2f(IS, 0.f), C + FVector2f(0.f, IS), Icon);
					DrawTriangle(C + FVector2f(0.f, -IS), C + FVector2f(-IS, 0.f), C + FVector2f(0.f, IS), Icon);
				}
				else
				{
					DrawRect(Icon, C.X - IS * 0.5f, C.Y - IS * 0.5f, IS, IS);
				}
			}
		}
		if (!Visited[i] && Inside(C, Cell * 0.2f) && Node.Type != ERoomType::Boss && Node.Type != ERoomType::Start)
		{
			DrawCenteredText(TEXT("?"), FLinearColor(0.55f, 0.5f, 0.45f, 0.8f), C.X, C.Y - Cell * 0.14f, GEngine->GetSmallFont(), FMath::Max(0.6f, Cell / 60.f));
		}
		// The key this room will give up once it's cleared.
		if (Visited[i] && Room && !Room->IsCleared() && Room->GetKeysToDrop().Num() > 0)
		{
			const int32 Key = Room->GetKeysToDrop()[0];
			DrawKeyIcon(C + FVector2f(Cell * 0.3f, -Cell * 0.26f), FMath::Max(16.f * S, Cell * 0.42f), Key, Dungeon::KeyColor(Key), &Area);
		}
		if (bFull && Visited[i] && Node.Type == ERoomType::Boss)
		{
			DrawCenteredText(TEXT("BOSS"), FLinearColor(1.f, 0.4f, 0.35f), C.X, C.Y + Cell * 0.25f, GEngine->GetSmallFont(), S * 0.8f);
		}
	}

	// Things in rooms you've visited: unopened chests, stairs and portals, dropped keys, loot piles.
	UWorld* World = GetWorld();
	auto RoomVisitedAt = [&](const FVector& Location)
	{
		const int32 Index = Generator->RoomIndexAt(Location, Current);
		return Visited.IsValidIndex(Index) && Visited[Index];
	};
	auto Dot = [&](const FVector& Location, const FLinearColor& Color, float Size)
	{
		const FVector2f P = ToScreen(WorldToGrid(Location));
		if (Inside(P, Size))
		{
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.8f), P.X - Size * 0.5f - 1.f, P.Y - Size * 0.5f - 1.f, Size + 2.f, Size + 2.f);
			DrawRect(Color, P.X - Size * 0.5f, P.Y - Size * 0.5f, Size, Size);
		}
	};
	const float DotSize = FMath::Clamp(Cell * 0.09f, 4.f * S, 9.f * S);
	for (TActorIterator<ADungeonInteractable> It(World); It; ++It)
	{
		const ADungeonInteractable* Thing = *It;
		if (!Thing || Thing->IsUsed() || !RoomVisitedAt(Thing->GetActorLocation()))
		{
			continue;
		}
		switch (Thing->GetKind())
		{
		case EInteractKind::Chest:    Dot(Thing->GetActorLocation(), FLinearColor(1.f, 0.78f, 0.25f), DotSize); break;
		case EInteractKind::LootPile: Dot(Thing->GetActorLocation(), FLinearColor(0.8f, 0.6f, 0.3f), DotSize); break;
		case EInteractKind::Stairs:   Dot(Thing->GetActorLocation(), FLinearColor(0.4f, 0.9f, 1.f), DotSize * 1.4f); break;
		case EInteractKind::Portal:   Dot(Thing->GetActorLocation(), FLinearColor(0.6f, 0.5f, 1.f), DotSize * 1.4f); break;
		case EInteractKind::Shrine:   Dot(Thing->GetActorLocation(), FLinearColor(0.9f, 0.95f, 1.f), DotSize); break;
		default: break;
		}
	}
	for (TActorIterator<ADungeonPickup> It(World); It; ++It)
	{
		if (It->GetPickupType() == EPickupType::Key && RoomVisitedAt(It->GetActorLocation()))
		{
			const FVector2f At = ToScreen(WorldToGrid(It->GetActorLocation()));
			if (Inside(At, Cell * 0.3f))
			{
				DrawKeyIcon(At, FMath::Max(18.f * S, Cell * 0.5f), It->GetKeyIndex(), Dungeon::KeyColor(It->GetKeyIndex()), &Area);
			}
		}
	}

	// Foes in the room you're in.
	const ADungeonRoom* CurrentRoom = Nodes.IsValidIndex(Current) ? Nodes[Current].Room.Get() : nullptr;
	if (CurrentRoom)
	{
		for (TActorIterator<ADungeonEnemy> It(World); It; ++It)
		{
			const ADungeonEnemy* Enemy = *It;
			if (!Enemy || Enemy->IsDying())
			{
				continue;
			}
			if (Generator->RoomIndexAt(Enemy->GetActorLocation(), Current) == Current)
			{
				Dot(Enemy->GetActorLocation(), Enemy->IsBoss() ? FLinearColor(1.f, 0.1f, 0.1f) : Enemy->IsElite() ? FLinearColor(1.f, 0.6f, 0.2f) : FLinearColor(0.9f, 0.25f, 0.2f),
					DotSize * (Enemy->IsBoss() ? 1.8f : 1.f));
			}
		}
	}

	// You: an arrow pointing where the camera looks.
	const FVector2f P = ToScreen(WorldToGrid(Player->GetActorLocation()));
	if (Inside(P, 2.f))
	{
		float Yaw = Player->GetActorRotation().Yaw;
		if (const AController* C = Player->GetController())
		{
			Yaw = C->GetControlRotation().Yaw;
		}
		// World yaw 0 is north (screen up); yaw grows clockwise, as screen angles do with Y pointing down.
		const float Rad = FMath::DegreesToRadians(Yaw);
		const FVector2f Fwd(FMath::Sin(Rad), -FMath::Cos(Rad));
		const FVector2f Side(-Fwd.Y, Fwd.X);
		const float L = FMath::Clamp(Cell * 0.16f, 7.f * S, 16.f * S);
		const FVector2f Tip = P + Fwd * L;
		const FVector2f BackL = P - Fwd * L * 0.6f + Side * L * 0.65f;
		const FVector2f BackR = P - Fwd * L * 0.6f - Side * L * 0.65f;
		const float O = 2.f * S;
		DrawTriangle(Tip + Fwd * O, BackL + (Side - Fwd) * O, BackR + (-Side - Fwd) * O, FLinearColor(0.f, 0.f, 0.f, 0.85f));
		DrawTriangle(Tip, BackL, P - Fwd * L * 0.25f, FLinearColor(1.f, 0.95f, 0.75f, 1.f));
		DrawTriangle(Tip, P - Fwd * L * 0.25f, BackR, FLinearColor(0.85f, 0.78f, 0.55f, 1.f));
	}
}

void ADungeonHUD::DrawMinimap(ADungeonGenerator* Generator, ADungeonCharacter* Player, ADungeonGameMode* GM, float S)
{
	const int32 SizeSetting = GM->GetSettings().MinimapSize;
	if (!Generator || Generator->GetNodes().Num() == 0 || SizeSetting <= 0)
	{
		return;
	}
	static const float Sizes[4] = { 0.f, 210.f, 280.f, 370.f };
	const float Size = Sizes[FMath::Clamp(SizeSetting, 1, 3)] * S;
	const float X = Canvas->ClipX - Size - 30.f * S;
	const float Y = 30.f * S;
	const FBox2f Area(FVector2f(X, Y), FVector2f(X + Size, Y + Size));

	DrawRect(FLinearColor(0.55f, 0.42f, 0.25f, 0.9f), X - 3.f * S, Y - 3.f * S, Size + 6.f * S, Size + 6.f * S);
	DrawRect(FLinearColor(0.03f, 0.025f, 0.02f, 0.82f), X, Y, Size, Size);

	// Follows you smoothly, about four rooms across.
	const FVector2f Target = WorldToGrid(Player->GetActorLocation());
	const float Dt = FMath::Min(GetWorld()->GetDeltaSeconds(), 0.1f);
	MinimapCenter = bMinimapCentered ? MinimapCenter + (Target - MinimapCenter) * FMath::Min(1.f, Dt * 8.f) : Target;
	bMinimapCentered = true;
	DrawMapView(Generator, Player, Area, Size / 4.2f, MinimapCenter, false, S);

	UFont* Small = GEngine->GetSmallFont();
	DrawCenteredText(TEXT("N"), FLinearColor(1.f, 0.9f, 0.6f), X + Size * 0.5f, Y + 3.f * S, Small, S * 0.9f);
	const FString Hint = FString::Printf(TEXT("[%s] map"), *DelveInput::Hint(GM->GetSettings(), EDelveAction::Map));
	float TW = 0.f, TH = 0.f;
	GetTextSize(Hint, TW, TH, Small, S * 0.8f);
	DrawShadowText(Hint, FLinearColor(0.75f, 0.7f, 0.6f, 0.8f), X + Size - TW, Y + Size + 6.f * S, Small, S * 0.8f);
}

void ADungeonHUD::DrawFullMap(ADungeonGenerator* Generator, ADungeonCharacter* Player, ADungeonGameMode* GM, float S)
{
	if (!Generator || Generator->GetNodes().Num() == 0)
	{
		return;
	}
	const TArray<FDungeonNode>& Nodes = Generator->GetNodes();
	TArray<bool> Known, Visited;
	KnownRooms(Nodes, Known, Visited, Player->IsMapRevealed());

	UFont* Big = GEngine->GetLargeFont();
	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();

	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	const float PanelH = Canvas->ClipY * 0.84f;
	const float PanelW = FMath::Min(Canvas->ClipX * 0.9f, PanelH * 1.55f);
	const float PX = (Canvas->ClipX - PanelW) * 0.5f;
	const float PY = (Canvas->ClipY - PanelH) * 0.5f;
	DrawRect(FLinearColor(0.06f, 0.05f, 0.04f, 0.95f), PX, PY, PanelW, PanelH);
	DrawRect(FLinearColor(0.55f, 0.42f, 0.25f, 1.f), PX, PY, PanelW, 3.f * S);
	DrawShadowText(FString::Printf(TEXT("Floor %d  -  %s"), GM->GetFloor(), *GM->GetThemeName()), FLinearColor(1.f, 0.88f, 0.6f), PX + 30.f * S, PY + 18.f * S, Big, S);

	// Fit every known room into the map area (legend on the right).
	const float LegendW = 280.f * S;
	const FBox2f Area(FVector2f(PX + 30.f * S, PY + 80.f * S), FVector2f(PX + PanelW - LegendW - 30.f * S, PY + PanelH - 30.f * S));
	float MinX = 1e9f, MaxX = -1e9f, MinY = 1e9f, MaxY = -1e9f;
	int32 Explored = 0, Total = 0;
	for (int32 i = 0; i < Nodes.Num(); ++i)
	{
		Total += Nodes[i].Type != ERoomType::Hidden ? 1 : 0;
		Explored += Visited[i] && Nodes[i].Type != ERoomType::Hidden ? 1 : 0;
		if (!Known[i])
		{
			continue;
		}
		for (const FVector2D& P : Nodes[i].Outline)
		{
			const FVector2f M = PlanToMap(P);
			MinX = FMath::Min(MinX, M.X); MaxX = FMath::Max(MaxX, M.X);
			MinY = FMath::Min(MinY, M.Y); MaxY = FMath::Max(MaxY, M.Y);
		}
	}
	if (MinX > MaxX)
	{
		return;
	}
	const FVector2f AreaSize = Area.GetSize();
	const float Cell = FMath::Min3(AreaSize.X / (MaxX - MinX + 0.4f), AreaSize.Y / (MaxY - MinY + 0.4f), 110.f * S);
	DrawMapView(Generator, Player, Area, Cell, FVector2f((MinX + MaxX) * 0.5f, (MinY + MaxY) * 0.5f), true, S);

	// Legend and floor progress.
	float LX = PX + PanelW - LegendW;
	float LY = PY + 90.f * S;
	DrawShadowText(FString::Printf(TEXT("Rooms explored  %d / %d"), Explored, Total), FLinearColor(0.9f, 0.85f, 0.75f), LX, LY, Font, S * 0.8f);
	LY += 34.f * S;
	if (Player->GetKeys().Num() > 0)
	{
		DrawShadowText(TEXT("Keys"), FLinearColor(0.8f, 0.75f, 0.65f), LX, LY, Small, S);
		float KX = LX + 72.f * S;
		for (int32 Key : Player->GetKeys())
		{
			DrawKeyIcon(FVector2f(KX, LY + 10.f * S), 40.f * S, Key, Dungeon::KeyColor(Key));
			KX += 48.f * S;
		}
		LY += 30.f * S;
	}
	LY += 10.f * S;
	struct FLegend { FLinearColor Color; const TCHAR* Label; };
	const FLegend Legend[] =
	{
		{ FLinearColor(1.f, 0.95f, 0.75f), TEXT("You") },
		{ FLinearColor(0.75f, 0.68f, 0.5f), TEXT("Current room") },
		{ FLinearColor(0.36f, 0.34f, 0.31f), TEXT("Cleared") },
		{ FLinearColor(0.42f, 0.12f, 0.1f), TEXT("Fight in progress") },
		{ FLinearColor(0.12f, 0.11f, 0.1f), TEXT("Unexplored") },
		{ RoomIconColor(ERoomType::Boss), TEXT("Boss chamber") },
		{ RoomIconColor(ERoomType::Treasure), TEXT("Treasure room") },
		{ RoomIconColor(ERoomType::Shrine), TEXT("Shrine") },
		{ RoomIconColor(ERoomType::Hidden), TEXT("Hidden chamber") },
		{ RoomIconColor(ERoomType::Trader), TEXT("Wandering trader") },
		{ FLinearColor(1.f, 0.78f, 0.25f), TEXT("Unopened chest") },
		{ FLinearColor(0.4f, 0.9f, 1.f), TEXT("Stairs down") },
		{ FLinearColor(0.6f, 0.5f, 1.f), TEXT("Portal home") },
		{ FLinearColor(0.8f, 0.2f, 0.15f), TEXT("Sealed door") },
		{ Dungeon::KeyColor(0), TEXT("Locked door / key (shown by its design)") },
	};
	for (const FLegend& Item : Legend)
	{
		DrawRect(FLinearColor::Black, LX - 1.f, LY + 3.f * S - 1.f, 16.f * S + 2.f, 16.f * S + 2.f);
		DrawRect(Item.Color, LX, LY + 3.f * S, 16.f * S, 16.f * S);
		DrawShadowText(Item.Label, FLinearColor(0.85f, 0.8f, 0.72f), LX + 26.f * S, LY, Small, S);
		LY += 26.f * S;
	}
	DrawShadowText(FString::Printf(TEXT("[%s] close"), *DelveInput::Hint(GM->GetSettings(), EDelveAction::Map)), FLinearColor(0.7f, 0.7f, 0.7f), LX, PY + PanelH - 44.f * S, Small, S);
}

// ---------------------------------------------------------------------------------------------
// Expedition summary

void ADungeonHUD::DrawRunSummary(ADungeonCharacter* Player, ADungeonGameMode* GM, float S)
{
	const FRunStats& Run = GM->GetLastRun();
	const FLifetimeStats& Life = GM->GetLifetime();
	UFont* Big = GEngine->GetLargeFont();
	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();

	// Numbers count up over the first second and a half.
	const float Age = GetWorld()->GetRealTimeSeconds() - Player->GetMenuOpenTime();
	const float Count = FMath::Clamp(Age / 1.5f, 0.f, 1.f);
	const float CountEase = 1.f - FMath::Pow(1.f - Count, 3.f);
	auto N = [CountEase](float Value) { return FString::FromInt(FMath::RoundToInt(Value * CountEase)); };

	const float W = 1240.f * S;
	const float H = 780.f * S;
	const float X = (Canvas->ClipX - W) * 0.5f;
	const float Y = (Canvas->ClipY - H) * 0.5f;
	const FLinearColor Accent = Run.bDied ? FLinearColor(0.8f, 0.2f, 0.15f) : FLinearColor(0.85f, 0.65f, 0.3f);
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	DrawRect(FLinearColor(0.06f, 0.05f, 0.04f, 0.96f), X, Y, W, H);
	DrawRect(Accent, X, Y, W, 4.f * S);

	// Heading.
	DrawCenteredText(Run.bDied ? TEXT("EXPEDITION LOST") : TEXT("EXPEDITION COMPLETE"), Run.bDied ? FLinearColor(1.f, 0.35f, 0.3f) : FLinearColor(1.f, 0.85f, 0.5f),
		X + W * 0.5f, Y + 22.f * S, Big, S * 1.4f);
	DrawCenteredText(Run.Verdict(), FLinearColor(0.85f, 0.8f, 0.7f), X + W * 0.5f, Y + 84.f * S, Font, S * 0.9f);
	const int32 Secs = FMath::FloorToInt(Run.Duration);
	FString Line = FString::Printf(TEXT("Reached floor %d   -   %d:%02d underground"), Run.DeepestFloor, Secs / 60, Secs % 60);
	if (Run.bDied && !Run.KilledBy.IsEmpty())
	{
		Line += FString::Printf(TEXT("   -   slain by %s"), *Run.KilledBy);
	}
	DrawCenteredText(Line, FLinearColor(0.7f, 0.66f, 0.6f), X + W * 0.5f, Y + 118.f * S, Small, S);
	if (Run.bNewRecord)
	{
		const float Pulse = 0.75f + 0.25f * FMath::Sin(Age * 5.f);
		DrawCenteredText(TEXT("NEW DEEPEST FLOOR!"), FLinearColor(1.f, 0.9f, 0.3f, Pulse), X + W * 0.5f, Y + 144.f * S, Font, S * 0.85f);
	}

	// Left: the numbers.
	const float ColTop = Y + 190.f * S;
	float RY = ColTop;
	const float LX = X + 50.f * S;
	const float LW = 520.f * S;
	auto Row = [&](const TCHAR* Label, const FString& Value, const FLinearColor& Color)
	{
		DrawShadowText(Label, FLinearColor(0.8f, 0.75f, 0.68f), LX, RY, Font, S * 0.75f);
		float TW = 0.f, TH = 0.f;
		GetTextSize(Value, TW, TH, Font, S * 0.75f);
		DrawShadowText(Value, Color, LX + LW - TW, RY, Font, S * 0.75f);
		DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.05f), LX, RY + 27.f * S, LW, 1.f);
		RY += 31.f * S;
	};
	const FLinearColor White(0.95f, 0.93f, 0.88f);
	Row(TEXT("Floors descended"), N(static_cast<float>(Run.FloorsDescended)), White);
	Row(TEXT("Rooms cleared"), N(static_cast<float>(Run.RoomsCleared)), White);
	Row(TEXT("Foes slain"), N(static_cast<float>(Run.Kills)), White);
	Row(TEXT("Champions slain"), N(static_cast<float>(Run.EliteKills)), FLinearColor(1.f, 0.75f, 0.4f));
	Row(TEXT("Bosses slain"), N(static_cast<float>(Run.BossesSlain.Num())), FLinearColor(1.f, 0.5f, 0.45f));
	Row(TEXT("Damage dealt"), N(Run.DamageDealt), White);
	Row(TEXT("Biggest hit"), N(Run.BiggestHit), FLinearColor(1.f, 0.85f, 0.35f));
	Row(TEXT("Damage taken"), N(Run.DamageTaken), FLinearColor(1.f, 0.55f, 0.5f));
	Row(TEXT("Parries / blocks / dodges"), FString::Printf(TEXT("%s / %s / %s"), *N(static_cast<float>(Run.Parries)), *N(static_cast<float>(Run.Blocks)), *N(static_cast<float>(Run.Dodges))), White);
	Row(TEXT("Draughts drunk"), N(static_cast<float>(Run.DraughtsDrunk)), FLinearColor(1.f, 0.5f, 0.55f));
	Row(TEXT("Chests opened"), N(static_cast<float>(Run.ChestsOpened)), FLinearColor(1.f, 0.8f, 0.35f));
	Row(TEXT("Secrets found"), N(static_cast<float>(Run.SecretsFound)), FLinearColor(0.8f, 0.6f, 1.f));

	// Right: the haul, and what became of it.
	const float HX = X + 640.f * S;
	const float HW = W - 690.f * S;
	float HY = ColTop;
	DrawShadowText(Run.bDied ? TEXT("Haul lost to the dungeon") : TEXT("Haul banked"), Run.bDied ? FLinearColor(1.f, 0.45f, 0.4f) : FLinearColor(1.f, 0.85f, 0.45f), HX, HY, Font, S * 0.85f);
	HY += 36.f * S;
	DrawRect(FLinearColor(0.1f, 0.08f, 0.06f, 0.9f), HX - 10.f * S, HY - 6.f * S, HW + 20.f * S, 300.f * S);
	DrawShadowText(FString::Printf(TEXT("%s gold"), *N(static_cast<float>(Run.HaulGold))), FLinearColor(1.f, 0.82f, 0.3f), HX, HY, Font, S * 0.8f);
	HY += 32.f * S;
	const int32 MaxShown = 8;
	if (Run.Haul.Num() == 0)
	{
		DrawShadowText(TEXT("No gear this time."), FLinearColor(0.6f, 0.58f, 0.55f), HX, HY, Small, S);
	}
	for (int32 i = 0; i < Run.Haul.Num() && i < MaxShown; ++i)
	{
		const FItemData& Item = Run.Haul[i];
		FLinearColor Color = ItemTextColor(Item);
		if (Run.bDied)
		{
			Color = FLinearColor(Color.R * 0.55f, Color.G * 0.55f, Color.B * 0.55f, 1.f);
		}
		const FString Name = Dungeon::ItemName(Item);
		DrawShadowText(Name, Color, HX, HY, Small, S * 1.05f);
		if (Run.bDied)
		{
			float TW = 0.f, TH = 0.f;
			GetTextSize(Name, TW, TH, Small, S * 1.05f);
			DrawRect(FLinearColor(0.8f, 0.2f, 0.15f, 0.8f), HX, HY + TH * 0.55f, TW, 2.f * S); // struck through
		}
		HY += 27.f * S;
	}
	if (Run.Haul.Num() > MaxShown)
	{
		DrawShadowText(FString::Printf(TEXT("...and %d more"), Run.Haul.Num() - MaxShown), FLinearColor(0.65f, 0.62f, 0.58f), HX, HY, Small, S);
	}

	// Bosses felled this run.
	HY = ColTop + 350.f * S;
	if (Run.BossesSlain.Num() > 0)
	{
		DrawShadowText(TEXT("Bosses felled"), FLinearColor(1.f, 0.55f, 0.45f), HX, HY, Font, S * 0.75f);
		HY += 30.f * S;
		FString Names;
		for (int32 i = 0; i < Run.BossesSlain.Num() && i < 4; ++i)
		{
			Names += (i > 0 ? TEXT(",  ") : TEXT("")) + Run.BossesSlain[i];
		}
		if (Run.BossesSlain.Num() > 4)
		{
			Names += FString::Printf(TEXT("  +%d"), Run.BossesSlain.Num() - 4);
		}
		DrawShadowText(Names, FLinearColor(0.9f, 0.8f, 0.75f), HX, HY, Small, S);
	}

	// Bottom: renown and lifetime records.
	const float BY = Y + H - 120.f * S;
	DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.08f), X + 40.f * S, BY - 14.f * S, W - 80.f * S, 1.f);
	DrawShadowText(TEXT("Renown"), FLinearColor(0.85f, 0.78f, 0.65f), LX, BY, Font, S * 0.9f);
	DrawShadowText(N(static_cast<float>(Run.Renown)), Accent, LX + 150.f * S, BY - 6.f * S, Big, S * 1.1f);
	if (Run.Renown >= Life.BestRenown && Run.Renown > 0 && Count >= 1.f)
	{
		DrawShadowText(TEXT("personal best!"), FLinearColor(1.f, 0.9f, 0.3f), LX + 340.f * S, BY + 6.f * S, Small, S);
	}
	DrawShadowText(FString::Printf(TEXT("Lifetime:  %d foes slain  -  %d gold banked  -  %d deaths  -  best renown %d  -  deepest floor %d"),
		Life.Kills, Life.GoldBanked, Life.Deaths, Life.BestRenown, GM->GetDeepestFloor()), FLinearColor(0.65f, 0.62f, 0.58f), LX, BY + 48.f * S, Small, S);

	if (Age > 0.4f)
	{
		DrawCenteredText(TEXT("Press E / Enter / (A) to continue"), FLinearColor(0.75f, 0.75f, 0.75f, FMath::Clamp((Age - 0.4f) * 3.f, 0.f, 1.f)),
			X + W * 0.5f, Y + H - 36.f * S, Small, S);
	}
}

void ADungeonHUD::DrawBossBar(ADungeonGameMode* GM, float S)
{
	ADungeonEnemy* Boss = GM->ActiveBoss.Get();
	if (!Boss)
	{
		return;
	}
	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();
	const float W = 760.f * S;
	const float X = (Canvas->ClipX - W) * 0.5f;
	const float Y = 76.f * S;
	DrawCenteredText(Boss->GetDisplayName(), FLinearColor(1.f, 0.6f, 0.55f), Canvas->ClipX * 0.5f, Y - 54.f * S, Font, S * 1.1f);
	DrawCenteredText(Boss->GetDef().Title, FLinearColor(0.85f, 0.75f, 0.7f), Canvas->ClipX * 0.5f, Y - 24.f * S, Small, S);
	DrawBar(X, Y, W, 18.f * S, Boss->GetHealthPct(), FLinearColor(0.7f, 0.05f, 0.15f));
	DrawBar(X, Y + 22.f * S, W, 4.f * S, Boss->GetStaggerPct(), FLinearColor(1.f, 0.85f, 0.2f));
}

void ADungeonHUD::DrawPromptAndMessages(ADungeonCharacter* Player, float S)
{
	UFont* Font = GEngine->GetMediumFont();
	const float CX = Canvas->ClipX * 0.5f;

	FLinearColor PromptColor = FLinearColor::White;
	const FString Prompt = Player->GetInteractPrompt(PromptColor);
	const float Dig = Player->GetDigProgress();
	if (Dig >= 0.f)
	{
		const float W = 260.f * S;
		DrawCenteredText(TEXT("Digging..."), FLinearColor(0.9f, 0.8f, 0.6f), CX, Canvas->ClipY * 0.5f + 70.f * S, Font, S * 0.9f);
		DrawBar(CX - W * 0.5f, Canvas->ClipY * 0.5f + 100.f * S, W, 12.f * S, Dig, FLinearColor(0.75f, 0.55f, 0.3f));
	}
	else if (!Prompt.IsEmpty())
	{
		DrawCenteredText(Prompt, PromptColor, CX, Canvas->ClipY * 0.5f + 90.f * S, Font, S);
	}

	// Trial countdown.
	for (TActorIterator<ADungeonRoom> It(GetWorld()); It; ++It)
	{
		if (It->IsTrialActive())
		{
			const float Left = It->GetTrialRemaining();
			const FLinearColor Color = Left < 10.f ? FLinearColor(1.f, 0.4f, 0.3f) : FLinearColor(1.f, 0.85f, 0.4f);
			DrawCenteredText(FString::Printf(TEXT("TRIAL  %d:%02d   -   %d left"), FMath::FloorToInt(Left) / 60, FMath::FloorToInt(Left) % 60, It->GetSecretAliveCount()),
				Color, CX, 150.f * S, GEngine->GetLargeFont(), S * 0.9f);
			break;
		}
	}

	const TArray<FDungeonMessage>& Messages = Player->GetMessages();
	const float Now = GetWorld()->GetTimeSeconds();
	float Y = Canvas->ClipY - 200.f * S;
	int32 Shown = 0;
	for (int32 i = Messages.Num() - 1; i >= 0 && Shown < 5; --i, ++Shown)
	{
		const float Age = Now - Messages[i].Time;
		FLinearColor Color = Messages[i].Color;
		Color.A = FMath::Clamp(1.f - (Age - 4.f) / 1.5f, 0.f, 1.f);
		DrawCenteredText(Messages[i].Text, Color, CX, Y, Font, S * 0.95f);
		Y -= 27.f * S;
	}
}

void ADungeonHUD::DrawCenterText(ADungeonCharacter* Player, ADungeonGameMode* GM, float S)
{
	UFont* Big = GEngine->GetLargeFont();
	UFont* Medium = GEngine->GetMediumFont();
	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;

	if (Player->IsDead())
	{
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
		DrawCenteredText(TEXT("YOU HAVE FALLEN"), FLinearColor(0.9f, 0.1f, 0.1f), CX, CY - 80.f * S, Big, 2.3f * S);
		const FString& Killer = GM->Run().KilledBy;
		if (!Killer.IsEmpty())
		{
			DrawCenteredText(FString::Printf(TEXT("Slain by %s"), *Killer), FLinearColor(1.f, 0.6f, 0.55f), CX, CY - 10.f * S, Medium, 1.f * S);
		}
		DrawCenteredText(FString::Printf(TEXT("Floor %d.  Your haul stays in the dungeon.  Press R to wake in Lanternrest."), GM->GetFloor()),
			FLinearColor::White, CX, CY + 30.f * S, Medium, 1.05f * S);
		return;
	}

	if (!GM->IsInTown())
	{
		const float SinceFloorStart = GetWorld()->GetTimeSeconds() - GM->GetFloorStartTime();
		if (SinceFloorStart < 3.5f)
		{
			const float Alpha = FMath::Clamp(3.5f - SinceFloorStart, 0.f, 1.f);
			DrawCenteredText(FString::Printf(TEXT("FLOOR %d"), GM->GetFloor()), FLinearColor(1.f, 0.9f, 0.6f, Alpha), CX, CY - 270.f * S, Big, 2.f * S);
			DrawCenteredText(GM->GetThemeName(), FLinearColor(0.9f, 0.9f, 0.9f, Alpha), CX, CY - 200.f * S, Medium, 1.2f * S);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Menus

void ADungeonHUD::DrawItemDetails(ADungeonCharacter* Player, const FItemData& Item, float X, float Y, float W, float S)
{
	const FTextFitScope Fit(TextFitRight, X + W);
	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();
	const int32 Tier = Dungeon::TierOf(Item.Level);

	DrawShadowText(Dungeon::ItemName(Item), ItemTextColor(Item), X, Y, Font, S * 0.9f);
	Y += 32.f * S;
	const FString RatingText = Tier == Dungeon::NumTiers - 1
		? FString::Printf(TEXT("rating %d (no limit)"), Dungeon::RatingOf(Item.Level))
		: FString::Printf(TEXT("rating %d / 9"), Dungeon::RatingOf(Item.Level));
	DrawShadowText(FString::Printf(TEXT("%s  (tier %d of %d)   %s"), *Dungeon::TierNameFor(Tier, Item.Type), Tier + 1, Dungeon::NumTiers, *RatingText),
		FLinearColor(0.75f, 0.75f, 0.75f), X, Y, Small, S);
	Y += 22.f * S;
	if (Dungeon::IsJewellery(Item.Type))
	{
		for (const FItemProperty& Property : Item.Properties)
		{
			const FLinearColor Color = Property.Type == EItemProperty::ElementalDamage ? Dungeon::EnchantColor(Property.Element) : FLinearColor(0.8f, 0.68f, 1.f);
			DrawShadowText(Dungeon::PropertyText(Property, Item.Level), Color, X, Y, Small, S);
			Y += 22.f * S;
		}
	}
	else
	{
		DrawShadowText(Dungeon::ItemStatText(Item), FLinearColor::White, X, Y, Small, S);
		Y += 22.f * S;
	}
	if (Item.Enchant != EEnchant::None)
	{
		DrawShadowText(FString::Printf(TEXT("%s: %s"), *Dungeon::EnchantName(Item.Enchant), *Dungeon::EnchantDescription(Item.Enchant, Dungeon::TypeInfo(Item.Type).bWeapon)),
			Dungeon::ItemAccentColor(Item), X, Y, Small, S);
		Y += 22.f * S;
	}
	// One line per magical property (the stat line above already lists them for jewellery,
	// so only show them separately for other items, which may gain properties later).
	if (!Dungeon::IsJewellery(Item.Type))
	{
		for (const FItemProperty& Property : Item.Properties)
		{
			DrawShadowText(Dungeon::PropertyText(Property, Item.Level), FLinearColor(0.75f, 0.6f, 1.f), X, Y, Small, S);
			Y += 22.f * S;
		}
	}
	DrawShadowText(FString::Printf(TEXT("Worth %d gold"), Dungeon::ItemValue(Item)), FLinearColor(1.f, 0.82f, 0.3f), X, Y, Small, S);
	Y += 34.f * S;

	// Compare against what it would replace.
	const FItemData& Current = Player->GetComparisonItem(Item);
	if (&Current != &Item)
	{
		DrawShadowText(TEXT("Would replace:"), FLinearColor(0.65f, 0.65f, 0.65f), X, Y, Small, S);
		Y += 20.f * S;
		if (Current.IsEmpty())
		{
			DrawShadowText(TEXT("nothing (empty slot)"), FLinearColor(0.4f, 1.f, 0.4f), X, Y, Small, S);
		}
		else
		{
			DrawShadowText(Dungeon::ItemName(Current), ItemTextColor(Current), X, Y, Small, S);
			Y += 22.f * S;
			if (Current.Type == Item.Type)
			{
				const float Delta = Dungeon::ItemPrimaryStat(Item) - Dungeon::ItemPrimaryStat(Current);
				const FLinearColor DeltaColor = Delta > 0.f ? FLinearColor(0.4f, 1.f, 0.4f) : Delta < 0.f ? FLinearColor(1.f, 0.4f, 0.4f) : FLinearColor(0.7f, 0.7f, 0.7f);
				DrawShadowText(FString::Printf(TEXT("%+.0f %s"), Delta, *Dungeon::ItemPrimaryStatName(Item.Type)), DeltaColor, X, Y, Font, S * 0.85f);
			}
			else
			{
				DrawShadowText(TEXT("(a different kind of item)"), FLinearColor(0.75f, 0.75f, 0.6f), X, Y, Small, S);
			}
		}
		if (Dungeon::IsShield(Item.Type) && Player->GetStats().Weapon.bTwoHanded)
		{
			DrawShadowText(TEXT("Needs a one-handed weapon"), FLinearColor(1.f, 0.5f, 0.4f), X, Y + 26.f * S, Small, S);
		}
		else if (Dungeon::TypeInfo(Item.Type).bWeapon && Dungeon::WeaponProfile(Item.Type).bTwoHanded && !Player->GetEquippedItem(EGearSlot::OffHand).IsEmpty())
		{
			DrawShadowText(TEXT("Two-handed: your shield goes to the pack"), FLinearColor(1.f, 0.75f, 0.4f), X, Y + 26.f * S, Small, S);
		}
	}
}

void ADungeonHUD::DrawItemCell(const FItemData* Item, const FString& EmptyLabel, float X, float Y, float W, float H, bool bSelected, bool bDimmed, float S, bool bHeld)
{
	UFont* Small = GEngine->GetSmallFont();
	const bool bHasItem = Item && !Item->IsEmpty();

	// Frame: gold when selected, enchantment colour for magical items.
	FLinearColor Frame(0.25f, 0.2f, 0.15f, 1.f);
	if (bHasItem && Item->IsMagical())
	{
		Frame = Dungeon::ItemAccentColor(*Item);
	}
	if (bSelected)
	{
		Frame = FLinearColor(1.f, 0.85f, 0.35f);
	}
	if (bHeld)
	{
		Frame = FLinearColor(0.3f, 0.9f, 1.f); // picked up, waiting to be placed
	}
	const float B = (bSelected || bHeld ? 3.f : 2.f) * S;
	DrawRect(Frame, X - B, Y - B, W + 2.f * B, H + 2.f * B);
	DrawRect(FLinearColor(0.09f, 0.07f, 0.05f, 1.f), X, Y, W, H);

	if (!bHasItem)
	{
		if (!EmptyLabel.IsEmpty())
		{
			float TW = 0.f, TH = 0.f;
			GetTextSize(EmptyLabel, TW, TH, Small, S * 0.85f);
			DrawFittedText(EmptyLabel, FLinearColor(0.35f, 0.32f, 0.28f), X + 4.f * S, Y + (H - TH) * 0.5f, Small, S * 0.85f, W - 8.f * S, true);
		}
		return;
	}

	// Tier stripe on top, the item's picture in the middle, its short name and rating along the bottom,
	// and a gold marker in the top corner for haul (lost if you fall).
	const FLinearColor Tier = Dungeon::TierColor(Dungeon::TierOf(Item->Level));
	DrawRect(Dimmed(Tier, bDimmed), X + 4.f * S, Y + 4.f * S, W - 8.f * S, 5.f * S);
	const float LabelScale = S * 0.75f;
	const FString Rating = FString::Printf(TEXT("%d"), Dungeon::RatingOf(Item->Level));
	float RW = 0.f, RH = 0.f;
	GetTextSize(Rating, RW, RH, Small, LabelScale);
	const float BottomY = Y + H - RH - 2.f * S;
	const float IconTop = Y + 11.f * S;
	const float IconSize = FMath::Max(8.f, FMath::Min(W - 8.f * S, BottomY - IconTop));
	DrawItemIcon(*Item, X + (W - IconSize) * 0.5f, IconTop, IconSize, bDimmed);
	DrawText(Rating, Dimmed(FLinearColor(0.85f, 0.85f, 0.85f), bDimmed), X + W - RW - 4.f * S, BottomY, Small, LabelScale);
	DrawFittedText(Dungeon::ItemShortName(Item->Type), Dimmed(ItemTextColor(*Item), bDimmed), X + 4.f * S, BottomY, Small, LabelScale, W - RW - 12.f * S);
	if (Item->bUnbanked)
	{
		DrawRect(FLinearColor(1.f, 0.75f, 0.2f), X + W - 11.f * S, Y + 11.f * S, 6.f * S, 6.f * S);
	}
}

void ADungeonHUD::DrawInventory(ADungeonCharacter* Player, float S)
{
	UFont* Big = GEngine->GetLargeFont();
	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();

	const float W = 1380.f * S;
	const float H = 800.f * S;
	const float X = (Canvas->ClipX - W) * 0.5f;
	const float Y = (Canvas->ClipY - H) * 0.5f;
	const FTextFitScope Fit(TextFitRight, X + W - 20.f * S);

	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	DrawRect(FLinearColor(0.06f, 0.05f, 0.04f, 0.95f), X, Y, W, H);
	DrawRect(FLinearColor(0.55f, 0.42f, 0.25f, 1.f), X, Y, W, 3.f * S);
	DrawShadowText(TEXT("Inventory"), FLinearColor(1.f, 0.88f, 0.6f), X + 30.f * S, Y + 16.f * S, Big, S);
	DrawShadowText(Player->GetMenuSubtitle(), FLinearColor(0.8f, 0.75f, 0.65f), X + 30.f * S, Y + 62.f * S, Small, S);

	// --- Equipment: a paper doll, like RuneScape's worn-equipment tab ---
	const float EX = X + 40.f * S;
	const float EY = Y + 130.f * S;
	const float CellW = 96.f * S, CellH = 72.f * S, Gap = 14.f * S;
	DrawShadowText(TEXT("Equipment"), Player->GetInvPanel() == 0 ? FLinearColor(1.f, 0.85f, 0.4f) : FLinearColor(0.75f, 0.7f, 0.6f), EX, EY - 34.f * S, Font, S * 0.9f);
	const bool bTwoHanded = Player->GetStats().Weapon.bTwoHanded;
	for (int32 Cell = 0; Cell < Dungeon::EquipGridCols * Dungeon::EquipGridRows; ++Cell)
	{
		const int32 Slot = Dungeon::EquipGridSlot(Cell);
		if (Slot == INDEX_NONE)
		{
			continue;
		}
		const float CX = EX + (Cell % Dungeon::EquipGridCols) * (CellW + Gap);
		const float CY = EY + (Cell / Dungeon::EquipGridCols) * (CellH + Gap);
		const FItemData& Item = Player->GetEquippedItem(static_cast<EGearSlot>(Slot));
		FString EmptyLabel = Dungeon::SlotName(static_cast<EGearSlot>(Slot));
		if (Slot == static_cast<int32>(EGearSlot::OffHand) && bTwoHanded)
		{
			EmptyLabel = TEXT("(2-handed)");
		}
		DrawItemCell(&Item, EmptyLabel, CX, CY, CellW, CellH, Player->GetInvPanel() == 0 && Player->GetInvEquipCell() == Cell, false, S);
	}

	// Totals under the doll.
	const FPlayerStats& St = Player->GetStats();
	float TY = EY + Dungeon::EquipGridRows * (CellH + Gap) + 6.f * S;
	const FString Totals[3] =
	{
		FString::Printf(TEXT("Damage %.0f    Armour %.0f    Block %.0f"), Player->GetDamage(), Player->GetArmor(), Player->GetBlockPower()),
		FString::Printf(TEXT("Health %.0f    Stamina %.0f    Speed %.0f"), Player->GetMaxHealth(), Player->GetMaxStamina(), St.Speed),
		FString::Printf(TEXT("Weapon: %s"), St.Weapon.Handling)
	};
	for (const FString& Line : Totals)
	{
		DrawShadowText(Line, FLinearColor(0.8f, 0.78f, 0.7f), EX, TY, Small, S);
		TY += 20.f * S;
	}
	{
		const FItemData& Spare = Player->GetSecondSetItem(0);
		const FItemData& SpareOff = Player->GetSecondSetItem(1);
		FString SetText = TEXT("Second set (C to switch): ");
		if (Spare.IsEmpty() && SpareOff.IsEmpty())
		{
			SetText += TEXT("empty");
		}
		else
		{
			SetText += Spare.IsEmpty() ? FString(TEXT("bare hands")) : Dungeon::ItemName(Spare);
			if (!SpareOff.IsEmpty())
			{
				SetText += TEXT(" + ") + Dungeon::ItemName(SpareOff);
			}
		}
		DrawShadowText(SetText, Spare.IsEmpty() ? FLinearColor(0.6f, 0.6f, 0.6f) : ItemTextColor(Spare), EX, TY + 4.f * S, Small, S);
		TY += 24.f * S;
	}

	// --- Pack: a Valheim-style grid that grows with your backpack ---
	const float PX = X + 400.f * S;
	const float PY = EY;
	const float PW = 62.f * S, PGap = 6.f * S;
	DrawShadowText(FString::Printf(TEXT("Pack  %d / %d"), Player->GetPackCount(), Player->GetPackCapacity()),
		Player->GetInvPanel() == 1 ? FLinearColor(1.f, 0.85f, 0.4f) : FLinearColor(0.75f, 0.7f, 0.6f), PX, PY - 34.f * S, Font, S * 0.9f);
	DrawItemGrid(Player, Player->GetPack(), Player->GetPackCapacity(), 0, Player->GetInvPackIndex(), Player->GetInvPanel() == 1, PX, PY, 8, S);

	// --- Details for whatever the cursor is on ---
	const float DX = PX + Dungeon::PackGridCols * (PW + PGap) + 14.f * S;
	const float DW = X + W - DX - 20.f * S;
	DrawRect(FLinearColor(0.1f, 0.08f, 0.06f, 0.9f), DX, PY - 10.f * S, DW, 420.f * S);
	if (const FItemData* Item = Player->GetInventorySelection())
	{
		DrawItemDetails(Player, *Item, DX + 16.f * S, PY, DW - 32.f * S, S);
		const FString Action = Player->GetInvPanel() == 0 ? TEXT("E: unequip     C: switch weapon set") : TEXT("E: equip     F: move     X: drop     C: switch weapon set");
		DrawShadowText(Action, FLinearColor(1.f, 0.85f, 0.4f), DX + 16.f * S, PY + 370.f * S, Small, S);
	}
	else
	{
		DrawShadowText(TEXT("Empty"), FLinearColor(0.5f, 0.5f, 0.5f), DX + 16.f * S, PY, Font, S * 0.85f);
	}

	DrawShadowText(Player->GetHeldContainer() != INDEX_NONE
		? TEXT("Holding an item: move the cursor and press F to place it (swaps if the cell is taken).")
		: TEXT("Gold-marked items are haul from this expedition: bring them home or lose them if you fall."),
		Player->GetHeldContainer() != INDEX_NONE ? FLinearColor(0.4f, 0.9f, 1.f) : FLinearColor(0.75f, 0.65f, 0.4f), X + 30.f * S, Y + H - 66.f * S, Small, S);
	DrawShadowText(Player->GetMenuFooter(), FLinearColor(0.7f, 0.7f, 0.7f), X + 30.f * S, Y + H - 40.f * S, Small, S);
}

void ADungeonHUD::DrawItemGrid(ADungeonCharacter* Player, const TArray<FItemData>& Items, int32 Capacity, int32 Container, int32 Cursor, bool bFocused, float X, float Y, int32 VisibleRows, float S, int32 MarkIndex)
{
	UFont* Small = GEngine->GetSmallFont();
	const float PW = 62.f * S, PH = 62.f * S, PGap = 6.f * S;
	const int32 Cols = Dungeon::PackGridCols;
	const int32 Cells = Items.Num();
	const int32 LastRow = FMath::Max(0, (Cells - 1) / Cols);
	const int32 FirstRow = FMath::Clamp(Cursor / Cols - VisibleRows + 1, 0, FMath::Max(0, LastRow - VisibleRows + 1));
	for (int32 i = FirstRow * Cols; i < Cells && i < (FirstRow + VisibleRows) * Cols; ++i)
	{
		const float CX = X + (i % Cols) * (PW + PGap);
		const float CY = Y + (i / Cols - FirstRow) * (PH + PGap);
		const bool bHeld = (Player->GetHeldContainer() == Container && Player->GetHeldIndex() == i) || i == MarkIndex;
		DrawItemCell(&Items[i], FString(), CX, CY, PW, PH, bFocused && Cursor == i, i >= Capacity, S, bHeld);
	}
	if (FirstRow > 0)
	{
		DrawShadowText(TEXT("^ more"), FLinearColor(0.6f, 0.6f, 0.6f), X + Cols * (PW + PGap) - 70.f * S, Y - 26.f * S, Small, S);
	}
	if (FirstRow + VisibleRows <= LastRow)
	{
		DrawShadowText(TEXT("v more"), FLinearColor(0.6f, 0.6f, 0.6f), X + Cols * (PW + PGap) - 70.f * S, Y + VisibleRows * (PH + PGap), Small, S);
	}
}

void ADungeonHUD::DrawBank(ADungeonCharacter* Player, float S)
{
	UFont* Big = GEngine->GetLargeFont();
	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();

	const float W = 1560.f * S;
	const float H = 800.f * S;
	const float X = (Canvas->ClipX - W) * 0.5f;
	const float Y = (Canvas->ClipY - H) * 0.5f;
	const FTextFitScope Fit(TextFitRight, X + W - 20.f * S);
	const float GridW = Dungeon::PackGridCols * 68.f * S;

	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	DrawRect(FLinearColor(0.06f, 0.05f, 0.04f, 0.95f), X, Y, W, H);
	DrawRect(FLinearColor(0.55f, 0.42f, 0.25f, 1.f), X, Y, W, 3.f * S);
	DrawShadowText(Player->GetMenuTitle(), FLinearColor(1.f, 0.88f, 0.6f), X + 30.f * S, Y + 16.f * S, Big, S);
	DrawShadowText(Player->GetMenuSubtitle(), FLinearColor(0.8f, 0.75f, 0.65f), X + 30.f * S, Y + 62.f * S, Small, S);

	const float GY = Y + 140.f * S;
	const float PackX = X + 40.f * S;
	const float BankX = PackX + GridW + 50.f * S;

	DrawShadowText(FString::Printf(TEXT("Pack  %d / %d"), Player->GetPackCount(), Player->GetPackCapacity()),
		Player->GetBankPanel() == 0 ? FLinearColor(1.f, 0.85f, 0.4f) : FLinearColor(0.75f, 0.7f, 0.6f), PackX, GY - 38.f * S, Font, S * 0.9f);
	DrawItemGrid(Player, Player->GetPack(), Player->GetPackCapacity(), 0, Player->GetBankCursor(0), Player->GetBankPanel() == 0, PackX, GY, 8, S);

	DrawShadowText(FString::Printf(TEXT("Strongbox  %d / %d"), Player->GetBankCount(), Dungeon::BankCapacity),
		Player->GetBankPanel() == 1 ? FLinearColor(1.f, 0.85f, 0.4f) : FLinearColor(0.75f, 0.7f, 0.6f), BankX, GY - 38.f * S, Font, S * 0.9f);
	DrawItemGrid(Player, Player->GetBank(), Dungeon::BankCapacity, 1, Player->GetBankCursor(1), Player->GetBankPanel() == 1, BankX, GY, 8, S);

	const float DX = BankX + GridW + 30.f * S;
	const float DW = X + W - DX - 20.f * S;
	DrawRect(FLinearColor(0.1f, 0.08f, 0.06f, 0.9f), DX, GY - 10.f * S, DW, 440.f * S);
	if (const FItemData* Item = Player->GetBankSelection())
	{
		DrawItemDetails(Player, *Item, DX + 16.f * S, GY, DW - 32.f * S, S);
		DrawShadowText(Player->GetBankPanel() == 0 ? TEXT("E: deposit     F: move") : TEXT("E: withdraw     F: move"),
			FLinearColor(1.f, 0.85f, 0.4f), DX + 16.f * S, GY + 390.f * S, Small, S);
	}
	else
	{
		DrawShadowText(TEXT("Empty"), FLinearColor(0.5f, 0.5f, 0.5f), DX + 16.f * S, GY, Font, S * 0.85f);
	}
	if (Player->GetHeldContainer() != INDEX_NONE)
	{
		DrawShadowText(TEXT("Holding an item: move the cursor and press F to place it (swaps if the cell is taken)."),
			FLinearColor(0.4f, 0.9f, 1.f), X + 30.f * S, Y + H - 66.f * S, Small, S);
	}
	DrawShadowText(Player->GetMenuFooter(), FLinearColor(0.7f, 0.7f, 0.7f), X + 30.f * S, Y + H - 40.f * S, Small, S);
}

void ADungeonHUD::DrawPanelFrame(ADungeonCharacter* Player, float X, float Y, float W, float H, float S)
{
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	DrawRect(FLinearColor(0.06f, 0.05f, 0.04f, 0.95f), X, Y, W, H);
	DrawRect(FLinearColor(0.55f, 0.42f, 0.25f, 1.f), X, Y, W, 3.f * S);
	DrawShadowText(Player->GetMenuTitle(), FLinearColor(1.f, 0.88f, 0.6f), X + 30.f * S, Y + 16.f * S, GEngine->GetLargeFont(), S);
	DrawShadowText(Player->GetMenuSubtitle(), FLinearColor(0.8f, 0.75f, 0.65f), X + 30.f * S, Y + 62.f * S, GEngine->GetSmallFont(), S);
	DrawShadowText(Player->GetMenuFooter(), FLinearColor(0.7f, 0.7f, 0.7f), X + 30.f * S, Y + H - 40.f * S, GEngine->GetSmallFont(), S);
}

void ADungeonHUD::DrawShop(ADungeonCharacter* Player, float S)
{
	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();
	const float W = 1420.f * S;
	const float H = 800.f * S;
	const float X = (Canvas->ClipX - W) * 0.5f;
	const float Y = (Canvas->ClipY - H) * 0.5f;
	const FTextFitScope Fit(TextFitRight, X + W - 20.f * S);
	DrawPanelFrame(Player, X, Y, W, H, S);
	const bool bTrader = Player->GetMenu() == EDelveMenu::Trader;

	// --- Wares ---
	const float WX = X + 40.f * S;
	const float WY = Y + 140.f * S;
	const float WW = 360.f * S;
	DrawShadowText(TEXT("For sale"), Player->GetInvPanel() == 0 ? FLinearColor(1.f, 0.85f, 0.4f) : FLinearColor(0.75f, 0.7f, 0.6f), WX, WY - 38.f * S, Font, S * 0.9f);
	TArray<FShopWare> Wares;
	Player->GetShopWares(Wares);
	for (int32 i = 0; i < Wares.Num(); ++i)
	{
		const float RY = WY + i * 64.f * S;
		const bool bSelected = Player->GetInvPanel() == 0 && Player->GetMenuCell() == i;
		DrawRect(bSelected ? FLinearColor(0.3f, 0.22f, 0.1f, 0.95f) : FLinearColor(0.12f, 0.1f, 0.08f, 0.9f), WX, RY, WW, 54.f * S);
		if (bSelected)
		{
			DrawRect(FLinearColor(1.f, 0.85f, 0.4f), WX, RY, 4.f * S, 54.f * S);
		}
		const FTextFitScope RowFit(TextFitRight, WX + WW - 10.f * S);
		DrawShadowText(Wares[i].Label, Wares[i].Color, WX + 16.f * S, RY + 6.f * S, Font, S * 0.8f);
		DrawShadowText(Wares[i].Right, Wares[i].bAvailable ? FLinearColor(1.f, 0.85f, 0.4f) : FLinearColor(0.5f, 0.5f, 0.5f), WX + 16.f * S, RY + 32.f * S, Small, S);
	}
	DrawShadowText(FString::Printf(TEXT("Draughts %d     Gold %d"), Player->GetDraughts(), Player->GetSpendableGold()),
		FLinearColor(0.8f, 0.78f, 0.7f), WX, WY + Wares.Num() * 64.f * S + 12.f * S, Small, S);

	// --- Your pack, to sell from ---
	const float PX = WX + WW + 40.f * S;
	const float PW = 62.f * S, PGap = 6.f * S;
	DrawShadowText(FString::Printf(TEXT("Your pack  %d / %d"), Player->GetPackCount(), Player->GetPackCapacity()),
		Player->GetInvPanel() == 1 ? FLinearColor(1.f, 0.85f, 0.4f) : FLinearColor(0.75f, 0.7f, 0.6f), PX, WY - 38.f * S, Font, S * 0.9f);
	DrawItemGrid(Player, Player->GetPack(), Player->GetPackCapacity(), 0, Player->GetInvPackIndex(), Player->GetInvPanel() == 1, PX, WY, 8, S);

	// --- Details ---
	const float DX = PX + Dungeon::PackGridCols * (PW + PGap) + 14.f * S;
	const float DW = X + W - DX - 20.f * S;
	DrawRect(FLinearColor(0.1f, 0.08f, 0.06f, 0.9f), DX, WY - 10.f * S, DW, 470.f * S);
	if (Player->GetInvPanel() == 0)
	{
		if (Wares.IsValidIndex(Player->GetMenuCell()))
		{
			const FShopWare& Ware = Wares[Player->GetMenuCell()];
			DrawShadowText(Ware.Label, Ware.Color, DX + 16.f * S, WY, Font, S * 0.9f);
			// Wrap the note by hand at about 48 characters a line.
			TArray<FString> Words;
			Ware.Note.ParseIntoArray(Words, TEXT(" "));
			FString Line;
			float LY = WY + 40.f * S;
			for (const FString& Word : Words)
			{
				if (Line.Len() + Word.Len() > 48)
				{
					DrawShadowText(Line, FLinearColor(0.8f, 0.78f, 0.7f), DX + 16.f * S, LY, Small, S);
					LY += 20.f * S;
					Line.Reset();
				}
				Line += (Line.IsEmpty() ? TEXT("") : TEXT(" ")) + Word;
			}
			if (!Line.IsEmpty())
			{
				DrawShadowText(Line, FLinearColor(0.8f, 0.78f, 0.7f), DX + 16.f * S, LY, Small, S);
			}
			DrawShadowText(Ware.bAvailable ? FString::Printf(TEXT("E: %s"), Ware.Action == EMenuAction::BuyDraught ? TEXT("buy") : TEXT("sell")) : FString(TEXT("Not available")),
				Ware.bAvailable ? FLinearColor(1.f, 0.85f, 0.4f) : FLinearColor(0.55f, 0.55f, 0.55f), DX + 16.f * S, WY + 420.f * S, Small, S);
		}
	}
	else if (const FItemData* Item = Player->GetShopSelection())
	{
		DrawItemDetails(Player, *Item, DX + 16.f * S, WY, DW - 32.f * S, S);
		const int32 Price = Player->GetShopSellPrice(*Item);
		DrawShadowText(FString::Printf(TEXT("Sells for %d gold%s"), Price, bTrader ? TEXT("  (half its worth; joins your haul)") : TEXT("")),
			FLinearColor(1.f, 0.85f, 0.4f), DX + 16.f * S, WY + 390.f * S, Small, S);
		DrawShadowText(TEXT("E: sell"), FLinearColor(1.f, 0.85f, 0.4f), DX + 16.f * S, WY + 420.f * S, Small, S);
	}
	else
	{
		DrawShadowText(TEXT("Empty"), FLinearColor(0.5f, 0.5f, 0.5f), DX + 16.f * S, WY, Font, S * 0.85f);
	}
}

float ADungeonHUD::DrawGearPanels(ADungeonCharacter* Player, float X, float Y, float W, float H, float S, int32 MarkPanel, int32 MarkCell, float& OutDX, float& OutDW)
{
	UFont* Font = GEngine->GetMediumFont();
	DrawPanelFrame(Player, X, Y, W, H, S);

	// --- Worn gear, as in the inventory ---
	const float EX = X + 40.f * S;
	const float EY = Y + 140.f * S;
	const float CellW = 96.f * S, CellH = 72.f * S, Gap = 14.f * S;
	const int32 Panel = Player->GetInvPanel();
	DrawShadowText(TEXT("Worn"), Panel == 0 ? FLinearColor(1.f, 0.85f, 0.4f) : FLinearColor(0.75f, 0.7f, 0.6f), EX, EY - 38.f * S, Font, S * 0.9f);
	const bool bTwoHanded = Player->GetStats().Weapon.bTwoHanded;
	for (int32 Cell = 0; Cell < Dungeon::EquipGridCols * Dungeon::EquipGridRows; ++Cell)
	{
		const int32 Slot = Dungeon::EquipGridSlot(Cell);
		if (Slot == INDEX_NONE)
		{
			continue;
		}
		const float CX = EX + (Cell % Dungeon::EquipGridCols) * (CellW + Gap);
		const float CY = EY + (Cell / Dungeon::EquipGridCols) * (CellH + Gap);
		const FItemData& Item = Player->GetEquippedItem(static_cast<EGearSlot>(Slot));
		const FString EmptyLabel = Slot == static_cast<int32>(EGearSlot::OffHand) && bTwoHanded ? FString(TEXT("(2-handed)")) : Dungeon::SlotName(static_cast<EGearSlot>(Slot));
		DrawItemCell(&Item, EmptyLabel, CX, CY, CellW, CellH, Panel == 0 && Player->GetInvEquipCell() == Cell, false, S, MarkPanel == 0 && MarkCell == Slot);
	}

	// --- The second weapon set, under the doll ---
	const float SY = EY + Dungeon::EquipGridRows * (CellH + Gap) + 34.f * S;
	DrawShadowText(TEXT("Second set"), Panel == 2 ? FLinearColor(1.f, 0.85f, 0.4f) : FLinearColor(0.75f, 0.7f, 0.6f), EX, SY - 30.f * S, Font, S * 0.8f);
	for (int32 i = 0; i < 2; ++i)
	{
		const FItemData& Item = Player->GetSecondSetItem(i);
		DrawItemCell(&Item, i == 0 ? FString(TEXT("Main hand")) : FString(TEXT("Off hand")), EX + i * (CellW + Gap), SY, CellW, CellH, Panel == 2 && Player->GetMenuCell() == i, false, S,
			MarkPanel == 2 && MarkCell == i);
	}

	// --- Pack ---
	const float PX = X + 400.f * S;
	const float PW = 62.f * S, PGap = 6.f * S;
	DrawShadowText(TEXT("Pack"), Panel == 1 ? FLinearColor(1.f, 0.85f, 0.4f) : FLinearColor(0.75f, 0.7f, 0.6f), PX, EY - 38.f * S, Font, S * 0.9f);
	DrawItemGrid(Player, Player->GetPack(), Player->GetPackCapacity(), 0, Player->GetInvPackIndex(), Panel == 1, PX, EY, 8, S, MarkPanel == 1 ? MarkCell : INDEX_NONE);

	OutDX = PX + Dungeon::PackGridCols * (PW + PGap) + 14.f * S;
	OutDW = X + W - OutDX - 20.f * S;
	DrawRect(FLinearColor(0.1f, 0.08f, 0.06f, 0.9f), OutDX, EY - 10.f * S, OutDW, 600.f * S);
	return EY;
}

void ADungeonHUD::DrawForge(ADungeonCharacter* Player, float S)
{
	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();
	const float W = 1420.f * S;
	const float H = 860.f * S;
	const float X = (Canvas->ClipX - W) * 0.5f;
	const float Y = (Canvas->ClipY - H) * 0.5f;
	const FTextFitScope Fit(TextFitRight, X + W - 20.f * S);
	float DX = 0.f, DW = 0.f;
	const float EY = DrawGearPanels(Player, X, Y, W, H, S, INDEX_NONE, INDEX_NONE, DX, DW);

	// --- The item, and what tempering would make of it ---
	const FItemData* Item = Player->GetForgeSelection();
	if (!Item)
	{
		DrawShadowText(TEXT("Pick something to temper"), FLinearColor(0.55f, 0.55f, 0.55f), DX + 16.f * S, EY, Font, S * 0.85f);
		return;
	}
	DrawItemDetails(Player, *Item, DX + 16.f * S, EY, DW - 32.f * S, S);

	const float BY = EY + 380.f * S;
	DrawRect(FLinearColor(0.55f, 0.42f, 0.25f, 0.6f), DX + 16.f * S, BY - 8.f * S, DW - 32.f * S, 2.f * S);
	const int32 Cost = Player->GetTemperCost(*Item);
	if (Cost == INDEX_NONE)
	{
		DrawShadowText(TEXT("Hadda can't take this further yet."), FLinearColor(0.9f, 0.6f, 0.45f), DX + 16.f * S, BY, Font, S * 0.75f);
		DrawShadowText(TEXT("Go deeper: she can only work metal you've seen down there."), FLinearColor(0.7f, 0.7f, 0.7f), DX + 16.f * S, BY + 34.f * S, Small, S);
		return;
	}
	FItemData After = *Item;
	After.Level += 1;
	DrawShadowText(TEXT("After tempering"), FLinearColor(0.75f, 0.7f, 0.6f), DX + 16.f * S, BY, Small, S);
	DrawShadowText(Dungeon::ItemName(After), ItemTextColor(After), DX + 16.f * S, BY + 22.f * S, Font, S * 0.8f);
	DrawShadowText(TEXT("Now:    ") + Dungeon::ItemStatText(*Item), FLinearColor(0.7f, 0.7f, 0.7f), DX + 16.f * S, BY + 56.f * S, Small, S);
	DrawShadowText(TEXT("After:  ") + Dungeon::ItemStatText(After), FLinearColor(0.55f, 1.f, 0.55f), DX + 16.f * S, BY + 78.f * S, Small, S);
	if (Dungeon::TierOf(After.Level) != Dungeon::TierOf(Item->Level))
	{
		DrawShadowText(FString::Printf(TEXT("Becomes %s: a new tier"), *Dungeon::TierNameFor(Dungeon::TierOf(After.Level), After.Type)), FLinearColor(1.f, 0.85f, 0.4f), DX + 16.f * S, BY + 100.f * S, Small, S);
	}
	const bool bAfford = Player->GetGold() >= Cost;
	DrawShadowText(bAfford ? FString::Printf(TEXT("E: temper for %d gold"), Cost) : FString::Printf(TEXT("Costs %d gold (you have %d)"), Cost, Player->GetGold()),
		bAfford ? FLinearColor(1.f, 0.85f, 0.4f) : FLinearColor(1.f, 0.5f, 0.4f), DX + 16.f * S, BY + 140.f * S, Small, S);
}

void ADungeonHUD::DrawEnchanter(ADungeonCharacter* Player, float S)
{
	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();
	const float W = 1420.f * S;
	const float H = 860.f * S;
	const float X = (Canvas->ClipX - W) * 0.5f;
	const float Y = (Canvas->ClipY - H) * 0.5f;
	const FTextFitScope Fit(TextFitRight, X + W - 20.f * S);
	const int32 Mode = Player->GetBenchMode();
	float DX = 0.f, DW = 0.f;
	const float EY = DrawGearPanels(Player, X, Y, W, H, S, Mode == 1 ? Player->GetBenchDonorPanel() : INDEX_NONE, Player->GetBenchDonorCell(), DX, DW);
	const FLinearColor Gold(1.f, 0.85f, 0.4f), Grey(0.7f, 0.7f, 0.7f), Violet(0.78f, 0.62f, 1.f), Warn(1.f, 0.5f, 0.4f);
	const float TX = DX + 16.f * S;

	// Which service: the two tabs along the top of the side panel.
	DrawShadowText(TEXT("Reroll a property"), Mode == 0 ? Violet : FLinearColor(0.45f, 0.42f, 0.4f), TX, EY - 36.f * S, Small, S);
	DrawShadowText(TEXT("Move an enchantment"), Mode == 1 ? Violet : FLinearColor(0.45f, 0.42f, 0.4f), TX + DW * 0.5f, EY - 36.f * S, Small, S);

	const FItemData* Item = Player->GetBenchSelection();
	const float BY = EY + 380.f * S;
	if (Item)
	{
		DrawItemDetails(Player, *Item, TX, EY, DW - 32.f * S, S);
	}
	DrawRect(FLinearColor(0.45f, 0.32f, 0.6f, 0.6f), TX, BY - 8.f * S, DW - 32.f * S, 2.f * S);

	if (Mode == 0)
	{
		if (!Item || !Dungeon::IsJewellery(Item->Type) || Item->Properties.Num() == 0)
		{
			DrawShadowText(TEXT("Pick a ring, necklace or bracelet"), FLinearColor(0.55f, 0.55f, 0.55f), TX, BY, Font, S * 0.75f);
			DrawShadowText(TEXT("One of its lines is rolled afresh. The others stay as they are."), Grey, TX, BY + 34.f * S, Small, S);
			return;
		}
		const int32 Line = FMath::Clamp(Player->GetBenchLine(), 0, Item->Properties.Num() - 1);
		DrawShadowText(TEXT("Reroll which line?"), FLinearColor(0.75f, 0.7f, 0.6f), TX, BY, Small, S);
		for (int32 l = 0; l < Item->Properties.Num(); ++l)
		{
			const float LY = BY + (24.f + l * 24.f) * S;
			if (l == Line)
			{
				DrawRect(FLinearColor(0.35f, 0.22f, 0.5f, 0.7f), TX - 4.f * S, LY - 2.f * S, DW - 24.f * S, 24.f * S);
			}
			DrawShadowText(FString::Printf(TEXT("%s %s"), l == Line ? TEXT(">") : TEXT(" "), *Dungeon::PropertyText(Item->Properties[l], Item->Level)),
				l == Line ? FLinearColor::White : Grey, TX, LY, Small, S);
		}
		const int32 Cost = DelveEnchanter::RerollCost(*Item);
		const float CY = BY + (34.f + Item->Properties.Num() * 24.f) * S;
		if (Item->Rerolls > 0)
		{
			DrawShadowText(FString::Printf(TEXT("Rerolled %d time%s: each costs more than the last"), Item->Rerolls, Item->Rerolls == 1 ? TEXT("") : TEXT("s")), Grey, TX, CY, Small, S);
		}
		const bool bAfford = Player->GetGold() >= Cost;
		DrawShadowText(bAfford ? FString::Printf(TEXT("E: reroll for %d gold"), Cost) : FString::Printf(TEXT("Costs %d gold (you have %d)"), Cost, Player->GetGold()),
			bAfford ? Gold : Warn, TX, CY + 26.f * S, Small, S);
		return;
	}

	// Moving an enchantment: first the item it comes from, then the item it goes to.
	const FItemData* Donor = Player->GetBenchDonor();
	if (!Donor)
	{
		if (Item && Item->Enchant != EEnchant::None)
		{
			DrawShadowText(FString::Printf(TEXT("E: take its %s enchantment"), *Dungeon::EnchantName(Item->Enchant)), Gold, TX, BY, Small, S);
			DrawShadowText(TEXT("Then pick the item to bind it to. This one will crumble to dust."), Grey, TX, BY + 24.f * S, Small, S);
		}
		else
		{
			DrawShadowText(TEXT("Pick an enchanted item"), FLinearColor(0.55f, 0.55f, 0.55f), TX, BY, Font, S * 0.75f);
			DrawShadowText(TEXT("Its enchantment can be bound to an item that has none."), Grey, TX, BY + 34.f * S, Small, S);
		}
		return;
	}
	DrawShadowText(FString::Printf(TEXT("Moving %s, from the %s"), *Dungeon::EnchantName(Donor->Enchant), *Dungeon::ItemName(*Donor)), Violet, TX, BY, Small, S);
	const DelveEnchanter::EMoveCheck Check = Player->CheckBenchMove(Player->GetInvPanel(), Player->ForgeCursorCell());
	if (Check != DelveEnchanter::EMoveCheck::Ok || !Item)
	{
		DrawShadowText(DelveEnchanter::MoveCheckText(Check), FLinearColor(0.9f, 0.7f, 0.5f), TX, BY + 26.f * S, Small, S);
		return;
	}
	FItemData After = *Item;
	After.Enchant = Donor->Enchant;
	DrawShadowText(TEXT("It would become"), FLinearColor(0.75f, 0.7f, 0.6f), TX, BY + 26.f * S, Small, S);
	DrawShadowText(Dungeon::ItemName(After), ItemTextColor(After), TX, BY + 48.f * S, Font, S * 0.8f);
	DrawShadowText(Dungeon::EnchantDescription(After.Enchant, Dungeon::TypeInfo(After.Type).bWeapon), Grey, TX, BY + 82.f * S, Small, S);
	DrawShadowText(FString::Printf(TEXT("The %s crumbles to dust."), *Dungeon::ItemName(*Donor)), Warn, TX, BY + 106.f * S, Small, S);
	const int32 Cost = DelveEnchanter::MoveCost(*Donor, *Item);
	const bool bAfford = Player->GetGold() >= Cost;
	DrawShadowText(bAfford ? FString::Printf(TEXT("E: bind it for %d gold"), Cost) : FString::Printf(TEXT("Costs %d gold (you have %d)"), Cost, Player->GetGold()),
		bAfford ? Gold : Warn, TX, BY + 140.f * S, Small, S);
}

void ADungeonHUD::DrawMenu(ADungeonCharacter* Player, float S)
{
	if (Player->GetMenu() == EDelveMenu::Inventory)
	{
		DrawInventory(Player, S);
		return;
	}
	if (Player->GetMenu() == EDelveMenu::Bank)
	{
		DrawBank(Player, S);
		return;
	}
	if (Player->GetMenu() == EDelveMenu::Merchant || Player->GetMenu() == EDelveMenu::Trader)
	{
		DrawShop(Player, S);
		return;
	}
	if (Player->GetMenu() == EDelveMenu::Blacksmith)
	{
		DrawForge(Player, S);
		return;
	}
	if (Player->GetMenu() == EDelveMenu::Enchanter)
	{
		DrawEnchanter(Player, S);
		return;
	}

	UFont* Big = GEngine->GetLargeFont();
	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();

	TArray<FMenuEntry> Entries;
	Player->BuildMenuEntries(Entries);
	const int32 Selected = FMath::Clamp(Player->GetMenuIndex(), 0, FMath::Max(0, Entries.Num() - 1));

	const float W = 1150.f * S;
	const float H = 720.f * S;
	const float X = (Canvas->ClipX - W) * 0.5f;
	const float Y = (Canvas->ClipY - H) * 0.5f;
	const float ListW = 700.f * S;
	const FTextFitScope Fit(TextFitRight, X + W - 20.f * S);

	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	DrawRect(FLinearColor(0.06f, 0.05f, 0.04f, 0.94f), X, Y, W, H);
	DrawRect(FLinearColor(0.55f, 0.42f, 0.25f, 1.f), X, Y, W, 3.f * S);

	DrawShadowText(Player->GetMenuTitle(), FLinearColor(1.f, 0.88f, 0.6f), X + 30.f * S, Y + 20.f * S, Big, S * 1.1f);
	DrawShadowText(Player->GetMenuSubtitle(), FLinearColor(0.8f, 0.75f, 0.65f), X + 30.f * S, Y + 70.f * S, Small, S);

	// Scrolling list.
	const float RowH = 30.f * S;
	const float ListTop = Y + 110.f * S;
	const int32 VisibleRows = 17;
	const int32 First = FMath::Clamp(Selected - VisibleRows / 2, 0, FMath::Max(0, Entries.Num() - VisibleRows));
	for (int32 Row = 0; Row < VisibleRows && First + Row < Entries.Num(); ++Row)
	{
		const int32 Index = First + Row;
		const FMenuEntry& Entry = Entries[Index];
		const float RY = ListTop + Row * RowH;
		if (Index == Selected && Entry.bSelectable)
		{
			DrawRect(FLinearColor(0.35f, 0.27f, 0.15f, 0.8f), X + 20.f * S, RY - 2.f * S, ListW, RowH);
		}
		const float Indent = Entry.bSelectable ? 40.f * S : 30.f * S;
		float RightW = 0.f, RightH = 0.f;
		if (!Entry.Right.IsEmpty())
		{
			GetTextSize(Entry.Right, RightW, RightH, Small, S);
			RightW = FMath::Min(RightW, ListW * 0.5f);   // the right column gets at most half the row
		}
		{
			// The label stops short of the right-hand column (shrinking if it must).
			const FTextFitScope LabelFit(TextFitRight, Entry.Right.IsEmpty() ? X + W - 20.f * S : X + 20.f * S + ListW - RightW - 24.f * S);
			DrawShadowText(Entry.Label, Entry.Color, X + Indent, RY, Font, S * 0.8f);
		}
		if (!Entry.Right.IsEmpty())
		{
			const FTextFitScope RightFit(TextFitRight, X + 20.f * S + ListW - 12.f * S);
			DrawShadowText(Entry.Right, FLinearColor(0.85f, 0.8f, 0.6f), X + 20.f * S + ListW - RightW - 12.f * S, RY + 4.f * S, Small, S);
		}
	}
	if (First > 0)
	{
		DrawShadowText(TEXT("..."), FLinearColor(0.6f, 0.6f, 0.6f), X + 40.f * S, ListTop - 22.f * S, Small, S);
	}
	if (First + VisibleRows < Entries.Num())
	{
		DrawShadowText(TEXT("..."), FLinearColor(0.6f, 0.6f, 0.6f), X + 40.f * S, ListTop + VisibleRows * RowH, Small, S);
	}

	// Details for the highlighted item.
	if (Entries.IsValidIndex(Selected))
	{
		if (const FItemData* Item = Player->GetPreviewItem(Entries[Selected]))
		{
			DrawRect(FLinearColor(0.1f, 0.08f, 0.06f, 0.9f), X + ListW + 40.f * S, ListTop - 10.f * S, W - ListW - 60.f * S, 330.f * S);
			DrawItemDetails(Player, *Item, X + ListW + 60.f * S, ListTop, W - ListW - 100.f * S, S);
		}
	}

	DrawShadowText(Player->GetMenuFooter(), FLinearColor(0.7f, 0.7f, 0.7f), X + 30.f * S, Y + H - 40.f * S, Small, S);
}

// ---------------------------------------------------------------------------------------------
// Debug overlay (DelveStats)

void ADungeonHUD::DrawDebugStats(ADungeonGameMode* GM, float S)
{
	UWorld* World = GetWorld();
	const float Dt = FMath::Max(World->GetDeltaSeconds() / FMath::Max(UGameplayStatics::GetGlobalTimeDilation(this), 0.01f), 0.0001f);
	SmoothedFrameTime = SmoothedFrameTime <= 0.f ? Dt : FMath::Lerp(SmoothedFrameTime, Dt, 0.05f);
	WorstFrameTime = FMath::Max(WorstFrameTime * 0.995f, Dt);

	// The heavier counts are refreshed twice a second.
	const float Now = World->GetRealTimeSeconds();
	if (Now >= NextStatsSample)
	{
		NextStatsSample = Now + 0.5f;
		StatActors = 0;
		StatEnemies = 0;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			++StatActors;
			if (const ADungeonEnemy* Enemy = Cast<ADungeonEnemy>(*It))
			{
				StatEnemies += Enemy->IsDying() ? 0 : 1;
			}
		}
		StatModelTris = 0;
		StatModelMeshes = 0;
		for (TObjectIterator<UProceduralMeshComponent> It; It; ++It)
		{
			if (It->GetWorld() != World || !It->IsVisible())
			{
				continue;
			}
			++StatModelMeshes;
			for (int32 Section = 0; Section < It->GetNumSections(); ++Section)
			{
				if (const FProcMeshSection* Data = It->GetProcMeshSection(Section))
				{
					StatModelTris += Data->ProcIndexBuffer.Num() / 6;   // stored with both windings
				}
			}
		}
	}

	const ADungeonGenerator* Generator = GM->GetGenerator();
	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("%.0f fps   %.1f ms   (worst %.1f ms)"), 1.f / SmoothedFrameTime, SmoothedFrameTime * 1000.f, WorstFrameTime * 1000.f));
	Lines.Add(FString::Printf(TEXT("Actors %d   enemies %d   effects %d / %d"), StatActors, StatEnemies, ADungeonFX::GetLiveCount(), ADungeonFX::MaxLive));
	Lines.Add(FString::Printf(TEXT("Model meshes %d   triangles %dk"), StatModelMeshes, StatModelTris / 1000));
	if (Generator && !GM->IsInTown())
	{
		Lines.Add(FString::Printf(TEXT("Rooms drawn %d / %d   floor %d   deepest %d"), Generator->GetVisibleRoomCount(), Generator->GetNodes().Num(), GM->GetFloor(), GM->GetDeepestFloor()));
	}
	UFont* Font = GEngine->GetSmallFont();
	const float X = 20.f * S;
	float Y = Canvas->ClipY * 0.42f;
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), X - 8.f * S, Y - 6.f * S, 430.f * S, (Lines.Num() * 22.f + 12.f) * S);
	for (const FString& Line : Lines)
	{
		DrawShadowText(Line, FLinearColor(0.6f, 1.f, 0.7f), X, Y, Font, S);
		Y += 22.f * S;
	}
}
