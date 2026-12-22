/*
SOUND_PREFERENCES.H

header included in hcex build.
*/

#ifndef __SOUND_PREFERENCES_H
#define __SOUND_PREFERENCES_H
#pragma once

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

struct sound_preferences
{
	short platform;
#ifdef HALO_CUSTOM_EDITION
	/* (per channel type, sound_channel_type_flags: the Xbox's four of Xbox
	ADPCM, then the port's four of 16-bit PCM, for Halo PC's Ogg Vorbis sounds,
	decoded) */
#ifdef HALO_HALO2
	/* (and the Halo 2 mode's two of mono 44.1 kHz Xbox ADPCM and two of
	stereo 3D) */
	short actual_channel_counts[12];
	short virtual_channel_counts[12];
#else
	short actual_channel_counts[8];
	short virtual_channel_counts[8];
#endif
#else
	short actual_channel_counts[4];
	short virtual_channel_counts[4];
#endif
	short unused;
};

/* ---------- prototypes/SOUND_PREFERENCES.C */

void read_sound_preferences(
	struct sound_preferences **preferences);
void write_sound_preferences(
	void);

/* ---------- globals */

#if defined(HALO_CUSTOM_EDITION) && defined(HALO_HALO2)
extern short sound_channel_type_flags[12];
#elif defined(HALO_CUSTOM_EDITION)
extern short sound_channel_type_flags[8];
#else
extern short sound_channel_type_flags[4];
#endif

/* ---------- public code */

#endif // __SOUND_PREFERENCES_H
