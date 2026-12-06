#include "DelveAudio.h"
#include "DelveSynth.h"
#include "DelveThemeScore.h"
#include "DungeonGameMode.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/ReverbEffect.h"
#include "DelveFloorPlan.h"
#include "Sound/SoundWaveProcedural.h"
#include "HAL/PlatformTime.h"

namespace
{
	constexpr int32 BytesPerSecond = DelveSynth::SampleRate * 2;
	constexpr int32 MaxActiveSounds = 40;

	TArray<uint8> ToBytes(const TArray<int16>& Pcm)
	{
		TArray<uint8> Bytes;
		Bytes.SetNumUninitialized(Pcm.Num() * 2);
		FMemory::Memcpy(Bytes.GetData(), Pcm.GetData(), Pcm.Num() * 2);
		return Bytes;
	}
}

void UDelveAudio::Init(UWorld* InWorld)
{
	World = InWorld;

	// Positional sounds: full volume within 4 m, fading out by 30 m.
	Attenuation = NewObject<USoundAttenuation>(this);
	Attenuation->Attenuation.bAttenuate = true;
	Attenuation->Attenuation.bSpatialize = true;
	Attenuation->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
	Attenuation->Attenuation.AttenuationShapeExtents = FVector(400.f, 0.f, 0.f);
	Attenuation->Attenuation.FalloffDistance = 2600.f;
	// Sounds further off are heard more through the room's echo than directly.
	Attenuation->Attenuation.bEnableReverbSend = true;
	Attenuation->Attenuation.ReverbSendMethod = EReverbSendMethod::Linear;
	Attenuation->Attenuation.ReverbWetLevelMin = 0.25f;
	Attenuation->Attenuation.ReverbWetLevelMax = 0.85f;
	Attenuation->Attenuation.ReverbDistanceMin = 300.f;
	Attenuation->Attenuation.ReverbDistanceMax = 3000.f;
}

UDelveAudio::FAcoustics UDelveAudio::AcousticsFor(const FRoomShape* Shape)
{
	FAcoustics A;
	if (!Shape)
	{
		// Out in the open: barely any echo.
		A.DecayTime = 0.4f;
		A.Gain = 0.06f;
		A.Density = 0.3f;
		A.Diffusion = 1.f;
		return A;
	}
	// Bigger rooms ring for longer: about 0.7 s in a small chamber up to 2.4 s in a great hall.
	const float M2 = Shape->Area / 1e4f;
	const float Size = FMath::Clamp((M2 - 200.f) / 1100.f, 0.f, 1.f);
	A.DecayTime = FMath::Lerp(0.7f, 2.4f, Size);
	A.Gain = FMath::Lerp(0.28f, 0.42f, Size);
	A.Density = 1.f;
	A.Diffusion = 1.f;
	// The first bounce comes off the nearest walls; the reverberant tail builds over the room's length.
	A.ReflectionsDelay = FMath::Clamp(Shape->Width / 34300.f * 0.5f, 0.005f, 0.04f);
	A.LateDelay = FMath::Clamp(Shape->Span / 34300.f * 0.25f, 0.01f, 0.06f);
	if (Shape->bGallery)
	{
		// Long parallel walls: a longer, fluttering echo.
		A.DecayTime += 0.4f;
		A.Diffusion = 0.55f;
		A.LateDelay = FMath::Min(0.09f, A.LateDelay * 1.5f);
	}
	// Rooms that bend round corners break the echo up (it's busier, less clear).
	A.Density = FMath::Clamp(0.8f + 0.1f * Shape->InsideCorners.Num(), 0.8f, 1.f);
	return A;
}

void UDelveAudio::SetRoomAcoustics(const FRoomShape* Shape)
{
	if (!World.IsValid())
	{
		return;
	}
	const FAcoustics A = AcousticsFor(Shape);
	while (RoomReverbs.Num() < 2)
	{
		RoomReverbs.Add(NewObject<UReverbEffect>(this));
	}
	UReverbEffect* Effect = RoomReverbs[NextReverb];
	NextReverb = 1 - NextReverb;
	Effect->DecayTime = A.DecayTime;
	Effect->Density = A.Density;
	Effect->Diffusion = A.Diffusion;
	Effect->Gain = A.Gain;
	Effect->GainHF = 0.75f;
	Effect->DecayHFRatio = A.DecayHFRatio;
	Effect->ReflectionsGain = 0.4f;
	Effect->ReflectionsDelay = A.ReflectionsDelay;
	Effect->LateGain = 1.1f;
	Effect->LateDelay = A.LateDelay;
	// Replaces the last room's echo, fading across so a doorway doesn't click.
	UGameplayStatics::ActivateReverbEffect(World.Get(), Effect, FName(TEXT("DelveRoom")), 1.f, 1.f, 0.6f);
}

