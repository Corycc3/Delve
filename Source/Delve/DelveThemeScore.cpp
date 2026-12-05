#include "DelveThemeScore.h"
#include "DelveSynth.h"

namespace DelveThemeScoreData
{
	using namespace DelveSynth;   // inside the namespace, so it doesn't leak into other files of a unity build
	using DelveThemeScore::FStyle;
	using DelveThemeScore::EVoice;

	constexpr int32 Aeolian[7] = { 0, 2, 3, 5, 7, 8, 10 };
	constexpr int32 Dorian[7] = { 0, 2, 3, 5, 7, 9, 10 };
	constexpr int32 Phrygian[7] = { 0, 1, 3, 5, 7, 8, 10 };
	constexpr int32 Lydian[7] = { 0, 2, 4, 6, 7, 9, 11 };
	constexpr int32 Mixolydian[7] = { 0, 2, 4, 5, 7, 9, 10 };
	constexpr int32 Locrian[7] = { 0, 1, 3, 5, 6, 8, 10 };
	constexpr int32 HarmonicMinor[7] = { 0, 2, 3, 5, 7, 8, 11 };
	constexpr int32 PhrygianDominant[7] = { 0, 1, 4, 5, 7, 8, 10 };
	constexpr int32 LydianAugmented[7] = { 0, 2, 4, 6, 8, 9, 11 };

	FStyle Make(const TCHAR* Name, float Tonic, const int32 (&Mode)[7], std::initializer_list<int32> Chords, float Bpm,
		EVoice Lead, EVoice FightLead, EVoice Arp, int32 LeadShift, int32 Rhythm, uint32 Seed)
	{
		FStyle S = {};
		S.Name = Name;
		S.Tonic = Tonic;
		for (int32 i = 0; i < 7; ++i)
		{
			S.Mode[i] = Mode[i];
		}
		int32 i = 0;
		for (int32 C : Chords)
		{
			if (i < 12)
			{
				S.Chords[i++] = C;
			}
		}
		S.Bpm = Bpm;
		S.Lead = Lead;
		S.FightLead = FightLead;
		S.Arp = Arp;
		S.LeadShift = LeadShift;
		S.Rhythm = Rhythm;
		S.Seed = Seed;
		S.Drone = 0.09f;
		S.Gain = 1.f;
		S.RoomMix = 0.22f;
		return S;
	}

