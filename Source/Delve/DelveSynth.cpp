#include "DelveSynth.h"

namespace DelveSynth
{
	namespace
	{
		constexpr float TwoPi = 6.28318530718f;

		float Osc(EWave Wave, float Phase)
		{
			const float P = Phase - FMath::FloorToFloat(Phase);
			switch (Wave)
			{
			case EWave::Triangle: return 4.f * FMath::Abs(P - 0.5f) - 1.f;
			case EWave::Saw:      return 2.f * P - 1.f;
			case EWave::Square:   return P < 0.5f ? 1.f : -1.f;
			default:              return FMath::Sin(TwoPi * P);
			}
		}

		/** Chamberlin state-variable filter. */
		struct FSvf
		{
			float Low = 0.f, Band = 0.f;
			float Process(float In, float Cutoff, float Q, int32 Mode)
			{
				const float Damp = FMath::Clamp(2.f * (1.f - Q), 0.05f, 1.9f);
				// The Chamberlin filter goes unstable when F gets near 2 - Damp, so keep well inside that.
				const float F = FMath::Clamp(2.f * FMath::Sin(3.14159265f * FMath::Clamp(Cutoff, 20.f, SampleRate * 0.2f) / SampleRate), 0.f, (2.f - Damp) * 0.85f);
				Low += F * Band;
				const float High = In - Low - Damp * Band;
				Band += F * High;
				return Mode == 0 ? Low : Mode == 1 ? Band : High;
			}
		};

		float Envelope(float T, float Duration, float Attack, float Decay)
		{
			if (T < 0.f || T > Duration)
			{
				return 0.f;
			}
			float Env = Attack > 0.f ? FMath::Min(1.f, T / Attack) : 1.f;
			if (Decay > 0.f)
			{
				Env *= FMath::Exp(-Decay * T);
			}
			// Short fade at the end so nothing clicks.
			const float Tail = Duration - T;
			if (Tail < 0.01f)
			{
				Env *= Tail / 0.01f;
			}
			return Env;
		}
	}

	float Note(float SemitonesFromA4)
	{
		return 440.f * FMath::Pow(2.f, SemitonesFromA4 / 12.f);
	}

	FBuffer::FBuffer(float Seconds, uint32 InSeed, bool bInWrap)
		: bWrap(bInWrap), Seed(InSeed * 2654435761u + 12345u)
	{
		Samples.SetNumZeroed(FMath::Max(1, FMath::RoundToInt(Seconds * SampleRate)));
	}

	float FBuffer::Rand()
	{
		Seed ^= Seed << 13;
		Seed ^= Seed >> 17;
		Seed ^= Seed << 5;
		return (Seed & 0xFFFFFF) / static_cast<float>(0x7FFFFF) - 1.f;
	}

	void FBuffer::Add(int32 Index, float Value)
	{
		if (bWrap)
		{
			Index %= Samples.Num();
			if (Index < 0)
			{
				Index += Samples.Num();
			}
		}
		if (Index >= 0 && Index < Samples.Num())
		{
			Samples[Index] += Value;
		}
	}

	void FBuffer::Tone(float Start, float Duration, float F0, float F1, float Amp, EWave Wave, float Attack, float Decay, float VibratoHz, float VibratoDepth)
	{
		const int32 First = FMath::RoundToInt(Start * SampleRate);
		const int32 Count = FMath::RoundToInt(Duration * SampleRate);
		float Phase = 0.f;
		for (int32 i = 0; i < Count; ++i)
		{
			const float T = i / static_cast<float>(SampleRate);
			const float A = T / FMath::Max(Duration, 0.0001f);
			float Freq = F0 * FMath::Pow(F1 / FMath::Max(F0, 1.f), A);   // exponential sweep sounds natural
			if (VibratoHz > 0.f)
			{
				Freq *= 1.f + VibratoDepth * FMath::Sin(TwoPi * VibratoHz * T);
			}
			Phase += Freq / SampleRate;
			Add(First + i, Osc(Wave, Phase) * Amp * Envelope(T, Duration, Attack, Decay));
		}
	}

