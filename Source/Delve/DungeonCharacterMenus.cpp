// The player character: the menus, settings and key capture.
#include "DungeonCharacter.h"
#include "DungeonCharacterShared.h"
#include "DelveTrade.h"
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

// ---------------------------------------------------------------------------------------------
// Menus

void ADungeonCharacter::OpenMenu(EDelveMenu Menu)
{
	if (bDead)
	{
		return;
	}
	const bool bWasOpen = ActiveMenu != EDelveMenu::None;
	ActiveMenu = Menu;
	bMapOpen = false;
	MenuOpenRealTime = GetWorld()->GetRealTimeSeconds();
	MenuIndex = 0;
	HeldContainer = HeldIndex = INDEX_NONE;
	bCapturingKey = false;
	SetGamePaused(IsPauseMenu());
	Delve::UiSfx(this, bWasOpen ? ESfx::UiConfirm : ESfx::UiOpen);
	if (Menu == EDelveMenu::Bank)
	{
		EnsureBankSize();
		BankPanel = 0;
		BankPackIndex = 0;
		BankIndex = 0;
	}
	if (Menu == EDelveMenu::Inventory)
	{
		InvPanel = 1;
		InvPackIndex = 0;
		InvEquipCell = 7; // body
	}
	if (Menu == EDelveMenu::Merchant || Menu == EDelveMenu::Trader)
	{
		InvPanel = 0;      // the wares
		MenuCell = 0;
		InvPackIndex = 0;
	}
	if (Menu == EDelveMenu::Blacksmith || Menu == EDelveMenu::Enchanter)
	{
		InvPanel = 0;
		InvEquipCell = 6;  // main hand
		InvPackIndex = 0;
		MenuCell = 0;
		BenchLine = 0;
		BenchDonorPanel = BenchDonorCell = INDEX_NONE;
	}
	TArray<FMenuEntry> Entries;
	BuildMenuEntries(Entries);
	while (Entries.IsValidIndex(MenuIndex) && !Entries[MenuIndex].bSelectable)
	{
		++MenuIndex;
	}
	bBlocking = false;
	bAttacking = false;
}

void ADungeonCharacter::CloseMenu()
{
	if (ActiveMenu != EDelveMenu::None)
	{
		Delve::UiSfx(this, ESfx::UiClose);
	}
	ActiveMenu = EDelveMenu::None;
	bCapturingKey = false;
	SetGamePaused(false);
}

void ADungeonCharacter::SetGamePaused(bool bPaused)
{
	if (UGameplayStatics::IsGamePaused(this) != bPaused)
	{
		UGameplayStatics::SetGamePaused(this, bPaused);
	}
}

const FDelveSettings& ADungeonCharacter::GetSettingsRef() const
{
	static const FDelveSettings Defaults;
	const ADungeonGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADungeonGameMode>() : nullptr;
	return GM ? GM->GetSettings() : Defaults;
}

bool ADungeonCharacter::MenuPressed(const APlayerController* PC, EMenuInput Input) const
{
	return DelveInput::MenuKeyPressed(PC, Input) || DelveInput::MenuPadPressed(PC, Input);
}

void ADungeonCharacter::ApplySettings(const FDelveSettings& InSettings)
{
	Camera->SetFieldOfView(InSettings.FieldOfView);
}