	TArray<FStyle> Build()
	{
		TArray<FStyle> All;
		{
			// The crypt: D minor, slow and sparse. Low piano, a soft harp, bells tolling far off.
			FStyle S = Make(TEXT("Crypt"), -19.f, Aeolian, { 0, 5, 0, 4, 3, 0, 6, 0, 5, 3, 4, 0 }, 60.f,
				EVoice::Piano, EVoice::Recorder, EVoice::Harp, 0, 3, 101);
			S.Drone = 0.11f; S.Bells = 0.22f;
			S.Gain = 1.05f;
			All.Add(S);
		}
		{
			// The fungal caves: E phrygian, the flat second giving it an odd, sickly lean. Harp leads.
			FStyle S = Make(TEXT("Fungal"), -17.f, Phrygian, { 0, 1, 0, 6, 0, 1, 3, 0, 5, 1, 6, 0 }, 66.f,
				EVoice::Harp, EVoice::Recorder, EVoice::Lute, 0, 1, 202);
			S.Drone = 0.08f;
			S.Gain = 1.50f;
			All.Add(S);
		}
		{
			// The warrens: G dorian, quick and furtive. The lute scurries, tabor ticks underneath.
			FStyle S = Make(TEXT("Warrens"), -14.f, Dorian, { 0, 3, 0, 6, 0, 3, 4, 0, 2, 3, 6, 0 }, 76.f,
				EVoice::Lute, EVoice::Recorder, EVoice::Piano, 0, 2, 303);
			S.Drone = 0.07f; S.bSkitter = true; S.FightDrums = 2;
			S.Gain = 1.10f;
			All.Add(S);
		}
		{
			// The forge: C minor, heavy. Low piano, the gurdy buzzing hard, anvils in the fight.
			FStyle S = Make(TEXT("Forge"), -21.f, Aeolian, { 0, 0, 5, 5, 6, 6, 0, 0, 3, 5, 6, 0 }, 70.f,
				EVoice::Piano, EVoice::Recorder, EVoice::Lute, -2, 0, 404);
			S.Drone = 0.15f; S.bAnvil = true; S.FightDrums = 1;
			S.Gain = 0.90f;
			All.Add(S);
		}
		{
			// The frost: G# minor, clear and cold. Everything is plucked or struck (piano, harp, bells,
			// frame drums), so nothing hisses or hums underneath: a high-ish piano tune like falling ice,
			// harp rolls, short low piano notes, and chimes. A drier room so the notes stay crisp.
			FStyle S = Make(TEXT("Frost"), -13.f, Aeolian, { 0, 6, 5, 6, 0, 2, 3, 4, 5, 6, 4, 0 }, 62.f,
				EVoice::Piano, EVoice::Harp, EVoice::Harp, 3, 1, 6158);
			S.Drone = 0.f; S.bNoGurdy = true; S.bNoBreath = true; S.bChimes = true; S.FightDrums = 3;
			S.RoomMix = 0.12f;
			S.Gain = 1.2f;
			All.Add(S);
		}
		{
			// The flooded halls: F# dorian, flowing. A soft recorder over rippling harp.
			FStyle S = Make(TEXT("Flooded"), -15.f, Dorian, { 0, 3, 0, 6, 5, 3, 4, 0, 2, 3, 4, 0 }, 68.f,
				EVoice::Recorder, EVoice::Recorder, EVoice::Harp, 0, 1, 606);
			S.Drone = 0.07f; S.bRipples = true;
			S.Gain = 1.12f;
			All.Add(S);
		}
		{
			// The ossuary: A phrygian, brittle. Short piano notes, bones rattling on the tabor.
			FStyle S = Make(TEXT("Ossuary"), -12.f, Phrygian, { 0, 1, 0, 1, 6, 5, 1, 0, 3, 1, 6, 0 }, 72.f,
				EVoice::Piano, EVoice::Lute, EVoice::Lute, 0, 2, 707);
			S.Drone = 0.08f; S.bSkitter = true; S.FightDrums = 2;
			S.Gain = 1.04f;
			All.Add(S);
		}
		{
			// The crystal caverns: E lydian, bright and strange. Harp and bells, a raised fourth.
			FStyle S = Make(TEXT("Crystal"), -17.f, Lydian, { 0, 1, 0, 1, 4, 1, 0, 0, 5, 1, 4, 0 }, 66.f,
				EVoice::Bells, EVoice::Recorder, EVoice::Harp, 0, 0, 808);
			S.Drone = 0.05f; S.bRipples = true; S.Bells = 0.12f;
			S.Gain = 1.05f;
			All.Add(S);
		}
		{
			// The sanctum: D dorian, the church mode. Recorders sing in parallel fourths over bells.
			FStyle S = Make(TEXT("Sanctum"), -19.f, Dorian, { 0, 6, 0, 3, 0, 4, 6, 0, 3, 6, 4, 0 }, 60.f,
				EVoice::Recorder, EVoice::Recorder, EVoice::Harp, 0, 3, 909);
			S.Drone = 0.10f; S.Bells = 0.2f; S.bOrganum = true;
			S.Gain = 0.94f;
			All.Add(S);
		}
		{
			// The overgrown halls: G mixolydian, a folk tune. Recorder over a strummed lute.
			FStyle S = Make(TEXT("Overgrown"), -14.f, Mixolydian, { 0, 6, 0, 3, 0, 6, 3, 0, 4, 3, 6, 0 }, 84.f,
				EVoice::Recorder, EVoice::Recorder, EVoice::Lute, 0, 1, 1010);
			S.Drone = 0.07f;
			S.Gain = 1.04f;
			All.Add(S);
		}
		{
			// The engine halls: B-flat minor, driven. A busy lute over clockwork ticking and a buzzing drone.
			FStyle S = Make(TEXT("Engine"), -11.f, Aeolian, { 0, 6, 5, 6, 0, 3, 4, 0, 5, 6, 4, 0 }, 88.f,
				EVoice::Lute, EVoice::Recorder, EVoice::Piano, -2, 2, 1111);
			S.Drone = 0.12f; S.bTick = true; S.bSkitter = true; S.FightDrums = 1;
			S.Gain = 1.0f;
			All.Add(S);
		}
		{
			// The gloam: B locrian, the slowest and emptiest. Low harp, a dark drone, long silences.
			FStyle S = Make(TEXT("Gloam"), -22.f, Locrian, { 0, 1, 0, 6, 0, 1, 4, 0, 3, 1, 6, 0 }, 52.f,
				EVoice::Harp, EVoice::Piano, EVoice::Harp, 2, 3, 1212);
			S.Drone = 0.12f; S.FightDrums = 3; S.RoomMix = 0.38f;
			S.Gain = 1.25f;
			All.Add(S);
		}
		{
			// The petrified court: F harmonic minor, a stately court dance that halts mid-phrase.
			FStyle S = Make(TEXT("Court"), -16.f, HarmonicMinor, { 0, 3, 4, 0, 5, 3, 4, 0, 5, 1, 4, 0 }, 58.f,
				EVoice::Recorder, EVoice::Recorder, EVoice::Harp, 0, 4, 1313);
			S.Drone = 0.06f; S.Bells = 0.1f;
			S.Gain = 1.05f;
			All.Add(S);
		}
		{
			// The heartstone deep: C-sharp phrygian dominant over a heartbeat. Lute and low piano.
			FStyle S = Make(TEXT("Heartstone"), -20.f, PhrygianDominant, { 0, 1, 0, 6, 0, 1, 6, 0, 5, 1, 6, 0 }, 60.f,
				EVoice::Lute, EVoice::Recorder, EVoice::Piano, 0, 0, 1414);
			S.Drone = 0.10f; S.bPulse = true; S.FightDrums = 1;
			S.Gain = 1.0f;
			All.Add(S);
		}
		{
			// The unmade deep: E lydian augmented (nearly all whole tones). Bells and rippling harp, some of it backwards.
			FStyle S = Make(TEXT("Unmade"), -17.f, LydianAugmented, { 0, 1, 0, 1, 5, 1, 0, 0, 2, 1, 5, 0 }, 64.f,
				EVoice::Bells, EVoice::Harp, EVoice::Harp, 0, 0, 1515);
			S.Drone = 0.04f; S.bHighDrone = true; S.bRipples = true; S.bReverse = true; S.Bells = 0.1f; S.FightDrums = 3;
			S.Gain = 1.1f;
			All.Add(S);
		}
		return All;
	}