	void FBuffer::Noise(float Start, float Duration, float Amp, float F0, float F1, int32 Mode, float Resonance, float Attack, float Decay, bool bBrown)
	{
		const int32 First = FMath::RoundToInt(Start * SampleRate);
		const int32 Count = FMath::RoundToInt(Duration * SampleRate);
		FSvf Filter;
		float Brown = 0.f;
		for (int32 i = 0; i < Count; ++i)
		{
			const float T = i / static_cast<float>(SampleRate);
			const float A = T / FMath::Max(Duration, 0.0001f);
			float In = Rand();
			if (bBrown)
			{
				Brown = Brown * 0.995f + In * 0.06f;   // leaky integrator: a deep rumble without clipping
				In = Brown * 2.5f;
			}
			const float Cutoff = F0 * FMath::Pow(F1 / FMath::Max(F0, 1.f), A);
			float Out = Filter.Process(In, Cutoff, Resonance, Mode);
			if (Mode == 1)
			{
				Out *= 1.5f + Resonance * 2.f;
			}
			Add(First + i, Out * Amp * Envelope(T, Duration, Attack, Decay));
		}
	}

	void FBuffer::Bell(float Start, float Freq, float Amp, float Decay, const TArray<float>& Ratios)
	{
		for (int32 k = 0; k < Ratios.Num(); ++k)
		{
			const float PartialAmp = Amp / (1.f + k * 0.8f);
			const float PartialDecay = Decay * (1.f + k * 0.7f);
			Tone(Start, FMath::Min(6.f / PartialDecay, 4.f), Freq * Ratios[k], Freq * Ratios[k], PartialAmp, EWave::Sine, 0.002f, PartialDecay);
		}
	}

	void FBuffer::Pluck(float Start, float Freq, float Amp, float Duration, float Damping)
	{
		const int32 Period = FMath::Max(2, FMath::RoundToInt(SampleRate / FMath::Max(Freq, 20.f)));
		TArray<float> Line;
		Line.SetNumZeroed(Period);
		for (int32 i = 0; i < Period; ++i)
		{
			Line[i] = Rand();
		}
		const int32 First = FMath::RoundToInt(Start * SampleRate);
		const int32 Count = FMath::RoundToInt(Duration * SampleRate);
		int32 Head = 0;
		for (int32 i = 0; i < Count; ++i)
		{
			const int32 Next = (Head + 1) % Period;
			const float Out = Line[Head];
			Line[Head] = (Line[Head] + Line[Next]) * 0.5f * Damping;
			Head = Next;
			const float Fade = i > Count - 200 ? (Count - i) / 200.f : 1.f;
			Add(First + i, Out * Amp * Fade);
		}
	}

	namespace DelveSynthStrings
	{
		/** Karplus-Strong with a pluck-position filter on the excitation and an optional body resonance. */
		void Pluck(FBuffer& B, float Start, float Freq, float Amp, float Duration, float Damping, float Bright, float Body)
		{
			const int32 Period = FMath::Max(2, FMath::RoundToInt(SampleRate / FMath::Max(Freq, 20.f)));
			TArray<float> Line;
			Line.SetNumZeroed(Period);
			float Prev = 0.f;
			for (int32 i = 0; i < Period; ++i)
			{
				const float R = B.Rand();
				Line[i] = Bright * R + (1.f - Bright) * Prev;
				Prev = R;
			}
			const int32 First = FMath::RoundToInt(Start * SampleRate);
			const int32 Count = FMath::RoundToInt(Duration * SampleRate);
			FSvf Wood;
			int32 Head = 0;
			for (int32 i = 0; i < Count; ++i)
			{
				const int32 Next = (Head + 1) % Period;
				float Out = Line[Head];
				Line[Head] = (Line[Head] + Line[Next]) * 0.5f * Damping;
				Head = Next;
				if (Body > 0.f)
				{
					Out = 0.6f * Out + Body * Wood.Process(Out, 700.f, 0.3f, 1);
				}
				const float Fade = i > Count - 200 ? (Count - i) / 200.f : 1.f;
				const float Attack = FMath::Min(1.f, i / 22.f);
				B.Add(First + i, Out * Amp * Fade * Attack);
			}
		}
	}