UDelveAudio* UDelveAudio::Get(const UObject* WorldContext)
{
	const UWorld* InWorld = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ADungeonGameMode* GM = InWorld ? InWorld->GetAuthGameMode<ADungeonGameMode>() : nullptr;
	return GM ? GM->GetAudio() : nullptr;
}

// ---------------------------------------------------------------------------------------------
// Rendering and caching

const TArray<uint8>& UDelveAudio::SfxBytes(ESfx Sfx, int32 Variant)
{
	const int32 Key = static_cast<int32>(Sfx) * 16 + Variant;
	if (const TArray<uint8>* Found = SfxCache.Find(Key))
	{
		return *Found;
	}
	SfxCache.Add(Key, ToBytes(DelveSounds::Render(Sfx, Variant)));
	return *SfxCache.Find(Key);
}

const TArray<uint8>& UDelveAudio::LoopBytes(bool bMusic, int32 Track)
{
	const int32 Key = (bMusic ? 0 : 100) + Track;
	if (const TArray<uint8>* Found = LoopCache.Find(Key))
	{
		return *Found;
	}
	if (bMusic && Track >= ThemeCodeBase)
	{
		// A floor theme's part: from the background render if there is one, otherwise now.
		const int32 Theme = (Track - ThemeCodeBase) / 10;
		const int32 Part = (Track - ThemeCodeBase) % 10;
		const int32 Slot = Theme * DelveThemeScore::NumParts + Part;
		if (Slot >= 0 && Slot < 40 && PendingTheme[Slot].IsValid())
		{
			LoopCache.Add(Key, PendingTheme[Slot].Get());
			PendingTheme[Slot] = TFuture<TArray<uint8>>();
		}
		else
		{
			LoopCache.Add(Key, ToBytes(DelveThemeScore::RenderPart(Theme, Part)));
		}
		return *LoopCache.Find(Key);
	}
	if (bMusic && Track > 0 && Track < static_cast<int32>(EMusic::Num) && PendingMusic[Track].IsValid())
	{
		// Rendered (or still rendering) in the background: wait for it if it isn't quite done.
		LoopCache.Add(Key, PendingMusic[Track].Get());
		PendingMusic[Track] = TFuture<TArray<uint8>>();
		return *LoopCache.Find(Key);
	}
	LoopCache.Add(Key, ToBytes(bMusic ? DelveSounds::RenderMusic(static_cast<EMusic>(Track)) : DelveSounds::RenderAmbience(static_cast<EAmbience>(Track))));
	return *LoopCache.Find(Key);
}

USoundWaveProcedural* UDelveAudio::MakeWave(const TArray<uint8>& Bytes, bool bLoop)
{
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(DelveSynth::SampleRate);
	Wave->NumChannels = 1;
	Wave->Duration = bLoop ? INDEFINITELY_LOOPING_DURATION : Bytes.Num() / static_cast<float>(BytesPerSecond);
	Wave->SoundGroup = SOUNDGROUP_Default;
	Wave->bLooping = false;
	Wave->QueueAudio(Bytes.GetData(), Bytes.Num());
	return Wave;
}

// ---------------------------------------------------------------------------------------------
// One-shots

