#include "DungeonGameMode.h"
#include "DelveSurfaces.h"
#include "EngineUtils.h"
#include "Misc/DateTime.h"
#include "DelveTrade.h"
#include "DelveRemains.h"
#include "DungeonRoom.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Components/PointLightComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "DungeonFX.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/Engine.h"
#include "DelveSaveGame.h"
#include "DelveAudio.h"
#include "DelveTown.h"
#include "DelveDayNight.h"
#include "DungeonCharacter.h"
#include "DungeonEnemy.h"
#include "DungeonGenerator.h"
#include "DungeonHUD.h"
#include "DungeonPlayerController.h"
#include "EnemyCatalog.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

ADungeonGameMode::ADungeonGameMode()
{
	DefaultPawnClass = ADungeonCharacter::StaticClass();
	PlayerControllerClass = ADungeonPlayerController::StaticClass();
	HUDClass = ADungeonHUD::StaticClass();

	// Ticks even while paused so the music keeps playing under the pause menu.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void ADungeonGameMode::StartPlay()
{
	if (DelveSurfaces::MasterMaterial(false))
	{
		DelveSurfaces::Prewarm();   // paints the surface textures on a worker while the settings and town load
	}
	LoadSettings();
	Audio = NewObject<UDelveAudio>(this);
	Audio->Init(GetWorld());
	Audio->SetVolumes(Settings.MasterVolume, Settings.SfxVolume, Settings.MusicVolume, Settings.AmbienceVolume);
	SpawnWorld();
	ApplyGraphics();   // after the world exists, so the fog picks up the quality preset
	Super::StartPlay();
}

void ADungeonGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Audio)
	{
		Audio->Tick(DeltaSeconds);
	}
	TickFade();
	const float Now = GetWorld()->GetRealTimeSeconds();
	if (bInTown && Now >= NextDayNightUpdate)
	{
		NextDayNightUpdate = Now + 0.25f;
		UpdateDayNight();
	}
	if (Now >= NextShadowUpdate)
	{
		NextShadowUpdate = Now + 0.2f;
		UpdateLightShadows();
	}
	if (Now >= NextMusicCheck)
	{
		NextMusicCheck = Now + 0.25f;
		UpdateMusicIntensity();
	}
}