	const TArray<FStyle>& Styles()
	{
		static const TArray<FStyle> All = Build();
		return All;
	}

	// The exploring rhythms: { beat, length } within a chord's four beats.
	struct FNoteSlot { float Beat; float Length; };
	const FNoteSlot Rhythm0[] = { { 0.f, 1.f }, { 1.f, 1.f }, { 2.f, 2.f } };
	const FNoteSlot Rhythm1[] = { { 0.f, 1.5f }, { 1.5f, 0.5f }, { 2.f, 2.f } };
	const FNoteSlot Rhythm2[] = { { 0.f, 0.5f }, { 0.5f, 0.5f }, { 1.f, 1.f }, { 2.f, 1.f }, { 3.f, 1.f } };
	const FNoteSlot Rhythm3[] = { { 0.f, 2.f }, { 2.f, 1.f }, { 3.f, 1.f } };
	const FNoteSlot Rhythm4[] = { { 0.f, 0.5f }, { 0.5f, 0.5f }, { 1.f, 1.f }, { 3.f, 1.f } };   // halts on beat three
	// The fight tune over a chord's two bars of three: six eighths and a held note, or a skipping dance.
	const FNoteSlot Fight0[] = { { 0.f, 0.5f }, { 0.5f, 0.5f }, { 1.f, 0.5f }, { 1.5f, 0.5f }, { 2.f, 0.5f }, { 2.5f, 0.5f }, { 3.f, 3.f } };
	const FNoteSlot Fight1[] = { { 0.f, 1.f }, { 1.f, 0.5f }, { 1.5f, 0.5f }, { 2.f, 1.f }, { 3.f, 0.5f }, { 3.5f, 0.5f }, { 4.f, 2.f } };

	struct FRhythm
	{
		const FNoteSlot* Slots;
		int32 Count;
		int32 Num() const { return Count; }
		const FNoteSlot& operator[](int32 i) const { return Slots[i]; }
	};

	FRhythm ExploreRhythm(int32 Index)
	{
		switch (Index)
		{
		case 1: return { Rhythm1, 3 };
		case 2: return { Rhythm2, 5 };
		case 3: return { Rhythm3, 3 };
		case 4: return { Rhythm4, 4 };
		default: return { Rhythm0, 3 };
		}
	}

