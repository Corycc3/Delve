#include "DelveSettings.h"
#include "GameFramework/PlayerController.h"

namespace
{
	constexpr int32 NumActions = static_cast<int32>(EDelveAction::Num);
}

// =============================================================================================
// Defaults

FKey FDelveSettings::DefaultKey(EDelveAction Action, int32 Column)
{
	switch (Action)
	{
	case EDelveAction::MoveForward: return Column == 0 ? EKeys::W : Column == 1 ? EKeys::Up : FKey();
	case EDelveAction::MoveBack:    return Column == 0 ? EKeys::S : Column == 1 ? EKeys::Down : FKey();
	case EDelveAction::MoveLeft:    return Column == 0 ? EKeys::A : Column == 1 ? EKeys::Left : FKey();
	case EDelveAction::MoveRight:   return Column == 0 ? EKeys::D : Column == 1 ? EKeys::Right : FKey();
	case EDelveAction::Sprint:      return Column == 0 ? EKeys::LeftShift : Column == 1 ? FKey() : EKeys::Gamepad_LeftThumbstick;
	case EDelveAction::Jump:        return Column == 0 ? EKeys::SpaceBar : Column == 1 ? FKey() : EKeys::Gamepad_FaceButton_Bottom;
	case EDelveAction::Dodge:       return Column == 0 ? EKeys::LeftAlt : Column == 1 ? FKey() : EKeys::Gamepad_FaceButton_Right;
	case EDelveAction::LightAttack: return Column == 0 ? EKeys::LeftMouseButton : Column == 1 ? FKey() : EKeys::Gamepad_RightShoulder;
	case EDelveAction::HeavyAttack: return Column == 0 ? EKeys::MiddleMouseButton : Column == 1 ? EKeys::F : EKeys::Gamepad_RightTrigger;
	case EDelveAction::Block:       return Column == 0 ? EKeys::RightMouseButton : Column == 1 ? FKey() : EKeys::Gamepad_LeftTrigger;
	case EDelveAction::Interact:    return Column == 0 ? EKeys::E : Column == 1 ? FKey() : EKeys::Gamepad_FaceButton_Left;
	case EDelveAction::Drink:       return Column == 0 ? EKeys::Q : Column == 1 ? FKey() : EKeys::Gamepad_FaceButton_Top;
	case EDelveAction::Inventory:   return Column == 0 ? EKeys::I : Column == 1 ? FKey() : EKeys::Gamepad_Special_Left;
	case EDelveAction::Pause:       return Column == 0 ? EKeys::Escape : Column == 1 ? EKeys::P : EKeys::Gamepad_Special_Right;
	case EDelveAction::Map:         return Column == 0 ? EKeys::M : Column == 1 ? EKeys::Tab : EKeys::Gamepad_DPad_Up;
	case EDelveAction::SwapWeapons: return Column == 0 ? EKeys::C : Column == 1 ? FKey() : EKeys::Gamepad_DPad_Right;
	case EDelveAction::LockOn:      return Column == 0 ? EKeys::R : Column == 1 ? FKey() : EKeys::Gamepad_RightThumbstick;
	default:                        return FKey();
	}
}

FString FDelveSettings::ActionName(EDelveAction Action)
{
	switch (Action)
	{
	case EDelveAction::MoveForward: return TEXT("Move forward");
	case EDelveAction::MoveBack:    return TEXT("Move back");
	case EDelveAction::MoveLeft:    return TEXT("Move left");
	case EDelveAction::MoveRight:   return TEXT("Move right");
	case EDelveAction::Sprint:      return TEXT("Sprint");
	case EDelveAction::Jump:        return TEXT("Jump");
	case EDelveAction::Dodge:       return TEXT("Dodge roll");
	case EDelveAction::LightAttack: return TEXT("Light attack");
	case EDelveAction::HeavyAttack: return TEXT("Heavy attack");
	case EDelveAction::Block:       return TEXT("Block / parry");
	case EDelveAction::Interact:    return TEXT("Interact");
	case EDelveAction::Drink:       return TEXT("Drink draught");
	case EDelveAction::Inventory:   return TEXT("Inventory");
	case EDelveAction::Pause:       return TEXT("Pause");
	case EDelveAction::Map:         return TEXT("Dungeon map");
	case EDelveAction::SwapWeapons: return TEXT("Switch weapon set");
	case EDelveAction::LockOn:      return TEXT("Lock on to target");
	default:                        return FString();
	}
}

