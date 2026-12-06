// The player character: the debug console commands.
#include "DungeonCharacter.h"
#include "DungeonCharacterShared.h"
#include "DelveTrade.h"
#include "DelveRemains.h"
#include "Kismet/GameplayStatics.h"
#include "DungeonRoom.h"
#include "DungeonDoor.h"
#include "DungeonEnemy.h"
#include "DungeonGameMode.h"
#include "DungeonGenerator.h"
#include "DungeonInteractable.h"
#include "DungeonBreakable.h"
#include "DungeonFX.h"
#include "DelveAudio.h"
#include "Kismet/KismetSystemLibrary.h"
#include "DungeonPickup.h"
#include "EnemyCatalog.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/SceneComponent.h"

namespace
{
	/** "Two-Handed Sword", "twohandedsword" and "TwoHanded_Sword" all match. */
	FString Squash(const FString& In)
	{
		FString Out;
		for (const TCHAR C : In)
		{
			if (FChar::IsAlnum(C))
			{
				Out.AppendChar(FChar::ToLower(C));
			}
		}
		return Out;
	}
}

// ---------------------------------------------------------------------------------------------
// Debug console


void ADungeonCharacter::DebugSay(const FString& Text)
{
	AddMessage(Text, FLinearColor(0.55f, 0.85f, 1.f));
	UE_LOG(LogTemp, Display, TEXT("[Delve] %s"), *Text);
}

void ADungeonCharacter::DelveHelp()
{
	static const TCHAR* const Lines[] =
	{
		TEXT("DelveFloor <n>             jump to floor n"),
		TEXT("DelveDeepest <n>           set your deepest floor"),
		TEXT("DelveTown                  return to town (haul banked)"),
		TEXT("DelveGod / DelveStamina    no damage / endless stamina (toggles)"),
		TEXT("DelveHeal                  full health and stamina"),
		TEXT("DelveGold <n> / DelveDraughts <n>"),
		TEXT("DelveGive <item> <level>   e.g. DelveGive Longsword 40"),
		TEXT("DelveGear <level>          equip a full set at that level"),
		TEXT("DelveBoss <id>             spawn boss 0-249 (-1 = random)"),
		TEXT("DelveSpawn <name> <n> [elite]   e.g. DelveSpawn Skeleton 3"),
		TEXT("DelveKill                  kill everything on the floor"),
		TEXT("DelveEcho                  drop an echo item"),
		TEXT("DelveFallen                the next floor holds a fallen delver"),
		TEXT("DelveReveal                show the whole map (toggle)"),
		TEXT("DelveStats                 performance overlay (toggle)"),
		TEXT("DelveSpeed <x>             game speed, 0.1 - 4"),
		TEXT("DelveShowNav               draw the room as monsters see it (toggle)"),
		TEXT("DelveShowRooms             draw every room outline and doorway (toggle)"),
		TEXT("DelveSelfTest              check this floor and log any problems"),
	};
	for (const TCHAR* Line : Lines)
	{
		UE_LOG(LogTemp, Display, TEXT("%s"), Line);
	}
	DebugSay(TEXT("Delve debug commands are listed in the log (and the README)."));
}

void ADungeonCharacter::DelveShowNav()
{
	ADungeonGenerator::bShowNav = !ADungeonGenerator::bShowNav;
	DebugSay(ADungeonGenerator::bShowNav
		? TEXT("Nav view on: green walkable, red props, yellow doorways, cyan routes, orange pack slots")
		: TEXT("Nav view off"));
}

void ADungeonCharacter::DelveShowRooms()
{
	ADungeonGenerator::bShowRooms = !ADungeonGenerator::bShowRooms;
	DebugSay(ADungeonGenerator::bShowRooms ? TEXT("Room outlines on") : TEXT("Room outlines off"));
}

void ADungeonCharacter::DelveSelfTest()
{
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	ADungeonGenerator* Gen = GM ? GM->GetGenerator() : nullptr;
	if (!Gen)
	{
		DebugSay(TEXT("No dungeon to test"));
		return;
	}
	TArray<FString> Lines;
	const int32 Problems = Gen->SelfTest(Lines);
	UE_LOG(LogTemp, Display, TEXT("Delve self-test, floor %d: %d rooms, %d problem(s)"), Gen->GetFloor(), Gen->GetNodes().Num(), Problems);
	for (const FString& Line : Lines)
	{
		UE_LOG(LogTemp, Warning, TEXT("  %s"), *Line);
	}
	DebugSay(Problems == 0 ? FString::Printf(TEXT("Self-test passed: %d rooms, no problems"), Gen->GetNodes().Num())
		: FString::Printf(TEXT("Self-test: %d problem(s), see the log (first: %s)"), Problems, *Lines[0]));
}