	void FBuffer::Lute(float Start, float Freq, float Amp, float Duration)
	{
		DelveSynthStrings::Pluck(*this, Start, Freq, Amp, Duration, 0.993f, 0.35f, 0.35f);
	}

	void FBuffer::Harp(float Start, float Freq, float Amp, float Duration)
	{
		DelveSynthStrings::Pluck(*this, Start, Freq, Amp, Duration, 0.998f, 0.7f, 0.f);
	}

	void FBuffer::Piano(float Start, float Freq, float Amp, float Duration)
	{
		const float Total = Duration < 3.f ? Duration + 1.2f : Duration;
		const float Release = Duration < 3.f ? Duration + 0.1f : Total - 0.3f;
		const int32 First = FMath::RoundToInt(Start * SampleRate);
		const int32 Count = FMath::RoundToInt(Total * SampleRate);
		const int32 Let = FMath::RoundToInt(Release * SampleRate);
		const float Stretch = Freq > 200.f ? 0.0004f : 0.0002f;
		TArray<float> Sum;
		Sum.SetNumZeroed(Count);
		for (int32 k = 1; k <= 10; ++k)
		{
			const float Fk = k * Freq * FMath::Sqrt(1.f + Stretch * k * k);
			if (Fk > SampleRate / 2.2f)
			{
				break;
			}
			const float PartialAmp = 0.5f / FMath::Pow(static_cast<float>(k), 1.1f) * (k < 6 ? 1.f : 0.5f);
			const float Fall = FMath::Exp(-(0.6f + 0.35f * k + Freq / 600.f) / SampleRate);
			for (float Detune : { -0.18f, 0.18f })
			{
				// A recursive sine (cheap: no trig per sample) with the decay folded into each step.
				const double W = 2.0 * 3.14159265358979 * (Fk + Detune * k) / SampleRate;
				const double C2 = 2.0 * FMath::Cos(W);
				const double Phase = (Rand() + 1.0) * 3.14159265358979;
				double S1 = FMath::Sin(Phase - W), S0 = FMath::Sin(Phase - 2.0 * W);
				float Env = PartialAmp;
				for (int32 i = 0; i < Count; ++i)
				{
					const double S = C2 * S1 - S0;
					S0 = S1;
					S1 = S;
					Sum[i] += static_cast<float>(S) * Env;
					Env *= Fall;
				}
			}
		}
		FSvf Hammer;
		for (int32 i = 0; i < Count; ++i)
		{
			const float T = i / static_cast<float>(SampleRate);
			float S = Sum[i] + 0.15f * Hammer.Process(Rand() * FMath::Exp(-T * 300.f), Freq * 5.f, 0.3f, 1);
			S *= FMath::Min(1.f, i / 44.f);
			if (i > Let)
			{
				S *= 1.f - (i - Let) / static_cast<float>(FMath::Max(1, Count - Let));
			}
			Add(First + i, S * Amp);
		}
	}