void FDelveSettings::ResetControls()
{
	for (int32 a = 0; a < NumActions; ++a)
	{
		for (int32 c = 0; c < NumColumns; ++c)
		{
			Bindings[a][c] = DefaultKey(static_cast<EDelveAction>(a), c);
		}
	}
}

void FDelveSettings::ResetOptions()
{
	const FDelveSettings Defaults;
	MouseSensitivity = Defaults.MouseSensitivity;
	GamepadSensitivity = Defaults.GamepadSensitivity;
	bInvertY = Defaults.bInvertY;
	FieldOfView = Defaults.FieldOfView;
	MasterVolume = Defaults.MasterVolume;
	SfxVolume = Defaults.SfxVolume;
	MusicVolume = Defaults.MusicVolume;
	AmbienceVolume = Defaults.AmbienceVolume;
	bDamageNumbers = Defaults.bDamageNumbers;
	MinimapSize = Defaults.MinimapSize;
	GraphicsQuality = Defaults.GraphicsQuality;
	FrameRateCapIndex = Defaults.FrameRateCapIndex;
	bVSync = Defaults.bVSync;
	bDynamicResolution = Defaults.bDynamicResolution;
	RenderScale = Defaults.RenderScale;
	EffectsDetail = Defaults.EffectsDetail;
}

int32 FDelveSettings::FrameRateCap(int32 Index)
{
	static const int32 Caps[NumFrameRateCaps] = { 30, 60, 90, 120, 144, 165, 240, 0 };
	return Caps[FMath::Clamp(Index, 0, NumFrameRateCaps - 1)];
}

int32 FDelveSettings::QualityForBenchmark(float CpuIndex, float GpuIndex)
{
	if (GpuIndex < 0.f)
	{
		return 2;
	}
	// Roughly the engine's own thresholds for its shadow and global illumination groups.
	int32 Quality = GpuIndex < 50.f ? 0 : GpuIndex < 70.f ? 1 : GpuIndex < 90.f ? 2 : 3;
	if (CpuIndex >= 0.f && CpuIndex < 50.f)
	{
		Quality = FMath::Max(0, Quality - 1);   // lots of monsters and lights: a weak CPU still struggles
	}
	return Quality;
}

// =============================================================================================
// Settings menu

FString FDelveSettings::SettingName(ESettingId Id)
{
	switch (Id)
	{
	case ESettingId::MouseSensitivity:   return TEXT("Mouse sensitivity");
	case ESettingId::GamepadSensitivity: return TEXT("Controller look speed");
	case ESettingId::InvertY:            return TEXT("Invert vertical look");
	case ESettingId::FieldOfView:        return TEXT("Field of view");
	case ESettingId::MasterVolume:       return TEXT("Master volume");
	case ESettingId::SfxVolume:          return TEXT("Effects volume");
	case ESettingId::MusicVolume:        return TEXT("Music volume");
	case ESettingId::AmbienceVolume:     return TEXT("Ambience volume");
	case ESettingId::DamageNumbers:      return TEXT("Damage numbers");
	case ESettingId::MinimapSize:        return TEXT("Minimap");
	case ESettingId::GraphicsQuality:    return TEXT("Graphics quality");
	case ESettingId::FrameRateCap:       return TEXT("Frame rate cap");
	case ESettingId::VSync:              return TEXT("VSync");
	case ESettingId::DynamicResolution:  return TEXT("Dynamic resolution");
	case ESettingId::RenderScale:        return TEXT("Render scale");
	case ESettingId::EffectsDetail:      return TEXT("Effects detail");
	default:                             return FString();
	}
}

