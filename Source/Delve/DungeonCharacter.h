#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "DungeonTypes.h"
#include "DelveModels.h"
#include "DelveSettings.h"
#include "DelveMoves.h"
#include "DelveElements.h"
#include "DelveLockOn.h"
#include "DelveEnchanter.h"
#include "DungeonCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class ADungeonEnemy;
class ADungeonPickup;
class ADungeonDoor;
class ADungeonInteractable;
class ADungeonBreakable;
class APlayerController;

/** One attack as the equipped weapon performs it (see DelveMoves). */
using FMeleeAttackSpec = FWeaponMove;

enum class EMenuAction : uint8
{
	None,
	Close,
	Rest,
	BuyDraught,
	SellAllPlain,
	SellItem,
	Temper,
	EnterDungeon,
	EquipItem,
	Resume,
	OpenSettings,
	OpenControls,
	QuitGame,
	Setting,        // Payload = ESettingId
	Rebind,         // Payload = EDelveAction
	ResetControls,
	ResetSettings,
	BackToPause
};

/** Something on offer in a shop screen (Osk in town, or the wandering trader). */
struct FShopWare
{
	FString Label;
	FString Right;
	FString Note;
	FLinearColor Color = FLinearColor::White;
	EMenuAction Action = EMenuAction::None;
	bool bAvailable = true;
};

/** One line in a menu. Payload is a pack index, or 1000 + slot for equipped items. */
struct FMenuEntry
{
	FString Label;
	FString Right;
	FLinearColor Color = FLinearColor::White;
	bool bSelectable = true;
	EMenuAction Action = EMenuAction::None;
	int32 Payload = INDEX_NONE;
};

/**
 * The adventurer. Valheim-style third-person combat (stamina, combos, block/parry, dodge),
 * plus the run economy: equipped gear, a pack, an expedition haul that is only safe once
 * you bring it home, gold, healing draughts, status effects and shrine blessings.
 */
