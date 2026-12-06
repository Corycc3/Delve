#pragma once

#include "CoreMinimal.h"
#include "Async/Async.h"
#include "UObject/Object.h"
#include "DelveSounds.h"
#include "DelveElements.h"
#include "DelveMoves.h"
#include "DelveThemeScore.h"
#include "DelveAudio.generated.h"

class UAudioComponent;
class USoundWaveProcedural;
class USoundAttenuation;
class UWorld;
struct FRoomShape;

/** A looping track (music or ambience) that is kept fed and faded in and out. */
USTRUCT()
struct FDelveLoop
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UAudioComponent> Component;

	UPROPERTY()
	TObjectPtr<USoundWaveProcedural> Wave;

	bool bMusic = true;
	int32 Track = 0;
	float Fade = 0.f;
	float Target = 1.f;
	/** 0: the music itself. 1-3: a fight layer over it (tension, combat, danger), following the fight. */
	int32 Layer = 0;
	bool bGivesWayToFight = false;   // the exploring music and its tension layer fade out as the (faster) fight comes in
	/** Its music has changed: fade out and go, whatever the fight is doing. */
	bool bRetired = false;
	/** Belongs to a place (see UDelveAudio::SetSpots): heard in the world, fading with distance. */
	bool bSpot = false;
	float SpotVolume = 1.f;
	FVector SpotLocation = FVector::ZeroVector;
};

/** A sound that belongs to a place, such as the smithy's hammering or the inn's fiddle: it loops there and you hear it as you come near. */
struct FDelveSpot
{
	EAmbience Track = EAmbience::None;
	FVector Location = FVector::ZeroVector;
	/** Full volume within a quarter of this, fading to nothing at it (and muffling as it fades). */
	float Radius = 1800.f;
	float Volume = 1.f;
};

/**
 * Plays Delve's synthesised sounds. Effects are rendered on first use and cached; each play streams
 * the cached samples into a fresh procedural wave. Music and ambience loops are re-queued as they
 * run low and cross-fade when the track changes.
 */
UCLASS()
class DELVE_API UDelveAudio : public UObject
{
	GENERATED_BODY()

public:
	void Init(UWorld* InWorld);
	void Tick(float DeltaSeconds);

	/** A sound in the world: quieter with distance. Variant -1 picks a take at random. */
	void Play(ESfx Sfx, const FVector& Location, float Volume = 1.f, int32 Variant = -1);

	/** How a room sounds: a tight dry box, a booming hall, a gallery with a fluttering echo. */
	struct FAcoustics
	{
		float DecayTime = 1.f;          // seconds for the echo to die away
		float Density = 1.f;
		float Diffusion = 1.f;          // lower: separate, fluttering reflections (long parallel walls)
		float Gain = 0.3f;              // how much echo
		float DecayHFRatio = 0.8f;      // highs die faster than lows in stone rooms
		float ReflectionsDelay = 0.01f; // first bounce
		float LateDelay = 0.02f;
	};
	/** The echo for a room of this shape (null: outdoors, in town). */
	static FAcoustics AcousticsFor(const FRoomShape* Shape);
	/** Moves the world's echo to this room's (fading over a moment); null for outdoors. */
	void SetRoomAcoustics(const FRoomShape* Shape);
	/** A flat interface sound; keeps playing while the game is paused. */
	void PlayUI(ESfx Sfx, float Volume = 1.f, int32 Variant = -1);

	void SetMusic(EMusic Track);
	/** Which floor theme's score the dungeon music plays (-1: the general one). Takes effect on the next
	 *  SetMusic, restarting the dungeon music if it was playing another theme's. */
	void SetMusicTheme(int32 Theme);
	/** Starts rendering a theme's score on worker threads, ahead of the floor that needs it. AlsoTheme: a second
	 *  one, while either of two stairways could be taken (both stay cached until the next call). */
	void PrewarmTheme(int32 Theme, int32 AlsoTheme = -1);
	/** Starts rendering any of a theme's parts not yet cached or rendering, all four in parallel. */
	void RenderThemeAhead(int32 Theme);
	/** The loop code a piece of music plays as: themed dungeon parts get their own codes. */
	int32 MusicCode(EMusic Track) const;
	static constexpr int32 ThemeCodeBase = 1000;
	/**
	 * How the fight is going (0-1 each): tension (monsters about), combat (fighting now) and danger
	 * (low health). The layers over the dungeon and boss music fade towards these.
	 */
	void SetMusicIntensity(float Tension, float Combat, float Danger);
	/** The layers that go with a piece of music, by layer (1 tension, 2 combat, 3 danger); None where it has none. */
	static EMusic LayerFor(EMusic Track, int32 Layer);
	void SetAmbience(EAmbience Ambience);
	/** The places that make their own sounds (town). Starts the new ones and fades out any no longer
	 *  listed; an empty list fades them all (going down into the dungeon). Calling again with the same
	 *  places changes nothing. */
	void SetSpots(const TArray<FDelveSpot>& Spots);
	/** How many place sounds are playing (not fading out). */
	int32 NumSpots() const;
	/** The fall-off for a place sound of this reach. */
	static void ConfigureSpotAttenuation(USoundAttenuation* Settings, float Radius);
	EMusic GetMusic() const { return CurrentMusic; }