void ADungeonCharacter::DelveFloor(int32 Floor)
{
	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		GM->DebugJumpToFloor(FMath::Max(1, Floor));
		DebugSay(FString::Printf(TEXT("Floor %d."), FMath::Max(1, Floor)));
	}
}

void ADungeonCharacter::DelveDeepest(int32 Floor)
{
	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		GM->DebugSetDeepest(FMath::Max(1, Floor));
		DebugSay(FString::Printf(TEXT("Deepest floor set to %d."), FMath::Max(1, Floor)));
	}
}

void ADungeonCharacter::DelveTown()
{
	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		GM->RequestReturnToTown();
	}
}

void ADungeonCharacter::DelveGod()
{
	bDebugGod = !bDebugGod;
	DebugSay(bDebugGod ? TEXT("God mode on.") : TEXT("God mode off."));
}

void ADungeonCharacter::DelveStamina()
{
	bDebugStamina = !bDebugStamina;
	DebugSay(bDebugStamina ? TEXT("Endless stamina on.") : TEXT("Endless stamina off."));
}

void ADungeonCharacter::DelveHeal()
{
	Health = GetMaxHealth();
	Stamina = GetMaxStamina();
	DebugSay(TEXT("Healed."));
}

void ADungeonCharacter::DelveGold(int32 Amount)
{
	Gold = FMath::Max(0, Gold + Amount);
	DebugSay(FString::Printf(TEXT("Gold: %d"), Gold));
}

void ADungeonCharacter::DelveDraughts(int32 Count)
{
	Draughts = FMath::Clamp(Count, 0, 99);
	DebugSay(FString::Printf(TEXT("Draughts: %d"), Draughts));
}

void ADungeonCharacter::DelveGive(const FString& ItemName, int32 Level)
{
	const FString Wanted = Squash(ItemName);
	for (int32 i = 1; i < Dungeon::NumItemTypes; ++i)
	{
		const EItemType Type = static_cast<EItemType>(i);
		if (Squash(Dungeon::ItemShortName(Type)) == Wanted)
		{
			const FItemData Item = Dungeon::MakeItem(Type, FMath::Max(0, Level), 0.f);
			if (CollectItem(Item))
			{
				DebugSay(FString::Printf(TEXT("Given: %s"), *Dungeon::ItemName(Item)));
			}
			else
			{
				DebugSay(TEXT("Your pack is full."));
			}
			return;
		}
	}
	FString Names;
	for (int32 i = 1; i < Dungeon::NumItemTypes; ++i)
	{
		Names += (i > 1 ? TEXT(", ") : TEXT("")) + Squash(Dungeon::ItemShortName(static_cast<EItemType>(i)));
	}
	DebugSay(FString::Printf(TEXT("Unknown item. Try: %s"), *Names));
}

void ADungeonCharacter::DelveGear(int32 Level)
{
	Level = FMath::Max(0, Level);
	struct FPick { EGearSlot Slot; EItemType Type; };
	const FPick Set[] =
	{
		{ EGearSlot::MainHand, EItemType::Longsword }, { EGearSlot::OffHand, EItemType::SmallShield },
		{ EGearSlot::Head, EItemType::Helmet }, { EGearSlot::Body, EItemType::ChainArmour },
		{ EGearSlot::Legs, EItemType::PlateLegs }, { EGearSlot::Feet, EItemType::Boots },
		{ EGearSlot::Hands, EItemType::Gloves }, { EGearSlot::Ring1, EItemType::Ring },
		{ EGearSlot::Ring2, EItemType::Ring }, { EGearSlot::Neck, EItemType::Necklace },
		{ EGearSlot::Wrist, EItemType::Bracelet }, { EGearSlot::Back, EItemType::Backpack },
	};
	for (const FPick& Pick : Set)
	{
		const int32 Index = static_cast<int32>(Pick.Slot);
		if (Equipped.IsValidIndex(Index))
		{
			Equipped[Index] = Dungeon::MakeItem(Pick.Type, Level, 0.f);
		}
	}
	RecalcStats();
	RefreshGearVisuals();
	Health = GetMaxHealth();
	DebugSay(FString::Printf(TEXT("Full set equipped at level %d."), Level));
}

