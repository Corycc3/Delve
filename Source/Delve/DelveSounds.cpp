#include "DelveSounds.h"
#include "DelveSynth.h"
#include "DelveThemeScore.h"

namespace DelveSounds
{
	// Inside the namespace, not at file scope: Unreal merges .cpp files into one for a unity build, and a
	// file-scope using-directive would leak into every file after this one.
	using namespace DelveSynth;

	namespace
	{
		const TArray<float> MetalRatios = { 1.f, 2.76f, 5.4f, 8.93f };
		const TArray<float> BellRatios = { 1.f, 2.f, 3.01f, 4.2f, 5.43f };
		const TArray<float> WoodRatios = { 1.f, 2.57f, 4.1f };
		const TArray<float> GlassRatios = { 1.f, 2.32f, 4.25f };

		/** A small rising arpeggio of bell notes (semitones from A4). */
		void Arpeggio(FBuffer& B, float Start, const TArray<float>& Notes, float Step, float Amp, float Decay = 3.f)
		{
			for (int32 i = 0; i < Notes.Num(); ++i)
			{
				B.Bell(Start + i * Step, Note(Notes[i]), Amp, Decay, BellRatios);
			}
		}

		void Thud(FBuffer& B, float Start, float Freq, float Amp, float Length = 0.18f)
		{
			B.Tone(Start, Length, Freq * 1.8f, Freq, Amp, EWave::Sine, 0.001f, 18.f);
			B.Noise(Start, Length * 0.6f, Amp * 0.5f, 900.f, 300.f, 0, 0.2f, 0.001f, 30.f);
		}

		void Crumble(FBuffer& B, float Start, float Duration, int32 Pieces, float Amp, float Freq)
		{
			for (int32 i = 0; i < Pieces; ++i)
			{
				const float T = Start + Duration * FMath::Abs(B.Rand()) * FMath::Abs(B.Rand());
				const float F = Freq * (0.6f + 0.8f * FMath::Abs(B.Rand()));
				B.Noise(T, 0.06f, Amp * (0.4f + 0.6f * FMath::Abs(B.Rand())), F, F * 0.7f, 1, 0.6f, 0.001f, 45.f);
			}
		}
	}

	int32 NumVariants(ESfx Sfx)
	{
		switch (Sfx)
		{
		case ESfx::FootstepGravel: case ESfx::FootstepSoft: case ESfx::FootstepWet: case ESfx::FootstepHollow:
		case ESfx::Footstep: case ESfx::Swing: case ESfx::HitFlesh: case ESfx::HitBone: case ESfx::HitMetal:
		case ESfx::SwingBlade: case ESfx::SwingAxe: case ESfx::SwingBlunt: case ESfx::SwingThrust: case ESfx::HitBlade: case ESfx::HitBlunt: case ESfx::HitPierce:
		case ESfx::PlayerHurt: case ESfx::GoldPickup: case ESfx::Groan: case ESfx::Growl: case ESfx::Screech:
		case ESfx::PotShatter: case ESfx::CrateBreak: case ESfx::Dig: case ESfx::Squelch: case ESfx::Rattle:
		case ESfx::DoorCreak: case ESfx::DoorSlam:
			return 3;
		case ESfx::RuneTone:
			return 4;   // one note per plate
		default:
			return 1;
		}
	}

	const TCHAR* Name(ESfx Sfx)
	{
		static const TCHAR* const Names[] =
		{
			TEXT("UiMove"), TEXT("UiConfirm"), TEXT("UiBack"), TEXT("UiError"), TEXT("UiOpen"), TEXT("UiClose"), TEXT("Coin"), TEXT("Equip"), TEXT("Unequip"), TEXT("ItemDrop"), TEXT("Anvil"),
			TEXT("Footstep"), TEXT("Swing"), TEXT("SwingHeavy"), TEXT("HitFlesh"), TEXT("HitBone"), TEXT("HitMetal"), TEXT("Block"), TEXT("Parry"), TEXT("GuardBreak"), TEXT("Roll"), TEXT("Jump"), TEXT("Land"),
			TEXT("PlayerHurt"), TEXT("PlayerDeath"), TEXT("Drink"),
			TEXT("Groan"), TEXT("Rattle"), TEXT("Squelch"), TEXT("Growl"), TEXT("Screech"), TEXT("Hiss"), TEXT("Rumble"), TEXT("Roar"), TEXT("Chant"), TEXT("EnemyDeath"), TEXT("Windup"),
			TEXT("ProjectileFire"), TEXT("ProjectileHit"), TEXT("Explosion"), TEXT("Summon"),
			TEXT("GateOpen"), TEXT("GateSlam"), TEXT("GateUnlock"), TEXT("KeyPickup"), TEXT("GoldPickup"), TEXT("GearPickup"), TEXT("DraughtPickup"),
			TEXT("ChestOpen"), TEXT("ChestSealed"), TEXT("MimicReveal"), TEXT("WallCrumble"), TEXT("PotShatter"), TEXT("CrateBreak"), TEXT("Dig"), TEXT("CacheFound"),
			TEXT("LeverClick"), TEXT("StoneGrind"), TEXT("RuneTone"), TEXT("RuneFail"), TEXT("TrialStart"), TEXT("TrialTick"), TEXT("TrialSuccess"), TEXT("TrialFail"),
			TEXT("ShrineBless"), TEXT("Portal"), TEXT("Stairs"), TEXT("RoomClear"), TEXT("BossDefeated"), TEXT("SecretFound"),
			TEXT("WindupSwing"), TEXT("WindupSlam"), TEXT("WindupDraw"), TEXT("WindupCast"), TEXT("WindupCharge"), TEXT("WindupLeap"), TEXT("Glint"),
			TEXT("FootstepGravel"), TEXT("FootstepSoft"), TEXT("FootstepWet"), TEXT("FootstepHollow"),
			TEXT("ComboSteam"), TEXT("ComboFreeze"), TEXT("ComboShatter"), TEXT("ComboConduct"), TEXT("ComboFlare"), TEXT("ComboDouse"),
			TEXT("SwingBlade"), TEXT("SwingBladeHeavy"), TEXT("SwingAxe"), TEXT("SwingBlunt"), TEXT("SwingBluntHeavy"), TEXT("SwingThrust"), TEXT("SwingSpin"), TEXT("SwingRush"), TEXT("ImpactSlam"), TEXT("HitBlade"), TEXT("HitBlunt"), TEXT("HitPierce"),
			TEXT("MusicAlarm"),
			TEXT("DoorCreak"), TEXT("DoorSlam"),
		};
		static_assert(sizeof(Names) / sizeof(Names[0]) == static_cast<int32>(ESfx::Num), "Sound names out of step with ESfx");
		return Names[FMath::Clamp(static_cast<int32>(Sfx), 0, static_cast<int32>(ESfx::Num) - 1)];
	}