void ADungeonGameMode::UpdateMusicIntensity()
{
	if (!Audio)
	{
		return;
	}
	ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (bInTown || !Player || Player->IsDead())
	{
		Audio->SetMusicIntensity(0.f, 0.f, 0.f);
		return;
	}
	// Who's about: monsters within earshot on this level of the dungeon, and whether one is on you.
	const FVector At = Player->GetActorLocation();
	int32 Near = 0;
	bool bClose = false;
	for (TActorIterator<ADungeonEnemy> It(GetWorld()); It; ++It)
	{
		if (It->IsDying() || FMath::Abs(It->GetActorLocation().Z - At.Z) > 500.f)
		{
			continue;
		}
		const float Distance = static_cast<float>(FVector::Dist2D(It->GetActorLocation(), At));
		Near += Distance < 3000.f ? 1 : 0;
		bClose |= Distance < 1100.f;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bEngaged = bClose || Now - Player->GetLastHurtTime() < 4.f;
	if (bEngaged)
	{
		// A fight breaking out after a quiet spell gets a drum and a blare (bosses bring their own).
		if (Now > CombatHoldUntil + 8.f && Audio->GetMusic() == EMusic::Dungeon && Near > 0)
		{
			Audio->PlayUI(ESfx::MusicAlarm);
		}
		CombatHoldUntil = Now + 5.f;   // the fight music lingers a few seconds after the last exchange
	}
	const Delve::FFightMood Mood = Delve::FightMood(Near, Now < CombatHoldUntil, Player->GetHealth() / FMath::Max(1.f, Player->GetMaxHealth()));
	Audio->SetMusicIntensity(Mood.Tension, Mood.Combat, Mood.Danger);
}

void ADungeonGameMode::UpdateMusic(bool bBossFight)
{
	if (!Audio)
	{
		return;
	}
	if (bInTown)
	{
		Audio->SetMusic(EMusic::Town);
		Audio->SetAmbience(EAmbience::Shore);
		Audio->SetSpots(ADelveTown::SoundSpots());   // the smithy, the inn and the dock, heard as you pass
		// Decide the first floor's theme now, so its music renders while you're in town.
		if (UpcomingTheme < 0)
		{
			UpcomingTheme = RollTheme(1, {});
		}
		Audio->PrewarmTheme(UpcomingTheme);
	}
	else
	{
		Audio->SetMusicTheme(ThemeIndex);   // each kind of floor has its own score
		Audio->SetMusic(bBossFight ? EMusic::Boss : EMusic::Dungeon);
		Audio->SetAmbience(DelveSounds::AmbienceForTheme(ThemeIndex));   // each kind of floor sounds its own
		Audio->SetSpots(TArray<FDelveSpot>());
	}
}

bool ADungeonGameMode::AreDamageNumbersEnabled() const
{
	return Settings.bDamageNumbers;
}

void ADungeonGameMode::LoadSettings()
{
	static const FString Slot = TEXT("DelveSettings");
	if (UGameplayStatics::DoesSaveGameExist(Slot, 0))
	{
		if (const UDelveSettingsSave* Save = Cast<UDelveSettingsSave>(UGameplayStatics::LoadGameFromSlot(Slot, 0)))
		{
			Save->To(Settings);
			return;
		}
	}
	// First launch: measure the machine with Unreal's hardware benchmark (a second or two, once) and
	// start on a preset it can run, rather than full Lumen and volumetric fog on any hardware.
	if (UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		User->RunHardwareBenchmark();
		const float Cpu = User->GetLastCPUBenchmarkResult();
		const float Gpu = User->GetLastGPUBenchmarkResult();
		Settings.GraphicsQuality = FDelveSettings::QualityForBenchmark(Cpu, Gpu);
		if (Settings.GraphicsQuality == 0)
		{
			Settings.EffectsDetail = 1;
		}
		UE_LOG(LogTemp, Display, TEXT("Delve: first launch, hardware benchmark CPU %.0f GPU %.0f, graphics quality %d"), Cpu, Gpu, Settings.GraphicsQuality);
		bBenchmarkedThisLaunch = true;
	}
	SaveSettings();   // so the benchmark only runs once
}

void ADungeonGameMode::SaveSettings()
{
	if (UDelveSettingsSave* Save = Cast<UDelveSettingsSave>(UGameplayStatics::CreateSaveGameObject(UDelveSettingsSave::StaticClass())))
	{
		Save->From(Settings);
		UGameplayStatics::AsyncSaveGameToSlot(Save, TEXT("DelveSettings"), 0);   // written on a worker thread: no hitch while you adjust a slider
	}
}

void ADungeonGameMode::ApplyGraphics()
{
	ADungeonFX::SetDetailScale(Settings.EffectsScale());
	const int32 Quality = FMath::Clamp(Settings.GraphicsQuality, 0, 3);

	// What Delve adds on top of the engine preset: shadow-casting torches and volumetric fog.
	static const int32 ShadowBudgets[4] = { 0, 2, 4, 8 };
	ShadowLightBudget = ShadowBudgets[Quality];
	NextShadowUpdate = 0.f;
	if (UExponentialHeightFogComponent* FogComp = Fog ? Fog->GetComponent() : nullptr)
	{
		FogComp->SetVolumetricFog(Quality >= 2);
	}

	// Dynamic resolution aims at the frame cap (60 when uncapped), within 60-100% of the render scale.
	auto SetCVar = [](const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByGameSetting);
		}
	};
	const int32 Cap = FDelveSettings::FrameRateCap(Settings.FrameRateCapIndex);
	SetCVar(TEXT("r.DynamicRes.FrameTimeBudget"), 1000.f / static_cast<float>(Cap > 0 ? Cap : 60));
	SetCVar(TEXT("r.DynamicRes.MinScreenPercentage"), FMath::Max(50.f, Settings.RenderScale * 0.6f));
	SetCVar(TEXT("r.DynamicRes.MaxScreenPercentage"), static_cast<float>(Settings.RenderScale));
	UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!User)
	{
		return;
	}
	User->SetOverallScalabilityLevel(FMath::Clamp(Settings.GraphicsQuality, 0, 3));
	User->SetFrameRateLimit(static_cast<float>(FDelveSettings::FrameRateCap(Settings.FrameRateCapIndex)));
	User->SetVSyncEnabled(Settings.bVSync);
	User->SetDynamicResolutionEnabled(Settings.bDynamicResolution);
	User->SetResolutionScaleValueEx(static_cast<float>(FMath::Clamp(Settings.RenderScale, 50, 100)));
	User->ApplySettings(false);
}

void ADungeonGameMode::SettingsChanged()
{
	ApplyGraphics();
	if (Audio)
	{
		Audio->SetVolumes(Settings.MasterVolume, Settings.SfxVolume, Settings.MusicVolume, Settings.AmbienceVolume);
	}
	if (ADungeonCharacter* Player = GetPlayer())
	{
		Player->ApplySettings(Settings);
	}
	SaveSettings();
}

ADungeonGenerator* ADungeonGameMode::GetGenerator() const
{
	return Generator.Get();
}

ADungeonCharacter* ADungeonGameMode::GetPlayer() const
{
	return Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
}

FString ADungeonGameMode::GetThemeName() const
{
	const TArray<FDungeonTheme>& Themes = EnemyCatalog::Themes();
	return Themes.IsValidIndex(ThemeIndex) ? Themes[ThemeIndex].Name : FString();
}

// ---------------------------------------------------------------------------------------------
// World setup