void ADungeonCharacter::HandleKeyCapture(APlayerController* PC)
{
	// The press that opened the capture is still "just pressed" on the first frame, so wait one.
	if (!bCaptureArmed)
	{
		bCaptureArmed = true;
		return;
	}
	TArray<FMenuEntry> Entries;
	BuildMenuEntries(Entries);
	if (!Entries.IsValidIndex(MenuIndex) || Entries[MenuIndex].Action != EMenuAction::Rebind)
	{
		bCapturingKey = false;
		return;
	}
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	if (!GM)
	{
		bCapturingKey = false;
		return;
	}
	const int32 Action = Entries[MenuIndex].Payload;
	// Escape cancels (except on the pause row, where it's a sensible key); Delete clears the binding.
	if (PC->WasInputKeyJustPressed(EKeys::Escape) && static_cast<EDelveAction>(Action) != EDelveAction::Pause && ControlColumn != FDelveSettings::GamepadColumn)
	{
		bCapturingKey = false;
		Delve::UiSfx(this, ESfx::UiBack);
		return;
	}
	if (PC->WasInputKeyJustPressed(EKeys::Delete))
	{
		GM->EditSettings().Bindings[Action][ControlColumn] = FKey();
		GM->SettingsChanged();
		bCapturingKey = false;
		Delve::UiSfx(this, ESfx::UiBack);
		return;
	}
	FKey Pressed;
	if (DelveInput::CaptureKey(PC, ControlColumn, Pressed))
	{
		// A key can only do one job: take it off anything else first.
		for (int32 a = 0; a < static_cast<int32>(EDelveAction::Num); ++a)
		{
			for (int32 c = 0; c < FDelveSettings::NumColumns; ++c)
			{
				if (GM->EditSettings().Bindings[a][c] == Pressed)
				{
					GM->EditSettings().Bindings[a][c] = FKey();
				}
			}
		}
		GM->EditSettings().Bindings[Action][ControlColumn] = Pressed;
		GM->SettingsChanged();
		bCapturingKey = false;
		Delve::UiSfx(this, ESfx::UiConfirm);
	}
}