	TArray<int16> Render(ESfx Sfx, int32 Variant)
	{
		const float V = static_cast<float>(Variant);
		const uint32 Seed = static_cast<uint32>(Sfx) * 97u + static_cast<uint32>(Variant) * 13u + 7u;

		switch (Sfx)
		{
		// ---- Interface ---------------------------------------------------------------------
		case ESfx::UiMove:
		{
			FBuffer B(0.05f, Seed);
			B.Tone(0.f, 0.04f, 1500.f, 1400.f, 0.5f, EWave::Triangle, 0.001f, 60.f);
			B.Finish(0.5f);
			return B.ToPCM();
		}
		case ESfx::UiConfirm:
		{
			FBuffer B(0.22f, Seed);
			B.Tone(0.f, 0.08f, Note(3), Note(3), 0.5f, EWave::Triangle, 0.002f, 20.f);
			B.Tone(0.07f, 0.14f, Note(10), Note(10), 0.5f, EWave::Triangle, 0.002f, 14.f);
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case ESfx::UiBack:
		{
			FBuffer B(0.2f, Seed);
			B.Tone(0.f, 0.08f, Note(8), Note(8), 0.5f, EWave::Triangle, 0.002f, 20.f);
			B.Tone(0.07f, 0.12f, Note(1), Note(1), 0.5f, EWave::Triangle, 0.002f, 16.f);
			B.Finish(0.55f);
			return B.ToPCM();
		}
		case ESfx::UiError:
		{
			FBuffer B(0.25f, Seed);
			B.Tone(0.f, 0.22f, 140.f, 120.f, 0.5f, EWave::Square, 0.002f, 6.f, 22.f, 0.05f);
			B.Finish(0.5f);
			return B.ToPCM();
		}
		case ESfx::UiOpen:
		case ESfx::UiClose:
		{
			const bool bOpen = Sfx == ESfx::UiOpen;
			FBuffer B(0.22f, Seed);
			B.Noise(0.f, 0.2f, 0.6f, bOpen ? 600.f : 2200.f, bOpen ? 2400.f : 500.f, 1, 0.6f, 0.04f, 6.f);
			B.Tone(0.f, 0.12f, bOpen ? Note(-5) : Note(2), bOpen ? Note(2) : Note(-5), 0.25f, EWave::Sine, 0.01f, 12.f);
			B.Finish(0.45f);
			return B.ToPCM();
		}
		case ESfx::Coin:
		{
			FBuffer B(0.5f, Seed);
			B.Bell(0.f, 2350.f, 0.6f, 9.f, GlassRatios);
			B.Bell(0.07f, 3150.f, 0.45f, 10.f, GlassRatios);
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case ESfx::Equip:
		case ESfx::Unequip:
		{
			const bool bOn = Sfx == ESfx::Equip;
			FBuffer B(0.35f, Seed);
			B.Noise(0.f, 0.08f, 0.6f, 2500.f, 1200.f, 1, 0.4f, 0.002f, 30.f);
			B.Bell(0.02f, bOn ? 820.f : 620.f, bOn ? 0.5f : 0.3f, 14.f, MetalRatios);
			B.Noise(0.1f, 0.15f, 0.3f, 700.f, 400.f, 1, 0.3f, 0.01f, 12.f);   // leather settling
			B.Finish(bOn ? 0.6f : 0.45f);
			return B.ToPCM();
		}
		case ESfx::ItemDrop:
		{
			FBuffer B(0.3f, Seed);
			Thud(B, 0.f, 110.f, 0.8f, 0.2f);
			B.Bell(0.01f, 700.f, 0.15f, 20.f, MetalRatios);
			B.Finish(0.55f);
			return B.ToPCM();
		}
		case ESfx::Anvil:
		{
			FBuffer B(1.2f, Seed);
			B.Noise(0.f, 0.05f, 0.8f, 5000.f, 2000.f, 2, 0.2f, 0.0005f, 60.f);
			B.Bell(0.f, 1180.f, 0.8f, 3.5f, { 1.f, 2.41f, 3.89f, 5.33f, 7.12f });
			B.Bell(0.f, 590.f, 0.3f, 5.f, MetalRatios);
			B.Finish(0.75f);
			return B.ToPCM();
		}

		// ---- Wind-ups: each kind of attack has its own tell -------------------------------------
		case ESfx::WindupSwing:
		{
			// A weapon drawn back: a rising whoosh with a scrape of metal under it.
			FBuffer B(0.5f, Seed);
			B.Noise(0.f, 0.48f, 0.7f, 350.f, 1700.f, 1, 0.7f, 0.42f, 0.f);
			B.Tone(0.05f, 0.4f, 820.f, 1250.f, 0.08f, EWave::Saw, 0.3f, 0.f);
			B.Finish(0.45f);
			return B.ToPCM();
		}
		case ESfx::WindupSlam:
		{
			// Something heavy hauled up: a deep rising groan of weight.
			FBuffer B(0.7f, Seed);
			B.Noise(0.f, 0.68f, 0.8f, 70.f, 260.f, 0, 0.4f, 0.55f, 0.f, true);
			B.Tone(0.f, 0.66f, 48.f, 82.f, 0.5f, EWave::Sine, 0.5f, 0.f);
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case ESfx::WindupDraw:
		{
			// A bowstring drawn: creaks coming faster as it bends, and a taut hum.
			FBuffer B(0.5f, Seed);
			float T = 0.f;
			for (int32 i = 0; i < 9; ++i)
			{
				B.Noise(T, 0.025f, 0.5f, 1400.f, 900.f, 1, 0.8f, 0.001f, 60.f);
				T += 0.075f - i * 0.006f;
			}
			B.Tone(0.f, 0.48f, 210.f, 260.f, 0.12f, EWave::Triangle, 0.3f, 0.f);
			B.Finish(0.45f);
			return B.ToPCM();
		}
		case ESfx::WindupCast:
		{
			// Power gathering: a shimmering tone climbing, a sparkle at the top.
			FBuffer B(0.7f, Seed);
			B.Tone(0.f, 0.65f, 420.f, 1250.f, 0.3f, EWave::Sine, 0.4f, 0.f, 9.f, 0.03f);
			B.Tone(0.f, 0.65f, 630.f, 1880.f, 0.15f, EWave::Triangle, 0.45f, 0.f, 11.f, 0.03f);
			B.Bell(0.55f, 2600.f, 0.15f, 7.f, { 1.f, 2.4f, 3.9f });
			B.Finish(0.45f);
			return B.ToPCM();
		}
		case ESfx::WindupCharge:
		{
			// A snort and two scraping stamps.
			FBuffer B(0.6f, Seed);
			B.Noise(0.f, 0.18f, 0.6f, 900.f, 400.f, 1, 0.5f, 0.01f, 10.f);
			B.Drum(0.25f, 60.f, 0.7f, 18.f, 0.3f, 900.f);
			B.Drum(0.45f, 55.f, 0.8f, 16.f, 0.35f, 800.f);
			B.Noise(0.25f, 0.3f, 0.25f, 600.f, 300.f, 0, 0.3f, 0.01f, 9.f);
			B.Finish(0.55f);
			return B.ToPCM();
		}
		case ESfx::WindupLeap:
		{
			// Crouching to spring: a low straining grunt and air drawn in.
			FBuffer B(0.5f, Seed);
			B.Voice(0.f, 0.4f, 95.f, 120.f, 0.5f, 500.f, 1100.f, 0.4f);
			B.Noise(0.15f, 0.33f, 0.3f, 300.f, 1500.f, 1, 0.6f, 0.25f, 0.f);
			B.Finish(0.5f);
			return B.ToPCM();
		}
		case ESfx::Glint:
		{
			FBuffer B(0.3f, Seed);
			B.Bell(0.f, 3400.f, 0.5f, 18.f, { 1.f, 1.5f, 2.7f });
			B.Finish(0.35f);
			return B.ToPCM();
		}

		// ---- Footsteps on other ground -----------------------------------------------------------
		case ESfx::MusicAlarm:
		{
			// A fight breaks out: a rising tabor roll into a big frame-drum hit and a low piano octave crash.
			FBuffer B(2.5f, Seed);
			for (int32 k = 0; k < 8; ++k)
			{
				const float Amp = 0.15f + 0.03f * k;
				B.Tone(k * 0.04f, 0.2f, 190.f, 190.f, Amp * 0.6f, EWave::Sine, 0.001f, 30.f);
				B.Noise(k * 0.04f, 0.25f, Amp * 0.7f, 3000.f, 2600.f, 1, 0.3f, 0.001f, 22.f);
			}
			B.Drum(0.32f, 70.f, 1.f, 6.f, 0.25f, 800.f);
			for (float N : { -36.f, -24.f, -12.f, -5.f })
			{
				B.Piano(0.32f, Note(N), 0.3f, 1.8f);
			}
			B.Room(0.2f);
			B.Finish(0.7f);
			return B.ToPCM();
		}

		// ---- Weapons ---------------------------------------------------------------------------------
		case ESfx::SwingBlade:
		case ESfx::SwingBladeHeavy:
		{
			// A thin, keen whistle of an edge cutting air (the heavy one longer and lower).
			const bool bHeavy = Sfx == ESfx::SwingBladeHeavy;
			const float Len = bHeavy ? 0.36f : 0.22f;
			FBuffer B(Len, Seed);
			B.Noise(0.f, Len, 0.7f, bHeavy ? 900.f : 1800.f + V * 150.f, bHeavy ? 2600.f : 3800.f, 1, 0.82f, Len * 0.5f, 5.f);
			B.Noise(Len * 0.25f, Len * 0.6f, 0.35f, bHeavy ? 3000.f : 5200.f, bHeavy ? 1800.f : 3200.f, 1, 0.85f, 0.01f, 10.f);
			if (bHeavy)
			{
				B.Noise(0.f, Len, 0.45f, 200.f, 600.f, 0, 0.5f, Len * 0.5f, 4.f);
			}
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case ESfx::SwingAxe:
		{
			// A chunky, wide-bladed whoosh.
			FBuffer B(0.3f, Seed);
			B.Noise(0.f, 0.3f, 0.85f, 420.f + V * 60.f, 1300.f, 1, 0.65f, 0.14f, 5.f);
			B.Noise(0.05f, 0.2f, 0.35f, 160.f, 380.f, 0, 0.4f, 0.1f, 6.f);
			B.Finish(0.62f);
			return B.ToPCM();
		}
		case ESfx::SwingBlunt:
		case ESfx::SwingBluntHeavy:
		{
			// A deep, heavy rush of air from a weighted head.
			const bool bHeavy = Sfx == ESfx::SwingBluntHeavy;
			const float Len = bHeavy ? 0.5f : 0.34f;
			FBuffer B(Len, Seed);
			B.Noise(0.f, Len, 1.f, bHeavy ? 110.f : 180.f + V * 30.f, bHeavy ? 420.f : 620.f, 0, 0.55f, Len * 0.55f, 4.f, true);
			B.Noise(Len * 0.3f, Len * 0.5f, 0.3f, 700.f, 400.f, 1, 0.5f, 0.05f, 7.f);
			B.Finish(bHeavy ? 0.72f : 0.65f);
			return B.ToPCM();
		}
		case ESfx::SwingThrust:
		{
			// A short, sharp hiss of a point driven forward.
			FBuffer B(0.15f, Seed);
			B.Noise(0.f, 0.15f, 0.8f, 2800.f + V * 200.f, 1300.f, 1, 0.7f, 0.02f, 14.f);
			B.Noise(0.f, 0.08f, 0.3f, 300.f, 200.f, 0, 0.4f, 0.005f, 20.f);
			B.Finish(0.55f);
			return B.ToPCM();
		}
		case ESfx::SwingSpin:
		{
			// Whirling: the whoosh comes round twice, rising and falling as the blade passes.
			FBuffer B(0.8f, Seed);
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				const float T = Pass * 0.36f;
				B.Noise(T, 0.36f, 0.8f, 350.f, 1600.f, 1, 0.7f, 0.16f, 6.f);
				B.Noise(T + 0.16f, 0.22f, 0.5f, 1600.f, 500.f, 1, 0.7f, 0.02f, 7.f);
			}
			B.Finish(0.65f);
			return B.ToPCM();
		}
		case ESfx::SwingRush:
		{
			// A charge or a dash: a quick scuff of feet and a rising rush of wind.
			FBuffer B(0.55f, Seed);
			B.Noise(0.f, 0.05f, 0.6f, 900.f, 400.f, 1, 0.5f, 0.002f, 40.f);
			B.Noise(0.12f, 0.05f, 0.5f, 900.f, 400.f, 1, 0.5f, 0.002f, 40.f);
			B.Noise(0.f, 0.55f, 0.8f, 250.f, 1800.f, 1, 0.6f, 0.4f, 3.f);
			B.Finish(0.62f);
			return B.ToPCM();
		}
		case ESfx::ImpactSlam:
		{
			// A weapon driven into the floor: a deep thud, a crack of stone, and grit falling.
			FBuffer B(0.9f, Seed);
			B.Drum(0.f, 52.f, 1.f, 7.f, 0.6f, 900.f);
			B.Tone(0.f, 0.35f, 110.f, 40.f, 0.6f, EWave::Sine, 0.001f, 9.f);
			B.Noise(0.f, 0.06f, 0.9f, 3500.f, 1200.f, 1, 0.4f, 0.0005f, 40.f);
			Crumble(B, 0.05f, 0.7f, 12, 0.22f, 1800.f);
			B.Finish(0.85f);
			return B.ToPCM();
		}
		case ESfx::HitBlade:
		{
			// A slicing "shhk": a bright scrape and a faint ring of steel.
			FBuffer B(0.3f, Seed);
			B.Noise(0.f, 0.09f, 0.8f, 5200.f + V * 400.f, 2600.f, 1, 0.6f, 0.001f, 30.f);
			B.Bell(0.f, 2300.f + V * 150.f, 0.18f, 18.f, MetalRatios);
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case ESfx::HitBlunt:
		{
			// A heavy, bone-deep thud with a crack.
			FBuffer B(0.32f, Seed);
			B.Tone(0.f, 0.2f, 95.f - V * 8.f, 42.f, 1.f, EWave::Sine, 0.001f, 14.f);
			B.Noise(0.f, 0.12f, 0.8f, 700.f, 250.f, 0, 0.4f, 0.0005f, 25.f, true);
			B.Noise(0.004f, 0.03f, 0.45f, 2600.f, 1800.f, 1, 0.5f, 0.0005f, 70.f);
			B.Finish(0.75f);
			return B.ToPCM();
		}
		case ESfx::HitPierce:
		{
			// A quick, punchy "thk" of a point going in.
			FBuffer B(0.18f, Seed);
			B.Noise(0.f, 0.05f, 0.8f, 1500.f + V * 150.f, 800.f, 1, 0.6f, 0.0005f, 45.f);
			B.Tone(0.f, 0.1f, 230.f, 110.f, 0.6f, EWave::Sine, 0.001f, 30.f);
			B.Finish(0.62f);
			return B.ToPCM();
		}

		// ---- Element reactions ---------------------------------------------------------------------
		case ESfx::ComboSteam:
		{
			// A loud hiss of scalding steam bursting out.
			FBuffer B(0.9f, Seed);
			B.Noise(0.f, 0.85f, 0.8f, 6000.f, 2500.f, 2, 0.3f, 0.01f, 3.5f);
			B.Noise(0.f, 0.3f, 0.5f, 900.f, 300.f, 0, 0.4f, 0.002f, 10.f, true);
			B.Finish(0.7f);
			return B.ToPCM();
		}
		case ESfx::ComboFreeze:
		{
			// Ice crackling as it creeps over a body.
			FBuffer B(0.7f, Seed);
			for (int32 i = 0; i < 14; ++i)
			{
				const float T = 0.5f * FMath::Abs(B.Rand());
				B.Noise(T, 0.02f, 0.4f, 5000.f + 2000.f * B.Rand(), 4000.f, 1, 0.7f, 0.0005f, 120.f);
			}
			B.Bell(0.02f, 2600.f, 0.25f, 6.f, { 1.f, 2.4f });
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case ESfx::ComboShatter:
		{
			// Ice breaking apart: a sharp crack and tinkling shards.
			FBuffer B(0.8f, Seed);
			B.Noise(0.f, 0.08f, 1.f, 4000.f, 1500.f, 1, 0.4f, 0.0005f, 40.f);
			for (int32 i = 0; i < 9; ++i)
			{
				B.Bell(0.03f + 0.5f * FMath::Abs(B.Rand()), 2200.f + 1800.f * FMath::Abs(B.Rand()), 0.18f, 14.f, { 1.f, 2.7f, 4.1f });
			}
			B.Finish(0.75f);
			return B.ToPCM();
		}
		case ESfx::ComboConduct:
		{
			// A crackling electric zap that jumps around.
			FBuffer B(0.5f, Seed);
			B.Tone(0.f, 0.4f, 120.f, 90.f, 0.5f, EWave::Saw, 0.002f, 6.f, 37.f, 0.3f);
			for (int32 i = 0; i < 10; ++i)
			{
				B.Noise(0.4f * FMath::Abs(B.Rand()), 0.025f, 0.6f, 3000.f + 2000.f * B.Rand(), 6000.f, 2, 0.5f, 0.0005f, 80.f);
			}
			B.Finish(0.65f);
			return B.ToPCM();
		}
		case ESfx::ComboFlare:
		{
			// Venom catching light: a sickly whoomph and a bubbling burn.
			FBuffer B(0.8f, Seed);
			B.Noise(0.f, 0.5f, 0.9f, 300.f, 1500.f, 0, 0.5f, 0.02f, 5.f, true);
			B.Tone(0.f, 0.3f, 90.f, 50.f, 0.6f, EWave::Sine, 0.005f, 9.f);
			for (int32 i = 0; i < 8; ++i)
			{
				B.Tone(0.15f + 0.5f * FMath::Abs(B.Rand()), 0.05f, 500.f + 300.f * B.Rand(), 900.f, 0.12f, EWave::Sine, 0.002f, 40.f);
			}
			B.Finish(0.7f);
			return B.ToPCM();
		}
		case ESfx::ComboDouse:
		{
			// Flame dying on wet skin: a short sizzle.
			FBuffer B(0.4f, Seed);
			B.Noise(0.f, 0.35f, 0.5f, 7000.f, 4000.f, 2, 0.3f, 0.005f, 9.f);
			B.Finish(0.5f);
			return B.ToPCM();
		}

		case ESfx::FootstepGravel:
		{
			// Grit and loose stone crunching.
			FBuffer B(0.16f, Seed);
			for (int32 i = 0; i < 7; ++i)
			{
				const float T = 0.11f * FMath::Abs(B.Rand());
				B.Noise(T, 0.03f, 0.35f, 2500.f + 900.f * B.Rand(), 1500.f, 1, 0.5f, 0.001f, 70.f);
			}
			B.Tone(0.f, 0.05f, 100.f, 70.f, 0.35f, EWave::Sine, 0.002f, 50.f);
			B.Finish(0.5f);
			return B.ToPCM();
		}
		case ESfx::FootstepSoft:
		{
			// Earth and grass: a dull thud and a brush.
			FBuffer B(0.14f, Seed);
			B.Noise(0.f, 0.1f, 0.6f, 500.f + V * 80.f, 250.f, 0, 0.3f, 0.004f, 35.f);
			B.Noise(0.01f, 0.08f, 0.15f, 2400.f, 1800.f, 1, 0.4f, 0.01f, 30.f);
			B.Finish(0.4f);
			return B.ToPCM();
		}
		case ESfx::FootstepWet:
		{
			// A splash in shallow water.
			FBuffer B(0.22f, Seed);
			B.Noise(0.f, 0.16f, 0.6f, 1800.f + V * 200.f, 700.f, 1, 0.6f, 0.002f, 18.f);
			B.Tone(0.02f, 0.08f, 700.f + V * 60.f, 380.f, 0.2f, EWave::Sine, 0.001f, 30.f);
			B.Noise(0.06f, 0.14f, 0.12f, 3500.f, 2500.f, 2, 0.3f, 0.01f, 20.f);   // drips falling back
			B.Finish(0.5f);
			return B.ToPCM();
		}
		case ESfx::FootstepHollow:
		{
			// A raised stone platform: a deeper, booming step.
			FBuffer B(0.2f, Seed);
			B.Tone(0.f, 0.16f, 140.f + V * 10.f, 95.f, 0.6f, EWave::Sine, 0.002f, 20.f);
			B.Noise(0.f, 0.06f, 0.4f, 800.f, 400.f, 0, 0.3f, 0.002f, 45.f);
			B.Finish(0.5f);
			return B.ToPCM();
		}

		// ---- Adventurer --------------------------------------------------------------------
		case ESfx::Footstep:
		{
			FBuffer B(0.12f, Seed);
			B.Noise(0.f, 0.08f, 0.7f, 900.f + V * 200.f, 400.f, 0, 0.3f, 0.002f, 40.f);
			B.Tone(0.f, 0.06f, 110.f, 70.f, 0.5f, EWave::Sine, 0.002f, 50.f);
			B.Finish(0.5f);
			return B.ToPCM();
		}
		case ESfx::Swing:
		case ESfx::SwingHeavy:
		{
			const bool bHeavy = Sfx == ESfx::SwingHeavy;
			const float Len = bHeavy ? 0.38f : 0.24f;
			FBuffer B(Len, Seed);
			B.Noise(0.f, Len, 0.9f, bHeavy ? 260.f : 500.f + V * 80.f, bHeavy ? 900.f : 1900.f, 1, 0.75f, Len * 0.55f, 4.f);
			B.Noise(Len * 0.3f, Len * 0.6f, 0.4f, bHeavy ? 1200.f : 2600.f, bHeavy ? 500.f : 900.f, 1, 0.6f, 0.02f, 9.f);
			B.Finish(bHeavy ? 0.7f : 0.6f);
			return B.ToPCM();
		}
		case ESfx::HitFlesh:
		{
			FBuffer B(0.25f, Seed);
			B.Tone(0.f, 0.14f, 170.f - V * 15.f, 60.f, 0.9f, EWave::Sine, 0.001f, 18.f);
			B.Noise(0.f, 0.1f, 0.8f, 1600.f, 500.f, 0, 0.4f, 0.0005f, 35.f);
			B.Noise(0.005f, 0.05f, 0.4f, 3200.f, 2000.f, 1, 0.5f, 0.0005f, 60.f);   // crunch
			B.Finish(0.8f);
			return B.ToPCM();
		}
		case ESfx::HitBone:
		{
			FBuffer B(0.25f, Seed);
			B.Noise(0.f, 0.03f, 0.9f, 4000.f, 2500.f, 2, 0.3f, 0.0005f, 80.f);
			B.Bell(0.f, 1100.f + V * 120.f, 0.6f, 25.f, WoodRatios);
			B.Bell(0.012f, 1900.f + V * 90.f, 0.35f, 30.f, WoodRatios);
			B.Finish(0.75f);
			return B.ToPCM();
		}
		case ESfx::HitMetal:
		{
			FBuffer B(0.8f, Seed);
			B.Noise(0.f, 0.04f, 0.8f, 6000.f, 3000.f, 2, 0.2f, 0.0005f, 70.f);
			B.Bell(0.f, 520.f + V * 60.f, 0.7f, 5.f, MetalRatios);
			B.Finish(0.75f);
			return B.ToPCM();
		}
		case ESfx::Block:
		{
			FBuffer B(0.4f, Seed);
			Thud(B, 0.f, 120.f, 0.8f, 0.2f);
			B.Bell(0.f, 260.f, 0.45f, 10.f, MetalRatios);
			B.Noise(0.f, 0.05f, 0.5f, 3000.f, 1500.f, 1, 0.4f, 0.0005f, 50.f);
			B.Finish(0.75f);
			return B.ToPCM();
		}
		case ESfx::Parry:
		{
			FBuffer B(1.1f, Seed);
			B.Noise(0.f, 0.04f, 0.9f, 7000.f, 4000.f, 2, 0.2f, 0.0005f, 70.f);
			B.Bell(0.f, 1250.f, 0.7f, 2.8f, MetalRatios);
			B.Tone(0.02f, 0.4f, 1800.f, 3600.f, 0.15f, EWave::Sine, 0.01f, 6.f);
			B.Echo(0.09f, 0.3f, 0.3f);
			B.Finish(0.8f);
			return B.ToPCM();
		}
		case ESfx::GuardBreak:
		{
			FBuffer B(0.7f, Seed);
			B.Bell(0.f, 300.f, 0.7f, 6.f, MetalRatios);
			Crumble(B, 0.f, 0.25f, 8, 0.6f, 2500.f);
			Thud(B, 0.f, 80.f, 0.7f, 0.3f);
			B.Finish(0.8f);
			return B.ToPCM();
		}
		case ESfx::Roll:
		{
			FBuffer B(0.45f, Seed);
			B.Noise(0.f, 0.35f, 0.6f, 700.f, 1100.f, 1, 0.4f, 0.05f, 4.f);
			Thud(B, 0.32f, 90.f, 0.5f, 0.12f);
			B.Finish(0.5f);
			return B.ToPCM();
		}
		case ESfx::Jump:
		{
			FBuffer B(0.18f, Seed);
			B.Noise(0.f, 0.15f, 0.5f, 500.f, 1500.f, 1, 0.5f, 0.03f, 10.f);
			B.Finish(0.35f);
			return B.ToPCM();
		}
		case ESfx::Land:
		{
			FBuffer B(0.2f, Seed);
			Thud(B, 0.f, 85.f, 0.8f, 0.16f);
			B.Noise(0.f, 0.1f, 0.4f, 1200.f, 500.f, 0, 0.3f, 0.002f, 25.f);
			B.Finish(0.55f);
			return B.ToPCM();
		}
		case ESfx::PlayerHurt:
		{
			FBuffer B(0.3f, Seed);
			B.Voice(0.f, 0.24f, 165.f + V * 12.f, 120.f, 0.8f, 650.f + V * 40.f, 1150.f, 0.3f);
			B.Tone(0.f, 0.08f, 120.f, 60.f, 0.5f, EWave::Sine, 0.001f, 25.f);
			B.Finish(0.7f);
			return B.ToPCM();
		}
		case ESfx::PlayerDeath:
		{
			FBuffer B(1.4f, Seed);
			B.Voice(0.f, 0.9f, 170.f, 85.f, 0.8f, 620.f, 1050.f, 0.35f, 5.f);
			Thud(B, 0.95f, 70.f, 0.9f, 0.35f);
			B.Noise(0.95f, 0.3f, 0.4f, 900.f, 300.f, 0, 0.2f, 0.002f, 10.f);
			B.Finish(0.8f);
			return B.ToPCM();
		}
		case ESfx::Drink:
		{
			FBuffer B(0.7f, Seed);
			for (int32 i = 0; i < 3; ++i)
			{
				B.Tone(0.05f + i * 0.17f, 0.09f, 260.f + i * 30.f, 620.f + i * 40.f, 0.6f, EWave::Sine, 0.005f, 15.f);
			}
			B.Bell(0.f, 2100.f, 0.2f, 12.f, GlassRatios);
			B.Noise(0.55f, 0.12f, 0.4f, 900.f, 1400.f, 1, 0.5f, 0.02f, 12.f);   // a satisfied breath
			B.Finish(0.6f);
			return B.ToPCM();
		}

		// ---- Monsters ----------------------------------------------------------------------
		case ESfx::Groan:
		{
			FBuffer B(0.9f, Seed);
			B.Voice(0.f, 0.8f, 95.f + V * 8.f, 80.f, 0.9f, 480.f + V * 30.f, 900.f, 0.4f, 4.f);
			B.Finish(0.7f);
			return B.ToPCM();
		}
		case ESfx::Rattle:
		{
			FBuffer B(0.5f, Seed);
			for (int32 i = 0; i < 12; ++i)
			{
				B.Bell(i * 0.035f + 0.01f * FMath::Abs(B.Rand()), 1600.f + 400.f * FMath::Abs(B.Rand()) + V * 100.f, 0.4f, 40.f, WoodRatios);
			}
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case ESfx::Squelch:
		{
			FBuffer B(0.4f, Seed);
			B.Noise(0.f, 0.3f, 0.8f, 300.f, 900.f + V * 100.f, 1, 0.8f, 0.01f, 8.f);
			B.Tone(0.02f, 0.2f, 230.f, 110.f, 0.6f, EWave::Sine, 0.005f, 10.f, 18.f, 0.15f);
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case ESfx::Growl:
		{
			FBuffer B(0.75f, Seed);
			B.Voice(0.f, 0.7f, 75.f + V * 6.f, 62.f, 1.f, 380.f, 820.f, 0.9f, 9.f);
			B.Noise(0.f, 0.6f, 0.3f, 300.f, 200.f, 0, 0.3f, 0.1f, 2.f);
			B.Finish(0.7f);
			return B.ToPCM();
		}
		case ESfx::Screech:
		{
			FBuffer B(0.4f, Seed);
			B.Voice(0.f, 0.35f, 1300.f + V * 150.f, 850.f, 0.8f, 2400.f, 3600.f, 0.25f, 30.f);
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case ESfx::Hiss:
		{
			FBuffer B(0.6f, Seed);
			B.Noise(0.f, 0.55f, 0.8f, 3500.f, 4500.f, 2, 0.3f, 0.08f, 3.f);
			B.Finish(0.55f);
			return B.ToPCM();
		}
		case ESfx::Rumble:
		{
			FBuffer B(1.f, Seed);
			B.Tone(0.f, 0.9f, 48.f, 40.f, 0.8f, EWave::Triangle, 0.1f, 2.f, 6.f, 0.06f);
			Crumble(B, 0.1f, 0.8f, 14, 0.4f, 800.f);
			B.Finish(0.75f);
			return B.ToPCM();
		}
		case ESfx::Roar:
		{
			FBuffer B(1.5f, Seed);
			B.Voice(0.f, 1.3f, 70.f, 52.f, 1.f, 420.f, 900.f, 1.1f, 7.f);
			B.Voice(0.05f, 1.2f, 105.f, 78.f, 0.6f, 600.f, 1300.f, 0.8f, 6.f);
			B.Noise(0.f, 1.2f, 0.4f, 500.f, 250.f, 0, 0.3f, 0.15f, 1.5f);
			B.Echo(0.12f, 0.35f, 0.3f);
			B.Finish(0.85f);
			return B.ToPCM();
		}
		case ESfx::Chant:
		{
			FBuffer B(1.f, Seed);
			B.Voice(0.f, 0.9f, Note(-21), Note(-22), 0.7f, 520.f, 1000.f, 0.15f, 5.f);
			B.Voice(0.f, 0.9f, Note(-14), Note(-15), 0.5f, 700.f, 1200.f, 0.15f, 5.5f);
			B.Echo(0.18f, 0.4f, 0.35f);
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case ESfx::EnemyDeath:
		{
			FBuffer B(0.6f, Seed);
			Thud(B, 0.08f, 75.f, 0.9f, 0.3f);
			B.Noise(0.f, 0.4f, 0.5f, 1200.f, 300.f, 0, 0.3f, 0.01f, 6.f);
			B.Finish(0.7f);
			return B.ToPCM();
		}
		case ESfx::Windup:
		{
			FBuffer B(0.5f, Seed);
			B.Noise(0.f, 0.45f, 0.6f, 300.f, 1400.f, 1, 0.7f, 0.4f, 0.f);
			B.Finish(0.4f);
			return B.ToPCM();
		}
		case ESfx::ProjectileFire:
		{
			FBuffer B(0.3f, Seed);
			B.Tone(0.f, 0.22f, 1100.f, 320.f, 0.6f, EWave::Triangle, 0.003f, 8.f);
			B.Noise(0.f, 0.18f, 0.4f, 2500.f, 800.f, 1, 0.5f, 0.003f, 12.f);
			B.Finish(0.55f);
			return B.ToPCM();
		}
		case ESfx::ProjectileHit:
		{
			FBuffer B(0.25f, Seed);
			B.Noise(0.f, 0.18f, 0.8f, 2500.f, 400.f, 0, 0.3f, 0.001f, 18.f);
			B.Tone(0.f, 0.1f, 300.f, 120.f, 0.5f, EWave::Sine, 0.001f, 25.f);
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case ESfx::Explosion:
		{
			FBuffer B(1.2f, Seed);
			B.Noise(0.f, 1.1f, 1.f, 3000.f, 150.f, 0, 0.3f, 0.002f, 3.5f, true);
			B.Tone(0.f, 0.6f, 90.f, 38.f, 0.9f, EWave::Sine, 0.002f, 5.f);
			Crumble(B, 0.1f, 0.8f, 10, 0.25f, 1500.f);
			B.Finish(0.85f);
			return B.ToPCM();
		}
		case ESfx::Summon:
		{
			FBuffer B(1.f, Seed);
			B.Tone(0.f, 0.8f, 180.f, 820.f, 0.5f, EWave::Triangle, 0.2f, 1.f, 7.f, 0.04f);
			B.Tone(0.f, 0.8f, 270.f, 1230.f, 0.3f, EWave::Sine, 0.2f, 1.f, 6.f, 0.04f);
			B.Noise(0.f, 0.8f, 0.3f, 800.f, 4000.f, 1, 0.6f, 0.3f, 1.f);
			B.Echo(0.15f, 0.4f, 0.35f);
			B.Finish(0.6f);
			return B.ToPCM();
		}

		// ---- World -------------------------------------------------------------------------
		case ESfx::GateOpen:
		{
			FBuffer B(1.1f, Seed);
			B.Noise(0.f, 0.9f, 0.8f, 160.f, 260.f, 0, 0.4f, 0.1f, 1.f, true);
			Crumble(B, 0.f, 0.9f, 10, 0.25f, 1200.f);
			Thud(B, 0.9f, 70.f, 0.8f, 0.2f);
			B.Finish(0.7f);
			return B.ToPCM();
		}
		case ESfx::DoorCreak:
		{
			// Stick-slip friction in a dry hinge: a train of tiny knocks, their rate rising and falling as
			// the door swings, each ringing the wood briefly. Under it the door's low groan, and a soft
			// bump as it comes to rest against the wall.
			FBuffer B(1.6f, Seed);
			const float Length = 1.05f + 0.1f * V;
			const float F1 = 520.f + 90.f * V, F2 = 1350.f + 120.f * V;
			float T = 0.04f;
			while (T < Length)
			{
				const float P = T / Length;
				const float Rate = 32.f + 85.f * FMath::Sin(P * PI) * (0.8f + 0.2f * FMath::Sin(P * 17.f + V));
				const float Amp = 0.55f * FMath::Sin(P * PI) * (0.7f + 0.3f * FMath::Abs(B.Rand()));
				const int32 Start = static_cast<int32>(T * SampleRate);
				const int32 Ring = static_cast<int32>(0.012f * SampleRate);
				for (int32 k = 0; k < Ring; ++k)
				{
					const float Tk = k / static_cast<float>(SampleRate);
					const float Env = FMath::Exp(-Tk / 0.0035f);
					B.Add(Start + k, Amp * Env * (FMath::Sin(2.f * PI * F1 * Tk) + 0.45f * FMath::Sin(2.f * PI * F2 * Tk)));
				}
				T += 1.f / Rate * (0.85f + 0.3f * FMath::Abs(B.Rand()));
			}
			B.Tone(0.03f, Length, 58.f, 72.f, 0.18f, EWave::Triangle, 0.15f, 1.5f);
			B.Noise(0.03f, Length, 0.06f, 700.f, 1100.f, 1, 0.7f, 0.2f, 1.5f);
			Thud(B, Length + 0.05f, 80.f, 0.35f, 0.18f);
			B.Room(0.3f);
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case ESfx::DoorSlam:
		{
			// A heavy oak door slammed: the deep boom of the wood, the iron straps rattling, the latch.
			FBuffer B(1.f, Seed);
			Thud(B, 0.f, 48.f + 4.f * V, 1.f, 0.45f);
			B.Bell(0.f, 165.f + 10.f * V, 0.55f, 9.f, WoodRatios);
			B.Bell(0.01f, 420.f + 30.f * V, 0.22f, 22.f, MetalRatios);
			for (int32 k = 0; k < 4; ++k)
			{
				B.Bell(0.03f + 0.025f * k, 700.f + 160.f * k + 40.f * V, 0.12f / (k + 1), 40.f, MetalRatios);   // straps rattling
			}
			B.Bell(0.11f, 2300.f, 0.12f, 50.f, MetalRatios);                                                   // the latch
			Crumble(B, 0.02f, 0.25f, 5, 0.15f, 1200.f);                                                        // dust off the frame
			B.Room(0.35f);
			B.Finish(0.85f);
			return B.ToPCM();
		}
		case ESfx::GateSlam:
		{
			FBuffer B(0.9f, Seed);
			Thud(B, 0.f, 55.f, 1.f, 0.4f);
			B.Bell(0.f, 210.f, 0.4f, 6.f, MetalRatios);
			Crumble(B, 0.02f, 0.4f, 8, 0.3f, 1500.f);
			B.Echo(0.14f, 0.3f, 0.3f);
			B.Finish(0.85f);
			return B.ToPCM();
		}
		case ESfx::GateUnlock:
		{
			FBuffer B(1.f, Seed);
			B.Bell(0.f, 1900.f, 0.4f, 30.f, WoodRatios);
			B.Bell(0.12f, 1500.f, 0.5f, 30.f, WoodRatios);
			Arpeggio(B, 0.25f, { 3.f, 7.f, 10.f, 15.f }, 0.08f, 0.35f, 4.f);
			B.Finish(0.65f);
			return B.ToPCM();
		}
		case ESfx::KeyPickup:
		{
			FBuffer B(1.f, Seed);
			Arpeggio(B, 0.f, { 7.f, 11.f, 14.f, 19.f }, 0.07f, 0.45f, 3.5f);
			B.Echo(0.12f, 0.3f, 0.25f);
			B.Finish(0.65f);
			return B.ToPCM();
		}
		case ESfx::GoldPickup:
		{
			FBuffer B(0.45f, Seed);
			B.Bell(0.f, 2600.f + V * 180.f, 0.5f, 10.f, GlassRatios);
			B.Bell(0.05f, 3400.f + V * 120.f, 0.4f, 12.f, GlassRatios);
			B.Bell(0.09f, 2900.f, 0.25f, 14.f, GlassRatios);
			B.Finish(0.5f);
			return B.ToPCM();
		}
		case ESfx::GearPickup:
		{
			FBuffer B(0.4f, Seed);
			B.Noise(0.f, 0.2f, 0.6f, 600.f, 1200.f, 1, 0.4f, 0.02f, 10.f);
			B.Bell(0.05f, 900.f, 0.35f, 18.f, MetalRatios);
			B.Finish(0.55f);
			return B.ToPCM();
		}
		case ESfx::DraughtPickup:
		{
			FBuffer B(0.5f, Seed);
			B.Bell(0.f, 1750.f, 0.5f, 9.f, GlassRatios);
			B.Tone(0.08f, 0.1f, 400.f, 800.f, 0.3f, EWave::Sine, 0.005f, 15.f);
			B.Finish(0.55f);
			return B.ToPCM();
		}
		case ESfx::ChestOpen:
		{
			FBuffer B(0.9f, Seed);
			B.Voice(0.f, 0.5f, 240.f, 320.f, 0.5f, 900.f, 1800.f, 0.6f, 11.f);   // creaking hinge
			Thud(B, 0.5f, 100.f, 0.7f, 0.2f);
			Arpeggio(B, 0.55f, { 12.f, 16.f, 19.f }, 0.06f, 0.25f, 4.f);
			B.Finish(0.7f);
			return B.ToPCM();
		}
		case ESfx::ChestSealed:
		{
			FBuffer B(0.35f, Seed);
			B.Tone(0.f, 0.3f, 110.f, 100.f, 0.6f, EWave::Square, 0.005f, 6.f, 14.f, 0.04f);
			B.Noise(0.f, 0.05f, 0.4f, 600.f, 300.f, 0, 0.3f, 0.001f, 40.f);
			B.Finish(0.5f);
			return B.ToPCM();
		}
		case ESfx::MimicReveal:
		{
			FBuffer B(1.4f, Seed);
			B.Voice(0.f, 0.3f, 260.f, 380.f, 0.5f, 900.f, 1800.f, 0.6f, 12.f);
			B.Voice(0.25f, 1.f, 85.f, 60.f, 1.f, 420.f, 900.f, 1.f, 8.f);
			for (int32 i = 0; i < 3; ++i)
			{
				Thud(B, 0.35f + i * 0.22f, 110.f, 0.6f, 0.12f);   // chomp chomp chomp
			}
			B.Finish(0.85f);
			return B.ToPCM();
		}
		case ESfx::WallCrumble:
		{
			FBuffer B(1.5f, Seed);
			Thud(B, 0.f, 60.f, 1.f, 0.4f);
			B.Noise(0.f, 1.2f, 0.6f, 1200.f, 200.f, 0, 0.3f, 0.002f, 2.5f, true);
			Crumble(B, 0.f, 1.3f, 30, 0.5f, 1400.f);
			B.Finish(0.85f);
			return B.ToPCM();
		}
		case ESfx::PotShatter:
		{
			FBuffer B(0.6f, Seed);
			B.Noise(0.f, 0.12f, 0.8f, 5000.f, 2500.f, 2, 0.3f, 0.0005f, 20.f);
			for (int32 i = 0; i < 6; ++i)
			{
				B.Bell(0.01f + 0.05f * FMath::Abs(B.Rand()) * i, 2400.f + 2400.f * FMath::Abs(B.Rand()) + V * 200.f, 0.3f, 16.f, GlassRatios);
			}
			Thud(B, 0.f, 140.f, 0.4f, 0.1f);
			B.Finish(0.7f);
			return B.ToPCM();
		}
		case ESfx::CrateBreak:
		{
			FBuffer B(0.6f, Seed);
			B.Noise(0.f, 0.06f, 0.9f, 1400.f, 700.f, 1, 0.6f, 0.0005f, 30.f);
			Crumble(B, 0.f, 0.35f, 9, 0.5f, 900.f + V * 100.f);
			Thud(B, 0.f, 120.f, 0.6f, 0.15f);
			B.Finish(0.7f);
			return B.ToPCM();
		}
		case ESfx::Dig:
		{
			FBuffer B(0.45f, Seed);
			B.Noise(0.f, 0.35f, 0.8f, 500.f + V * 60.f, 350.f, 1, 0.5f, 0.02f, 5.f);
			Crumble(B, 0.15f, 0.25f, 5, 0.3f, 700.f);
			B.Finish(0.55f);
			return B.ToPCM();
		}
		case ESfx::CacheFound:
		{
			FBuffer B(1.2f, Seed);
			Thud(B, 0.f, 90.f, 0.6f, 0.15f);
			for (int32 i = 0; i < 5; ++i)
			{
				B.Bell(0.1f + i * 0.05f, 2500.f + 300.f * i, 0.25f, 10.f, GlassRatios);
			}
			Arpeggio(B, 0.35f, { 3.f, 7.f, 10.f, 15.f }, 0.09f, 0.35f, 3.f);
			B.Finish(0.7f);
			return B.ToPCM();
		}
		case ESfx::LeverClick:
		{
			FBuffer B(0.35f, Seed);
			B.Bell(0.f, 1300.f, 0.5f, 35.f, WoodRatios);
			B.Bell(0.12f, 900.f, 0.6f, 30.f, WoodRatios);
			Thud(B, 0.12f, 140.f, 0.3f, 0.1f);
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case ESfx::StoneGrind:
		{
			FBuffer B(1.5f, Seed);
			B.Noise(0.f, 1.2f, 0.9f, 140.f, 220.f, 0, 0.5f, 0.15f, 0.8f, true);
			B.Noise(0.f, 1.2f, 0.25f, 900.f, 1400.f, 1, 0.5f, 0.15f, 0.8f);
			Thud(B, 1.25f, 60.f, 0.9f, 0.25f);
			B.Finish(0.75f);
			return B.ToPCM();
		}
		case ESfx::RuneTone:
		{
			static const float Notes[4] = { 3.f, 5.f, 7.f, 10.f };   // C, D, E, G above A4: a pentatonic set
			FBuffer B(1.4f, Seed);
			B.Bell(0.f, Note(Notes[FMath::Clamp(Variant, 0, 3)]), 0.6f, 2.f, BellRatios);
			B.Pad(0.f, 0.3f, Note(Notes[FMath::Clamp(Variant, 0, 3)] - 12.f), 0.25f, 0.05f, 0.8f);
			B.Echo(0.2f, 0.35f, 0.3f);
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case ESfx::RuneFail:
		{
			FBuffer B(0.8f, Seed);
			B.Tone(0.f, 0.7f, 330.f, 160.f, 0.5f, EWave::Square, 0.005f, 3.f);
			B.Tone(0.f, 0.7f, 349.f, 170.f, 0.5f, EWave::Square, 0.005f, 3.f);   // a sour semitone rub
			B.Finish(0.55f);
			return B.ToPCM();
		}
		case ESfx::TrialStart:
		{
			FBuffer B(2.5f, Seed);
			B.Bell(0.f, 98.f, 0.9f, 0.9f, { 1.f, 1.5f, 2.f, 2.76f, 3.9f });   // a deep gong
			B.Noise(0.f, 0.8f, 0.3f, 300.f, 2000.f, 1, 0.6f, 0.4f, 1.5f);
			B.Drum(0.f, 60.f, 0.6f, 6.f);
			B.Finish(0.85f);
			return B.ToPCM();
		}
		case ESfx::TrialTick:
		{
			FBuffer B(0.15f, Seed);
			B.Bell(0.f, 1500.f, 0.6f, 35.f, WoodRatios);
			B.Finish(0.45f);
			return B.ToPCM();
		}
		case ESfx::TrialSuccess:
		{
			FBuffer B(2.f, Seed);
			Arpeggio(B, 0.f, { 3.f, 7.f, 10.f, 15.f, 19.f }, 0.09f, 0.45f, 2.f);
			B.Pad(0.4f, 1.f, Note(3), 0.2f, 0.1f, 0.6f);
			B.Pad(0.4f, 1.f, Note(7), 0.15f, 0.1f, 0.6f);
			B.Pad(0.4f, 1.f, Note(10), 0.15f, 0.1f, 0.6f);
			B.Echo(0.15f, 0.3f, 0.25f);
			B.Finish(0.75f);
			return B.ToPCM();
		}
		case ESfx::TrialFail:
		{
			FBuffer B(1.5f, Seed);
			Arpeggio(B, 0.f, { 3.f, 2.f, -2.f, -6.f }, 0.16f, 0.4f, 2.5f);
			B.Pad(0.6f, 0.6f, Note(-18), 0.25f, 0.1f, 0.6f);
			B.Finish(0.65f);
			return B.ToPCM();
		}
		case ESfx::ShrineBless:
		{
			FBuffer B(2.5f, Seed);
			for (float N : { -9.f, -5.f, -2.f, 3.f })
			{
				B.Pad(0.f, 1.4f, Note(N), 0.25f, 0.5f, 0.9f);
			}
			Arpeggio(B, 0.3f, { 15.f, 19.f, 22.f, 27.f }, 0.15f, 0.2f, 1.5f);
			B.Echo(0.22f, 0.4f, 0.35f);
			B.Finish(0.7f);
			return B.ToPCM();
		}
		case ESfx::Portal:
		{
			FBuffer B(1.8f, Seed);
			B.Noise(0.f, 1.5f, 0.7f, 200.f, 3000.f, 1, 0.7f, 0.6f, 0.8f);
			B.Tone(0.f, 1.5f, 220.f, 880.f, 0.35f, EWave::Triangle, 0.5f, 0.8f, 5.f, 0.05f);
			B.Echo(0.2f, 0.4f, 0.3f);
			B.Finish(0.7f);
			return B.ToPCM();
		}
		case ESfx::Stairs:
		{
			FBuffer B(1.5f, Seed);
			for (int32 i = 0; i < 5; ++i)
			{
				Thud(B, i * 0.22f, 100.f - i * 6.f, 0.6f - i * 0.08f, 0.12f);
			}
			B.Noise(0.6f, 0.8f, 0.4f, 1500.f, 200.f, 1, 0.5f, 0.3f, 2.f);
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case ESfx::RoomClear:
		{
			FBuffer B(1.2f, Seed);
			Arpeggio(B, 0.f, { -2.f, 3.f, 7.f }, 0.11f, 0.4f, 3.f);
			B.Echo(0.14f, 0.3f, 0.25f);
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case ESfx::BossDefeated:
		{
			// A short brassy fanfare over a timpani roll.
			FBuffer B(3.2f, Seed);
			const float Chords[3][3] = { { -9.f, -5.f, -2.f }, { -7.f, -4.f, 0.f }, { -9.f, -5.f, 3.f } };
			const float Starts[3] = { 0.f, 0.45f, 0.9f };
			const float Lengths[3] = { 0.35f, 0.35f, 1.8f };
			for (int32 c = 0; c < 3; ++c)
			{
				for (float N : Chords[c])
				{
					B.Tone(Starts[c], Lengths[c], Note(N), Note(N), 0.3f, EWave::Saw, 0.03f, 1.2f, 5.f, 0.01f);
					B.Tone(Starts[c], Lengths[c], Note(N - 12.f), Note(N - 12.f), 0.2f, EWave::Triangle, 0.03f, 1.f);
				}
			}
			for (int32 i = 0; i < 12; ++i)
			{
				B.Drum(i * 0.07f, 70.f, 0.25f + i * 0.03f, 10.f);
			}
			B.Drum(0.9f, 60.f, 0.9f, 3.f, 0.4f, 1500.f);
			Arpeggio(B, 1.f, { 15.f, 19.f, 22.f, 27.f }, 0.12f, 0.25f, 1.5f);
			B.Echo(0.18f, 0.35f, 0.3f);
			B.Finish(0.85f);
			return B.ToPCM();
		}
		case ESfx::SecretFound:
		{
			// Our own little discovery jingle: up, a step back, then up to the octave.
			FBuffer B(1.6f, Seed);
			Arpeggio(B, 0.f, { 2.f, 9.f, 7.f, 14.f, 12.f, 21.f }, 0.1f, 0.4f, 2.5f);
			B.Pad(0.55f, 0.5f, Note(-3), 0.2f, 0.05f, 0.5f);
			B.Echo(0.15f, 0.3f, 0.3f);
			B.Finish(0.7f);
			return B.ToPCM();
		}

		default:
			break;
		}
		FBuffer Silence(0.05f, Seed);
		return Silence.ToPCM();
	}

	// =========================================================================================
	// Music

	// =========================================================================================
	// Shared by the boss music. (Each floor theme's dungeon music is in DelveThemeScore.)

	namespace DelveScore
	{
		constexpr float RoomMix = 0.22f;
		constexpr float Mix = 0.58f;

		void FrameDrum(FBuffer& B, float T, float Amp)
		{
			B.Drum(T, 70.f, Amp, 6.f, Amp * 0.25f, 800.f);
		}

		void Heartbeat(FBuffer& B, float T, float Amp)
		{
			B.Drum(T, 48.f, Amp, 14.f);
			B.Drum(T + 0.24f, 48.f, Amp * 0.7f, 14.f);
		}

		// The boss: E phrygian (the flat second, F, gives it menace), 126 bpm in 4/4, 40 bars (76 s):
		//   intro 4 | A 8 | B 8 | break 4 | climax 12 | turnaround 4.
		constexpr float BossBeat = 60.f / 126.f;
		constexpr int32 BossBars = 40;
		constexpr float BossLength = BossBeat * 4.f * BossBars;

		enum class EBossSection : uint8 { Intro, A, B, Break, Climax, Turn };

		struct FBossBar
		{
			EBossSection Section;
			float Root;      // semitones from A4, in the chord octave
			int32 Quality;   // 0 minor, 1 major
		};

		// E -17, F -16, G -14, C -21, D -19 (D minor: no bright F#).
		const FBossBar BossPlan[BossBars] = {
			{ EBossSection::Intro, -17, 0 }, { EBossSection::Intro, -17, 0 }, { EBossSection::Intro, -16, 1 }, { EBossSection::Intro, -17, 0 },
			{ EBossSection::A, -17, 0 }, { EBossSection::A, -17, 0 }, { EBossSection::A, -16, 1 }, { EBossSection::A, -16, 1 },
			{ EBossSection::A, -17, 0 }, { EBossSection::A, -17, 0 }, { EBossSection::A, -19, 0 }, { EBossSection::A, -16, 1 },
			{ EBossSection::B, -21, 1 }, { EBossSection::B, -21, 1 }, { EBossSection::B, -19, 0 }, { EBossSection::B, -19, 0 },
			{ EBossSection::B, -17, 0 }, { EBossSection::B, -17, 0 }, { EBossSection::B, -16, 1 }, { EBossSection::B, -16, 1 },
			{ EBossSection::Break, -17, 0 }, { EBossSection::Break, -17, 0 }, { EBossSection::Break, -16, 1 }, { EBossSection::Break, -17, 0 },
			{ EBossSection::Climax, -17, 0 }, { EBossSection::Climax, -17, 0 }, { EBossSection::Climax, -16, 1 }, { EBossSection::Climax, -16, 1 },
			{ EBossSection::Climax, -17, 0 }, { EBossSection::Climax, -17, 0 }, { EBossSection::Climax, -19, 0 }, { EBossSection::Climax, -16, 1 },
			{ EBossSection::Climax, -21, 1 }, { EBossSection::Climax, -19, 0 }, { EBossSection::Climax, -16, 1 }, { EBossSection::Climax, -17, 0 },
			{ EBossSection::Turn, -16, 1 }, { EBossSection::Turn, -16, 1 }, { EBossSection::Turn, -17, 1 }, { EBossSection::Turn, -17, 1 },
		};

		// The tunes: { semitones from A4, length in eighths }, eight eighths a bar (a zero length ends a bar
		// early). Nothing above A5.
		struct FTuneNote { float Note; int32 Eighths; };
		const FTuneNote BossTuneA[8][8] = {
			{ { 7, 2 }, { 10, 1 }, { 8, 1 }, { 7, 1 }, { 5, 1 }, { 7, 2 } },
			{ { 7, 1 }, { 8, 1 }, { 10, 1 }, { 12, 1 }, { 10, 2 }, { 8, 1 }, { 7, 1 } },
			{ { 8, 2 }, { 12, 1 }, { 10, 1 }, { 8, 1 }, { 7, 1 }, { 8, 2 } },
			{ { 5, 1 }, { 7, 1 }, { 8, 2 }, { 7, 4 } },
			{ { 7, 2 }, { 10, 1 }, { 8, 1 }, { 7, 1 }, { 5, 1 }, { 3, 2 } },
			{ { 2, 1 }, { 3, 1 }, { 5, 1 }, { 7, 1 }, { 8, 2 }, { 7, 2 } },
			{ { 5, 2 }, { 8, 1 }, { 7, 1 }, { 5, 1 }, { 3, 1 }, { 2, 2 } },
			{ { 3, 1 }, { 5, 1 }, { 7, 1 }, { 8, 1 }, { 7, 4 } },
		};
		const FTuneNote BossTuneB[8][8] = {
			{ { 3, 2 }, { 7, 2 }, { 10, 2 }, { 7, 2 } },
			{ { 8, 1 }, { 7, 1 }, { 5, 1 }, { 3, 1 }, { 7, 4 } },
			{ { 5, 2 }, { 8, 2 }, { 12, 2 }, { 8, 2 } },
			{ { 10, 1 }, { 8, 1 }, { 7, 1 }, { 5, 1 }, { 8, 4 } },
			{ { 7, 1 }, { 10, 1 }, { 12, 1 }, { 10, 1 }, { 8, 2 }, { 10, 2 } },
			{ { 12, 1 }, { 10, 1 }, { 8, 1 }, { 7, 1 }, { 5, 2 }, { 7, 2 } },
			{ { 8, 2 }, { 12, 2 }, { 10, 2 }, { 12, 2 } },
			{ { 12, 1 }, { 10, 1 }, { 8, 1 }, { 7, 1 }, { 8, 4 } },
		};
		const FTuneNote BossTuneEnd[4][8] = {
			{ { 7, 2 }, { 3, 2 }, { 7, 2 }, { 10, 2 } },
			{ { 8, 2 }, { 5, 2 }, { 8, 2 }, { 12, 2 } },
			{ { 12, 2 }, { 10, 1 }, { 8, 1 }, { 10, 2 }, { 12, 2 } },
			{ { 7, 8 } },
		};
	}

	TArray<int16> RenderMusic(EMusic Track)
	{
		switch (Track)
		{
		case EMusic::Town:
		{
			// Lanternrest: an easy plucked tune in D mixolydian. 16 bars at 92 bpm.
			const float Beat = 60.f / 92.f;
			const float Bar = Beat * 4.f;
			FBuffer B(Bar * 16.f, 11, true);
			struct FChord { float Root; float Tones[3]; };
			const FChord D = { -19.f, { -7.f, -3.f, 0.f } };
			const FChord C = { -21.f, { -9.f, -5.f, -2.f } };
			const FChord G = { -14.f, { -14.f, -10.f, -7.f } };
			const FChord A = { -24.f, { -12.f, -8.f, -5.f } };
			const FChord Progression[16] = { D, D, C, C, G, G, D, D, D, D, C, C, G, G, A, A };
			const int32 Pattern[8] = { 0, 1, 2, 1, 0, 2, 1, 2 };
			for (int32 b = 0; b < 16; ++b)
			{
				const FChord& Chord = Progression[b];
				const float T0 = b * Bar;
				B.Pluck(T0, Note(Chord.Root), 0.55f, Bar * 0.9f, 0.997f);
				B.Pluck(T0 + Beat * 2.f, Note(Chord.Root + 7.f), 0.35f, Bar * 0.45f, 0.996f);
				for (int32 e = 0; e < 8; ++e)
				{
					B.Pluck(T0 + e * Beat * 0.5f, Note(Chord.Tones[Pattern[e]] + 12.f), 0.3f, Beat * 1.5f, 0.994f);
				}
				if (b % 2 == 0)
				{
					for (float N : Chord.Tones)
					{
						B.Pad(T0, Bar * 2.f - 0.3f, Note(N), 0.06f, 0.6f, 0.8f);
					}
				}
			}
			// A simple melody on bells over the second half of each phrase.
			const float Melody[16] = { 7.f, 5.f, 4.f, 2.f, 2.f, 4.f, 5.f, 7.f, 9.f, 7.f, 5.f, 4.f, 2.f, 0.f, 4.f, 2.f };
			for (int32 i = 0; i < 16; ++i)
			{
				const int32 BarIndex = (i / 4) * 4 + 2 + (i % 4) / 2;
				const float T = BarIndex * Bar + (i % 2) * Beat * 2.f;
				B.Bell(T, Note(Melody[i] + 5.f), 0.22f, 2.2f, BellRatios);
			}
			B.Echo(Beat * 0.75f, 0.3f, 0.25f);
			B.Finish(0.6f);
			return B.ToPCM();
		}

		case EMusic::Dungeon:
		case EMusic::DungeonTension:
		case EMusic::DungeonCombat:
		case EMusic::DungeonDanger:
			// The dungeon music is a floor theme's score; UDelveAudio asks for the theme it needs. This is
			// only reached without one, so play the crypt's.
			return DelveThemeScore::RenderPart(0, Track == EMusic::DungeonTension ? 1 : Track == EMusic::DungeonCombat ? 2
				: Track == EMusic::DungeonDanger ? 3 : 0);

		case EMusic::Boss:
		{
			// Epic and symphonic, 68 s before it repeats: war drums and timpani, a low string-and-piano
			// ostinato leaning on the menacing F against E, violins in tremolo, brass stabs, and the tune on
			// horns, then violins, then the full brass. It builds from an intro through two themes and a
			// drum break to a climax, then turns back round.
			using namespace DelveScore;
			FBuffer B(BossLength, 37, true);
			const float Q = BossBeat;
			constexpr float Dark = 0.3f;   // the strings' tone: low, muted, no sheen
			auto War = [&B](float T, float Amp) { B.Drum(T, 44.f, Amp * 1.15f, 4.f, Amp * 0.15f, 350.f); };
			auto Timp = [&B](float T, float Semitone, float Amp) { B.Timpani(T, Note(Semitone), Amp); };
			// Who plays the tune: 0 horns, 1 violins, 2 everyone (brass, violins an octave up, piano).
			auto PlayTune = [&B, Q](float T0, const FTuneNote* Bar, int32 Max, int32 Who)
			{
				float T = T0;
				for (int32 k = 0; k < Max && Bar[k].Eighths > 0; ++k)
				{
					const float Length = Bar[k].Eighths * Q * 0.5f;
					const float N = Bar[k].Note;
					if (Who == 0)
					{
						B.Brass(T, Note(N - 12.f), 0.15f, Length * 0.92f, 0.25f);    // horns
						B.Brass(T, Note(N - 24.f), 0.11f, Length * 0.92f, 0.2f);     // and an octave down
					}
					else if (Who == 1)
					{
						B.Strings(T, Note(N - 12.f), 0.15f, Length * 0.98f, 0.08f, Dark);   // violas and cellos, legato
						B.Strings(T, Note(N - 24.f), 0.11f, Length * 0.98f, 0.08f, Dark);
					}
					else
					{
						B.Brass(T, Note(N - 12.f), 0.16f, Length * 0.92f, 0.5f);     // horns and trumpets
						B.Brass(T, Note(N - 24.f), 0.14f, Length * 0.92f, 0.35f);    // trombones
						B.Strings(T, Note(N - 12.f), 0.11f, Length * 0.98f, 0.06f, Dark);
						B.Piano(T, Note(N - 24.f), 0.12f, Length);
					}
					T += Length;
				}
			};
			for (int32 b = 0; b < BossBars; ++b)
			{
				const FBossBar& Bar = BossPlan[b];
				const float T0 = b * 4.f * Q;
				const float R = Bar.Root;
				const float Tones[3] = { R, R + (Bar.Quality ? 4.f : 3.f), R + 7.f };
				const EBossSection Sec = Bar.Section;
				const bool bBand = Sec == EBossSection::A || Sec == EBossSection::B || Sec == EBossSection::Climax;

				// ---- Drums and the gurdy's dog
				switch (Sec)
				{
				case EBossSection::Intro:
					War(T0, 0.55f + 0.1f * b);
					War(T0 + 2.f * Q, 0.45f + 0.1f * b);
					if (b >= 2)
					{
						Timp(T0 + 3.5f * Q, -34.f, 0.35f);
					}
					if (b == 3)
					{
						for (int32 k = 0; k < 8; ++k)
						{
							Timp(T0 + 2.f * Q + k * Q * 0.25f, -29.f, 0.15f + 0.04f * k);   // a timpani roll into the theme
						}
					}
					break;
				case EBossSection::A:
				case EBossSection::B:
					War(T0, 0.9f);
					FrameDrum(B, T0 + 1.5f * Q, 0.4f);
					War(T0 + 2.f * Q, 0.7f);
					FrameDrum(B, T0 + Q, 0.35f);
					FrameDrum(B, T0 + 3.f * Q, 0.35f);
					Timp(T0, R - 12.f, 0.4f);
					if (Sec == EBossSection::B && b % 2 == 1)
					{
						for (int32 k = 0; k < 4; ++k)
						{
							Timp(T0 + 3.f * Q + k * Q * 0.25f, -29.f, 0.18f + 0.05f * k);
						}
					}
					break;
				case EBossSection::Break:
				{
					// Drums alone, louder every beat, and the piano tolling.
					const int32 InBreak = b - 20;
					for (int32 q = 0; q < 4; ++q)
					{
						War(T0 + q * Q, FMath::Min(1.f, 0.5f + InBreak * 0.12f + q * 0.03f));
					}
					B.Piano(T0, Note(R - 24.f), 0.3f, 4.f * Q);
					// Low brass swelling on the root and fifth under the drums.
					B.Brass(T0, Note(R - 12.f), 0.12f + 0.03f * InBreak, 3.8f * Q, 0.3f);
					B.Brass(T0, Note(R - 5.f), 0.08f + 0.02f * InBreak, 3.8f * Q, 0.3f);
					if (InBreak == 3)
					{
						for (int32 k = 0; k < 16; ++k)
						{
							Timp(T0 + k * Q * 0.25f, -29.f, 0.12f + 0.03f * k);
						}
					}
					break;
				}
				case EBossSection::Climax:
				{
					const float Accents[4] = { 0.95f, 0.6f, 0.85f, 0.6f };
					for (int32 q = 0; q < 4; ++q)
					{
						War(T0 + q * Q, Accents[q]);
						FrameDrum(B, T0 + (q + 0.5f) * Q, 0.35f);
					}
					Timp(T0, R - 12.f, 0.5f);
					Timp(T0 + 2.f * Q, R - 5.f, 0.35f);
					if (b % 2 == 1)
					{
						for (int32 k = 0; k < 6; ++k)
						{
							Timp(T0 + 3.f * Q + k * Q / 6.f, -29.f, 0.2f + 0.05f * k);
						}
					}
					break;
				}
				case EBossSection::Turn:
				{
					// Turning back round: war drums on one and three, then a fill tumbling down the toms.
					const int32 InTurn = b - 36;
					War(T0, 0.85f);
					War(T0 + 2.f * Q, 0.7f);
					if (InTurn >= 2)
					{
						// The timpani tumble down: B, A, G, F#, E... into the intro's low E.
						const float Fall[8] = { -22.f, -24.f, -26.f, -27.f, -29.f, -31.f, -32.f, -34.f };
						for (int32 e = 0; e < 8; ++e)
						{
							Timp(T0 + e * Q * 0.5f, Fall[(e + (InTurn - 2) * 4) % 8], 0.35f + 0.03f * e);
						}
					}
					break;
				}
				}

				// ---- The intro's low piano octaves
				if (Sec == EBossSection::Intro)
				{
					B.Piano(T0, Note(R - 12.f), 0.28f, 4.f * Q);
					B.Piano(T0, Note(R - 24.f), 0.3f, 4.f * Q);
					// Low strings swelling, and the horns joining for the last two bars.
					B.Strings(T0, Note(R - 24.f), 0.14f, 4.f * Q, 1.2f, Dark);
					B.Strings(T0, Note(R - 12.f), 0.12f, 4.f * Q, 1.2f, Dark);
					if (b >= 2)
					{
						B.Brass(T0, Note(Tones[0] - 12.f), 0.1f + 0.04f * (b - 2), 3.8f * Q, 0.2f);
						B.Brass(T0, Note(Tones[2] - 12.f), 0.08f + 0.03f * (b - 2), 3.8f * Q, 0.2f);
					}
				}

				// ---- The piano ostinato: eighths low down, nudging up to F against the E
				if (bBand || Sec == EBossSection::Turn)
				{
					const bool bOnE = !Bar.Quality && R == -17.f;
					const float Nudge = bOnE ? R - 11.f : R - 5.f;
					const float Ostinato[8] = { R - 12.f, R - 12.f, R, R - 12.f, Nudge, R - 12.f, R, R - 12.f };
					for (int32 e = 0; e < 8; ++e)
					{
						// Cellos and basses digging in, the piano hammering with them.
						B.Strings(T0 + e * Q * 0.5f, Note(Ostinato[e]), e % 2 ? 0.13f : 0.18f, Q * 0.4f, 0.015f, Dark);
						B.Piano(T0 + e * Q * 0.5f, Note(Ostinato[e]), e % 2 ? 0.1f : 0.14f, Q * 0.45f);
						if (e % 2 == 0)
						{
							B.Strings(T0 + e * Q * 0.5f, Note(Ostinato[e] - 12.f), 0.12f, Q * 0.4f, 0.015f, Dark);   // basses an octave down
						}
					}
				}

				// ---- Violin tremolo and brass stabs
				if (bBand)
				{
					for (int32 k = 0; k < 16; ++k)
					{
						// Violas in tremolo on the chord, low.
						B.Strings(T0 + k * Q * 0.25f, Note(k % 2 ? Tones[0] : Tones[2]), k % 4 == 0 ? 0.07f : 0.05f, Q * 0.22f, 0.01f, Dark);
					}
					const bool bClimax = Sec == EBossSection::Climax;
					const float StabsBand[2] = { 0.f, 2.5f };
					const float StabsClimax[4] = { 0.f, 1.5f, 2.5f, 3.5f };
					const int32 NumStabs = bClimax ? 4 : 2;
					for (int32 s = 0; s < NumStabs; ++s)
					{
						const float At = T0 + (bClimax ? StabsClimax[s] : StabsBand[s]) * Q;
						for (float N : Tones)
						{
							B.Brass(At, Note(N), 0.08f, Q * 0.5f, 0.45f);   // brass stabs
						}
						B.Brass(At, Note(R - 12.f), 0.1f, Q * 0.5f, 0.35f);
					}
					// A low brass pedal holding the root under everything.
					B.Brass(T0, Note(R - 24.f), 0.07f, 3.9f * Q, 0.15f);
				}
				if (Sec == EBossSection::Turn)
				{
					for (float N : Tones)
					{
						B.Brass(T0, Note(N), 0.1f, 1.8f * Q, 0.4f);
						B.Brass(T0 + 2.f * Q, Note(N), 0.09f, 1.8f * Q, 0.4f);
						B.Strings(T0, Note(N - 12.f), 0.08f, 3.8f * Q, 0.3f, Dark);
					}
				}

				// ---- The tunes
				if (Sec == EBossSection::A)
				{
					PlayTune(T0, BossTuneA[b - 4], 8, 0);
				}
				else if (Sec == EBossSection::B)
				{
					PlayTune(T0, BossTuneB[b - 12], 8, 1);
				}
				else if (Sec == EBossSection::Climax)
				{
					PlayTune(T0, b < 32 ? BossTuneA[b - 24] : BossTuneEnd[b - 32], 8, 2);
				}
			}
			B.Room(0.3f);   // a bigger hall than the floors
			B.Level(Mix * 0.55f);   // leaves room for the danger layer on top
			return B.ToPCM();
		}
		case EMusic::BossDanger:
		{
			// In step with the boss: a heartbeat every two beats, the piano tolling a low E every two bars,
			// and muted strings swelling on E against F (bowed, so nothing hisses).
			using namespace DelveScore;
			FBuffer B(BossLength, 43, true);
			for (int32 k = 0; BossBeat * 2.f * k < BossLength - 0.05f; ++k)
			{
				Heartbeat(B, BossBeat * 2.f * k, k % 2 ? 0.6f : 0.8f);
			}
			for (int32 k = 0; BossBeat * 8.f * k < BossLength - 0.05f; ++k)
			{
				B.Piano(BossBeat * 8.f * k, Note(-41.f), 0.25f, 3.f);
				B.Strings(BossBeat * 8.f * k, Note(-5.f), 0.06f, BossBeat * 7.f, BossBeat * 3.f);
				B.Strings(BossBeat * 8.f * k, Note(-4.f), 0.05f, BossBeat * 7.f, BossBeat * 3.f);
			}
			B.Room(RoomMix);
			B.Level(Mix * 0.65f);
			return B.ToPCM();
		}
		default:
			break;
		}
		FBuffer Silence(0.1f, 1);
		return Silence.ToPCM();
	}

	TArray<int16> RenderAmbience(EAmbience Ambience)
	{
		switch (Ambience)
		{
		case EAmbience::Shore:
		{
			// Waves rolling in, and the odd gull.
			FBuffer B(24.f, 51, true);
			for (int32 i = 0; i < 6; ++i)
			{
				const float T = i * 4.f + FMath::Abs(B.Rand()) * 1.2f;
				B.Noise(T, 5.f, 0.5f, 250.f, 900.f, 0, 0.3f, 2.2f, 0.6f, true);
				B.Noise(T + 1.8f, 2.6f, 0.2f, 1800.f, 900.f, 1, 0.3f, 0.6f, 1.2f);   // foam hiss
			}
			for (float T : { 5.5f, 6.1f, 17.3f })
			{
				B.Voice(T, 0.35f, 1500.f, 1050.f, 0.12f, 2100.f, 3200.f, 0.1f, 12.f);
			}
			B.Finish(0.5f);
			return B.ToPCM();
		}
		case EAmbience::Cave:
		{
			// Distant rumble, a breath of wind, water dripping somewhere.
			FBuffer B(28.f, 67, true);
			B.Noise(0.f, 29.f, 0.4f, 90.f, 110.f, 0, 0.3f, 1.f, 0.f, true);
			B.Noise(0.f, 29.f, 0.08f, 500.f, 900.f, 1, 0.7f, 1.f, 0.f);
			for (int32 i = 0; i < 9; ++i)
			{
				const float T = i * 3.1f + FMath::Abs(B.Rand()) * 1.5f;
				const float F = 1400.f + 700.f * FMath::Abs(B.Rand());
				B.Tone(T, 0.06f, F, F * 0.55f, 0.25f, EWave::Sine, 0.001f, 40.f);
			}
			B.Echo(0.35f, 0.45f, 0.4f);
			B.Finish(0.5f);
			return B.ToPCM();
		}
		case EAmbience::Engine:
		{
			// The machine: a low thrum, pistons sighing on a slow beat, gears ticking, far-off clanks and arcs.
			FBuffer B(24.f, 1101, true);
			B.Tone(0.f, 24.f, 55.f, 55.f, 0.10f, EWave::Saw, 1.f, 0.f);
			B.Tone(0.f, 24.f, 110.5f, 110.5f, 0.05f, EWave::Triangle, 1.f, 0.f);
			B.Noise(0.f, 25.f, 0.25f, 70.f, 90.f, 0, 0.3f, 1.f, 0.f, true);
			for (int32 i = 0; i < 12; ++i)
			{
				B.Noise(i * 2.f, 0.9f, 0.16f, 1800.f, 900.f, 1, 0.3f, 0.15f, 3.f);         // a piston venting
				B.Drum(i * 2.f + 1.f, 60.f, 0.25f, 9.f, 0.05f, 600.f);                    // and thumping home
			}
			for (int32 i = 0; i < 96; ++i)
			{
				B.Tone(i * 0.25f, 0.02f, i % 2 ? 2100.f : 2700.f, 2000.f, 0.025f, EWave::Sine, 0.0005f, 150.f);
			}
			for (const float T : { 3.3f, 11.7f, 18.2f })
			{
				B.Bell(T, 310.f, 0.08f, 5.f, { 1.f, 2.4f, 3.9f, 6.1f });                  // iron clank
			}
			for (const float T : { 7.4f, 20.5f })
			{
				for (int32 c = 0; c < 18; ++c) B.Noise(T + c * 0.018f, 0.015f, 0.12f, 6000.f, 5000.f, 1, 0.3f, 0.0005f, 100.f);   // an arc crackling
			}
			B.Echo(0.3f, 0.35f, 0.3f);
			B.Finish(0.45f);
			return B.ToPCM();
		}
		case EAmbience::Gloam:
		{
			// Almost nothing: a dark hush, a breath close by, whispers you can't make out.
			FBuffer B(30.f, 1103, true);
			B.Noise(0.f, 31.f, 0.22f, 50.f, 60.f, 0, 0.3f, 1.f, 0.f, true);
			for (const float T : { 4.f, 17.f, 25.f })
			{
				B.Noise(T, 2.2f, 0.06f, 700.f, 500.f, 1, 0.2f, 0.9f, 1.4f);                   // a slow breath in...
				B.Noise(T + 2.3f, 2.6f, 0.05f, 500.f, 380.f, 1, 0.2f, 0.4f, 1.2f);            // ...and out
			}
			for (const float T : { 9.f, 9.6f, 10.1f, 21.f, 21.4f })
			{
				B.Voice(T, 0.35f, 180.f, 150.f, 0.035f, 2400.f, 3400.f, 1.f, 0.f);         // a whisper
			}
			B.Echo(0.55f, 0.5f, 0.45f);
			B.Finish(0.35f);
			return B.ToPCM();
		}
		case EAmbience::Court:
		{
			// Still air in a stone hall, grit trickling from the statues, stone grinding somewhere behind you.
			FBuffer B(26.f, 1105, true);
			B.Noise(0.f, 27.f, 0.18f, 160.f, 200.f, 0, 0.3f, 1.f, 0.f, true);
			B.Noise(0.f, 27.f, 0.03f, 1500.f, 1800.f, 1, 0.6f, 1.f, 0.f);
			for (int32 i = 0; i < 7; ++i)
			{
				const float T = 26.f * FMath::Abs(B.Rand());
				for (int32 c = 0; c < 24; ++c) B.Noise(T + c * 0.04f + 0.02f * B.Rand(), 0.01f, 0.07f * (1.f - c / 24.f), 5000.f, 4000.f, 1, 0.5f, 0.0005f, 150.f);   // grit trickling
			}
			for (const float T : { 6.f, 19.f })
			{
				B.Voice(T, 1.6f, 45.f, 38.f, 0.12f, 250.f, 600.f, 1.f);                       // stone grinding
			}
			B.Bell(13.f, 420.f, 0.03f, 1.2f, { 1.f, 2.f, 2.97f });                        // a fountain's last drip rings out
			B.Echo(0.5f, 0.5f, 0.45f);
			B.Finish(0.4f);
			return B.ToPCM();
		}
		case EAmbience::Heartstone:
		{
			// The heart of the dungeon: a slow heartbeat through the rock, wet creaks, something seeping.
			FBuffer B(24.f, 1107, true);
			B.Noise(0.f, 25.f, 0.3f, 60.f, 75.f, 0, 0.3f, 1.f, 0.f, true);
			for (int32 i = 0; i < 24; ++i)
			{
				B.Drum(i * 1.f, 42.f, 0.6f, 10.f, 0.02f, 300.f);
				B.Drum(i * 1.f + 0.25f, 42.f, 0.4f, 10.f, 0.02f, 300.f);
			}
			for (const float T : { 3.5f, 13.2f, 19.f })
			{
				B.Voice(T, 1.1f, 70.f, 55.f, 0.07f, 320.f, 900.f, 0.8f);                      // flesh creaking
			}
			for (int32 i = 0; i < 14; ++i)
			{
				const float T = 24.f * FMath::Abs(B.Rand());
				B.Tone(T, 0.12f, 120.f, 260.f, 0.08f, EWave::Sine, 0.02f, 18.f);             // a thick bubble
			}
			B.Echo(0.3f, 0.4f, 0.35f);
			B.Finish(0.45f);
			return B.ToPCM();
		}
		case EAmbience::Unmade:
		{
			// Wind blowing through nothing, a deep hum under it, and chimes ringing backwards.
			FBuffer B(28.f, 1109, true);
			B.Tone(0.f, 28.f, 41.f, 41.f, 0.06f, EWave::Sine, 2.f, 0.f);
			for (int32 i = 0; i < 5; ++i)
			{
				const float T = i * 5.6f;
				const float F = 700.f + 500.f * FMath::Abs(B.Rand());
				B.Noise(T, 8.f, 0.18f, F * 1.6f, F, 1, 0.9f, 3.f, 0.4f);                      // a gust, whistling down
			}
			for (const float T : { 5.f, 12.5f, 16.f, 24.f })
			{
				FBuffer R(2.5f, 1110, false);
				R.Bell(0.f, 1320.f + 330.f * FMath::Abs(B.Rand()), 0.1f, 1.8f, { 1.f, 2.f, 3.01f });
				const int32 N = R.Num();
				const int32 Base = static_cast<int32>(T * SampleRate);
				for (int32 k = 0; k < N; ++k) B.Add(Base + k, R.Samples[N - 1 - k] * (k < N - 200 ? 1.f : (N - k) / 200.f));
			}
			B.Echo(0.6f, 0.5f, 0.45f);
			B.Finish(0.4f);
			return B.ToPCM();
		}
		case EAmbience::Crypt:
		{
			// Still, cold air; water dripping in the dark; now and then a moan from somewhere far off.
			FBuffer B(28.f, 71, true);
			B.Noise(0.f, 29.f, 0.35f, 70.f, 90.f, 0, 0.3f, 1.f, 0.f, true);
			for (int32 i = 0; i < 10; ++i)
			{
				const float T = i * 2.8f + FMath::Abs(B.Rand()) * 1.4f;
				const float F = 1300.f + 600.f * FMath::Abs(B.Rand());
				B.Tone(T, 0.06f, F, F * 0.55f, 0.22f, EWave::Sine, 0.001f, 40.f);
			}
			for (const float T : { 6.f, 19.f })
			{
				B.Voice(T, 3.f, 110.f, 92.f, 0.08f, 380.f, 820.f, 0.2f, 3.f);
			}
			B.Echo(0.4f, 0.5f, 0.45f);
			B.Finish(0.45f);
			return B.ToPCM();
		}
		case EAmbience::Fungal:
		{
			// Damp: soft bubbling from the caps, things chittering, a humid hum.
			FBuffer B(26.f, 73, true);
			B.Noise(0.f, 27.f, 0.12f, 180.f, 220.f, 1, 0.4f, 1.f, 0.f);
			for (int32 i = 0; i < 40; ++i)
			{
				const float T = 26.f * FMath::Abs(B.Rand());
				const float F = 180.f + 260.f * FMath::Abs(B.Rand());
				B.Tone(T, 0.09f, F, F * 1.9f, 0.12f, EWave::Sine, 0.01f, 25.f);   // a bubble rising and popping
			}
			for (int32 i = 0; i < 6; ++i)
			{
				const float T = i * 4.3f + FMath::Abs(B.Rand());
				for (int32 c = 0; c < 6; ++c) B.Noise(T + c * 0.045f, 0.02f, 0.12f, 5200.f, 4800.f, 1, 0.8f, 0.001f, 80.f);
			}
			B.Echo(0.3f, 0.35f, 0.3f);
			B.Finish(0.4f);
			return B.ToPCM();
		}
		case EAmbience::Warrens:
		{
			// Scurrying in the walls, squeaks, gnawing, drips.
			FBuffer B(24.f, 79, true);
			B.Noise(0.f, 25.f, 0.25f, 80.f, 100.f, 0, 0.3f, 1.f, 0.f, true);
			for (int32 i = 0; i < 9; ++i)
			{
				const float T = 24.f * FMath::Abs(B.Rand());
				for (int32 c = 0; c < 14; ++c) B.Noise(T + c * 0.03f, 0.012f, 0.15f, 3200.f, 2800.f, 1, 0.6f, 0.001f, 120.f);   // a scurry
			}
			for (int32 i = 0; i < 5; ++i)
			{
				const float T = 24.f * FMath::Abs(B.Rand());
				B.Voice(T, 0.12f, 1900.f, 2400.f, 0.07f, 2600.f, 3800.f, 0.1f, 20.f);   // a squeak
			}
			B.Echo(0.25f, 0.35f, 0.3f);
			B.Finish(0.4f);
			return B.ToPCM();
		}
		case EAmbience::Forge:
		{
			// Furnaces roaring, coals crackling, steam hissing, and far off, hammers on anvils.
			FBuffer B(26.f, 83, true);
			B.Noise(0.f, 27.f, 0.6f, 60.f, 80.f, 0, 0.4f, 1.f, 0.f, true);
			B.Noise(0.f, 27.f, 0.12f, 300.f, 380.f, 1, 0.5f, 1.f, 0.f);
			for (int32 i = 0; i < 60; ++i)
			{
				B.Noise(26.f * FMath::Abs(B.Rand()), 0.02f, 0.18f, 2500.f, 1800.f, 1, 0.5f, 0.001f, 90.f);   // crackles
			}
			for (const float T : { 4.f, 15.f })
			{
				B.Noise(T, 2.5f, 0.14f, 5000.f, 4000.f, 2, 0.3f, 0.4f, 1.2f);                            // steam
			}
			for (const float T : { 2.f, 2.6f, 9.5f, 10.1f, 10.7f, 20.f })
			{
				B.Bell(T, 620.f, 0.09f, 9.f, { 1.f, 2.76f, 5.4f });                                      // hammer on anvil
			}
			B.Echo(0.33f, 0.4f, 0.35f);
			B.Finish(0.45f);
			return B.ToPCM();
		}
		case EAmbience::Frost:
		{
			// Wind howling through the hollows, ice creaking, a tinkle of falling ice.
			FBuffer B(28.f, 89, true);
			for (int32 i = 0; i < 6; ++i)
			{
				const float T = i * 4.7f;
				const float F = 500.f + 400.f * FMath::Abs(B.Rand());
				B.Noise(T, 7.f, 0.3f, F, F * 1.7f, 1, 0.85f, 2.5f, 0.5f);       // a gust, whistling up
			}
			B.Noise(0.f, 29.f, 0.1f, 200.f, 260.f, 0, 0.3f, 1.f, 0.f, true);
			for (const float T : { 5.f, 13.f, 22.f })
			{
				B.Voice(T, 0.7f, 60.f, 48.f, 0.1f, 300.f, 700.f, 0.9f);            // ice creaking
			}
			for (int32 i = 0; i < 8; ++i)
			{
				B.Bell(28.f * FMath::Abs(B.Rand()), 3000.f + 1500.f * FMath::Abs(B.Rand()), 0.05f, 14.f, { 1.f, 2.3f });
			}
			B.Echo(0.45f, 0.4f, 0.35f);
			B.Finish(0.45f);
			return B.ToPCM();
		}
		case EAmbience::Flooded:
		{
			// Water running somewhere, dripping into pools, lapping, a gurgle.
			FBuffer B(26.f, 97, true);
			B.Noise(0.f, 27.f, 0.25f, 1200.f, 1500.f, 1, 0.3f, 1.f, 0.f);
			B.Noise(0.f, 27.f, 0.2f, 150.f, 180.f, 0, 0.3f, 1.f, 0.f, true);
			for (int32 i = 0; i < 18; ++i)
			{
				const float T = 26.f * FMath::Abs(B.Rand());
				const float F = 700.f + 900.f * FMath::Abs(B.Rand());
				B.Tone(T, 0.08f, F, F * 1.6f, 0.2f, EWave::Sine, 0.001f, 30.f);   // a drip into water
			}
			for (const float T : { 7.f, 18.f })
			{
				for (int32 g = 0; g < 5; ++g) B.Tone(T + g * 0.11f, 0.1f, 140.f + g * 20.f, 260.f, 0.15f, EWave::Sine, 0.01f, 20.f);   // gurgle
			}
			B.Echo(0.35f, 0.45f, 0.4f);
			B.Finish(0.45f);
			return B.ToPCM();
		}
		case EAmbience::Ossuary:
		{
			// Dry air whistling through stacked bones, a rattle, and a bell tolling far away.
			FBuffer B(28.f, 101, true);
			B.Noise(0.f, 29.f, 0.12f, 900.f, 1100.f, 1, 0.9f, 1.f, 0.f);
			B.Noise(0.f, 29.f, 0.25f, 70.f, 90.f, 0, 0.3f, 1.f, 0.f, true);
			for (int32 i = 0; i < 4; ++i)
			{
				const float T = 28.f * FMath::Abs(B.Rand());
				for (int32 c = 0; c < 8; ++c) B.Noise(T + c * 0.05f + 0.02f * B.Rand(), 0.02f, 0.18f, 1800.f, 1300.f, 1, 0.7f, 0.001f, 70.f);
			}
			B.Bell(9.f, 180.f, 0.12f, 1.5f, { 1.f, 2.0f, 2.76f, 4.1f });
			B.Echo(0.5f, 0.5f, 0.4f);
			B.Finish(0.45f);
			return B.ToPCM();
		}
		case EAmbience::Crystal:
		{
			// The crystals hum in fifths; chimes ring out as they settle.
			FBuffer B(24.f, 103, true);
			B.Pad(0.f, 25.f, Note(-24.f), 0.12f, 4.f, 4.f);
			B.Pad(0.f, 25.f, Note(-17.f), 0.08f, 5.f, 5.f);
			for (int32 i = 0; i < 12; ++i)
			{
				const float T = 24.f * FMath::Abs(B.Rand());
				static const float Scale[] = { 0.f, 3.f, 7.f, 10.f, 12.f, 15.f };
				B.Bell(T, Note(Scale[i % 6] + 12.f), 0.08f, 3.f, { 1.f, 2.01f, 3.03f });
			}
			B.Echo(0.5f, 0.55f, 0.45f);
			B.Finish(0.4f);
			return B.ToPCM();
		}
		case EAmbience::Sanctum:
		{
			// Low chanting somewhere beyond the walls, a slow drum, braziers crackling.
			FBuffer B(24.f, 107, true);
			for (int32 i = 0; i < 4; ++i)
			{
				B.Voice(i * 6.f, 5.f, 98.f, 98.f, 0.09f, 450.f, 900.f, 0.15f, 4.f);
				B.Voice(i * 6.f + 0.2f, 5.f, 147.f, 147.f, 0.05f, 500.f, 1000.f, 0.15f, 4.5f);
			}
			for (float T = 0.f; T < 24.f; T += 3.f)
			{
				B.Drum(T, 55.f, 0.25f, 6.f, 0.05f, 400.f);
			}
			for (int32 i = 0; i < 40; ++i)
			{
				B.Noise(24.f * FMath::Abs(B.Rand()), 0.02f, 0.1f, 2600.f, 1900.f, 1, 0.5f, 0.001f, 90.f);
			}
			B.Echo(0.45f, 0.5f, 0.4f);
			B.Finish(0.45f);
			return B.ToPCM();
		}
		case EAmbience::Overgrown:
		{
			// Leaves stirring in a draught, crickets, roots creaking, water seeping.
			FBuffer B(24.f, 109, true);
			for (int32 i = 0; i < 5; ++i)
			{
				B.Noise(i * 4.8f, 5.f, 0.18f, 1500.f, 2500.f, 1, 0.3f, 1.5f, 0.6f);
			}
			for (float T = 0.f; T < 24.f; T += 0.9f + 0.4f * FMath::Abs(B.Rand()))
			{
				for (int32 c = 0; c < 3; ++c) B.Tone(T + c * 0.06f, 0.04f, 4200.f, 4300.f, 0.04f, EWave::Sine, 0.003f, 50.f);   // a cricket
			}
			for (const float T : { 8.f, 17.f })
			{
				B.Voice(T, 0.8f, 70.f, 60.f, 0.06f, 300.f, 650.f, 0.8f);   // a root creaking
			}
			B.Echo(0.3f, 0.35f, 0.3f);
			B.Finish(0.4f);
			return B.ToPCM();
		}
		case EAmbience::TownForge:
		{
			// Hadda at work: bouts of hammering (heavy blows on the hot iron, a bright tap on the bare anvil
			// between), the fire's roar and crackle, the bellows breathing it up, and a quench hissing.
			FBuffer B(20.f, 211, true);
			B.Noise(0.f, 21.f, 0.1f, 220.f, 260.f, 0, 0.3f, 1.f, 0.f, true);
			for (int32 i = 0; i < 70; ++i)
			{
				const float T = FMath::Abs(B.Rand()) * 20.f;
				B.Noise(T, 0.02f, 0.12f + 0.15f * FMath::Abs(B.Rand()), 2600.f, 1900.f, 1, 0.5f, 0.001f, 120.f);
			}
			for (const float T : { 2.5f, 7.8f, 13.2f, 18.f })
			{
				B.Noise(T, 1.5f, 0.22f, 280.f, 520.f, 0, 0.4f, 0.6f, 1.4f, true);    // the bellows
				B.Noise(T + 0.4f, 1.6f, 0.1f, 600.f, 900.f, 1, 0.3f, 0.5f, 1.2f);     // the fire flaring
			}
			for (const float Bout : { 0.4f, 8.6f })
			{
				const int32 Blows = 7 + (Bout > 1.f ? 3 : 0);
				for (int32 k = 0; k < Blows; ++k)
				{
					const float T = Bout + k * 0.62f;
					const float Give = 1.f + 0.03f * B.Rand();
					B.Bell(T, 1050.f * Give, 0.35f, 26.f, MetalRatios);         // the blow on hot iron: dull, short
					Thud(B, T, 140.f, 0.25f, 0.12f);
					if (k % 2 == 1) B.Bell(T + 0.31f, 1950.f * Give, 0.16f, 7.f, MetalRatios);   // the ringing tap
				}
			}
			B.Noise(15.4f, 2.6f, 0.26f, 4200.f, 2600.f, 2, 0.3f, 0.02f, 1.3f);   // quenched
			for (int32 i = 0; i < 18; ++i)
			{
				const float T = 15.5f + FMath::Abs(B.Rand()) * 1.8f;
				B.Tone(T, 0.04f, 500.f + 400.f * FMath::Abs(B.Rand()), 900.f, 0.05f, EWave::Sine, 0.002f, 60.f);   // bubbling
			}
			B.Echo(0.11f, 0.2f, 0.15f);
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case EAmbience::TownInn:
		{
			// The Salted Lantern of an evening: a fiddle jig over a lute, feet stamping the beat, the murmur
			// of talk, mugs knocked together and bursts of laughter, all inside its walls.
			FBuffer B(24.f, 223, true);
			// The tune, in D: an A part and a B part of four bars, 6/8 at a dotted crotchet of 100 (a bar every
			// 1.2 s), played A A B B A to fill the loop exactly.
			struct FNote { float Semis; int32 Eighths; };
			const TArray<TArray<FNote>> APart = {
				{ { 5, 2 }, { 9, 1 }, { 12, 2 }, { 9, 1 } }, { { 10, 2 }, { 14, 1 }, { 12, 2 }, { 9, 1 } },
				{ { 7, 2 }, { 9, 1 }, { 10, 1 }, { 9, 1 }, { 7, 1 } }, { { 5, 2 }, { 7, 1 }, { 5, 3 } } };
			const TArray<TArray<FNote>> BPart = {
				{ { 12, 2 }, { 14, 1 }, { 12, 2 }, { 9, 1 } }, { { 12, 2 }, { 17, 1 }, { 16, 2 }, { 14, 1 } },
				{ { 12, 2 }, { 9, 1 }, { 7, 1 }, { 5, 1 }, { 7, 1 } }, { { 9, 2 }, { 7, 1 }, { 5, 3 } } };
			const float AChords[4] = { -7.f, -2.f, 0.f, -7.f }, BChords[4] = { -7.f, -7.f, 0.f, -7.f };   // D, G, A, D / D, D, A, D (roots)
			constexpr float Eighth = 0.2f, Bar = 1.2f;
			int32 BarIndex = 0;
			for (const int32 Section : { 0, 0, 1, 1, 0 })
			{
				const TArray<TArray<FNote>>& Part = Section == 0 ? APart : BPart;
				for (int32 b = 0; b < 4; ++b, ++BarIndex)
				{
					const float Start = BarIndex * Bar;
					float T = Start;
					for (const FNote& N : Part[b])
					{
						const float Len = N.Eighths * Eighth;
						const float F = Note(N.Semis);
						B.Tone(T, Len * 0.92f, F, F, 0.075f, EWave::Saw, 0.025f, 0.8f, 5.5f, 0.007f);    // the fiddle
						B.Tone(T, Len * 0.92f, F * 2.f, F * 2.f, 0.02f, EWave::Triangle, 0.02f, 1.2f);   // its brighter overtone
						T += Len;
					}
					const float Root = (Section == 0 ? AChords : BChords)[b];
					B.Lute(Start, Note(Root - 12.f), 0.16f, Bar * 0.5f);
					for (const float Up : { 0.f, 4.f, 7.f })   // a major chord strummed on the fourth quaver B.Lute(Start + 3.f * Eighth + Up * 0.004f, Note(Root + Up), 0.08f, Bar * 0.45f);
					B.Drum(Start, 70.f, 0.16f, 12.f, 0.06f, 700.f);                  // feet on the boards
					B.Drum(Start + 3.f * Eighth, 75.f, 0.11f, 12.f, 0.05f, 700.f);
				}
			}
			// Talk: dozens of short overlapping syllables, low and indistinct.
			for (int32 i = 0; i < 170; ++i)
			{
				const float T = FMath::Abs(B.Rand()) * 24.f, Dur = 0.12f + 0.22f * FMath::Abs(B.Rand());
				const bool bHigh = B.Rand() > 0.3f;
				const float F0 = (bHigh ? 190.f : 110.f) * (0.9f + 0.2f * FMath::Abs(B.Rand()));
				B.Voice(T, Dur, F0, F0 * (0.85f + 0.3f * FMath::Abs(B.Rand())), 0.035f, 350.f + 450.f * FMath::Abs(B.Rand()), 1000.f + 1200.f * FMath::Abs(B.Rand()), 0.1f);
			}
			for (const float T : { 4.3f, 13.1f, 20.6f })
			{
				for (int32 k = 0; k < 5; ++k)   // ha-ha-ha
				{
					const float F0 = 230.f - k * 14.f;
					B.Voice(T + k * 0.17f, 0.12f, F0, F0 * 0.9f, 0.07f - k * 0.008f, 750.f, 1250.f, 0.25f);
				}
			}
			for (const float T : { 2.1f, 6.9f, 11.4f, 16.8f, 22.2f })
			{
				const float F = 2700.f + 500.f * FMath::Abs(B.Rand());
				B.Bell(T, F, 0.05f, 22.f, GlassRatios);           // two mugs knocked together
				B.Bell(T + 0.012f, F * 1.13f, 0.04f, 22.f, GlassRatios);
			}
			B.Room(0.35f);
			B.Finish(0.6f);
			return B.ToPCM();
		}
		case EAmbience::TownDock:
		{
			// Water lapping at the piles and slapping under the planks, the boards and the moored boats
			// creaking as they shift, a hull knocking against a post, and gulls further out.
			FBuffer B(22.f, 227, true);
			B.Noise(0.f, 23.f, 0.12f, 150.f, 150.f, 0, 0.3f, 1.f, 0.f, true);
			float T = 0.f;
			while (T < 22.f)
			{
				B.Noise(T, 0.55f, 0.22f + 0.08f * B.Rand(), 520.f, 240.f, 0, 0.4f, 0.08f, 6.f, true);
				B.Noise(T + 0.25f, 0.16f, 0.11f, 1300.f, 700.f, 1, 0.6f, 0.005f, 25.f);
				T += 1.1f + 0.5f * FMath::Abs(B.Rand());
			}
			// A creak: stick-slip, the clicks speeding up and slowing as the wood shifts.
			auto Creak = [&B](float Start, float Length, float Freq, float Amp)
			{
				float C = Start;
				while (C < Start + Length)
				{
					const float P = (C - Start) / Length;
					B.Noise(C, 0.006f, Amp * FMath::Sin(P * PI), Freq, Freq, 1, 0.85f, 0.0005f, 300.f);
					C += 1.f / (30.f + 70.f * FMath::Sin(P * PI));
				}
			};
			Creak(3.2f, 0.7f, 620.f, 0.3f);
			Creak(9.6f, 0.9f, 480.f, 0.26f);
			Creak(14.1f, 0.5f, 760.f, 0.22f);
			Creak(19.3f, 0.8f, 540.f, 0.28f);
			for (const float K : { 6.2f, 6.5f, 16.7f })
			{
				B.Drum(K, 105.f, 0.22f, 16.f, 0.06f, 600.f);   // the boat's hull knocking on a post
			}
			for (const float G : { 7.4f, 8.0f, 17.9f })
			{
				B.Voice(G, 0.32f, 1500.f, 1050.f, 0.06f, 2100.f, 3200.f, 0.1f, 12.f);
			}
			B.Finish(0.55f);
			return B.ToPCM();
		}
		default:
			break;
		}
		FBuffer Silence(0.1f, 1);
		return Silence.ToPCM();
	}

	EAmbience AmbienceForTheme(int32 ThemeIndex)
	{
		static const EAmbience ByTheme[] = { EAmbience::Crypt, EAmbience::Fungal, EAmbience::Warrens, EAmbience::Forge, EAmbience::Frost,
			EAmbience::Flooded, EAmbience::Ossuary, EAmbience::Crystal, EAmbience::Sanctum, EAmbience::Overgrown,
			EAmbience::Engine, EAmbience::Gloam, EAmbience::Court, EAmbience::Heartstone, EAmbience::Unmade };
		return ThemeIndex >= 0 && ThemeIndex < UE_ARRAY_COUNT(ByTheme) ? ByTheme[ThemeIndex] : EAmbience::Cave;
	}

	ESfx FootstepForTheme(int32 ThemeIndex)
	{
		switch (AmbienceForTheme(ThemeIndex))
		{
		case EAmbience::Flooded:   return ESfx::FootstepWet;
		case EAmbience::Heartstone: return ESfx::FootstepWet;      // slick, living rock
		case EAmbience::Engine:    return ESfx::FootstepHollow;    // iron deck plates
		case EAmbience::Gloam:     return ESfx::FootstepGravel;    // ash and grit
		case EAmbience::Fungal:
		case EAmbience::Overgrown: return ESfx::FootstepSoft;
		default:                   return ESfx::Footstep;
		}
	}
}