void ADungeonGameMode::SpawnWorld()
{
	UWorld* World = GetWorld();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// Daylight over the island: sun, physical sky, and a sky light that captures it.
	Sun = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(), FVector(0.f, 0.f, 3000.f), FRotator(-35.f, 40.f, 0.f), Params);
	if (Sun)
	{
		Sun->SetMobility(EComponentMobility::Movable);
		Sun->GetLightComponent()->SetIntensity(8.f);
		if (UDirectionalLightComponent* SunLight = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			SunLight->SetAtmosphereSunLight(true);
		}
	}
	World->SpawnActor<ASkyAtmosphere>(ASkyAtmosphere::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	Sky = World->SpawnActor<ASkyLight>(ASkyLight::StaticClass(), FVector(0.f, 0.f, 1000.f), FRotator::ZeroRotator, Params);
	if (Sky)
	{
		if (USkyLightComponent* SkyComp = Sky->GetLightComponent())
		{
			SkyComp->SetMobility(EComponentMobility::Movable);
			SkyComp->bRealTimeCapture = true;
			SkyComp->SetIntensity(1.f);
			SkyComp->RecaptureSky();
		}
	}

	// Atmosphere: height fog (set up per place in SetTownLighting) and unbounded post-processing.
	Fog = World->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	PostFX = World->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (PostFX)
	{
		PostFX->bUnbound = true;
		FPostProcessSettings& PP = PostFX->Settings;
		PP.bOverride_BloomIntensity = true;
		PP.BloomIntensity = 0.6f;
		PP.bOverride_BloomThreshold = true;
		PP.BloomThreshold = 1.f;
		PP.bOverride_VignetteIntensity = true;
		PP.VignetteIntensity = 0.35f;
		PP.bOverride_ColorContrast = true;
		PP.ColorContrast = FVector4(1.06f, 1.06f, 1.06f, 1.f);
		PP.bOverride_SceneFringeIntensity = true;
		PP.SceneFringeIntensity = 0.15f;
	}

	Town = World->SpawnActor<ADelveTown>(ADelveTown::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (Town)
	{
		Town->Build();
	}

	Generator = World->SpawnActor<ADungeonGenerator>(ADungeonGenerator::StaticClass(), Dungeon::DungeonOrigin(), FRotator::ZeroRotator, Params);
}

void ADungeonGameMode::SetTownLighting(bool bTown)
{
	if (bTown)
	{
		Delve::RoomAcoustics(this, nullptr);   // out in the open air
	}
	// The dungeon is roofed and torch-lit; turning the sky off stops daylight leaking in.
	if (Sun)
	{
		Sun->GetLightComponent()->SetVisibility(bTown);
	}
	if (Sky && Sky->GetLightComponent())
	{
		Sky->GetLightComponent()->SetVisibility(bTown);
	}
	if (UExponentialHeightFogComponent* FogComp = Fog ? Fog->GetComponent() : nullptr)
	{
		if (bTown)
		{
			// A light sea mist that the sun shafts through.
			Fog->SetActorLocation(FVector(0.f, 0.f, 0.f));
			FogComp->SetFogDensity(0.012f);
			FogComp->SetFogHeightFalloff(0.08f);
			FogComp->SetFogInscatteringColor(FLinearColor(0.45f, 0.55f, 0.7f));
			FogComp->SetVolumetricFogScatteringDistribution(0.4f);
			FogComp->SetVolumetricFogAlbedo(FColor(230, 236, 245));
			FogComp->SetVolumetricFogExtinctionScale(0.6f);
		}
		else
		{
			// A thin, dark haze: torches throw halos and soft beams through it, distant corners fade.
			Fog->SetActorLocation(Dungeon::DungeonOrigin());
			FogComp->SetFogDensity(0.03f);
			FogComp->SetFogHeightFalloff(0.002f);
			FogComp->SetFogInscatteringColor(FLinearColor(0.02f, 0.022f, 0.028f));
			FogComp->SetVolumetricFogScatteringDistribution(0.65f);
			FogComp->SetVolumetricFogAlbedo(FColor(235, 220, 205));
			FogComp->SetVolumetricFogExtinctionScale(1.2f);
		}
	}
	if (bTown)
	{
		UpdateDayNight();   // straight to the hour, not a moment of noon first
	}
	else if (PostFX)
	{
		// Below, no time of day: the dungeon's own look.
		FPostProcessSettings& PP = PostFX->Settings;
		PP.bOverride_AutoExposureBias = false;
		PP.bOverride_ColorSaturation = false;
		PP.bOverride_ColorGain = false;
	}
}

void ADungeonGameMode::UpdateDayNight()
{
	const float Hour = DelveDayNight::HourAt(GetWorld()->GetTimeSeconds());
	const DelveDayNight::FSky S = DelveDayNight::SkyAt(Hour);
	if (Sun)
	{
		Sun->SetActorRotation(FRotator(S.LightPitch, S.LightYaw, 0.f));
		Sun->GetLightComponent()->SetIntensity(S.LightIntensity);
		Sun->GetLightComponent()->SetLightColor(S.LightColor);
	}
	if (USkyLightComponent* SkyComp = Sky ? Sky->GetLightComponent() : nullptr)
	{
		SkyComp->SetIntensity(S.SkyIntensity);
	}
	if (UExponentialHeightFogComponent* FogComp = Fog ? Fog->GetComponent() : nullptr)
	{
		FogComp->SetFogInscatteringColor(S.FogColor);
	}
	if (PostFX)
	{
		FPostProcessSettings& PP = PostFX->Settings;
		PP.bOverride_AutoExposureBias = true;
		PP.AutoExposureBias = S.ExposureBias;
		PP.bOverride_ColorSaturation = true;
		PP.ColorSaturation = FVector4(S.Saturation, S.Saturation, S.Saturation, 1.f);
		PP.bOverride_ColorGain = true;
		PP.ColorGain = FVector4(S.Grade.R, S.Grade.G, S.Grade.B, 1.f);
	}
	if (Town)
	{
		Town->ApplyHour(Hour);
	}
}

// ---------------------------------------------------------------------------------------------
// Flow

void ADungeonGameMode::OnPlayerReady(ADungeonCharacter* Player)
{
	if (!Player)
	{
		return;
	}
	const bool bLoaded = LoadProfile(Player);
	if (!bLoaded)
	{
		Player->GiveStarterKit();
	}
	bInTown = true;
	SetTownLighting(true);
	Player->ApplySettings(Settings);
	Player->ArriveInTown(false, true);
	Player->AddMessage(FString::Printf(TEXT("%s in Lanternrest."), DelveDayNight::PartOfDay(DelveDayNight::HourAt(GetWorld()->GetTimeSeconds()))), FLinearColor(0.9f, 0.85f, 0.7f));
	if (bLoaded)
	{
		// Once per launch, back up the profile as it was when you started (and, if a backup had to be
		// used, rewrite the main save from it straight away).
		SaveProfile(false, true);
	}
	if (RestoredBackupFrom > 0)
	{
		const FDateTime When(RestoredBackupFrom);
		Player->AddMessage(FString::Printf(TEXT("Your save couldn't be read, so the backup from %s was restored"),
			*When.ToString(TEXT("%Y-%m-%d %H:%M UTC"))), FLinearColor(1.f, 0.8f, 0.4f));
		RestoredBackupFrom = 0;
	}
	if (bBenchmarkedThisLaunch)
	{
		bBenchmarkedThisLaunch = false;
		static const TCHAR* const Names[4] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic") };
		Player->AddMessage(FString::Printf(TEXT("Graphics set to %s for this machine (change it in Settings)"),
			Names[FMath::Clamp(Settings.GraphicsQuality, 0, 3)]), FLinearColor(0.75f, 0.85f, 1.f));
	}

	UpdateMusic(false);
}

void ADungeonGameMode::EnterDungeon()
{
	if (!bInTown || !Generator || bTransitionPending)
	{
		return;
	}
	bTransitionPending = true;
	FadeThen(TEXT("Into the dark..."), [this]()
	{
		bTransitionPending = false;
		EnterDungeonNow();
	});
}

void ADungeonGameMode::EnterDungeonNow()
{
	if (!bInTown || !Generator)
	{
		return;
	}
	bInTown = false;
	Floor = 1;
	NextTraderFloor = DelveTrade::FirstFloor(FMath::FRand());
	++Expeditions;
	CurrentRun = FRunStats();
	CurrentRun.bActive = true;
	CurrentRun.StartTime = GetWorld()->GetTimeSeconds();
	DeepestBeforeRun = DeepestFloor;
	BossesThisExpedition.Reset();
	UpcomingBoss = -1;   // (a stairway taken on the last expedition chooses nothing now)
	SetTownLighting(false);

	if (ADungeonCharacter* Player = GetPlayer())
	{
		Player->OnEnterDungeon();
	}
	BuildFloor();
	UpdateMusic(false);
	Delve::UiSfx(this, ESfx::Stairs);
	SaveProfile();
}

int32 ADungeonGameMode::GetTraderDraughtPrice() const
{
	return DelveTrade::DraughtPrice(GetDraughtCost());
}

void ADungeonGameMode::BuildFloor()
{
	ActiveBoss.Reset();

	// A different theme from last floor, and a boss you haven't met this expedition. Both were usually
	// chosen a floor ahead, by the stairway you took (so its music could render in the background).
	// Deep themes wait for their depth, and show on their first floor: one of the stairways down to it
	// leads there (RollTheme), and a floor reached any other way (the first, or a jump) is given it.
	const int32 NumThemes = EnemyCatalog::Themes().Num();
	const int32 Avoid = Floor > 1 ? ThemeIndex : INDEX_NONE;
	const bool bChosen = UpcomingBoss >= 0;   // (a stairway was taken: the player chose this floor's theme)
	const int32 Debut = EnemyCatalog::DebutTheme(Floor);
	int32 NewTheme = UpcomingTheme;
	if (NewTheme < 0 || NewTheme >= NumThemes || EnemyCatalog::ThemeWeight(NewTheme, Floor) <= 0.f || NewTheme == Avoid
		|| (!bChosen && Debut != INDEX_NONE && Debut != Avoid && NewTheme != Debut))
	{
		NewTheme = RollTheme(Floor, { Avoid });
	}
	ThemeIndex = NewTheme;
	BossId = UpcomingBoss >= 0 && UpcomingBoss < EnemyCatalog::NumBosses() && !BossesThisExpedition.Contains(UpcomingBoss) ? UpcomingBoss : PickBoss();
	UpcomingBoss = -1;
	BossesThisExpedition.Add(BossId);

	// Where the two stairways out of this floor lead. The first one's theme renders ahead, as before.
	RollStairsRoutes();
	UpcomingTheme = StairsRoutes[0].Theme;
	if (Audio)
	{
		Audio->SetMusicTheme(ThemeIndex);
		Audio->PrewarmTheme(StairsRoutes[0].Theme, StairsRoutes[1].Theme);
	}

	// Work out this floor's monster meshes now, while it loads, so no room stalls when it wakes up.
	const FDungeonTheme& Theme = EnemyCatalog::Themes()[ThemeIndex];
	for (const int32 EnemyIndex : Theme.Enemies)
	{
		if (EnemyCatalog::Regulars().IsValidIndex(EnemyIndex))
		{
			ADungeonEnemy::PrewarmModel(EnemyCatalog::Regulars()[EnemyIndex]);
		}
	}
	ADungeonEnemy::PrewarmModel(EnemyCatalog::Boss(BossId));

	// A wandering trader, now and then (rarer the deeper you go). If the floor has no room for the
	// camp, it turns up on the next one instead.
	Generator->SetWantTrader(Floor >= NextTraderFloor);
	// A fallen delver's remains, very rarely (no dice rolled until they can turn up, so early floors don't change).
	const float RemainsChance = DelveRemains::Chance(FloorsSinceRemains);
	Generator->SetWantRemains(RemainsChance >= 1.f || (RemainsChance > 0.f && FMath::FRand() < RemainsChance));
	++FloorsSinceRemains;
	Generator->Generate(Floor, FMath::Rand(), ThemeIndex, BossId);
	bTraderHere = Generator->HasTrader();
	TraderStock = 0;
	if (bTraderHere)
	{
		TraderStock = DelveTrade::RollStock(FMath::FRand());
		NextTraderFloor = Floor + DelveTrade::FloorsUntilNext(Floor, FMath::FRand());
	}
	FloorStartTime = GetWorld()->GetTimeSeconds();
	DeepestFloor = FMath::Max(DeepestFloor, Floor);
	CurrentRun.DeepestFloor = FMath::Max(CurrentRun.DeepestFloor, Floor);

	if (ADungeonCharacter* Player = GetPlayer())
	{
		Player->TeleportTo(Generator->GetStartLocation(), 0.f);
		Player->OnNewFloor(Floor);
	}
}

int32 ADungeonGameMode::RollTheme(int32 ForFloor, std::initializer_list<int32> Avoid) const
{
	auto Avoided = [&Avoid](int32 Theme)
	{
		for (const int32 A : Avoid)
		{
			if (A == Theme) return true;
		}
		return false;
	};
	// A deep theme's first floor: it shows (unless it's to be avoided).
	const int32 Debut = EnemyCatalog::DebutTheme(ForFloor);
	if (Debut != INDEX_NONE && !Avoided(Debut))
	{
		return Debut;
	}
	// Otherwise a pick weighted by depth (deep themes wait for theirs, then come round more often).
	const int32 NumThemes = EnemyCatalog::Themes().Num();
	float Total = 0.f;
	for (int32 i = 0; i < NumThemes; ++i)
	{
		Total += Avoided(i) ? 0.f : EnemyCatalog::ThemeWeight(i, ForFloor);
	}
	if (Total <= 0.f)
	{
		return EnemyCatalog::PickTheme(ForFloor, INDEX_NONE, FMath::FRand());   // (nothing else left open)
	}
	float Roll = FMath::FRand() * Total;
	int32 Last = 0;
	for (int32 i = 0; i < NumThemes; ++i)
	{
		const float W = Avoided(i) ? 0.f : EnemyCatalog::ThemeWeight(i, ForFloor);
		if (W <= 0.f) continue;
		Last = i;
		Roll -= W;
		if (Roll < 0.f) return i;
	}
	return Last;
}

void ADungeonGameMode::RollStairsRoutes()
{
	DelveStairs::FRoute& A = StairsRoutes[0];
	DelveStairs::FRoute& B = StairsRoutes[1];
	A.Theme = RollTheme(Floor + 1, { ThemeIndex });
	B.Theme = RollTheme(Floor + 1, { ThemeIndex, A.Theme });
	A.BossId = PickBoss();
	B.BossId = PickBoss(A.BossId);
}

const DelveStairs::FRoute& ADungeonGameMode::GetStairsRoute(int32 Route) const
{
	return StairsRoutes[FMath::Clamp(Route, 0, DelveStairs::NumRoutes - 1)];
}

void ADungeonGameMode::ChooseStairs(int32 Route)
{
	if (bTransitionPending || bInTown)
	{
		return;
	}
	if (Route >= 0 && Route < DelveStairs::NumRoutes && StairsRoutes[Route].IsSet())
	{
		UpcomingTheme = StairsRoutes[Route].Theme;
		UpcomingBoss = StairsRoutes[Route].BossId;
		if (Audio)
		{
			Audio->PrewarmTheme(UpcomingTheme);   // (and let the other route's score go)
		}
	}
	RequestAdvanceFloor();
}

int32 ADungeonGameMode::PickBoss(int32 AlsoAvoid) const
{
	const int32 Num = EnemyCatalog::NumBosses();
	TArray<int32> Unseen;
	TArray<int32> Fresh;
	for (int32 i = 0; i < Num; ++i)
	{
		if (BossesThisExpedition.Contains(i) || i == AlsoAvoid)
		{
			continue;
		}
		Fresh.Add(i);
		if (!BossesDefeated.Contains(i))
		{
			Unseen.Add(i);
		}
	}
	// Mostly bosses you've never beaten, so the bestiary keeps filling up.
	if (Unseen.Num() > 0 && FMath::FRand() < 0.75f)
	{
		return Unseen[FMath::RandRange(0, Unseen.Num() - 1)];
	}
	if (Fresh.Num() > 0)
	{
		return Fresh[FMath::RandRange(0, Fresh.Num() - 1)];
	}
	return FMath::RandRange(0, Num - 1);
}

void ADungeonGameMode::RequestAdvanceFloor()
{
	if (bTransitionPending || bInTown)
	{
		return;
	}
	bTransitionPending = true;
	FadeThen(FString::Printf(TEXT("Floor %d"), Floor + 1), [this]() { AdvanceFloor(); });
}

void ADungeonGameMode::AdvanceFloor()
{
	bTransitionPending = false;
	// Killed while the screen faded (a burn or a bleed still ticking): that's a death, not a descent. The
	// death timer gave way to this transition, so nothing else would bring you home.
	if (const ADungeonCharacter* Player = GetPlayer(); Player && Player->IsDead())
	{
		ReturnToTown(true);
		return;
	}
	++Floor;
	++CurrentRun.FloorsDescended;
	BuildFloor();
	UpdateMusic(false);
	Delve::UiSfx(this, ESfx::Stairs);
}

void ADungeonGameMode::RequestReturnToTown()
{
	if (bTransitionPending || bInTown)
	{
		return;
	}
	bTransitionPending = true;
	FadeThen(TEXT("Lanternrest"), [this]() { ReturnToTownSafe(); });
}

void ADungeonGameMode::ReturnToTownSafe()
{
	bTransitionPending = false;
	// Killed on the way through the portal still counts as a death (the haul is lost, and you wake up).
	const ADungeonCharacter* Player = GetPlayer();
	ReturnToTown(Player && Player->IsDead());
}

void ADungeonGameMode::HandlePlayerDeath()
{
	GetWorldTimerManager().SetTimer(DeathTimer, this, &ADungeonGameMode::RespawnAfterDeath, 6.f, false);
}

void ADungeonGameMode::RespawnAfterDeath()
{
	GetWorldTimerManager().ClearTimer(DeathTimer);
	if (!bInTown && !bTransitionPending)
	{
		bTransitionPending = true;
		FadeThen(TEXT("Lanternrest"), [this]()
		{
			bTransitionPending = false;
			if (!bInTown)
			{
				ReturnToTown(true);
			}
		});
	}
}

void ADungeonGameMode::FadeThen(const FString& Caption, TFunction<void()> Action)
{
	FadeCaption = Caption;
	FadeAction = MoveTemp(Action);
	FadeStep = EFadeStep::Out;
	LastFadeTime = FPlatformTime::Seconds();
}

void ADungeonGameMode::TickFade()
{
	if (FadeStep == EFadeStep::None)
	{
		return;
	}
	// Real time, capped at a 30 fps step: the slow frame after building a floor mustn't skip the fade-in.
	const double Now = FPlatformTime::Seconds();
	const float Dt = FMath::Clamp(static_cast<float>(Now - LastFadeTime), 0.f, 1.f / 30.f);
	LastFadeTime = Now;
	switch (FadeStep)
	{
	case EFadeStep::Out:
		FadeAlpha = FMath::Min(1.f, FadeAlpha + Dt / 0.25f);
		if (FadeAlpha >= 1.f)
		{
			FadeStep = EFadeStep::Hold;   // the HUD draws this frame fully black; the work happens next tick
		}
		break;
	case EFadeStep::Hold:
		if (FadeAction)
		{
			// The screen was fully black last frame: do the work now.
			TFunction<void()> Action = MoveTemp(FadeAction);
			FadeAction = nullptr;
			Action();
			FadeHoldFrames = 2;   // let the slow frame (and the one after) pass under black
		}
		else if (--FadeHoldFrames <= 0)
		{
			FadeStep = EFadeStep::In;
		}
		break;
	case EFadeStep::In:
		FadeAlpha = FMath::Max(0.f, FadeAlpha - Dt / 0.45f);
		if (FadeAlpha <= 0.f)
		{
			FadeStep = EFadeStep::None;
		}
		break;
	default:
		break;
	}
}

void ADungeonGameMode::ReturnToTown(bool bDied)
{
	if (Generator)
	{
		Generator->ClearDungeon(); // that dungeon is gone for good
	}
	ActiveBoss.Reset();
	FinishRun(bDied);
	bInTown = true;
	SetTownLighting(true);
	if (ADungeonCharacter* Player = GetPlayer())
	{
		Player->ArriveInTown(bDied, false);
		Player->AddMessage(FString::Printf(TEXT("%s in Lanternrest."), DelveDayNight::PartOfDay(DelveDayNight::HourAt(GetWorld()->GetTimeSeconds()))), FLinearColor(0.9f, 0.85f, 0.7f));
		Player->OpenMenu(EDelveMenu::RunSummary);
	}
	UpdateMusic(false);
	if (!bDied)
	{
		Delve::UiSfx(this, ESfx::Portal);
	}
	SaveProfile(false, true);   // home from an expedition: also keep a backup
}

void ADungeonGameMode::RecordBossKill(int32 InBossId)
{
	BossesDefeated.Add(InBossId);
}

// ---------------------------------------------------------------------------------------------
// Saving

bool ADungeonGameMode::LoadProfile(ADungeonCharacter* Player)
{
	auto Read = [](const FString& Slot) -> UDelveSaveGame*
	{
		if (!UGameplayStatics::DoesSaveGameExist(Slot, 0))
		{
			return nullptr;
		}
		UDelveSaveGame* Loaded = Cast<UDelveSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
		// Older formats are migrated, not wiped; the upgrade comes first, as it may change the gear layout.
		return Loaded && Loaded->UpgradeToCurrent() && Loaded->HasReadableGear() ? Loaded : nullptr;
	};
	UDelveSaveGame* Save = Read(UDelveSaveGame::SlotName);
	if (!Save)
	{
		// The main save is missing or damaged: fall back to the newest backup that reads.
		TArray<UDelveSaveGame*> Backups;
		TArray<int64> Times;
		for (int32 i = 0; i < UDelveSaveGame::NumBackups; ++i)
		{
			UDelveSaveGame* B = Read(UDelveSaveGame::BackupSlot(i));
			Backups.Add(B);
			Times.Add(B ? FMath::Max<int64>(B->SavedAt, 1) : 0);
		}
		const int32 Newest = UDelveSaveGame::NewestBackup(Times);
		if (Newest == INDEX_NONE)
		{
			return false;
		}
		Save = Backups[Newest];
		RestoredBackupFrom = FMath::Max<int64>(Save->SavedAt, 1);
	}
	NextBackup = FMath::Clamp(Save->NextBackup, 0, UDelveSaveGame::NumBackups - 1);
	DeepestFloor = Save->DeepestFloor;
	Expeditions = Save->Expeditions;
	FloorsSinceRemains = FMath::Max(0, Save->FloorsSinceRemains);
	BossesDefeated.Reset();
	for (int32 Id : Save->BossesDefeated)
	{
		BossesDefeated.Add(Id);
	}
	Lifetime.Kills = Save->LifetimeKills;
	Lifetime.Deaths = Save->LifetimeDeaths;
	Lifetime.GoldBanked = Save->LifetimeGold;
	Lifetime.BestRenown = Save->BestRenown;
	Lifetime.SecretsFound = Save->LifetimeSecrets;
	Player->ApplyProfile(Save->Gold, Save->Draughts, Save->Equipped, Save->Pack, Save->Bank);
	Player->SetBenchPieces(Save->BenchPieces);
	return true;
}

void ADungeonGameMode::SaveProfile(bool bWaitForDisk, bool bBackup)
{
	ADungeonCharacter* Player = GetPlayer();
	if (!Player)
	{
		return;
	}
	UDelveSaveGame* Save = Cast<UDelveSaveGame>(UGameplayStatics::CreateSaveGameObject(UDelveSaveGame::StaticClass()));
	if (!Save)
	{
		return;
	}
	// Only banked things are saved: an expedition's haul isn't yours until you bring it home.
	Save->Gold = Player->GetGold();
	Save->Draughts = Player->GetDraughts();
	Save->Equipped = Player->GetEquippedForSave();
	for (const FItemData& Item : Player->GetPack())
	{
		Save->Pack.Add(Item.bUnbanked ? FItemData() : Item); // keep cell positions
	}
	Save->Bank = Player->GetBank();
	Save->DeepestFloor = DeepestFloor;
	Save->Expeditions = Expeditions;
	Save->FloorsSinceRemains = FloorsSinceRemains;
	Save->BossesDefeated = BossesDefeated.Array();
	Save->LifetimeKills = Lifetime.Kills;
	Save->LifetimeDeaths = Lifetime.Deaths;
	Save->LifetimeGold = Lifetime.GoldBanked;
	Save->BestRenown = Lifetime.BestRenown;
	Save->LifetimeSecrets = Lifetime.SecretsFound;
	Save->BenchPieces = Player->GetBenchPieces();   // (only the tools brought home: those carried are haul)
	Save->SaveVersion = UDelveSaveGame::CurrentVersion;
	Save->SavedAt = FDateTime::UtcNow().GetTicks();
	const int32 BackupIndex = NextBackup;
	if (bBackup)
	{
		NextBackup = UDelveSaveGame::NextBackupAfter(NextBackup);
	}
	Save->NextBackup = NextBackup;
	if (bBackup)
	{
		// The same profile again in the oldest backup slot, so the last three homecomings are kept.
		UGameplayStatics::AsyncSaveGameToSlot(Save, UDelveSaveGame::BackupSlot(BackupIndex), 0);
	}
	if (bWaitForDisk)
	{
		UGameplayStatics::SaveGameToSlot(Save, UDelveSaveGame::SlotName, 0);   // quitting: make sure it's on disk
	}
	else
	{
		UGameplayStatics::AsyncSaveGameToSlot(Save, UDelveSaveGame::SlotName, 0);   // the file is written on a worker thread
	}
}

// ---------------------------------------------------------------------------------------------
// Damage numbers

void ADungeonGameMode::AddDamageNumber(const FVector& Location, float Amount, const FLinearColor& Color, float Scale)
{
	if (Amount < 0.5f)
	{
		return;
	}
	AddPopup(Location, FString::FromInt(FMath::RoundToInt(Amount)), Color, Scale);
}

void ADungeonGameMode::AddPopup(const FVector& Location, const FString& Text, const FLinearColor& Color, float Scale)
{
	FDamageNumber Number;
	Number.Location = Location + FVector(FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(-20.f, 20.f), 0.f);
	Number.Drift = FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), 0.f);
	Number.Text = Text;
	Number.Color = Color;
	Number.Time = GetWorld()->GetTimeSeconds();
	Number.Scale = Scale;
	DamageNumbers.Add(Number);
	if (DamageNumbers.Num() > 60)
	{
		DamageNumbers.RemoveAt(0);
	}
}