float UDelveAudio::BaseVolume(ESfx Sfx) const
{
	switch (Sfx)
	{
	case ESfx::Footstep:
	case ESfx::FootstepGravel:
	case ESfx::FootstepSoft:
	case ESfx::FootstepWet:
	case ESfx::FootstepHollow: return 0.3f;
	case ESfx::WindupSwing:
	case ESfx::WindupSlam:
	case ESfx::WindupDraw:
	case ESfx::WindupCast:
	case ESfx::WindupCharge:
	case ESfx::WindupLeap: return 0.6f;
	case ESfx::Glint:       return 0.5f;
	case ESfx::ComboSteam:
	case ESfx::ComboFreeze:
	case ESfx::ComboShatter:
	case ESfx::ComboConduct:
	case ESfx::ComboFlare:  return 0.75f;
	case ESfx::ComboDouse:  return 0.45f;
	case ESfx::UiMove:      return 0.35f;
	case ESfx::SwingBlade:
	case ESfx::SwingAxe:
	case ESfx::SwingThrust: return 0.55f;
	case ESfx::SwingBladeHeavy:
	case ESfx::SwingBlunt:
	case ESfx::SwingSpin:
	case ESfx::SwingRush:   return 0.62f;
	case ESfx::SwingBluntHeavy: return 0.68f;
	case ESfx::ImpactSlam:  return 0.85f;
	case ESfx::MusicAlarm:  return 0.7f;
	case ESfx::HitBlade:
	case ESfx::HitBlunt:
	case ESfx::HitPierce:   return 0.6f;
	case ESfx::Swing:       return 0.55f;
	case ESfx::SwingHeavy:  return 0.65f;
	case ESfx::Windup:      return 0.45f;
	case ESfx::GoldPickup:  return 0.55f;
	case ESfx::TrialTick:   return 0.6f;
	case ESfx::Dig:         return 0.6f;
	case ESfx::Jump:        return 0.4f;
	case ESfx::Land:        return 0.5f;
	case ESfx::RuneTone:    return 0.7f;
	default:                return 0.85f;
	}
}

bool UDelveAudio::Throttle(ESfx Sfx)
{
	// The same sound twice within a few frames just sounds louder and phasey; skip the repeat.
	const double Now = FPlatformTime::Seconds();
	const int32 Key = static_cast<int32>(Sfx);
	// A few sounds want a longer gap: one discovery jingle per discovery, one "room clear" per room.
	const bool bStep = Sfx == ESfx::Footstep || Sfx == ESfx::FootstepGravel || Sfx == ESfx::FootstepSoft || Sfx == ESfx::FootstepWet || Sfx == ESfx::FootstepHollow;
	const double MinGap = Sfx == ESfx::SecretFound ? 4.0 : Sfx == ESfx::RoomClear ? 1.0 : bStep ? 0.12 : 0.03;
	if (const double* Last = LastPlayed.Find(Key))
	{
		if (Now - *Last < MinGap)
		{
			return true;
		}
	}
	LastPlayed.Add(Key, Now);
	return false;
}

UDelveAudio::FVoice* UDelveAudio::AcquireVoice(double Now)
{
	for (FVoice& Voice : Voices)
	{
		if (Now >= Voice.EndTime && Voice.Component && Voice.Wave)
		{
			return &Voice;
		}
	}
	if (Voices.Num() >= MaxActiveSounds)
	{
		return nullptr;
	}
	UWorld* W = World.Get();
	USoundWaveProcedural* Wave = MakeWave(TArray<uint8>(), false);
	// Not auto-destroyed and not playing yet: a component we keep and reuse.
	UAudioComponent* Component = W ? UGameplayStatics::CreateSound2D(W, Wave, 1.f, 1.f, 0.f, nullptr, false, false) : nullptr;
	if (!Component)
	{
		return nullptr;
	}
	Held.Add(Component);
	Held.Add(Wave);
	FVoice& Voice = Voices.AddDefaulted_GetRef();
	Voice.Component = Component;
	Voice.Wave = Wave;
	return &Voice;
}

void UDelveAudio::PlayOnVoice(ESfx Sfx, int32 Variant, float Volume, const FVector* Location)
{
	if (!World.IsValid() || Throttle(Sfx))
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	FVoice* Voice = AcquireVoice(Now);
	if (!Voice)
	{
		return;   // every voice busy: this one wouldn't be heard over the din anyway
	}
	const int32 Take = Variant >= 0 ? FMath::Min(Variant, DelveSounds::NumVariants(Sfx) - 1) : FMath::RandRange(0, DelveSounds::NumVariants(Sfx) - 1);
	const TArray<uint8>& Bytes = SfxBytes(Sfx, Take);
	UAudioComponent* Component = Voice->Component;
	USoundWaveProcedural* Wave = Voice->Wave;
	Component->Stop();
	Wave->ResetAudio();
	Wave->Duration = Bytes.Num() / static_cast<float>(BytesPerSecond);
	Wave->QueueAudio(Bytes.GetData(), Bytes.Num());
	Component->SetSound(Wave);
	if (Location)
	{
		// In the world: positioned and fading with distance.
		Component->bAllowSpatialization = true;
		Component->bIsUISound = false;
		Component->AttenuationSettings = Attenuation;
		Component->SetWorldLocation(*Location);
	}
	else
	{
		Component->bAllowSpatialization = false;
		Component->bIsUISound = true;   // keeps playing under the pause menu
		Component->AttenuationSettings = nullptr;
	}
	Component->SetVolumeMultiplier(Volume * BaseVolume(Sfx) * SfxVolume * Master);
	Component->Play();
	Voice->EndTime = Now + Bytes.Num() / static_cast<double>(BytesPerSecond) + 0.15;
}

