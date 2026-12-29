/*
SOUND_PREFERENCES.C

symbols in this file:
001BF310 0010:
	_read_sound_preferences (0000)
001BF320 0010:
	_write_sound_preferences (0000)
00317A84 001c:
	_data_00317a84 (0000)
	_sound_channel_type_flags (0014)
*/

/* ---------- headers */

#include "sound_preferences.h"

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

/* ---------- prototypes */

/* ---------- globals */

static struct sound_preferences default_sound_preferences =
{
	0,
#if defined(HALO_CUSTOM_EDITION) && defined(HALO_XBOX_CONSOLE)
	/* (port: the original Xbox plays them on its own hardware voices, of
	which the Xbox's types take most) */
	{ 10, 51, 10, 10, 2, 4, 4, 1 },
	{ 9, 46, 9, 9, 2, 4, 4, 1 },
#elif defined(HALO_CUSTOM_EDITION) && defined(HALO_HALO2)
	/* (port: the PCM types have as many voices as the Xbox's: Custom Edition
	maps' weapons and effects can be Ogg Vorbis, and ran out of them; and
	Halo 2's mono 44.1 kHz Xbox ADPCM and its stereo placed in the world, on
	a Halo 2 level only) */
	{ 10, 51, 10, 10, 10, 51, 10, 10, 10, 51, 10, 20 },
	{ 9, 46, 9, 9, 9, 46, 9, 9, 9, 46, 9, 18 },
#elif defined(HALO_CUSTOM_EDITION)
	/* (port: the PCM types have as many voices as the Xbox's: Custom Edition
	maps' weapons and effects can be Ogg Vorbis, and ran out of them) */
	{ 10, 51, 10, 10, 10, 51, 10, 10 },
	{ 9, 46, 9, 9, 9, 46, 9, 9 },
#else
	{ 10, 51, 10, 10 },
	{ 9, 46, 9, 9 },
#endif
	0,
};

#ifdef HALO_CUSTOM_EDITION
/* the channels' types (sound_dsound_xbox.c: 3D, stereo, 44 kHz, compressed):
the Xbox's, of Xbox ADPCM (mono, mono 3D, stereo, stereo 44 kHz), then the
port's, the same of 16-bit PCM, which Halo PC's Ogg Vorbis sounds play as
(port/common/content/game/ce_resources.c decodes them) */
#ifdef HALO_HALO2
/* (and the Halo 2 mode's: Xbox ADPCM mono at 44.1 kHz, 2D and 3D, which a
Halo 2 map's sounds are, played as the map has them, and stereo 3D, 22.05
and 44.1 kHz, for its stereo sounds placed in the world; sound_manager.c
lets them be used only while a Halo 2 level is loaded) */
short sound_channel_type_flags[12] = { 8, 9, 10, 14, 0, 1, 2, 6, 12, 13, 11, 15 };
#else
short sound_channel_type_flags[8] = { 8, 9, 10, 14, 0, 1, 2, 6 };
#endif
#else
short sound_channel_type_flags[4] = { 8, 9, 10, 14 };
#endif

/* ---------- public code */

void read_sound_preferences(struct sound_preferences **preferences)
{
	*preferences = &default_sound_preferences;
}

void write_sound_preferences(void)
{
}

/* ---------- private code */