// ---------------------------------------------------------------------------------------------
// Expedition stats

int32 FRunStats::ComputeRenown() const
{
	const int32 Score = DeepestFloor * 100 + Kills * 5 + EliteKills * 25 + BossesSlain.Num() * 250
		+ SecretsFound * 60 + ChestsOpened * 15 + RoomsCleared * 10 + HaulGold / 4 + Haul.Num() * 10;
	return bDied ? Score / 2 : Score;
}

FString FRunStats::Verdict() const
{
	if (bDied && DeepestFloor <= 1 && Kills < 5) return TEXT("A short and painful lesson");
	if (bDied && BossesSlain.Num() == 0)         return TEXT("Swallowed by the dark");
	if (bDied)                                   return TEXT("A brave end, far below");
	if (BossesSlain.Num() >= 5)                  return TEXT("A legendary delve");
	if (BossesSlain.Num() >= 2)                  return TEXT("A bold descent");
	if (BossesSlain.Num() == 1)                  return TEXT("A worthy foray");
	return TEXT("A cautious scouting trip");
}

void ADungeonGameMode::NoteDamageDealt(float Amount)
{
	if (CurrentRun.bActive && Amount > 0.f)
	{
		CurrentRun.DamageDealt += Amount;
		CurrentRun.BiggestHit = FMath::Max(CurrentRun.BiggestHit, Amount);
	}
}