void UDelveAudio::Play(ESfx Sfx, const FVector& Location, float Volume, int32 Variant)
{
	PlayOnVoice(Sfx, Variant, Volume, &Location);
}

void UDelveAudio::PlayUI(ESfx Sfx, float Volume, int32 Variant)
{
	PlayOnVoice(Sfx, Variant, Volume, nullptr);
}

// ---------------------------------------------------------------------------------------------
// Loops

void UDelveAudio::StartLoop(bool bMusic, int32 Track, int32 Layer)
{
	UWorld* W = World.Get();
	if (!W)
	{
		return;
	}
	// A new piece of music: anything already playing on this channel (layers included) fades out.
	if (Layer == 0)
	{
		for (FDelveLoop& Loop : Loops)
		{
			if (Loop.bMusic == bMusic && !Loop.bSpot)   // (place sounds carry on under a new ambience)
			{
				Loop.Target = 0.f;
				Loop.bRetired = true;
			}
		}
	}
	if (Track == 0)
	{
		return;
	}
	const TArray<uint8>& Bytes = LoopBytes(bMusic, Track);
	FDelveLoop Loop;
	Loop.bMusic = bMusic;
	Loop.Track = Track;
	Loop.Wave = MakeWave(Bytes, true);
	Loop.Wave->QueueAudio(Bytes.GetData(), Bytes.Num());   // two copies queued up front
	Loop.Component = UGameplayStatics::CreateSound2D(W, Loop.Wave, 0.f, 1.f, 0.f, nullptr, false, false);
	if (Loop.Component)
	{
		Loop.Component->bIsUISound = true;   // music carries on under the pause menu
		Loop.Component->Play();
	}
	Loop.Fade = 0.f;
	Loop.Layer = Layer;
	Loop.bGivesWayToFight = bMusic && Layer <= 1 && LayerFor(CurrentMusic, 2) != EMusic::None;
	Loop.Target = Layer == 0 ? 1.f : LayerLevel[Layer];
	Loops.Add(Loop);
}

EMusic UDelveAudio::LayerFor(EMusic Track, int32 Layer)
{
	if (Track == EMusic::Dungeon)
	{
		switch (Layer)
		{
		case 1: return EMusic::DungeonTension;
		case 2: return EMusic::DungeonCombat;
		case 3: return EMusic::DungeonDanger;
		default: break;
		}
	}
	if (Track == EMusic::Boss && Layer == 3)
	{
		return EMusic::BossDanger;   // the boss music is already the fight; only danger goes over it
	}
	return EMusic::None;
}

void UDelveAudio::SetMusicIntensity(float Tension, float Combat, float Danger)
{
	LayerLevel[1] = FMath::Clamp(Tension, 0.f, 1.f);
	LayerLevel[2] = FMath::Clamp(Combat, 0.f, 1.f);
	LayerLevel[3] = FMath::Clamp(Danger, 0.f, 1.f);
}

void UDelveAudio::PrewarmMusic()
{
	// The dungeon score takes a second or two to synthesise, so render it on worker threads while
	// the first music plays instead of hitching when the dungeon starts.
	if (bPrewarmed)
	{
		return;
	}
	bPrewarmed = true;
	PendingSfx = Async(EAsyncExecution::ThreadPool, []()
	{
		TArray<TPair<int32, TArray<uint8>>> All;
		for (int32 Index = 0; Index < static_cast<int32>(ESfx::Num); ++Index)
		{
			const ESfx Sfx = static_cast<ESfx>(Index);
			for (int32 Take = 0; Take < DelveSounds::NumVariants(Sfx); ++Take)
			{
				All.Add(TPair<int32, TArray<uint8>>(Index * 16 + Take, ToBytes(DelveSounds::Render(Sfx, Take))));
			}
		}
		return All;
	});
	// Each floor theme's score is prewarmed on its own (PrewarmTheme); here, the boss music.
	for (const EMusic Music : { EMusic::Boss, EMusic::BossDanger })
	{
		const int32 Track = static_cast<int32>(Music);
		if (!LoopCache.Find(Track) && Music != CurrentMusic)
		{
			PendingMusic[Track] = Async(EAsyncExecution::ThreadPool, [Track]()
			{
				return ToBytes(DelveSounds::RenderMusic(static_cast<EMusic>(Track)));
			});
		}
	}
}

