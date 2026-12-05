#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "InputCoreTypes.h"
#include "DelveSettings.generated.h"

class APlayerController;

/** Everything the player can rebind. Each has two keyboard/mouse keys and one gamepad button. */
UENUM()
enum class EDelveAction : uint8
{
	MoveForward, MoveBack, MoveLeft, MoveRight,
	Sprint, Jump, Dodge, LightAttack, HeavyAttack, Block,
	Interact, Drink, Inventory, Pause, Map, SwapWeapons, LockOn,
	Num UMETA(Hidden)
};

/** Fixed menu controls (keyboard and gamepad both work everywhere). */
enum class EMenuInput : uint8
{
	Up, Down, Left, Right, Confirm, Back, Grab, Drop, Sort, Alt, SwapSet
};

/** Options the player can change in the settings menu. */
enum class ESettingId : uint8
{
	MouseSensitivity, GamepadSensitivity, InvertY, FieldOfView,
	MasterVolume, SfxVolume, MusicVolume, AmbienceVolume, DamageNumbers, MinimapSize,
	GraphicsQuality, FrameRateCap, VSync, DynamicResolution, RenderScale, EffectsDetail,
	Num
};

/** Live settings and key bindings. */
struct FDelveSettings
{
	static constexpr int32 NumColumns = 3;   // key, alternate key, gamepad
	static constexpr int32 GamepadColumn = 2;

	float MouseSensitivity = 1.f;
	float GamepadSensitivity = 1.f;
	bool bInvertY = false;
	float FieldOfView = 85.f;
	float MasterVolume = 0.8f;
	float SfxVolume = 1.f;
	float MusicVolume = 0.55f;
	float AmbienceVolume = 0.6f;
	bool bDamageNumbers = true;
	/** 0 = off, 1 = small, 2 = normal, 3 = large. */
	int32 MinimapSize = 2;

	// Graphics.
	/** Engine scalability preset: 0 = low, 1 = medium, 2 = high, 3 = epic. */
	int32 GraphicsQuality = 2;
	/** Index into FrameRateCaps(); the last entry is unlimited. */
	int32 FrameRateCapIndex = 7;
	bool bVSync = true;
	/** Lower the render resolution for a moment when a frame would miss the frame cap, so motion stays smooth. */
	bool bDynamicResolution = true;
	/** Percentage of screen resolution the 3D scene renders at (50-100). */
	int32 RenderScale = 100;
	/** How much hit debris and trails to spawn: 0 = low, 1 = medium, 2 = high. */
	int32 EffectsDetail = 2;

	static constexpr int32 NumFrameRateCaps = 8;
	/** Frames per second for each cap option; 0 means unlimited. */
	static int32 FrameRateCap(int32 Index);
	/**
	 * The quality preset for a machine, from Unreal's hardware benchmark (performance indices: 100 is
	 * a typical gaming PC of the benchmark's era). The GPU decides it, a weak CPU can pull it down a step.
	 * Negative scores (the benchmark couldn't run) give High.
	 */
	static int32 QualityForBenchmark(float CpuIndex, float GpuIndex);
	/** Multiplier on debris counts for the effects-detail setting. */
	float EffectsScale() const { return EffectsDetail == 0 ? 0.35f : EffectsDetail == 1 ? 0.65f : 1.f; }

	FKey Bindings[static_cast<int32>(EDelveAction::Num)][NumColumns];

	FDelveSettings() { ResetControls(); }
	void ResetControls();
	void ResetOptions();
	const FKey& Key(EDelveAction Action, int32 Column) const { return Bindings[static_cast<int32>(Action)][Column]; }

	static FKey DefaultKey(EDelveAction Action, int32 Column);
	static FString ActionName(EDelveAction Action);

	// Settings menu helpers.
	static FString SettingName(ESettingId Id);
	FString SettingValueText(ESettingId Id) const;
	/** Steps a setting left (-1) or right (+1); toggles flip either way. */
	void AdjustSetting(ESettingId Id, int32 Direction);
};

/** Saved separately from the profile so settings survive a fresh character. */
UCLASS()
class DELVE_API UDelveSettingsSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Version = 1;
	UPROPERTY() float MouseSensitivity = 1.f;
	UPROPERTY() float GamepadSensitivity = 1.f;
	UPROPERTY() bool bInvertY = false;
	UPROPERTY() float FieldOfView = 85.f;
	UPROPERTY() float MasterVolume = 0.8f;
	UPROPERTY() float SfxVolume = 1.f;
	UPROPERTY() float MusicVolume = 0.55f;
	UPROPERTY() float AmbienceVolume = 0.6f;
	UPROPERTY() bool bDamageNumbers = true;
	UPROPERTY() int32 MinimapSize = 2;
	UPROPERTY() int32 GraphicsQuality = 2;
	UPROPERTY() int32 FrameRateCapIndex = 7;
	UPROPERTY() bool bVSync = true;
	UPROPERTY() bool bDynamicResolution = true;
	UPROPERTY() int32 RenderScale = 100;
	UPROPERTY() int32 EffectsDetail = 2;
	/** Action-major, three columns per action; key names (empty = unbound). */
	UPROPERTY() TArray<FString> Bindings;

	void From(const FDelveSettings& Settings);
	void To(FDelveSettings& Settings) const;
};

namespace DelveInput
{
	bool IsDown(const APlayerController* PC, const FDelveSettings& Settings, EDelveAction Action);
	bool WasPressed(const APlayerController* PC, const FDelveSettings& Settings, EDelveAction Action);
	/** Forward (X) and right (Y) from the bound keys and the left stick, clamped to length 1. */
	FVector2D MoveAxis(const APlayerController* PC, const FDelveSettings& Settings);
	/** Right stick, with a dead zone. */
	FVector2D LookAxis(const APlayerController* PC);
	/** Keyboard keys that a menu input always accepts (menus also take the gamepad). */
	bool MenuKeyPressed(const APlayerController* PC, EMenuInput Input);
	bool MenuPadPressed(const APlayerController* PC, EMenuInput Input);
	/** Whether a key belongs in a column (gamepad keys only in the gamepad column). */
	bool IsBindable(const FKey& Key, int32 Column);
	/** The first bindable key pressed this frame for the column, if any. */
	bool CaptureKey(const APlayerController* PC, int32 Column, FKey& OutKey);
	FString KeyName(const FKey& Key);
	/** A short hint like "E" or "LMB" for prompts. */
	FString Hint(const FDelveSettings& Settings, EDelveAction Action);
	/** The controls reminder along the bottom of the screen, from the current bindings. */
	FString ControlsLine(const FDelveSettings& Settings, bool bInTown);
}