	FRhythm FightRhythm(int32 Chord)
	{
		return Chord % 2 ? FRhythm{ Fight1, 7 } : FRhythm{ Fight0, 7 };
	}

	struct FRng
	{
		uint32 S;
		explicit FRng(uint32 Seed) : S(Seed * 2654435761u + 0x9E3779B9u) {}
		uint32 Next() { S ^= S << 13; S ^= S >> 17; S ^= S << 5; return S; }
		int32 Pick(int32 N) { return static_cast<int32>(Next() % static_cast<uint32>(N)); }
	};

	/** A short melodic shape, as steps between scale degrees: mostly by step, the odd leap. */
	TArray<int32> MakeMotif(FRng& Rng, int32 Steps)
	{
		static const int32 Moves[] = { 1, -1, 1, -1, 2, -2, 1, -1, 3, -3, 0, 4 };
		TArray<int32> Motif;
		for (int32 i = 0; i < Steps; ++i)
		{
			Motif.Add(Moves[Rng.Pick(12)]);
		}
		return Motif;
	}

	int32 Wrap7(int32 D) { return ((D % 7) + 7) % 7; }

	/** The notes of one phrase over a chord: start on a chord tone near where the last phrase ended,
	 *  follow the motif within range, and land on a chord tone. */
	TArray<int32> Phrase(int32 Root, int32 Previous, const TArray<int32>& Motif, int32 Count, int32 Centre)
	{
		auto IsChordTone = [Root](int32 D) { const int32 R = Wrap7(D - Root); return R == 0 || R == 2 || R == 4; };
		int32 Start = Centre;
		int32 Best = 1000;
		for (int32 D = Centre - 5; D <= Centre + 6; ++D)
		{
			if (IsChordTone(D) && FMath::Abs(D - Previous) < Best)
			{
				Best = FMath::Abs(D - Previous);
				Start = D;
			}
		}
		TArray<int32> Notes = { Start };
		int32 Cur = Start;
		for (int32 i = 1; i < Count; ++i)
		{
			int32 Step = Motif[(i - 1) % Motif.Num()];
			if (Cur + Step > Centre + 7 || Cur + Step < Centre - 5)
			{
				Step = -Step;
			}
			Cur += Step;
			Notes.Add(Cur);
		}
		// Land on the nearest chord tone.
		int32& Last = Notes.Last();
		for (int32 Off : { 0, -1, 1, -2, 2 })
		{
			if (IsChordTone(Last + Off))
			{
				Last += Off;
				break;
			}
		}
		return Notes;
	}

	/** The whole tune for a part: 12 phrases. Phrase shapes follow an A A A' B / A A A' B / C C C' B plan. */
	TArray<TArray<int32>> WholeTune(const FStyle& S, bool bFight)
	{
		FRng Rng(S.Seed + (bFight ? 77u : 0u));
		const int32 Count = bFight ? 7 : ExploreRhythm(S.Rhythm).Num();
		const TArray<int32> A = MakeMotif(Rng, Count);
		const TArray<int32> B = MakeMotif(Rng, Count);
		const TArray<int32> C = MakeMotif(Rng, Count);
		TArray<int32> AInv, CInv;
		for (int32 Step : A) AInv.Add(-Step);
		for (int32 Step : C) CInv.Add(-Step);
		const int32 Centre = 8 + S.LeadShift;
		TArray<TArray<int32>> Tune;
		int32 Previous = Centre;
		for (int32 i = 0; i < 12; ++i)
		{
			const int32 Group = i / 4;
			const int32 Pos = i % 4;
			const TArray<int32>& Shape = Pos == 3 ? B : Group == 2 ? (Pos == 2 ? CInv : C) : (Pos == 2 ? AInv : A);
			TArray<int32> Notes = Phrase(S.Chords[i], Previous, Shape, Count, Centre);
			if (!bFight && Pos == 3)
			{
				// Exploring takes a breath every fourth chord: one long chord tone.
				Notes = { Notes.Last() };
			}
			Previous = Notes.Last();
			Tune.Add(Notes);
		}
		return Tune;
	}