FString FDelveSettings::SettingValueText(ESettingId Id) const
{
	auto Percent = [](float V) { return FString::Printf(TEXT("<  %d%%  >"), FMath::RoundToInt(V * 100.f)); };
	switch (Id)
	{
	case ESettingId::MouseSensitivity:   return FString::Printf(TEXT("<  %.1f  >"), MouseSensitivity);
	case ESettingId::GamepadSensitivity: return FString::Printf(TEXT("<  %.1f  >"), GamepadSensitivity);
	case ESettingId::InvertY:            return bInvertY ? TEXT("<  On  >") : TEXT("<  Off  >");
	case ESettingId::FieldOfView:        return FString::Printf(TEXT("<  %d  >"), FMath::RoundToInt(FieldOfView));
	case ESettingId::MasterVolume:       return Percent(MasterVolume);
	case ESettingId::SfxVolume:          return Percent(SfxVolume);
	case ESettingId::MusicVolume:        return Percent(MusicVolume);
	case ESettingId::AmbienceVolume:     return Percent(AmbienceVolume);
	case ESettingId::DamageNumbers:      return bDamageNumbers ? TEXT("<  On  >") : TEXT("<  Off  >");
	case ESettingId::MinimapSize:
	{
		static const TCHAR* const Sizes[] = { TEXT("Off"), TEXT("Small"), TEXT("Normal"), TEXT("Large") };
		return FString::Printf(TEXT("<  %s  >"), Sizes[FMath::Clamp(MinimapSize, 0, 3)]);
	}
	case ESettingId::GraphicsQuality:
	{
		static const TCHAR* const Levels[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic") };
		return FString::Printf(TEXT("<  %s  >"), Levels[FMath::Clamp(GraphicsQuality, 0, 3)]);
	}
	case ESettingId::FrameRateCap:
	{
		const int32 Cap = FrameRateCap(FrameRateCapIndex);
		return Cap > 0 ? FString::Printf(TEXT("<  %d fps  >"), Cap) : FString(TEXT("<  Unlimited  >"));
	}
	case ESettingId::VSync:              return bVSync ? TEXT("<  On  >") : TEXT("<  Off  >");
	case ESettingId::DynamicResolution:  return bDynamicResolution ? TEXT("<  On  >") : TEXT("<  Off  >");
	case ESettingId::RenderScale:        return FString::Printf(TEXT("<  %d%%  >"), RenderScale);
	case ESettingId::EffectsDetail:
	{
		static const TCHAR* const Levels[] = { TEXT("Low"), TEXT("Medium"), TEXT("High") };
		return FString::Printf(TEXT("<  %s  >"), Levels[FMath::Clamp(EffectsDetail, 0, 2)]);
	}
	default:                             return FString();
	}
}

void FDelveSettings::AdjustSetting(ESettingId Id, int32 Direction)
{
	const float D = static_cast<float>(FMath::Clamp(Direction, -1, 1));
	switch (Id)
	{
	case ESettingId::MouseSensitivity:   MouseSensitivity = FMath::Clamp(MouseSensitivity + 0.1f * D, 0.1f, 4.f); break;
	case ESettingId::GamepadSensitivity: GamepadSensitivity = FMath::Clamp(GamepadSensitivity + 0.1f * D, 0.2f, 3.f); break;
	case ESettingId::InvertY:            bInvertY = !bInvertY; break;
	case ESettingId::FieldOfView:        FieldOfView = FMath::Clamp(FieldOfView + 5.f * D, 60.f, 115.f); break;
	case ESettingId::MasterVolume:       MasterVolume = FMath::Clamp(MasterVolume + 0.05f * D, 0.f, 1.f); break;
	case ESettingId::SfxVolume:          SfxVolume = FMath::Clamp(SfxVolume + 0.05f * D, 0.f, 1.f); break;
	case ESettingId::MusicVolume:        MusicVolume = FMath::Clamp(MusicVolume + 0.05f * D, 0.f, 1.f); break;
	case ESettingId::AmbienceVolume:     AmbienceVolume = FMath::Clamp(AmbienceVolume + 0.05f * D, 0.f, 1.f); break;
	case ESettingId::DamageNumbers:      bDamageNumbers = !bDamageNumbers; break;
	case ESettingId::MinimapSize:        MinimapSize = (MinimapSize + FMath::Clamp(Direction, -1, 1) + 4) % 4; break;
	case ESettingId::GraphicsQuality:    GraphicsQuality = FMath::Clamp(GraphicsQuality + FMath::Clamp(Direction, -1, 1), 0, 3); break;
	case ESettingId::FrameRateCap:       FrameRateCapIndex = FMath::Clamp(FrameRateCapIndex + FMath::Clamp(Direction, -1, 1), 0, NumFrameRateCaps - 1); break;
	case ESettingId::VSync:              bVSync = !bVSync; break;
	case ESettingId::DynamicResolution:  bDynamicResolution = !bDynamicResolution; break;
	case ESettingId::RenderScale:        RenderScale = FMath::Clamp(RenderScale + 5 * FMath::Clamp(Direction, -1, 1), 50, 100); break;
	case ESettingId::EffectsDetail:      EffectsDetail = FMath::Clamp(EffectsDetail + FMath::Clamp(Direction, -1, 1), 0, 2); break;
	default: break;
	}
}

// =============================================================================================
// Saving

void UDelveSettingsSave::From(const FDelveSettings& S)
{
	MouseSensitivity = S.MouseSensitivity;
	GamepadSensitivity = S.GamepadSensitivity;
	bInvertY = S.bInvertY;
	FieldOfView = S.FieldOfView;
	MasterVolume = S.MasterVolume;
	SfxVolume = S.SfxVolume;
	MusicVolume = S.MusicVolume;
	AmbienceVolume = S.AmbienceVolume;
	bDamageNumbers = S.bDamageNumbers;
	MinimapSize = S.MinimapSize;
	GraphicsQuality = S.GraphicsQuality;
	FrameRateCapIndex = S.FrameRateCapIndex;
	bVSync = S.bVSync;
	bDynamicResolution = S.bDynamicResolution;
	RenderScale = S.RenderScale;
	EffectsDetail = S.EffectsDetail;
	Bindings.Reset();
	for (int32 a = 0; a < NumActions; ++a)
	{
		for (int32 c = 0; c < FDelveSettings::NumColumns; ++c)
		{
			const FKey& Key = S.Bindings[a][c];
			Bindings.Add(Key.IsValid() ? Key.GetFName().ToString() : FString());
		}
	}
}

void UDelveSettingsSave::To(FDelveSettings& S) const
{
	S.MouseSensitivity = MouseSensitivity;
	S.GamepadSensitivity = GamepadSensitivity;
	S.bInvertY = bInvertY;
	S.FieldOfView = FieldOfView;
	S.MasterVolume = MasterVolume;
	S.SfxVolume = SfxVolume;
	S.MusicVolume = MusicVolume;
	S.AmbienceVolume = AmbienceVolume;
	S.bDamageNumbers = bDamageNumbers;
	S.MinimapSize = FMath::Clamp(MinimapSize, 0, 3);
	S.GraphicsQuality = FMath::Clamp(GraphicsQuality, 0, 3);
	S.FrameRateCapIndex = FMath::Clamp(FrameRateCapIndex, 0, FDelveSettings::NumFrameRateCaps - 1);
	S.bVSync = bVSync;
	S.bDynamicResolution = bDynamicResolution;
	S.RenderScale = FMath::Clamp(RenderScale, 50, 100);
	S.EffectsDetail = FMath::Clamp(EffectsDetail, 0, 2);
	// Saves from older versions have fewer actions: load the ones they have, newer ones keep their defaults.
	if (Bindings.Num() > 0 && Bindings.Num() % FDelveSettings::NumColumns == 0)
	{
		const int32 SavedActions = FMath::Min(NumActions, Bindings.Num() / FDelveSettings::NumColumns);
		for (int32 a = 0; a < SavedActions; ++a)
		{
			for (int32 c = 0; c < FDelveSettings::NumColumns; ++c)
			{
				const FString& Name = Bindings[a * FDelveSettings::NumColumns + c];
				S.Bindings[a][c] = Name.IsEmpty() ? FKey() : FKey(FName(*Name));
			}
		}
	}
}

// =============================================================================================
// Input

namespace DelveInput
{
	bool IsDown(const APlayerController* PC, const FDelveSettings& Settings, EDelveAction Action)
	{
		for (int32 c = 0; c < FDelveSettings::NumColumns; ++c)
		{
			const FKey& Key = Settings.Key(Action, c);
			if (Key.IsValid() && PC->IsInputKeyDown(Key))
			{
				return true;
			}
		}
		return false;
	}

	bool WasPressed(const APlayerController* PC, const FDelveSettings& Settings, EDelveAction Action)
	{
		for (int32 c = 0; c < FDelveSettings::NumColumns; ++c)
		{
			const FKey& Key = Settings.Key(Action, c);
			if (Key.IsValid() && PC->WasInputKeyJustPressed(Key))
			{
				return true;
			}
		}
		return false;
	}

	FVector2D MoveAxis(const APlayerController* PC, const FDelveSettings& Settings)
	{
		FVector2D Axis(0.f, 0.f);
		if (IsDown(PC, Settings, EDelveAction::MoveForward)) Axis.X += 1.f;
		if (IsDown(PC, Settings, EDelveAction::MoveBack))    Axis.X -= 1.f;
		if (IsDown(PC, Settings, EDelveAction::MoveRight))   Axis.Y += 1.f;
		if (IsDown(PC, Settings, EDelveAction::MoveLeft))    Axis.Y -= 1.f;

		// Left stick, with a dead zone that ramps smoothly from its edge.
		const FVector2D Stick(PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftY), PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX));
		const float Length = static_cast<float>(Stick.Size());
		if (Length > 0.2f)
		{
			Axis += Stick / Length * FMath::Min(1.f, (Length - 0.2f) / 0.75f);
		}
		const float Size = static_cast<float>(Axis.Size());
		return Size > 1.f ? Axis / Size : Axis;
	}

	FVector2D LookAxis(const APlayerController* PC)
	{
		FVector2D Stick(PC->GetInputAnalogKeyState(EKeys::Gamepad_RightX), PC->GetInputAnalogKeyState(EKeys::Gamepad_RightY));
		const float Length = static_cast<float>(Stick.Size());
		if (Length < 0.15f)
		{
			return FVector2D(0.f, 0.f);
		}
		// Squared response: fine aim near the centre, fast turns at the edge.
		const float Scaled = FMath::Square(FMath::Min(1.f, (Length - 0.15f) / 0.8f));
		return Stick / Length * Scaled;
	}

	bool MenuKeyPressed(const APlayerController* PC, EMenuInput Input)
	{
		auto P = [PC](const FKey& Key) { return PC->WasInputKeyJustPressed(Key); };
		switch (Input)
		{
		case EMenuInput::Up:      return P(EKeys::W) || P(EKeys::Up);
		case EMenuInput::Down:    return P(EKeys::S) || P(EKeys::Down);
		case EMenuInput::Left:    return P(EKeys::A) || P(EKeys::Left);
		case EMenuInput::Right:   return P(EKeys::D) || P(EKeys::Right);
		case EMenuInput::Confirm: return P(EKeys::E) || P(EKeys::Enter) || P(EKeys::SpaceBar);
		case EMenuInput::Back:    return P(EKeys::Tab) || P(EKeys::BackSpace) || P(EKeys::Escape);
		case EMenuInput::Grab:    return P(EKeys::F);
		case EMenuInput::Drop:    return P(EKeys::X);
		case EMenuInput::Sort:    return P(EKeys::R);
		case EMenuInput::Alt:     return P(EKeys::Q);
		case EMenuInput::SwapSet: return P(EKeys::C);
		}
		return false;
	}

	bool MenuPadPressed(const APlayerController* PC, EMenuInput Input)
	{
		auto P = [PC](const FKey& Key) { return PC->WasInputKeyJustPressed(Key); };
		switch (Input)
		{
		case EMenuInput::Up:      return P(EKeys::Gamepad_DPad_Up) || P(EKeys::Gamepad_LeftStick_Up);
		case EMenuInput::Down:    return P(EKeys::Gamepad_DPad_Down) || P(EKeys::Gamepad_LeftStick_Down);
		case EMenuInput::Left:    return P(EKeys::Gamepad_DPad_Left) || P(EKeys::Gamepad_LeftStick_Left);
		case EMenuInput::Right:   return P(EKeys::Gamepad_DPad_Right) || P(EKeys::Gamepad_LeftStick_Right);
		case EMenuInput::Confirm: return P(EKeys::Gamepad_FaceButton_Bottom);
		case EMenuInput::Back:    return P(EKeys::Gamepad_FaceButton_Right) || P(EKeys::Gamepad_Special_Left);
		case EMenuInput::Grab:    return P(EKeys::Gamepad_FaceButton_Left);
		case EMenuInput::Drop:    return P(EKeys::Gamepad_FaceButton_Top);
		case EMenuInput::Sort:    return P(EKeys::Gamepad_RightShoulder);
		case EMenuInput::Alt:     return P(EKeys::Gamepad_LeftShoulder);
		case EMenuInput::SwapSet: return P(EKeys::Gamepad_RightThumbstick);
		}
		return false;
	}

	bool IsBindable(const FKey& Key, int32 Column)
	{
		if (!Key.IsValid() || Key.IsTouch() || Key.IsAxis1D() || Key.IsAxis2D() || Key.IsAxis3D())
		{
			return false;
		}
		return Key.IsGamepadKey() == (Column == FDelveSettings::GamepadColumn);
	}

	bool CaptureKey(const APlayerController* PC, int32 Column, FKey& OutKey)
	{
		static TArray<FKey> AllKeys;
		if (AllKeys.Num() == 0)
		{
			EKeys::GetAllKeys(AllKeys);
		}
		for (const FKey& Key : AllKeys)
		{
			if (IsBindable(Key, Column) && PC->WasInputKeyJustPressed(Key))
			{
				OutKey = Key;
				return true;
			}
		}
		return false;
	}

	FString KeyName(const FKey& Key)
	{
		if (!Key.IsValid())
		{
			return TEXT("-");
		}
		struct FShort { FKey Key; const TCHAR* Name; };
		static const FShort Shorts[] =
		{
			{ EKeys::LeftMouseButton, TEXT("LMB") }, { EKeys::RightMouseButton, TEXT("RMB") }, { EKeys::MiddleMouseButton, TEXT("MMB") },
			{ EKeys::SpaceBar, TEXT("Space") }, { EKeys::LeftShift, TEXT("L-Shift") }, { EKeys::LeftAlt, TEXT("L-Alt") },
			{ EKeys::LeftControl, TEXT("L-Ctrl") }, { EKeys::Escape, TEXT("Esc") },
			{ EKeys::Gamepad_FaceButton_Bottom, TEXT("Pad A") }, { EKeys::Gamepad_FaceButton_Right, TEXT("Pad B") },
			{ EKeys::Gamepad_FaceButton_Left, TEXT("Pad X") }, { EKeys::Gamepad_FaceButton_Top, TEXT("Pad Y") },
			{ EKeys::Gamepad_LeftShoulder, TEXT("LB") }, { EKeys::Gamepad_RightShoulder, TEXT("RB") },
			{ EKeys::Gamepad_LeftTrigger, TEXT("LT") }, { EKeys::Gamepad_RightTrigger, TEXT("RT") },
			{ EKeys::Gamepad_LeftThumbstick, TEXT("L3") }, { EKeys::Gamepad_RightThumbstick, TEXT("R3") },
			{ EKeys::Gamepad_Special_Left, TEXT("View") }, { EKeys::Gamepad_Special_Right, TEXT("Menu") },
			{ EKeys::Gamepad_DPad_Up, TEXT("D-Up") }, { EKeys::Gamepad_DPad_Down, TEXT("D-Down") },
			{ EKeys::Gamepad_DPad_Left, TEXT("D-Left") }, { EKeys::Gamepad_DPad_Right, TEXT("D-Right") },
		};
		for (const FShort& Short : Shorts)
		{
			if (Short.Key == Key)
			{
				return Short.Name;
			}
		}
		return Key.GetDisplayName().ToString();
	}

	FString Hint(const FDelveSettings& Settings, EDelveAction Action)
	{
		const FKey& Key = Settings.Key(Action, 0).IsValid() ? Settings.Key(Action, 0) : Settings.Key(Action, 1);
		return KeyName(Key);
	}

	FString ControlsLine(const FDelveSettings& Settings, bool bInTown)
	{
		auto H = [&Settings](EDelveAction Action) { return Hint(Settings, Action); };
		// "WASD" when the four are single letters, otherwise spelled out.
		const FString Moves[4] = { H(EDelveAction::MoveForward), H(EDelveAction::MoveLeft), H(EDelveAction::MoveBack), H(EDelveAction::MoveRight) };
		const bool bLetters = Moves[0].Len() == 1 && Moves[1].Len() == 1 && Moves[2].Len() == 1 && Moves[3].Len() == 1;
		const FString Move = bLetters ? Moves[0] + Moves[1] + Moves[2] + Moves[3]
			: FString::Printf(TEXT("%s/%s/%s/%s"), *Moves[0], *Moves[1], *Moves[2], *Moves[3]);
		if (bInTown)
		{
			return FString::Printf(TEXT("%s move   %s run   %s talk / use   %s inventory"),
				*Move, *H(EDelveAction::Sprint), *H(EDelveAction::Interact), *H(EDelveAction::Inventory));
		}
		return FString::Printf(TEXT("%s attack   %s heavy   %s block (tap to parry)   %s+%s / %s dodge   %s sprint   %s switch weapons   %s draught   %s use   %s inventory"),
			*H(EDelveAction::LightAttack), *H(EDelveAction::HeavyAttack), *H(EDelveAction::Block), *H(EDelveAction::Jump), *H(EDelveAction::Block),
			*H(EDelveAction::Dodge), *H(EDelveAction::Sprint), *H(EDelveAction::SwapWeapons), *H(EDelveAction::Drink), *H(EDelveAction::Interact),
			*H(EDelveAction::Inventory));
	}
}
