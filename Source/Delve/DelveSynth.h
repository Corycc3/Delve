#pragma once

#include "CoreMinimal.h"

/**
 * A tiny offline synthesiser. Every sound and piece of music in Delve is generated from code by this
 * at runtime (no audio files): oscillators, filtered noise, plucked strings, bells and voices,
 * mixed into a mono buffer and converted to 16-bit PCM.
 */
namespace DelveSynth
{
	constexpr int32 SampleRate = 22050;

	enum class EWave : uint8 { Sine, Triangle, Saw, Square };

	struct FBuffer
	{
		TArray<float> Samples;
		bool bWrap = false;      // music loops: writes past the end wrap to the start
		uint32 Seed = 1;

		FBuffer(float Seconds, uint32 InSeed, bool bInWrap = false);

		int32 Num() const { return Samples.Num(); }
		float Seconds() const { return Samples.Num() / static_cast<float>(SampleRate); }
		float Rand();            // -1..1, deterministic per buffer
		void Add(int32 Index, float Value);

		/** A tone sweeping from F0 to F1 Hz, with an attack, an exponential decay (per second) and vibrato. */
		void Tone(float Start, float Duration, float F0, float F1, float Amp, EWave Wave = EWave::Sine, float Attack = 0.005f,
			float Decay = 0.f, float VibratoHz = 0.f, float VibratoDepth = 0.f);

		/** Noise through a filter whose centre sweeps F0 -> F1. Mode: 0 lowpass, 1 bandpass, 2 highpass. */
		void Noise(float Start, float Duration, float Amp, float F0, float F1, int32 Mode = 0, float Resonance = 0.5f,
			float Attack = 0.003f, float Decay = 8.f, bool bBrown = false);

		/** An inharmonic bell or metal strike: a few partials with their own decays. */
		void Bell(float Start, float Freq, float Amp, float Decay, const TArray<float>& Ratios);

		/** A plucked string (Karplus-Strong). */
		void Pluck(float Start, float Freq, float Amp, float Duration, float Damping = 0.996f);

		/** Plucked strings with a softer pluck and a wooden body: the lute (and a brighter, ringing harp). */
		void Lute(float Start, float Freq, float Amp, float Duration);
		void Harp(float Start, float Freq, float Amp, float Duration);

		/** A piano note: slightly stretched partials on two strings a hair apart, a hammer knock, and a
		 *  natural decay; held for Duration then let go over a second. */
		void Piano(float Start, float Freq, float Amp, float Duration);

		/** A recorder: a breathy, nearly pure tone with a chiff on the attack and vibrato that creeps in. */
		void Recorder(float Start, float Freq, float Amp, float Duration);

		/** A hurdy-gurdy drone: a bowed, buzzy string turned by a wheel. Buzz lists the times (from Start)
		 *  the "dog" rasps, on the beat. */
		void Gurdy(float Start, float Freq, float Amp, float Duration, const TArray<float>& Buzz = TArray<float>());

		/** A string section: several bowed voices slightly out of tune with each other, darkened, with
		 *  vibrato creeping in. Attack sets the bow: short for spiccato, long for a swell. Bright 0-1:
		 *  lower is darker, like playing with mutes or on the lower strings. */
		void Strings(float Start, float Freq, float Amp, float Duration, float Attack = 0.06f, float Bright = 1.f);

		/** A brass section (horns, or trumpets and trombones when Bright is high): a few voices whose
		 *  tone opens up as the note speaks, then settles. */
		void Brass(float Start, float Freq, float Amp, float Duration, float Bright = 0.5f);

		/** A timpani stroke: a tuned kettle drum, deep and ringing. */
		void Timpani(float Start, float Freq, float Amp);

		/** A buzzy vocal sound shaped by two formants (grunts, groans, screeches). */
		void Voice(float Start, float Duration, float F0, float F1, float Amp, float Formant1, float Formant2, float Rough = 0.f, float VibratoHz = 0.f);

		/** A soft sustained chord voice: detuned sines with a slow swell. */
		void Pad(float Start, float Duration, float Freq, float Amp, float Attack = 0.3f, float Release = 0.6f);

		/** A drum: pitched thump plus a noise snap. */
		void Drum(float Start, float Freq, float Amp, float Decay, float NoiseAmp = 0.f, float NoiseHz = 3000.f);

		/** A feedback echo (cheap reverb-ish tail). */
		void Echo(float DelaySeconds, float Feedback, float Mix);

		/** A small stone room: early reflections and a darkened tail (wraps on loops). */
		void Room(float Mix);

		/** A fixed gain with the same soft clip as Finish, for layers whose balance against each other matters. */
		void Level(float Gain);

		/** Scales so the loudest sample reaches Peak, and fades the very end to avoid clicks (unless wrapping). */
		void Finish(float Peak = 0.85f);

		TArray<int16> ToPCM() const;
	};

	/** Frequency of a note: semitones above or below A4 (440 Hz). */
	float Note(float SemitonesFromA4);
}