int32 UDelveAudio::MusicCode(EMusic Track) const
{
	{
		// The dungeon music always plays a floor theme's score (the crypt's if none is set).
		const int32 Theme = MusicTheme >= 0 ? MusicTheme : 0;
		int32 Part = -1;
		switch (Track)
		{
		case EMusic::Dungeon:        Part = 0; break;
		case EMusic::DungeonTension: Part = 1; break;
		case EMusic::DungeonCombat:  Part = 2; break;
		case EMusic::DungeonDanger:  Part = 3; break;
		default: break;
		}
		if (Part >= 0)
		{
			return ThemeCodeBase + Theme * 10 + Part;
		}
	}
	return static_cast<int32>(Track);
}

void UDelveAudio::SetMusicTheme(int32 Theme)
{
	MusicTheme = Theme >= 0 && Theme < DelveThemeScore::NumThemes ? Theme : -1;
}

void UDelveAudio::PrewarmTheme(int32 Theme, int32 AlsoTheme)
{
	if (Theme < 0 || Theme >= DelveThemeScore::NumThemes)
	{
		return;
	}
	PrewarmedTheme = Theme;
	AlsoPrewarmed = AlsoTheme >= 0 && AlsoTheme < DelveThemeScore::NumThemes ? AlsoTheme : -1;
	RenderThemeAhead(Theme);
	RenderThemeAhead(AlsoPrewarmed);   // (ignores -1)
	EvictThemes();
}

void UDelveAudio::RenderThemeAhead(int32 Theme)
{
	if (Theme < 0 || Theme >= DelveThemeScore::NumThemes)
	{
		return;
	}
	// Build the style sheets here on the game thread first, so two worker threads never race to be the
	// first to initialise them (not every compiler setting makes function statics thread-safe).
	DelveThemeScore::Style(Theme);
	for (int32 Part = 0; Part < DelveThemeScore::NumParts; ++Part)
	{
		const int32 Slot = Theme * DelveThemeScore::NumParts + Part;
		if (!LoopCache.Find(ThemeCodeBase + Theme * 10 + Part) && !PendingTheme[Slot].IsValid())
		{
			PendingTheme[Slot] = Async(EAsyncExecution::ThreadPool, [Theme, Part]()
			{
				return ToBytes(DelveThemeScore::RenderPart(Theme, Part));
			});
		}
	}
}

void UDelveAudio::EvictThemes()
{
	// A theme's score is about 7 MB; keep only the one playing, the one fading out and the next floor's (both
	// stairways' floors, until one is taken).
	for (int32 Theme = 0; Theme < DelveThemeScore::NumThemes; ++Theme)
	{
		if (Theme == MusicTheme || Theme == PlayingTheme || Theme == FadingTheme || Theme == PrewarmedTheme || Theme == AlsoPrewarmed)
		{
			continue;
		}
		for (int32 Part = 0; Part < DelveThemeScore::NumParts; ++Part)
		{
			LoopCache.Remove(ThemeCodeBase + Theme * 10 + Part);
			PendingTheme[Theme * DelveThemeScore::NumParts + Part] = TFuture<TArray<uint8>>();
		}
	}
}