	/** 0-1 each. Applied to new sounds immediately and to running loops on the next tick. */
	void SetVolumes(float InMaster, float InSfx, float InMusic, float InAmbience);

	/** Finds the game's audio player from anything in the world. */
	static UDelveAudio* Get(const UObject* WorldContext);

private:
	USoundWaveProcedural* MakeWave(const TArray<uint8>& Bytes, bool bLoop);
	const TArray<uint8>& SfxBytes(ESfx Sfx, int32 Variant);
	const TArray<uint8>& LoopBytes(bool bMusic, int32 Track);
	void StartLoop(bool bMusic, int32 Track, int32 Layer = 0);
	float BaseVolume(ESfx Sfx) const;
	bool Throttle(ESfx Sfx);

	/** A reusable voice for one-shots: an audio component and the procedural wave it plays, refilled
	 *  for each sound instead of creating (and later collecting) two new objects per sound. */
	struct FVoice
	{
		TObjectPtr<UAudioComponent> Component;
		TObjectPtr<USoundWaveProcedural> Wave;
		double EndTime = 0.0;
	};
	/** A free voice (finished, or never used), making one if the pool isn't full; nullptr if all are busy. */
	FVoice* AcquireVoice(double Now);
	void PlayOnVoice(ESfx Sfx, int32 Variant, float Volume, const FVector* Location);

	TWeakObjectPtr<UWorld> World;

	/** The room echo: two effects, alternated, so the one playing is never changed under it (held here so it isn't collected). */
	UPROPERTY()
	TArray<TObjectPtr<class UReverbEffect>> RoomReverbs;
	int32 NextReverb = 0;

	UPROPERTY()
	TObjectPtr<USoundAttenuation> Attenuation;

	/** One fall-off per place sound (they differ in reach). */
	UPROPERTY()
	TArray<TObjectPtr<USoundAttenuation>> SpotAttenuations;

	UPROPERTY()
	TArray<FDelveLoop> Loops;

	/** Keeps the voices' components and waves alive (the voice list itself isn't reflected). */
	UPROPERTY()
	TArray<TObjectPtr<UObject>> Held;

	TArray<FVoice> Voices;
	TMap<int32, TArray<uint8>> SfxCache;
	/** Every sound effect, rendered on a worker thread at start-up so no sound hitches the first time it plays. */
	TFuture<TArray<TPair<int32, TArray<uint8>>>> PendingSfx;
	double LastTickTime = 0.0;
	TMap<int32, TArray<uint8>> LoopCache;
	/** Boss music rendered on a worker thread ahead of need (see PrewarmMusic), collected by LoopBytes. */
	TFuture<TArray<uint8>> PendingMusic[static_cast<int32>(EMusic::Num)];
	bool bPrewarmed = false;
	void PrewarmMusic();
	/** Each theme's four parts, rendering in the background (theme * 4 + part). */
	TFuture<TArray<uint8>> PendingTheme[DelveThemeScore::NumThemes * DelveThemeScore::NumParts];
	int32 MusicTheme = -1;      // the theme the next dungeon music uses
	int32 PlayingTheme = -1;    // the theme of the dungeon music playing now
	int32 FadingTheme = -1;     // the theme whose music is fading out
	int32 PrewarmedTheme = -1;  // the next floor's, rendering ahead
	int32 AlsoPrewarmed = -1;   // the other stairway's floor, rendering ahead too
	/** Drops cached scores of themes that aren't playing, fading out or coming up. */
	void EvictThemes();
	TMap<int32, double> LastPlayed;

	EMusic CurrentMusic = EMusic::None;
	float LayerLevel[4] = { 1.f, 0.f, 0.f, 0.f };
	EAmbience CurrentAmbience = EAmbience::None;
	float Master = 0.8f;
	float SfxVolume = 1.f;
	float MusicVolume = 0.55f;
	float AmbienceVolume = 0.6f;
};

namespace Delve
{
	/** Shorthands: play a world sound / an interface sound if the audio player exists. */
	void Sfx(const UObject* WorldContext, ESfx Sound, const FVector& Location, float Volume = 1.f, int32 Variant = -1);
	void UiSfx(const UObject* WorldContext, ESfx Sound, float Volume = 1.f);
	/** The room you're in now sets the echo (null: outdoors). */
	void RoomAcoustics(const UObject* WorldContext, const FRoomShape* Shape);
	/** The sound of an element reaction. */
	ESfx ComboSound(EElementCombo Combo);
	/** How the fight should sound: the levels for the music's tension, combat and danger layers. */
	struct FFightMood
	{
		float Tension = 0.f;
		float Combat = 0.f;
		float Danger = 0.f;
	};
	/**
	 * MonstersNear: living monsters close by. bFighting: one is on you or has hurt you lately (held a few
	 * seconds). HealthFraction: your health, 0-1. Danger rises below about half health, and stays
	 * fainter when nothing's around.
	 */
	FFightMood FightMood(int32 MonstersNear, bool bFighting, float HealthFraction);
	/** The whoosh of a weapon's move: blades whistle, axes and maces rush, points hiss, spins whirl. */
	ESfx WeaponSwingSound(EItemType Type, const FWeaponMove& Move, bool bHeavy);
	/** The weapon's own layer on a hit (slice, thud or stab), on top of the body's sound; ESfx::Num for none. */
	ESfx WeaponHitSound(EItemType Type, const FWeaponMove& Move);
}
