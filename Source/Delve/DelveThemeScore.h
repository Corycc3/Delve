#pragma once

#include "CoreMinimal.h"

/**
 * The dungeon music for each floor theme, played on the same medieval band (piano, lute, harp,
 * recorder, hurdy-gurdy, frame drum, tabor, and bells where it fits). Each theme has its own key, mode,
 * chords, tempo, lead instrument and tunes, written out from a small style sheet.
 *
 * Every theme has the same four parts, all one loop long and in step:
 *   0 exploring, 1 tension (monsters near), 2 the fight (half as fast again, in three), 3 danger.
 * A chord lasts four exploring beats, which is two bars of three at the fight tempo, so the parts
 * line up whichever are playing.
 */
namespace DelveThemeScore
{
	constexpr int32 NumThemes = 15;   // in the order of EnemyCatalog's themes
	constexpr int32 NumParts = 4;

	enum class EVoice : uint8 { Piano, Harp, Lute, Recorder, Bells };

	struct FStyle
	{
		const TCHAR* Name;
		float Tonic;              // the key: semitones from A4 of the chords' root octave (A3 is -12)
		int32 Mode[7];            // the scale, semitones above the tonic
		int32 Chords[12];         // each chord's root, as a degree of the scale (0-6)
		float Bpm;                // exploring; the fight runs half as fast again
		EVoice Lead;              // the exploring tune
		EVoice FightLead;         // the fight tune
		EVoice Arp;               // rolls the chords while exploring
		int32 LeadShift;          // scale degrees above the usual tune range (7 is an octave up)
		int32 Rhythm;             // the exploring tune's rhythm (see DelveThemeScore.cpp)
		uint32 Seed;              // the tunes
		float Drone;              // hurdy-gurdy drone level
		bool bHighDrone;          // a thin drone an octave up instead of the low one
		bool bChimes;             // soft chimes glinting on the chord tones while exploring
		bool bNoGurdy;            // no hurdy-gurdy at all, even in the fight
		bool bNoBreath;           // nothing blown or bowed: no recorders or held notes, so nothing hisses
		float RoomMix;            // how much stone-room echo
		float Bells;              // bell tolls while exploring (0 for none)
		bool bOrganum;            // the tunes doubled a fourth below, like plainchant
		bool bRipples;            // rippling harp runs instead of plain rolls
		bool bAnvil;              // anvil strikes in the tension and the fight
		bool bSkitter;            // scurrying tabor ticks in the tension and the fight
		int32 FightDrums;         // 0 a dance (frame drum, tabor), 1 hammering, 2 skittering, 3 soft (frame drums only)
		bool bTick = false;       // clockwork ticking under the exploring music
		bool bPulse = false;      // a heartbeat on every exploring beat
		bool bReverse = false;    // bells swelling in backwards into chords
		float Gain;               // evens out the exploring music's loudness between themes
	};

	const FStyle& Style(int32 Theme);

	/** Seconds in one loop of a theme's music (twelve chords). */
	float LoopSeconds(int32 Theme);

	/** Renders one part of a theme's music as a seamless 22,050 Hz mono 16-bit loop. */
	TArray<int16> RenderPart(int32 Theme, int32 Part);

	/** The tune notes a part plays over chord Chord (scale degrees), for tests. */
	TArray<int32> Tune(int32 Theme, bool bFight, int32 Chord);
}