	void FBuffer::Recorder(float Start, float Freq, float Amp, float Duration)
	{
		const float Total = Duration + 0.08f;
		const int32 First = FMath::RoundToInt(Start * SampleRate);
		const int32 Count = FMath::RoundToInt(Total * SampleRate);
		FSvf Breath;
		float Phase = 0.f;
		for (int32 i = 0; i < Count; ++i)
		{
			const float T = i / static_cast<float>(SampleRate);
			const float Vib = 1.f + 0.006f * FMath::Sin(TwoPi * 5.2f * T) * FMath::Clamp((T - 0.25f) / 0.3f, 0.f, 1.f);
			Phase += Freq * Vib / SampleRate;
			const float P = TwoPi * (Phase - FMath::FloorToFloat(Phase));
			const float Sp = FMath::Sin(P), Cp = FMath::Cos(P);
			float S = Sp + 0.12f * (2.f * Sp * Cp) + 0.05f * (3.f * Sp - 4.f * Sp * Sp * Sp);   // sin P, sin 2P, sin 3P
			const float Air = Rand();
			S += 0.4f * Breath.Process(Air, Freq * 1.5f, 0.4f, 1);
			S += 0.3f * Air * FMath::Exp(-T * 60.f);   // the chiff as the breath starts
			float Env = FMath::Min(1.f, T / 0.04f);
			if (T > Duration - 0.03f)
			{
				Env *= FMath::Max(0.f, 1.f - (T - (Duration - 0.03f)) / 0.11f);
			}
			Add(First + i, S * Env * Amp);
		}
	}

	void FBuffer::Gurdy(float Start, float Freq, float Amp, float Duration, const TArray<float>& Buzz)
	{
		const int32 First = FMath::RoundToInt(Start * SampleRate);
		const int32 Count = FMath::RoundToInt(Duration * SampleRate);
		const int32 Harmonics = FMath::Min(13, FMath::FloorToInt(SampleRate / 2.2f / Freq));
		const int32 RaspLength = FMath::RoundToInt(0.12f * SampleRate);
		TArray<float> Rasp;
		Rasp.SetNumZeroed(Count);
		for (float B0 : Buzz)
		{
			const int32 At = FMath::RoundToInt(B0 * SampleRate);
			for (int32 j = 0; j < RaspLength && At + j < Count; ++j)
			{
				Rasp[At + j] = FMath::Exp(-j / static_cast<float>(SampleRate) * 25.f);
			}
		}
		FSvf Bow, Dog;
		float Phase = 0.f;
		for (int32 i = 0; i < Count; ++i)
		{
			const float T = i / static_cast<float>(SampleRate);
			Phase += Freq * (1.f + 0.003f * FMath::Sin(TwoPi * 0.7f * T)) / SampleRate;
			const float P = TwoPi * (Phase - FMath::FloorToFloat(Phase));
			// Harmonics by the sine recurrence sin(kP) = 2cos(P)sin((k-1)P) - sin((k-2)P): two trig calls a
			// sample instead of one per harmonic.
			const float C2 = 2.f * FMath::Cos(P);
			float Prev = 0.f, Cur = FMath::Sin(P), S = 0.f;
			for (int32 k = 1; k <= Harmonics; ++k)
			{
				S += Cur / k * (k % 2 ? 1.f : 0.7f);
				const float Next = C2 * Cur - Prev;
				Prev = Cur;
				Cur = Next;
			}
			S = 0.4f * S + 0.8f * Bow.Process(S, 700.f, 0.35f, 1);
			if (Rasp[i] > 0.f)
			{
				S += 0.6f * Dog.Process((P < 3.14159265f ? 1.f : -1.f) * Rasp[i], 1100.f, 0.3f, 1);
			}
			float Env = FMath::Min(1.f, T / 0.3f);
			if (T > Duration - 0.3f)
			{
				Env *= FMath::Max(0.f, (Duration - T) / 0.3f);
			}
			Add(First + i, S * Env * Amp);
		}
	}