UCLASS()
class DELVE_API ADungeonCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ADungeonCharacter();

	virtual void Tick(float DeltaSeconds) override;

	// ---- Combat --------------------------------------------------------------------------
	/** Enemy attacks and projectiles call this. Returns true if any damage got through. */
	bool ReceiveAttack(float Damage, AActor* Attacker, const FVector& Origin, EElement Element = EElement::None);
	void NotifyKill();
	/** Health drunk straight from you (a latched Vein Leech): no block, no armour, no dodge. Returns what was taken. */
	float ApplyDrain(float Amount, AActor* By);
	/** The Vein Leech clinging to you, if any (one at a time). */
	ADungeonEnemy* GetLeech() const { return Leech.Get(); }
	bool HasLeech() const { return Leech.IsValid(); }
	void SetLeech(ADungeonEnemy* InLeech) { Leech = InLeech; }
	/** Where the camera is and which way it looks (a Stonewatch holds still while it's on screen). */
	void GetView(FVector& OutLocation, FVector& OutForward) const;

	// ---- Loot ----------------------------------------------------------------------------
	bool TryCollect(ADungeonPickup* Pickup);
	/** Puts an item in the pack (never equips it - that's your call). False if the pack is full. */
	bool CollectItem(const FItemData& Item, bool bKeepBankState = false);
	/** Takes what fits; anything that does not fit is returned in OutLeftovers. */
	/** Takes a hoard: what fits in the pack, all the gold, the draughts you can carry. Returns the draughts left over. */
	int32 GatherLoot(const TArray<FItemData>& Items, int32 Gold, int32 Draughts, TArray<FItemData>& OutLeftovers);
	void ReceiveBlessing();
	bool HasKey(int32 KeyIndex) const { return Keys.Contains(KeyIndex); }
	void ConsumeKey(int32 KeyIndex) { Keys.RemoveSingle(KeyIndex); }

	// ---- Run flow ------------------------------------------------------------------------
	void OnEnterDungeon();
	void OnNewFloor(int32 Floor);
	void ArriveInTown(bool bDied, bool bFirstArrival);
	void TeleportTo(const FVector& Location, float Yaw);
	bool IsInTown() const { return bInTown; }

	// ---- Profile -------------------------------------------------------------------------
	void ApplyProfile(int32 InGold, int32 InDraughts, const TArray<FItemData>& InEquipped, const TArray<FItemData>& InPack, const TArray<FItemData>& InBank);
	void GiveStarterKit();
	int32 GetGold() const { return Gold; }
	int32 GetHaulGold() const { return HaulGold; }
	int32 GetHaulItemCount() const;
	int32 GetDraughts() const { return Draughts; }
	const TArray<FItemData>& GetEquipped() const { return Equipped; }
	/** Worn gear plus the second weapon set (main hand, off hand) on the end, for saving. */
	TArray<FItemData> GetEquippedForSave() const;
	/** The weapon set you're not holding: 0 main hand, 1 off hand. */
	const FItemData& GetSecondSetItem(int32 Index) const { return SecondSet[FMath::Clamp(Index, 0, 1)]; }
	/** Swaps the weapons in hand for the second set. Equipping always fills the set in hand. */
	bool SwapWeaponSets(float Now, bool bFromMenu);
	/** Still drawing the other weapons (can't attack or block yet). */
	bool IsSwappingWeapons() const { return GetWorld()->GetTimeSeconds() < SwapUntil; }
	/** The pack is a grid: one entry per cell, empty cells are empty items. */
	const TArray<FItemData>& GetPack() const { return Pack; }
	const TArray<FItemData>& GetBank() const { return Bank; }
	int32 GetPackCount() const;
	int32 GetBankCount() const;
	const FItemData& GetEquippedItem(EGearSlot Slot) const { return Equipped[static_cast<int32>(Slot)]; }
	/** What a new item would replace if equipped (the weaker ring, for rings). */
	const FItemData& GetComparisonItem(const FItemData& Item) const { return Equipped[static_cast<int32>(TargetSlotFor(Item))]; }
	const FPlayerStats& GetStats() const { return Stats; }
	int32 GetPackCapacity() const { return Stats.PackCapacity; }
	bool IsPackFull() const { return FindFreeSlot(Pack, Stats.PackCapacity) == INDEX_NONE; }

	// ---- Inventory screen ----------------------------------------------------------------
	/** 0 = equipment doll, 1 = pack grid. */
	int32 GetInvPanel() const { return InvPanel; }
	int32 GetInvEquipCell() const { return InvEquipCell; }
	int32 GetInvPackIndex() const { return InvPackIndex; }
	/** The item under the inventory cursor (equipped or packed), or null for an empty cell. */
	const FItemData* GetInventorySelection() const;
	// Shop screens (Osk and the wandering trader) and Hadda's anvil.
	void GetShopWares(TArray<FShopWare>& Out) const;
	/** What the shop in front of you pays for an item (the trader pays half). */
	int32 GetShopSellPrice(const FItemData& Item) const;
	/** Gold you can spend here: in the dungeon, your haul counts too (and is spent first). */
	int32 GetSpendableGold() const;
	const FItemData* GetShopSelection() const;
	/** The anvil's selection: worn gear (panel 0), the pack (1) or the second weapon set (2). */
	const FItemData* GetForgeSelection() const;
	/** Highlighted row of the shop's wares, or cell of the second weapon set at the anvil. */
	int32 GetMenuCell() const { return MenuCell; }
	/** Gold for tempering this, or INDEX_NONE if Hadda can't take it further yet. */
	int32 GetTemperCost(const FItemData& Item) const;

	// ---- The Enchanter's Bench (DungeonCharacterEnchanter.cpp) ----------------------------
	/** Its eight tools: those brought home (saved), and those carried as haul (lost if you fall). Bit N = piece N. */
	int32 GetBenchPieces() const { return BenchPieces; }
	int32 GetHaulPieces() const { return HaulPieces; }
	void SetBenchPieces(int32 Mask) { BenchPieces = Mask & DelveEnchanter::AllPieces; }
	/** Pieces you have, carry, or that already lie somewhere on this floor: a drop never brings one of these. */
	int32 GetPiecesAccountedFor() const { return BenchPieces | HaulPieces | FloorPieces; }
	/** A piece has been dropped on this floor (so no second copy turns up before you pick it up). */
	void NoteFloorPiece(int32 Piece);
	/** Picks up a piece: haul until you bring it home. */
	bool CollectBenchPiece(int32 Piece);
	/** The bench screen: 0 = reroll a property, 1 = move an enchantment. */
	int32 GetBenchMode() const { return BenchMode; }
	/** Which property line of the selected jewellery the reroll acts on. */
	int32 GetBenchLine() const { return BenchLine; }
	/** The item an enchantment is being moved from (null if none is chosen yet). */
	const FItemData* GetBenchDonor() const;
	int32 GetBenchDonorPanel() const { return BenchDonorPanel; }
	int32 GetBenchDonorCell() const { return BenchDonorCell; }
	/** The cell under the anvil's (and bench's) cursor: a gear slot (panel 0), pack index (1) or second-set index (2). */
	int32 ForgeCursorCell() const;
	/** The bench works on the same cells as the anvil: worn gear (panel 0), pack (1), second set (2). */
	const FItemData* GetBenchSelection() const { return GetForgeSelection(); }
	/** Rerolls a line of a piece of jewellery for gold; false if it can't (and says why). */
	bool BenchReroll(int32 Panel, int32 Cell, int32 Line);
	/** Lifts the selected item's enchantment, ready to move. */
	bool BenchChooseDonor(int32 Panel, int32 Cell);
	/** Binds the chosen donor's enchantment onto the item in this cell, for gold; the donor crumbles. */
	bool BenchBind(int32 Panel, int32 Cell);
	/** Checks a move from the chosen donor onto the item in this cell. */
	DelveEnchanter::EMoveCheck CheckBenchMove(int32 Panel, int32 Cell) const;

	// ---- Bank screen ---------------------------------------------------------------------
	/** 0 = pack grid, 1 = bank grid. */
	int32 GetBankPanel() const { return BankPanel; }
	int32 GetBankCursor(int32 Panel) const { return Panel == 0 ? BankPackIndex : BankIndex; }
	const FItemData* GetBankSelection() const;

	// ---- Rearranging (inventory and bank) ------------------------------------------------
	/** Container of the item picked up for moving: INDEX_NONE (nothing), 0 = pack, 1 = bank. */
	int32 GetHeldContainer() const { return HeldContainer; }
	int32 GetHeldIndex() const { return HeldIndex; }

	// ---- Menus ---------------------------------------------------------------------------
	void OpenMenu(EDelveMenu Menu);
	/** Field of view and anything else the settings change on the character. */
	void ApplySettings(const FDelveSettings& InSettings);
	bool IsPauseMenu() const { return ActiveMenu == EDelveMenu::Pause || ActiveMenu == EDelveMenu::Settings || ActiveMenu == EDelveMenu::Controls; }
	int32 GetControlColumn() const { return ControlColumn; }
	bool IsCapturingKey() const { return bCapturingKey; }

	/** Buried caches: a 3-second dig that moving, attacking, opening a menu or getting hit interrupts. */
	void StartDig(ADungeonInteractable* Cache);
	/** 0-1 while digging, negative otherwise. */
	float GetDigProgress() const;
	void CloseMenu();
	bool IsMenuOpen() const { return ActiveMenu != EDelveMenu::None; }
	EDelveMenu GetMenu() const { return ActiveMenu; }
	int32 GetMenuIndex() const { return MenuIndex; }
	void BuildMenuEntries(TArray<FMenuEntry>& Out) const;
	FString GetMenuTitle() const;
	FString GetMenuSubtitle() const;
	FString GetMenuFooter() const;
	const FItemData* GetPreviewItem(const FMenuEntry& Entry) const;

	// ---- HUD queries ---------------------------------------------------------------------
	bool IsDead() const { return bDead; }
	bool IsBlocking() const { return bBlocking; }
	bool IsRolling() const { return bRolling; }
	/** The foe the camera and swings are locked on, or null. */
	ADungeonEnemy* GetLockTarget() const;
	float GetHealth() const { return Health; }
	float GetStamina() const { return Stamina; }
	float GetMaxHealth() const;
	float GetMaxStamina() const;
	float GetDamage() const;
	float GetBlockPower() const;
	float GetArmor() const;
	float GetLastHurtTime() const { return LastHurtTime; }
	float GetLastParryTime() const { return LastParryTime; }
	float GetLastStaminaFailTime() const { return LastStaminaFailTime; }
	float GetStatusRemaining(EPlayerStatus Status) const;
	/** Soaked: a flooded floor, or steam. */
	bool IsWet() const;
	/** The light combo and heavy of what you're holding. */
	const FMoveSet& GetMoveSet() const;
	EBlessing GetBlessing() const { return Blessing; }
	FString GetBlessingText() const;
	const TArray<int32>& GetKeys() const { return Keys; }
	const TArray<FDungeonMessage>& GetMessages() const { return Messages; }
	FString GetInteractPrompt(FLinearColor& OutColor) const;
	// ---- Debug console (open with ` or F10; type DelveHelp) ---------------------------------
	UFUNCTION(Exec) void DelveHelp();
	/** Jump straight to a floor (enters the dungeon from town if needed). */
	UFUNCTION(Exec) void DelveFloor(int32 Floor);
	/** Pretend your deepest floor is this (for testing echo drops and prices). */
	UFUNCTION(Exec) void DelveDeepest(int32 Floor);
	UFUNCTION(Exec) void DelveTown();
	UFUNCTION(Exec) void DelveGod();
	UFUNCTION(Exec) void DelveStamina();
	UFUNCTION(Exec) void DelveHeal();
	UFUNCTION(Exec) void DelveGold(int32 Amount);
	UFUNCTION(Exec) void DelveDraughts(int32 Count);
	/** Give one item: DelveGive Longsword 40 (any item name, spaces left out). */
	UFUNCTION(Exec) void DelveGive(const FString& ItemName, int32 Level);
	/** Equip a full set (sword, shield, armour, jewellery, pack) at one level. */
	UFUNCTION(Exec) void DelveGear(int32 Level);
	/** Spawn a boss in your room: DelveBoss 37, or DelveBoss -1 for a random one. */
	UFUNCTION(Exec) void DelveBoss(int32 BossId);
	/** Spawn monsters in your room: DelveSpawn Skeleton 3 (add "elite" for a champion: DelveSpawn Golem 1 elite). */
	UFUNCTION(Exec) void DelveSpawn(const FString& Name, int32 Count, const FString& Elite);
	/** Kill every monster on the floor (with their loot). */
	UFUNCTION(Exec) void DelveKill();
	/** Drop an echo item at your feet, at your deepest floor's level. */
	UFUNCTION(Exec) void DelveEcho();
	/** The next floor surely holds a fallen delver's remains. */
	UFUNCTION(Exec) void DelveFallen();
	/** Show every room on the map. */
	UFUNCTION(Exec) void DelveReveal();
	/** FPS, frame time, actors, live effects, visible rooms and triangles on screen. */
	UFUNCTION(Exec) void DelveStats();
	/** Slow motion or fast forward: DelveSpeed 0.25 ... 4. */
	UFUNCTION(Exec) void DelveSpeed(float Scale);
	/** Draw the room you're in as the monsters see it: walkable area, props, openings, spawn spots, routes, pack slots. */
	UFUNCTION(Exec) void DelveShowNav();
	/** Draw every room's outline, doorway and number. */
	UFUNCTION(Exec) void DelveShowRooms();
	/** Check this floor (shapes, doorways, reachability, gates, light, keys) and log any problems. */
	UFUNCTION(Exec) void DelveSelfTest();

	bool IsDebugStatsOn() const { return bDebugStats; }
	bool IsMapRevealed() const { return bDebugReveal; }

	/** The full-screen dungeon map (toggled with the Map key). */
	bool IsMapOpen() const { return bMapOpen && !bInTown && !bDead && !IsMenuOpen(); }
	/** Real time when the current menu opened (the run summary counts its numbers up from it). */
	float GetMenuOpenTime() const { return MenuOpenRealTime; }
	void AddMessage(const FString& Text, const FLinearColor& Color = FLinearColor::White);

	/** Degrees per unit of mouse movement. */
	UPROPERTY(EditAnywhere, Category = "Dungeon|Controls")
	float LookSensitivity = 2.0f;