void UDelveAudio::SetMusic(EMusic Track)
{
	// The dungeon music restarts when the floor's theme changes, even though it's still "the dungeon".
	const bool bNewTheme = Track == EMusic::Dungeon && CurrentMusic == EMusic::Dungeon && MusicTheme != PlayingTheme;
	if (Track != CurrentMusic || bNewTheme)
	{
		FadingTheme = PlayingTheme;   // its loops fade out over the next moments: keep it cached till then
		CurrentMusic = Track;
		PlayingTheme = Track == EMusic::Dungeon ? MusicTheme : -1;
		EvictThemes();
		if (Track == EMusic::Dungeon)
		{
			RenderThemeAhead(MusicTheme >= 0 ? MusicTheme : 0);   // if it wasn't prewarmed, at least render the parts side by side
		}
		StartLoop(true, MusicCode(Track));
		// Its fight layers start in the same moment (silent until the fight calls for them) and are
		// the same length, so they stay in step with it for as long as it plays.
		for (int32 Layer = 1; Layer <= 3; ++Layer)
		{
			const EMusic Over = LayerFor(Track, Layer);
			if (Over != EMusic::None)
			{
				StartLoop(true, MusicCode(Over), Layer);
			}
		}
		PrewarmMusic();
	}
}

void UDelveAudio::SetAmbience(EAmbience Ambience)
{
	if (Ambience != CurrentAmbience)
	{
		CurrentAmbience = Ambience;
		StartLoop(false, static_cast<int32>(Ambience));
	}
}

void UDelveAudio::ConfigureSpotAttenuation(USoundAttenuation* Settings, float Radius)
{
	if (!Settings)
	{
		return;
	}
	FSoundAttenuationSettings& A = Settings->Attenuation;
	A.bAttenuate = true;
	A.bSpatialize = true;
	A.AttenuationShape = EAttenuationShape::Sphere;
	A.AttenuationShapeExtents = FVector(Radius * 0.25f, 0.f, 0.f);
	A.FalloffDistance = Radius * 0.75f;
	// Heard from further off, it's muffled, as if round a corner or through a wall.
	A.bAttenuateWithLPF = true;
	A.LPFRadiusMin = Radius * 0.3f;
	A.LPFRadiusMax = Radius;
	A.LPFFrequencyAtMin = 20000.f;
	A.LPFFrequencyAtMax = 1800.f;
}

void UDelveAudio::SetSpots(const TArray<FDelveSpot>& Spots)
{
	// Keep the ones still wanted, fade the rest.
	TArray<bool> Wanted;
	Wanted.Init(true, Spots.Num());
	for (FDelveLoop& Loop : Loops)
	{
		if (!Loop.bSpot || Loop.bRetired)
		{
			continue;
		}
		bool bKeep = false;
		for (int32 i = 0; i < Spots.Num(); ++i)
		{
			if (Wanted[i] && static_cast<int32>(Spots[i].Track) == Loop.Track && FVector::Dist(Spots[i].Location, Loop.SpotLocation) < 1.f)
			{
				Wanted[i] = false;
				bKeep = true;
				break;
			}
		}
		if (!bKeep)
		{
			Loop.Target = 0.f;
			Loop.bRetired = true;
		}
	}
	UWorld* W = World.Get();
	if (!W)
	{
		return;
	}
	for (int32 i = 0; i < Spots.Num(); ++i)
	{
		const FDelveSpot& Spot = Spots[i];
		if (!Wanted[i] || Spot.Track == EAmbience::None)
		{
			continue;
		}
		const TArray<uint8>& Bytes = LoopBytes(false, static_cast<int32>(Spot.Track));
		FDelveLoop Loop;
		Loop.bMusic = false;
		Loop.bSpot = true;
		Loop.Track = static_cast<int32>(Spot.Track);
		Loop.SpotVolume = Spot.Volume;
		Loop.SpotLocation = Spot.Location;
		Loop.Wave = MakeWave(Bytes, true);
		Loop.Wave->QueueAudio(Bytes.GetData(), Bytes.Num());
		USoundAttenuation* Falloff = NewObject<USoundAttenuation>(this);
		ConfigureSpotAttenuation(Falloff, Spot.Radius);
		SpotAttenuations.Add(Falloff);
		Loop.Component = UGameplayStatics::SpawnSoundAtLocation(W, Loop.Wave, Spot.Location, FRotator::ZeroRotator, 0.f, 1.f, 0.f, Falloff, nullptr, false);
		if (Loop.Component)
		{
			Loop.Component->Play();
		}
		Loop.Fade = 0.f;
		Loop.Target = 1.f;
		Loops.Add(Loop);
	}
	// Drop the fall-offs of place sounds that are gone (each loop keeps its own through its component).
	if (SpotAttenuations.Num() > 24)
	{
		SpotAttenuations.RemoveAt(0, SpotAttenuations.Num() - 24);
	}
}