	void FBuffer::Room(float Mix)
	{
		const int32 N = Samples.Num();
		const TArray<float> Dry = Samples;
		auto At = [&](int32 i) -> float
		{
			if (i >= 0) return Dry[i];
			return bWrap ? Dry[((i % N) + N) % N] : 0.f;
		};
		const float Taps[6][2] = { { 0.031f, 0.5f }, { 0.047f, 0.45f }, { 0.071f, 0.4f }, { 0.113f, 0.32f }, { 0.163f, 0.25f }, { 0.241f, 0.18f } };
		const int32 Comb = FMath::RoundToInt(0.089f * SampleRate);
		TArray<float> Tail;
		Tail.SetNumZeroed(N);
		for (int32 i = 0; i < N; ++i)
		{
			float Early = 0.f;
			for (const auto& Tap : Taps)
			{
				Early += Tap[1] * At(i - FMath::RoundToInt(Tap[0] * SampleRate));
			}
			float Late = 0.f, G = 0.3f;
			for (int32 r = 1; r <= 12; ++r)
			{
				G *= 0.72f;
				Late += G * At(i - r * Comb);
			}
			Samples[i] += Mix * Early;
			Tail[i] = Late;
		}
		// Darken the tail (one-pole lowpass, run twice on loops so it joins at the seam).
		const float A = 1.f - FMath::Exp(-TwoPi * 2500.f / SampleRate);
		float Lp = 0.f;
		for (int32 Pass = 0; Pass < (bWrap ? 2 : 1); ++Pass)
		{
			for (int32 i = 0; i < N; ++i)
			{
				Lp += A * (Tail[i] - Lp);
				if (Pass == (bWrap ? 1 : 0))
				{
					Samples[i] += Mix * Lp;
				}
			}
		}
	}

	void FBuffer::Level(float Gain)
	{
		for (float& S : Samples)
		{
			S *= Gain;
			S = S / (1.f + 0.25f * FMath::Abs(S));
		}
	}

	void FBuffer::Strings(float Start, float Freq, float Amp, float Duration, float Attack, float Bright)
	{
		const float Release = FMath::Min(0.25f, Duration * 0.5f + 0.05f);
		const float Total = Duration + Release;
		const int32 First = FMath::RoundToInt(Start * SampleRate);
		const int32 Count = FMath::RoundToInt(Total * SampleRate);
		constexpr int32 Voices = 5;
		const float Detune[Voices] = { -0.0045f, -0.002f, 0.f, 0.0022f, 0.0048f };
		float Phase[Voices];
		for (int32 v = 0; v < Voices; ++v)
		{
			Phase[v] = (Rand() + 1.f) * 0.5f;
		}
		FSvf Body, Air;
		const float Cutoff = FMath::Min(Freq * (2.f + 3.f * Bright), 1200.f + 2000.f * Bright);
		const float VibRate = 5.2f + 0.6f * Rand();
		for (int32 i = 0; i < Count; ++i)
		{
			const float T = i / static_cast<float>(SampleRate);
			const float Vib = 1.f + 0.0045f * FMath::Sin(TwoPi * VibRate * T) * FMath::Clamp((T - 0.2f) / 0.4f, 0.f, 1.f);
			float S = 0.f;
			for (int32 v = 0; v < Voices; ++v)
			{
				Phase[v] += Freq * (1.f + Detune[v]) * Vib / SampleRate;
				S += Osc(EWave::Saw, Phase[v]);
			}
			S /= Voices;
			// Two gentle lowpasses: warm, never buzzy.
			S = Body.Process(S, Cutoff, 0.15f, 0);
			S = Air.Process(S, Cutoff * 1.2f, 0.1f, 0);
			float Env = Attack > 0.f ? FMath::Min(1.f, T / Attack) : 1.f;
			Env = Env * Env * (3.f - 2.f * Env);   // a smooth bow
			if (T > Duration)
			{
				Env *= FMath::Max(0.f, 1.f - (T - Duration) / Release);
			}
			Add(First + i, S * Env * Amp * 1.6f);
		}
	}