	struct FScore
	{
		const FStyle& S;
		float Beat, Slot, Loop, FightBeat;
		explicit FScore(const FStyle& InS) : S(InS)
		{
			Beat = 60.f / S.Bpm;
			Slot = Beat * 4.f;
			Loop = Slot * 12.f;
			FightBeat = Beat / 1.5f;
		}
		/** A scale degree (0 = the tonic of the chord octave) as semitones from A4. */
		float Pitch(int32 Degree) const
		{
			const int32 Oct = Degree >= 0 ? Degree / 7 : -((6 - Degree) / 7);
			return S.Tonic + 12.f * Oct + S.Mode[Wrap7(Degree)];
		}
		void Triad(int32 Chord, int32 Octave, float Out[3]) const
		{
			const int32 R = S.Chords[Chord] + Octave * 7;
			Out[0] = Pitch(R);
			Out[1] = Pitch(R + 2);
			Out[2] = Pitch(R + 4);
		}
	};

	void Play(FBuffer& B, EVoice Voice, float T, float Semitone, float Amp, float Length)
	{
		const float F = Note(Semitone);
		switch (Voice)
		{
		case EVoice::Piano:    B.Piano(T, F, Amp * 0.32f, Length); break;
		case EVoice::Harp:     B.Harp(T, F, Amp * 0.24f, FMath::Max(Length, 1.5f) + 1.f); break;
		case EVoice::Lute:     B.Lute(T, F, Amp * 0.26f, FMath::Max(Length, 0.4f) + 0.3f); break;
		case EVoice::Recorder: B.Recorder(T, F, Amp * 0.12f, Length * 0.95f); break;
		case EVoice::Bells:    B.Bell(T, F, Amp * 0.2f, 1.1f, { 1.f, 2.f, 3.01f, 4.2f }); break;
		}
	}

	void FrameDrum(FBuffer& B, float T, float Amp) { B.Drum(T, 70.f, Amp, 6.f, Amp * 0.25f, 800.f); }

	void Tabor(FBuffer& B, float T, float Amp)
	{
		B.Tone(T, 0.2f, 190.f, 190.f, Amp * 0.6f, EWave::Sine, 0.001f, 30.f);
		B.Noise(T, 0.25f, Amp * 0.7f, 3000.f, 2600.f, 1, 0.3f, 0.001f, 22.f);
	}

	void Anvil(FBuffer& B, float T, float Amp) { B.Bell(T, 1180.f, Amp, 4.f, { 1.f, 2.76f, 5.4f, 8.93f }); }

	void ReversedBell(FBuffer& B, float End, float Freq, float Amp)
	{
		FBuffer R(2.f, 7u, false);
		R.Bell(0.f, Freq, Amp, 2.2f, { 1.f, 2.f, 3.01f, 4.2f });
		const int32 N = R.Num();
		const int32 Base = static_cast<int32>(End * SampleRate) - N;
		for (int32 k = 0; k < N; ++k)
		{
			B.Add(Base + k, R.Samples[N - 1 - k] * (k < N - 200 ? 1.f : (N - k) / 200.f));
		}
	}

	void PlayTune(FBuffer& B, const FScore& Sc, bool bFight)
	{
		const FStyle& S = Sc.S;
		const TArray<TArray<int32>> Tune = WholeTune(S, bFight);
		const EVoice Voice = bFight ? S.FightLead : S.Lead;
		const float Lift = bFight && Voice == EVoice::Recorder ? 12.f : 0.f;   // the fight's recorder plays an octave up
		for (int32 i = 0; i < 12; ++i)
		{
			const float T0 = i * Sc.Slot;
			const TArray<int32>& Notes = Tune[i];
			if (!bFight && Notes.Num() == 1)
			{
				Play(B, Voice, T0, Sc.Pitch(Notes[0]), 0.9f, 4.f * Sc.Beat);
				if (S.bOrganum) Play(B, Voice, T0, Sc.Pitch(Notes[0]) - 5.f, 0.6f, 4.f * Sc.Beat);
				continue;
			}
			const FRhythm Rhythm = bFight ? FightRhythm(i) : ExploreRhythm(S.Rhythm);
			const float Unit = bFight ? Sc.FightBeat : Sc.Beat;
			for (int32 k = 0; k < Notes.Num() && k < Rhythm.Num(); ++k)
			{
				const float T = T0 + Rhythm[k].Beat * Unit;
				const float Length = Rhythm[k].Length * Unit;
				// Short, brittle notes in the ossuary-style rhythm on the piano.
				const float Held = (!bFight && S.Rhythm == 2 && Voice == EVoice::Piano) ? Length * 0.5f : Length;
				Play(B, Voice, T, Sc.Pitch(Notes[k]) + Lift, k == 0 ? 1.f : 0.85f, Held);
				if (S.bOrganum)
				{
					Play(B, Voice, T, Sc.Pitch(Notes[k]) + Lift - 5.f, 0.6f, Held);   // a fourth below, like chant
				}
			}
		}
	}

