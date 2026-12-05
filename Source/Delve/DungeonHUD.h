#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Async/Async.h"
#include "DelveIcons.h"
#include "DungeonHUD.generated.h"

class UTexture2D;

class ADungeonCharacter;
class ADungeonGameMode;
class ADungeonGenerator;
class UFont;
struct FItemData;

/**
 * Canvas-drawn HUD: health/stamina/statuses bottom-left, gear and gold top-left, minimap
 * top-right (dungeon only), boss bar top-centre, floating labels, prompts, messages, and the
 * town/inventory menus.
 */
UCLASS()
class DELVE_API ADungeonHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawScreenEffects(ADungeonCharacter* Player, float S);
	void DrawWorldLabels(ADungeonCharacter* Player, float S);
	void DrawDamageNumbers(ADungeonGameMode* GM, float S);
	void DrawVitals(ADungeonCharacter* Player, float S);
	void DrawInfoPanel(ADungeonCharacter* Player, ADungeonGameMode* GM, float S);
	void DrawMinimap(ADungeonGenerator* Generator, ADungeonCharacter* Player, ADungeonGameMode* GM, float S);
	void DrawFullMap(ADungeonGenerator* Generator, ADungeonCharacter* Player, ADungeonGameMode* GM, float S);
	/** Draws the known rooms, doors, points of interest and the player into Area, centred on CenterGrid. */
	void DrawMapView(ADungeonGenerator* Generator, ADungeonCharacter* Player, const FBox2f& Area, float Cell, const FVector2f& CenterGrid, bool bFull, float S);
	void DrawRunSummary(ADungeonCharacter* Player, ADungeonGameMode* GM, float S);
	void DrawDebugStats(ADungeonGameMode* GM, float S);
	/** A key's silhouette, Length pixels long, centred at Center (clipped to Clip if given). */
	void DrawKeyIcon(const FVector2f& Center, float Length, int32 KeyIndex, const FLinearColor& Color, const FBox2f* Clip = nullptr);
	void DrawClippedTriangle(const FVector2f& A, const FVector2f& B, const FVector2f& C, const FLinearColor& Color, const FBox2f& Clip);
	void DrawClippedLine(const FVector2f& A, const FVector2f& B, float Thickness, const FLinearColor& Color, const FBox2f& Clip);
	void DrawTriangle(const FVector2f& A, const FVector2f& B, const FVector2f& C, const FLinearColor& Color);
	void DrawBossBar(ADungeonGameMode* GM, float S);
	void DrawPromptAndMessages(ADungeonCharacter* Player, float S);
	void DrawCenterText(ADungeonCharacter* Player, ADungeonGameMode* GM, float S);
	void DrawMenu(ADungeonCharacter* Player, float S);
	void DrawInventory(ADungeonCharacter* Player, float S);
	void DrawBank(ADungeonCharacter* Player, float S);
	/** Osk in town and the wandering trader: wares on the left, your pack to sell from. */
	void DrawShop(ADungeonCharacter* Player, float S);
	/** Hadda's anvil: pick anything you own to temper, with a before-and-after. */
	void DrawForge(ADungeonCharacter* Player, float S);
	/** The anvil's and the bench's left side: worn gear, the second set under it, and the pack. Mark (panel, cell) is
	 *  outlined like an item picked up (the bench's chosen donor). Returns the top of the panels; OutDX/OutDW: the
	 *  side panel's left edge and width. */
	float DrawGearPanels(ADungeonCharacter* Player, float X, float Y, float W, float H, float S, int32 MarkPanel, int32 MarkCell, float& OutDX, float& OutDW);
	void DrawEnchanter(ADungeonCharacter* Player, float S);
	void DrawPanelFrame(ADungeonCharacter* Player, float X, float Y, float W, float H, float S);
	/** Draws a scrolling grid of item cells; returns nothing, highlights cursor and held item. */
	void DrawItemGrid(ADungeonCharacter* Player, const TArray<FItemData>& Items, int32 Capacity, int32 Container, int32 Cursor, bool bFocused, float X, float Y, int32 VisibleRows, float S, int32 MarkIndex = INDEX_NONE);
	void DrawItemCell(const FItemData* Item, const FString& EmptyLabel, float X, float Y, float W, float H, bool bSelected, bool bDimmed, float S, bool bHeld = false);
	void DrawItemDetails(ADungeonCharacter* Player, const FItemData& Item, float X, float Y, float W, float S);

	void DrawBar(float X, float Y, float W, float H, float Pct, const FLinearColor& Fill);
	/** Text with a drop shadow. While TextFitRight is set, text that would run past it is shrunk to fit (never cut off). */
	void DrawShadowText(const FString& Text, const FLinearColor& Color, float X, float Y, UFont* Font, float Scale);
	/** Text shrunk (if need be) to fit MaxWidth, without a shadow: for inside item cells. */
	void DrawFittedText(const FString& Text, const FLinearColor& Color, float X, float Y, UFont* Font, float Scale, float MaxWidth, bool bCentred = false);
	/** An item's picture (DelveIcons), fitted into the square of side Size at X, Y. */
	void DrawItemIcon(const FItemData& Item, float X, float Y, float Size, bool bDimmed);
	void DrawCenteredText(const FString& Text, const FLinearColor& Color, float CenterX, float Y, UFont* Font, float Scale);

	/** The minimap scrolls smoothly after the player. */
	FVector2f MinimapCenter = FVector2f(0.f, 0.f);
	bool bMinimapCentered = false;

	// Debug overlay samples.
	/** Right-hand limit for DrawShadowText on menu screens (0: no limit). */
	float TextFitRight = 0.f;
	/** Item icons already painted, by item type, tier, enchantment and size. */
	UPROPERTY(Transient)
	TMap<int64, TObjectPtr<UTexture2D>> IconTextures;
	/** Icons being painted on worker threads (opening a full pack never stalls the game). */
	TMap<int64, TFuture<TArray<uint8>>> PendingIcons;
	/** Icon textures made this frame (a few per frame: uploading them has a cost too). */
	int32 IconsPaintedThisFrame = 0;
	UTexture2D* GetIconTexture(const FItemData& Item, int32 Size);
	float SmoothedFrameTime = 0.f;
	float WorstFrameTime = 0.f;
	float NextStatsSample = 0.f;
	int32 StatActors = 0;
	int32 StatEnemies = 0;
	int32 StatModelMeshes = 0;
	int32 StatModelTris = 0;
};