	void FBuffer::Brass(float Start, float Freq, float Amp, float Duration, float Bright)
	{
		const float Release = 0.18f;
		const float Total = Duration + Release;
		const int32 First = FMath::RoundToInt(Start * SampleRate);
		const int32 Count = FMath::RoundToInt(Total * SampleRate);
		constexpr int32 Voices = 3;
		const float Detune[Voices] = { -0.003f, 0.f, 0.0032f };
		float Phase[Voices];
		for (int32 v = 0; v < Voices; ++v)
		{
			Phase[v] = (Rand() + 1.f) * 0.5f;
		}
		FSvf Bell, Smooth;
		const float Open = 2.f + 3.f * Bright;   // how far the tone opens, in harmonics
		for (int32 i = 0; i < Count; ++i)
		{
			const float T = i / static_cast<float>(SampleRate);
			const float Vib = 1.f + 0.003f * FMath::Sin(TwoPi * 5.f * T) * FMath::Clamp((T - 0.3f) / 0.4f, 0.f, 1.f);
			float S = 0.f;
			for (int32 v = 0; v < Voices; ++v)
			{
				Phase[v] += Freq * (1.f + Detune[v]) * Vib / SampleRate;
				S += Osc(EWave::Saw, Phase[v]);
			}
			S /= Voices;
			// The tone blooms as the note speaks (a quick brightening), then eases back a little.
			const float Bloom = FMath::Min(1.f, T / 0.07f);
			const float Settle = 1.f - 0.25f * FMath::Clamp((T - 0.1f) / 0.4f, 0.f, 1.f);
			const float Cutoff = FMath::Min(Freq * (1.f + Open * Bloom * Settle), 3600.f);
			S = Bell.Process(S, Cutoff, 0.3f, 0);
			S = Smooth.Process(S, 3800.f, 0.1f, 0);
			float Env = FMath::Min(1.f, T / 0.04f);
			if (T > Duration)
			{
				Env *= FMath::Max(0.f, 1.f - (T - Duration) / Release);
			}
			Add(First + i, S * Env * Amp * 1.8f);
		}
	}

	void FBuffer::Timpani(float Start, float Freq, float Amp)
	{
		// The kettle's main mode with a slight downward settle, a couple of quieter overtones, and the
		// soft felt thump of the mallet.
		Tone(Start, 2.5f, Freq * 1.04f, Freq, Amp, EWave::Sine, 0.002f, 2.2f);
		Tone(Start, 1.5f, Freq * 1.5f, Freq * 1.5f, Amp * 0.35f, EWave::Sine, 0.002f, 3.5f);
		Tone(Start, 1.0f, Freq * 1.98f, Freq * 1.98f, Amp * 0.18f, EWave::Sine, 0.002f, 5.f);
		Noise(Start, 0.08f, Amp * 0.3f, 400.f, 200.f, 0, 0.2f, 0.001f, 40.f);
	}

	void FBuffer::Voice(float Start, float Duration, float F0, float F1, float Amp, float Formant1, float Formant2, float Rough, float VibratoHz)
	{
		const int32 First = FMath::RoundToInt(Start * SampleRate);
		const int32 Count = FMath::RoundToInt(Duration * SampleRate);
		FSvf A, B, Smooth;
		const float Ceiling = FMath::Max(Formant2 * 1.4f, 1200.f);
		float Phase = 0.f;
		for (int32 i = 0; i < Count; ++i)
		{
			const float T = i / static_cast<float>(SampleRate);
			const float Alpha = T / FMath::Max(Duration, 0.0001f);
			float Freq = F0 * FMath::Pow(F1 / FMath::Max(F0, 1.f), Alpha);
			if (VibratoHz > 0.f)
			{
				Freq *= 1.f + 0.03f * FMath::Sin(TwoPi * VibratoHz * T);
			}
			Phase += Freq / SampleRate;
			float Src = Osc(EWave::Saw, Phase) + Rough * Rand();
			const float Shaped = A.Process(Src, Formant1, 0.85f, 1) * 1.6f + B.Process(Src, Formant2, 0.85f, 1) * 1.1f;
			const float Out = Smooth.Process(Shaped, Ceiling, 0.5f, 0);
			// Swell in and die away like a breath.
			const float Env = FMath::Sin(3.14159265f * FMath::Clamp(Alpha * 1.15f, 0.f, 1.f));
			Add(First + i, Out * Amp * Env);
		}
	}