void ADungeonCharacter::HandleMenuInput(APlayerController* PC)
{
	if (ActiveMenu == EDelveMenu::RunSummary)
	{
		// Any confirm or back closes it, once the numbers have had a moment to count up.
		const bool bReady = GetWorld()->GetRealTimeSeconds() - MenuOpenRealTime > 0.4f;
		if (bReady && (MenuPressed(PC, EMenuInput::Confirm) || MenuPressed(PC, EMenuInput::Back)
			|| DelveInput::WasPressed(PC, GetSettingsRef(), EDelveAction::Pause)))
		{
			CloseMenu();
		}
		return;
	}
	if (ActiveMenu == EDelveMenu::Inventory)
	{
		HandleInventoryInput(PC);
		return;
	}
	if (ActiveMenu == EDelveMenu::Bank)
	{
		HandleBankInput(PC);
		return;
	}
	if (ActiveMenu == EDelveMenu::Merchant || ActiveMenu == EDelveMenu::Trader)
	{
		HandleShopInput(PC);
		return;
	}
	if (ActiveMenu == EDelveMenu::Blacksmith)
	{
		HandleForgeInput(PC);
		return;
	}
	if (ActiveMenu == EDelveMenu::Enchanter)
	{
		HandleBenchInput(PC);
		return;
	}
	TArray<FMenuEntry> Entries;
	BuildMenuEntries(Entries);
	if (Entries.Num() == 0)
	{
		CloseMenu();
		return;
	}

	auto Step = [&](int32 Delta)
	{
		for (int32 Tries = 0; Tries < Entries.Num(); ++Tries)
		{
			MenuIndex = (MenuIndex + Delta + Entries.Num()) % Entries.Num();
			if (Entries[MenuIndex].bSelectable)
			{
				return;
			}
		}
	};

	MenuIndex = FMath::Clamp(MenuIndex, 0, Entries.Num() - 1);
	if (!Entries[MenuIndex].bSelectable)
	{
		Step(1);
	}

	if (bCapturingKey)
	{
		HandleKeyCapture(PC);
		return;
	}
	if (MenuPressed(PC, EMenuInput::Up))
	{
		Step(-1);
		Delve::UiSfx(this, ESfx::UiMove);
	}
	if (MenuPressed(PC, EMenuInput::Down))
	{
		Step(1);
		Delve::UiSfx(this, ESfx::UiMove);
	}
	if (MenuPressed(PC, EMenuInput::Back) || (ActiveMenu == EDelveMenu::Pause && DelveInput::WasPressed(PC, GetSettingsRef(), EDelveAction::Pause)))
	{
		// Settings and controls step back to the pause menu; everything else closes.
		if (ActiveMenu == EDelveMenu::Settings || ActiveMenu == EDelveMenu::Controls)
		{
			OpenMenu(EDelveMenu::Pause);
		}
		else
		{
			CloseMenu();
		}
		return;
	}
	const FMenuEntry& Current = Entries[MenuIndex];
	const int32 Horizontal = MenuPressed(PC, EMenuInput::Right) ? 1 : MenuPressed(PC, EMenuInput::Left) ? -1 : 0;
	if (Horizontal != 0)
	{
		if (Current.Action == EMenuAction::Setting)
		{
			if (ADungeonGameMode* Mode = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
			{
				Mode->EditSettings().AdjustSetting(static_cast<ESettingId>(Current.Payload), Horizontal);
				Mode->SettingsChanged();
				Delve::UiSfx(this, ESfx::UiMove);
			}
		}
		else if (Current.Action == EMenuAction::Rebind)
		{
			ControlColumn = (ControlColumn + Horizontal + FDelveSettings::NumColumns) % FDelveSettings::NumColumns;
			Delve::UiSfx(this, ESfx::UiMove);
		}
	}
	if (MenuPressed(PC, EMenuInput::Confirm))
	{
		ConfirmMenuEntry(Entries[MenuIndex]);
	}
}

void ADungeonCharacter::ConfirmMenuEntry(const FMenuEntry& Entry)
{
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();

	switch (Entry.Action)
	{
	case EMenuAction::Close:
	case EMenuAction::Resume:
		CloseMenu();
		break;

	case EMenuAction::OpenSettings:
		OpenMenu(EDelveMenu::Settings);
		break;

	case EMenuAction::OpenControls:
		OpenMenu(EDelveMenu::Controls);
		ControlColumn = 0;
		break;

	case EMenuAction::BackToPause:
		OpenMenu(EDelveMenu::Pause);
		break;

	case EMenuAction::QuitGame:
		if (GM && GM->IsInTown())
		{
			GM->SaveProfile(true);
		}
		SetGamePaused(false);
		UKismetSystemLibrary::QuitGame(this, Cast<APlayerController>(GetController()), EQuitPreference::Quit, false);
		break;

	case EMenuAction::Setting:
		if (GM)
		{
			GM->EditSettings().AdjustSetting(static_cast<ESettingId>(Entry.Payload), 1);
			GM->SettingsChanged();
		}
		break;

	case EMenuAction::Rebind:
		bCapturingKey = true;
		bCaptureArmed = false;
		break;

	case EMenuAction::ResetControls:
		if (GM)
		{
			GM->EditSettings().ResetControls();
			GM->SettingsChanged();
			AddMessage(TEXT("Controls reset to defaults."), FLinearColor(0.8f, 0.85f, 1.f));
		}
		break;

	case EMenuAction::ResetSettings:
		if (GM)
		{
			GM->EditSettings().ResetOptions();
			GM->SettingsChanged();
			AddMessage(TEXT("Settings reset to defaults."), FLinearColor(0.8f, 0.85f, 1.f));
		}
		break;

	case EMenuAction::Rest:
		Health = GetMaxHealth();
		Stamina = GetMaxStamina();
		AddMessage(TEXT("You rest by the hearth and feel restored. (Progress saved.)"), FLinearColor(1.f, 0.8f, 0.5f));
		Delve::UiSfx(this, ESfx::ShrineBless, 0.6f);
		SaveIfInTown();
		break;

	case EMenuAction::BuyDraught:
		BuyDraught();
		break;

	case EMenuAction::SellAllPlain:
		SellAllPlain();
		break;

	case EMenuAction::SellItem:
		SellPackItem(Entry.Payload);
		break;

	case EMenuAction::Temper:
		if (Equipped.IsValidIndex(Entry.Payload - DelveHero::EquippedPayload))
		{
			TemperItem(Equipped[Entry.Payload - DelveHero::EquippedPayload], true);
		}
		break;

	case EMenuAction::EnterDungeon:
		CloseMenu();
		if (GM)
		{
			GM->EnterDungeon();
		}
		break;

	case EMenuAction::EquipItem:
		if (Pack.IsValidIndex(Entry.Payload))
		{
			EquipItem(Pack[Entry.Payload], Entry.Payload);
			SaveIfInTown();
		}
		break;

	default:
		break;
	}
}

FString ADungeonCharacter::GetMenuTitle() const
{
	switch (ActiveMenu)
	{
	case EDelveMenu::Inventory:  return TEXT("Inventory");
	case EDelveMenu::Inn:        return TEXT("The Salted Lantern");
	case EDelveMenu::Merchant:   return TEXT("Brine & Barter");
	case EDelveMenu::Blacksmith: return TEXT("Hadda's Anvil");
	case EDelveMenu::Enchanter:  return TEXT("The Enchanter's Bench");
	case EDelveMenu::Trader:     return TEXT("The Wanderer's Cart");
	case EDelveMenu::Gate:       return TEXT("The Shifting Dungeon");
	case EDelveMenu::Bank:       return TEXT("Lanternrest Strongroom");
	case EDelveMenu::Pause:      return TEXT("Paused");
	case EDelveMenu::Settings:   return TEXT("Settings");
	case EDelveMenu::Controls:   return TEXT("Controls");
	default:                     return FString();
	}
}

FString ADungeonCharacter::GetMenuSubtitle() const
{
	switch (ActiveMenu)
	{
	case EDelveMenu::Inventory:
		return bInTown
			? FString::Printf(TEXT("Gold %d     Healing draughts %d     Pack %d/%d"), Gold, Draughts, GetPackCount(), GetPackCapacity())
			: FString::Printf(TEXT("Gold %d  (+%d haul, lost if you fall)     Draughts %d     Pack %d/%d"), Gold, HaulGold, Draughts, GetPackCount(), GetPackCapacity());
	case EDelveMenu::Inn:        return TEXT("Innkeeper Maren: \"Sit, warm up. The dungeon will still be hungry tomorrow.\"");
	case EDelveMenu::Merchant:   return FString::Printf(TEXT("Trader Osk: \"Anything that glints, I'll buy.\"     Your gold: %d"), Gold);
	case EDelveMenu::Trader:     return FString::Printf(TEXT("The wanderer: \"Not many get this far. Fewer still come back. I'll pay half, mind.\"     Gold %d  (+%d haul)"), Gold, HaulGold);
	case EDelveMenu::Blacksmith: return FString::Printf(TEXT("Smith Hadda: \"Bring me gold and I'll make that steel sing.\"     Your gold: %d"), Gold);
	case EDelveMenu::Enchanter:  return FString::Printf(TEXT("The old tools hum on the bench, waiting for a steady hand.     Your gold: %d"), Gold);
	case EDelveMenu::Gate:       return TEXT("Cold air breathes up from the stairwell. It never smells the same twice.");
	case EDelveMenu::Bank:       return FString::Printf(TEXT("Banker Ilse: \"Safe as the bedrock.\"     Stored %d / %d     Pack %d / %d"), GetBankCount(), Dungeon::BankCapacity, GetPackCount(), GetPackCapacity());
	case EDelveMenu::Pause:      return TEXT("The dungeon holds its breath.");
	case EDelveMenu::Settings:   return TEXT("Left / right to change. Changes are saved straight away.");
	case EDelveMenu::Controls:
		return bCapturingKey
			? TEXT("Press the new key or button.   Esc cancels, Delete clears.")
			: TEXT("Up / down to pick an action, left / right to pick a column, E or Pad A to rebind.");
	default:                     return FString();
	}
}

int32 ADungeonCharacter::GetHaulItemCount() const
{
	int32 Count = 0;
	for (const FItemData& Item : Pack)
	{
		Count += (!Item.IsEmpty() && Item.bUnbanked) ? 1 : 0;
	}
	return Count;
}

FString ADungeonCharacter::GetMenuFooter() const
{
	switch (ActiveMenu)
	{
	case EDelveMenu::Inventory: return TEXT("WASD / D-pad move    E (A) equip / unequip    F (X) pick up / place    X (Y) drop    R (RB) sort    I (B) close");
	case EDelveMenu::Merchant:
	case EDelveMenu::Trader:    return TEXT("WASD / D-pad move    E (A) buy / sell    Tab (B) close");
	case EDelveMenu::Blacksmith: return TEXT("WASD / D-pad move    E (A) temper    Tab (B) close");
	case EDelveMenu::Enchanter:
		return BenchMode == 0 ? TEXT("WASD / D-pad move    E (A) reroll the line    F (X) next line    R (RB) move an enchantment instead    Tab (B) close")
			: BenchDonorPanel == INDEX_NONE ? TEXT("WASD / D-pad move    E (A) take this item's enchantment    R (RB) reroll a property instead    Tab (B) close")
			: TEXT("WASD / D-pad move    E (A) bind it here    Tab (B) put it back");
	case EDelveMenu::Bank:      return TEXT("WASD / D-pad move    E (A) deposit / withdraw    F (X) pick up / place    Q (LB) deposit all    R (RB) sort    Tab (B) close");
	case EDelveMenu::Settings:  return TEXT("W/S select    A/D change    Tab (B) back");
	case EDelveMenu::Controls:  return TEXT("W/S action    A/D column    E (A) rebind    Tab (B) back");
	case EDelveMenu::Pause:     return TEXT("W/S select    E (A) confirm    Esc (B) resume");
	default:                    return TEXT("W/S select    E (A) confirm    Tab (B) close");
	}
}

const FItemData* ADungeonCharacter::GetPreviewItem(const FMenuEntry& Entry) const
{
	if (Entry.Payload >= DelveHero::EquippedPayload && Equipped.IsValidIndex(Entry.Payload - DelveHero::EquippedPayload))
	{
		return &Equipped[Entry.Payload - DelveHero::EquippedPayload];
	}
	if ((Entry.Action == EMenuAction::EquipItem || Entry.Action == EMenuAction::SellItem) && Pack.IsValidIndex(Entry.Payload) && !Pack[Entry.Payload].IsEmpty())
	{
		return &Pack[Entry.Payload];
	}
	return nullptr;
}

void ADungeonCharacter::BuildMenuEntries(TArray<FMenuEntry>& Out) const
{
	Out.Reset();
	const ADungeonGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADungeonGameMode>() : nullptr;
	const FLinearColor Info(0.65f, 0.65f, 0.65f);
	const FLinearColor Header(0.95f, 0.85f, 0.6f);

	auto Add = [&Out](const FString& Label, const FString& Right, const FLinearColor& Color, bool bSelectable, EMenuAction Action, int32 Payload)
	{
		FMenuEntry E;
		E.Label = Label; E.Right = Right; E.Color = Color; E.bSelectable = bSelectable; E.Action = Action; E.Payload = Payload;
		Out.Add(E);
	};

	switch (ActiveMenu)
	{
	case EDelveMenu::Pause:
		Add(TEXT("Resume"), FString(), FLinearColor::White, true, EMenuAction::Resume, INDEX_NONE);
		Add(TEXT("Settings"), TEXT("sound, camera, display"), FLinearColor::White, true, EMenuAction::OpenSettings, INDEX_NONE);
		Add(TEXT("Controls"), TEXT("rebind keys and buttons"), FLinearColor::White, true, EMenuAction::OpenControls, INDEX_NONE);
		Add(FString(), FString(), Info, false, EMenuAction::None, INDEX_NONE);
		if (GM)
		{
			Add(GM->IsInTown() ? FString(TEXT("In Lanternrest")) : FString::Printf(TEXT("Floor %d  -  %s"), GM->GetFloor(), *GM->GetThemeName()), FString(), Info, false, EMenuAction::None, INDEX_NONE);
			if (!GM->IsInTown())
			{
				Add(FString::Printf(TEXT("Unbanked haul: %d gold and %d items (lost if you fall)"), HaulGold, GetHaulItemCount()), FString(), Info, false, EMenuAction::None, INDEX_NONE);
				if (HaulPieces != 0)
				{
					Add(FString::Printf(TEXT("Carrying %d of the enchanter's tools (also lost if you fall)"), DelveEnchanter::Count(HaulPieces)), FString(), Info, false, EMenuAction::None, INDEX_NONE);
				}
			}
		}
		Add(FString(), FString(), Info, false, EMenuAction::None, INDEX_NONE);
		Add(TEXT("Quit game"), GM && GM->IsInTown() ? TEXT("progress is saved") : TEXT("your unbanked haul will be lost"), FLinearColor(1.f, 0.7f, 0.6f), true, EMenuAction::QuitGame, INDEX_NONE);
		break;

	case EDelveMenu::Settings:
		if (GM)
		{
			for (int32 i = 0; i < static_cast<int32>(ESettingId::Num); ++i)
			{
				const ESettingId Id = static_cast<ESettingId>(i);
				Add(FDelveSettings::SettingName(Id), GM->GetSettings().SettingValueText(Id), FLinearColor::White, true, EMenuAction::Setting, i);
			}
		}
		Add(FString(), FString(), Info, false, EMenuAction::None, INDEX_NONE);
		Add(TEXT("Reset to defaults"), FString(), Info, true, EMenuAction::ResetSettings, INDEX_NONE);
		Add(TEXT("Back"), FString(), Info, true, EMenuAction::BackToPause, INDEX_NONE);
		break;

	case EDelveMenu::Controls:
		Add(TEXT("Action"), TEXT("Key        Alternate        Gamepad"), Header, false, EMenuAction::None, INDEX_NONE);
		if (GM)
		{
			for (int32 a = 0; a < static_cast<int32>(EDelveAction::Num); ++a)
			{
				const EDelveAction Action = static_cast<EDelveAction>(a);
				FString Columns;
				for (int32 c = 0; c < FDelveSettings::NumColumns; ++c)
				{
					const bool bSelectedColumn = MenuIndex == Out.Num() && c == ControlColumn;
					FString Name = DelveInput::KeyName(GM->GetSettings().Key(Action, c));
					if (bSelectedColumn)
					{
						Name = bCapturingKey ? TEXT("[ press... ]") : FString::Printf(TEXT("[ %s ]"), *Name);
					}
					Columns += (c > 0 ? TEXT("     ") : TEXT("")) + Name;
				}
				Add(FDelveSettings::ActionName(Action), Columns, FLinearColor::White, true, EMenuAction::Rebind, a);
			}
		}
		Add(FString(), FString(), Info, false, EMenuAction::None, INDEX_NONE);
		Add(TEXT("Reset controls to defaults"), FString(), Info, true, EMenuAction::ResetControls, INDEX_NONE);
		Add(TEXT("Back"), FString(), Info, true, EMenuAction::BackToPause, INDEX_NONE);
		break;

	case EDelveMenu::Inn:
		Add(TEXT("Rest by the hearth"), TEXT("restore health, save"), FLinearColor::White, true, EMenuAction::Rest, INDEX_NONE);
		if (GM)
		{
			Add(FString::Printf(TEXT("Deepest floor reached: %d"), GM->GetDeepestFloor()), FString(), Info, false, EMenuAction::None, INDEX_NONE);
			Add(FString::Printf(TEXT("Expeditions: %d"), GM->GetExpeditions()), FString(), Info, false, EMenuAction::None, INDEX_NONE);
			Add(FString::Printf(TEXT("Bosses slain: %d / %d"), GM->GetBossesDefeatedCount(), EnemyCatalog::NumBosses()), FString(), Info, false, EMenuAction::None, INDEX_NONE);
		}
		Add(TEXT("Leave"), FString(), Info, true, EMenuAction::Close, INDEX_NONE);
		break;

	case EDelveMenu::Gate:
		Add(TEXT("Descend into the Shifting Dungeon"), TEXT("floor 1"), FLinearColor(0.7f, 0.85f, 1.f), true, EMenuAction::EnterDungeon, INDEX_NONE);
		Add(TEXT("It reshapes itself every time you enter. Every floor ends in a boss."), FString(), Info, false, EMenuAction::None, INDEX_NONE);
		Add(TEXT("What you find is only yours once you bring it home. Fall, and it stays below."), FString(), Info, false, EMenuAction::None, INDEX_NONE);
		Add(TEXT("Not yet"), FString(), Info, true, EMenuAction::Close, INDEX_NONE);
		break;

	default:
		break;
	}
}

void ADungeonCharacter::AddMessage(const FString& Text, const FLinearColor& Color)
{
	FDungeonMessage Msg;
	Msg.Text = Text;
	Msg.Color = Color;
	Msg.Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	Messages.Add(Msg);
	if (Messages.Num() > 8)
	{
		Messages.RemoveAt(0);
	}
}