int32 UDelveAudio::NumSpots() const
{
	int32 Count = 0;
	for (const FDelveLoop& Loop : Loops)
	{
		Count += Loop.bSpot && !Loop.bRetired ? 1 : 0;
	}
	return Count;
}

void UDelveAudio::SetVolumes(float InMaster, float InSfx, float InMusic, float InAmbience)
{
	Master = FMath::Clamp(InMaster, 0.f, 1.f);
	SfxVolume = FMath::Clamp(InSfx, 0.f, 1.f);
	MusicVolume = FMath::Clamp(InMusic, 0.f, 1.f);
	AmbienceVolume = FMath::Clamp(InAmbience, 0.f, 1.f);
}

void UDelveAudio::Tick(float DeltaSeconds)
{
	// Real time, so fades and clean-up keep working while the game is paused.
	const double Now = FPlatformTime::Seconds();
	const float Dt = LastTickTime > 0.0 ? FMath::Clamp(static_cast<float>(Now - LastTickTime), 0.f, 0.1f) : 0.f;
	LastTickTime = Now;

	// Collect the sound effects rendered in the background.
	if (PendingSfx.IsValid() && PendingSfx.IsReady())
	{
		for (const TPair<int32, TArray<uint8>>& Rendered : PendingSfx.Get())
		{
			if (!SfxCache.Find(Rendered.Key))
			{
				SfxCache.Add(Rendered.Key, Rendered.Value);
			}
		}
		PendingSfx = TFuture<TArray<TPair<int32, TArray<uint8>>>>();
	}

	// Stop finished one-shots (procedural waves don't end on their own); their voices are then free.
	for (FVoice& Voice : Voices)
	{
		if (Voice.EndTime > 0.0 && Now >= Voice.EndTime)
		{
			Voice.EndTime = 0.0;
			if (Voice.Component)
			{
				Voice.Component->Stop();
			}
		}
	}

	// The fight runs at a faster tempo, so rather than playing over the exploring music it takes over
	// from it: those layers sink as the combat layer swells, and come back as it fades.
	float FightLevel = 0.f;
	for (const FDelveLoop& Loop : Loops)
	{
		if (Loop.bMusic && Loop.Layer == 2 && !Loop.bRetired)
		{
			FightLevel = FMath::Max(FightLevel, Loop.Fade);
		}
	}

	// Keep loops fed and faded.
	for (int32 i = Loops.Num() - 1; i >= 0; --i)
	{
		FDelveLoop& Loop = Loops[i];
		float Speed = Loop.bMusic ? 0.5f : 0.4f;
		if (Loop.Layer > 0 && !Loop.bRetired)
		{
			// Fight layers follow the fight: combat kicks in fast and lingers as it fades, tension and
			// danger swell and ebb more gently.
			Loop.Target = LayerLevel[Loop.Layer];
			const bool bRising = Loop.Target > Loop.Fade;
			Speed = Loop.Layer == 2 ? (bRising ? 1.4f : 0.22f) : (bRising ? 0.6f : 0.3f);
		}
		Loop.Fade = FMath::FInterpConstantTo(Loop.Fade, Loop.Target, Dt, Speed);
		if (Loop.Target <= 0.f && Loop.Fade <= 0.f && (Loop.Layer == 0 || Loop.bRetired))
		{
			if (Loop.Component)
			{
				// Gone for good: destroy it too, or the stopped component (made not to destroy itself) would
				// stay in the world holding its wave and the seconds of audio queued on it.
				Loop.Component->Stop();
				Loop.Component->DestroyComponent();
			}
			Loops.RemoveAt(i);
			continue;
		}
		if (Loop.Wave && Loop.Wave->GetAvailableAudioByteCount() < BytesPerSecond * 3)
		{
			const TArray<uint8>& Bytes = LoopBytes(Loop.bMusic, Loop.Track);
			Loop.Wave->QueueAudio(Bytes.GetData(), Bytes.Num());
		}
		if (Loop.Component)
		{
			const float GiveWay = Loop.bGivesWayToFight ? 1.f - FightLevel : 1.f;
			Loop.Component->SetVolumeMultiplier(Loop.Fade * GiveWay * Loop.SpotVolume * Master * (Loop.bMusic ? MusicVolume : AmbienceVolume));
		}
	}
}