	void FBuffer::Pad(float Start, float Duration, float Freq, float Amp, float Attack, float Release)
	{
		const int32 First = FMath::RoundToInt(Start * SampleRate);
		const int32 Count = FMath::RoundToInt((Duration + Release) * SampleRate);
		const float Detune[3] = { 0.996f, 1.f, 1.0045f };
		float Phase[3] = { 0.f, 0.33f, 0.66f };
		for (int32 i = 0; i < Count; ++i)
		{
			const float T = i / static_cast<float>(SampleRate);
			float Env = FMath::Min(1.f, T / FMath::Max(Attack, 0.001f));
			if (T > Duration)
			{
				Env *= FMath::Max(0.f, 1.f - (T - Duration) / FMath::Max(Release, 0.001f));
			}
			float S = 0.f;
			for (int32 k = 0; k < 3; ++k)
			{
				Phase[k] += Freq * Detune[k] / SampleRate;
				S += Osc(EWave::Sine, Phase[k]) + 0.25f * Osc(EWave::Triangle, Phase[k] * 2.f);
			}
			Add(First + i, S * Amp * Env / 3.f);
		}
	}

	void FBuffer::Drum(float Start, float Freq, float Amp, float Decay, float NoiseAmp, float NoiseHz)
	{
		Tone(Start, 6.f / Decay, Freq * 2.2f, Freq, Amp, EWave::Sine, 0.001f, Decay);
		if (NoiseAmp > 0.f)
		{
			Noise(Start, 4.f / (Decay * 1.5f), NoiseAmp, NoiseHz, NoiseHz * 0.6f, 1, 0.3f, 0.001f, Decay * 1.5f);
		}
	}

	void FBuffer::Echo(float DelaySeconds, float Feedback, float Mix)
	{
		// y[i] = x[i - D] + Feedback * y[i - D]; loops run twice so the tail wraps round seamlessly.
		const int32 N = Samples.Num();
		const int32 Delay = FMath::Clamp(FMath::RoundToInt(DelaySeconds * SampleRate), 1, N - 1);
		TArray<float> Wet;
		Wet.SetNumZeroed(N);
		for (int32 Pass = 0; Pass < (bWrap ? 2 : 1); ++Pass)
		{
			for (int32 i = 0; i < N; ++i)
			{
				int32 j = i - Delay;
				if (j < 0)
				{
					if (!bWrap)
					{
						continue;
					}
					j += N;
				}
				Wet[i] = Samples[j] + Feedback * Wet[j];
			}
		}
		for (int32 i = 0; i < N; ++i)
		{
			Samples[i] += Wet[i] * Mix;
		}
	}

	void FBuffer::Finish(float Peak)
	{
		float Max = 0.0001f;
		for (float S : Samples)
		{
			Max = FMath::Max(Max, FMath::Abs(S));
		}
		const float Gain = Peak / Max;
		const int32 FadeOut = bWrap ? 0 : FMath::Min(Samples.Num(), SampleRate / 100);
		for (int32 i = 0; i < Samples.Num(); ++i)
		{
			float S = Samples[i] * Gain;
			const int32 FromEnd = Samples.Num() - 1 - i;
			if (FromEnd < FadeOut)
			{
				S *= FromEnd / static_cast<float>(FadeOut);
			}
			// Gentle soft clip keeps stacked layers from crackling.
			Samples[i] = S / (1.f + 0.25f * FMath::Abs(S));
		}
	}

	TArray<int16> FBuffer::ToPCM() const
	{
		TArray<int16> Out;
		Out.SetNumUninitialized(Samples.Num());
		for (int32 i = 0; i < Samples.Num(); ++i)
		{
			Out[i] = static_cast<int16>(FMath::Clamp(Samples[i], -1.f, 1.f) * 32000.f);
		}
		return Out;
	}
}