protected:
	virtual void BeginPlay() override;

private:
	// Input and movement
	void HandleLook(APlayerController* PC);
	void HandleMovement(APlayerController* PC, float DeltaSeconds, float Now);
	void HandleActions(APlayerController* PC, float Now);
	// Lock-on (DungeonCharacterLockOn.cpp)
	void ToggleLockOn(APlayerController* PC);
	/** Lets go of a target that died, left the room or got too far (switching to the next foe if one died). */
	void UpdateLockOn(APlayerController* PC);
	/** Steers the camera onto the locked target and switches target on a mouse or stick flick. */
	void SteerLockOn(APlayerController* PC, float MouseYaw, float StickX, float DeltaSeconds);
	/** The foes that can be locked: alive and in the room you're in. Out and Enemies line up. */
	void GatherLockCandidates(TArray<ADungeonEnemy*>& Enemies, TArray<DelveLockOn::FCandidate>& Out) const;
	void ReleaseLock();
	void HandleMenuInput(APlayerController* PC);
	void HandleInventoryInput(APlayerController* PC);
	void HandleBankInput(APlayerController* PC);
	void HandleShopInput(APlayerController* PC);
	void HandleForgeInput(APlayerController* PC);
	void HandleBenchInput(APlayerController* PC);
	/** The item in a cell of the anvil's or bench's panels, or null. */
	FItemData* ItemInCell(int32 Panel, int32 Cell);
	const FItemData* ItemInCell(int32 Panel, int32 Cell) const;
	/** After a change to worn gear: stats, the pack's size and the look (as tempering does). */
	void WornGearChanged();
	void MoveShopCursor(int32 DX, int32 DY);
	void MoveForgeCursor(int32 DX, int32 DY);
	FItemData* GetForgeSelectionMutable();
	bool SpendGold(int32 Cost);
	void ReceiveSaleGold(int32 Amount);
	bool BuyDraught();
	void SellAllPlain();
	bool SellPackItem(int32 Index);
	bool TemperItem(FItemData& Item, bool bWorn);
	/** Moves a grid cursor; returns -1 / +1 if it tried to leave the grid to the left / right. */
	static int32 MoveGridCursor(int32& Index, int32 Cells, int32 Cols, int32 DX, int32 DY);
	/** Pick up an item to move it, or put the held item down (swapping with whatever is there). */
	void GrabOrPlace(int32 Container, int32 Index);
	TArray<FItemData>& ContainerArray(int32 Container) { return Container == 0 ? Pack : Bank; }
	void MoveInventoryCursor(int32 DX, int32 DY);
	void ConfirmMenuEntry(const FMenuEntry& Entry);
	FVector GetMoveInput(APlayerController* PC) const;

	// Combat internals
	void UpdateAttack(float DeltaSeconds, float Now);
	void ApplyMeleeHits();
	void UpdateRoll(float Now);
	void UpdateStamina(float DeltaSeconds, float Now);
	void UpdateStatuses(float DeltaSeconds, float Now);
	void UpdateVisuals(float DeltaSeconds, float Now);
	void UpdateInteractTarget();
	bool SpendStamina(float Amount, float Now);
	void StartAttack(bool bHeavy, float Now);
	void StartRoll(APlayerController* PC, float Now);
	void DrinkDraught(float Now);
	void Interact();
	void StaggerSelf(float Duration, float Now);
	void ApplyElement(EElement Element, float Damage, float Now, EElementCombo Combo = EElementCombo::None);
	/** What you are carrying, for element reactions. */
	DelveElements::FTargetState GetElementState() const;
	void ShowCombo(EElementCombo Combo, const FVector& Where);
	bool HasWard(EElement Element) const;
	void Heal(float Amount);
	void Die();

	// Inventory internals
	EGearSlot TargetSlotFor(const FItemData& Item) const;
	bool EquipItem(FItemData Item, int32 FromPackIndex);
	bool UnequipSlot(EGearSlot Slot);
	void DropFromPack(int32 PackIndex);
	void SortContainer(TArray<FItemData>& Items, int32 Capacity);
	void SortPack() { SortContainer(Pack, Stats.PackCapacity); }
	static int32 FindFreeSlot(const TArray<FItemData>& Items, int32 Capacity);
	int32 AddToPack(const FItemData& Item);
	/** Resizes the pack grid to the current capacity, packing items down if it shrank. */
	void FitPackToCapacity();
	void EnsureBankSize();
	bool PickUpGear(ADungeonPickup* Pickup);
	void RecalcStats();
	void ClampVitals();
	void RefreshGearVisuals();
	/** Shows the second weapon set on your back. */
	void RefreshBackGear(bool bBackpack);
	/** Points an arm (hanging from its shoulder) at a target and returns where its hand ends up. */
	FVector AimArm(FName Slot, const FVector& Target);
	void SwingLimb(FName Slot, float Pitch);
	void SaveIfInTown();

	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<USpringArmComponent> SpringArm;

	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<UCameraComponent> Camera;

	/** Everything visible hangs off this, so the dodge roll can tumble the whole body. */
	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<USceneComponent> VisualRoot;

	/** Torso, head, arms, weapon and shield hang off this (legs don't), so the body can twist and lean at the hips. */
	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<USceneComponent> UpperBody;

	/** The draught you're drinking, held in the left hand for a moment. */
	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<USceneComponent> DrinkPivot;

	UPROPERTY()
	FDelveRig DrinkRig;

	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<USceneComponent> WeaponPivot;

	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<USceneComponent> ShieldPivot;

	/** The adventurer's body, the armour worn on it, and the held weapon and shield (built from the model library). */
	UPROPERTY()
	FDelveRig BodyRig;

	UPROPERTY()
	FDelveRig GearRig;

	UPROPERTY()
	FDelveRig WeaponRig;

	UPROPERTY()
	FDelveRig ShieldRig;

	/** The second weapon set, carried on the back: the weapon slung across it, a shield over it. */
	UPROPERTY()
	TObjectPtr<USceneComponent> BackWeaponPivot;

	UPROPERTY()
	TObjectPtr<USceneComponent> BackShieldPivot;

	UPROPERTY()
	FDelveRig BackWeaponRig;

	UPROPERTY()
	FDelveRig BackShieldRig;

	float WalkPhase = 0.f;

	// Animation state (see UpdateVisuals).
	float SprintBlend = 0.f;
	float BankRoll = 0.f;
	float PrevYaw = 0.f;
	float LandTime = -10.f;
	float DrinkStart = -10.f;
	float DeathTime = -10.f;
	float LastBlockTime = -10.f;
	float WeaponLength = 100.f;
	FVector LastHurtDirection = FVector(-1.f, 0.f, 0.f);
	FVector LastTrailTip = FVector::ZeroVector;
	bool bHadTrailTip = false;
	FString LastHurtBy;
	bool bRollDodgeCounted = false;
	bool bMapOpen = false;
	bool bDebugGod = false;
	bool bDebugStamina = false;
	bool bDebugStats = false;
	bool bDebugReveal = false;
	void DebugSay(const FString& Text);
	float MenuOpenRealTime = 0.f;

	// Inventory
	UPROPERTY(VisibleInstanceOnly, Category = "Dungeon")
	TArray<FItemData> Equipped;
	/** The other weapon set, carried on your back: main hand, off hand. */
	UPROPERTY(VisibleInstanceOnly, Category = "Dungeon")
	TArray<FItemData> SecondSet;
	float SwapUntil = 0.f;

	UPROPERTY(VisibleInstanceOnly, Category = "Dungeon")
	TArray<FItemData> Pack;

	/** Town storage. Fixed-size grid like the pack. */
	UPROPERTY(VisibleInstanceOnly, Category = "Dungeon")
	TArray<FItemData> Bank;

	UPROPERTY(VisibleInstanceOnly, Category = "Dungeon")
	int32 Gold = 0;

	UPROPERTY(VisibleInstanceOnly, Category = "Dungeon")
	int32 HaulGold = 0;

	/** The Enchanter's Bench: tools brought home, tools carried, and tools dropped on this floor and not yet picked up. */
	int32 BenchPieces = 0;
	int32 HaulPieces = 0;
	int32 FloorPieces = 0;
	int32 BenchMode = 0;
	int32 BenchLine = 0;
	int32 BenchDonorPanel = INDEX_NONE;
	int32 BenchDonorCell = INDEX_NONE;

	UPROPERTY(VisibleInstanceOnly, Category = "Dungeon")
	int32 Draughts = 2;

	UPROPERTY(VisibleInstanceOnly, Category = "Dungeon")
	TArray<int32> Keys;

	UPROPERTY(VisibleInstanceOnly, Category = "Dungeon")
	float Health = 100.f;

	UPROPERTY(VisibleInstanceOnly, Category = "Dungeon")
	float Stamina = 100.f;

	TArray<FDungeonMessage> Messages;
	TWeakObjectPtr<ADungeonDoor> InteractDoor;
	TWeakObjectPtr<ADungeonInteractable> InteractThing;
	TWeakObjectPtr<ADungeonPickup> InteractPickup;

	// Lock-on
	TWeakObjectPtr<ADungeonEnemy> LockTarget;
	/** Set while locked, so a target destroyed mid-frame is noticed (its weak pointer just goes null). */
	bool bLockedOn = false;
	DelveLockOn::FFlick LockFlick;

	// Inventory cursor
	int32 InvPanel = 1;
	int32 InvEquipCell = 7;   // body
	int32 InvPackIndex = 0;
	int32 MenuCell = 0;       // shop ware row, or second-set cell at the anvil

	// Bank cursor
	int32 BankPanel = 0;
	int32 BankPackIndex = 0;
	int32 BankIndex = 0;

	// Item picked up for rearranging
	int32 HeldContainer = INDEX_NONE;
	int32 HeldIndex = INDEX_NONE;

	// Menus
	EDelveMenu ActiveMenu = EDelveMenu::None;
	int32 MenuIndex = 0;

	FPlayerStats Stats;
	FVector WeaponBaseLocation = FVector(5.f, 42.f, 30.f);

	// Attacking
	FMeleeAttackSpec ActiveSpec = {};
	bool bHeavyAttack = false;
	TArray<AActor*> HitThisSwing; // compared by address only
	int32 ActiveHitWindow = INDEX_NONE;
	bool bImpactShown = false;
	FVector LungeDirection = FVector::ForwardVector;

	/** The bound controls and options (owned by the game mode). */
	const FDelveSettings& GetSettingsRef() const;
	/** A menu input from the keyboard or the gamepad. */
	bool MenuPressed(const APlayerController* PC, EMenuInput Input) const;
	void HandleKeyCapture(APlayerController* PC);
	void SetGamePaused(bool bPaused);
	int32 ControlColumn = 0;
	bool bCapturingKey = false;
	bool bCaptureArmed = false;
	float StepSign = 1.f;
	bool bWasFalling = false;
	float NextDigSound = 0.f;

	void UpdateDig(float Now);
	void CancelDig(const TCHAR* Reason);
	TWeakObjectPtr<ADungeonInteractable> DigTarget;
	float DigStart = 0.f;
	FVector DigStartLocation = FVector::ZeroVector;
	static constexpr float DigDuration = 3.f;
	int32 ComboIndex = 0;
	float AttackStart = 0.f;
	float LastAttackEnd = -10.f;
	bool bAttacking = false;
	bool bQueuedLight = false;

	// Defending
	float BlockStartTime = 0.f;
	bool bBlocking = false;
	bool bWantsBlock = false;
	float ShieldBlend = 0.f;

	// Dodge roll
	FVector RollDirection = FVector::ForwardVector;
	float RollStart = 0.f;
	bool bRolling = false;

	// Stagger (guard break / heavy hit)
	float StaggerEnd = 0.f;
	bool bStaggered = false;

	// Statuses, healing and blessings
	float StatusUntil[static_cast<int32>(EPlayerStatus::Count)] = {}; // indexed by EPlayerStatus
	float FreezeAgainAt = 0.f;   // thawed recently: can't be frozen again yet
	float BurnDps = 0.f;
	float PoisonDps = 0.f;
	float BleedDps = 0.f;
	TWeakObjectPtr<ADungeonEnemy> Leech;
	float HealPool = 0.f;
	float DraughtReadyTime = 0.f;
	EBlessing Blessing = EBlessing::None;

	float LastStaminaUse = -10.f;
	float LastStaminaFailTime = -10.f;
	float LastHurtTime = -10.f;
	float LastParryTime = -10.f;
	float InvulnerableUntil = 0.f;
	bool bSprinting = false;
	bool bDead = false;
	bool bInTown = true;
};