namespace Delve
{
	void Sfx(const UObject* WorldContext, ESfx Sound, const FVector& Location, float Volume, int32 Variant)
	{
		if (UDelveAudio* Audio = UDelveAudio::Get(WorldContext))
		{
			Audio->Play(Sound, Location, Volume, Variant);
		}
	}

	void RoomAcoustics(const UObject* WorldContext, const FRoomShape* Shape)
	{
		if (UDelveAudio* Audio = UDelveAudio::Get(WorldContext))
		{
			Audio->SetRoomAcoustics(Shape);
		}
	}

	void UiSfx(const UObject* WorldContext, ESfx Sound, float Volume)
	{
		if (UDelveAudio* Audio = UDelveAudio::Get(WorldContext))
		{
			Audio->PlayUI(Sound, Volume);
		}
	}
}

ESfx Delve::ComboSound(EElementCombo Combo)
{
	switch (Combo)
	{
	case EElementCombo::Steam:     return ESfx::ComboSteam;
	case EElementCombo::Freeze:    return ESfx::ComboFreeze;
	case EElementCombo::Shatter:   return ESfx::ComboShatter;
	case EElementCombo::Conduct:   return ESfx::ComboConduct;
	case EElementCombo::Flare:     return ESfx::ComboFlare;
	default:                       return ESfx::ComboDouse;   // douse and cauterise: a sizzle
	}
}

namespace
{
	enum class EWeaponFamily : uint8 { Fists, Blade, Axe, Blunt, Spear };

	EWeaponFamily FamilyOf(EItemType Type)
	{
		switch (Type)
		{
		case EItemType::ShortSword:
		case EItemType::Longsword:
		case EItemType::TwoHandedSword:     return EWeaponFamily::Blade;
		case EItemType::BattleAxe:          return EWeaponFamily::Axe;
		case EItemType::Halberd:            return EWeaponFamily::Axe;    // its sweeps; its stabs are thrusts
		case EItemType::Mace:
		case EItemType::Warhammer:
		case EItemType::TwoHandedWarhammer: return EWeaponFamily::Blunt;
		case EItemType::Trident:            return EWeaponFamily::Spear;
		default:                            return EWeaponFamily::Fists;
		}
	}
}

ESfx Delve::WeaponSwingSound(EItemType Type, const FWeaponMove& Move, bool bHeavy)
{
	const EWeaponFamily Family = FamilyOf(Type);
	if (Family == EWeaponFamily::Fists)
	{
		return bHeavy ? ESfx::SwingHeavy : ESfx::Swing;
	}
	if (Move.Spin > 0.f)
	{
		return ESfx::SwingSpin;
	}
	if (Move.IsStab())
	{
		return ESfx::SwingThrust;
	}
	switch (Family)
	{
	case EWeaponFamily::Blade: return bHeavy ? ESfx::SwingBladeHeavy : ESfx::SwingBlade;
	case EWeaponFamily::Axe:   return bHeavy ? ESfx::SwingBluntHeavy : ESfx::SwingAxe;
	case EWeaponFamily::Blunt: return bHeavy ? ESfx::SwingBluntHeavy : ESfx::SwingBlunt;
	default:                   return ESfx::SwingThrust;
	}
}

ESfx Delve::WeaponHitSound(EItemType Type, const FWeaponMove& Move)
{
	const EWeaponFamily Family = FamilyOf(Type);
	if (Family == EWeaponFamily::Fists)
	{
		return ESfx::Num;   // the body's own sound is enough
	}
	if (Move.IsStab() || Family == EWeaponFamily::Spear)
	{
		return ESfx::HitPierce;
	}
	return Family == EWeaponFamily::Blunt || Move.Shape == EMoveShape::Slam ? ESfx::HitBlunt : ESfx::HitBlade;
}

Delve::FFightMood Delve::FightMood(int32 MonstersNear, bool bFighting, float HealthFraction)
{
	FFightMood Mood;
	Mood.Tension = MonstersNear > 0 ? 1.f : 0.f;
	Mood.Combat = bFighting && MonstersNear > 0 ? 1.f : 0.f;   // once the last one falls, the fight's over
	Mood.Danger = FMath::Clamp((0.55f - HealthFraction) / 0.35f, 0.f, 1.f) * (MonstersNear > 0 ? 1.f : 0.5f);
	return Mood;
}