void ADungeonCharacter::DelveBoss(int32 BossId)
{
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	ADungeonRoom* Room = GM && GM->GetGenerator() ? GM->GetGenerator()->GetCurrentRoom() : nullptr;
	if (!Room || bInTown)
	{
		DebugSay(TEXT("Stand in a dungeon room first."));
		return;
	}
	const int32 Id = BossId < 0 ? FMath::RandRange(0, EnemyCatalog::NumBosses() - 1) : FMath::Clamp(BossId, 0, EnemyCatalog::NumBosses() - 1);
	const FEnemyDef& Def = EnemyCatalog::Boss(Id);
	Room->DebugSpawn(Def, GetActorLocation() + GetActorForwardVector() * 500.f, false);
	DebugSay(FString::Printf(TEXT("Boss %d: %s, %s"), Id, *Def.Name, *Def.Title));
}

void ADungeonCharacter::DelveSpawn(const FString& Name, int32 Count, const FString& Elite)
{
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	ADungeonRoom* Room = GM && GM->GetGenerator() ? GM->GetGenerator()->GetCurrentRoom() : nullptr;
	if (!Room || bInTown)
	{
		DebugSay(TEXT("Stand in a dungeon room first."));
		return;
	}
	const FString Wanted = Squash(Name);
	const TArray<FEnemyDef>& Regulars = EnemyCatalog::Regulars();
	for (const FEnemyDef& Def : Regulars)
	{
		if (Squash(Def.Name).Contains(Wanted))
		{
			const bool bElite = Squash(Elite) == TEXT("elite");
			for (int32 i = 0; i < FMath::Clamp(Count, 1, 20); ++i)
			{
				Room->DebugSpawn(Def, GetActorLocation() + FRotator(0.f, i * 40.f, 0.f).RotateVector(GetActorForwardVector()) * 450.f, bElite);
			}
			DebugSay(FString::Printf(TEXT("Spawned %d x %s%s."), FMath::Clamp(Count, 1, 20), *Def.Name, bElite ? TEXT(" (champion)") : TEXT("")));
			return;
		}
	}
	FString Names;
	for (const FEnemyDef& Def : Regulars)
	{
		Names += (Names.IsEmpty() ? TEXT("") : TEXT(", ")) + Squash(Def.Name);
	}
	DebugSay(FString::Printf(TEXT("Unknown monster. Try: %s"), *Names));
}

void ADungeonCharacter::DelveKill()
{
	int32 Killed = 0;
	for (TActorIterator<ADungeonEnemy> It(GetWorld()); It; ++It)
	{
		if (!It->IsDying())
		{
			It->DebugKill();
			++Killed;
		}
	}
	DebugSay(FString::Printf(TEXT("Killed %d."), Killed));
}

void ADungeonCharacter::DelveFallen()
{
	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		GM->DebugSetFloorsSinceRemains(DelveRemains::LastFloor);
		DebugSay(TEXT("The next floor holds a fallen delver."));
	}
}

void ADungeonCharacter::DelveEcho()
{
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	ADungeonRoom* Room = GM && GM->GetGenerator() ? GM->GetGenerator()->GetCurrentRoom() : nullptr;
	if (!Room || bInTown)
	{
		DebugSay(TEXT("Stand in a dungeon room first."));
		return;
	}
	Room->DebugEcho(GetActorLocation() + GetActorForwardVector() * 150.f);
}

void ADungeonCharacter::DelveReveal()
{
	bDebugReveal = !bDebugReveal;
	DebugSay(bDebugReveal ? TEXT("Whole map revealed.") : TEXT("Map back to normal."));
}

void ADungeonCharacter::DelveStats()
{
	bDebugStats = !bDebugStats;
}

void ADungeonCharacter::DelveSpeed(float Scale)
{
	UGameplayStatics::SetGlobalTimeDilation(this, FMath::Clamp(Scale, 0.1f, 4.f));
	DebugSay(FString::Printf(TEXT("Game speed x%.2f"), FMath::Clamp(Scale, 0.1f, 4.f)));
}