	void Drone(FBuffer& B, const FScore& Sc, float Level, const TArray<float>& Buzz)
	{
		if (Level <= 0.f)
		{
			return;
		}
		const float Low = Sc.S.bHighDrone ? Sc.S.Tonic : Sc.S.Tonic - 12.f;
		B.Gurdy(0.f, Note(Low), Level, Sc.Loop, Buzz);
		B.Gurdy(0.f, Note(Low + 7.f), Level * 0.6f, Sc.Loop);
	}

	void Explore(FBuffer& B, const FScore& Sc)
	{
		const FStyle& S = Sc.S;
		PlayTune(B, Sc, false);
		for (int32 i = 0; i < 12; ++i)
		{
			const float T0 = i * Sc.Slot;
			float Tones[3];
			Sc.Triad(i, 0, Tones);
			// Piano bass: the root, then the fifth halfway.
			B.Piano(T0, Note(Tones[0] - 12.f), 0.22f, S.bNoBreath ? Sc.Slot * 0.45f : Sc.Slot * 0.95f);
			B.Piano(T0 + 2.f * Sc.Beat, Note(Tones[2] - 12.f), 0.14f, Sc.Slot * 0.45f);
			if (S.bRipples)
			{
				// Rippling up and back down the chord in sixteenths over the second half.
				const float Run[8] = { Tones[0], Tones[1], Tones[2], Tones[0] + 12.f, Tones[1] + 12.f, Tones[0] + 12.f, Tones[2], Tones[1] };
				for (int32 k = 0; k < 8; ++k)
				{
					Play(B, S.Arp, T0 + 2.f * Sc.Beat + k * Sc.Beat * 0.25f, Run[k], 0.5f, Sc.Beat);
				}
			}
			else
			{
				const float Roll[4] = { Tones[0], Tones[1], Tones[2], Tones[0] + 12.f };
				for (int32 k = 0; k < 4; ++k)
				{
					Play(B, S.Arp, T0 + 2.f * Sc.Beat + k * Sc.Beat * 0.5f, Roll[k], 0.6f, Sc.Beat * 1.5f);
				}
			}
			if (S.bChimes)
			{
				// Two or three soft chimes on the chord tones an octave up, at uneven moments.
				FRng Rng(S.Seed * 31u + static_cast<uint32>(i));
				const int32 Count = 2 + Rng.Pick(2);
				for (int32 k = 0; k < Count; ++k)
				{
					const float When = T0 + (0.5f + Rng.Pick(7) * 0.5f) * Sc.Beat;
					B.Bell(When, Note(Tones[Rng.Pick(3)] + 12.f), 0.06f + 0.02f * Rng.Pick(2), 1.4f, { 1.f, 2.f, 3.01f });
				}
			}
			if (S.Bells > 0.f && (i == 0 || i == 6))
			{
				B.Bell(T0, Note(S.Tonic - 12.f), S.Bells, 0.5f, { 1.f, 2.f, 2.4f, 3.01f, 4.2f });
			}
		}
		for (int32 i = 0; i < 12; ++i)
		{
			const float T0 = i * Sc.Slot;
			if (S.bTick)
			{
				for (int32 k = 0; k < 8; ++k)
				{
					const float F = k % 2 ? 1900.f : 2500.f;   // tick, tock
					B.Tone(T0 + k * Sc.Beat * 0.5f, 0.03f, F, F, k % 4 == 0 ? 0.07f : 0.04f, EWave::Sine, 0.0005f, 120.f);
					B.Noise(T0 + k * Sc.Beat * 0.5f, 0.03f, 0.03f, 4000.f, 3500.f, 1, 0.4f, 0.0005f, 140.f);
				}
			}
			if (S.bPulse)
			{
				for (int32 k = 0; k < 4; ++k)
				{
					B.Drum(T0 + k * Sc.Beat, 50.f, 0.55f, 12.f);
					B.Drum(T0 + k * Sc.Beat + 0.22f, 50.f, 0.38f, 12.f);
				}
			}
			if (S.bReverse && i % 3 == 2)
			{
				float Tones[3];
				Sc.Triad((i + 1) % 12, 1, Tones);
				ReversedBell(B, T0 + Sc.Slot, Note(Tones[i % 3]), 0.16f);
			}
		}
		Drone(B, Sc, S.Drone, TArray<float>());
	}