void ADungeonGameMode::NoteKill(const ADungeonEnemy* Enemy)
{
	if (!CurrentRun.bActive || !Enemy)
	{
		return;
	}
	++CurrentRun.Kills;
	CurrentRun.EliteKills += Enemy->IsElite() ? 1 : 0;
	if (Enemy->IsBoss())
	{
		CurrentRun.BossesSlain.Add(Enemy->GetDisplayName());
	}
}

void ADungeonGameMode::FinishRun(bool bDied)
{
	if (!CurrentRun.bActive)
	{
		return;
	}
	CurrentRun.bActive = false;
	CurrentRun.bDied = bDied;
	CurrentRun.Duration = GetWorld()->GetTimeSeconds() - CurrentRun.StartTime;
	CurrentRun.bNewRecord = CurrentRun.DeepestFloor > DeepestBeforeRun && DeepestBeforeRun > 0;
	if (const ADungeonCharacter* Player = GetPlayer())
	{
		for (const FItemData& Item : Player->GetPack())
		{
			if (!Item.IsEmpty() && Item.bUnbanked)
			{
				CurrentRun.Haul.Add(Item);
			}
		}
		CurrentRun.HaulGold = Player->GetHaulGold();
	}
	// Best finds first.
	CurrentRun.Haul.Sort([](const FItemData& A, const FItemData& B)
	{
		return A.Level != B.Level ? A.Level > B.Level : (A.IsMagical() && !B.IsMagical());
	});
	CurrentRun.Renown = CurrentRun.ComputeRenown();

	Lifetime.Kills += CurrentRun.Kills;
	Lifetime.Deaths += bDied ? 1 : 0;
	Lifetime.GoldBanked += bDied ? 0 : CurrentRun.HaulGold;
	Lifetime.SecretsFound += CurrentRun.SecretsFound;
	Lifetime.BestRenown = FMath::Max(Lifetime.BestRenown, CurrentRun.Renown);
	LastRun = CurrentRun;
}

FRunStats* Delve::ActiveRun(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	ADungeonGameMode* GM = World ? World->GetAuthGameMode<ADungeonGameMode>() : nullptr;
	return GM && GM->IsRunActive() ? &GM->Run() : nullptr;
}

void Delve::SecretFound(const UObject* WorldContext)
{
	Delve::UiSfx(WorldContext, ESfx::SecretFound);
	if (FRunStats* RunStats = ActiveRun(WorldContext))
	{
		++RunStats->SecretsFound;
	}
}

void ADungeonGameMode::DebugJumpToFloor(int32 NewFloor)
{
	if (bInTown)
	{
		EnterDungeonNow();   // straight there, no fade
	}
	if (bInTown)
	{
		return;
	}
	Floor = FMath::Max(1, NewFloor);
	BuildFloor();
	UpdateMusic(false);
}

void ADungeonGameMode::UpdateLightShadows()
{
	// Shadows from every torch would be costly, but the eye only notices them near you. So the few
	// lights closest to the player cast shadows (how many is set by the quality preset) and the rest
	// don't. Re-ranked five times a second; a light only changes when its rank crosses the cut.
	ADungeonCharacter* Player = GetPlayer();
	if (!Player || !Generator || bInTown)
	{
		return;
	}
	const FVector Here = Player->GetActorLocation();
	TArray<TPair<float, UPointLightComponent*>> Ranked;
	for (const FDungeonNode& Node : Generator->GetNodes())
	{
		const ADungeonRoom* Room = Node.Room.Get();
		if (!Room)
		{
			continue;
		}
		for (UPointLightComponent* Light : Room->GetLights())
		{
			if (!Light)
			{
				continue;
			}
			const float DistSq = Room->IsHidden() ? MAX_flt : static_cast<float>(FVector::DistSquared(Light->GetComponentLocation(), Here));
			Ranked.Emplace(DistSq, Light);
		}
	}
	Ranked.Sort([](const TPair<float, UPointLightComponent*>& A, const TPair<float, UPointLightComponent*>& B) { return A.Key < B.Key; });
	for (int32 i = 0; i < Ranked.Num(); ++i)
	{
		UPointLightComponent* Light = Ranked[i].Value;
		const bool bShadow = i < ShadowLightBudget && Ranked[i].Key < FMath::Square(Light->AttenuationRadius);
		if (Light->CastShadows != bShadow)
		{
			Light->SetCastShadows(bShadow);
		}
	}
}