	void Tension(FBuffer& B, const FScore& Sc)
	{
		const FStyle& S = Sc.S;
		const TArray<TArray<int32>> Tune = WholeTune(S, false);
		for (int32 i = 0; i < 12; ++i)
		{
			const float T0 = i * Sc.Slot;
			float Tones[3];
			Sc.Triad(i, 0, Tones);
			const float Pattern[4] = { Tones[0] - 12.f, Tones[2] - 12.f, Tones[1], Tones[2] - 12.f };
			for (int32 k = 0; k < 8; ++k)
			{
				B.Lute(T0 + k * Sc.Beat * 0.5f, Note(Pattern[k % 4]), k % 2 ? 0.14f : 0.22f, 0.6f);
			}
			FrameDrum(B, T0, 0.5f);
			FrameDrum(B, T0 + 2.5f * Sc.Beat, 0.25f);
			if (S.bSkitter)
			{
				for (int32 k = 0; k < 8; ++k)
				{
					Tabor(B, T0 + (k + 0.5f) * Sc.Beat * 0.5f, k % 2 ? 0.06f : 0.1f);
				}
			}
			if (S.bAnvil)
			{
				Anvil(B, T0, 0.12f);
				Anvil(B, T0 + 2.f * Sc.Beat, 0.08f);
			}
			if (i % 4 == 1)
			{
				// A recorder answers the tune: its phrase from the chord before, a step higher.
				const TArray<int32>& Notes = Tune[i - 1];
				for (int32 k = 0; k < Notes.Num() && k < 4; ++k)
				{
					const bool bLast = k == FMath::Min(Notes.Num(), 4) - 1;
					const float When = T0 + 2.f * Sc.Beat + k * Sc.Beat * 0.5f;
					if (S.bNoBreath)
					{
						Play(B, EVoice::Harp, When, Sc.Pitch(Notes[k] + 7), 0.6f, Sc.Beat);
					}
					else
					{
						B.Recorder(When, Note(Sc.Pitch(Notes[k] + 7)), 0.09f, bLast ? Sc.Beat * 1.6f : Sc.Beat * 0.5f);
					}
				}
			}
		}
	}

	void Fight(FBuffer& B, const FScore& Sc)
	{
		const FStyle& S = Sc.S;
		const float FB = Sc.FightBeat;
		TArray<float> Buzz;
		PlayTune(B, Sc, true);
		for (int32 i = 0; i < 12; ++i)
		{
			float Tones[3];
			Sc.Triad(i, 0, Tones);
			for (int32 BarIndex = 0; BarIndex < 2; ++BarIndex)
			{
				const float B0 = i * Sc.Slot + BarIndex * 3.f * FB;
				switch (S.FightDrums)
				{
				case 1:   // hammering: frame drum on one and three, tabor on two, an anvil on every beat
					FrameDrum(B, B0, 0.85f);
					Tabor(B, B0 + FB, 0.3f);
					FrameDrum(B, B0 + 2.f * FB, 0.6f);
					break;
				case 2:   // skittering: tabor eighths all the way, the frame drum on one
					FrameDrum(B, B0, 0.7f);
					for (int32 k = 1; k < 6; ++k)
					{
						Tabor(B, B0 + k * FB * 0.5f, k % 2 ? 0.14f : 0.24f);
					}
					break;
				case 3:   // soft: frame drums only, no snare (the frost)
					FrameDrum(B, B0, 0.75f);
					FrameDrum(B, B0 + FB, 0.3f);
					FrameDrum(B, B0 + 2.f * FB, 0.35f);
					FrameDrum(B, B0 + 2.5f * FB, 0.2f);
					break;
				default:  // the dance: frame drum on one, tabor on two and three
					FrameDrum(B, B0, 0.7f);
					Tabor(B, B0 + FB, 0.3f);
					Tabor(B, B0 + 2.f * FB, 0.3f);
					Tabor(B, B0 + 2.5f * FB, 0.18f);
					break;
				}
				if (BarIndex == 1 && i % 2 == 1)
				{
					for (int32 k = 0; k < 3; ++k)
					{
						if (S.FightDrums == 3)
						{
							FrameDrum(B, B0 + 2.f * FB + k * FB / 3.f, 0.25f);
						}
						else
						{
							Tabor(B, B0 + 2.f * FB + k * FB / 3.f, 0.22f);
						}
					}
				}
				if (S.bAnvil)
				{
					for (int32 q = 0; q < 3; ++q)
					{
						Anvil(B, B0 + q * FB, q == 0 ? 0.16f : 0.09f);
					}
				}
				const float Pattern[6] = { Tones[0] - 12.f, Tones[2] - 12.f, Tones[0], Tones[2] - 12.f, Tones[1], Tones[2] - 12.f };
				for (int32 k = 0; k < 6; ++k)
				{
					B.Lute(B0 + k * FB * 0.5f, Note(Pattern[k]), k % 2 ? 0.15f : 0.24f, 0.4f);
				}
				for (float N : Tones)
				{
					B.Piano(B0, Note(N), 0.13f, 2.f * FB);
					B.Piano(B0 + 1.5f * FB, Note(N + 12.f), 0.08f, FB);
				}
				B.Piano(B0, Note(Tones[0] - 12.f), 0.22f, 3.f * FB);
				Buzz.Add(B0);
			}
		}
		if (!S.bNoGurdy)
		{
			Drone(B, Sc, FMath::Max(S.Drone, 0.08f) * 1.3f, Buzz);
		}
	}

	void Danger(FBuffer& B, const FScore& Sc)
	{
		// A heartbeat twice a chord (on the beat at both tempos), a low piano tolling the tonic, and two
		// recorders a semitone apart.
		for (int32 k = 0; k < 24; ++k)
		{
			const float T = k * Sc.Slot * 0.5f;
			const float Amp = k % 2 ? 0.6f : 0.8f;
			B.Drum(T, 48.f, Amp, 14.f);
			B.Drum(T + 0.24f, 48.f, Amp * 0.7f, 14.f);
		}
		for (int32 k = 0; k < 6; ++k)
		{
			B.Piano(k * Sc.Slot * 2.f, Note(Sc.S.Tonic - 24.f), 0.25f, 3.f);
		}
		float High = Sc.S.Tonic + 24.f;
		if (High > 12.f)
		{
			High -= 12.f;   // not shrill: keep the pair at or below A5
		}
		if (Sc.S.bNoBreath)
		{
			// No held notes: a quiet harp rocking between the clashing pair, one note a beat.
			for (int32 k = 0; k < 48; ++k)
			{
				Play(B, EVoice::Harp, k * Sc.Beat, High + (k % 2 ? 1.f : 0.f), 0.35f, Sc.Beat);
			}
		}
		else
		{
			B.Recorder(0.f, Note(High), 0.035f, Sc.Loop - 0.1f);
			B.Recorder(0.f, Note(High + 1.f), 0.03f, Sc.Loop - 0.1f);
		}
	}
}

namespace DelveThemeScore
{
	using namespace DelveThemeScoreData;

	const FStyle& Style(int32 Theme)
	{
		const TArray<FStyle>& All = Styles();
		return All[FMath::Clamp(Theme, 0, All.Num() - 1)];
	}

	float LoopSeconds(int32 Theme)
	{
		return 12.f * 4.f * 60.f / Style(Theme).Bpm;
	}

	TArray<int16> RenderPart(int32 Theme, int32 Part)
	{
		const FScore Sc(Style(Theme));
		FBuffer B(Sc.Loop, 1000u + static_cast<uint32>(Theme) * 10u + static_cast<uint32>(Part), true);
		float Level = 0.58f;
		switch (Part)
		{
		case 0: Explore(B, Sc); break;
		case 1: Tension(B, Sc); break;
		case 2: Fight(B, Sc); Level *= 0.75f; break;
		default: Danger(B, Sc); Level *= 0.8f; break;
		}
		B.Room(Sc.S.RoomMix);
		B.Level(Part == 0 ? Level * Sc.S.Gain : Level);
		return B.ToPCM();
	}

	TArray<int32> Tune(int32 Theme, bool bFight, int32 Chord)
	{
		const TArray<TArray<int32>> Whole = WholeTune(Style(Theme), bFight);
		return Whole[FMath::Clamp(Chord, 0, 11)];
	}
}
