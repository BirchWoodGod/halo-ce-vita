/* Not yet confirmed against the original game. The rules listed here were
taken from Halo 2 decompilations; their citations are gone and each rule
is kept as it is until it is derived again from what can be observed -
the real game (MCC, or the H2EK's tag test run as a program) against
this port on the retail maps.
  1) a sound's gain: its playback gain base plus, picked by its scale
        (0..1) between lower and upper, its class's gain bounds added to its
        own gain modifier bounds, all in dB. Observe: one sound played at
        scale 0, 0.5 and 1 (a Warthog's engine at idle and full throttle)
        captured from MCC and here, levels compared.
  2) a sound scenery placement's override distance bounds taken before
        the sound's own. Observe: a placed sound scenery with an override
        heard from known distances in MCC.
  3) a script's sound length from its tag (the duration in ticks).
        Observe: the missions' scripted dialogue timing - lines and their
        sleeps play without gaps or overlaps on every mission here; compare
        that against MCC's cutscene timing. */

/*
H2_SOUND.C

Halo 2 (MCC)'s sound effects given to a Halo 2 level's stand-in sounds
(h2_sound.h).

The table (h2_sound_table.inc) says, for a stand-in sound of the level's
tags (its name), the Halo 2 sound tags that play as it: their permutations
(at most H2_SOUND_RANGE_PERMUTATIONS, evenly taken from all of them) become
the stand-in's one pitch range. A permutation's samples are the chunks the
gestalt lists for it, in sounds_neutral.dat or, for dialogue (the players'
grunts and deaths), in the language dats, which hold those with the same bytes:
the dat is the first of them in which the chunk's packets are what its codec's
are, from the first to the last. A permutation's place in the tag is the first
chunk's offset in that dat (its dat and made format in the samples' pad), its
size the chunks' bytes, its buffer size the Xbox ADPCM bytes it is made into:
mono 22.05 kHz, or, for a row asked to keep stereo ("S:" before a name) whose
every Halo 2 sound is, stereo - at 44.1 kHz where the Halo 2 sound is Xbox ADPCM
at that rate already (it is copied as it lies) and 22.05 kHz otherwise. The
sound cache turns it to Xbox ADPCM as it loads it (custom_edition_sounds.c,
h2_sound_codec.c).

Any sound tag of the level named sound\\h2\\<a Halo 2 sound's name> is given that
Halo 2 sound without a row (a branch with a tag for each Halo 2 weapon names the
sounds it gives them so).

The pool: the level's vessel sounds (H2_SOUND_VESSEL_NAME, made for it by
h2_level.c, sounds no tag refers to) carry the
Halo 2 sounds the level has no stand-in for (H2_SOUND_VESSEL rows, and the
sound scenery and machines of the level's scenario): h2_sound_vessel gives
the tag of one by its Halo 2 name, for the code that plays it. The sound
scenery of the scenario (Halo 2's sound_scenery placements, each a looping
sound or a sound whose "details" are played at random times) is played here,
at its place, as positioned impulse sounds that start again as the last one
ends (a looping sound has no object in this port to be attached to), and the
machines' loops (the fan's blades, the wheels) at the machines' places, and
on a multiplayer level a named machine's attached looping sounds on the
machine itself while it exists (Terminal's trains' passing sound). Each is
played at its looping sound's track gain, and at the placement's override
distance bounds where the scenario sets them (Halo 2's sound scenery: a
vessel sound tag for each sound and distances). The level's ambience bed is
the clusters' background sounds (below), as on a campaign level.

Everything this file keeps comes in one block of the Custom Edition memory,
freed as the level goes: the sources (a permutation's stream, sorted by the
offset of its first chunk, which is how the sound cache finds it), their
chunks, and the pitch ranges and permutations of the tags that were changed.
The tags are changed in memory (the pitch range block's address and count, the
definition's few fields) after the engine's tag check, so the cache file has
none of it.

The looping sounds: the scripts' (sound_looping_start and its kin, h2_scripts.c:
the mission music, a cutscene's foley, a horn on its vehicle) and, on a
campaign level, the background sounds its structure BSPs' clusters name, are
given the level's looping sound tags (H2_SOUND_LOOP_NAME, made empty by
h2_level.c): Halo 2's tracks (in, loop, out, alternate loop and out, gains,
fades), each sound a track plays carried by a music sound tag of its own
(H2_SOUND_MUSIC_NAME), kept stereo and as long as it is - the sound cache plays
a permutation longer than it gives one as a chain of links made as they load
(custom_edition_sounds.c), so a two-minute track takes ~1 MB of the cache at a
time, never all of it. This engine's looping sounds play them
(game_sound.c, sound_manager.c): gapless loops, the out on a stop, the
alternate. A cutscene's score (the scripts' sounds of Halo 2's music classes)
is a music sound too. HALO_H2_MUSIC_DUMP=1 logs the looping sounds,
HALO_H2_LOOP_TEST="<seconds>:<name>" starts one, HALO_H2_MUSIC_SOLO=1 silences
all but the music, HALO_H2_SOUND_BURST starts a sound many times (tests).

HALO_H2_SOUND=0 leaves the stand-ins; HALO_H2_SOUND_DUMP=1 logs every sound
tag of the level (name, class, permutations, rate) and each row's outcome;
HALO_H2_SOUND_DUMP=3 also each sound as it starts and each loop twice a
second (its pitch range, the rate it plays at, gain, distances, placed or
not, and how far from the camera). HALO_SOUND_SOURCE_LOG=1 logs, on a Halo 2
or Halo 3 level, whether each sound that plays is the title's own or a Halo 1
stand-in's (h2_sound_source_log).
*/

/* ---------- headers */

#include "cseries.h"
#ifdef HALO_LINUX
#include "render_epoch.h"
#endif
#include "errors.h"
#include "cseries_windows.h"
#include "tag_files/tag_groups.h"
#include "tag_files/tag_files.h"
#include "cache/cache_files.h"
#include "sound/sound_definitions.h"
#include "sound/sound_environment_definitions.h"
#include "sound/sound_classes.h"
#include "sound/game_sound.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "hs/hs_scenario_definitions.h"
#include "structures/structure_bsp_definitions.h"
#include "game/players.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "objects/object_types.h"
#include "devices/devices.h"
#include "sound/sound_manager.h"
#include "camera/observer.h"
#include "camera/director.h"
#include "h2_sound.h"
#include "h3_sound.h"
#include "h2_gestalt.h"
#include "h2_cache.h"
#include "h2_map_source.h"
#include "h2_level.h"
#include "h2_build_heap.h"
#include "custom_edition_cache.h"
#include "cache/physical_memory_map.h"
#include "cache_file_formats.h"
#include "h2_sound_codec.h"
#include "xbox_adpcm_encoder.h"
#include "cache/sound_cache.h"
#include "memory/crc.h"
#include "game/game.h"

boolean sound_cache_sound_in_use(struct sound_permutation *sound);
struct h2_cache *h2_scripts_cache(void);
static void voice_slots_resolve(void);

#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void h2_sound_classes_halo2(boolean halo2);

/* (the Vita's and its null build's) the sound loader's budget for the maps'
inflated pieces, KB (HALO_H2_SOUND_SEGMENT_KB; 0: none, as the desktop) */
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
#define H2_SOUND_SEGMENT_KB_DEFAULT 2048
#else
#define H2_SOUND_SEGMENT_KB_DEFAULT 0
#endif

#undef malloc
#undef free
#undef calloc
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */

/* ---------- constants */

enum
{
	MAXIMUM_ROWS = 640,
	MAXIMUM_NAMES = 8,
	NAME_BYTES = 192,
	SOURCE_MAXIMUM = 6144,
	/* the most Xbox ADPCM a permutation is given (the sound cache's 4 MB:
	OGG_SOUND_MAXIMUM_ADPCM_BYTES), and a long WMA one's links' (as Custom
	Edition's chains': the one playing and the three loaded ahead take 1 MB) */
	H2_SOUND_PERMUTATION_BYTES = 1024 * 1024,
	H2_SOUND_LINK_BYTES = 256 * 1024,
	CHUNK_POOL_MAXIMUM = 32768,
	DAT_NAME_BYTES = 512,
	/* the dats a stream may be in: sounds_neutral.dat (the effects), then the
	languages' */
	DAT_COUNT = 6,
	/* (an Xbox permutation whose chunks are in more than one of its maps - a
	long sound whose later chunks are in shared.map or single_player_shared.map
	-: a stream of this dat, its chunks' offsets their file in the top two
	bits as the gestalt has them, dat_read reading each from its own) */
	DAT_XBOX_FILES = DAT_COUNT,
	XBOX_FILE_SHIFT = 30,
	XBOX_FILE_OFFSET_MASK = (1UL << XBOX_FILE_SHIFT) - 1,
	PLAUSIBLE_BYTES = 8192,
	/* (the codec check's reads at the load: a chunk read in one piece up to
	this - the card's reads, each a seek and a read, were 7 KB apiece and
	Zanzibar's rows 7312 of them, 17 s on the Vita - and each chunk's
	verdict kept, a chunk checked once: piece H) */
	PLAUSIBLE_WINDOW_BYTES = 256 * 1024,
	PLAUSIBLE_MEMO_SLOTS = 4096,
	MAXIMUM_VESSELS = 96 + (24 + 30) * 32 + H2_SOUND_MUSIC_TAGS,
	/* the looping sounds (the scripts' music, foley and horns, the clusters'
	background sounds): their tracks (this engine's most) and the Halo 2
	sounds the tracks play (each a music sound tag) */
	MAXIMUM_LOOPS = H2_SOUND_LOOP_TAGS,
	LOOP_TRACKS = MAXIMUM_TRACKS_PER_LOOPING_SOUND,
	MAXIMUM_MUSIC_SOUNDS = H2_SOUND_MUSIC_TAGS,
	/* the most Xbox ADPCM a permutation is made (the sound cache makes a
	longer one a chain of links: custom_edition_sounds.c) - a music sound's
	or the main menu's; any other's is left out past 1 MB */
	LONG_PERMUTATION_BYTES = 64 * 1024 * 1024,
	SHORT_PERMUTATION_BYTES = 1024 * 1024,
	/* the pool sounds the scripts' sounds may take first (32 a sound): the
	rest stay the scenery's and machines' */
	MAXIMUM_SCRIPT_GROUPS = 24,
	/* the pool sounds the AI's voices take: VOICE_SLOTS reusable permutations
	in two groups (h2_sound_voice_play) */
	VOICE_SLOTS = 2 * H2_SOUND_RANGE_PERMUTATIONS,
	VOICE_SLOT_CHUNKS = 16,
	MAXIMUM_POOL = 160,
	MAXIMUM_EMITTERS = 64,
	SOUND_CLASS_COUNT = 64,
	SOUND_CLASS_BYTES = 120,
	XBOX_SOUND_CLASS_BYTES = 0x5C,
	/* Halo 2's unit_footsteps class */
	H2_SOUND_CLASS_FOOTSTEPS = 18,
	/* the ambience bed's names and the machines' loops, in the table by their names */
	SCENERY_PERIOD_DEFAULT_MINIMUM = 10,
	SCENERY_PERIOD_DEFAULT_MAXIMUM = 30
};

static char const *const dat_names[DAT_COUNT] =
{
	"sounds_neutral.dat", "sounds_en.dat", "sounds_sp.dat", "sounds_de.dat", "sounds_fr.dat", "sounds_it.dat"
};

/* a machine of the scenario (its palette tag's name has this) and the loop it
plays; the object animation code triggers the rest (h2_sound_machine_event) */
static struct
{
	char const *machine;
	char const *loop;
} const machine_loops[] =
{
	{ "blades", "ambience\\device_machines\\zanzibar_big_fan\\fan_blades\\blades\\loop" },
	{ "flywheel", "ambience\\device_machines\\zanzibar_pegs\\zanzibar_pegs\\loop" },
	{ "big_wheel", "ambience\\device_machines\\zanzibar_pegs2\\zanzibar_pegs2\\loop" },
	{ NULL, NULL }
};

/* a machine's events and the one-shot each plays (h2_sound_machine_event) */
static struct
{
	char const *machine;
	int event;
	char const *sound;
} const machine_events[] =
{
	{ "house_gate_control", H2_SOUND_MACHINE_PRESSED, "ambience\\device_machines\\zanzibar_gate_button\\button_push" },
	{ "house_gate", H2_SOUND_MACHINE_CLOSE, "ambience\\device_machines\\zanzibar_house_gate\\house_gate_open" },
	{ "house_gate", H2_SOUND_MACHINE_OPEN, "ambience\\device_machines\\zanzibar_house_gate\\house_gate_open" },
	{ "house_gate", H2_SOUND_MACHINE_OPENED, "ambience\\device_machines\\zanzibar_house_gate\\house_gate_opened" },
	{ "gate_button", H2_SOUND_MACHINE_PRESSED, "ambience\\device_machines\\zanzibar_gate_button\\button_push" },
	{ NULL, 0, NULL }
};

/* ---------- the table */

enum
{
	ROW_PLAIN,
	/* a stand-in sound the game does not use, given to the vessels */
	ROW_POOL,
	/* a Halo 2 sound given to the next free pool sound */
	ROW_VESSEL,
	/* (h2_scripts.c) up to 32 of the level's scripts' sounds given one pool
	sound, the first permutation of each one of its permutations (played by
	forcing it: dialogue lines, one a sound) */
	ROW_SCRIPT_GROUP,
	/* a sound a looping sound's track plays (its in, loop, out...) given the
	next music sound tag, kept stereo, its permutations as long as they are */
	ROW_MUSIC,
	/* a stand-in sound Halo 2 has no sound for (Halo 1's health heartbeat):
	kept, but silent on a Halo 2 level */
	ROW_SILENT
};

struct row
{
	int kind;
	char const *ce;
	char const *h2;
	float trim_db;
	/* (ROW_SCRIPT_GROUP) which 32 of the scripts' sounds */
	long group;
	/* (an emitter's vessel) its key - the sound's name with its override
	distances, which the vessel's tag is given (0: the sound's own) */
	char const *key;
	float distance_minimum;
	float distance_maximum;
};

/* (h2_scripts.c) the level's scripts' sounds, as the maps name them
without "sound\\" */
long h2_scripts_sound_names(char const **names, long maximum);
static char const *script_sound_names[(24 + 30) * 32];
static long script_sound_count;

/* ---- the AI's voices (h2_dialogue.c): a character's combat dialogue is
the lines of its own dialogue tag - some 300 a voice, 900 permutations -,
too many for the pool (SOURCE_MAXIMUM) and for the Vita; they are played
through VOICE_SLOTS reusable permutations instead (two script groups, seeded
at the load with any dialogue sounds of the maps), each bound to a line's
permutation as it is asked for (h2_sound_voice_play): the line's chunks
read from the gestalt of the level's cache the scripts keep open, a source
of the slot's own, the slot's permutation rewritten (its old samples let
go of the sound cache first) and forced as the one its group plays. A slot
in use (playing or loading) is never taken; the oldest free one is. The
structures follow the sources' (below). */

#define H2_SOUND_ROW(ce, h2, trim) { ROW_PLAIN, ce, h2, trim, 0 },
#define H2_SOUND_POOL(ce) { ROW_POOL, ce, NULL, 0.f },
#define H2_SOUND_VESSEL(h2, trim) { ROW_VESSEL, NULL, h2, trim },
#define H2_SOUND_SILENT(ce) { ROW_SILENT, ce, NULL, 0.f },
static struct row const static_rows[] =
{
#include "h2_sound_table.inc"
	{ ROW_PLAIN, NULL, NULL, 0.f }
};
#undef H2_SOUND_ROW
#undef H2_SOUND_VESSEL
#undef H2_SOUND_SILENT

/* ---------- structures */

struct source
{
	uint32_t dat_offset;
	uint32_t raw_bytes;
	uint32_t frames;
	uint32_t adpcm_bytes;
	uint32_t rate;
	uint32_t out_rate;
	uint16_t first_chunk;
	uint16_t chunk_count;
	uint8_t kind;
	uint8_t channels;
	uint8_t out_channels;
	uint8_t dat;
	struct sound_permutation *permutation;
	/* (a link of a long WMA permutation's chain - the main menu music: its
	first frame in the stream, its index and the chain's links; 0, 0 and 1
	for any other) */
	uint32_t first_frame;
	uint16_t link;
	uint16_t links;
};

struct pending_permutation
{
	uint32_t source;
	char name[32];
	/* (a chain's link after its first: the permutation it follows is the
	pending one before it) and its place in the range */
	uint16_t link;
	uint16_t place;
	/* (the Xbox's) the permutation's own gain, dB */
	float gain_db;
	/* (a sound kept in its pitch ranges: pending_sound) its range */
	uint16_t range;
};

struct pending_sound
{
	long row;
	long tag_index;
	struct h2_snd snd;
	struct h2_snd_playback playback;
	boolean have_playback;
	/* (block 2's: what the sound's scale adds) */
	struct h2_snd_scale scale;
	boolean have_scale;
	/* (its promotion: h2_gestalt_promotion; the map it is in, 0 or 1) */
	struct h2_snd_promotion promotion;
	boolean have_promotion;
	long promotion_cache;
	int out_channels;
	long out_rate;
	long permutation_first;
	long permutation_count;
	/* (a script group's) the widest of its lines' distances: theirs, not its
	first line's alone (a foley line's 5 units made a group's mission lines
	inaudible past them) */
	float group_minimum, group_maximum;
	/* (a sound whose pitch ranges play at their own pitches: an
	engine's, a crash's) its ranges, each with its permutations - those of
	range 0 first, then 1's... 0: one range of them all */
	long range_count;
	struct h2_snd_range ranges[H2_SOUND_PITCH_RANGES];
	/* (its first name's, a sound of one pitch range) the pitch it was
	recorded at, cents */
	short natural_pitch_cents;
};

struct h2_caches
{
	struct h2_cache *cache[2];
	struct h2_gestalt *gestalt[2];
};

struct candidate
{
	long which;
	struct h2_snd snd;
	struct h2_snd_permutation permutation;
	/* (its name's index in the row, and its pitch range's in the sound) */
	short name;
	short range;
};

/* a Halo 2 sound carried by a pool sound */
struct vessel
{
	char name[160];
	long tag_index;
	/* (a script sound of a group) its permutation; NONE: any */
	long permutation;
};

/* (the AI's voices, above) a slot and the slots */
struct voice_slot
{
	struct sound_permutation *permutation;    /* NULL: not made */
	long tag_index;
	short index;                              /* in its group's range */
	long sound_tag;                           /* the line bound (NONE) */
	short sound_permutation;
	long bound_time;
};

static struct
{
	char names[VOICE_SLOTS][96];
	long count;
	struct voice_slot slots[VOICE_SLOTS];
	struct source sources[VOICE_SLOTS];
	struct h2_sound_codec_chunk chunks[VOICE_SLOTS * VOICE_SLOT_CHUNKS];
	struct h2_gestalt *gestalt;
	struct h2_cache *gestalt_cache;
	long plays, binds, refused;
} h2_voice;

/* a looping sound of the level (Halo 2's 'lsnd') as this engine's: its
tracks' sounds (indices in the music names), as the maps have them */
enum
{
	_loop_in,
	_loop_loop,
	_loop_out,
	_loop_alternate_loop,
	_loop_alternate_out,
	_loop_alternate_in,
	NUMBER_OF_LOOP_SOUNDS
};

struct loop_plan
{
	char name[160];
	/* (a cluster's background sound) its palette entry's name, and the
	scale the entry plays it at (its interior scale where its flags say so:
	"zanzibar ambience inside" at 0.4; else 1) */
	char palette_name[32];
	boolean palette;
	real scale;
	unsigned long flags;
	long track_count;
	struct
	{
		unsigned long flags;
		float gain_db;
		float fade_in;
		float fade_out;
		short sounds[NUMBER_OF_LOOP_SOUNDS];
	} tracks[LOOP_TRACKS];
};

/* a looping sound given this engine's looping sound tag */
struct loop
{
	char name[160];
	long tag_index;
};

/* a background sound palette entry's name and its looping sound tag; a
sound environment palette entry's name and its sound environment tag */
struct palette_loop
{
	char name[32];
	long tag_index;
};

/* a sound of the level's scenery or machines, played at a place */
struct emitter
{
	long vessel;
	real_point3d position;
	/* a loop starts again as it ends; else a sound that starts at random
	times between period_minimum and period_maximum seconds apart */
	boolean loop;
	boolean unspatialized;
	real period_minimum;
	real period_maximum;
	double next_time;
	/* (a named machine's loop, emitter_plan's) its object name's index + 1,
	the object it plays on now and its sound (NONE: none) */
	short follow_name;
	long object_index;
	long sound_index;
	/* its looping sound's track gain, as a scale of the amplitude */
	real gain;
};

/* ---------- globals */
static long radio_permutation_count;   /* (h2_sound_permutation_radio) */

static double permutation_seconds(struct sound_definition const *d, long k);
void platform_log(const char *format, ...);
unsigned long long vita_host_time_us(void);
void *halo_custom_edition_memory_alloc(unsigned long bytes);
void halo_custom_edition_memory_free(void *address);
int config_boolean(char const *name);
/* (custom_edition_sounds.c) */
void custom_edition_sounds_h2_loaded(void);
void custom_edition_sounds_stop(void);

static struct
{
	boolean loaded;
	char map_name[32];
	unsigned long map_bytes;
	unsigned long map_crc;
	unsigned long dat_bytes;
	unsigned long dat_sizes[DAT_COUNT];
	FILE *dats[DAT_COUNT];
	pthread_mutex_t dat_lock;
	/* (the dats' reads at the load, logged: the card's reads are what a
	load waits on, piece H) */
	unsigned long dat_reads, dat_read_bytes, plausible_checks;
	unsigned long long dat_read_us;
	byte *arena;
	unsigned long arena_bytes;
	struct source *sources;
	long source_count;
	struct h2_sound_codec_chunk *chunks;
	byte *work;
	unsigned long work_bytes;
	struct vessel vessels[MAXIMUM_VESSELS];
	long vessel_count;
	struct emitter emitters[MAXIMUM_EMITTERS];
	long emitter_count;
	struct loop loops[MAXIMUM_LOOPS];
	long loop_count;
	struct palette_loop palette_loops[MAXIMUM_LOOPS];
	long palette_loop_count;
	struct palette_loop palette_environments[MAXIMUM_LOOPS];
	long palette_environment_count;
	double time;
	char ambience_name[40];
	unsigned long random;
	/* a pool sound's sound tags handed out so far */
	long pool_used;
	/* the main menu's music, its looping sound's name ("" for none) */
	char menu_music[160];
} h2_sound_globals = { FALSE, "", 0, 0, 0, { 0 }, { NULL }, PTHREAD_MUTEX_INITIALIZER };

/* ---------- private code */

static long setting(char const *name, long fallback)
{
	char const *text = getenv(name);

	return text ? atol(text) : fallback;
}

static float db_to_gain(float db)
{
	return (float)pow(10.0, (double)db / 20.0);
}

static float cents_to_ratio(short cents)
{
	return (float)pow(2.0, (double)cents / 1200.0);
}

/* a Halo 2 sound's name without the table's prefixes */
static char const *bare(char const *name)
{
	while ((name[0] == 'S' || name[0] == '1' || name[0] == '?') && name[1] == ':')
		name += 2;
	return name;
}

static double random_unit(void)
{
	h2_sound_globals.random = h2_sound_globals.random * 1664525UL + 1013904223UL;
	return (double)((h2_sound_globals.random >> 8) & 0xFFFFFF) / 16777216.0;
}

/* `size` bytes of dat `dat` at `offset` (the dats are read by the decoding
thread and by the plan: one lock) */
static int dat_read(unsigned long dat, unsigned long offset, unsigned long size, void *buffer)
{
	unsigned long long vita_host_time_us(void);
	int ok = 0;

	/* (an Xbox stream over its maps: the file its chunk's offset says; a
	read stays in one chunk, so in one file) */
	if (dat == DAT_XBOX_FILES)
	{
		if ((offset & XBOX_FILE_OFFSET_MASK) + size > XBOX_FILE_OFFSET_MASK + 1UL)
			return 0;
		return dat_read(offset >> XBOX_FILE_SHIFT, offset & XBOX_FILE_OFFSET_MASK, size, buffer);
	}
	if (dat >= DAT_COUNT)
		return 0;
	pthread_mutex_lock(&h2_sound_globals.dat_lock);
	if (h2_sound_globals.dats[dat] && offset <= h2_sound_globals.dat_sizes[dat] && size <= h2_sound_globals.dat_sizes[dat] - offset)
	{
		unsigned long long started = vita_host_time_us();

		ok = fseek(h2_sound_globals.dats[dat], (long)offset, SEEK_SET) == 0 && fread(buffer, 1, size, h2_sound_globals.dats[dat]) == size;
		h2_sound_globals.dat_reads++;
		h2_sound_globals.dat_read_bytes += size;
		h2_sound_globals.dat_read_us += vita_host_time_us() - started;
	}
	pthread_mutex_unlock(&h2_sound_globals.dat_lock);
	return ok;
}

/* whether a whole chunk is what its codec's is in dat `dat`: a run of Opus
packets of a 16-bit length and a CELT TOC byte, the last one's length negated
and ending exactly at the chunk's end; or whole Xbox ADPCM blocks with an
index of 88 at most and a zero pad byte. The dialogue of the language dats is
at offsets where sounds_neutral.dat holds other sounds' chunks, which a look
at a chunk's first packet would take for it. */
struct plausible_memo
{
	uint32_t offset;
	uint32_t bytes;
	uint8_t dat;
	uint8_t opus;
	uint8_t channels;
	uint8_t verdict;   /* (0 an empty slot, 1 not plausible, 2 plausible) */
};

/* (the load's codec checks: their window and verdicts, the loading thread's
alone - source_add's; let go when the rows are found) */
static struct
{
	unsigned char *window;
	struct plausible_memo *memo;
} plausible;

static void plausible_end(void)
{
	free(plausible.window);
	free(plausible.memo);
	plausible.window = NULL;
	plausible.memo = NULL;
}

static boolean chunk_plausible_read(unsigned long dat, boolean opus, int channels, unsigned long offset, unsigned long bytes);

static boolean chunk_plausible(unsigned long dat, boolean opus, int channels, unsigned long offset, unsigned long bytes)
{
	struct plausible_memo *slot = NULL;
	boolean verdict;

	if (!plausible.memo)
		plausible.memo = (struct plausible_memo *)calloc(PLAUSIBLE_MEMO_SLOTS, sizeof(*plausible.memo));
	if (plausible.memo && offset <= 0xFFFFFFFFUL && bytes <= 0xFFFFFFFFUL)
	{
		unsigned long hash = (unsigned long)((offset * 2654435761UL) ^ (bytes * 40503UL) ^ (dat << 3) ^ (opus ? 1 : 0) ^ ((unsigned long)channels << 5));
		long probe;

		for (probe = 0; probe < 64; probe++)
		{
			struct plausible_memo *m = &plausible.memo[(hash + (unsigned long)probe) % PLAUSIBLE_MEMO_SLOTS];

			if (!m->verdict)
			{
				slot = m;
				break;
			}
			if (m->offset == (uint32_t)offset && m->bytes == (uint32_t)bytes && m->dat == (uint8_t)dat &&
				m->opus == (uint8_t)(opus ? 1 : 0) && m->channels == (uint8_t)channels)
			{
				return m->verdict == 2;
			}
		}
	}
	verdict = chunk_plausible_read(dat, opus, channels, offset, bytes);
	if (slot)
	{
		slot->offset = (uint32_t)offset;
		slot->bytes = (uint32_t)bytes;
		slot->dat = (uint8_t)dat;
		slot->opus = (uint8_t)(opus ? 1 : 0);
		slot->channels = (uint8_t)channels;
		slot->verdict = verdict ? 2 : 1;
	}
	return verdict;
}

static boolean chunk_plausible_read(unsigned long dat, boolean opus, int channels, unsigned long offset, unsigned long bytes)
{
	unsigned char small[PLAUSIBLE_BYTES];
	unsigned char *buffer = small;
	unsigned long buffer_bytes = sizeof(small);
	unsigned long p = 0;
	unsigned long window = 0, window_bytes = 0;
	unsigned long block_bytes = (unsigned long)XBOX_ADPCM_BLOCK_BYTES * (unsigned long)channels;

	if (!bytes)
		return FALSE;
	if (!opus && bytes % block_bytes)
		return FALSE;
	h2_sound_globals.plausible_checks++;
	/* (the chunk read in one piece when it fits the window; no memory for
	the window: the small buffer's pieces, as before) */
	if (!plausible.window)
		plausible.window = (unsigned char *)malloc(PLAUSIBLE_WINDOW_BYTES);
	if (plausible.window)
	{
		buffer = plausible.window;
		buffer_bytes = PLAUSIBLE_WINDOW_BYTES;
	}
	while (p < bytes)
	{
		unsigned long need = opus ? 2 + 4096 : block_bytes;
		unsigned char const *at;

		if (need > bytes - p)
			need = bytes - p;
		if (!window_bytes || p < window || p + need > window + window_bytes)
		{
			window = p;
			window_bytes = bytes - p < buffer_bytes ? bytes - p : buffer_bytes;
			if (!dat_read(dat, offset + p, window_bytes, buffer))
				return FALSE;
		}
		at = buffer + (p - window);
		if (opus)
		{
			unsigned long length;
			int last;

			if (need < 3)
				return FALSE;
			length = (unsigned long)at[0] | (unsigned long)at[1] << 8;
			last = length >= 0x8000;
			if (last)
				length = 65536 - length;
			if (!length || length > 4096 || p + 2 + length > bytes || (at[2] & 0xF8) != 0xE8)
				return FALSE;
			p += 2 + length;
			if (last)
				return p == bytes;
		}
		else
		{
			int c;

			for (c = 0; c < channels; c++)
			{
				if (at[4 * c + 2] > 88 || at[4 * c + 3] != 0)
					return FALSE;
			}
			p += block_bytes;
		}
	}
	return !opus;
}

/* the sound tags of the maps by name: each map's own (a map lists the
shared map's tags too, with their data in the shared map: the gestalt that
goes with a tag is its own map's), the level's first */
struct sound_name
{
	char const *name;
	long which;
	struct h2_cache_tag tag;
};

static int sound_name_compare(void const *a, void const *b)
{
	struct sound_name const *x = (struct sound_name const *)a;
	struct sound_name const *y = (struct sound_name const *)b;
	int order = strcmp(x->name, y->name);

	return order ? order : (x->which < y->which ? -1 : x->which > y->which ? 1 : 0);
}

static struct sound_name *sound_names_make(struct h2_caches const *caches, long *count_out)
{
	long capacity = 0, count = 0, c;
	struct sound_name *names;

	for (c = 0; c < 2; c++)
		capacity += caches->cache[c] ? h2_cache_tag_count(caches->cache[c]) : 0;
	names = (struct sound_name *)calloc((size_t)capacity + 1, sizeof(*names));
	if (!names)
		return NULL;
	for (c = 0; c < 2; c++)
	{
		long n, i;

		if (!caches->cache[c])
			continue;
		n = h2_cache_tag_count(caches->cache[c]);
		for (i = 0; i < n; i++)
		{
			struct h2_cache_tag t;

			if (h2_cache_tag_get(caches->cache[c], i, &t) && t.group_tag == 'snd!' && t.address && t.size &&
				h2_cache_address_source(caches->cache[c], t.address) == 0)
			{
				names[count].name = h2_cache_tag_name(caches->cache[c], i);
				names[count].which = c;
				names[count].tag = t;
				count++;
			}
		}
	}
	qsort(names, (size_t)count, sizeof(*names), sound_name_compare);
	*count_out = count;
	return names;
}

static boolean h2_sound_find(
	struct sound_name const *names,
	long count,
	char const *name,
	long *which,
	struct h2_cache_tag *tag)
{
	long low = 0, high = count;

	while (low < high)
	{
		long middle = low + (high - low) / 2;

		if (strcmp(names[middle].name, name) < 0)
			low = middle + 1;
		else
			high = middle;
	}
	if (low < count && !strcmp(names[low].name, name))
	{
		*which = names[low].which;
		*tag = names[low].tag;
		return TRUE;
	}
	return FALSE;
}

/* whether a sound keeps its pitch ranges (HALO_H2_SOUND_PITCH_RANGES=0:
never, one range of them all, as before): its candidates are all one
name's, its ranges no more than H2_SOUND_PITCH_RANGES and told apart by
their pitch bounds (a vehicle's engine, a crash: each range recorded at its
own pitch and played for the pitches its bounds hold, as on the Xbox; a
sound whose ranges all have the same bounds - shell casings, rocks - picks
among them by its rate limit, which this does not have: one range of them
all). Its ranges to `ranges`; their count, 0 when it does not */
/* the stand-ins' Halo 2 random gain, quarter dB (a tag index's low 16
bits; set as the level's sounds are made) */
static signed char gain_variance_quarter_db[0x10000];

/* a sound's random gain, dB: as the Xbox's Halo 2 has it, each time a sound
plays its playback record's variance times a random 0..1 is added to its
gain (0: none; HALO_H2_SOUND_RANDOM_GAIN=0 never) */
real h2_sound_random_gain_variance(
	long definition_index)
{
	if (!h2_sound_globals.loaded || definition_index == NONE)
		return 0.f;
	return 0.25f * (real)gain_variance_quarter_db[definition_index & 0xffff];
}

static long snd_ranges_told_apart(
	struct h2_gestalt const *gestalt,
	struct h2_snd const *snd,
	struct h2_snd_range *ranges)
{
	boolean told_apart = FALSE;
	long i;

	if (!gestalt || snd->range_count < 2 || snd->range_count > H2_SOUND_PITCH_RANGES || !setting("HALO_H2_SOUND_PITCH_RANGES", 1))
		return 0;
	for (i = 0; i < snd->range_count; i++)
	{
		if (!h2_gestalt_range(gestalt, snd->first_range + i, &ranges[i]) || !ranges[i].have_pitch ||
			ranges[i].pitch_lower_cents > ranges[i].pitch_upper_cents)
		{
			return 0;
		}
		if (ranges[i].pitch_lower_cents != ranges[0].pitch_lower_cents || ranges[i].pitch_upper_cents != ranges[0].pitch_upper_cents ||
			ranges[i].natural_pitch_cents != ranges[0].natural_pitch_cents)
		{
			told_apart = TRUE;
		}
	}
	return told_apart ? snd->range_count : 0;
}

static long pitch_ranges_kept(
	struct h2_gestalt const *gestalt,
	struct candidate const *candidates,
	long count,
	struct h2_snd_range *ranges)
{
	long i;

	if (count < 2)
		return 0;
	for (i = 0; i < count; i++)
	{
		if (candidates[i].name != candidates[0].name)
			return 0;
	}
	return snd_ranges_told_apart(gestalt, &candidates[0].snd, ranges);
}

/* the same for a promoted sound: its candidates all one name's, its
ranges no more than H2_SOUND_PITCH_RANGES, whatever their pitch bounds */
static long promotion_ranges_kept(
	struct h2_gestalt const *gestalt,
	struct candidate const *candidates,
	long count,
	struct h2_snd_range *ranges)
{
	struct h2_snd const *snd = &candidates[0].snd;
	long i;

	if (!gestalt || snd->range_count < 2 || snd->range_count > H2_SOUND_PITCH_RANGES || !setting("HALO_H2_SOUND_PITCH_RANGES", 1))
		return 0;
	for (i = 0; i < count; i++)
	{
		if (candidates[i].name != candidates[0].name)
			return 0;
	}
	for (i = 0; i < snd->range_count; i++)
	{
		if (!h2_gestalt_range(gestalt, snd->first_range + i, &ranges[i]) || ranges[i].permutation_count < 1)
			return 0;
		if (!ranges[i].have_pitch)
		{
			ranges[i].natural_pitch_cents = 0;
			ranges[i].bend_lower_cents = ranges[i].pitch_lower_cents = -32768;
			ranges[i].bend_upper_cents = ranges[i].pitch_upper_cents = 32767;
		}
	}
	return snd->range_count;
}

/* Halo 2's promotions, as the stand-ins have them: how often a sound may
start. Each start adds every stage's increment it reaches to that stage's
counter (they lose one a millisecond); a stage with a count whose counter
has reached its threshold is passed (its counter back to 0) for the next.
The stage reached is the start's: it plays from that stage's pitch range
(a casing, a few, many), and holds for the stage's duration, in which a
start that reaches no later stage is not played. A sound of an earlier
stage that started as a later one did gives way to it, and among a sound's
like voices at its class's limit one of an earlier stage gives way first
(sound_manager.c). Sounds of one Halo 2 promotion share it, as in Halo 2.
HALO_H2_SOUND_PROMOTION=0: none, as before. */
enum
{
	MAXIMUM_PROMOTIONS = 64
};

struct promotion_state
{
	long cache;
	short index;
	struct h2_snd_promotion definition;
	long counters[H2_SOUND_PROMOTION_STAGES];
	long active_stage;
	long previous_check_time;
	long end_time;
};

static struct promotion_state promotions[MAXIMUM_PROMOTIONS];
static long promotion_count;
/* (a stand-in's promotion, by its tag index's low 16 bits: its index in
promotions plus 1, 0 none; and whether its stages' ranges are its own) */
static unsigned char promotion_of_tag[0x10000];
static unsigned char promotion_ranges_of_tag[0x10000 / 8];

static void promotion_register(
	long tag_index,
	long cache,
	short index,
	struct h2_snd_promotion const *definition,
	boolean own_ranges)
{
	long i;

	for (i = 0; i < promotion_count; i++)
	{
		if (promotions[i].cache == cache && promotions[i].index == index)
			break;
	}
	if (i == promotion_count)
	{
		if (promotion_count >= MAXIMUM_PROMOTIONS)
			return;
		memset(&promotions[i], 0, sizeof(promotions[i]));
		promotions[i].cache = cache;
		promotions[i].index = index;
		promotions[i].definition = *definition;
		promotions[i].active_stage = NONE;
		promotion_count++;
	}
	promotion_of_tag[tag_index & 0xffff] = (unsigned char)(i + 1);
	if (own_ranges)
		promotion_ranges_of_tag[(tag_index & 0xffff) >> 3] |= (unsigned char)(1 << (tag_index & 7));
}

static struct promotion_state *promotion_get(long definition_index)
{
	unsigned char k;

	if (!h2_sound_globals.loaded || definition_index == NONE)
		return NULL;
	k = promotion_of_tag[definition_index & 0xffff];
	return k && k <= promotion_count ? &promotions[k - 1] : NULL;
}

/* (the stage a start reaches; whether it is held back) - the stage alone,
with no state changed, is promotion_stage_reach's first part */
static long promotion_check(
	struct promotion_state *state,
	long now,
	boolean *held)
{
	struct h2_snd_promotion const *d = &state->definition;
	long elapsed, i;

	if (state->end_time <= now)
	{
		state->active_stage = NONE;
		state->end_time = 0;
	}
	elapsed = now - state->previous_check_time;
	for (i = 0; i < d->stage_count; i++)
	{
		state->counters[i] -= elapsed;
		if (state->counters[i] < 0)
			state->counters[i] = 0;
	}
	for (i = 0; i < d->stage_count; i++)
	{
		state->counters[i] += d->stages[i].increment;
		if (d->stages[i].count <= 0 || state->counters[i] < d->stages[i].threshold || i >= d->stage_count - 1)
			break;
		state->counters[i] = 0;
	}
	*held = i <= state->active_stage && now < state->end_time;
	if (i >= state->active_stage && !*held)
	{
		state->active_stage = i;
		state->end_time = (long)(d->stages[i].duration * 1000.f + (float)now);
	}
	state->previous_check_time = now;
	return i;
}

/* (sound_manager.c, a sound starting at `now`, ms) FALSE when its
promotion holds it back; else its stage (NONE: it has no promotion) and the
pitch range it plays from (NONE: its own choice) */
boolean h2_sound_promotion_start(
	long definition_index,
	long now,
	short *stage,
	short *pitch_range)
{
	struct promotion_state *state = promotion_get(definition_index);
	boolean held;
	long i;

	*stage = NONE;
	*pitch_range = NONE;
	if (!state)
		return TRUE;
	i = promotion_check(state, now, &held);
	if (held)
	{
		if (setting("HALO_H2_SOUND_DUMP", 0) >= 2)
			platform_log("h2 sound: %s held back by its promotion (stage %ld, stage %ld holds)", tag_get_name(definition_index), i, state->active_stage);
		return FALSE;
	}
	*stage = (short)i;
	if (promotion_ranges_of_tag[(definition_index & 0xffff) >> 3] & (1 << (definition_index & 7)))
	{
		short range = state->definition.stages[i].pitch_range;
		struct sound_definition const *d = (struct sound_definition const *)tag_get(SOUND_DEFINITION_TAG, definition_index);

		*pitch_range = range == NONE ? 0 : range;
		if (*pitch_range < 0 || *pitch_range >= d->pitch_ranges.count)
			*pitch_range = NONE;
	}
	if (setting("HALO_H2_SOUND_DUMP", 0) >= 2)
		platform_log("h2 sound: %s promotion stage %ld, pitch range %d", tag_get_name(definition_index), i, (int)*pitch_range);
	return TRUE;
}

/* (sound_manager.c) whether a sound that has not started gives way to a
later stage's that started with it (Halo 2's stop of an earlier stage) */
boolean h2_sound_promotion_superseded(
	long definition_index,
	short stage,
	long start_time)
{
	struct promotion_state *state = promotion_get(definition_index);

	return state && stage != NONE && stage < state->active_stage && start_time == state->previous_check_time &&
		start_time < state->end_time;
}

/* (sound_manager.c) whether a sound's stages tell its voices apart */
boolean h2_sound_promotion_has(
	long definition_index)
{
	return promotion_get(definition_index) != NULL;
}

static long cap_index(long i, long count)
{
	/* the i-th of H2_SOUND_RANGE_PERMUTATIONS taken evenly from count */
	if (count <= H2_SOUND_RANGE_PERMUTATIONS)
		return i;
	return (long)(((long long)i * count) / H2_SOUND_RANGE_PERMUTATIONS);
}

static char const *source_why;

/* whether the map is an Xbox one (a v8 cache file: 'head', version 8) */
static boolean xbox_map_file(char const *directory, char const *map_name)
{
	char path[DAT_NAME_BYTES];
	unsigned char header[8];
	FILE *file;
	boolean is_xbox = FALSE;

	snprintf(path, sizeof(path), "%s%s.map", directory, map_name);
	file = fopen(path, "rb");
	if (file)
	{
		is_xbox = fread(header, 1, sizeof(header), file) == sizeof(header) && !memcmp(header, "daeh", 4) &&
			header[4] == 8 && !header[5] && !header[6] && !header[7];
		fclose(file);
	}
	return is_xbox;
}

/* whether a Halo 2 level's sounds keep their own rate, an Xbox map's or
MCC's (HALO_H2_SOUND_RATE=0: 22.05 kHz, as before; the Vita's default) */
static boolean own_rates(void)
{
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
	return setting("HALO_H2_SOUND_RATE", 0) != 0;
#else
	return setting("HALO_H2_SOUND_RATE", 1) != 0;
#endif
}

/* the stand-ins whose Halo 2 sound has its "always spatialize" flag (a
tag index's low 16 bits; set as the level's sounds are made) */
static unsigned char always_spatialized[0x10000 / 8];
/* (h2_sound_local: HALO_H2_SOUND_LOCAL, and whether to log, read as the
level's sounds are) */
static boolean local_unplaced, local_log;

/* the sounds kept in several pitch ranges whose Halo 2 sound crossfades
them by pitch (its flag 0x2000: the Warthog's engines): each range's
bounds in cents, where it plays at all and where at its full gain, for
h2_sound_pitch_range_gain (set as the level's sounds are made) */
enum
{
	PITCH_FADE_SOUNDS = 128
};

static struct
{
	long tag_index;
	short range_count;
	short minimum[H2_SOUND_PITCH_RANGES], full_minimum[H2_SOUND_PITCH_RANGES];
	short full_maximum[H2_SOUND_PITCH_RANGES], maximum[H2_SOUND_PITCH_RANGES];
} pitch_fades[PITCH_FADE_SOUNDS];
static long pitch_fade_count;

/* whether a Halo 2 level's stereo sounds stay stereo, an Xbox map's or
MCC's (HALO_H2_SOUND_STEREO=0: made mono, as before; the Vita's default):
the local player's own weapon, footsteps and vehicle play them as they are,
as the Xbox's Halo 2 played them, and the world's copies are placed as
stereo voices (h2_sound_local) */
static boolean own_stereo(void)
{
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
	return own_rates() && setting("HALO_H2_SOUND_STEREO", 0) != 0;
#else
	return own_rates() && setting("HALO_H2_SOUND_STEREO", 1) != 0;
#endif
}

/* the made format a sound row keeps its candidates in: stereo when asked for
and every candidate is, at 44.1 kHz when every one is Xbox ADPCM at that rate
(copied as it lies), else 22.05 kHz. A Halo 2 level's sounds are played at
their own rate, as the Xbox's Halo 2 played them: a row with any candidate
made above 22.05 kHz (an Xbox map's 44.1 kHz Xbox ADPCM, 32 kHz, the WMA;
MCC's Opus made from 44.1 kHz, which decodes at 48) is made at 44.1 kHz, a
mono 44.1 kHz Xbox ADPCM one copied as it lies, never taken down to
22.05 kHz (own_rates) */
static void row_format(
	struct candidate const *candidates,
	long count,
	boolean want_stereo,
	int *channels,
	long *rate)
{
	boolean all_stereo = count > 0, all_copy = count > 0;
	long i;

	for (i = 0; i < count; i++)
	{
		int codec = candidates[i].snd.codec;

		all_stereo = all_stereo && h2_gestalt_codec_channels(codec) == 2;
		all_copy = all_copy && !h2_gestalt_codec_is_opus(codec) && codec != H2_SOUND_CODEC_WMA && h2_gestalt_codec_channels(codec) == 2 &&
			h2_gestalt_codec_rate(codec) == 44100;
	}
	*channels = (want_stereo || own_stereo()) && all_stereo ? 2 : 1;
	*rate = *channels == 2 && all_copy ? 44100 : H2_SOUND_OUTPUT_RATE;
	if (own_rates())
	{
		for (i = 0; i < count; i++)
		{
			if (candidates[i].snd.source_rate > H2_SOUND_OUTPUT_RATE)
				*rate = 44100;
		}
	}
}

/* a source for the permutation (its chunks added to the pool when new);
the index in `sources`, NONE if it cannot be. `own_file` is the Xbox file
the gestalt came from (0 the level's map, 2 shared.map): a chunk "in the
map itself" is in that file, not in the level's - shared.map's own sounds
read for a level that does not list them (the main menu: the announcer's
lines were looked for in mainmenu.map and skipped, "no frames") */
static long source_add(
	struct source *sources,
	long *source_count,
	struct h2_sound_codec_chunk *pool,
	long *pool_count,
	struct h2_gestalt const *gestalt,
	struct h2_snd const *snd,
	struct h2_snd_permutation const *permutation,
	int out_channels,
	long out_rate,
	unsigned long maximum_bytes,
	long own_file)
{
	int channels = h2_gestalt_codec_channels(snd->codec);
	long rate = h2_gestalt_codec_rate(snd->codec);
	boolean opus = h2_gestalt_codec_is_opus(snd->codec);
	struct h2_snd_chunk chunk;
	struct source s;
	long k, i;
	unsigned long raw = 0;
	unsigned long dat;
	unsigned long first_offset = 0, first_bytes = 0;
	uint32_t wma_frames = 0;

	source_why = "ok";
	if (!channels || !rate || permutation->chunk_count < 1 || permutation->chunk_count > H2_SOUND_MAXIMUM_CHUNKS ||
		permutation->first_chunk < 0 || !permutation->decoded_bytes)
	{
		source_why = "codec, chunk count or decoded bytes";
		return NONE;
	}
	memset(&s, 0, sizeof(s));
	s.first_chunk = (uint16_t)*pool_count;
	s.chunk_count = (uint16_t)permutation->chunk_count;
	if (*pool_count + permutation->chunk_count > CHUNK_POOL_MAXIMUM)
	{
		source_why = "the chunk pool full";
		return NONE;
	}
	for (k = 0; k < permutation->chunk_count; k++)
	{
		if (!h2_gestalt_chunk(gestalt, 0, permutation->first_chunk + k, &chunk) || !chunk.bytes)
		{
			source_why = "chunk unreadable";
			return NONE;
		}
		pool[*pool_count + k].offset = (uint32_t)chunk.offset;
		pool[*pool_count + k].bytes = (uint32_t)chunk.bytes;
		raw += chunk.bytes;
		if (k == 0)
		{
			s.dat_offset = (uint32_t)chunk.offset;
			first_offset = chunk.offset;
			first_bytes = chunk.bytes;
		}
	}
	/* (an Xbox map's chunk says its file: every chunk of the permutation in it) */
	if (h2_gestalt_is_xbox(gestalt))
	{
		dat = DAT_COUNT;
		boolean mixed = FALSE;

		if (h2_gestalt_chunk(gestalt, 0, permutation->first_chunk, &chunk) && chunk.file >= 0 && chunk.file < DAT_COUNT &&
			h2_sound_globals.dats[chunk.file ? chunk.file : own_file])
		{
			if (!chunk.file)
				chunk.file = (short)own_file;
			dat = (unsigned long)chunk.file;
			/* (each chunk in a map that is open, and in it) */
			for (k = 0; dat < DAT_COUNT && k < permutation->chunk_count; k++)
			{
				unsigned long file;

				if (!h2_gestalt_chunk(gestalt, 0, permutation->first_chunk + k, &chunk) || chunk.file < 0 ||
					chunk.file >= DAT_COUNT || !h2_sound_globals.dats[chunk.file ? chunk.file : own_file])
				{
					dat = DAT_COUNT;
					break;
				}
				if (!chunk.file)
					chunk.file = (short)own_file;
				file = (unsigned long)chunk.file;
				mixed |= file != dat;
				if (pool[*pool_count + k].offset > h2_sound_globals.dat_sizes[file] ||
					pool[*pool_count + k].bytes > h2_sound_globals.dat_sizes[file] - pool[*pool_count + k].offset ||
					pool[*pool_count + k].offset > XBOX_FILE_OFFSET_MASK)
				{
					dat = DAT_COUNT;
				}
				/* (its file in its offset, in case its chunks are not all in one) */
				pool[*pool_count + k].offset |= (uint32_t)(file << XBOX_FILE_SHIFT);
			}
			/* (over more than one map: each chunk Xbox ADPCM where its
			pointer says - its blocks' headers whole -, or left out) */
			for (k = 0; dat < DAT_COUNT && mixed && k < permutation->chunk_count; k++)
			{
				uint32_t at = pool[*pool_count + k].offset;

				if (snd->codec == H2_SOUND_CODEC_WMA || !chunk_plausible(at >> XBOX_FILE_SHIFT, FALSE, channels,
					at & XBOX_FILE_OFFSET_MASK, pool[*pool_count + k].bytes))
				{
					dat = DAT_COUNT;
				}
			}
			if (dat < DAT_COUNT && mixed)
			{
				static long told;

				if (told++ < 4)
					platform_log("h2 sound: a permutation's %d chunks read from more than one map (the first's file %lu), each plausible",
						(int)permutation->chunk_count, dat);
				dat = DAT_XBOX_FILES;
				s.dat_offset = pool[*pool_count].offset;
				first_offset = s.dat_offset;
			}
			else
			{
				for (k = 0; k < permutation->chunk_count; k++)
					pool[*pool_count + k].offset &= (uint32_t)XBOX_FILE_OFFSET_MASK;
			}
		}
		/* (WMA - the announcer, the main menu music: one chunk, a whole ASF
		file; its length the play duration its header gives) */
		if (dat < DAT_COUNT && snd->codec == H2_SOUND_CODEC_WMA)
		{
			static unsigned char header[4096];
			unsigned long bytes = first_bytes < sizeof(header) ? first_bytes : sizeof(header);
			int asf_channels = 0;
			long asf_rate = 0;

			if (permutation->chunk_count != 1 || !dat_read(dat, first_offset, bytes, header) ||
				!(wma_frames = h2_sound_codec_asf_frames(header, (uint32_t)bytes, &asf_channels, &asf_rate)) ||
				asf_channels != channels || asf_rate != rate)
			{
				wma_frames = 0;
				dat = DAT_COUNT;
			}
		}
	}
	/* (the dat whose chunk looks like the codec's) */
	else for (dat = 0; dat < DAT_COUNT; dat++)
	{
		boolean fits = h2_sound_globals.dats[dat] != NULL;

		for (k = 0; fits && k < permutation->chunk_count; k++)
		{
			fits = pool[*pool_count + k].offset <= h2_sound_globals.dat_sizes[dat] &&
				pool[*pool_count + k].bytes <= h2_sound_globals.dat_sizes[dat] - pool[*pool_count + k].offset;
		}
		/* (WMA - the main menu music: its chunk an AM_MEDIA_TYPE, "auds" first,
		its WAVEFORMATEX at 64; its length the packets' bytes over its average
		bytes a second - the gestalt's decoded bytes are its coded size) */
		if (fits && snd->codec == H2_SOUND_CODEC_WMA)
		{
			unsigned char header[64 + 18];

			if (permutation->chunk_count == 1 && first_bytes > sizeof(header) && dat_read(dat, first_offset, sizeof(header), header) &&
				!memcmp(header, "auds", 4))
			{
				unsigned long format_bytes = header[60] | header[61] << 8;
				unsigned long average = header[72] | header[73] << 8 | (unsigned long)header[74] << 16;

				if (average && format_bytes >= 18 && 64 + format_bytes < first_bytes)
					wma_frames = (uint32_t)((double)(first_bytes - 64 - format_bytes) * (double)rate / (double)average);
				break;
			}
			continue;
		}
		if (fits && chunk_plausible(dat, opus, channels, first_offset, first_bytes))
			break;
	}
	if (dat >= DAT_COUNT && dat != DAT_XBOX_FILES)
	{
		source_why = "no dat holds it";
		return NONE;
	}
	s.dat = (uint8_t)dat;
	s.raw_bytes = (uint32_t)raw;
	s.kind = (uint8_t)(opus ? H2_SOUND_CODEC_KIND_OPUS : snd->codec == H2_SOUND_CODEC_WMA ? H2_SOUND_CODEC_KIND_WMA :
		H2_SOUND_CODEC_KIND_XBOX_ADPCM);
	s.channels = (uint8_t)channels;
	s.out_channels = (uint8_t)out_channels;
	s.rate = (uint32_t)rate;
	s.out_rate = (uint32_t)out_rate;
	s.frames = snd->codec == H2_SOUND_CODEC_WMA ? wma_frames : (uint32_t)(permutation->decoded_bytes / (2UL * (unsigned long)channels));
	if (!s.frames)
	{
		source_why = "no frames";
		return NONE;
	}
	{
		uint32_t out = h2_sound_codec_output_frames(s.frames, rate, out_rate);

		if (!out)
		{
			source_why = "no output frames";
			return NONE;
		}
		s.adpcm_bytes = (uint32_t)((out + XBOX_ADPCM_BLOCK_SAMPLES - 1) / XBOX_ADPCM_BLOCK_SAMPLES * XBOX_ADPCM_BLOCK_BYTES *
			(unsigned long)out_channels);
	}
	s.links = 1;
	/* (a permutation longer than the sound cache gives one - 1 MB - is played
	as a chain of links Custom Edition's chains make as they load
	(custom_edition_sounds.c chains_map_loaded): a music track's, the main
	menu music's and any WMA one up to the long maximum; another row's past
	its maximum is left out) */
	if (s.kind == H2_SOUND_CODEC_KIND_WMA && maximum_bytes < LONG_PERMUTATION_BYTES)
		maximum_bytes = LONG_PERMUTATION_BYTES;
	if (s.adpcm_bytes > maximum_bytes)
	{
		source_why = "too long";
		return NONE;
	}
	/* (the same stream already: shared) */
	for (i = 0; i < *source_count; i++)
	{
		if (sources[i].dat_offset == s.dat_offset && sources[i].raw_bytes == s.raw_bytes && sources[i].dat == s.dat &&
			sources[i].out_channels == s.out_channels && sources[i].out_rate == s.out_rate)
		{
			return i;
		}
	}
	if (*source_count >= SOURCE_MAXIMUM)
	{
		source_why = "the sources full";
		return NONE;
	}
	*pool_count += permutation->chunk_count;
	sources[*source_count] = s;
	return (*source_count)++;
}

/* a source's format word: the sound cache's entry key (channels, rate, dat) */
static uint32_t source_format(struct source const *s)
{
	return (uint32_t)s->out_channels | s->out_rate << 8 | (uint32_t)s->dat << 24;
}

/* the sound cache's order: what custom_edition_sounds.c's entries are
sorted by (offset, size, ADPCM bytes, and the format) */
static int source_compare(void const *a, void const *b)
{
	struct source const *x = (struct source const *)a;
	struct source const *y = (struct source const *)b;

	if (x->dat_offset != y->dat_offset)
		return x->dat_offset < y->dat_offset ? -1 : 1;
	if (x->raw_bytes != y->raw_bytes)
		return x->raw_bytes < y->raw_bytes ? -1 : 1;
	if (x->adpcm_bytes != y->adpcm_bytes)
		return x->adpcm_bytes < y->adpcm_bytes ? -1 : 1;
	if (source_format(x) != source_format(y))
		return source_format(x) < source_format(y) ? -1 : 1;
	/* (a chain's links in order) */
	return x->first_frame < y->first_frame ? -1 : x->first_frame > y->first_frame ? 1 : 0;
}

/* a permutation's pad: its dat, channels and whether its rate is 44.1 kHz */
static unsigned long permutation_pad(struct source const *s)
{
	return (unsigned long)s->dat | (unsigned long)s->out_channels << 8 | (s->out_rate == 44100 ? 1UL << 12 : 0) |
		(unsigned long)s->link << 16;
}

static long source_find(unsigned long pad, uint32_t dat_offset, uint32_t raw_bytes)
{
	long low = 0, high = h2_sound_globals.source_count;

	while (low < high)
	{
		long middle = low + (high - low) / 2;
		struct source const *s = &h2_sound_globals.sources[middle];

		if (s->dat_offset < dat_offset || (s->dat_offset == dat_offset && s->raw_bytes < raw_bytes))
			low = middle + 1;
		else
			high = middle;
	}
	for (; low < h2_sound_globals.source_count; low++)
	{
		struct source const *s = &h2_sound_globals.sources[low];

		if (s->dat_offset != dat_offset || s->raw_bytes != raw_bytes)
			break;
		if (permutation_pad(s) == pad)
			return low;
	}
	return NONE;
}

static void close_files(void)
{
	long dat;

	pthread_mutex_lock(&h2_sound_globals.dat_lock);
	for (dat = 0; dat < DAT_COUNT; dat++)
	{
		if (h2_sound_globals.dats[dat])
		{
			fclose(h2_sound_globals.dats[dat]);
			h2_sound_globals.dats[dat] = NULL;
		}
		h2_sound_globals.dat_sizes[dat] = 0;
	}
	pthread_mutex_unlock(&h2_sound_globals.dat_lock);
}

/* the tag whose data holds address (the loaded tag with the nearest start
at or below it), for the log */
static long tag_holding(unsigned long address)
{
	struct tag_iterator iterator;
	long tag_index, best = NONE;
	unsigned long best_start = 0;

	tag_iterator_new(&iterator, NONE);
	while ((tag_index = tag_iterator_next(&iterator)) != NONE)
	{
		unsigned long start = (unsigned long)H2_XA(tag_get(tag_get_group_tag(tag_index), tag_index));

		if (start && start <= address && start >= best_start)
		{
			best_start = start;
			best = tag_index;
		}
	}
	return best;
}

/* the pool's stand-ins (count of them in tags) that no tag of the level
refers to, kept in their order (the count returned): a stand-in some tag
plays (a melee's damage effect's sound, an animation's sound) would play the
Halo 2 sound its pool place gave it there - the announcer's "thirty seconds
remaining" on a melee hit. A sound reference is its group 'snd!', the name
and its length, then the tag's index (the tag instances' own entries have
no parent groups, 0xFFFFFFFF, where a reference has the name's length) */
static long pool_unreferenced(long *tags, long count)
{
	unsigned long base = (unsigned long)H2_XA(physical_memory_get_tag_cache_base_address());
	unsigned long size = TAG_CACHE_SIZE;
	uint32_t const *words;
	unsigned long n, w;
	unsigned char referenced[MAXIMUM_POOL];
	long k, kept = 0;

	if (custom_edition_cache_tags_loaded())
		base = (unsigned long)H2_XA(custom_edition_cache_tag_cache(&size));
	if (!base || count <= 0)
		return count;
	memset(referenced, 0, sizeof(referenced));
	words = (uint32_t const *)H2_XP(base);
	n = size / 4;
	for (w = 0; w + 3 < n; w++)
	{
		if (words[w] != 'snd!' || words[w + 2] == 0xFFFFFFFFUL)
			continue;
		for (k = 0; k < count; k++)
		{
			if (!referenced[k] && words[w + 3] == (uint32_t)tags[k])
			{
				long holder = tag_holding(base + 4 * w);

				referenced[k] = TRUE;
				platform_log("h2 sound: %s is not free for the pool: %s refers to it", tag_get_name(tags[k]),
					holder != NONE ? tag_get_name(holder) : "a tag");
			}
		}
	}
	for (k = 0; k < count; k++)
	{
		if (!referenced[k])
			tags[kept++] = tags[k];
	}
	return kept;
}

static void dump_stand_ins(void)
{
	struct tag_iterator iterator;
	long tag_index;

	tag_iterator_new(&iterator, SOUND_DEFINITION_TAG);
	while ((tag_index = tag_iterator_next(&iterator)) != NONE)
	{
		struct sound_definition *d = (struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, tag_index);
		long permutations = 0;
		long r;

		for (r = 0; r < d->pitch_ranges.count; r++)
			permutations += TAG_BLOCK_GET_ELEMENT(&d->pitch_ranges, r, struct sound_pitch_range)->permutations.count;
		platform_log("h2 sound: stand-in %s: class %d rate %d enc %d comp %d ranges %d perms %ld dist %.2f-%.2f gain %.3f "
			"pitch %.3f-%.3f skip %.3f flags %lX",
			tag_get_name(tag_index), (int)d->sound_class, (int)d->sample_rate, (int)d->encoding, (int)d->compression,
			(int)d->pitch_ranges.count, permutations, d->minimum_distance, d->maximum_distance, d->gain_modifier,
			d->random_pitch_bounds.lower, d->random_pitch_bounds.upper, d->skip_fraction, (unsigned long)d->flags);
	}
}

/* Halo 2's sound class table: a Halo 2 sound's class gives its distances
where its flags say so (snd_distances). `minimum` and `maximum`
(SOUND_CLASS_COUNT each) are 0 where there is none. */
/* Halo 2's sound classes (shared.map's sound\sound_classes: 0x5C a class
on the Xbox, 0x78 in MCC's, the same fields first):
each one's distance bounds at +24 and gain bounds (dB) at +32 - the gain a
sound of the class plays at, its lower bound at scale 0 and its upper at
scale 1 (rule 1 above: they add to the sound's own gain modifiers; the sound's
scale picks between them) */
struct h2_sound_classes
{
	float minimum[SOUND_CLASS_COUNT];
	float maximum[SOUND_CLASS_COUNT];
	float gain_lower_db[SOUND_CLASS_COUNT];
	float gain_upper_db[SOUND_CLASS_COUNT];
	/* its sounds at once of one tag (+0) and of one tag from one object
	(+2), its preemption time (ms, +4), its priority (+12) */
	short per_tag[SOUND_CLASS_COUNT];
	short per_object[SOUND_CLASS_COUNT];
	long preemption[SOUND_CLASS_COUNT];
	short priority[SOUND_CLASS_COUNT];
	/* its sounds' send to the reverb (dB, +16) */
	float reverb_db[SOUND_CLASS_COUNT];
	/* how much of the Doppler shift its sounds take (+72: 1 most, 0 the
	dialog classes) */
	float doppler[SOUND_CLASS_COUNT];
	boolean read;
};

/* (the level's: h2_sound_classes_halo2 sets this engine's classes from it) */
static struct h2_sound_classes classes;

/* a sound's Doppler factor: its Halo 2 sound class's, as the Xbox's Halo 2
multiplies the shift by it - 0 for the dialog classes, whose lines keep
their pitch from a moving speaker (1: no Halo 2 level's sound;
HALO_H2_SOUND_DOPPLER_CLASS=0: 1 for all, a test's) */
static unsigned char doppler_class[0x10000];

real h2_sound_doppler_factor(
	long definition_index)
{
	unsigned char sound_class;

	if (!h2_sound_globals.loaded || definition_index == NONE || !classes.read)
		return 1.f;
	sound_class = doppler_class[definition_index & 0xffff];
	return sound_class < SOUND_CLASS_COUNT ? classes.doppler[sound_class] : 1.f;
}

/* the tag of `group` the globals' sound globals name (Halo 2's globals
tag, its sound globals block at +0xC0: the sound classes' reference at +0,
the sound effects' at +8, the sound mix's at +0x10, each 8 bytes - as the
Xbox's Halo 2 reads them), the classic one of MCC's two; its map (0 or 1)
to *which. NONE: none named
(HALO_H2_SOUND_GLOBALS_REFERENCE=0: never, the first by its name as before) */
enum
{
	GLOBALS_SOUND_GLOBALS = 0xC0,
	SOUND_GLOBALS_CLASSES = 0x0,
	SOUND_GLOBALS_MIX = 0x10,
	SOUND_GLOBALS_BYTES = 0x18
};

static long sound_globals_reference(struct h2_caches const *caches, unsigned long offset, unsigned long group, long *which)
{
	long c;

	if (!setting("HALO_H2_SOUND_GLOBALS_REFERENCE", 1))
		return NONE;
	for (c = 0; c < 2; c++)
	{
		long matg, count, tag;
		unsigned long elements;
		struct h2_cache_tag t;

		if (!caches->cache[c] || (matg = h2_cache_tag_find(caches->cache[c], 'matg', "globals\\globals")) == NONE ||
			!h2_cache_tag_get(caches->cache[c], matg, &t) || !t.address ||
			!h2_cache_block(caches->cache[c], t.address + GLOBALS_SOUND_GLOBALS, SOUND_GLOBALS_BYTES, &count, &elements) || count < 1)
		{
			continue;
		}
		tag = h2_cache_reference(caches->cache[c], elements + offset);
		/* (MCC's globals name its remastered sound's tag, under
		sound_remastered\, with the classic one beside it under sound\: this
		engine plays the classic sounds, so it takes the classic tag) */
		if (tag != NONE && !strncmp(h2_cache_tag_name(caches->cache[c], tag), "sound_remastered\\", 17))
		{
			char classic[160];
			long twin;

			snprintf(classic, sizeof(classic), "sound\\%s", h2_cache_tag_name(caches->cache[c], tag) + 17);
			if ((twin = h2_cache_tag_find(caches->cache[c], group, classic)) != NONE)
				tag = twin;
		}
		if (tag != NONE && h2_cache_tag_get(caches->cache[c], tag, &t) && t.group_tag == group && t.address && t.size)
		{
			*which = c;
			return tag;
		}
	}
	return NONE;
}

/* (the tags of a group, with the one named marked: HALO_H2_SOUND_DUMP=1) */
static void sound_globals_tags_log(struct h2_caches const *caches, unsigned long group, long which, long chosen)
{
	long c;

	for (c = 0; c < 2; c++)
	{
		long count, i;

		if (!caches->cache[c])
			continue;
		count = h2_cache_tag_count(caches->cache[c]);
		for (i = 0; i < count; i++)
		{
			struct h2_cache_tag t;

			if (h2_cache_tag_get(caches->cache[c], i, &t) && t.group_tag == group)
				platform_log("h2 sound: %s tag %s in %s.map, %lu bytes%s", group == 'sncl' ? "sound classes" : "sound mix",
					h2_cache_tag_name(caches->cache[c], i), h2_cache_name(caches->cache[c]), (unsigned long)t.size,
					c == which && i == chosen ? " (the one used)" : "");
		}
	}
}

static void sound_classes_read(struct h2_caches const *caches, struct h2_sound_classes *classes)
{
	long c;
	float *minimum = classes->minimum, *maximum = classes->maximum;
	long named_which = NONE;
	long named = sound_globals_reference(caches, SOUND_GLOBALS_CLASSES, 'sncl', &named_which);

	memset(classes, 0, sizeof(*classes));
	if (setting("HALO_H2_SOUND_DUMP", 0))
		sound_globals_tags_log(caches, 'sncl', named_which, named);
	for (c = 0; c < 2; c++)
	{
		long count, i;

		if (!caches->cache[c])
			continue;
		if (named != NONE && c != named_which)
			continue;
		count = h2_cache_tag_count(caches->cache[c]);
		for (i = 0; i < count; i++)
		{
			struct h2_cache_tag t;

			if (named != NONE && i != named)
				continue;
			if (h2_cache_tag_get(caches->cache[c], i, &t) && t.group_tag == 'sncl' && t.address && t.size &&
				(named != NONE || !strcmp(h2_cache_tag_name(caches->cache[c], i), "sound\\sound_classes")))
			{
				long entries;
				unsigned long elements;

				unsigned long stride = h2_cache_is_mcc(caches->cache[c]) ? SOUND_CLASS_BYTES : XBOX_SOUND_CLASS_BYTES;

				if (h2_cache_block(caches->cache[c], t.address, stride, &entries, &elements))
				{
					long k;

					for (k = 0; k < entries && k < SOUND_CLASS_COUNT; k++)
					{
						unsigned char const *p = (unsigned char const *)h2_cache_at(caches->cache[c], elements + (unsigned long)k *
							stride, stride);
						union { unsigned long bits; float value; } u;

						if (!p)
							break;
						u.bits = (unsigned long)p[24] | (unsigned long)p[25] << 8 | (unsigned long)p[26] << 16 | (unsigned long)p[27] << 24;
						minimum[k] = u.value;
						u.bits = (unsigned long)p[28] | (unsigned long)p[29] << 8 | (unsigned long)p[30] << 16 | (unsigned long)p[31] << 24;
						maximum[k] = u.value;
						u.bits = (unsigned long)p[32] | (unsigned long)p[33] << 8 | (unsigned long)p[34] << 16 | (unsigned long)p[35] << 24;
						classes->gain_lower_db[k] = u.value >= -64.f && u.value <= 12.f ? u.value : 0.f;
						u.bits = (unsigned long)p[36] | (unsigned long)p[37] << 8 | (unsigned long)p[38] << 16 | (unsigned long)p[39] << 24;
						classes->gain_upper_db[k] = u.value >= -64.f && u.value <= 12.f ? u.value : 0.f;
						classes->per_tag[k] = (short)(p[0] | p[1] << 8);
						classes->per_object[k] = (short)(p[2] | p[3] << 8);
						classes->preemption[k] = (long)((unsigned long)p[4] | (unsigned long)p[5] << 8 | (unsigned long)p[6] << 16 |
							(unsigned long)p[7] << 24);
						classes->priority[k] = (short)(p[12] | p[13] << 8);
						u.bits = (unsigned long)p[16] | (unsigned long)p[17] << 8 | (unsigned long)p[18] << 16 | (unsigned long)p[19] << 24;
						classes->reverb_db[k] = u.value >= -100.f && u.value <= 20.f ? u.value : -6.02f;
						u.bits = (unsigned long)p[72] | (unsigned long)p[73] << 8 | (unsigned long)p[74] << 16 | (unsigned long)p[75] << 24;
						classes->doppler[k] = u.value >= 0.f && u.value <= 8.f ? u.value : 1.f;
						if (setting("HALO_H2_SOUND_DUMP", 0))
							platform_log("h2 sound: %s class %ld: %d a tag, %d an object, preemption %ld ms, priority %d, distances %.2f..%.2f, "
								"gain %.1f..%.1f dB, reverb %.1f dB, Doppler %.2f", h2_cache_tag_name(caches->cache[c], i), k,
								(int)classes->per_tag[k], (int)classes->per_object[k], classes->preemption[k], (int)classes->priority[k],
								minimum[k], maximum[k], classes->gain_lower_db[k], classes->gain_upper_db[k], classes->reverb_db[k],
								classes->doppler[k]);
					}
					classes->read = TRUE;
					return;
				}
			}
		}
	}
}

/* Halo 2's sound mix (the sound mix tag the globals name, else the maps'
sound\sound_mix; 0x58 bytes on the Xbox and in MCC's alike), all of it,
in dB but the times: six gains Halo 2's mix does not take (+0); the levels Halo 2 gives
its sound processor's sends (+0x18: the direct front and rear, the split
front and rear, the mono send, the stereo to 3D gain, one more (+0x30), the surround and stereo center mixes' front and center levels,
the stereo send); and the master fade's times (s, +0x48: out, in, the
music's out). Of these this engine's mixer has the stereo to 3D gain: the
gain each channel of a stereo sound placed in the world goes into its one
3D voice at (the SDL mixer sums them there: dsound_sdl_stereo_3d_gain);
the rest are logged (HALO_H2_SOUND_DUMP=1), for a mixer that has their
sends - a center speaker, a rear pair - and the master fade. */
enum
{
	SOUND_MIX_BYTES = 0x58,
	SOUND_MIX_FIELDS = SOUND_MIX_BYTES / 4,
	SOUND_MIX_STEREO_TO_3D = 0x2C / 4
};

static char const *const sound_mix_field_names[SOUND_MIX_FIELDS] =
{
	"+0x00", "+0x04", "+0x08", "+0x0C", "+0x10", "+0x14", "direct front", "direct rear", "split front", "split rear",
	"mono send", "stereo to 3D", "+0x30", "surround center mix: front", "surround center mix: center",
	"stereo center mix: front", "stereo center mix: center", "stereo send", "master fade out (s)", "master fade in (s)",
	"music fade out (s)", "(unused)"
};

static float sound_mix[SOUND_MIX_FIELDS];
static float mix_stereo_to_3d_db;
static boolean mix_read;

static void sound_mix_read(struct h2_caches const *caches)
{
	long c;
	long named_which = NONE;
	long named = sound_globals_reference(caches, SOUND_GLOBALS_MIX, 'snmx', &named_which);
	boolean dump = setting("HALO_H2_SOUND_DUMP", 0) != 0;

	mix_read = FALSE;
	if (dump)
		sound_globals_tags_log(caches, 'snmx', named_which, named);
	for (c = 0; c < 2; c++)
	{
		long count, i;

		if (!caches->cache[c] || (named != NONE && c != named_which))
			continue;
		count = h2_cache_tag_count(caches->cache[c]);
		for (i = 0; i < count; i++)
		{
			struct h2_cache_tag t;

			if (named != NONE && i != named)
				continue;
			if (h2_cache_tag_get(caches->cache[c], i, &t) && t.group_tag == 'snmx' && t.address && t.size >= SOUND_MIX_BYTES &&
				(named != NONE || !strcmp(h2_cache_tag_name(caches->cache[c], i), "sound\\sound_mix")))
			{
				unsigned char const *p = (unsigned char const *)h2_cache_at(caches->cache[c], t.address, SOUND_MIX_BYTES);
				long k;

				if (!p)
					continue;
				for (k = 0; k < SOUND_MIX_FIELDS; k++)
				{
					unsigned long bits = (unsigned long)p[4 * k] | (unsigned long)p[4 * k + 1] << 8 |
						(unsigned long)p[4 * k + 2] << 16 | (unsigned long)p[4 * k + 3] << 24;
					uint32_t bits32 = (uint32_t)bits;

					memcpy(&sound_mix[k], &bits32, sizeof(sound_mix[k]));
				}
				if (!(sound_mix[SOUND_MIX_STEREO_TO_3D] >= -64.f && sound_mix[SOUND_MIX_STEREO_TO_3D] <= 12.f))
					continue;
				mix_stereo_to_3d_db = sound_mix[SOUND_MIX_STEREO_TO_3D];
				mix_read = TRUE;
				if (dump)
				{
					for (k = 0; k < SOUND_MIX_FIELDS; k++)
						platform_log("h2 sound: the sound mix %s: %s %.2f", h2_cache_tag_name(caches->cache[c], i), sound_mix_field_names[k],
							sound_mix[k]);
				}
				return;
			}
		}
	}
}

/* a Halo 2 sound's distance bounds: each one its class's when the sound's
flags say so (0x400 the minimum, 0x800 the maximum), otherwise its playback
record's (playback NULL: none). FALSE when they are not usable bounds. */
enum
{
	H2_SND_CLASS_MINIMUM = 0x400,
	H2_SND_CLASS_MAXIMUM = 0x800
};

static boolean snd_distances(struct h2_snd const *snd, struct h2_snd_playback const *playback, float *minimum, float *maximum)
{
	boolean from_class = classes.read && snd->sound_class < SOUND_CLASS_COUNT;
	float low = 0.f, high = 0.f;

	if (snd->flags & H2_SND_CLASS_MINIMUM)
		low = from_class ? classes.minimum[snd->sound_class] : 0.f;
	else if (playback)
		low = playback->minimum_distance;
	if (snd->flags & H2_SND_CLASS_MAXIMUM)
		high = from_class ? classes.maximum[snd->sound_class] : 0.f;
	else if (playback)
		high = playback->maximum_distance;
	if (!(low > 0.f) || !(high > low) || high > 10000.f)
		return FALSE;
	*minimum = low;
	*maximum = high;
	return TRUE;
}

/* the scenery and machines of the level's scenario made emitters: each
sound scenery placement's looping sound tag (a Halo 2 'lsnd': its tracks'
loop sounds at the tracks' gains, or its detail sounds, found by their tag
references, a detail's period the two floats after it), each machine's loop;
the emitters' sounds become vessel rows (they need pool sounds) */
struct emitter_plan
{
	/* the Halo 2 sound (the maps' name without "sound\\"), where, how */
	char name[160];
	real_point3d position;
	boolean loop;
	boolean unspatialized;
	real period_minimum;
	real period_maximum;
	/* (a named machine's attached loop) its Halo 2 object name's index + 1:
	played on that object while it exists, not at a place; 0 none */
	short follow_name;
	/* its looping sound's track gain (dB; a detail's 0: Halo 2's details have
	none) */
	real gain_db;
	/* the placement's override distance bounds (0: the sound's own) */
	real distance_minimum;
	real distance_maximum;
	/* its vessel's key (plan_vessel_key) */
	char key[200];
};

/* the vessel key of a plan's sound: its name, and its override distances
when it has them (a vessel sound tag for each sound and distances, as the
distances are the tag's) */
static void plan_vessel_key(struct emitter_plan const *plan, char *out, size_t size)
{
	if (plan->distance_minimum > 0.f && plan->distance_maximum > plan->distance_minimum)
		snprintf(out, size, "%s@%.1f-%.1f", bare(plan->name), plan->distance_minimum, plan->distance_maximum);
	else
		snprintf(out, size, "%s", bare(plan->name));
}

/* a looping sound's tracks' loop sounds and gains (dB): the tracks at 0x24,
0x58 each, the gain at +8, the loop's reference at +0x1C */
struct lsnd_track
{
	long sound;
	float gain_db;
};

static long lsnd_tracks_read(struct h2_cache const *cache, long lsnd, struct lsnd_track *out, long maximum)
{
	struct h2_cache_tag l;
	long tracks, count = 0;
	unsigned long track;

	if (lsnd == NONE || !h2_cache_tag_get(cache, lsnd, &l) || l.group_tag != 'lsnd' || !l.address ||
		!h2_cache_block(cache, l.address + 0x24, 0x58, &tracks, &track))
	{
		return 0;
	}
	for (; tracks > 0 && count < maximum; tracks--, track += 0x58)
	{
		union { unsigned long bits; float value; } gain;
		long loop = h2_cache_reference(cache, track + 0x1C);

		if (loop == NONE)
			continue;
		gain.bits = h2_cache_read32(cache, track + 8);
		out[count].sound = loop;
		out[count].gain_db = gain.value > -64.f && gain.value < 12.f ? gain.value : 0.f;
		count++;
	}
	return count;
}

/* the gain (dB) of the track of a looping sound of the map that plays
`sound` as its loop (the machines' loops, named here without their looping
sounds); 0 if none does */
static float loop_gain_of_sound(struct h2_cache const *cache, long sound)
{
	long count = h2_cache_tag_count(cache), i;

	for (i = 0; i < count; i++)
	{
		struct h2_cache_tag t;
		struct lsnd_track tracks[4];
		long n, k;

		if (!h2_cache_tag_get(cache, i, &t) || t.group_tag != 'lsnd')
			continue;
		n = lsnd_tracks_read(cache, i, tracks, 4);
		for (k = 0; k < n; k++)
		{
			if (tracks[k].sound == sound)
				return tracks[k].gain_db;
		}
	}
	return 0.f;
}

/* the tags of `group` a tag refers to (references are a group and a handle, found by scanning its bytes) */
static long tag_references(struct h2_cache const *cache, long tag_index, unsigned long group, long *out, long maximum)
{
	struct h2_cache_tag t;
	unsigned char const *bytes;
	unsigned long o;
	long count = 0;

	if (!h2_cache_tag_get(cache, tag_index, &t) || !t.address || !t.size || t.size > 4096 ||
		!(bytes = (unsigned char const *)h2_cache_at(cache, t.address, t.size)))
	{
		return 0;
	}
	for (o = 0; o + 8 <= t.size && count < maximum; o += 4)
	{
		unsigned long g = (unsigned long)bytes[o] | (unsigned long)bytes[o + 1] << 8 | (unsigned long)bytes[o + 2] << 16 |
			(unsigned long)bytes[o + 3] << 24;

		if (g == group)
		{
			unsigned long handle = (unsigned long)bytes[o + 4] | (unsigned long)bytes[o + 5] << 8 | (unsigned long)bytes[o + 6] << 16 |
				(unsigned long)bytes[o + 7] << 24;
			long found = h2_cache_tag_from_handle(cache, handle);

			if (found != NONE)
				out[count++] = found;
		}
	}
	return count;
}

static void plan_clear(struct emitter_plan *plan)
{
	memset(plan, 0, sizeof(*plan));
}

/* ---------- the radio's static

A script's sound_impulse_start_effect of a radio effect plays the radio's
static with the line, unspatialized (the line itself has the radio filter,
h2_sound_radio_mark), as the maps' looping sound tags of the effects' names
lay it out (the measured rules name the effects, not their sounds:
inferred):
  radio_default_in    (radio_static_in: in, loop)  - the "in", then the static bed under the line
  radio_default_loop  (radio_static_loop: loop)    - the bed under the line
  radio_default_out   (radio_static_out: loop, out) - the bed, then the "out" as the line ends
radio_covy_* the same with covy_radio's. The bed is the loop sound started
again as it ends until the line's length, then cut. HALO_H2_RADIO_STATIC=0:
none, as before. */

enum
{
	RADIO_IN,
	RADIO_LOOP,
	RADIO_OUT,
	RADIO_SOUNDS_PER_KIND
};

static char const *const radio_static_sounds[2 * RADIO_SOUNDS_PER_KIND] =
{
	"dsp_effects\\radio_static\\radio_loop\\in",
	"dsp_effects\\radio_static\\radio_loop\\loop",
	"dsp_effects\\radio_static\\radio_loop\\out",
	"dsp_effects\\covy_radio\\covy_radio\\in",
	"dsp_effects\\covy_radio\\covy_radio\\loop",
	"dsp_effects\\covy_radio\\covy_radio\\out",
};

/* one-shots to come (an "out" at the line's end): their sound + 1 */
static struct
{
	double at;
	short sound;
} radio_static_queue[8];

/* the static bed: its loop sound + 1, until when, its next start, its sound */
static struct
{
	short sound;
	double until;
	double next;
	long sound_index;
} radio_bed;

static boolean h2_sound_radio_static_on(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H2_RADIO_STATIC") && atoi(getenv("HALO_H2_RADIO_STATIC")) == 0);
	return on;
}

static double vessel_fire(long tag_index, real_point3d const *position, boolean unspatialized, real gain);
static long vessel_fire_sound;

static void radio_static_queue_add(short sound, double at)
{
	long k;

	for (k = 0; k < (long)NUMBEROF(radio_static_queue); k++)
	{
		if (!radio_static_queue[k].sound)
		{
			radio_static_queue[k].sound = (short)(sound + 1);
			radio_static_queue[k].at = at;
			return;
		}
	}
}

/* (h2_scripts.c) a line played with a radio effect, its length */
void h2_sound_radio_effect(char const *effect, real seconds)
{
	size_t n = effect ? strlen(effect) : 0;
	short base = effect && strstr(effect, "covy") ? RADIO_SOUNDS_PER_KIND : 0;
	boolean in, out, loop;

	if (!h2_sound_radio_static_on() || !h2_sound_globals.loaded || n < 4)
		return;
	in = !strcmp(effect + n - 3, "_in");
	out = n >= 4 && !strcmp(effect + n - 4, "_out");
	loop = n >= 5 && !strcmp(effect + n - 5, "_loop");
	if (!in && !out && !loop)
		return;
	if (in)
		radio_static_queue_add((short)(base + RADIO_IN), h2_sound_globals.time);
	if (out)
		radio_static_queue_add((short)(base + RADIO_OUT), h2_sound_globals.time + (double)seconds);
	/* (the bed under the line: a new line's bed takes the old's place) */
	if (radio_bed.sound && radio_bed.sound_index != NONE)
		sound_stop_impulse(radio_bed.sound_index);
	radio_bed.sound = (short)(base + RADIO_LOOP + 1);
	radio_bed.until = h2_sound_globals.time + (double)seconds;
	radio_bed.next = h2_sound_globals.time;
	radio_bed.sound_index = NONE;
	if (HALO_ENV_ONCE("HALO_H2_CINEMATIC_LOG"))
		platform_log("h2 sound: radio static for %s (%.2f s line) at %.2f s:%s bed%s", effect, seconds, h2_sound_globals.time,
			in ? " in," : "", out ? ", out at its end" : "");
}

static void radio_static_update(void)
{
	long k;

	for (k = 0; k < (long)NUMBEROF(radio_static_queue); k++)
	{
		if (radio_static_queue[k].sound && h2_sound_globals.time >= radio_static_queue[k].at)
		{
			char const *name = radio_static_sounds[radio_static_queue[k].sound - 1];
			long tag_index = h2_sound_vessel(name);
			double length = tag_index != NONE ? vessel_fire(tag_index, NULL, TRUE, 1.f) : 0.0;

			if (HALO_ENV_ONCE("HALO_H2_CINEMATIC_LOG"))
				platform_log("h2 sound: radio static %s at %.2f s: %s", name, h2_sound_globals.time,
					tag_index == NONE ? "NOT CARRIED" : length > 0.0 ? "played" : "not played");
			radio_static_queue[k].sound = 0;
			radio_static_queue[k].at = 0.0;
		}
	}
	if (radio_bed.sound)
	{
		if (h2_sound_globals.time >= radio_bed.until)
		{
			if (radio_bed.sound_index != NONE)
				sound_stop_impulse(radio_bed.sound_index);
			if (HALO_ENV_ONCE("HALO_H2_CINEMATIC_LOG"))
				platform_log("h2 sound: radio static bed ends at %.2f s", h2_sound_globals.time);
			memset(&radio_bed, 0, sizeof(radio_bed));
		}
		else if (h2_sound_globals.time >= radio_bed.next)
		{
			char const *name = radio_static_sounds[radio_bed.sound - 1];
			long tag_index = h2_sound_vessel(name);
			double length = tag_index != NONE ? vessel_fire(tag_index, NULL, TRUE, 1.f) : 0.0;

			radio_bed.sound_index = length > 0.0 ? vessel_fire_sound : NONE;
			radio_bed.next = h2_sound_globals.time + (length > 0.0 ? length - 0.04 : 0.3);
			if (HALO_ENV_ONCE("HALO_H2_CINEMATIC_LOG"))
				platform_log("h2 sound: radio static bed %s at %.2f s: %s", name, h2_sound_globals.time,
					tag_index == NONE ? "NOT CARRIED" : length > 0.0 ? "played" : "not played");
		}
	}
}

/* ---------- the objects' looping sounds

An object whose Halo 2 tag carries a looping sound among its attachments (a
door's, a gun rack's, a klaxon's, a fire's, a computer's, the Pelican's
engines; or an attached effect's looping sound: the shield charger's) has
it attached to the object as this engine's object sound: it follows the
object (at the attachment's marker), stops when the object is deleted, and
starts when the object comes within the sound's maximum distance of the
listener, stopping beyond it. Each loop is its track's loop sound played as
an impulse started again as it ends (the vessels, as the scenery's). Its
attachment's scale function decides when it is heard: none, "shield",
"engine_audio", "hover_audio" always (inferred for the last three: the
Phantom's and Pelican's are flown by scripts); "change_in_position" and
"audio_elevator" while the device moves; "power" while the device has
power; any other (a vehicle's banking, a weapon's trigger) left to the
stand-in. A vehicle whose made definition carries looping sounds of its own
(the Warthog's and Ghost's stand-ins' engines) keeps those and gets none
here. HALO_H2_OBJECT_LOOPS=0: as before (no object loops, the scenery's
impulses silent as the stubs left them); HALO_H2_OBJECT_LOOPS_LOG=1 logs
each kind, start and stop. */

enum
{
	OBJECT_LOOP_KINDS = 128,
	OBJECT_LOOP_SOUNDS = 192,
	OBJECT_LOOP_VOICES = 64,
	OBJECT_LOOP_DEFINITIONS = 1024,
	_object_loop_always = 0,
	_object_loop_moving,
	_object_loop_powered
};

struct object_loop_sound
{
	char name[160];          /* the Halo 2 sound (without "sound\\") */
	char marker[32];         /* this engine's marker name (spaced), "" the origin */
	float gain_db;
	short when;
	long vessel;             /* NONE: not carried */
	/* a machine emitter (this file's table, a named machine's
	attached loop) plays it already: not again on the object */
	boolean covered;
};

struct object_loop_kind
{
	char short_name[64];
	char folder[64];
	unsigned long group;
	short first, count;
	/* (a vehicle) its made definition's stand-in plays its own engines
	(the Warthog's, Ghost's, Banshee's: no loops here), or another
	vehicle's, which are taken off it for these (the Pelican's and the
	Phantom's stand-in is the Ghost) */
	boolean stand_in_own;
};

struct object_loop_voice
{
	boolean used;
	boolean seen;
	long object_index;
	short sound;
	long sound_index;
	double next_time;
	/* its scale function's value now (0 or 1): the impulse playing was started at it */
	short scale;
};

static struct
{
	struct object_loop_kind kinds[OBJECT_LOOP_KINDS];
	long kind_count;
	struct object_loop_sound sounds[OBJECT_LOOP_SOUNDS];
	long sound_count;
	struct object_loop_voice voices[OBJECT_LOOP_VOICES];
	/* this engine's definitions seen: their kind + 1, 0 none */
	long definitions[OBJECT_LOOP_DEFINITIONS];
	short definition_kinds[OBJECT_LOOP_DEFINITIONS];
	long definition_count;
	long starts, stops;
	/* the devices seen: their position, and when it last changed (a door's
	moving - this engine's machine animation leaves the position's velocity 0) */
	struct { long object_index; real position; double changed_at; } devices[256];
	long device_count;
} h2_object_loops;

static int h2_object_loops_switch = -1;

boolean h2_sound_object_loops(void)
{
	if (h2_object_loops_switch < 0)
	{
		char const *v = getenv("HALO_H2_OBJECT_LOOPS");

		h2_object_loops_switch = !(v && atoi(v) == 0);
	}
	return h2_object_loops_switch;
}

/* (game_sound.c's HALO2 line: the impulses at a gain play; off, they answer
0 as the stubs did) */
/* whether a sound on an object plays unplaced, at the listener, while a
Halo 2 level is loaded: as on the Xbox's Halo 2, a sound on a local
player's own unit, on what it carries (its weapon) or on what carries it
(its vehicle) plays unspatialized while that player's camera is first or
third person, stereo where the sound is - unless the Halo 2 sound is
flagged to be always spatialized. Every other player's copy stays placed in
the world. HALO_H2_SOUND_LOCAL=0 places them all, as before */
/* whether `carried` is `carrier` or is held, at any depth, by it */
static boolean object_carries(
	long carrier,
	long carried)
{
	long depth = 0;

	while (carried != NONE && depth++ < 16)
	{
		struct object_datum *object;

		if (carried == carrier)
			return TRUE;
		object = object_try_and_get(carried);
		if (!object)
			return FALSE;
		carried = object->object.parent_object_index;
	}
	return FALSE;
}

/* the local player (0..) whose own the object is - their unit, held by it
or holding it, their camera first or third person -, NONE if no one's */
static short object_local_player(
	long object_index)
{
	short local_player_index;

	for (local_player_index = 0; local_player_index < local_player_count(); local_player_index++)
	{
		long player_index = local_player_get_player_index(local_player_index);
		struct player_datum *player;
		long unit_index;
		short perspective;

		if (player_index == NONE)
			continue;
		player = player_get(player_index);
		unit_index = player->unit_index;
		if (unit_index == NONE)
			continue;
		if (!object_carries(unit_index, object_index) && !object_carries(object_index, unit_index))
			continue;
		perspective = (short)director_get_perspective(local_player_index);
		if (perspective != _director_perspective_first_person && perspective != _director_perspective_third_person)
			return NONE;
		return local_player_index;
	}
	return NONE;
}

boolean h2_sound_local(
	long definition_index,
	long object_index)
{
	short local_player_index;

	if (!h2_sound_globals.loaded || object_index == NONE || definition_index == NONE ||
		!local_unplaced || (always_spatialized[(definition_index & 0xffff) >> 3] & (1 << (definition_index & 7))))
	{
		return FALSE;
	}
	local_player_index = object_local_player(object_index);
	if (local_player_index == NONE)
		return FALSE;
	if (local_log)
		platform_log("h2 sound: %s plays unplaced: local player %d's own", tag_get_name(definition_index), (int)local_player_index);
	return TRUE;
}

/* (game_sound.c) whether a looping sound on an object plays unplaced:
as the Xbox's Halo 2 places an object's looping sound, one on a
local player's own unit, weapon or vehicle is unplaced while that player's
camera is first or third person (the looping sound's own flag keeping it
spatialized has no copy in this engine's stand-in loops: the Warthog's,
Ghost's and Banshee's engines). Every other player's stays where its object
is. HALO_H2_SOUND_LOCAL=0 places them all, as before; HALO_H2_SOUND_LOCAL_LOOPS=0
the loops alone */
boolean h2_sound_local_loop(
	long object_index)
{
	static long logged_object = NONE;
	static int loops = -1;
	short local_player_index;

	if (loops < 0)
		loops = setting("HALO_H2_SOUND_LOCAL_LOOPS", 1) != 0;
	if (!h2_sound_globals.loaded || object_index == NONE || !local_unplaced || !loops)
		return FALSE;
	local_player_index = object_local_player(object_index);
	if (local_player_index != NONE && local_log && logged_object != object_index)
	{
		logged_object = object_index;
		platform_log("h2 sound: %s's loops play unplaced: local player %d's own",
			tag_get_name(object_get(object_index)->definition_index), (int)local_player_index);
	}
	return local_player_index != NONE;
}

/* (sound_manager.c) the gain of a looping sound's pitch range at a pitch
(a ratio): as Halo 2 crossfades a sound's ranges by pitch (its flag 0x2000,
the Warthog's engines), full within the range's own bounds and down to
silence at the bounds it plays to, along the square root of the way there.
This engine plays one range of a loop at a time (it moves to the range whose
bounds hold the pitch, crossfading half a second), so a range bent past its
bounds while it fades out is heard at the gain Halo 2 gives it there, not
at its full gain a quarter faster than it was recorded. 1 for every other
sound; HALO_H2_SOUND_PITCH_FADE=0 leaves them all at 1, as before */
real h2_sound_pitch_range_gain(
	long definition_index,
	short range_index,
	real pitch)
{
	static int on = -1;
	long i;

	if (on < 0)
		on = setting("HALO_H2_SOUND_PITCH_FADE", 1) != 0;
	if (!on || !h2_sound_globals.loaded || definition_index == NONE || range_index < 0 || !(pitch > 0.f))
		return 1.f;
	for (i = 0; i < pitch_fade_count; i++)
	{
		if (pitch_fades[i].tag_index == definition_index && range_index < pitch_fades[i].range_count)
		{
			real cents = (real)(1200.0 * log(pitch) / log(2.0));
			real lower = pitch_fades[i].minimum[range_index], full_lower = pitch_fades[i].full_minimum[range_index];
			real full_upper = pitch_fades[i].full_maximum[range_index], upper = pitch_fades[i].maximum[range_index];
			real t = 1.f;

			if (cents < full_lower)
				t = full_lower - lower > 0.0001f ? (cents - lower) / (full_lower - lower) : 0.f;
			else if (cents > full_upper)
				t = upper - full_upper > 0.0001f ? (upper - cents) / (upper - full_upper) : 0.f;
			if (t >= 1.f)
				return 1.f;
			if (t < 0.f)
				t = 0.f;
			/* (from -64 dB, Halo 2's silence) */
			return 0.000631f + (1.f - 0.000631f) * (real)sqrt(t);
		}
	}
	return 1.f;
}

boolean h2_sound_gain_impulses(void)
{
	return h2_sound_object_loops();
}

static boolean object_loops_log(void)
{
	static int on = -1;

	if (on < 0)
		on = getenv("HALO_H2_OBJECT_LOOPS_LOG") && atoi(getenv("HALO_H2_OBJECT_LOOPS_LOG")) != 0;
	return on;
}

static void object_loops_read(struct h2_cache *cache)
{
	long count = h2_cache_tag_count(cache), i;

	memset(&h2_object_loops, 0, sizeof(h2_object_loops));
	for (i = 0; i < count && h2_object_loops.kind_count < OBJECT_LOOP_KINDS; i++)
	{
		struct h2_cache_tag t;
		long attachment_count = 0, a;
		unsigned long attachments;
		struct object_loop_kind *kind = &h2_object_loops.kinds[h2_object_loops.kind_count];
		char const *name, *slash;

		if (!h2_cache_tag_get(cache, i, &t) || !t.address ||
			(t.group_tag != 'scen' && t.group_tag != 'mach' && t.group_tag != 'ctrl' && t.group_tag != 'lifi' &&
			t.group_tag != 'bloc' && t.group_tag != 'vehi') ||
			!h2_cache_block(cache, t.address + 0x94, 0x18, &attachment_count, &attachments) || attachment_count <= 0)
		{
			continue;
		}
		kind->first = (short)h2_object_loops.sound_count;
		kind->count = 0;
		kind->group = t.group_tag;
		name = h2_cache_tag_name(cache, i);
		slash = strrchr(name, '\\');
		snprintf(kind->short_name, sizeof(kind->short_name), "%s", slash ? slash + 1 : name);
		kind->folder[0] = 0;
		if (slash)
		{
			char const *start;

			for (start = slash; start > name && start[-1] != '\\'; start--)
				;
			snprintf(kind->folder, sizeof(kind->folder), "%.*s", (int)(slash - start), start);
		}
		for (a = 0; a < attachment_count && a < 16; a++)
		{
			unsigned long q = attachments + 0x18UL * (unsigned long)a;
			long type = h2_cache_reference(cache, q), lsnd = NONE, track_count, k;
			struct h2_cache_tag at;
			struct lsnd_track tracks[4];
			char scale[64] = "", marker[64] = "", *p;
			short when;

			if (type == NONE || !h2_cache_tag_get(cache, type, &at))
				continue;
			if (at.group_tag == 'lsnd')
				lsnd = type;
			else if (at.group_tag == 'effe')
			{
				long found[1];

				if (tag_references(cache, type, 'lsnd', found, 1) == 1)
					lsnd = found[0];
			}
			if (lsnd == NONE)
				continue;
			if (h2_cache_read32(cache, q + 0x10) && !h2_cache_string(cache, h2_cache_read32(cache, q + 0x10), scale, sizeof(scale)))
				scale[0] = 0;
			if (h2_cache_read32(cache, q + 8) && !h2_cache_string(cache, h2_cache_read32(cache, q + 8), marker, sizeof(marker)))
				marker[0] = 0;
			for (p = marker; *p; p++)
			{
				if (*p == '_')
					*p = ' ';
			}
			if (!scale[0] || !strcmp(scale, "shield") || !strcmp(scale, "engine_audio") || !strcmp(scale, "hover_audio"))
				when = _object_loop_always;
			else if (!strcmp(scale, "change_in_position") || !strcmp(scale, "audio_elevator"))
				when = _object_loop_moving;
			else if (!strcmp(scale, "power"))
				when = _object_loop_powered;
			else
			{
				if (object_loops_log())
					platform_log("h2 objloop: %s: %s by \"%s\" left out", name, h2_cache_tag_name(cache, lsnd), scale);
				continue;
			}
			track_count = lsnd_tracks_read(cache, lsnd, tracks, 4);
			for (k = 0; k < track_count && h2_object_loops.sound_count < OBJECT_LOOP_SOUNDS; k++)
			{
				char const *sound_name = h2_cache_tag_name(cache, tracks[k].sound);
				struct object_loop_sound *s = &h2_object_loops.sounds[h2_object_loops.sound_count];

				if (strncmp(sound_name, "sound\\", 6))
					continue;
				snprintf(s->name, sizeof(s->name), "%s", sound_name + 6);
				snprintf(s->marker, sizeof(s->marker), "%s", marker);
				s->gain_db = tracks[k].gain_db;
				s->when = when;
				s->vessel = NONE;
				h2_object_loops.sound_count++;
				kind->count++;
				if (object_loops_log())
					platform_log("h2 objloop: kind %ld %s (%c%c%c%c): %s at '%s', %.1f dB, %s", h2_object_loops.kind_count, kind->short_name,
						(int)(t.group_tag >> 24), (int)(t.group_tag >> 16 & 255), (int)(t.group_tag >> 8 & 255), (int)(t.group_tag & 255),
						s->name, s->marker, s->gain_db, when == _object_loop_moving ? "while moving" : when == _object_loop_powered ? "while powered" : "always");
			}
		}
		if (kind->count > 0)
			h2_object_loops.kind_count++;
	}
}

/* (at the load) each vehicle kind's made definition (h2\\vehicles\\NAME): when
its stand-in's looping sounds are its own vehicle's (their tags' names have
its name), it keeps them; else they are taken off the definition (before
any object of it is made) and the Halo 2 loops play instead */
static void object_loops_stand_ins(void)
{
	long i;

	for (i = 0; i < h2_object_loops.kind_count; i++)
	{
		struct object_loop_kind *kind = &h2_object_loops.kinds[i];
		struct object_definition *definition;
		char name[128];
		long tag_index, k;
		boolean own = FALSE, other = FALSE;

		if (kind->group != 'vehi')
			continue;
		/* (only the craft the scripts fly - the Pelican, the
		Phantom, the creep - lose their Ghost stand-in's engine: their own
		engines play at their authored gain always (inferred). Every other
		vehicle - Warthog, Ghost, Banshee, Wraith, Spectre, Scorpion... -
		keeps its stand-in's engine, which follows its throttle, until an
		engine_audio value can be followed here (not yet known)) */
		if (strcmp(kind->short_name, "pelican") && strcmp(kind->short_name, "phantom") && strcmp(kind->short_name, "creep"))
		{
			kind->stand_in_own = TRUE;
			if (object_loops_log())
				platform_log("h2 objloop: vehicle %s: its stand-in's engine kept (not a scripted craft)", kind->short_name);
			continue;
		}
		snprintf(name, sizeof(name), "h2\\vehicles\\%s", kind->short_name);
		tag_index = tag_loaded('vehi', name);
		if (tag_index == NONE || !(definition = object_definition_get(tag_index)))
		{
			kind->stand_in_own = TRUE;
			continue;
		}
		for (k = 0; k < definition->object.attachments.count; k++)
		{
			struct object_attachment_definition const *attachment =
				TAG_BLOCK_GET_ELEMENT(&definition->object.attachments, k, struct object_attachment_definition);

			if (attachment->type.group_tag == LOOPING_SOUND_DEFINITION_TAG && attachment->type.index != NONE)
			{
				char const *loop_name = tag_get_name(attachment->type.index);

				if (loop_name && strstr(loop_name, kind->short_name))
					own = TRUE;
				else
					other = TRUE;
			}
		}
		kind->stand_in_own = own;
		if (!own && other)
		{
			for (k = 0; k < definition->object.attachments.count; k++)
			{
				struct object_attachment_definition *attachment =
					TAG_BLOCK_GET_ELEMENT(&definition->object.attachments, k, struct object_attachment_definition);

				if (attachment->type.group_tag == LOOPING_SOUND_DEFINITION_TAG && attachment->type.index != NONE)
				{
					if (object_loops_log())
						platform_log("h2 objloop: %s: the stand-in's %s taken off", name, tag_get_name(attachment->type.index));
					attachment->type.index = NONE;
				}
			}
		}
		if (object_loops_log())
			platform_log("h2 objloop: vehicle %s: %s", name, own ? "its stand-in's own engines kept" : "Halo 2's loops");
	}
}

/* this engine's definition's kind (NONE none): its tag's name's last part is
the Halo 2 tag's (h2_level.c), or that and a space and the folder's or a
variant's name */
static short object_loop_kind_of(long definition_index)
{
	long i;
	short kind = NONE;
	char const *name, *last;

	for (i = 0; i < h2_object_loops.definition_count; i++)
	{
		if (h2_object_loops.definitions[i] == definition_index)
			return h2_object_loops.definition_kinds[i];
	}
	name = tag_get_name(definition_index);
	last = name ? strrchr(name, '\\') : NULL;
	last = last ? last + 1 : (name ? name : "");
	for (i = 0; i < h2_object_loops.kind_count && kind == NONE; i++)
	{
		if (!strcmp(last, h2_object_loops.kinds[i].short_name))
			kind = (short)i;
	}
	for (i = 0; i < h2_object_loops.kind_count && kind == NONE; i++)
	{
		size_t n = strlen(h2_object_loops.kinds[i].short_name);

		if (!strncmp(last, h2_object_loops.kinds[i].short_name, n) && last[n] == ' ' &&
			!strcmp(last + n + 1, h2_object_loops.kinds[i].folder))
		{
			kind = (short)i;
		}
	}
	for (i = 0; i < h2_object_loops.kind_count && kind == NONE; i++)
	{
		size_t n = strlen(h2_object_loops.kinds[i].short_name);

		if (!strncmp(last, h2_object_loops.kinds[i].short_name, n) && last[n] == ' ')
			kind = (short)i;
	}
	/* (a vehicle whose stand-in plays its own engines: those) */
	if (kind != NONE && h2_object_loops.kinds[kind].group == 'vehi' && h2_object_loops.kinds[kind].stand_in_own)
		kind = NONE;
	if (h2_object_loops.definition_count < OBJECT_LOOP_DEFINITIONS)
	{
		h2_object_loops.definitions[h2_object_loops.definition_count] = definition_index;
		h2_object_loops.definition_kinds[h2_object_loops.definition_count++] = kind;
		if (object_loops_log())
			platform_log("h2 objloop: definition %s: %s", name ? name : "?", kind != NONE ? h2_object_loops.kinds[kind].short_name : "none");
	}
	return kind;
}

/* a sound's maximum distance: its own, else (0: none of its own, as Halo 2's
device sounds) its class's, which the sound manager then uses */
static real sound_maximum_distance(struct sound_definition const *d)
{
	return d->maximum_distance > 0.f ? d->maximum_distance : sound_class_get(d->sound_class)->maximum_distance;
}

static void object_loop_voice_stop(struct object_loop_voice *v, char const *why)
{
	if (v->sound_index != NONE)
		sound_stop_impulse(v->sound_index);
	if (object_loops_log())
		platform_log("h2 objloop: stop %s on %08lx at %.1f s (%s)", h2_object_loops.sounds[v->sound].name, (unsigned long)v->object_index,
			h2_sound_globals.time, why);
	h2_object_loops.stops++;
	memset(v, 0, sizeof(*v));
	v->sound_index = NONE;
}

/* one of an object's loops started (again) on it, at its marker: its length (0 not played) */
static double object_loop_fire(struct object_loop_voice *v)
{
	struct object_loop_sound const *s = &h2_object_loops.sounds[v->sound];
	long tag_index = h2_sound_globals.vessels[s->vessel].tag_index;
	struct sound_definition *d = (struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, tag_index);
	struct sound_pitch_range *range;
	real_point3d position = { 0.0f, 0.0f, 0.0f };
	real_vector3d forward = { 1.0f, 0.0f, 0.0f };
	short node_index = 0;
	struct object_marker marker;
	real gain = db_to_gain(s->gain_db);
	long k;

	v->sound_index = NONE;
	if (d->pitch_ranges.count < 1)
		return 0.0;
	range = TAG_BLOCK_GET_ELEMENT(&d->pitch_ranges, 0, struct sound_pitch_range);
	if (range->permutations.count < 1)
		return 0.0;
	if (s->marker[0] && object_get_marker_by_name(v->object_index, s->marker, &marker, 1))
	{
		node_index = marker.node_index;
		position = marker.node_matrix.position;
	}
	k = (long)(random_unit() * (double)range->permutations.count);
	if (k >= range->permutations.count)
		k = range->permutations.count - 1;
	range->forced_permutation_index = (short)k;
	v->sound_index = object_impulse_sound_new_gain(v->object_index, tag_index, node_index, &position, &forward, 1.f,
		(gain > 1.f ? 1.f : gain) * (real)v->scale);
	if (v->sound_index == NONE)
	{
		range->forced_permutation_index = NONE;
		return 0.0;
	}
	return permutation_seconds(d, k);
}

/* (split screen) the distance from a point to the nearest local
player's camera - each screen a listener, as the sound manager hears the
nearest -; a large number with none */
static real listeners_distance(real_point3d const *point)
{
	real nearest = 1.0e9f;
	short k, listeners = 0;
	static short said_listeners = -1;

	for (k = 0; k < MAXIMUM_LOCAL_PLAYERS; k++)
		listeners += local_player_get_player_index(k) != NONE;
	if (listeners != said_listeners && object_loops_log())
	{
		platform_log("h2 objloop: %d local players' cameras are the listeners", (int)listeners);
		said_listeners = listeners;
	}
	for (k = 0; k < MAXIMUM_LOCAL_PLAYERS; k++)
	{
		struct observer_result const *camera;
		real x, y, z, d;

		if (local_player_get_player_index(k) == NONE)
			continue;
		camera = observer_get_camera(k);
		x = point->x - camera->position.x, y = point->y - camera->position.y, z = point->z - camera->position.z;
		d = (real)sqrt(x * x + y * y + z * z);
		if (d < nearest)
			nearest = d;
	}
	return nearest;
}

static void object_loops_update(void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long i;

	if (!h2_sound_object_loops() || !h2_object_loops.kind_count || local_player_get_player_index(0) == NONE)
		return;
	for (i = 0; i < OBJECT_LOOP_VOICES; i++)
		h2_object_loops.voices[i].seen = FALSE;
	/* (the log: every 10 s each kind's nearest object) */
	{
		static double said_at;
		boolean say = object_loops_log() && h2_sound_globals.time - said_at >= 10.0;
		static float nearest[OBJECT_LOOP_KINDS];

		if (say)
		{
			for (i = 0; i < h2_object_loops.kind_count; i++)
			{
				if (nearest[i] < 1.0e8f && nearest[i] > 0.f)
					platform_log("h2 objloop: nearest %s %.1f at %.1f s", h2_object_loops.kinds[i].short_name, nearest[i], h2_sound_globals.time);
				nearest[i] = 1.0e9f;
			}
			said_at = h2_sound_globals.time;
		}
		object_iterator_new(&iterator, _object_mask_scenery | _object_mask_device | _object_mask_vehicle, 0);
		while (object_loops_log() && (object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
		{
			short k = object_loop_kind_of(object->definition_index);
			real dd = listeners_distance(&object->object.position);

			if (say && object->object.type == _object_type_vehicle)
				platform_log("h2 objloop: vehicle %s at %.2f %.2f %.2f, %.1f from the nearest listener", tag_get_name(object->definition_index),
					object->object.position.x, object->object.position.y, object->object.position.z, dd);

			if (k != NONE && (nearest[k] <= 0.f || dd < nearest[k]))
				nearest[k] = dd;
		}
	}
	object_iterator_new(&iterator, _object_mask_scenery | _object_mask_device | _object_mask_vehicle, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		short kind_index = object_loop_kind_of(object->definition_index);
		struct object_loop_kind const *kind;
		real distance;
		boolean moving = FALSE, powered = FALSE;
		long s;

		if (kind_index == NONE)
			continue;
		kind = &h2_object_loops.kinds[kind_index];
		distance = listeners_distance(&object->object.position);
		if (TEST_FLAG(_object_mask_device, object->object.type))
		{
			struct device_datum const *device = (struct device_datum const *)object;

			long d;

			powered = device->device.power > 0.f;
			for (d = 0; d < h2_object_loops.device_count && h2_object_loops.devices[d].object_index != iterator.index; d++)
				;
			if (d >= h2_object_loops.device_count && d < (long)NUMBEROF(h2_object_loops.devices))
			{
				h2_object_loops.device_count++;
				h2_object_loops.devices[d].object_index = iterator.index;
				h2_object_loops.devices[d].position = device->device.position;
				h2_object_loops.devices[d].changed_at = -10.0;
			}
			if (d < h2_object_loops.device_count)
			{
				if (h2_object_loops.devices[d].position != device->device.position)
				{
					if (object_loops_log() && h2_sound_globals.time - h2_object_loops.devices[d].changed_at > 1.0)
						platform_log("h2 objloop: %s %08lx moves (%.2f -> %.2f) at %.1f s, %.1f away", kind->short_name, (unsigned long)iterator.index,
							h2_object_loops.devices[d].position, device->device.position, h2_sound_globals.time, distance);
					h2_object_loops.devices[d].position = device->device.position;
					h2_object_loops.devices[d].changed_at = h2_sound_globals.time;
				}
				moving = h2_sound_globals.time - h2_object_loops.devices[d].changed_at < 0.25;
			}
			moving = moving || device->device.position_velocity != 0.f;
		}
		for (s = kind->first; s < kind->first + kind->count; s++)
		{
			struct object_loop_sound const *sound = &h2_object_loops.sounds[s];
			struct object_loop_voice *v = NULL, *free_voice = NULL;
			struct sound_definition const *d;
			boolean wanted;
			short scale;
			long n;

			if (sound->vessel == NONE)
				continue;
			for (n = 0; n < OBJECT_LOOP_VOICES; n++)
			{
				struct object_loop_voice *w = &h2_object_loops.voices[n];

				if (w->used && w->object_index == iterator.index && w->sound == (short)s)
					v = w;
				else if (!w->used && !free_voice)
					free_voice = w;
			}
			d = sound_definition_get(h2_sound_globals.vessels[sound->vessel].tag_index);
			/* (started on range whatever its scale - Halo 2's loop plays on, at
			its scale function's gain: a still door's silent -; the impulse
			started again at once when the scale changes) */
			scale = sound->when == _object_loop_always || (sound->when == _object_loop_moving && moving) ||
				(sound->when == _object_loop_powered && powered) ? 1 : 0;
			wanted = distance <= sound_maximum_distance(d) + (v ? 1.f : 0.f);
			if (v)
				v->seen = TRUE;
			if (!wanted)
			{
				if (v)
					object_loop_voice_stop(v, "out of range");
				continue;
			}
			if (v && v->scale != scale)
			{
				if (v->sound_index != NONE)
					sound_stop_impulse(v->sound_index);
				v->sound_index = NONE;
				v->scale = scale;
				v->next_time = h2_sound_globals.time;
				if (object_loops_log())
					platform_log("h2 objloop: %s on %08lx scale %d at %.1f s", sound->name, (unsigned long)iterator.index, (int)scale,
						h2_sound_globals.time);
			}
			if (!v)
			{
				if (!free_voice)
					continue;
				v = free_voice;
				memset(v, 0, sizeof(*v));
				v->used = TRUE;
				v->seen = TRUE;
				v->object_index = iterator.index;
				v->sound = (short)s;
				v->sound_index = NONE;
				v->next_time = h2_sound_globals.time;
				v->scale = scale;
				h2_object_loops.starts++;
				if (object_loops_log())
					platform_log("h2 objloop: start %s on %08lx (%s) at %.1f s, %.1f away (max %.1f), scale %d", sound->name, (unsigned long)iterator.index,
						kind->short_name, h2_sound_globals.time, distance, sound_maximum_distance(d), (int)scale);
			}
			if (h2_sound_globals.time >= v->next_time)
			{
				double length = object_loop_fire(v);

				v->next_time = h2_sound_globals.time + (length > 0.0 ? length - 0.04 : 0.3);
			}
		}
	}
	for (i = 0; i < OBJECT_LOOP_VOICES; i++)
	{
		if (h2_object_loops.voices[i].used && !h2_object_loops.voices[i].seen)
			object_loop_voice_stop(&h2_object_loops.voices[i], "deleted");
	}
}

static long emitter_plans_read(struct h2_cache const *cache, struct emitter_plan *plans, long maximum, boolean dump)
{
	struct h2_cache_tag scenario;
	long count = 0, n, i;
	unsigned long elements, palette;
	long palette_count;

	if (!h2_cache_tag_get(cache, h2_cache_scenario_tag(cache), &scenario))
		return 0;
	/* the sound scenery: placements (0x50 each: the object placement's 0x34 -
	position at +8 -, then the volume type at 0x34, the height at 0x38, the
	override distance bounds at 0x3C, the override cone angles at 0x44 and
	outer cone gain at 0x4C) of palette entries (a tag reference at +0) */
	if (h2_cache_block(cache, scenario.address + 0xE0, 0x28, &palette_count, &palette) &&
		h2_cache_block(cache, scenario.address + 0xD8, 0x50, &n, &elements))
	{
		for (i = 0; i < n && count < maximum - 8; i++)
		{
			unsigned char const *p = (unsigned char const *)h2_cache_at(cache, elements + 0x50UL * (unsigned long)i, 0x50);
			short palette_index;
			long lsnd;
			struct h2_cache_tag t;
			unsigned char const *bytes;
			unsigned char gathered[0x100 + 8 * 0x58 + 8 * 0x34];
			unsigned long o, scan_size;
			union { unsigned long bits; float value; } minimum, maximum_distance;
			struct lsnd_track tracks[4];
			long track_count;

			if (!p)
				continue;
			palette_index = (short)(p[0] | p[1] << 8);
			if (palette_index < 0 || palette_index >= palette_count)
				continue;
			lsnd = h2_cache_reference(cache, palette + 0x28UL * (unsigned long)palette_index);
			/* (the palette names a sound scenery object, whose sound is a looping sound) */
			if (lsnd != NONE && h2_cache_tag_get(cache, lsnd, &t) && t.group_tag == 'ssce')
			{
				long found[2];

				if (tag_references(cache, lsnd, 'lsnd', found, 1) < 1)
					continue;
				lsnd = found[0];
			}
			if (lsnd == NONE || !h2_cache_tag_get(cache, lsnd, &t) || !t.address || !t.size || t.size > 4096 ||
				!(bytes = (unsigned char const *)h2_cache_at(cache, t.address, t.size)))
			{
				continue;
			}
			/* (an Xbox map's looping sound is made again in MCC's layout -
			h2_xbox_tags.c -, its root apart from its tracks, 0x58 each at
			0x24, and its detail sounds, 0x34 each at 0x2C: those gathered
			after the root, as they lie in an MCC map's tag) */
			scan_size = t.size;
			if (t.size >= 0x34 && t.size <= 0x100 && setting("HALO_H2_SOUND_SCENERY_BLOCKS", 1))
			{
				static struct { unsigned long offset, size; } const blocks[] = { { 0x24, 0x58 }, { 0x2C, 0x34 } };
				int b;

				memcpy(gathered, bytes, t.size);
				for (b = 0; b < 2; b++)
				{
					long n;
					unsigned long elements;
					unsigned char const *q;

					if (h2_cache_block(cache, t.address + blocks[b].offset, blocks[b].size, &n, &elements) && n > 0 && n <= 8 &&
						(elements < t.address || elements >= t.address + t.size) &&
						scan_size + (unsigned long)n * blocks[b].size <= sizeof(gathered) &&
						(q = (unsigned char const *)h2_cache_at(cache, elements, (unsigned long)n * blocks[b].size)) != NULL)
					{
						memcpy(gathered + scan_size, q, (unsigned long)n * blocks[b].size);
						scan_size += (unsigned long)n * blocks[b].size;
					}
				}
				if (scan_size > t.size)
					bytes = gathered;
			}
			minimum.bits = (unsigned long)p[0x3C] | (unsigned long)p[0x3D] << 8 | (unsigned long)p[0x3E] << 16 | (unsigned long)p[0x3F] << 24;
			maximum_distance.bits = (unsigned long)p[0x40] | (unsigned long)p[0x41] << 8 | (unsigned long)p[0x42] << 16 |
				(unsigned long)p[0x43] << 24;
			if (!(minimum.value > 0.f && maximum_distance.value > minimum.value && maximum_distance.value < 1000.f))
				minimum.value = maximum_distance.value = 0.f;
			track_count = lsnd_tracks_read(cache, lsnd, tracks, 4);
			for (o = 0; o + 16 <= scan_size; o += 4)
			{
				unsigned long group = (unsigned long)bytes[o] | (unsigned long)bytes[o + 1] << 8 | (unsigned long)bytes[o + 2] << 16 |
					(unsigned long)bytes[o + 3] << 24;

				if (group == 'snd!')
				{
					unsigned long handle = (unsigned long)bytes[o + 4] | (unsigned long)bytes[o + 5] << 8 |
						(unsigned long)bytes[o + 6] << 16 | (unsigned long)bytes[o + 7] << 24;
					long snd = h2_cache_tag_from_handle(cache, handle);
					char const *name = snd != NONE ? h2_cache_tag_name(cache, snd) : "";
					union { unsigned long bits; float value; } lo, hi;
					long k;
					boolean track = FALSE;

					if (strncmp(name, "sound\\", 6))
						continue;
					lo.bits = (unsigned long)bytes[o + 8] | (unsigned long)bytes[o + 9] << 8 | (unsigned long)bytes[o + 10] << 16 |
						(unsigned long)bytes[o + 11] << 24;
					hi.bits = (unsigned long)bytes[o + 12] | (unsigned long)bytes[o + 13] << 8 | (unsigned long)bytes[o + 14] << 16 |
						(unsigned long)bytes[o + 15] << 24;
					plan_clear(&plans[count]);
					/* (a track's loop, at the track's gain; else a detail, played at
					random times - a track's in, out and alternates are not played) */
					for (k = 0; k < track_count; k++)
					{
						if (tracks[k].sound == snd)
						{
							plans[count].gain_db = tracks[k].gain_db;
							track = TRUE;
						}
					}
					if (!track && strstr(name, "\\loop"))
						continue;
					snprintf(plans[count].name, sizeof(plans[count].name), "%s", name + 6);
					memcpy(&plans[count].position, p + 8, 12);
					plans[count].unspatialized = FALSE;
					plans[count].loop = track;
					plans[count].distance_minimum = minimum.value;
					plans[count].distance_maximum = maximum_distance.value;
					if (track)
					{
						plans[count].period_minimum = plans[count].period_maximum = 0;
					}
					else if (lo.value > 0.f && hi.value >= lo.value && hi.value < 600.f)
					{
						plans[count].period_minimum = lo.value;
						plans[count].period_maximum = hi.value;
					}
					else
					{
						plans[count].period_minimum = SCENERY_PERIOD_DEFAULT_MINIMUM;
						plans[count].period_maximum = SCENERY_PERIOD_DEFAULT_MAXIMUM;
					}
					count++;
					if (count >= maximum)
						return count;
				}
			}
		}
	}
	/* the scenery's and crates' attached looping sounds (an object's
	attachments of a looping sound: a gravity lift's hum, Coagulation's
	base) at its place: each one's tracks' loops at their gains */
	{
		static struct { unsigned long placements, size, palette; } const kinds[] =
		{
			{ 0x50, 0x5C, 0x58 },
			{ 0x328, 0x4C, 0x330 },
		};
		int k;

		for (k = 0; k < (int)(sizeof(kinds) / sizeof(kinds[0])) && !h2_sound_object_loops(); k++)
		{
			long kind_palette_count, kind_count;
			unsigned long kind_palette, placements;

			if (!h2_cache_block(cache, scenario.address + kinds[k].palette, 0x28, &kind_palette_count, &kind_palette) ||
				!h2_cache_block(cache, scenario.address + kinds[k].placements, kinds[k].size, &kind_count, &placements))
			{
				continue;
			}
			for (i = 0; i < kind_count && count < maximum; i++)
			{
				unsigned char const *p = (unsigned char const *)h2_cache_at(cache, placements + kinds[k].size * (unsigned long)i, 0x14);
				short palette_index;
				long object, loops[4], loop_count, l;

				if (!p)
					continue;
				palette_index = (short)(p[0] | p[1] << 8);
				if (palette_index < 0 || palette_index >= kind_palette_count ||
					(object = h2_cache_reference(cache, kind_palette + 0x28UL * (unsigned long)palette_index)) == NONE)
				{
					continue;
				}
				loop_count = tag_references(cache, object, 'lsnd', loops, 4);
				for (l = 0; l < loop_count && count < maximum; l++)
				{
					struct lsnd_track tracks[4];
					long track_count = lsnd_tracks_read(cache, loops[l], tracks, 4), t;

					for (t = 0; t < track_count && count < maximum; t++)
					{
						char const *name = h2_cache_tag_name(cache, tracks[t].sound);

						if (strncmp(name, "sound\\", 6))
							continue;
						plan_clear(&plans[count]);
						snprintf(plans[count].name, sizeof(plans[count].name), "%s", name + 6);
						memcpy(&plans[count].position, p + 8, 12);
						plans[count].loop = TRUE;
						plans[count].unspatialized = FALSE;
						plans[count].gain_db = tracks[t].gain_db;
						count++;
					}
				}
			}
		}
	}
	/* the machines (position at +8, palette index at +0; the palette's tag name says what it is) */
	{
		long machine_palette_count, machine_count;
		unsigned long machine_palette, machines;

		if (h2_cache_block(cache, scenario.address + 0xB0, 0x28, &machine_palette_count, &machine_palette) &&
			h2_cache_block(cache, scenario.address + 0xA8, 0x48, &machine_count, &machines))
		{
			for (i = 0; i < machine_count && count < maximum; i++)
			{
				unsigned char const *p = (unsigned char const *)h2_cache_at(cache, machines + 0x48UL * (unsigned long)i, 0x48);
				short palette_index;
				long object;
				long m;

				if (!p)
					continue;
				palette_index = (short)(p[0] | p[1] << 8);
				if (palette_index < 0 || palette_index >= machine_palette_count)
					continue;
				object = h2_cache_reference(cache, machine_palette + 0x28UL * (unsigned long)palette_index);
				if (object == NONE)
					continue;
				/* (a named machine's attached looping sounds that no function
				scales - Terminal's trains' passing sound, on the train the
				script makes and destroys: Halo 2 plays an object's attachments
				while it exists. Its tracks' loops, each with the track's gain;
				played on the object, h2_sounds_update. A multiplayer level's
				alone - its netgame flags -: the campaign's machines are left
				as they were) */
				{
					short name_index = (short)(p[2] | p[3] << 8);
					struct h2_cache_tag t;
					long attachment_count = 0, a, netgame_flags = 0;
					unsigned long attachments, flags;

					if (name_index >= 0 && h2_cache_block(cache, scenario.address + 0x118, 0x20, &netgame_flags, &flags) &&
						netgame_flags > 0 && h2_cache_tag_get(cache, object, &t) &&
						h2_cache_block(cache, t.address + 0x94, 0x18, &attachment_count, &attachments))
					{
						for (a = 0; a < attachment_count && count < maximum; a++)
						{
							unsigned long q = attachments + 0x18UL * (unsigned long)a;
							long lsnd = h2_cache_reference(cache, q);
							struct h2_cache_tag l;
							struct lsnd_track tracks[4];
							long track_count, t_index;

							if (lsnd == NONE || !h2_cache_tag_get(cache, lsnd, &l) || l.group_tag != 'lsnd' ||
								h2_cache_read32(cache, q + 0xC) || h2_cache_read32(cache, q + 0x10) || h2_cache_read32(cache, q + 0x14))
							{
								continue;
							}
							track_count = lsnd_tracks_read(cache, lsnd, tracks, 4);
							for (t_index = 0; t_index < track_count && count < maximum; t_index++)
							{
								char const *name = h2_cache_tag_name(cache, tracks[t_index].sound);

								if (strncmp(name, "sound\\", 6))
									continue;
								plan_clear(&plans[count]);
								snprintf(plans[count].name, sizeof(plans[count].name), "%s", name + 6);
								memcpy(&plans[count].position, p + 8, 12);
								plans[count].loop = TRUE;
								plans[count].unspatialized = FALSE;
								plans[count].follow_name = (short)(name_index + 1);
								plans[count].gain_db = tracks[t_index].gain_db;
								count++;
							}
						}
					}
				}
				for (m = 0; machine_loops[m].machine; m++)
				{
					if (strstr(h2_cache_tag_name(cache, object), machine_loops[m].machine))
					{
						char name[192];
						long snd;

						plan_clear(&plans[count]);
						snprintf(plans[count].name, sizeof(plans[count].name), "%s", machine_loops[m].loop);
						memcpy(&plans[count].position, p + 8, 12);
						plans[count].loop = TRUE;
						plans[count].unspatialized = FALSE;
						/* (at the gain of the looping sound of the map that plays it) */
						snprintf(name, sizeof(name), "sound\\%s", machine_loops[m].loop);
						snd = h2_cache_tag_find(cache, 'snd!', name);
						plans[count].gain_db = snd != NONE ? loop_gain_of_sound(cache, snd) : 0.f;
						count++;
						break;
					}
				}
			}
		}
	}
	if (dump)
	{
		for (i = 0; i < count; i++)
		{
			platform_log("h2 sound: emitter plan %ld: %s at %.1f %.1f %.1f %s, %.1f dB, distances %.1f-%.1f%s", i, plans[i].name,
				plans[i].position.x, plans[i].position.y, plans[i].position.z, plans[i].loop ? "loop" : "details", plans[i].gain_db,
				plans[i].distance_minimum, plans[i].distance_maximum, plans[i].distance_minimum > 0.f ? " (the placement's)" : " (the sound's)");
		}
	}
	return count;
}

/* a structure BSP's address in the cache, 0 if it cannot be read: MCC's
BSPs are tags; the Xbox's are each read from their own range of the map to
the same addresses (h2_cache_structure_load), so between begin and end the
readers load each in turn and the one selected before is selected again */
static long structure_bsps_begin(struct h2_cache *cache)
{
	return h2_map_source_has(cache, _h2_map_feature_bsps_as_tags) ? NONE : h2_cache_structure_selected(cache);
}

static unsigned long structure_bsp_address(struct h2_cache *cache, long index)
{
	struct h2_cache_tag t;
	long sbsp;

	if (!h2_map_source_has(cache, _h2_map_feature_bsps_as_tags))
	{
		unsigned long address = 0, lightmap;
		char why[H2_CACHE_WHY_SIZE];

		return h2_cache_structure_load(cache, index, &address, &lightmap, why, sizeof(why)) ? address : 0;
	}
	sbsp = h2_cache_structure_tag(cache, index);
	return sbsp != NONE && h2_cache_tag_get(cache, sbsp, &t) ? t.address : 0;
}

static void structure_bsps_end(struct h2_cache *cache, long selected)
{
	if (selected != NONE && !h2_map_source_has(cache, _h2_map_feature_bsps_as_tags))
	{
		unsigned long address, lightmap;
		char why[H2_CACHE_WHY_SIZE];

		h2_cache_structure_load(cache, selected, &address, &lightmap, why, sizeof(why));
	}
}

/* the looping sounds of the level: the scripts' (h2_scripts.c: the music,
a cutscene's foley, a horn) and, on a campaign level, the background sounds
its structure BSPs' clusters name (their palettes: an entry's name, then its
looping sound). A Halo 2 'lsnd' (MCC): its flags at 8, its tracks at 0x24
(0x58 each: flags at 4, gain (dB) at 8, fades in and out at 0xC and 0x10, then
its sounds' references - in 0x14, loop 0x1C, out 0x24, alt loop 0x2C, alt out
0x34, alt trans in 0x40, alt trans out 0x48). The sounds the tracks play go
to `music_names` (the maps' names, each once). HALO_H2_MUSIC_DUMP=1 logs
them. */
long h2_scripts_looping_sound_names(char const **names, long maximum);

static long music_name_index(char (*music_names)[160], long *music_count, char const *name)
{
	long i;

	for (i = 0; i < *music_count; i++)
	{
		if (!strcmp(music_names[i], name))
			return i;
	}
	if (*music_count >= MAXIMUM_MUSIC_SOUNDS)
		return NONE;
	snprintf(music_names[*music_count], 160, "%s", name);
	return (*music_count)++;
}

static boolean loop_plan_read(
	struct h2_caches const *caches,
	long which,
	long tag_index,
	struct loop_plan *plan,
	char (*music_names)[160],
	long *music_count,
	boolean dump)
{
	static unsigned long const sound_offsets[NUMBER_OF_LOOP_SOUNDS] = { 0x14, 0x1C, 0x24, 0x2C, 0x34, 0x40 };
	struct h2_cache *cache = caches->cache[which];
	struct h2_cache_tag t;
	long count, k, sounds = 0;
	unsigned long tracks;

	if (!h2_cache_tag_get(cache, tag_index, &t) || t.group_tag != 'lsnd' || t.size < 0x2C ||
		!h2_cache_block(cache, t.address + 0x24, 0x58, &count, &tracks))
	{
		return FALSE;
	}
	plan->flags = h2_cache_read32(cache, t.address + 8);
	plan->track_count = 0;
	for (k = 0; k < count && plan->track_count < LOOP_TRACKS; k++)
	{
		unsigned long e = tracks + 0x58UL * (unsigned long)k;
		union { unsigned long bits; float value; } gain, fade_in, fade_out;
		long q;

		gain.bits = h2_cache_read32(cache, e + 8);
		fade_in.bits = h2_cache_read32(cache, e + 0xC);
		fade_out.bits = h2_cache_read32(cache, e + 0x10);
		plan->tracks[plan->track_count].flags = h2_cache_read32(cache, e + 4);
		plan->tracks[plan->track_count].gain_db = gain.value > -60.f && gain.value < 12.f ? gain.value : 0.f;
		plan->tracks[plan->track_count].fade_in = fade_in.value >= 0.f && fade_in.value < 60.f ? fade_in.value : 0.f;
		plan->tracks[plan->track_count].fade_out = fade_out.value >= 0.f && fade_out.value < 60.f ? fade_out.value : 0.f;
		for (q = 0; q < NUMBER_OF_LOOP_SOUNDS; q++)
		{
			long snd = h2_cache_reference(cache, e + sound_offsets[q]);
			char const *name = snd != NONE ? h2_cache_tag_name(cache, snd) : "";

			plan->tracks[plan->track_count].sounds[q] = NONE;
			if (!strncmp(name, "sound\\", 6))
			{
				plan->tracks[plan->track_count].sounds[q] = (short)music_name_index(music_names, music_count, name + 6);
				sounds += plan->tracks[plan->track_count].sounds[q] != NONE;
			}
		}
		if (dump)
		{
			platform_log("h2 music: %s track %ld: flags %lx, gain %.1f dB, fades %.1f %.1f s: in %s, loop %s, out %s, alt loop %s, "
				"alt out %s, alt in %s", plan->name, k, plan->tracks[plan->track_count].flags, plan->tracks[plan->track_count].gain_db,
				plan->tracks[plan->track_count].fade_in, plan->tracks[plan->track_count].fade_out,
				plan->tracks[plan->track_count].sounds[0] != NONE ? music_names[plan->tracks[plan->track_count].sounds[0]] : "-",
				plan->tracks[plan->track_count].sounds[1] != NONE ? music_names[plan->tracks[plan->track_count].sounds[1]] : "-",
				plan->tracks[plan->track_count].sounds[2] != NONE ? music_names[plan->tracks[plan->track_count].sounds[2]] : "-",
				plan->tracks[plan->track_count].sounds[3] != NONE ? music_names[plan->tracks[plan->track_count].sounds[3]] : "-",
				plan->tracks[plan->track_count].sounds[4] != NONE ? music_names[plan->tracks[plan->track_count].sounds[4]] : "-",
				plan->tracks[plan->track_count].sounds[5] != NONE ? music_names[plan->tracks[plan->track_count].sounds[5]] : "-");
		}
		plan->track_count++;
	}
	return sounds > 0;
}

static long loop_plans_read(
	struct h2_caches const *caches,
	struct loop_plan *plans,
	char (*music_names)[160],
	long *music_count,
	boolean dump)
{
	char const *names[MAXIMUM_LOOPS];
	long n = h2_scripts_looping_sound_names(names, MAXIMUM_LOOPS), i, count = 0;
	struct scenario const *scenario = NULL;
	boolean main_menu = FALSE;

	/* (the level's scenario tag: the scenario is not the game's yet) */
	{
		struct tag_iterator iterator;
		long scenario_index;

		tag_iterator_new(&iterator, SCENARIO_TAG);
		scenario_index = tag_iterator_next(&iterator);
		if (scenario_index != NONE)
		{
			scenario = (struct scenario const *)tag_get(SCENARIO_TAG, scenario_index);
			main_menu = !strcmp(tag_get_name(scenario_index), "h2\\mainmenu");
		}
	}

	*music_count = 0;
	/* (the dump: the scripts named for the music, to wake one in a test) */
	if (dump && scenario)
	{
		for (i = 0; i < scenario->hs_scripts.count; i++)
		{
			struct hs_script const *script = TAG_BLOCK_GET_ELEMENT(&scenario->hs_scripts, i, struct hs_script);

			if (strstr(script->name, "music") || strstr(script->name, "score") || strstr(script->name, "foley"))
				platform_log("h2 music: script %.32s", script->name);
		}
	}
	for (i = 0; i < n && count < MAXIMUM_LOOPS; i++)
	{
		long which, tag_index = NONE;

		for (which = 0; which < 2 && tag_index == NONE; which++)
			tag_index = caches->cache[which] ? h2_cache_tag_find(caches->cache[which], 'lsnd', names[i]) : NONE;
		memset(&plans[count], 0, sizeof(plans[count]));
		snprintf(plans[count].name, sizeof(plans[count].name), "%s", names[i]);
		if (tag_index != NONE && loop_plan_read(caches, which - 1, tag_index, &plans[count], music_names, music_count, dump))
			count++;
		else if (dump)
			platform_log("h2 music: the scripts' looping sound %s is not in the maps", names[i]);
	}
	/* the main menu's music: its looping sound (in, then its loop again
	and again) made one of the level's, so that the loop follows the in with
	no gap, at its track's gain, as the music it is (h2_menu.c starts it) */
	h2_sound_globals.menu_music[0] = 0;
	if (main_menu && count < MAXIMUM_LOOPS &&
		setting("HALO_H2_MENU_MUSIC_LOOP", 1))
	{
		long which;

		for (which = 0; which < 2 && !h2_sound_globals.menu_music[0]; which++)
		{
			struct h2_cache *cache = caches->cache[which];
			long k, tag_count = cache ? h2_cache_tag_count(cache) : 0;

			for (k = 0; k < tag_count; k++)
			{
				struct h2_cache_tag t;

				if (!h2_cache_tag_get(cache, k, &t) || t.group_tag != 'lsnd' || !strstr(h2_cache_tag_name(cache, k), "main_menu_music"))
					continue;
				memset(&plans[count], 0, sizeof(plans[count]));
				snprintf(plans[count].name, sizeof(plans[count].name), "%s", h2_cache_tag_name(cache, k));
				if (loop_plan_read(caches, which, k, &plans[count], music_names, music_count, dump))
				{
					snprintf(h2_sound_globals.menu_music, sizeof(h2_sound_globals.menu_music), "%s", plans[count].name);
					count++;
				}
				break;
			}
		}
	}
	/* the clusters' background sounds (the level's ambience bed: Zanzibar's
	"zanzibar ambience" and "ocean waves", each the looping sound its palette
	entry names, at its tracks' gains - Halo 2 plays the listener's cluster's,
	as this engine does) */
	if (scenario && caches->cache[0] && !setting("HALO_H2_NO_BACKGROUND_SOUNDS", 0))
	{
		struct h2_cache *cache = caches->cache[0];
		long bsp_count = h2_cache_structure_count(cache), b;
		long selected = structure_bsps_begin(cache);

		for (b = 0; b < bsp_count; b++)
		{
			long palette_count, k;
			unsigned long palette, sbsp_address = structure_bsp_address(cache, b);

			if (!sbsp_address || !h2_cache_block(cache, sbsp_address + 0xD4, 0x64, &palette_count, &palette))
			{
				if (dump)
					platform_log("h2 music: structure BSP %ld: no background sound palette read", b);
				continue;
			}
			for (k = 0; k < palette_count && count < MAXIMUM_LOOPS; k++)
			{
				unsigned long e = palette + 0x64UL * (unsigned long)k;
				char const *entry_name = (char const *)h2_cache_at(cache, e, 32);
				long lsnd = h2_cache_reference(cache, e + 0x20), j;
				char const *lsnd_name = lsnd != NONE ? h2_cache_tag_name(cache, lsnd) : "";
				char palette_name[32];

				if (!entry_name || lsnd == NONE)
					continue;
				memcpy(palette_name, entry_name, 32);
				palette_name[31] = 0;
				/* (one looping sound a name: the BSPs share their entries) */
				for (j = 0; j < count && !(plans[j].palette && !strcmp(plans[j].palette_name, palette_name)); j++)
					;
				if (j < count)
					continue;
				memset(&plans[count], 0, sizeof(plans[count]));
				/* (the entry's scale: its interior scale, where its scale flags
				(0x48) say so (bit 0), as "zanzibar ambience inside" plays
				the outside's sound at 0.4; one looping sound tag a scale) */
				{
					unsigned long flags = h2_cache_read32(cache, e + 0x48);
					union { unsigned long bits; float value; } interior;

					interior.bits = h2_cache_read32(cache, e + 0x4C);
					plans[count].scale = (flags & 1) && interior.value >= 0.f && interior.value < 1.f ? interior.value : 1.f;
				}
				if (plans[count].scale != 1.f)
					snprintf(plans[count].name, sizeof(plans[count].name), "%s@%.2f", lsnd_name, plans[count].scale);
				else
					snprintf(plans[count].name, sizeof(plans[count].name), "%s", lsnd_name);
				memcpy(plans[count].palette_name, palette_name, 32);
				plans[count].palette = TRUE;
				if (loop_plan_read(caches, 0, lsnd, &plans[count], music_names, music_count, dump))
				{
					if (dump)
					{
						platform_log("h2 music: structure BSP %ld background sound \"%s\": %s at scale %.2f", b, palette_name, lsnd_name,
							plans[count].scale);
					}
					count++;
				}
			}
		}
		structure_bsps_end(cache, selected);
	}
	return count;
}

/* Halo 2's sound class as this engine's (the same numbers but for the
classes Halo 1 did not have: a cutscene's music is music, the rest the
scripts' effects) */
static short sound_class_from_halo2(int h2_class)
{
	if (h2_class == 38)
		return _sound_class_music;
	if (h2_class <= 35 || h2_class == 39 || (h2_class >= 44 && h2_class <= 47))
		return (short)h2_class;
	return _sound_class_scripted_other;
}

/* the vessel (a music sound tag) carrying a Halo 2 sound, NONE if none */
static long music_vessel(char const *name)
{
	long v;

	for (v = 0; v < h2_sound_globals.vessel_count; v++)
	{
		if (!strcmp(h2_sound_globals.vessels[v].name, name))
			return h2_sound_globals.vessels[v].tag_index;
	}
	return NONE;
}

/* a cluster background sound's palette entry name given its looping sound:
the structure BSP loaded is given it as it loads (palette_update) */
static long loop_palette_give(char const *palette_name, long tag_index)
{
	struct palette_loop *p;

	if (h2_sound_globals.palette_loop_count >= MAXIMUM_LOOPS)
		return 0;
	p = &h2_sound_globals.palette_loops[h2_sound_globals.palette_loop_count++];
	memcpy(p->name, palette_name, sizeof(p->name));
	p->name[sizeof(p->name) - 1] = 0;
	p->tag_index = tag_index;
	return 1;
}

/* (every frame) the structure BSP loaded: its background sound palette's
entries given the looping sounds of their names, which this engine plays as
the listener's cluster names them (game_sound.c, scenario.c) - a BSP's tag
data is read again as it is switched to, so it is looked at each time */
static void palette_update(void)
{
	struct structure_bsp *bsp;
	long e;

	if ((!h2_sound_globals.palette_loop_count && !h2_sound_globals.palette_environment_count) ||
		global_structure_bsp_tag_index_get() == NONE || !(bsp = global_structure_bsp_get()))
	{
		return;
	}
	for (e = 0; e < bsp->sound_environment_palette.count; e++)
	{
		struct structure_sound_environment_palette_entry *entry =
			TAG_BLOCK_GET_ELEMENT(&bsp->sound_environment_palette, e, struct structure_sound_environment_palette_entry);
		long k;

		if (entry->sound_environment.index != NONE)
			continue;
		for (k = 0; k < h2_sound_globals.palette_environment_count; k++)
		{
			if (!strncmp((char const *)entry->unused0, h2_sound_globals.palette_environments[k].name, 31))
			{
				entry->sound_environment.group_tag = SOUND_ENVIRONMENT_TAG;
				entry->sound_environment.name = H2_XA(tag_get_name(h2_sound_globals.palette_environments[k].tag_index));
				entry->sound_environment.name_length = (long)strlen(H2_XP(entry->sound_environment.name));
				entry->sound_environment.index = h2_sound_globals.palette_environments[k].tag_index;
				if (setting("HALO_H2_MUSIC_DUMP", 0))
					platform_log("h2 sound: sound environment \"%.31s\" of %s is %s", h2_sound_globals.palette_environments[k].name,
						tag_get_name(global_structure_bsp_tag_index_get()), tag_get_name(entry->sound_environment.index));
				break;
			}
		}
	}
	for (e = 0; e < bsp->background_sound_palette.count; e++)
	{
		struct structure_background_sound_palette_entry *entry =
			TAG_BLOCK_GET_ELEMENT(&bsp->background_sound_palette, e, struct structure_background_sound_palette_entry);
		long k;

		if (entry->background_sound.index != NONE)
			continue;
		for (k = 0; k < h2_sound_globals.palette_loop_count; k++)
		{
			if (!strncmp((char const *)entry->unused0, h2_sound_globals.palette_loops[k].name, 31))
			{
				entry->background_sound.group_tag = LOOPING_SOUND_DEFINITION_TAG;
				entry->background_sound.name = H2_XA(tag_get_name(h2_sound_globals.palette_loops[k].tag_index));
				entry->background_sound.name_length = (long)strlen(H2_XP(entry->background_sound.name));
				entry->background_sound.index = h2_sound_globals.palette_loops[k].tag_index;
				if (setting("HALO_H2_MUSIC_DUMP", 0))
					platform_log("h2 sound: background sound \"%.31s\" of %s is %s", h2_sound_globals.palette_loops[k].name,
						tag_get_name(global_structure_bsp_tag_index_get()), tag_get_name(entry->background_sound.index));
				break;
			}
		}
	}
}

static void loop_reference(struct tag_reference *reference, long tag_index)
{
	reference->group_tag = tag_index != NONE ? SOUND_DEFINITION_TAG : 0;
	reference->name = tag_index != NONE ? H2_XA(tag_get_name(tag_index)) : XBOX_NULL;
	reference->name_length = reference->name ? (long)strlen(H2_XP(reference->name)) : 0;
	reference->index = tag_index;
}

/* the structure BSPs' sound environment palettes (0xDC of a Halo 2 sbsp,
0x48 an entry: its name, its reverb's reference at 0x20): each entry's name
given one of the level's sound environment tags (H2_SOUND_ENVIRONMENT_NAME),
which is given Halo 2's reverb - the same I3DL2 fields as this engine's
(priority, room intensity and its HF, rolloff, decay time and HF ratio,
reflections and reverb intensities and delays, diffusion, density, HF
reference). This engine plays a cluster's background sound only where its
sound environment is one (scenario_get_sound_environment), and sets the
reverb for the platform (the PC's SDL mixer renders none). Returns the
entries given */
static long environments_make(struct h2_caches const *caches, boolean dump)
{
	struct h2_cache *cache = caches->cache[0];
	long bsp_count, b, given = 0, made = 0, selected;
	long sources[H2_SOUND_ENVIRONMENT_TAGS];
	long tags[H2_SOUND_ENVIRONMENT_TAGS];

	if (!cache)
		return 0;
	bsp_count = h2_cache_structure_count(cache);
	selected = structure_bsps_begin(cache);
	for (b = 0; b < bsp_count; b++)
	{
		long palette_count, k;
		unsigned long palette, sbsp_address = structure_bsp_address(cache, b);

		if (!sbsp_address || !h2_cache_block(cache, sbsp_address + 0xDC, 0x48, &palette_count, &palette))
			continue;
		for (k = 0; k < palette_count && h2_sound_globals.palette_environment_count < MAXIMUM_LOOPS; k++)
		{
			unsigned long e = palette + 0x48UL * (unsigned long)k;
			char const *entry_name = (char const *)h2_cache_at(cache, e, 32);
			long snde = h2_cache_reference(cache, e + 0x20), j, m;
			struct h2_cache_tag source;
			char palette_name[32];

			if (!entry_name || snde == NONE || !h2_cache_tag_get(cache, snde, &source) || source.group_tag != 'snde' || !source.address)
			{
				if (dump)
				{
					platform_log("h2 sound: sound environment palette entry \"%.31s\": its reverb (tag %ld, group %08lx, address %08lx) not read",
						entry_name ? entry_name : "", snde, snde != NONE && h2_cache_tag_get(cache, snde, &source) ? source.group_tag : 0UL,
						snde != NONE && h2_cache_tag_get(cache, snde, &source) ? source.address : 0UL);
				}
				continue;
			}
			memcpy(palette_name, entry_name, 32);
			palette_name[31] = 0;
			for (j = 0; j < h2_sound_globals.palette_environment_count && strcmp(h2_sound_globals.palette_environments[j].name, palette_name); j++)
				;
			if (j < h2_sound_globals.palette_environment_count)
				continue;
			/* (one tag a reverb) */
			for (m = 0; m < made && sources[m] != snde; m++)
				;
			if (m >= made)
			{
				char name[64];
				long tag_index;
				struct sound_environment_definition *definition;
				unsigned char const *p;
				long at;

				if (made >= H2_SOUND_ENVIRONMENT_TAGS)
					continue;
				snprintf(name, sizeof(name), H2_SOUND_ENVIRONMENT_NAME, made);
				tag_index = tag_loaded(SOUND_ENVIRONMENT_TAG, name);
				if (tag_index == NONE || !(definition = (struct sound_environment_definition *)tag_get(SOUND_ENVIRONMENT_TAG, tag_index)))
					break;
				/* (Halo 2's fields from its priority on - its first four
				bytes this engine's unknown, or none: the layout whose decay
				time and room intensity are in their ranges) */
				p = (unsigned char const *)h2_cache_at(cache, source.address, 0x40);
				for (at = 4; p && at >= 0; at -= 4)
				{
					union { unsigned long bits; float value; } room, decay;

					room.bits = (unsigned long)p[at + 4] | (unsigned long)p[at + 5] << 8 | (unsigned long)p[at + 6] << 16 | (unsigned long)p[at + 7] << 24;
					decay.bits = (unsigned long)p[at + 16] | (unsigned long)p[at + 17] << 8 | (unsigned long)p[at + 18] << 16 |
						(unsigned long)p[at + 19] << 24;
					if (room.value <= 0.f && room.value >= -100.f && decay.value >= 0.1f && decay.value <= 20.f)
					{
						definition->priority = (short)(p[at] | p[at + 1] << 8);
						memcpy(&definition->room_intensity, p + at + 4, 12 * sizeof(real));
						/* (Halo 2's intensities are decibels, the I3DL2 levels
						themselves; this engine's are gains of at most 1, its
						DirectSound layer taking 1 as each level's top: the
						room's 0 dB, the reflections' +10 dB and the reverb's
						+20 dB) */
						definition->room_intensity = db_to_gain(definition->room_intensity > 0.f ? 0.f : definition->room_intensity);
						definition->room_intensity_hf = db_to_gain(definition->room_intensity_hf > 0.f ? 0.f : definition->room_intensity_hf);
						definition->reflections_intensity = db_to_gain(
							(definition->reflections_intensity > 10.f ? 10.f : definition->reflections_intensity) - 10.f);
						definition->reverb_intensity = db_to_gain(
							(definition->reverb_intensity > 20.f ? 20.f : definition->reverb_intensity) - 20.f);
						break;
					}
				}
				if (dump)
				{
					platform_log("h2 sound: sound environment %s is %s: priority %d, room %.3f/%.3f, rolloff %.2f, decay %.2f s (HF %.2f), "
						"reflections %.4f at %.3f s, reverb %.3f at %.3f s, diffusion %.2f, density %.2f, HF %.0f Hz%s (gains of Halo 2's decibels)", name,
						h2_cache_tag_name(cache, snde), (int)definition->priority, definition->room_intensity, definition->room_intensity_hf,
						definition->room_rolloff, definition->decay_time, definition->decay_hf_ratio, definition->reflections_intensity,
						definition->reflections_delay, definition->reverb_intensity, definition->reverb_delay, definition->diffusion,
						definition->density, definition->hf_reference, at < 0 ? " (no layout fit: left empty)" : "");
				}
				sources[made] = snde;
				tags[made] = tag_index;
				made++;
			}
			memcpy(h2_sound_globals.palette_environments[h2_sound_globals.palette_environment_count].name, palette_name, 32);
			h2_sound_globals.palette_environments[h2_sound_globals.palette_environment_count].tag_index = tags[m];
			h2_sound_globals.palette_environment_count++;
			given++;
		}
	}
	structure_bsps_end(cache, selected);
	if (given)
		platform_log("h2 sound: %ld sound environment palette entries given %ld reverbs of Halo 2's", given, made);
	return given;
}

/* the plans made the level's looping sound tags (H2_SOUND_LOOP_NAME): Halo
2's flags (deafening, not a loop, stops the music: this engine's three), each
track's in, loop, out, alternate loop and out, gain, fades and their flags
(Halo 2's fade in at start, fade out at stop and crossfade to the alternate
loop, this engine's three); its alternate in is not played (this engine's tracks have none). A
cluster's background sound is given to the palette entries of that name in
every structure BSP of the level, which this engine then plays as the
listener's cluster names it (game_sound.c) */
static void loops_make(
	struct loop_plan const *plans,
	long plan_count,
	char (*music_names)[160],
	struct looping_sound_track *tracks,
	boolean dump)
{
	long p, palettes = 0;

	for (p = 0; p < plan_count && h2_sound_globals.loop_count < MAXIMUM_LOOPS; p++)
	{
		struct loop_plan const *plan = &plans[p];
		char name[64];
		long tag_index, k, carried = 0;
		struct looping_sound_definition *definition;
		struct looping_sound_track *own = tracks + h2_sound_globals.loop_count * LOOP_TRACKS;
		real distance = 0.f;

		/* (the same looping sound again - palette entries of several names
		sharing one: the tag made for it) */
		for (k = 0; k < h2_sound_globals.loop_count && strcmp(h2_sound_globals.loops[k].name, plan->name); k++)
			;
		if (k < h2_sound_globals.loop_count)
		{
			if (plan->palette)
				palettes += loop_palette_give(plan->palette_name, h2_sound_globals.loops[k].tag_index);
			continue;
		}
		snprintf(name, sizeof(name), H2_SOUND_LOOP_NAME, h2_sound_globals.loop_count);
		tag_index = tag_loaded(LOOPING_SOUND_DEFINITION_TAG, name);
		if (tag_index == NONE || !(definition = (struct looping_sound_definition *)tag_get(LOOPING_SOUND_DEFINITION_TAG, tag_index)))
			break;
		memset(own, 0, LOOP_TRACKS * sizeof(*own));
		for (k = 0; k < plan->track_count; k++)
		{
			struct looping_sound_track *track = &own[k];
			long sounds[NUMBER_OF_LOOP_SOUNDS], q;

			for (q = 0; q < NUMBER_OF_LOOP_SOUNDS; q++)
			{
				sounds[q] = plan->tracks[k].sounds[q] != NONE ? music_vessel(music_names[plan->tracks[k].sounds[q]]) : NONE;
				carried += sounds[q] != NONE;
				/* (the main menu's music is music: audio.music_volume sets it) */
				if (sounds[q] != NONE && !strcmp(plan->name, h2_sound_globals.menu_music))
					sound_definition_get(sounds[q])->sound_class = _sound_class_music;
				if (sounds[q] != NONE && sound_definition_get(sounds[q])->maximum_distance > distance)
					distance = sound_definition_get(sounds[q])->maximum_distance;
			}
			/* (Halo 2's bits as this engine's: 0 fade in at start, 1 fade out at stop, 2 crossfade to the alternate loop) */
			track->flags = plan->tracks[k].flags & 7;
			track->gain = db_to_gain(plan->tracks[k].gain_db);
			/* (a palette entry's scale, which this engine's background sound
			has not (it starts at 1): the loop sound's gain at it over its
			gain at 1, in the track's gain - rule 1 above: the scale picks between
			the sound's gain bounds) */
			if (plan->palette && plan->scale != 1.f && sounds[_loop_loop] != NONE)
			{
				struct sound_definition const *loop_sound = sound_definition_get(sounds[_loop_loop]);
				real at_scale = (loop_sound->one_gain_modifier - loop_sound->zero_gain_modifier) * plan->scale + loop_sound->zero_gain_modifier;

				if (loop_sound->one_gain_modifier > 0.f)
					track->gain *= at_scale / loop_sound->one_gain_modifier;
			}
			if (track->gain > 1.f)
				track->gain = 1.f;
			track->fade_in_duration = plan->tracks[k].fade_in;
			track->fade_out_duration = plan->tracks[k].fade_out;
			loop_reference(&track->start_sound, sounds[_loop_in]);
			loop_reference(&track->loop_sound, sounds[_loop_loop]);
			loop_reference(&track->stop_sound, sounds[_loop_out]);
			loop_reference(&track->alternate_loop_sound, sounds[_loop_alternate_loop]);
			loop_reference(&track->alternate_stop_sound, sounds[_loop_alternate_out]);
		}
		if (!carried)
			continue;
		definition->flags = plan->flags & 7;
		definition->runtime_scripting_sound_index = NONE;
		definition->runtime_maximum_distance = distance > 0.f ? distance : 40.f;
		definition->tracks.count = plan->track_count;
		definition->tracks.address = XBOX_ADDRESS(own);
		definition->details.count = 0;
		definition->details.address = XBOX_NULL;
		snprintf(h2_sound_globals.loops[h2_sound_globals.loop_count].name, sizeof(h2_sound_globals.loops[0].name), "%s", plan->name);
		h2_sound_globals.loops[h2_sound_globals.loop_count].tag_index = tag_index;
		h2_sound_globals.loop_count++;
		if (dump)
			platform_log("h2 sound: looping sound %s is %s (%ld tracks, %ld sounds)", plan->name, name, plan->track_count, carried);
		if (plan->palette)
			palettes += loop_palette_give(plan->palette_name, tag_index);
	}
	platform_log("h2 sound: %ld looping sounds (the scripts' and the clusters' background sounds, %ld palette entries)",
		h2_sound_globals.loop_count, palettes);
}

/* ---------- public code */

/* (HALO_H2_SOUND_TABLES_DUMP) the loaded tables to a file, appended: the
arena (its words pointing into it written as offsets, marked), the vessels,
the emitters (their start times and objects left out), the loops and the
palettes, each struct's words pointing into the arena made offsets too */
static void sound_words_write(FILE *f, void const *data, unsigned long bytes)
{
	unsigned char const *p = (unsigned char const *)data;
	unsigned long base = (unsigned long)H2_XA(h2_sound_globals.arena), end = base + h2_sound_globals.arena_bytes, i;

	for (i = 0; i + 4 <= bytes; i += 4)
	{
		uint32_t word;

		memcpy(&word, p + i, 4);
		if (base && word >= base && word < end)
			word = 0xA0000000UL | (uint32_t)(word - base);
		fwrite(&word, 4, 1, f);
	}
	if (i < bytes)
		fwrite(p + i, 1, bytes - i, f);
}

static void sound_tables_dump(char const *path, char const *map_name)
{
	FILE *f = fopen(path, "ab");
	long i;

	if (!f)
		return;
	fprintf(f, "\n== %s: arena %lu bytes, %ld sources, %ld vessels, %ld emitters, %ld loops\n", map_name, h2_sound_globals.arena_bytes,
		h2_sound_globals.source_count, h2_sound_globals.vessel_count, h2_sound_globals.emitter_count, h2_sound_globals.loop_count);
	sound_words_write(f, h2_sound_globals.arena, h2_sound_globals.arena_bytes);
	sound_words_write(f, h2_sound_globals.vessels, sizeof(h2_sound_globals.vessels[0]) * (unsigned long)h2_sound_globals.vessel_count);
	for (i = 0; i < h2_sound_globals.emitter_count; i++)
	{
		struct emitter e = h2_sound_globals.emitters[i];

		e.next_time = 0.0;
		e.object_index = e.sound_index = NONE;
		sound_words_write(f, &e, sizeof(e));
	}
	sound_words_write(f, h2_sound_globals.loops, sizeof(h2_sound_globals.loops[0]) * (unsigned long)h2_sound_globals.loop_count);
	sound_words_write(f, h2_sound_globals.palette_loops, sizeof(h2_sound_globals.palette_loops[0]) * (unsigned long)h2_sound_globals.palette_loop_count);
	sound_words_write(f, h2_sound_globals.palette_environments,
		sizeof(h2_sound_globals.palette_environments[0]) * (unsigned long)h2_sound_globals.palette_environment_count);
	/* the level's sound tags as they are now: each's root, pitch ranges and
	permutations (their addresses the tag data's, alike two loads) */
	{
		struct tag_iterator iterator;
		long tag_index;

		tag_iterator_new(&iterator, SOUND_DEFINITION_TAG);
		while ((tag_index = tag_iterator_next(&iterator)) != NONE)
		{
			struct sound_definition d = *sound_definition_get(tag_index);
			long r, k;

			fprintf(f, "\n%s\n", tag_get_name(tag_index));
			sound_words_write(f, &d, sizeof(d));
			for (r = 0; r < sound_definition_get(tag_index)->pitch_ranges.count; r++)
			{
				struct sound_pitch_range pr = *TAG_BLOCK_GET_ELEMENT(&sound_definition_get(tag_index)->pitch_ranges, r, struct sound_pitch_range);
				struct sound_pitch_range const *live = TAG_BLOCK_GET_ELEMENT(&sound_definition_get(tag_index)->pitch_ranges, r,
					struct sound_pitch_range);

				sound_words_write(f, &pr, sizeof(pr));
				for (k = 0; k < live->permutations.count; k++)
				{
					struct sound_permutation pm = *TAG_BLOCK_GET_ELEMENT(&live->permutations, k, struct sound_permutation);

					sound_words_write(f, &pm, sizeof(pm));
				}
			}
		}
	}
	fclose(f);
	platform_log("h2 sound: %s: the tables written to %s", map_name, path);
}

/* ---------- the lengths of the scripts' sounds and the mission dialogue's lines

Halo 2's scripts time themselves on their sounds' lengths -
(sleep (sound_impulse_language_time line)), (sleep (ai_play_line ...)), a
command script's cs_play_line -, and Halo 2 knows every sound's length from
its tag (rule 3 above: the duration, in ticks). Here a sound no pool sound
carries has no tag of its own, so its length is kept from the load, while the
gestalt is open: each script sound's and each mission dialogue line's longest
permutation, in ticks (decoded bytes over 2 bytes a sample, the codec's
channels and rate). h2_sound_length_ticks gives it, -1 for a sound not
known */
enum { SOUND_LENGTHS_MAXIMUM = 4096 };
static struct
{
	unsigned long hash;
	short ticks;
} sound_lengths[SOUND_LENGTHS_MAXIMUM];
static long sound_length_count;

static unsigned long sound_name_hash(char const *name)
{
	unsigned long h = 2166136261UL;

	for (; *name; name++)
	{
		unsigned char c = (unsigned char)*name;

		if (c >= 'A' && c <= 'Z')
			c = (unsigned char)(c - 'A' + 'a');
		h = (h ^ c) * 16777619UL;
	}
	return h;
}

static void sound_length_add(struct h2_caches const *caches, struct sound_name const *sound_names, long sound_name_count, char const *h2_name)
{
	char name[NAME_BYTES];
	long which, r, i;
	struct h2_cache_tag tag;
	struct h2_snd snd;
	unsigned long hash;
	double longest = 0.0;
	int channels;
	long rate;

	if (!h2_name || !*h2_name || sound_length_count >= SOUND_LENGTHS_MAXIMUM)
		return;
	hash = sound_name_hash(bare(h2_name));
	for (i = 0; i < sound_length_count; i++)
	{
		if (sound_lengths[i].hash == hash)
			return;
	}
	snprintf(name, sizeof(name), "sound\\%s", bare(h2_name));
	if (!h2_sound_find(sound_names, sound_name_count, name, &which, &tag) || !caches->gestalt[which] ||
		!h2_gestalt_sound(caches->gestalt[which], tag.address, &snd) || snd.range_count < 1)
	{
		return;
	}
	channels = h2_gestalt_codec_channels(snd.codec);
	rate = h2_gestalt_codec_rate(snd.codec);
	if (!channels || !rate)
		return;
	for (r = 0; r < snd.range_count; r++)
	{
		struct h2_snd_range range;
		long k;

		if (!h2_gestalt_range(caches->gestalt[which], snd.first_range + r, &range))
			continue;
		for (k = 0; k < range.permutation_count; k++)
		{
			struct h2_snd_permutation permutation;
			double seconds;

			if (!h2_gestalt_permutation(caches->gestalt[which], range.first_permutation + k, 0, &permutation))
				continue;
			seconds = (double)permutation.decoded_bytes / (2.0 * channels * rate);
			if (seconds > longest)
				longest = seconds;
		}
	}
	if (longest <= 0.0)
		return;
	sound_lengths[sound_length_count].hash = hash;
	sound_lengths[sound_length_count].ticks = (short)MIN(longest * 30.0 + 0.5, 32000.0);
	sound_length_count++;
}

/* the mission dialogue's lines ('mdlg' tags of the level: each line's
variants' sounds) given their lengths */
static void sound_lengths_add_dialogue(struct h2_caches const *caches, struct sound_name const *sound_names, long sound_name_count)
{
	long tag, count;

	if (!caches->cache[0])
		return;
	count = h2_cache_tag_count(caches->cache[0]);
	for (tag = 0; tag < count; tag++)
	{
		struct h2_cache_tag t;
		long line_count, i;
		unsigned long lines;

		if (!h2_cache_tag_get(caches->cache[0], tag, &t) || t.group_tag != 'mdlg' ||
			!h2_cache_block(caches->cache[0], t.address, 0x10, &line_count, &lines) || line_count <= 0)
		{
			continue;
		}
		for (i = 0; i < line_count; i++)
		{
			long variant_count, v;
			unsigned long variants;

			if (!h2_cache_block(caches->cache[0], lines + 0x10 * i + 4, 0x10, &variant_count, &variants))
				continue;
			for (v = 0; v < variant_count; v++)
			{
				long sound = h2_cache_reference(caches->cache[0], variants + 0x10 * v + 4);

				if (sound != NONE)
					sound_length_add(caches, sound_names, sound_name_count, h2_cache_tag_name(caches->cache[0], sound));
			}
		}
	}
}

long h2_sound_length_ticks(
	char const *h2_name)
{
	unsigned long hash;
	long i;

	if (!h2_name || !*h2_name)
		return -1;
	hash = sound_name_hash(bare(h2_name));
	for (i = 0; i < sound_length_count; i++)
	{
		if (sound_lengths[i].hash == hash)
			return sound_lengths[i].ticks;
	}
	return -1;
}

void h2_sounds_map_loaded(
	char const *map_name)
{
	char const *directory = map_name ? h2_maps_directory_of(map_name) : cache_files_map_directory();
	char path[DAT_NAME_BYTES];
	struct h2_caches caches;
	struct pending_sound *pending = NULL;
	struct pending_permutation *pending_permutations = NULL;
	struct source *sources = NULL;
	struct h2_sound_codec_chunk *pool = NULL;
	struct candidate *candidates = NULL;
	struct sound_name *sound_names = NULL;
	struct row *rows = NULL;
	struct emitter_plan *plans = NULL;
	static char extra_rows[2048];
	long sound_name_count = 0;
	unsigned long long opened_at, named_at;
	long pending_count = 0, pending_permutation_count = 0, source_count = 0, pool_count = 0, range_total = 0;
	unsigned long long started = vita_host_time_us();
	long row_index, row_count = 0, dat;
	long applied = 0, missing_stand_in = 0, missing_h2 = 0, skipped_permutations = 0, auto_rows = 0;
	long silenced = 0;
	unsigned long arena_bytes, offset;
	char why[160];
	boolean dump = setting("HALO_H2_SOUND_DUMP", 0) != 0;
	long pool_tags[MAXIMUM_POOL];
	long pool_count_tags = 0, pool_next = 0, script_sounds_carried = 0;
	long plan_count = 0;
	struct loop_plan *loop_plans = NULL;
	char (*music_names)[160] = NULL;
	static char music_rows[MAXIMUM_MUSIC_SOUNDS][168];
	long music_tags[MAXIMUM_MUSIC_SOUNDS];
	long loop_plan_count = 0, music_count = 0, music_tag_count = 0, music_next = 0, music_carried = 0;
	struct looping_sound_track *loop_tracks = NULL;
	boolean sound_heap_begun = FALSE;

	if (h2_sound_globals.loaded || h2_sound_globals.arena)
		h2_sounds_unloaded();
	h2_sounds_released();
	memset(&caches, 0, sizeof(caches));
	if (!map_name || !directory || !setting("HALO_H2_SOUND", 1) || !config_boolean("audio.enabled") ||
		!h2_level_is_halo2_map(directory, map_name))
	{
		return;
	}
	if (dump)
		dump_stand_ins();
	h2_sound_globals.dat_reads = h2_sound_globals.dat_read_bytes = h2_sound_globals.plausible_checks = 0;
	h2_sound_globals.dat_read_us = 0;
	for (dat = 0; dat < DAT_COUNT; dat++)
	{
		FILE *file;

		snprintf(path, sizeof(path), "%s%s", h2_resource_directory(directory, dat_names[dat]), dat_names[dat]);
		file = fopen(path, "rb");
		{
			void h2_file_unbuffered(FILE *file);

			h2_file_unbuffered(file);
		}
		if (file)
		{
			fseek(file, 0, SEEK_END);
			h2_sound_globals.dat_sizes[dat] = (unsigned long)ftell(file);
			h2_sound_globals.dats[dat] = file;
			h2_sound_globals.dat_bytes += h2_sound_globals.dat_sizes[dat];
		}
	}
	/* (an Xbox map's sounds are in the maps: its chunks' files - the map
	itself, mainmenu.map, shared.map, single_player_shared.map - are the
	dats, by the two top bits of a chunk's pointer: h2_gestalt.c) */
	if (!h2_sound_globals.dats[0] && xbox_map_file(directory, map_name))
	{
		static char const *const xbox_files[] = { NULL, "mainmenu", "shared", "single_player_shared" };

		for (dat = 0; dat < (long)NUMBEROF(xbox_files); dat++)
		{
			FILE *file;

			snprintf(path, sizeof(path), "%s%s.map", directory, xbox_files[dat] ? xbox_files[dat] : map_name);
			file = fopen(path, "rb");
			if (file)
			{
				void h2_file_unbuffered(FILE *file);

				h2_file_unbuffered(file);
				fseek(file, 0, SEEK_END);
				h2_sound_globals.dat_sizes[dat] = (unsigned long)ftell(file);
				h2_sound_globals.dats[dat] = file;
			}
		}
		platform_log("h2 sound: %s is an Xbox map: its sounds read from it, mainmenu.map, shared.map and single_player_shared.map (%s%s%s)",
			map_name, h2_sound_globals.dats[1] ? "" : "no mainmenu.map ", h2_sound_globals.dats[2] ? "" : "no shared.map ",
			h2_sound_globals.dats[3] ? "" : "no single_player_shared.map");
	}
	if (!h2_sound_globals.dats[0])
	{
		platform_log("h2 sound: %s%s is not beside the map; the level keeps its stand-in sounds", directory, dat_names[0]);
		goto done;
	}
	snprintf(h2_sound_globals.map_name, sizeof(h2_sound_globals.map_name), "%s", map_name);

	caches.cache[0] = h2_cache_open(directory, map_name, why, sizeof(why));
	if (!caches.cache[0])
	{
		platform_log("h2 sound: %s.map cannot be read: %s", map_name, why);
		goto done;
	}
	/* (the map's pieces in the memory window now, before shared.map opens:
	the load's kept open still held what the AI's step inflated - some 9 MB
	of 04a's, in the C heap when the window had no room - and the switch
	below let them go only after shared.map's open, which then found the C
	heap at its peak: the Vita's 04a after 03b, "out of memory", its sounds
	not found. The same pieces let go, earlier) */
	if (setting("HALO_H2_SOUND_WINDOW", H2_SOUND_SEGMENT_KB_DEFAULT != 0))
		h2_cache_segment_memory(caches.cache[0], h2_level_window_alloc, h2_level_window_free);
	caches.cache[1] = strcmp(map_name, "shared") ? h2_cache_open(directory, "shared", why, sizeof(why)) : NULL;
	if (!caches.cache[1] && strcmp(map_name, "shared"))
	{
		void platform_heap_usage(unsigned long *in_use, unsigned long *capacity);
		void platform_heap_census_log(const char *when);
		unsigned long in_use = 0, capacity = 0;

		platform_heap_usage(&in_use, &capacity);
		platform_log("h2 sound: shared.map cannot be read (its sounds, the weapons' and vehicles', are not found): %s "
			"(C heap %lu KB in use of %lu KB)", why, in_use >> 10, capacity >> 10);
		platform_heap_census_log("shared.map not opened");
	}
	/* (the Vita: the maps' inflated pieces kept to a budget, in the memory
	window - kept whole, shared.map's sound tags and gestalt came to more than
	the 48 MB C heap had free with a level loaded (some 13 MB): past it each
	read failed and its sounds were "not found", 83 of them, the battle
	rifle's among them; HALO_H2_SOUND_SEGMENT_KB, HALO_H2_SOUND_WINDOW=0) */
	{
		long budget_kb = setting("HALO_H2_SOUND_SEGMENT_KB", H2_SOUND_SEGMENT_KB_DEFAULT);

		/* (the chunks the reads inflate kept whole for this load, in user RAM
		outside the C heap - the build's heap, opened for it -, and copied
		rather than inflated again when the budget's pieces were let go:
		Zanzibar's rows read 61 chunks, inflated 170 times in the 2 MB, each a
		long inflate on the Vita; h2_cache.c's make's keep) */
		if (budget_kb > 0 && setting("HALO_H2_SOUND_CHUNKS_KEPT", 1))
		{
			/* (the kept open's names' index made now, in the C heap: it
			outlives this load) */
			h2_cache_tag_find(caches.cache[0], 'snd!', "");
			/* (shared.map may not have opened - out of memory: the Vita's
			04a after 03b's whole finale - its sounds then "not found", no
			index made of no cache: h2_cache_tag_find read through NULL) */
			if (caches.cache[1])
				h2_cache_tag_find(caches.cache[1], 'snd!', "");
			if (!h2_build_heap_active())
			{
				h2_build_heap_begin();
				sound_heap_begun = TRUE;
				h2_cache_chunks_begin();
			}
		}
		/* (their pieces in the memory window when it has room, not the C heap) */
		if (setting("HALO_H2_SOUND_WINDOW", H2_SOUND_SEGMENT_KB_DEFAULT != 0))
		{
			h2_cache_segment_memory(caches.cache[0], h2_level_window_alloc, h2_level_window_free);
			h2_cache_segment_memory(caches.cache[1], h2_level_window_alloc, h2_level_window_free);
		}
		if (budget_kb > 0)
		{
			h2_cache_segment_budget(caches.cache[0], (unsigned long)budget_kb * 1024UL);
			h2_cache_segment_budget(caches.cache[1], (unsigned long)budget_kb * 1024UL);
		}
	}
	caches.gestalt[0] = h2_gestalt_open(caches.cache[0]);
	if (caches.cache[1])
		caches.gestalt[1] = h2_gestalt_open(caches.cache[1]);
	if (!caches.gestalt[0] && !caches.gestalt[1])
	{
		platform_log("h2 sound: no sound gestalt in %s.map or shared.map", map_name);
		goto done;
	}
	/* the identity the sound cache file is of: the map's size and its header's CRC-32 */
	{
		char map_path[DAT_NAME_BYTES];
		FILE *map;

		snprintf(map_path, sizeof(map_path), "%s%s.map", directory, map_name);
		map = fopen(map_path, "rb");
		{
			void h2_file_unbuffered(FILE *file);

			h2_file_unbuffered(map);
		}
		if (map)
		{
			unsigned char header[0x800];
			size_t got = fread(header, 1, sizeof(header), map);

			fseek(map, 0, SEEK_END);
			h2_sound_globals.map_bytes = (unsigned long)ftell(map);
			/* (the game's CRC-32 from 0: the reflected polynomial, no
			inversions) */
			h2_sound_globals.map_crc = 0;
			crc_checksum_buffer(&h2_sound_globals.map_crc, header, (long)got);
			h2_sound_globals.map_crc &= 0xFFFFFFFFUL;
			fclose(map);
		}
	}

	opened_at = vita_host_time_us();
	sound_names = sound_names_make(&caches, &sound_name_count);
	h2_load_step("sounds: the maps opened");
	sound_classes_read(&caches, &classes);
	sound_mix_read(&caches);
	named_at = vita_host_time_us();
	pending = (struct pending_sound *)calloc(MAXIMUM_ROWS, sizeof(*pending));
	pending_permutations = (struct pending_permutation *)calloc(MAXIMUM_ROWS * H2_SOUND_RANGE_PERMUTATIONS, sizeof(*pending_permutations));
	sources = (struct source *)calloc(SOURCE_MAXIMUM, sizeof(*sources));
	pool = (struct h2_sound_codec_chunk *)calloc(CHUNK_POOL_MAXIMUM, sizeof(*pool));
	candidates = (struct candidate *)calloc(H2_SOUND_MAXIMUM_PERMUTATIONS * MAXIMUM_NAMES, sizeof(*candidates));
	rows = (struct row *)calloc(MAXIMUM_ROWS + 1, sizeof(*rows));
	plans = (struct emitter_plan *)calloc(MAXIMUM_EMITTERS, sizeof(*plans));
	if (!sound_names || !pending || !pending_permutations || !sources || !pool || !candidates || !rows || !plans)
		goto done;

	h2_load_step("sounds: the classes");
	/* the rows: the table's; the level's own sound\\h2\\ tags; the scenery's and
	machines' sounds as vessels */
	for (row_index = 0; static_rows[row_index].ce || static_rows[row_index].h2; row_index++)
	{
		if (row_count < MAXIMUM_ROWS - 1)
			rows[row_count++] = static_rows[row_index];
	}
	{
		struct tag_iterator iterator;
		long tag_index;

		tag_iterator_new(&iterator, SOUND_DEFINITION_TAG);
		while ((tag_index = tag_iterator_next(&iterator)) != NONE)
		{
			char const *name = tag_get_name(tag_index);

			if (!strncmp(name, "sound\\h2\\", 9) && row_count < MAXIMUM_ROWS - 1)
			{
				rows[row_count].kind = ROW_PLAIN;
				rows[row_count].ce = name;
				rows[row_count].h2 = name + 9;
				rows[row_count].trim_db = 0.f;
				row_count++;
				auto_rows++;
			}
		}
	}
	/* (HALO_H2_SOUND_ROWS="<stand-in tag>=<Halo 2 sound>;...": rows of the player's own, for trying one) */
	if (HALO_ENV_ONCE("HALO_H2_SOUND_ROWS"))
	{
		char *cursor;

		snprintf(extra_rows, sizeof(extra_rows), "%s", HALO_ENV_ONCE("HALO_H2_SOUND_ROWS"));
		for (cursor = extra_rows; cursor && *cursor && row_count < MAXIMUM_ROWS - 1;)
		{
			char *end = strchr(cursor, ';');
			char *equals = strchr(cursor, '=');

			if (end)
				*end = 0;
			if (equals && equals < cursor + strlen(cursor))
			{
				*equals = 0;
				rows[row_count].kind = ROW_PLAIN;
				rows[row_count].ce = cursor;
				rows[row_count].h2 = equals + 1;
				rows[row_count].trim_db = 0.f;
				row_count++;
			}
			cursor = end ? end + 1 : NULL;
		}
	}
	plan_count = emitter_plans_read(caches.cache[0], plans, MAXIMUM_EMITTERS, dump);
	/* (the objects' looping sounds, their sounds vessel rows after the scenery's) */
	memset(&h2_object_loops, 0, sizeof(h2_object_loops));
	memset(radio_static_queue, 0, sizeof(radio_static_queue));
	memset(&radio_bed, 0, sizeof(radio_bed));
	if (h2_sound_object_loops() && caches.cache[0])
	{
		long q, p;

		object_loops_read(caches.cache[0]);
		for (q = 0; q < h2_object_loops.sound_count; q++)
		{
			for (p = 0; p < plan_count && !h2_object_loops.sounds[q].covered; p++)
			{
				if (plans[p].loop && !strcmp(bare(plans[p].name), h2_object_loops.sounds[q].name))
					h2_object_loops.sounds[q].covered = TRUE;
			}
			if (h2_object_loops.sounds[q].covered && object_loops_log())
				platform_log("h2 objloop: %s left to the machine emitter that plays it", h2_object_loops.sounds[q].name);
		}
	}
	h2_load_step("sounds: the rows");
	/* the looping sounds (the scripts', the clusters') and the sounds their
	tracks play, each a row of its own (ROW_MUSIC: the music sound tags) */
	loop_plans = (struct loop_plan *)calloc(MAXIMUM_LOOPS, sizeof(*loop_plans));
	music_names = (char (*)[160])calloc(MAXIMUM_MUSIC_SOUNDS, 160);
	if (loop_plans && music_names)
	{
		long q;

		loop_plan_count = loop_plans_read(&caches, loop_plans, music_names, &music_count,
			setting("HALO_H2_MUSIC_DUMP", 0) != 0 || dump);
		for (q = 0; q < music_count && row_count < MAXIMUM_ROWS - 1; q++)
		{
			snprintf(music_rows[q], sizeof(music_rows[q]), "S:%s", music_names[q]);
			memset(&rows[row_count], 0, sizeof(rows[row_count]));
			rows[row_count].kind = ROW_MUSIC;
			rows[row_count].h2 = music_rows[q];
			row_count++;
		}
		for (q = 0; q < MAXIMUM_MUSIC_SOUNDS; q++)
		{
			char name[64];
			long tag_index;

			snprintf(name, sizeof(name), H2_SOUND_MUSIC_NAME, q);
			tag_index = tag_loaded(SOUND_DEFINITION_TAG, name);
			if (tag_index != NONE && tag_get(SOUND_DEFINITION_TAG, tag_index))
				music_tags[music_tag_count++] = tag_index;
		}
	}
	{
		long p, r;

		for (p = 0; p < plan_count; p++)
		{
			boolean known = FALSE;

			plan_vessel_key(&plans[p], plans[p].key, sizeof(plans[p].key));
			for (r = 0; r < row_count && !known; r++)
			{
				known = rows[r].kind == ROW_VESSEL && rows[r].h2 &&
					!strcmp(rows[r].key ? rows[r].key : bare(rows[r].h2), plans[p].key);
			}
			if (!known && row_count < MAXIMUM_ROWS - 1)
			{
				rows[row_count].kind = ROW_VESSEL;
				rows[row_count].ce = NULL;
				rows[row_count].h2 = plans[p].name;
				rows[row_count].trim_db = 0.f;
				rows[row_count].key = plans[p].key;
				rows[row_count].distance_minimum = plans[p].distance_minimum;
				rows[row_count].distance_maximum = plans[p].distance_maximum;
				row_count++;
			}
		}
	}
	{
		long q, r;

		/* (the radio's static in and out, a campaign level's) */
		if (h2_sound_radio_static_on() && caches.cache[0] && strstr(h2_cache_scenario_path(caches.cache[0]), "\\solo\\"))
		{
			for (q = 0; q < (long)NUMBEROF(radio_static_sounds) && row_count < MAXIMUM_ROWS - 1; q++)
			{
				memset(&rows[row_count], 0, sizeof(rows[row_count]));
				rows[row_count].kind = ROW_VESSEL;
				rows[row_count].h2 = radio_static_sounds[q];
				row_count++;
			}
		}
		for (q = 0; q < h2_object_loops.sound_count; q++)
		{
			boolean known = h2_object_loops.sounds[q].covered;

			for (r = 0; r < row_count && !known; r++)
				known = rows[r].kind == ROW_VESSEL && rows[r].h2 && !strcmp(rows[r].key ? rows[r].key : bare(rows[r].h2), h2_object_loops.sounds[q].name);
			if (!known && row_count < MAXIMUM_ROWS - 1)
			{
				memset(&rows[row_count], 0, sizeof(rows[row_count]));
				rows[row_count].kind = ROW_VESSEL;
				rows[row_count].h2 = h2_object_loops.sounds[q].name;
				row_count++;
			}
		}
	}
	h2_load_step("sounds: the looping sounds");
	/* the level's scripts' sounds (h2_scripts.c), in the order the scripts
	name them, 32 to a pool sound (ROW_SCRIPT_GROUP): put first, they take the
	pool before the scenery and machines, at most MAXIMUM_SCRIPT_GROUPS pool
	sounds (HALO_H2_NO_SCRIPT_SOUNDS=1: none) */
	{
		long n = h2_scripts_sound_names(script_sound_names, MAXIMUM_SCRIPT_GROUPS * H2_SOUND_RANGE_PERMUTATIONS), q, groups;

		script_sound_count = 0;
		sound_length_count = 0;
		for (q = 0; q < n; q++)
			sound_length_add(&caches, sound_names, sound_name_count, script_sound_names[q]);
		sound_lengths_add_dialogue(&caches, sound_names, sound_name_count);
		if (dump)
			platform_log("h2 sound: %ld script sounds and dialogue lines with their lengths", sound_length_count);
		for (q = 0; q < n; q++)
		{
			long r;
			boolean known = FALSE;

			for (r = 0; r < row_count && !known; r++)
				known = (rows[r].kind == ROW_VESSEL || rows[r].kind == ROW_MUSIC) && rows[r].h2 && !strcmp(bare(rows[r].h2), script_sound_names[q]);
			/* (a cutscene's score - Halo 2's music classes: a music sound of
			its own, stereo, as long as it is; the scripts play it by its name) */
			if (!known && music_names && music_count < MAXIMUM_MUSIC_SOUNDS && row_count < MAXIMUM_ROWS - 1 &&
				!setting("HALO_H2_NO_SCRIPT_MUSIC", 0))
			{
				char name[NAME_BYTES];
				long which;
				struct h2_cache_tag tag;
				struct h2_snd snd;

				snprintf(name, sizeof(name), "sound\\%s", script_sound_names[q]);
				if (h2_sound_find(sound_names, sound_name_count, name, &which, &tag) && caches.gestalt[which] &&
					h2_gestalt_sound(caches.gestalt[which], tag.address, &snd) && (snd.sound_class == 32 || snd.sound_class == 38))
				{
					snprintf(music_names[music_count], 160, "%s", script_sound_names[q]);
					snprintf(music_rows[music_count], sizeof(music_rows[0]), "S:%s", script_sound_names[q]);
					memset(&rows[row_count], 0, sizeof(rows[row_count]));
					rows[row_count].kind = ROW_MUSIC;
					rows[row_count].h2 = music_rows[music_count];
					row_count++;
					music_count++;
					known = TRUE;
				}
			}
			if (!known)
				script_sound_names[script_sound_count++] = script_sound_names[q];
		}
		/* (the AI's voices: VOICE_SLOTS permutations in two groups of their
		own, seeded with the maps' first dialogue sounds; h2_dialogue.c binds
		the characters' lines to them as they speak - a campaign level's only;
		HALO_H2_NO_VOICES=1: none) */
		memset(&h2_voice, 0, sizeof(h2_voice));
		if (!setting("HALO_H2_NO_VOICES", 0) && caches.cache[0] && strstr(h2_cache_scenario_path(caches.cache[0]), "\\solo\\"))
		{
			long n;

			while (script_sound_count % H2_SOUND_RANGE_PERMUTATIONS && script_sound_count < (long)NUMBEROF(script_sound_names))
				script_sound_names[script_sound_count++] = NULL;
			for (n = 0; n < sound_name_count && h2_voice.count < VOICE_SLOTS && script_sound_count < (long)NUMBEROF(script_sound_names); n++)
			{
				struct h2_snd snd;
				struct h2_snd_range range;

				if (strncmp(sound_names[n].name, "sound\\dialog\\combat\\", 20) || !caches.gestalt[sound_names[n].which] ||
					!h2_gestalt_sound(caches.gestalt[sound_names[n].which], sound_names[n].tag.address, &snd) || snd.range_count < 1 ||
					!h2_gestalt_range(caches.gestalt[sound_names[n].which], snd.first_range, &range) || range.permutation_count < 1)
				{
					continue;
				}
				snprintf(h2_voice.names[h2_voice.count], 96, "%s#0", sound_names[n].name + 6);
				script_sound_names[script_sound_count++] = h2_voice.names[h2_voice.count++];
			}
			while (script_sound_count % H2_SOUND_RANGE_PERMUTATIONS && script_sound_count < (long)NUMBEROF(script_sound_names))
				script_sound_names[script_sound_count++] = NULL;
			if (h2_voice.count)
				platform_log("h2 sound: %ld voice slots", h2_voice.count);
		}
		groups = (script_sound_count + H2_SOUND_RANGE_PERMUTATIONS - 1) / H2_SOUND_RANGE_PERMUTATIONS;
		if (groups && row_count + groups < MAXIMUM_ROWS - 1)
		{
			memmove(rows + groups, rows, (size_t)row_count * sizeof(*rows));
			for (q = 0; q < groups; q++)
			{
				rows[q].kind = ROW_SCRIPT_GROUP;
				rows[q].ce = NULL;
				rows[q].h2 = "(the scripts' sounds)";
				rows[q].trim_db = 0.f;
				rows[q].group = q;
			}
			row_count += groups;
		}
	}
	h2_load_step("sounds: the scripts' sounds");
	/* (Halo 2's main menu, h2_menu.c - the main menu's level only: its list's
	sounds and its music, put first: the pool's first sounds) */
	{
		extern long h2_menu_sound_names(char const **names, long maximum);
		static char const *menu_sounds[8];
		long n = h2_menu_sound_names(menu_sounds, 8), q;

		/* (its music not again when its looping sound carries it) */
		if (h2_sound_globals.menu_music[0])
		{
			long kept = 0;

			for (q = 0; q < n; q++)
			{
				if (!strstr(menu_sounds[q], "main_menu_music"))
					menu_sounds[kept++] = menu_sounds[q];
			}
			n = kept;
		}
		if (n > 0 && row_count + n < MAXIMUM_ROWS - 1)
		{
			memmove(rows + n, rows, (size_t)row_count * sizeof(*rows));
			for (q = 0; q < n; q++)
			{
				memset(&rows[q], 0, sizeof(rows[q]));
				rows[q].kind = ROW_VESSEL;
				rows[q].h2 = menu_sounds[q];
			}
			row_count += n;
		}
	}
	h2_load_step("sounds: the main menu's");
	/* (the pool: the level's vessel sounds, h2_level.c's) */
	for (row_index = 0; row_index < H2_SOUND_VESSEL_TAGS && pool_count_tags < MAXIMUM_POOL; row_index++)
	{
		char name[64];
		long tag_index;

		snprintf(name, sizeof(name), H2_SOUND_VESSEL_NAME, row_index);
		tag_index = tag_loaded(SOUND_DEFINITION_TAG, name);
		if (tag_index != NONE && tag_get(SOUND_DEFINITION_TAG, tag_index))
			pool_tags[pool_count_tags++] = tag_index;
	}
	pool_count_tags = pool_unreferenced(pool_tags, pool_count_tags);

	for (row_index = 0; row_index < row_count && pending_count < MAXIMUM_ROWS; row_index++)
	{
		/* (the loading screen drawn between rows: h2_level.h) */
		h2_load_draw_coarse();
		struct row const *row = &rows[row_index];
		long tag_index;
		struct pending_sound *p;
		char names[MAXIMUM_NAMES][NAME_BYTES];
		boolean first_only[MAXIMUM_NAMES];
		/* ("?:" before a name: taken only when no name before it gave a sound) */
		boolean fallback[MAXIMUM_NAMES];
		boolean want_stereo = FALSE;
		long name_count = 0;
		long n;
		long candidate_count = 0;
		long first_candidate_cache = NONE;
		static long order[H2_SOUND_RANGE_PERMUTATIONS * H2_SOUND_PITCH_RANGES];
		long order_count;
		long permutation_cap;
		long chosen;
		int out_channels;
		long out_rate;

		if (row->kind == ROW_POOL)
			continue;
		if (row->kind == ROW_SILENT)
		{
			if ((tag_index = tag_loaded(SOUND_DEFINITION_TAG, row->ce)) != NONE)
			{
				struct sound_definition *silent = (struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, tag_index);

				silent->gain_modifier = 0.f;
				silent->zero_gain_modifier = 0.f;
				silent->one_gain_modifier = 0.f;
				silenced++;
				if (dump)
					platform_log("h2 sound: %s <- silence: 0 permutations (Halo 2 has no sound for it)", row->ce);
			}
			continue;
		}
		if (row->kind == ROW_MUSIC)
		{
			if (music_next >= music_tag_count || h2_sound_globals.vessel_count >= MAXIMUM_VESSELS)
			{
				if (dump)
					platform_log("h2 sound: no free music sound for %s", row->h2);
				continue;
			}
			tag_index = music_tags[music_next++];
		}
		else if (row->kind == ROW_VESSEL || row->kind == ROW_SCRIPT_GROUP)
		{
			if (pool_next >= pool_count_tags || h2_sound_globals.vessel_count >= MAXIMUM_VESSELS)
			{
				if (dump)
					platform_log("h2 sound: no free pool sound for %s", row->h2);
				continue;
			}
			tag_index = pool_tags[pool_next++];
		}
		else
		{
			tag_index = tag_loaded(SOUND_DEFINITION_TAG, row->ce);
		}
		if (tag_index == NONE)
		{
			missing_stand_in++;
			if (dump)
				platform_log("h2 sound: row %s: no such stand-in in the level", row->ce);
			continue;
		}
		/* (32 of the scripts' sounds: the first permutation of each, one of
		the pool sound's permutations, a vessel each) */
		if (row->kind == ROW_SCRIPT_GROUP)
		{
			long first = row->group * H2_SOUND_RANGE_PERMUTATIONS, q;
			long candidate_name[H2_SOUND_RANGE_PERMUTATIONS];

			p = &pending[pending_count];
			memset(p, 0, sizeof(*p));
			p->row = row_index;
			p->tag_index = tag_index;
			p->permutation_first = pending_permutation_count;
			for (q = first; q < script_sound_count && q < first + H2_SOUND_RANGE_PERMUTATIONS; q++)
			{
				long which;
				struct h2_cache_tag tag;
				struct h2_snd snd;
				struct h2_snd_range range;
				char name[NAME_BYTES];

				long permutation_index = 0;
				char const *mark;

				/* (a group's end before the next voice's) */
				if (!script_sound_names[q])
					continue;
				/* (a voice's line's variant: "<name>#<permutation>") */
				snprintf(name, sizeof(name), "sound\\%s", script_sound_names[q]);
				if ((mark = strrchr(name, '#')) != NULL)
				{
					permutation_index = atol(mark + 1);
					name[mark - name] = 0;
				}
				if (!h2_sound_find(sound_names, sound_name_count, name, &which, &tag) || !caches.gestalt[which] ||
					!h2_gestalt_sound(caches.gestalt[which], tag.address, &snd) || snd.range_count < 1 ||
					!h2_gestalt_range(caches.gestalt[which], snd.first_range, &range) || range.permutation_count <= permutation_index ||
					!h2_gestalt_permutation(caches.gestalt[which], range.first_permutation + permutation_index, 0, &candidates[candidate_count].permutation))
				{
					missing_h2++;
					if (dump)
						platform_log("h2 sound: script sound %s is not in the maps", name);
					continue;
				}
				if (first_candidate_cache == NONE)
				{
					first_candidate_cache = which;
					p->snd = snd;
					p->have_playback = h2_gestalt_playback(caches.gestalt[which], snd.playback_index, &p->playback);
					p->have_scale = h2_gestalt_scale(caches.gestalt[which], snd.scale_index, &p->scale);
				}
				/* (the group's distances: the widest of its lines') */
				{
					struct h2_snd_playback playback;
					float minimum = 0.f, maximum = 0.f;
					boolean have = h2_gestalt_playback(caches.gestalt[which], snd.playback_index, &playback);

					snd_distances(&snd, have ? &playback : NULL, &minimum, &maximum);
					if (maximum > p->group_maximum)
						p->group_maximum = maximum;
					if (minimum > p->group_minimum)
						p->group_minimum = minimum;
				}
				candidates[candidate_count].which = which;
				candidates[candidate_count].snd = snd;
				candidate_name[candidate_count++] = q;
			}
			row_format(candidates, candidate_count, FALSE, &out_channels, &out_rate);
			p->out_channels = out_channels;
			p->out_rate = out_rate;
			for (chosen = 0; chosen < candidate_count && h2_sound_globals.vessel_count < MAXIMUM_VESSELS; chosen++)
			{
				long source = source_add(sources, &source_count, pool, &pool_count, caches.gestalt[candidates[chosen].which],
					&candidates[chosen].snd, &candidates[chosen].permutation, out_channels, out_rate, SHORT_PERMUTATION_BYTES,
					candidates[chosen].which ? 2 : 0);
				char const *bare_name = script_sound_names[candidate_name[chosen]];
				size_t length = strlen(bare_name);
				struct vessel *v;

				if (source == NONE)
				{
					skipped_permutations++;
					platform_log("h2 sound: script sound %s: permutation skipped: %s (codec %d, %d chunks, %lu bytes decoded)",
						bare_name, source_why, (int)candidates[chosen].snd.codec, (int)candidates[chosen].permutation.chunk_count,
						(unsigned long)candidates[chosen].permutation.decoded_bytes);
					continue;
				}
				pending_permutations[pending_permutation_count].source = (uint32_t)source;
				pending_permutations[pending_permutation_count].gain_db = candidates[chosen].permutation.gain_db;
				snprintf(pending_permutations[pending_permutation_count].name, sizeof(pending_permutations[0].name), "%s",
					length > 28 ? bare_name + length - 28 : bare_name);
				pending_permutation_count++;
				v = &h2_sound_globals.vessels[h2_sound_globals.vessel_count++];
				snprintf(v->name, sizeof(v->name), "%s", bare_name);
				v->tag_index = tag_index;
				v->permutation = p->permutation_count++;
			}
			if (!p->permutation_count)
			{
				pool_next--;
				continue;
			}
			script_sounds_carried += p->permutation_count;
			pending_count++;
			continue;
		}
		/* the names, '|' apart, each in the maps' "sound" folder ("S:" before the
		first: kept stereo; "1:" before one: the first pitch range's only) */
		{
			char const *text = row->h2;

			while (*text && name_count < MAXIMUM_NAMES)
			{
				long length = 0;
				boolean first = FALSE;
				boolean spare = FALSE;

				if (text[0] == '?' && text[1] == ':')
				{
					spare = TRUE;
					text += 2;
				}
				if (text[0] == 'S' && text[1] == ':')
				{
					want_stereo = TRUE;
					text += 2;
				}
				if (text[0] == '1' && text[1] == ':')
				{
					first = TRUE;
					text += 2;
				}
				while (text[length] && text[length] != '|')
					length++;
				if (length >= NAME_BYTES - 8)
					length = NAME_BYTES - 8;
				snprintf(names[name_count], NAME_BYTES, "sound\\%.*s", (int)length, text);
				first_only[name_count] = first;
				fallback[name_count] = spare;
				name_count++;
				text += length;
				if (*text == '|')
					text++;
			}
		}
		p = &pending[pending_count];
		memset(p, 0, sizeof(*p));
		p->row = row_index;
		p->tag_index = tag_index;
		p->permutation_first = pending_permutation_count;
		for (n = 0; n < name_count; n++)
		{
			long which;
			struct h2_cache_tag tag;
			struct h2_snd snd;
			long r;

			if (fallback[n] && candidate_count > 0)
				continue;
			if (!h2_sound_find(sound_names, sound_name_count, names[n], &which, &tag) || !caches.gestalt[which] ||
				!h2_gestalt_sound(caches.gestalt[which], tag.address, &snd))
			{
				if (dump)
					platform_log("h2 sound: row %s: %s is not in the maps", row->ce ? row->ce : "(vessel)", names[n]);
				continue;
			}
			if (first_candidate_cache == NONE)
			{
				struct h2_snd_range only;

				if (snd.range_count == 1 && h2_gestalt_range(caches.gestalt[which], snd.first_range, &only) && only.have_pitch)
					p->natural_pitch_cents = only.natural_pitch_cents;
				first_candidate_cache = which;
				p->snd = snd;
				p->have_playback = h2_gestalt_playback(caches.gestalt[which], snd.playback_index, &p->playback);
				p->have_scale = h2_gestalt_scale(caches.gestalt[which], snd.scale_index, &p->scale);
				p->have_promotion = setting("HALO_H2_SOUND_PROMOTION", 1) &&
					h2_gestalt_promotion(caches.gestalt[which], snd.promotion_index, &p->promotion);
				p->promotion_cache = which;
				if (dump && snd.promotion_index != NONE)
				{
					char line[256];
					long k, used = 0;

					for (k = 0; p->have_promotion && k < p->promotion.stage_count; k++)
						used += snprintf(line + used, sizeof(line) - (size_t)used, " [range %d count %d %.2f s threshold %ld increment %ld]",
							(int)p->promotion.stages[k].pitch_range, (int)p->promotion.stages[k].count, p->promotion.stages[k].duration,
							p->promotion.stages[k].threshold, p->promotion.stages[k].increment);
					platform_log("h2 sound: %s promotion %d (%d ranges):%s", names[n], (int)snd.promotion_index, (int)snd.range_count,
						p->have_promotion ? line : " not read");
				}
			}
			/* ("1:", the first range's only, was for an engine before its
			ranges were kept: they are now, all of them) */
			if (first_only[n] && name_count == 1)
			{
				struct h2_snd_range told[H2_SOUND_PITCH_RANGES];

				if (snd_ranges_told_apart(caches.gestalt[which], &snd, told))
					first_only[n] = FALSE;
			}
			for (r = 0; r < snd.range_count && !(first_only[n] && r > 0); r++)
			{
				struct h2_snd_range range;
				long k;

				if (!h2_gestalt_range(caches.gestalt[which], snd.first_range + r, &range))
					continue;
				for (k = 0; k < range.permutation_count && candidate_count < H2_SOUND_MAXIMUM_PERMUTATIONS * MAXIMUM_NAMES; k++)
				{
					if (h2_gestalt_permutation(caches.gestalt[which], range.first_permutation + k, 0,
						&candidates[candidate_count].permutation))
					{
						candidates[candidate_count].which = which;
						candidates[candidate_count].snd = snd;
						candidates[candidate_count].name = (short)n;
						candidates[candidate_count].range = (short)r;
						candidate_count++;
					}
				}
			}
		}
		if (!candidate_count)
		{
			missing_h2++;
			if (row->kind == ROW_VESSEL)
				pool_next--;
			if (row->kind == ROW_MUSIC)
				music_next--;
			if (dump)
				platform_log("h2 sound: row %s: no permutations in %s (%ld names)", row->ce ? row->ce : "(vessel)", row->h2, name_count);
			continue;
		}
		row_format(candidates, candidate_count, want_stereo, &out_channels, &out_rate);
		p->out_channels = out_channels;
		p->out_rate = out_rate;
		/* the permutations it keeps: at most H2_SOUND_RANGE_PERMUTATIONS of
		them all, evenly; or, a sound kept in its pitch ranges, as many of
		each range's */
		p->range_count = row->kind != ROW_MUSIC && row->kind != ROW_VESSEL ?
			pitch_ranges_kept(caches.gestalt[candidates[0].which], candidates, candidate_count, p->ranges) : 0;
		/* (a promoted sound whose ranges are alike - shell casings, rocks -
		keeps them too: its promotion's stages pick among them) */
		if (!p->range_count && p->have_promotion && row->kind != ROW_MUSIC && row->kind != ROW_VESSEL)
			p->range_count = promotion_ranges_kept(caches.gestalt[candidates[0].which], candidates, candidate_count, p->ranges);
		order_count = 0;
		if (p->range_count)
		{
			long k;

			for (k = 0; k < p->range_count; k++)
			{
				long in_range = 0, taken, t, c;

				for (c = 0; c < candidate_count; c++)
					in_range += candidates[c].range == k;
				taken = in_range < H2_SOUND_RANGE_PERMUTATIONS ? in_range : H2_SOUND_RANGE_PERMUTATIONS;
				for (t = 0; t < taken; t++)
				{
					long wanted = cap_index(t, in_range), seen = 0;

					for (c = 0; c < candidate_count; c++)
					{
						if (candidates[c].range == k && seen++ == wanted)
						{
							order[order_count++] = c;
							break;
						}
					}
				}
			}
		}
		else
		{
			permutation_cap = candidate_count < H2_SOUND_RANGE_PERMUTATIONS ? candidate_count : H2_SOUND_RANGE_PERMUTATIONS;
			for (chosen = 0; chosen < permutation_cap; chosen++)
				order[order_count++] = cap_index(chosen, candidate_count);
		}
		for (chosen = 0; chosen < order_count; chosen++)
		{
			long c = order[chosen];
			long links = 1, link;   /* (one: a long permutation is chained by custom_edition_sounds.c) */
			long source = source_add(sources, &source_count, pool, &pool_count, caches.gestalt[candidates[c].which],
				&candidates[c].snd, &candidates[c].permutation, out_channels, out_rate,
				row->kind == ROW_MUSIC || (row->h2 && strstr(row->h2, "main_menu_music")) ? LONG_PERMUTATION_BYTES : SHORT_PERMUTATION_BYTES,
				candidates[c].which ? 2 : 0);

			if (source == NONE)
			{
				skipped_permutations++;
				if (dump)
					platform_log("h2 sound: row %s: permutation %ld of %s skipped: %s (codec %d, %d chunks)",
						row->ce ? row->ce : "(vessel)", c, row->h2, source_why, (int)candidates[c].snd.codec,
						(int)candidates[c].permutation.chunk_count);
				continue;
			}
			for (link = 0; link < links && pending_permutation_count < MAXIMUM_ROWS * H2_SOUND_RANGE_PERMUTATIONS; link++)
			{
				pending_permutations[pending_permutation_count].source = (uint32_t)(source + link);
				pending_permutations[pending_permutation_count].link = (uint16_t)link;
				pending_permutations[pending_permutation_count].gain_db = candidates[c].permutation.gain_db;
				pending_permutations[pending_permutation_count].range = (uint16_t)(p->range_count ? candidates[c].range : 0);
				if (row->kind == ROW_VESSEL || row->kind == ROW_MUSIC)
				{
					char const *bare_name = bare(row->h2);
					size_t length = strlen(bare_name);

					snprintf(pending_permutations[pending_permutation_count].name, sizeof(pending_permutations[0].name), "%s",
						length > 28 ? bare_name + length - 28 : bare_name);
				}
				else
				{
					snprintf(pending_permutations[pending_permutation_count].name, sizeof(pending_permutations[0].name), "h2 %ld", c);
				}
				pending_permutation_count++;
				p->permutation_count++;
			}
		}
		if (!p->permutation_count)
		{
			missing_h2++;
			if (row->kind == ROW_VESSEL)
				pool_next--;
			if (row->kind == ROW_MUSIC)
				music_next--;
			continue;
		}
		if (row->kind == ROW_MUSIC)
		{
			struct vessel *v = &h2_sound_globals.vessels[h2_sound_globals.vessel_count++];

			snprintf(v->name, sizeof(v->name), "%s", bare(row->h2));
			v->tag_index = tag_index;
			v->permutation = NONE;
			((struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, tag_index))->sound_class = sound_class_from_halo2(p->snd.sound_class);
			music_carried++;
			if (dump)
				platform_log("h2 sound: %s is carried by %s", v->name, tag_get_name(tag_index));
		}
		if (row->kind == ROW_VESSEL)
		{
			struct vessel *v = &h2_sound_globals.vessels[h2_sound_globals.vessel_count++];

			snprintf(v->name, sizeof(v->name), "%s", row->key ? row->key : bare(row->h2));
			v->tag_index = tag_index;
			/* (its class: the vessels are copies of the announcer's sound;
			an Elite's pain and death are a unit's dialogue) */
			if (!strncmp(v->name, "dialog\\combat\\", 14))
				((struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, tag_index))->sound_class = _sound_class_unit_dialog;
			v->permutation = NONE;
			if (dump)
				platform_log("h2 sound: %s is carried by %s", v->name, tag_get_name(tag_index));
		}
		pending_count++;
	}
	h2_load_step("sounds: the rows' Halo 2 sounds found");
	plausible_end();
	platform_log("h2 sound: the dats read %lu times by the rows' end, %lu KB, %llu ms (%lu chunks checked for their codec)", h2_sound_globals.dat_reads,
		h2_sound_globals.dat_read_bytes / 1024, h2_sound_globals.dat_read_us / 1000ULL, h2_sound_globals.plausible_checks);
	if (!pending_count)
	{
		platform_log("h2 sound: no row of the table applies to this level (%ld stand-ins missing, %ld Halo 2 sounds missing)",
			missing_stand_in, missing_h2);
		goto done;
	}

	/* the block: the chunks, the sources (sorted), the ranges and permutations, the work */
	for (row_index = 0; row_index < pending_count; row_index++)
		range_total += pending[row_index].range_count > 1 ? pending[row_index].range_count : 1;
	arena_bytes = (unsigned long)pool_count * sizeof(struct h2_sound_codec_chunk) + (unsigned long)source_count * sizeof(struct source) +
		(unsigned long)range_total * sizeof(struct sound_pitch_range) +
		(unsigned long)pending_permutation_count * sizeof(struct sound_permutation) +
		(unsigned long)loop_plan_count * LOOP_TRACKS * sizeof(struct looping_sound_track) + 64;
	/* (port: the level's memory window when it has room, else the C heap -
	h2_level.c's, as the sound loader's map pieces are; this tree has no
	Custom Edition memory of its own for it. Upstream's #2161, ark/h2_sound.c) */
	h2_sound_globals.arena = (byte *)h2_level_window_alloc(arena_bytes + H2_SOUND_CODEC_WORK_BYTES + 16);
	if (!h2_sound_globals.arena)
		h2_sound_globals.arena = (byte *)malloc(arena_bytes + H2_SOUND_CODEC_WORK_BYTES + 16);
	if (!h2_sound_globals.arena)
	{
		platform_log("h2 sound: no room for the sound tables; the level keeps its stand-in sounds");
		goto done;
	}
	h2_sound_globals.arena_bytes = arena_bytes + H2_SOUND_CODEC_WORK_BYTES + 16;
	memset(h2_sound_globals.arena, 0, h2_sound_globals.arena_bytes);
	offset = 0;
	h2_sound_globals.chunks = (struct h2_sound_codec_chunk *)(h2_sound_globals.arena + offset);
	memcpy(h2_sound_globals.chunks, pool, (size_t)pool_count * sizeof(*pool));
	offset += (unsigned long)pool_count * sizeof(*pool);
	h2_sound_globals.sources = (struct source *)(h2_sound_globals.arena + offset);
	offset += (unsigned long)source_count * sizeof(struct source);
	{
		struct sound_pitch_range *ranges = (struct sound_pitch_range *)(h2_sound_globals.arena + offset);
		struct sound_permutation *permutations;
		long i, j, range_next = 0;
		uint32_t *remap = (uint32_t *)calloc((size_t)source_count + 1, sizeof(uint32_t));
		struct sorted_source
		{
			struct source source;
			uint32_t original;
		} *sorted = (struct sorted_source *)calloc((size_t)source_count + 1, sizeof(struct sorted_source));

		offset += (unsigned long)range_total * sizeof(struct sound_pitch_range);
		permutations = (struct sound_permutation *)(h2_sound_globals.arena + offset);
		offset += (unsigned long)pending_permutation_count * sizeof(struct sound_permutation);
		loop_tracks = (struct looping_sound_track *)(h2_sound_globals.arena + offset);
		offset += (unsigned long)loop_plan_count * LOOP_TRACKS * sizeof(struct looping_sound_track);
		h2_sound_globals.work_bytes = H2_SOUND_CODEC_WORK_BYTES;
		h2_sound_globals.work = (byte *)(((uintptr_t)(h2_sound_globals.arena + offset) + 15) & ~(uintptr_t)15);

		/* (sorted: the permutations name sources by their index before the sort) */
		if (!remap || !sorted)
		{
			free(remap);
			free(sorted);
			goto done;
		}
		for (i = 0; i < source_count; i++)
		{
			sorted[i].source = sources[i];
			sorted[i].original = (uint32_t)i;
		}
		/* (compared by the source alone: the struct's first member) */
		qsort(sorted, (size_t)source_count, sizeof(*sorted), source_compare);
		for (i = 0; i < source_count; i++)
		{
			remap[sorted[i].original] = (uint32_t)i;
			h2_sound_globals.sources[i] = sorted[i].source;
		}
		h2_sound_globals.source_count = source_count;
		for (i = 0; i < pending_permutation_count; i++)
			pending_permutations[i].source = remap[pending_permutations[i].source];
		free(remap);
		free(sorted);

		memset(always_spatialized, 0, sizeof(always_spatialized));
		pitch_fade_count = 0;
		memset(gain_variance_quarter_db, 0, sizeof(gain_variance_quarter_db));
		memset(doppler_class, 0xFF, sizeof(doppler_class));
		memset(promotion_of_tag, 0, sizeof(promotion_of_tag));
		memset(promotion_ranges_of_tag, 0, sizeof(promotion_ranges_of_tag));
		promotion_count = 0;
		for (i = 0; i < pending_count; i++, range_next += pending[i - 1].range_count > 1 ? pending[i - 1].range_count : 1)
		{
			struct pending_sound *p = &pending[i];
			struct sound_definition *d = (struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, p->tag_index);
			struct sound_pitch_range *template_range;
			struct sound_permutation template_permutation;
			struct sound_pitch_range *range = &ranges[range_next];
			uint32_t longest = 0, chain_bytes = 0;
			float trim = rows[p->row].trim_db;
			boolean chained = FALSE;

			if (d->pitch_ranges.count < 1)
				continue;
			template_range = TAG_BLOCK_GET_ELEMENT(&d->pitch_ranges, 0, struct sound_pitch_range);
			if (template_range->permutations.count < 1)
				continue;
			template_permutation = *TAG_BLOCK_GET_ELEMENT(&template_range->permutations, 0, struct sound_permutation);
			*range = *template_range;
			/* (a chain's links after the permutations: actual_permutation_count
			the permutations the sound manager picks among) */
			{
				long actual = 0;

				for (j = 0; j < p->permutation_count; j++)
					actual += !pending_permutations[p->permutation_first + j].link;
				range->actual_permutation_count = (short)actual;
			}
			range->played_permutation_mask = 0;
			range->previous_permutation_index = NONE;
			range->forced_permutation_index = NONE;
			/* (pending j's place: the permutations in order, then the links) */
			{
				long actual = range->actual_permutation_count, next_actual = 0, next_link = range->actual_permutation_count;

				for (j = 0; j < p->permutation_count; j++)
					pending_permutations[p->permutation_first + j].place =
						(uint16_t)(pending_permutations[p->permutation_first + j].link ? next_link++ : next_actual++);
				(void)actual;
			}
			for (j = 0; j < p->permutation_count; j++)
			{
				struct pending_permutation const *q = &pending_permutations[p->permutation_first + j];
				struct sound_permutation *permutation = &permutations[p->permutation_first + q->place];
				struct source *source = &h2_sound_globals.sources[q->source];

				*permutation = template_permutation;
				memset(permutation->name, 0, sizeof(permutation->name));
				strncpy(permutation->name, q->name, sizeof(permutation->name) - 1);
				permutation->skip_fraction = 0.f;
				/* (its own gain, added to the sound's as the Xbox's Halo 2 adds
				it; HALO_H2_SOUND_PERMUTATION_GAIN=0 leaves it out) */
				permutation->gain = setting("HALO_H2_SOUND_PERMUTATION_GAIN", 1) && q->gain_db >= -64.f && q->gain_db <= 12.f ?
					db_to_gain(q->gain_db) : 1.f;
				permutation->compression = H2_SOUND_PERMUTATION_COMPRESSION;
				/* (a chain's: its next link) */
				permutation->next_permutation_index = j + 1 < p->permutation_count && q[1].link ? (short)q[1].place : NONE;
				if (q->link || permutation->next_permutation_index != NONE)
					chained = TRUE;
				permutation->sample_buffer_size = source->adpcm_bytes;
				permutation->unknown3 = (unsigned long)p->tag_index;
				memset(&permutation->samples, 0, sizeof(permutation->samples));
				permutation->samples.size = (long)source->raw_bytes;
				permutation->samples.pad = permutation_pad(source);
				permutation->samples.file_offset = (long)source->dat_offset;
				memset(&permutation->mouth_data, 0, sizeof(permutation->mouth_data));
				memset(&permutation->subtitle_data, 0, sizeof(permutation->subtitle_data));
				if (!source->permutation)
					source->permutation = permutation;
				/* (a chain's length: its links' together) */
				if (q->link)
					chain_bytes += source->adpcm_bytes;
				else
					chain_bytes = source->adpcm_bytes;
				if (chain_bytes > longest)
					longest = chain_bytes;
			}
			range->permutations.count = p->permutation_count;
			range->permutations.address = XBOX_ADDRESS(&permutations[p->permutation_first]);
			/* (its pitch: the Halo 2 sound's, not the stand-in's - a Halo 1
			range's natural pitch, played at its inverse, made the Ghost's
			sounds 6 semitones low and the rocks' an octave) */
			if (dump && template_range->playback_rate != 1.f)
				platform_log("h2 sound: %s: the stand-in's playback rate %.3f, the Halo 2 sound's natural pitch %d cents",
					tag_get_name(p->tag_index), template_range->playback_rate, (int)p->natural_pitch_cents);
			if (setting("HALO_H2_SOUND_NATURAL_PITCH", 1))
			{
				range->natural_pitch = cents_to_ratio(p->natural_pitch_cents);
				range->playback_rate = 1.f / range->natural_pitch;
			}
			d->pitch_ranges.count = 1;
			d->pitch_ranges.address = XBOX_ADDRESS(range);
			/* (a sound kept in its pitch ranges: each its own permutations, at
			its own natural pitch, played for the pitches its bounds hold;
			Halo 1's pitches are ratios where Halo 2's are cents) */
			if (p->range_count > 1 && !chained)
			{
				long k, first = 0;

				for (k = 0; k < p->range_count; k++)
				{
					struct sound_pitch_range *kept = &ranges[range_next + k];
					long in_range = 0;

					for (j = 0; j < p->permutation_count; j++)
						in_range += pending_permutations[p->permutation_first + j].range == k;
					if (k)
						*kept = *range;
					kept->natural_pitch = cents_to_ratio(p->ranges[k].natural_pitch_cents);
					kept->bend_bounds.lower = cents_to_ratio(p->ranges[k].pitch_lower_cents);
					kept->bend_bounds.upper = cents_to_ratio(p->ranges[k].pitch_upper_cents);
					kept->playback_rate = 1.f / kept->natural_pitch;
					kept->actual_permutation_count = (short)in_range;
					kept->played_permutation_mask = 0;
					kept->previous_permutation_index = NONE;
					kept->forced_permutation_index = NONE;
					kept->permutations.count = in_range;
					kept->permutations.address = XBOX_ADDRESS(&permutations[p->permutation_first + first]);
					first += in_range;
					if (dump)
						platform_log("h2 sound: %s: pitch range %ld: %ld permutations, natural %d cents, plays for %d..%d", tag_get_name(p->tag_index),
							k, in_range, (int)p->ranges[k].natural_pitch_cents, (int)p->ranges[k].pitch_lower_cents, (int)p->ranges[k].pitch_upper_cents);
				}
				d->pitch_ranges.count = p->range_count;
				/* (its ranges crossfaded by pitch, as Halo 2 plays them:
				h2_sound_pitch_range_gain) */
				if ((p->snd.flags & 0x2000) && pitch_fade_count < PITCH_FADE_SOUNDS && p->range_count <= H2_SOUND_PITCH_RANGES)
				{
					pitch_fades[pitch_fade_count].tag_index = p->tag_index;
					pitch_fades[pitch_fade_count].range_count = (short)p->range_count;
					for (k = 0; k < p->range_count; k++)
					{
						pitch_fades[pitch_fade_count].minimum[k] = p->ranges[k].bend_lower_cents;
						pitch_fades[pitch_fade_count].maximum[k] = p->ranges[k].bend_upper_cents;
						pitch_fades[pitch_fade_count].full_minimum[k] = p->ranges[k].pitch_lower_cents;
						pitch_fades[pitch_fade_count].full_maximum[k] = p->ranges[k].pitch_upper_cents;
						if (dump)
							platform_log("h2 sound: %s: pitch range %ld fades in from %d cents, out to %d", tag_get_name(p->tag_index), k,
								(int)p->ranges[k].bend_lower_cents, (int)p->ranges[k].bend_upper_cents);
					}
					pitch_fade_count++;
				}
			}
			if (p->have_promotion && !chained)
			{
				promotion_register(p->tag_index, p->promotion_cache, p->snd.promotion_index, &p->promotion,
					p->range_count > 1 && d->pitch_ranges.count == p->range_count);
				if (dump)
					platform_log("h2 sound: %s: promotion %d, %ld stages, %s", tag_get_name(p->tag_index), (int)p->snd.promotion_index,
						p->promotion.stage_count, p->range_count > 1 && d->pitch_ranges.count == p->range_count ? "its ranges kept" : "one range");
			}
			d->sample_rate = p->out_rate == 44100 ? 1 : 0;
			d->encoding = p->out_channels == 2 ? 1 : 0;
			d->compression = 1;
			/* (its "always spatialize" flag: h2_sound_local) */
			if (p->snd.flags & 4)
				always_spatialized[(p->tag_index & 0xffff) >> 3] |= (unsigned char)(1 << (p->tag_index & 7));
			SET_FLAG(d->flags, _sound_definition_linked_permutations_bit, chained);
			/* the distances: the Halo 2 sound's (its class's or its playback
			record's, as its flags say), else the stand-in's */
			{
				float minimum = 0.f, maximum = 0.f;

				snd_distances(&p->snd, p->have_playback ? &p->playback : NULL, &minimum, &maximum);
				if (p->group_maximum > p->group_minimum && p->group_minimum > 0.f)
				{
					minimum = p->group_minimum;
					maximum = p->group_maximum;
				}
				/* (a sound scenery placement's override distance bounds:
				rule 2 at the top, a sound's override first) */
				if (rows[p->row].distance_minimum > 0.f && rows[p->row].distance_maximum > rows[p->row].distance_minimum)
				{
					minimum = rows[p->row].distance_minimum;
					maximum = rows[p->row].distance_maximum;
				}
				if (minimum > 0.f && setting("HALO_H2_SOUND_DISTANCES", 1))
				{
					d->minimum_distance = minimum;
					d->maximum_distance = maximum;
				}
			}
			/* Halo 2's gain for the sound (rule 1 at the top): its
			playback parameters' gain base, plus, picked by its scale (0 to 1)
			between the lower and upper bound, its class's gain bounds added to
			its own gain modifier bounds - in decibels, all of them. Here: the
			gain base is the definition's gain modifier, the bounds its scale
			modifiers (this engine's sound_scale_value picks between them the same
			way); its class's gain bounds come from shared.map's sound_classes
			(HALO_H2_SOUND_MIX=0 leaves them out: a test's). Its pitch modifiers
			the same (cents added, ratios here); its skip fraction the playback
			parameters' */
			{
				struct h2_snd_playback const *pb = p->have_playback ? &p->playback : NULL;
				float gain_db = pb && pb->gain_db >= -64.f && pb->gain_db <= 12.f ? pb->gain_db : 0.f;
				float lower_db = 0.f, upper_db = 0.f;
				boolean mix = setting("HALO_H2_SOUND_MIX", 1) != 0;

				doppler_class[p->tag_index & 0xffff] = (unsigned char)(setting("HALO_H2_SOUND_DOPPLER_CLASS", 1) &&
					p->snd.sound_class < SOUND_CLASS_COUNT ? p->snd.sound_class : 0xFF);
				gain_variance_quarter_db[p->tag_index & 0xffff] = (signed char)(pb && setting("HALO_H2_SOUND_RANDOM_GAIN", 1) &&
					pb->gain_variance_db >= -24.f && pb->gain_variance_db <= 24.f ? (long)floorf(pb->gain_variance_db * 4.f + 0.5f) : 0);
				if (dump && gain_variance_quarter_db[p->tag_index & 0xffff])
					platform_log("h2 sound: %s: a random gain of 0..%.2f dB", tag_get_name(p->tag_index), pb->gain_variance_db);

				if (mix && classes.read && p->snd.sound_class < SOUND_CLASS_COUNT)
				{
					lower_db = classes.gain_lower_db[p->snd.sound_class];
					upper_db = classes.gain_upper_db[p->snd.sound_class];
					/* (footsteps: this engine's start at scale 0, Halo 2's at 1
					unless the biped is blending out of its animation) */
					if (p->snd.sound_class == H2_SOUND_CLASS_FOOTSTEPS)
						lower_db = upper_db;
				}
				if (mix && p->have_scale && p->scale.gain_lower_db >= -64.f && p->scale.gain_lower_db <= 12.f &&
					p->scale.gain_upper_db >= -64.f && p->scale.gain_upper_db <= 12.f)
				{
					lower_db += p->scale.gain_lower_db;
					upper_db += p->scale.gain_upper_db;
				}
				/* (none above 1: this engine's channels take no more - a Halo 2
				sound above 0 dB plays at 0) */
				d->gain_modifier = db_to_gain(gain_db + trim > 0.f ? 0.f : gain_db + trim);
				d->zero_gain_modifier = db_to_gain(lower_db > 0.f ? 0.f : lower_db);
				d->one_gain_modifier = db_to_gain(upper_db > 0.f ? 0.f : upper_db);
				d->zero_pitch_modifier = 1.f;
				d->one_pitch_modifier = 1.f;
				if (p->have_scale && (p->scale.pitch_lower_cents || p->scale.pitch_upper_cents))
				{
					d->zero_pitch_modifier = cents_to_ratio(p->scale.pitch_lower_cents);
					d->one_pitch_modifier = cents_to_ratio(p->scale.pitch_upper_cents);
				}
				if (pb)
				{
					d->skip_fraction = pb->skip_fraction > 0.f && pb->skip_fraction < 1.f ? pb->skip_fraction : 0.f;
					d->zero_skip_fraction_modifier = 1.f;
					d->one_skip_fraction_modifier = 1.f;
					/* (the chance it is skipped: its playback record's skip
					fraction times its scale's skip bounds, picked by its scale,
					as the Xbox's Halo 2 has it) */
					if (p->have_scale && p->scale.skip_lower >= 0.f && p->scale.skip_lower <= 1.f && p->scale.skip_upper >= 0.f &&
						p->scale.skip_upper <= 1.f)
					{
						d->zero_skip_fraction_modifier = p->scale.skip_lower;
						d->one_skip_fraction_modifier = p->scale.skip_upper;
					}
					if (pb->pitch_lower_cents || pb->pitch_upper_cents)
					{
						d->random_pitch_bounds.lower = cents_to_ratio(pb->pitch_lower_cents);
						d->random_pitch_bounds.upper = cents_to_ratio(pb->pitch_upper_cents);
					}
				}
			}
			/* (milliseconds: the multiplayer announcer queue waits the longest permutation's length) */
			d->longest_permutation_length = (long)((unsigned long long)(longest / ((uint32_t)XBOX_ADPCM_BLOCK_BYTES * (uint32_t)p->out_channels)) *
				XBOX_ADPCM_BLOCK_SAMPLES * 1000ull / (unsigned long long)p->out_rate);
			applied++;
			if (dump)
			{
					platform_log("h2 sound: %s <- %s: %ld permutations, %d ch %ld Hz, flags %04x, class %d, codec %d, dist %.2f-%.2f (the engine's class: "
						"%.2f-%.2f) gain %.3f (scale 0 %.3f, 1 %.3f: class %.1f..%.1f dB, own %.1f..%.1f dB, skip %.2f x %.2f..%.2f) pitch %.3f-%.3f, "
						"longest %ld ms (Halo 2's own frames)",
						tag_get_name(p->tag_index), rows[p->row].h2, p->permutation_count, p->out_channels, p->out_rate, (unsigned)p->snd.flags,
						(int)p->snd.sound_class,
						(int)p->snd.codec, d->minimum_distance, d->maximum_distance,
						sound_class_get(d->sound_class)->minimum_distance, sound_class_get(d->sound_class)->maximum_distance,
						d->gain_modifier, d->zero_gain_modifier, d->one_gain_modifier,
						p->snd.sound_class < SOUND_CLASS_COUNT ? classes.gain_lower_db[p->snd.sound_class] : 0.f,
						p->snd.sound_class < SOUND_CLASS_COUNT ? classes.gain_upper_db[p->snd.sound_class] : 0.f,
						p->have_scale ? p->scale.gain_lower_db : 0.f, p->have_scale ? p->scale.gain_upper_db : 0.f,
						d->skip_fraction, p->have_scale ? p->scale.skip_lower : 0.f, p->have_scale ? p->scale.skip_upper : 0.f,
						d->random_pitch_bounds.lower, d->random_pitch_bounds.upper, d->longest_permutation_length);
				{
					float low = 0.f, high = 0.f;

					for (j = 0; j < p->permutation_count; j++)
					{
						float g = pending_permutations[p->permutation_first + j].gain_db;

						low = j == 0 || g < low ? g : low;
						high = j == 0 || g > high ? g : high;
					}
					if (low != 0.f || high != 0.f)
						platform_log("h2 sound: %s: its permutations' own gains %.0f..%.0f dB", tag_get_name(p->tag_index), low, high);
				}
			}
		}
	}
	h2_load_step("sounds: the block made");
	/* the emitters: each scenery sound and machine loop whose sound is a vessel */
	{
		long p;

		for (p = 0; p < plan_count && h2_sound_globals.emitter_count < MAXIMUM_EMITTERS; p++)
		{
			long v;

			/* (its vessel: the one of its key - the sound at its distances -,
			else, the pool short, the sound's own) */
			for (v = 0; v < h2_sound_globals.vessel_count &&
				strcmp(h2_sound_globals.vessels[v].name, plans[p].key); v++)
				;
			if (v >= h2_sound_globals.vessel_count)
			{
				for (v = 0; v < h2_sound_globals.vessel_count &&
					strcmp(h2_sound_globals.vessels[v].name, bare(plans[p].name)); v++)
					;
			}
			if (v < h2_sound_globals.vessel_count)
			{
				struct emitter *e = &h2_sound_globals.emitters[h2_sound_globals.emitter_count++];

				e->vessel = v;
				e->position = plans[p].position;
				e->loop = plans[p].loop;
				e->unspatialized = plans[p].unspatialized;
				e->period_minimum = plans[p].period_minimum;
				e->period_maximum = plans[p].period_maximum;
				/* (spread: the scenery does not all start at once) */
				e->next_time = random_unit() * (e->loop ? 0.5 : (double)e->period_minimum);
				e->follow_name = plans[p].follow_name;
				e->object_index = e->sound_index = NONE;
				e->gain = db_to_gain(plans[p].gain_db);
				if (e->gain > 1.f)
					e->gain = 1.f;
				if (dump)
				{
					struct sound_definition const *d = sound_definition_get(h2_sound_globals.vessels[v].tag_index);

					platform_log("h2 sound: emitter %ld: %s (%s) at %.1f %.1f %.1f, %s, gain %.1f dB x scale 1 %.1f dB, distances %.1f-%.1f",
						h2_sound_globals.emitter_count - 1, plans[p].name, tag_get_name(h2_sound_globals.vessels[v].tag_index),
						e->position.x, e->position.y, e->position.z, e->loop ? "loop" : "details", plans[p].gain_db,
						20.0 * log10((double)(d->gain_modifier * d->one_gain_modifier) + 1e-9), d->minimum_distance, d->maximum_distance);
				}
			}
		}
	}
	/* the objects' loops' vessels */
	{
		long q, v;

		for (q = 0; q < h2_object_loops.sound_count; q++)
		{
			h2_object_loops.sounds[q].vessel = NONE;
			for (v = 0; v < h2_sound_globals.vessel_count && !h2_object_loops.sounds[q].covered; v++)
			{
				if (!strcmp(h2_sound_globals.vessels[v].name, h2_object_loops.sounds[q].name))
				{
					h2_object_loops.sounds[q].vessel = v;
					break;
				}
			}
			if (object_loops_log())
				platform_log("h2 objloop: sound %s %s", h2_object_loops.sounds[q].name,
					h2_object_loops.sounds[q].vessel != NONE ? tag_get_name(h2_sound_globals.vessels[h2_object_loops.sounds[q].vessel].tag_index) : "NOT CARRIED");
		}
		object_loops_stand_ins();
		if (h2_object_loops.kind_count)
			platform_log("h2 sound: %ld object kinds with %ld looping sounds (H2S-2)", h2_object_loops.kind_count, h2_object_loops.sound_count);
	}
	/* the looping sounds: each plan given a looping sound tag of the level,
	its tracks the music sound tags carrying their sounds */
	h2_sound_globals.loop_count = 0;
	h2_sound_globals.palette_loop_count = 0;
	h2_sound_globals.palette_environment_count = 0;
	if (loop_tracks)
		loops_make(loop_plans, loop_plan_count, music_names, loop_tracks, dump);
	environments_make(&caches, dump);
	if (loop_plan_count)
	{
		platform_log("h2 sound: the looping sounds' tracks play %ld Halo 2 sounds, %ld of them carried (%ld music sound tags)%s", music_count,
			music_carried, music_tag_count, music_count >= MAXIMUM_MUSIC_SOUNDS || loop_plan_count >= MAXIMUM_LOOPS ? " - more than this level has room for" : "");
	}
	h2_sound_globals.random = 0x2468ACE1UL;
	h2_sound_globals.time = 0.0;
	h2_sound_globals.loaded = TRUE;
	h2_sound_classes_halo2(TRUE);
	{
		unsigned long adpcm = 0;
		long i, copied = 0;

		for (i = 0; i < h2_sound_globals.source_count; i++)
		{
			adpcm += h2_sound_globals.sources[i].adpcm_bytes;
			copied += h2_sound_codec_is_copy(h2_sound_globals.sources[i].kind, h2_sound_globals.sources[i].channels,
				(long)h2_sound_globals.sources[i].rate, (long)h2_sound_globals.sources[i].out_rate,
				h2_sound_globals.sources[i].out_channels);
		}
		platform_log("h2 sound: %s: %ld stand-in sounds given Halo 2's (%ld by their own names; %ld of the table missing from the level, "
			"%ld Halo 2 sounds not found, %ld permutations skipped); %ld vessels (%ld of %ld script sounds), %ld emitters; %ld streams (%ld copied as they lie), "
			"%lu KB of Xbox ADPCM, tables %lu KB, %.1f ms (maps and gestalts opened %.1f, names %.1f)",
			map_name, applied, auto_rows, missing_stand_in, missing_h2, skipped_permutations, h2_sound_globals.vessel_count,
			script_sounds_carried, script_sound_count,
			h2_sound_globals.emitter_count, h2_sound_globals.source_count, copied, adpcm / 1024, h2_sound_globals.arena_bytes / 1024,
			(double)(vita_host_time_us() - started) / 1000.0, (double)(opened_at - started) / 1000.0, (double)(named_at - opened_at) / 1000.0);
	}
	if (silenced)
		platform_log("h2 sound: %s: %ld stand-in sounds Halo 2 has no sound for kept silent", map_name, silenced);
	h2_load_step("sounds: the emitters and looping sounds");
	/* (a check: HALO_H2_SOUND_TABLES_DUMP=<file>: the loaded tables written,
	the arena's words that point into it made offsets - two loads compared) */
	if (HALO_ENV_ONCE("HALO_H2_SOUND_TABLES_DUMP"))
		sound_tables_dump(HALO_ENV_ONCE("HALO_H2_SOUND_TABLES_DUMP"), map_name);
	/* (test: HALO_H2_MUSIC_SOLO=1 - every sound but the music silent, to
	hear and record it alone) */
	if (setting("HALO_H2_MUSIC_SOLO", 0))
	{
		struct tag_iterator iterator;
		long tag_index;

		tag_iterator_new(&iterator, SOUND_DEFINITION_TAG);
		while ((tag_index = tag_iterator_next(&iterator)) != NONE)
		{
			struct sound_definition *d = (struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, tag_index);

			if (d->sound_class != _sound_class_music)
				d->gain_modifier = 0.f;
		}
	}
	/* (test: HALO_H2_SOUND_SOLO_CLASS="<class>,<class>,..." - every sound
	not of those classes (this engine's numbers, Halo 2's for the first 36)
	silent, to measure a class's part of the mix) */
	if (HALO_ENV_ONCE("HALO_H2_SOUND_SOLO_CLASS"))
	{
		struct tag_iterator iterator;
		long tag_index;
		char const *list = HALO_ENV_ONCE("HALO_H2_SOUND_SOLO_CLASS");

		tag_iterator_new(&iterator, SOUND_DEFINITION_TAG);
		while ((tag_index = tag_iterator_next(&iterator)) != NONE)
		{
			struct sound_definition *d = (struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, tag_index);
			char const *cursor = list;
			boolean kept = FALSE;

			while (*cursor && !kept)
			{
				kept = atoi(cursor) == d->sound_class;
				while (*cursor && *cursor != ',')
					cursor++;
				if (*cursor == ',')
					cursor++;
			}
			if (!kept)
				d->gain_modifier = 0.f;
		}
	}
	voice_slots_resolve();
	custom_edition_sounds_h2_loaded();
	{
		unsigned long inflated = 0, evicted = 0;

		h2_cache_segment_counts(caches.cache[0], &inflated, &evicted);
		h2_cache_segment_counts(caches.cache[1], &inflated, &evicted);
		platform_log("h2 sound: the maps' chunks inflated %lu times (%lu pieces let go, budget %ld KB)", inflated, evicted,
			setting("HALO_H2_SOUND_SEGMENT_KB", H2_SOUND_SEGMENT_KB_DEFAULT));
	}

done:
	plausible_end();
	for (row_index = 0; row_index < 2; row_index++)
	{
		if (caches.gestalt[row_index])
			h2_gestalt_close(caches.gestalt[row_index]);
		if (caches.cache[row_index])
			h2_cache_close(caches.cache[row_index]);
	}
	/* (the chunks kept and the build's heap this load opened: let go, its
	blocks given back) */
	if (sound_heap_begun)
	{
		h2_cache_chunks_end();
		h2_build_heap_end();
	}
	free(pending);
	free(pending_permutations);
	free(sources);
	free(pool);
	free(candidates);
	free(sound_names);
	free(rows);
	free(plans);
	free(loop_plans);
	free(music_names);
	if (!h2_sound_globals.loaded)
	{
		if (h2_sound_globals.arena)
		{
			h2_level_window_free(h2_sound_globals.arena, h2_sound_globals.arena_bytes);
			h2_sound_globals.arena = NULL;
		}
		h2_sound_globals.sources = NULL;
		h2_sound_globals.source_count = 0;
		h2_sound_globals.vessel_count = 0;
		h2_sound_globals.emitter_count = 0;
		h2_sound_globals.loop_count = 0;
		h2_sound_globals.palette_loop_count = 0;
		h2_sound_globals.palette_environment_count = 0;
	h2_sound_globals.palette_environment_count = 0;
		close_files();
	}
}

/* Halo 2's own sound classes' limits (shared.map's sound\sound_classes,
0x5C a class on the Xbox: its sounds at once of one tag and of one tag from one object,
its preemption time and priority) set on this engine's classes of the same
numbers (0 to 35, and 44 to 47, the dialogue's) while a Halo 2 level's
sounds are loaded; Halo 1's again after. A weapon's fire 8 and 2 (Halo 1's 4
and 1) - a battle rifle's burst sound, a second long, plays on as the next
burst starts (with one an object, each burst cut the last off: choppy), as
an SMG's and plasma rifle's shots overlap -, a vehicle's engine 8 and 3,
footsteps 4 and 2. Without the table (an old map), the two classes below
(HALO_SOUND_TRACE=1 logs a sound cutting its own off) */
static struct
{
	short sound_class, per_definition, per_object;
} const h2_sound_class_limits[] =
{
	{ 4, 8, 2 },    /* weapon_fire */
	{ 6, 8, 2 },    /* weapon_reload */
};
#define H2_SOUND_CLASS_LIMIT_COUNT ((long)(sizeof(h2_sound_class_limits) / sizeof(h2_sound_class_limits[0])))
static struct sound_class_definition h2_sound_class_saved[SOUND_CLASS_COUNT];
static boolean h2_sound_class_limits_set = FALSE;

static boolean h2_sound_class_shared(long c)
{
	/* (sound_classes.c: a class this engine has not is unnamed - its
	sound_class_get asserts) */
	extern char const *sound_class_names[];

	return (c <= 35 || (c >= 44 && c <= 47)) && sound_class_names[c] && sound_class_names[c][0];
}

static void h2_sound_classes_halo2(boolean halo2)
{
	long i;

	/* (the mono 44.1 kHz channels: a Halo 2 map's sounds at their own rate,
	row_format) */
	{
		extern boolean sound_mono_44k_enabled, sound_stereo_3d_enabled;

		sound_mono_44k_enabled = halo2;
		sound_stereo_3d_enabled = halo2 && own_stereo();
		local_unplaced = halo2 && setting("HALO_H2_SOUND_LOCAL", 1) != 0;
		local_log = setting("HALO_H2_SOUND_DUMP", 0) != 0;
	}
	/* (HALO_H2_SOUND_CLASSES=0 keeps Halo 1's: a test's) */
	if (halo2 == h2_sound_class_limits_set || (halo2 && !setting("HALO_H2_SOUND_CLASSES", 1)))
		return;
	if (halo2)
	{
		for (i = 0; i < SOUND_CLASS_COUNT; i++)
		{
			if (h2_sound_class_shared(i))
				h2_sound_class_saved[i] = *sound_class_get((short)i);
		}
		if (classes.read)
		{
			for (i = 0; i < SOUND_CLASS_COUNT; i++)
			{
				struct sound_class_definition *definition;

				if (!h2_sound_class_shared(i) || classes.per_tag[i] < 1 || classes.per_tag[i] > 16 || classes.per_object[i] < 1 ||
					classes.per_object[i] > 16)
				{
					continue;
				}
				definition = sound_class_get((short)i);
				definition->maximum_number_per_definition = classes.per_tag[i];
				definition->maximum_number_per_object = classes.per_object[i];
				if (classes.preemption[i] >= 0 && classes.preemption[i] < 10000)
					definition->preemption_time = classes.preemption[i];
				definition->priority = classes.priority[i];
				/* the class's reverb send: this engine's channels send
				(1 - wet_gain) halved, so at most -6 dB; Halo 2's are
				decibels (HALO_H2_SOUND_REVERB_SEND=0 keeps Halo 1's) */
				if (setting("HALO_H2_SOUND_REVERB_SEND", 1))
				{
					float send = classes.reverb_db[i] <= -64.f ? 0.f : (float)pow(10.0, classes.reverb_db[i] / 20.0);

					definition->wet_gain = send >= 0.5f ? 0.f : 1.f - 2.f * send;
				}
			}
		}
		else
		{
			for (i = 0; i < H2_SOUND_CLASS_LIMIT_COUNT; i++)
			{
				struct sound_class_definition *definition = sound_class_get(h2_sound_class_limits[i].sound_class);

				definition->maximum_number_per_definition = h2_sound_class_limits[i].per_definition;
				definition->maximum_number_per_object = h2_sound_class_limits[i].per_object;
			}
		}
	}
	else
	{
		for (i = 0; i < SOUND_CLASS_COUNT; i++)
		{
			if (h2_sound_class_shared(i))
				*sound_class_get((short)i) = h2_sound_class_saved[i];
		}
	}
	h2_sound_class_limits_set = halo2;
	/* (and a sound stopped while it plays - its channel taken by another, or
	stopped by the game - fades out over a tenth of a second, as Halo 2's
	voices' envelopes let them, where this mixer's own fade is 5 ms: a battle
	rifle's burst's tail ends smoothly under the next;
	HALO_SOUND_STEAL_FADE_MS another length, 0 the mixer's own - a test's) */
	{
		extern long sound_steal_fade_milliseconds;
		extern unsigned long dsound_sdl_cut_fade_frames;

		sound_steal_fade_milliseconds = halo2 ? setting("HALO_SOUND_STEAL_FADE_MS", 100) : 0;
		dsound_sdl_cut_fade_frames = sound_steal_fade_milliseconds > 0 ? (unsigned long)sound_steal_fade_milliseconds * 48 : 0;
	}
	/* (and of a sound's like ones at its class's limit - an SMG's shots, two
	an object -, the one that has played longest gives its channel to the
	next, as in Halo 2, where this engine takes the first it finds: every
	shot then plays as long as the others, not one whole and the rest a
	shot's length; HALO_H2_SOUND_STEAL_OLDEST=0 this engine's - a test's) */
	{
		extern boolean sound_like_channel_oldest;

		sound_like_channel_oldest = halo2 && setting("HALO_H2_SOUND_STEAL_OLDEST", 1);
	}
	/* (and Halo 2's distance falloff - inverse distance to nothing at the
	maximum distance, its sound_get_distance_gain - in the sound manager and
	the SDL mixer; HALO_H2_SOUND_FALLOFF=0 keeps DirectSound's, held beyond
	the maximum: a test's) */
	{
		extern boolean sound_distance_falloff_halo2;
		extern int dsound_sdl_falloff_halo2;

		sound_distance_falloff_halo2 = halo2 && setting("HALO_H2_SOUND_FALLOFF", 1);
		dsound_sdl_falloff_halo2 = sound_distance_falloff_halo2;
	}
	/* (and a placed stereo sound's two channels summed into its one 3D
	voice at the sound mix's gain; HALO_H2_SOUND_STEREO_3D=0 keeps a channel
	a side: a test's) */
	{
		extern float dsound_sdl_stereo_3d_gain;

		dsound_sdl_stereo_3d_gain = halo2 && mix_read && own_stereo() && setting("HALO_H2_SOUND_STEREO_3D", 1) ?
			db_to_gain(mix_stereo_to_3d_db) : 0.f;
		if (halo2 && setting("HALO_H2_SOUND_DUMP", 0))
		{
			platform_log("h2 sound: the sound mix's stereo to 3D gain: %s%.1f dB", mix_read ? "" : "none read, ",
				mix_read ? mix_stereo_to_3d_db : 0.f);
		}
	}
	/* (and Halo 2's Doppler shift in the SDL mixer; HALO_H2_SOUND_DOPPLER=0
	keeps DirectSound's: a test's) */
	{
		extern int dsound_sdl_doppler_halo2;

		dsound_sdl_doppler_halo2 = halo2 && setting("HALO_H2_SOUND_DOPPLER", 1);
	}
}

/* (the tables a level that went had: kept until the sound cache has let go
of their permutations - sound_cache_close, after h2_sounds_unloaded, reads
each cached permutation it deletes -, then freed by h2_sounds_released) */
static struct
{
	byte *arena;
	unsigned long bytes;
} h2_sound_retired;

void h2_sounds_released(void)
{
	if (h2_sound_retired.arena)
		h2_level_window_free(h2_sound_retired.arena, h2_sound_retired.bytes);
	h2_sound_retired.arena = NULL;
	h2_sound_retired.bytes = 0;
}

static void sound_jobs_stop(void);

void h2_sounds_unloaded(void)
{
	if (!h2_sound_globals.loaded && !h2_sound_globals.arena)
		return;
	/* (the decoding threads first: they read these) */
	custom_edition_sounds_stop();
	sound_jobs_stop();
	close_files();
	if (h2_voice.gestalt)
		h2_gestalt_close(h2_voice.gestalt);
	memset(&h2_voice, 0, sizeof(h2_voice));
	h2_sounds_released();
	h2_sound_retired.arena = h2_sound_globals.arena;
	h2_sound_retired.bytes = h2_sound_globals.arena_bytes;
	h2_sound_globals.arena = NULL;
	h2_sound_globals.arena_bytes = 0;
	h2_sound_globals.sources = NULL;
	h2_sound_globals.chunks = NULL;
	h2_sound_globals.source_count = 0;
	h2_sound_globals.work = NULL;
	h2_sound_globals.dat_bytes = 0;
	h2_sound_globals.vessel_count = 0;
	h2_sound_globals.emitter_count = 0;
	h2_sound_globals.loop_count = 0;
	h2_sound_globals.palette_loop_count = 0;
	h2_sound_globals.palette_environment_count = 0;
	h2_sound_globals.loaded = FALSE;
	memset(&h2_object_loops, 0, sizeof(h2_object_loops));
	radio_permutation_count = 0;
	h2_sound_classes_halo2(FALSE);
}

/* ---------- the world: ambience, the announcer and the hooks */

boolean h2_sound_script_sound(
	char const *h2_name,
	long *tag_index,
	real *seconds)
{
	long v;

	*tag_index = NONE;
	*seconds = 0.f;
	if (!h2_sound_globals.loaded || !h2_name)
		return FALSE;
	for (v = 0; v < h2_sound_globals.vessel_count; v++)
	{
		struct vessel const *vessel = &h2_sound_globals.vessels[v];
		struct sound_definition *d;

		if (strcmp(vessel->name, bare(h2_name)))
			continue;
		d = (struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, vessel->tag_index);
		if (d->pitch_ranges.count < 1)
			return FALSE;
		{
			struct sound_pitch_range *range = TAG_BLOCK_GET_ELEMENT(&d->pitch_ranges, 0, struct sound_pitch_range);
			long k = vessel->permutation;

			if (k == NONE || k >= range->permutations.count)
				k = 0;
			if (range->permutations.count < 1)
				return FALSE;
			range->forced_permutation_index = vessel->permutation != NONE ? (short)k : NONE;
			*seconds = (real)permutation_seconds(d, k);
		}
		*tag_index = vessel->tag_index;
		return TRUE;
	}
	return FALSE;
}

long h2_sound_looping(
	char const *h2_name)
{
	long i;

	if (!h2_sound_globals.loaded || !h2_name)
		return NONE;
	for (i = 0; i < h2_sound_globals.loop_count; i++)
	{
		if (!strcmp(h2_sound_globals.loops[i].name, h2_name))
			return h2_sound_globals.loops[i].tag_index;
	}
	return NONE;
}

long h2_sound_menu_music(void)
{
	return h2_sound_globals.menu_music[0] ? h2_sound_looping(h2_sound_globals.menu_music) : NONE;
}

long h2_sound_vessel(
	char const *h2_name)
{
	long v;

	if (!h2_sound_globals.loaded || !h2_name)
		return NONE;
	for (v = 0; v < h2_sound_globals.vessel_count; v++)
	{
		if (!strcmp(h2_sound_globals.vessels[v].name, bare(h2_name)))
			return h2_sound_globals.vessels[v].tag_index;
	}
	return NONE;
}

/* the length in seconds of permutation `k` of a sound tag's one range */
static double permutation_seconds(struct sound_definition const *d, long k)
{
	struct sound_pitch_range const *range = TAG_BLOCK_GET_ELEMENT(&d->pitch_ranges, 0, struct sound_pitch_range);
	double frames = 0.0;
	long links = 0;

	/* (a long one made a chain, custom_edition_sounds.c: all its links) */
	while (k >= 0 && k < range->permutations.count && links++ < range->permutations.count)
	{
		struct sound_permutation const *permutation = TAG_BLOCK_GET_ELEMENT(&range->permutations, k, struct sound_permutation);

		frames += (double)(permutation->sample_buffer_size / ((uint32_t)XBOX_ADPCM_BLOCK_BYTES * (uint32_t)(d->encoding == 1 ? 2 : 1))) *
			XBOX_ADPCM_BLOCK_SAMPLES;
		if (!TEST_FLAG(d->flags, _sound_definition_linked_permutations_bit))
			break;
		k = permutation->next_permutation_index;
	}
	return frames / (d->sample_rate == 1 ? 44100.0 : 22050.0);
}

/* one of a vessel's permutations started: at a place, or unspatialized; the
seconds it lasts, 0 if it could not be heard (too far) */
/* a vessel's sound played on an object (at its origin) at a gain: its
length in seconds, 0 when not played; its sound index */
static double object_fire(long tag_index, long object_index, real gain, long *sound_index)
{
	struct sound_definition *d;
	struct sound_pitch_range *range;
	real_point3d origin = { 0.0f, 0.0f, 0.0f };
	real_vector3d forward = { 1.0f, 0.0f, 0.0f };
	long k;

	*sound_index = NONE;
	if (tag_index == NONE)
		return 0.0;
	d = (struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, tag_index);
	if (d->pitch_ranges.count < 1)
		return 0.0;
	range = TAG_BLOCK_GET_ELEMENT(&d->pitch_ranges, 0, struct sound_pitch_range);
	if (range->permutations.count < 1)
		return 0.0;
	k = (long)(random_unit() * (double)range->permutations.count);
	if (k >= range->permutations.count)
		k = range->permutations.count - 1;
	range->forced_permutation_index = (short)k;
	*sound_index = object_impulse_sound_new_gain(object_index, tag_index, 0, &origin, &forward, 1.f, gain);
	if (*sound_index == NONE)
	{
		range->forced_permutation_index = NONE;
		return 0.0;
	}
	return permutation_seconds(d, k);
}

/* the sound vessel_fire started last (NONE none) */
static long vessel_fire_sound = NONE;

static double vessel_fire(long tag_index, real_point3d const *position, boolean unspatialized, real gain)
{
	struct sound_definition *d;
	struct sound_pitch_range *range;
	long k, sound;

	if (tag_index == NONE)
		return 0.0;
	d = (struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, tag_index);
	if (d->pitch_ranges.count < 1)
		return 0.0;
	range = TAG_BLOCK_GET_ELEMENT(&d->pitch_ranges, 0, struct sound_pitch_range);
	if (range->permutations.count < 1)
		return 0.0;
	/* (the one picked here, so that its length is known) */
	k = (long)(random_unit() * (double)range->permutations.count);
	if (k >= range->permutations.count)
		k = range->permutations.count - 1;
	range->forced_permutation_index = (short)k;
	if (unspatialized)
	{
		sound = unspatialized_impulse_sound_new_gain(tag_index, 1.f, gain);
	}
	else
	{
		struct sound_location location;

		memset(&location, 0, sizeof(location));
		location.position = *position;
		/* (a direction that is a direction: the sound manager asserts it) */
		location.forward.i = 1.f;
		scenario_location_from_point(&location.game_location, position);
		/* (a place outside the structure has no cluster to be heard from) */
		if (location.game_location.cluster_index == NONE)
		{
			range->forced_permutation_index = NONE;
			return 0.0;
		}
		sound = unattached_impulse_sound_new_gain(tag_index, &location, 1.f, gain);
	}
	vessel_fire_sound = sound;
	if (sound == NONE)
	{
		range->forced_permutation_index = NONE;
		return 0.0;
	}
	return permutation_seconds(d, k);
}

/* the name of the background sound palette entry of the first local player's cluster ("" if none) */
static char const *listener_ambience(void)
{
	struct structure_bsp *bsp = global_structure_bsp_get();
	long player = local_player_get_player_index(0);
	struct observer_result const *camera;
	struct structure_cluster *cluster;

	if (player == NONE || !bsp)
		return "";
	camera = observer_get_camera(0);
	if (camera->location.cluster_index == NONE || camera->location.cluster_index >= bsp->clusters.count)
		return "";
	cluster = TAG_BLOCK_GET_ELEMENT(&bsp->clusters, camera->location.cluster_index, struct structure_cluster);
	if (cluster->background_sound_palette_index < 0 || cluster->background_sound_palette_index >= bsp->background_sound_palette.count)
		return "";
	return (char const *)TAG_BLOCK_GET_ELEMENT(&bsp->background_sound_palette, cluster->background_sound_palette_index,
		struct structure_background_sound_palette_entry);
}

void h2_sounds_update(
	real dt)
{
	long i;

	/* (a Halo 3 level's own sound: h3_sound1.c) */
	{
		void h3_sound1_update(real dt);

		h3_sound1_update(dt);
	}
	if (!h2_sound_globals.loaded || global_structure_bsp_tag_index_get() == NONE)
		return;
	/* (a checkpoint revert - the game time goes back - stops every
	sound (game_state.c's sound_stop_all): the loops, the scenery and the
	machines are started again at once, the radio's queue emptied) */
	{
		static long last_tick = -1;
		long tick = game_time_get();

		if (last_tick >= 0 && tick < last_tick && h2_sound_object_loops())
		{
			long k, voices = 0;

			for (k = 0; k < OBJECT_LOOP_VOICES; k++)
			{
				if (h2_object_loops.voices[k].used)
				{
					h2_object_loops.voices[k].sound_index = NONE;
					h2_object_loops.voices[k].next_time = h2_sound_globals.time;
					voices++;
				}
			}
			for (k = 0; k < h2_sound_globals.emitter_count; k++)
			{
				struct emitter *e = &h2_sound_globals.emitters[k];

				e->sound_index = NONE;
				if (e->loop || e->follow_name)
					e->next_time = h2_sound_globals.time;
			}
			memset(radio_static_queue, 0, sizeof(radio_static_queue));
			memset(&radio_bed, 0, sizeof(radio_bed));
			if (object_loops_log())
				platform_log("h2 objloop: revert (tick %ld -> %ld): %ld voices and %ld emitters started again at %.1f s", last_tick, tick,
					voices, h2_sound_globals.emitter_count, h2_sound_globals.time);
		}
		last_tick = tick;
	}
	palette_update();
	/* (test: HALO_H2_SOUND_BURST="<seconds>:<count>:<every ms>:<sound tag>"
	starts the sound unplaced `count` times, one each `every` ms from then:
	what a shower of casings or a vehicle's gravel asks for, for the
	promotions; logged with HALO_H2_SOUND_DUMP=2) */
	{
		static long burst_started = -1, burst_tag = NONE;
		static double burst_at, burst_every;
		static long burst_count;
		char const *burst = HALO_ENV_ONCE("HALO_H2_SOUND_BURST");

		if (burst && burst_started < 0)
		{
			double seconds = 0.0, every = 0.0;
			long count = 0;
			int used = 0;

			burst_started = 0;
			if (sscanf(burst, "%lf:%ld:%lf:%n", &seconds, &count, &every, &used) == 3 && used > 0 &&
				(burst_tag = tag_loaded(SOUND_DEFINITION_TAG, burst + used)) != NONE)
			{
				burst_at = seconds;
				burst_count = count;
				burst_every = every / 1000.0;
			}
			else
			{
				platform_log("h2 sound: HALO_H2_SOUND_BURST: no such sound in %s", burst);
			}
		}
		while (burst_tag != NONE && burst_started < burst_count && h2_sound_globals.time >= burst_at + (double)burst_started * burst_every)
		{
			unspatialized_impulse_sound_new_gain(burst_tag, 1.f, 1.f);
			burst_started++;
		}
	}
	/* (test: HALO_H2_LOOP_TEST="<seconds>:<looping sound>[;<seconds>:[stop=|alt=|noalt=|scale=<x>=]<looping sound>...]"
	starts each then, as sound_looping_start would - a cue the level's play
	does not reach headless -, or stops it / sets its alternate / its scale
	as the scripts' functions would) */
	{
		static char const *test;
		static long test_cue;
		char const *setting_text = HALO_ENV_ONCE("HALO_H2_LOOP_TEST");

		if (setting_text && test != setting_text)
		{
			test = setting_text;
			test_cue = 0;
		}
		while (test && test_cue >= 0)
		{
			char const *cue = test;
			char const *colon, *end, *name;
			char what[16] = "start", loop_name[160];
			double at;
			long tag_index, k;

			for (k = 0; k < test_cue && cue; k++)
				cue = strchr(cue, ';') ? strchr(cue, ';') + 1 : NULL;
			if (!cue || !*cue || !(colon = strchr(cue, ':')))
			{
				test_cue = -1;
				break;
			}
			at = atof(cue);
			if (h2_sound_globals.time + (double)dt < at)
				break;
			name = colon + 1;
			/* (the kind before the name, '=' between - no spaces: the harness
			passes the setting through a word list) */
			if (!strncmp(name, "stop=", 5) || !strncmp(name, "alt=", 4) || !strncmp(name, "noalt=", 6) || !strncmp(name, "scale=", 6))
			{
				snprintf(what, sizeof(what), "%.*s", (int)(strchr(name, '=') - name), name);
				name = strchr(name, '=') + 1;
				if (!strcmp(what, "scale"))
					name = strchr(name, '=') ? strchr(name, '=') + 1 : name;
			}
			end = strchr(name, ';');
			snprintf(loop_name, sizeof(loop_name), "%.*s", end ? (int)(end - name) : (int)strlen(name), name);
			tag_index = h2_sound_looping(loop_name);
			platform_log("h2 sound: test: %s %s at %.1f s (%s)", what, loop_name, h2_sound_globals.time,
				tag_index != NONE ? tag_get_name(tag_index) : "not carried");
			if (tag_index != NONE)
			{
				if (!strcmp(what, "stop"))
					scripted_looping_sound_stop(tag_index);
				else if (!strcmp(what, "alt"))
					scripted_looping_sound_set_alternate(tag_index, TRUE);
				else if (!strcmp(what, "noalt"))
					scripted_looping_sound_set_alternate(tag_index, FALSE);
				else if (!strcmp(what, "scale"))
					scripted_looping_sound_set_scale(tag_index, (real)atof(colon + 7));
				else
					scripted_looping_sound_start(tag_index, NONE, 1.f);
			}
			test_cue++;
		}
	}
	object_loops_update();
	radio_static_update();
	if (!h2_sound_globals.emitter_count)
	{
		h2_sound_globals.time += (double)dt;
		return;
	}
	h2_sound_globals.time += (double)dt;
	/* (the dump: the listener's cluster's background sound, which this
	engine plays - the bed; game_sound.c) */
	if (setting("HALO_H2_SOUND_DUMP", 0))
	{
		extern long game_sound_background_looping_sound_index(void);
		extern short game_looping_sound_state(long looping_sound_index);
		char const *name = listener_ambience();
		static double said_at = -10.0;

		if (strncmp(name, h2_sound_globals.ambience_name, sizeof(h2_sound_globals.ambience_name) - 1) ||
			h2_sound_globals.time - said_at >= 10.0)
		{
			long index = game_sound_background_looping_sound_index();

			snprintf(h2_sound_globals.ambience_name, sizeof(h2_sound_globals.ambience_name), "%s", name);
			platform_log("h2 sound: the listener's background sound is \"%s\" at %.1f s (looping sound %08lx, state %d)", name,
				h2_sound_globals.time, (unsigned long)index, (int)game_looping_sound_state(index));
			said_at = h2_sound_globals.time;
		}
	}
	for (i = 0; i < h2_sound_globals.emitter_count; i++)
	{
		struct emitter *e = &h2_sound_globals.emitters[i];
		double length;

		/* (a named machine's loop: on its object while it exists, from the
		tick it is made; stopped as it goes) */
		if (e->follow_name)
		{
			long object_index = object_index_from_name_index((short)(e->follow_name - 1));

			if (object_index != e->object_index)
			{
				if (e->sound_index != NONE)
					sound_stop_impulse(e->sound_index);
				e->sound_index = NONE;
				e->object_index = object_index;
				e->next_time = h2_sound_globals.time;
			}
			if (object_index == NONE || h2_sound_globals.time < e->next_time)
				continue;
			length = object_fire(h2_sound_globals.vessels[e->vessel].tag_index, object_index, e->gain, &e->sound_index);
			if (setting("HALO_H2_SOUND_DUMP", 0))
			{
				platform_log("h2 sound: %s on %08lx (name %d) at %.1f s: %.1f s long, gain %.2f", h2_sound_globals.vessels[e->vessel].name,
					(unsigned long)object_index, (int)e->follow_name - 1, h2_sound_globals.time, length, e->gain);
			}
			e->next_time = h2_sound_globals.time + (length > 0.0 ? length - 0.04 : 0.3);
			continue;
		}
		/* (a sound scenery's loop stopped when the listener goes
		beyond its maximum distance, not left to run out) */
		if (e->loop && e->sound_index != NONE && h2_sound_object_loops() && !e->unspatialized)
		{
			struct sound_definition const *d = sound_definition_get(h2_sound_globals.vessels[e->vessel].tag_index);

			if (listeners_distance(&e->position) > sound_maximum_distance(d) + 1.f)
			{
				sound_stop_impulse(e->sound_index);
				e->sound_index = NONE;
				e->next_time = h2_sound_globals.time + 0.3;
				if (object_loops_log())
					platform_log("h2 objloop: stop scenery %s at %.1f s (out of range)", h2_sound_globals.vessels[e->vessel].name, h2_sound_globals.time);
				continue;
			}
		}
		if (h2_sound_globals.time < e->next_time)
			continue;
		/* (a loop beyond every listener's range not started - the
		stop above would cut it again: no start/stop flapping) */
		if (e->loop && h2_sound_object_loops() && !e->unspatialized &&
			listeners_distance(&e->position) > sound_maximum_distance(sound_definition_get(h2_sound_globals.vessels[e->vessel].tag_index)))
		{
			e->next_time = h2_sound_globals.time + 0.3;
			continue;
		}
		length = vessel_fire(h2_sound_globals.vessels[e->vessel].tag_index, &e->position, e->unspatialized, e->gain);
		e->sound_index = length > 0.0 ? vessel_fire_sound : NONE;
		/* (HALO_H2_SOUND_DUMP=2: each start, with the camera's distance) */
		if (setting("HALO_H2_SOUND_DUMP", 0) >= 2)
		{
			struct observer_result const *camera = observer_get_camera(0);
			real x = camera->position.x - e->position.x, y = camera->position.y - e->position.y, z = camera->position.z - e->position.z;

			platform_log("h2 sound: emitter %ld %s at %.1f s: %s, %.1f s long, gain %.2f, %.1f away", i,
				h2_sound_globals.vessels[e->vessel].name, h2_sound_globals.time, length > 0.0 ? "started" : "not heard", length, e->gain,
				sqrt(x * x + y * y + z * z));
		}
		if (length <= 0.0)
		{
			/* (out of hearing: looked at again soon) */
			e->next_time = h2_sound_globals.time + 0.3;
		}
		else if (e->loop)
		{
			e->next_time = h2_sound_globals.time + length - 0.04;
		}
		else
		{
			double span = (double)e->period_maximum - (double)e->period_minimum;

			e->next_time = h2_sound_globals.time + (double)e->period_minimum + random_unit() * (span > 0.0 ? span : 0.0);
		}
	}
}

/* whether the level has this Halo 2 sound (tests) */
boolean h2_sound_exists(char const *h2_name)
{
	return h2_sound_vessel(h2_name) != NONE;
}

boolean h2_sound_play_at(
	char const *h2_name,
	real_point3d const *position)
{
	long tag_index = h2_sound_vessel(h2_name);

	return tag_index != NONE && position && vessel_fire(tag_index, position, FALSE, 1.f) > 0.0;
}

/* the permutations radio lines have played as (dsound_sdl.c filters them) */
static void const *radio_permutations[1024];
static long radio_permutation_count;

boolean h2_sound_permutation_radio(void const *permutation)
{
	long k;

	for (k = 0; permutation && k < radio_permutation_count; k++)
	{
		if (radio_permutations[k] == permutation)
			return TRUE;
	}
	return FALSE;
}

static void radio_permutation_mark(void const *permutation)
{
	if (HALO_ENV_ONCE("HALO_H2_CINEMATIC_LOG"))
		platform_log("h2 sound: radio permutation %p marked", permutation);
	if (!h2_sound_permutation_radio(permutation) && radio_permutation_count < (long)NUMBEROF(radio_permutations))
		radio_permutations[radio_permutation_count++] = permutation;
}

/* a script's sound_impulse_start_effect radio_*: every permutation of its tag
that its name's line may be, as h2_sound_play_on_object picks it */
void h2_sound_radio_mark(char const *h2_name, long tag_index)
{
	struct sound_definition *d = tag_index != NONE ? (struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, tag_index) : NULL;
	struct sound_pitch_range *range;
	long v, k;

	if (!d || d->pitch_ranges.count < 1)
		return;
	range = TAG_BLOCK_GET_ELEMENT(&d->pitch_ranges, 0, struct sound_pitch_range);
	for (v = 0; v < h2_sound_globals.vessel_count; v++)
	{
		if (h2_sound_globals.vessels[v].tag_index == tag_index && !strcmp(h2_sound_globals.vessels[v].name, bare(h2_name)) &&
			h2_sound_globals.vessels[v].permutation != NONE && h2_sound_globals.vessels[v].permutation < range->permutations.count)
		{
			radio_permutation_mark(TAG_BLOCK_GET_ELEMENT(&range->permutations, h2_sound_globals.vessels[v].permutation,
				struct sound_permutation));
			return;
		}
	}
	for (k = 0; k < range->permutations.count; k++)
		radio_permutation_mark(TAG_BLOCK_GET_ELEMENT(&range->permutations, k, struct sound_permutation));
}

/* a Halo 2 sound played unspatialized (a radio line: heard wherever its
speaker is), its permutation as h2_sound_play_on_object picks it */
long h2_sound_play_unspatialized(
	char const *h2_name,
	real *seconds)
{
	h2_sound_radio_mark(h2_name, h2_sound_vessel(h2_name));
	return h2_sound_play_on_object(h2_name, H2_SOUND_UNSPATIALIZED, seconds);
}

long h2_sound_play_on_object(
	char const *h2_name,
	long object_index,
	real *seconds)
{
	long tag_index = h2_sound_vessel(h2_name), k, sound;
	struct sound_definition *d;
	struct sound_pitch_range *range;
	real_point3d origin = { 0.0f, 0.0f, 0.0f };
	real_vector3d forward = { 1.0f, 0.0f, 0.0f };

	if (seconds)
		*seconds = 0.0f;
	/* (else a sound of the level's own named for it: sound\\h2\\<name>) */
	if (tag_index == NONE && h2_sound_globals.loaded && h2_name)
	{
		char name[256];

		snprintf(name, sizeof(name), "sound\\h2\\%s", bare(h2_name));
		tag_index = tag_loaded(SOUND_DEFINITION_TAG, name);
	}
	if (tag_index == NONE || object_index == NONE)
		return NONE;
	d = (struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, tag_index);
	if (d->pitch_ranges.count < 1)
		return NONE;
	range = TAG_BLOCK_GET_ELEMENT(&d->pitch_ranges, 0, struct sound_pitch_range);
	if (range->permutations.count < 1)
		return NONE;
	/* (the one picked here, so that its length is known: a script group's
	line its own permutation - a line of a group is one permutation of a pool
	sound, the others other lines -, any other's at random) */
	k = (long)(random_unit() * (double)range->permutations.count);
	if (k >= range->permutations.count)
		k = range->permutations.count - 1;
	{
		long v;

		for (v = 0; v < h2_sound_globals.vessel_count; v++)
		{
			if (h2_sound_globals.vessels[v].tag_index == tag_index && !strcmp(h2_sound_globals.vessels[v].name, bare(h2_name)))
			{
				if (h2_sound_globals.vessels[v].permutation != NONE && h2_sound_globals.vessels[v].permutation < range->permutations.count)
					k = h2_sound_globals.vessels[v].permutation;
				break;
			}
		}
	}
	range->forced_permutation_index = (short)k;
	sound = object_index == H2_SOUND_UNSPATIALIZED ? unspatialized_impulse_sound_new(tag_index, 1.f) :
		object_impulse_sound_new(object_index, tag_index, 0, &origin, &forward, 1.f);
	if (sound == NONE)
	{
		range->forced_permutation_index = NONE;
		return NONE;
	}
	if (seconds)
		*seconds = (real)permutation_seconds(d, k);
	return sound;
}

boolean h2_sound_machine_event(
	char const *machine,
	int event,
	real_point3d const *position)
{
	long m;

	if (!machine)
		return FALSE;
	for (m = 0; machine_events[m].machine; m++)
	{
		if (machine_events[m].event == event && strstr(machine, machine_events[m].machine))
			return h2_sound_play_at(machine_events[m].sound, position);
	}
	return FALSE;
}

/* ---- the AI's voices' slots (h2_dialogue.c) */

/* the gestalt of the level's cache the scripts keep open, opened as a voice
first speaks */
static struct h2_gestalt *voice_gestalt(struct h2_cache **cache_out)
{
	struct h2_cache *cache = h2_scripts_cache();

	*cache_out = cache;
	if (!cache)
		return NULL;
	if (h2_voice.gestalt && h2_voice.gestalt_cache == cache)
		return h2_voice.gestalt;
	if (h2_voice.gestalt)
		h2_gestalt_close(h2_voice.gestalt);
	h2_voice.gestalt = h2_gestalt_open(cache);
	h2_voice.gestalt_cache = cache;
	return h2_voice.gestalt;
}

/* the slots made: each seed's vessel (its group's tag and permutation) */
static void voice_slots_resolve(void)
{
	long i, v, made = 0;

	for (i = 0; i < h2_voice.count; i++)
	{
		h2_voice.slots[i].permutation = NULL;
		h2_voice.slots[i].sound_tag = NONE;
		for (v = 0; v < h2_sound_globals.vessel_count; v++)
		{
			struct vessel const *vessel = &h2_sound_globals.vessels[v];
			struct sound_definition *d;
			struct sound_pitch_range *range;

			if (strcmp(vessel->name, h2_voice.names[i]) || vessel->permutation == NONE)
				continue;
			d = (struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, vessel->tag_index);
			if (d->pitch_ranges.count < 1)
				break;
			range = TAG_BLOCK_GET_ELEMENT(&d->pitch_ranges, 0, struct sound_pitch_range);
			if (vessel->permutation >= range->permutations.count)
				break;
			h2_voice.slots[i].permutation = TAG_BLOCK_GET_ELEMENT(&range->permutations, vessel->permutation, struct sound_permutation);
			h2_voice.slots[i].tag_index = vessel->tag_index;
			h2_voice.slots[i].index = (short)vessel->permutation;
			made++;
			break;
		}
	}
	if (h2_voice.count)
		platform_log("h2 sound: %ld of %ld voice slots made", made, h2_voice.count);
}

/* (h2_sound_stream) a slot's source for a permutation's key, and its chunks */
static struct source const *voice_source_find(unsigned long pad, uint32_t dat_offset, uint32_t raw_bytes)
{
	long i;

	for (i = 0; i < h2_voice.count; i++)
	{
		struct source const *s = &h2_voice.sources[i];

		if (h2_voice.slots[i].sound_tag != NONE && s->dat_offset == dat_offset && s->raw_bytes == raw_bytes && permutation_pad(s) == pad)
			return s;
	}
	return NULL;
}

real h2_sound_voice_seconds(
	long voice_tag,
	long sound_tag)
{
	struct h2_cache *cache;
	struct h2_gestalt *gestalt = voice_gestalt(&cache);
	struct h2_cache_tag t;
	struct h2_snd snd;
	struct h2_snd_range range;
	int channels;
	long rate, k;
	real best = 0.0f;

	(void)voice_tag;
	if (!gestalt || sound_tag == NONE || !h2_cache_tag_get(cache, sound_tag, &t) || t.group_tag != 'snd!' ||
		!h2_gestalt_sound(gestalt, t.address, &snd) || snd.range_count < 1 || !h2_gestalt_range(gestalt, snd.first_range, &range))
	{
		return 0.0f;
	}
	channels = h2_gestalt_codec_channels(snd.codec);
	rate = h2_gestalt_codec_rate(snd.codec);
	if (!channels || !rate)
		return 0.0f;
	for (k = 0; k < range.permutation_count; k++)
	{
		struct h2_snd_permutation permutation;
		real seconds;

		if (!h2_gestalt_permutation(gestalt, range.first_permutation + k, 0, &permutation))
			continue;
		seconds = (real)((double)permutation.decoded_bytes / (2.0 * channels) / (double)rate);
		if (seconds > best)
			best = seconds;
	}
	return best;
}

long h2_sound_voice_play(
	long voice_tag,
	long sound_tag,
	long unit_index,
	short *last_permutation,
	long last_time,
	long repetition_ticks,
	real *seconds)
{
	struct h2_cache *cache;
	struct h2_gestalt *gestalt = voice_gestalt(&cache);
	struct h2_cache_tag t;
	struct h2_snd snd;
	struct h2_snd_range range;
	struct h2_snd_permutation permutation;
	struct voice_slot *slot = NULL;
	long k, i, now = game_time_get();
	real_point3d origin = { 0.0f, 0.0f, 0.0f };
	real_vector3d forward = { 1.0f, 0.0f, 0.0f };
	struct sound_definition *d;
	struct sound_pitch_range *group_range;
	long sound;

	(void)voice_tag;
	if (seconds)
		*seconds = 0.0f;
	if (!h2_sound_globals.loaded || !gestalt || sound_tag == NONE || unit_index == NONE || !h2_voice.count)
		return NONE;
	if (!h2_cache_tag_get(cache, sound_tag, &t) || t.group_tag != 'snd!' || !h2_gestalt_sound(gestalt, t.address, &snd) || snd.range_count < 1 ||
		!h2_gestalt_range(gestalt, snd.first_range, &range) || range.permutation_count < 1)
	{
		return NONE;
	}
	/* the permutation: another than the last within the sound's repetition
	delay (Halo 2's, minutes) */
	k = (long)(random_unit() * (double)range.permutation_count);
	if (k >= range.permutation_count)
		k = range.permutation_count - 1;
	if (range.permutation_count > 1 && last_permutation && *last_permutation == k && (last_time == NONE || now - last_time < repetition_ticks))
		k = (k + 1 + (long)(random_unit() * (double)(range.permutation_count - 1))) % range.permutation_count;
	/* the slot: the one bound to this already, else the oldest free one */
	for (i = 0; i < h2_voice.count; i++)
	{
		if (h2_voice.slots[i].permutation && h2_voice.slots[i].sound_tag == sound_tag && h2_voice.slots[i].sound_permutation == k)
		{
			slot = &h2_voice.slots[i];
			break;
		}
	}
	if (!slot)
	{
		for (i = 0; i < h2_voice.count; i++)
		{
			struct voice_slot *candidate = &h2_voice.slots[i];

			if (!candidate->permutation)
				continue;
			if (candidate->permutation->unknown0 != NONE && sound_cache_sound_in_use(candidate->permutation))
				continue;
			if (!slot || candidate->bound_time < slot->bound_time)
				slot = candidate;
		}
		if (!slot)
		{
			h2_voice.refused++;
			return NONE;
		}
		{
			struct source made[1];
			long made_count = 0, pool_count = 0, source;
			struct h2_sound_codec_chunk pool[H2_SOUND_MAXIMUM_CHUNKS];
			struct sound_permutation *p = slot->permutation;
			size_t length;
			char const *bare_name;

			if (!h2_gestalt_permutation(gestalt, range.first_permutation + k, 0, &permutation) || permutation.chunk_count > VOICE_SLOT_CHUNKS)
			{
				h2_voice.refused++;
				return NONE;
			}
			source = source_add(made, &made_count, pool, &pool_count, gestalt, &snd, &permutation, 1, H2_SOUND_OUTPUT_RATE, SHORT_PERMUTATION_BYTES, 0);
			if (source == NONE)
			{
				h2_voice.refused++;
				if (HALO_ENV_ONCE("HALO_H2_VOICE_LOG"))
					platform_log("h2 sound: voice line %s: no source: %s", h2_cache_tag_name(cache, sound_tag), source_why);
				return NONE;
			}
			/* (its old samples let go of the sound cache) */
			if (p->unknown0 != NONE)
				sound_cache_sound_delete(p);
			i = slot - h2_voice.slots;
			slot->sound_tag = NONE;
			memcpy(&h2_voice.chunks[i * VOICE_SLOT_CHUNKS], pool, (size_t)pool_count * sizeof(pool[0]));
			made[0].first_chunk = (uint16_t)(i * VOICE_SLOT_CHUNKS);
			made[0].permutation = p;
			h2_voice.sources[i] = made[0];
			bare_name = h2_cache_tag_name(cache, sound_tag);
			length = strlen(bare_name);
			memset(p->name, 0, sizeof(p->name));
			strncpy(p->name, length > 28 ? bare_name + length - 28 : bare_name, sizeof(p->name) - 1);
			p->skip_fraction = 0.f;
			p->gain = permutation.gain_db >= -64.f && permutation.gain_db <= 12.f ? db_to_gain(permutation.gain_db) : 1.f;
			p->compression = H2_SOUND_PERMUTATION_COMPRESSION;
			p->next_permutation_index = NONE;
			p->sample_buffer_size = made[0].adpcm_bytes;
			memset(&p->samples, 0, sizeof(p->samples));
			p->samples.size = (long)made[0].raw_bytes;
			p->samples.pad = permutation_pad(&made[0]);
			p->samples.file_offset = (long)made[0].dat_offset;
			slot->sound_tag = sound_tag;
			slot->sound_permutation = (short)k;
			h2_voice.binds++;
		}
	}
	slot->bound_time = now;
	d = (struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, slot->tag_index);
	if (d->pitch_ranges.count < 1)
		return NONE;
	group_range = TAG_BLOCK_GET_ELEMENT(&d->pitch_ranges, 0, struct sound_pitch_range);
	group_range->forced_permutation_index = slot->index;
	sound = object_impulse_sound_new(unit_index, slot->tag_index, 0, &origin, &forward, 1.f);
	if (sound == NONE)
	{
		group_range->forced_permutation_index = NONE;
		return NONE;
	}
	if (seconds)
	{
		struct source const *made = &h2_voice.sources[slot - h2_voice.slots];

		*seconds = made->rate ? (real)((double)made->frames / (double)made->rate) : 0.0f;
	}
	if (last_permutation)
		*last_permutation = (short)k;
	h2_voice.plays++;
	if (HALO_ENV_ONCE("HALO_H2_VOICE_LOG"))
		platform_log("h2 voice: %s permutation %ld in slot %ld (%s)", h2_cache_tag_name(cache, sound_tag), k, (long)(slot - h2_voice.slots),
			sound != NONE ? "playing" : "not heard");
	return sound;
}

/* A unit's pain or death sound: a Halo 2 Elite's (the unit's definition tag has "elite" in its name) is
the Elite's own voice, the sound the unit would have otherwise for all else. */
long h2_sound_voice(
	char const *unit_definition_name,
	short vocalization_type,
	long sound_definition_index)
{
	char const *name;
	long tag_index;

	if (!h2_sound_globals.loaded || !unit_definition_name || !strstr(unit_definition_name, "elite"))
		return sound_definition_index;
	/* (the vocalization types: 6-13 pains and screams, 14-19 deaths, 16 falling) */
	if (vocalization_type >= 6 && vocalization_type <= 13)
		name = "dialog\\combat\\elite_mp\\elite_pain";
	else if (vocalization_type == 16)
		name = "dialog\\combat\\elite_mp\\elite_deathfall";
	else if (vocalization_type >= 14 && vocalization_type <= 19)
		name = "dialog\\combat\\elite_mp\\elite_death";
	else
		return sound_definition_index;
	tag_index = h2_sound_vessel(name);
	return tag_index != NONE ? tag_index : sound_definition_index;
}

boolean h2_sound_table_replaces(
	char const *ce_name,
	boolean *dialogue)
{
	long r;

	if (dialogue)
		*dialogue = FALSE;
	if (!ce_name)
		return FALSE;
	for (r = 0; static_rows[r].ce || static_rows[r].h2; r++)
	{
		if (static_rows[r].kind == ROW_PLAIN && static_rows[r].ce && static_rows[r].h2 && !strcmp(static_rows[r].ce, ce_name))
		{
			if (dialogue)
				*dialogue = strstr(static_rows[r].h2, "dialog\\") != NULL;
			return TRUE;
		}
	}
	return FALSE;
}

boolean h2_sound_permutation_is_h2(
	struct sound_permutation const *permutation)
{
	/* (or a Halo 3 level's: h3_sound.c gives its stand-ins Halo 3's sounds
	the same way) */
	return (h2_sound_globals.loaded && permutation->compression == H2_SOUND_PERMUTATION_COMPRESSION) || h3_sound_permutation(permutation);
}

unsigned long h2_sound_permutation_dat(
	struct sound_permutation const *permutation)
{
	return (unsigned long)permutation->samples.pad & 0xFF;
}

boolean h2_sound_stream(
	struct sound_permutation const *permutation,
	struct h2_sound_codec_stream *stream)
{
	long index;
	struct source const *s;

	if (!h2_sound_globals.loaded || permutation->samples.file_offset < 0 || permutation->samples.size < 0)
		return FALSE;
	index = source_find((unsigned long)permutation->samples.pad, (uint32_t)permutation->samples.file_offset,
		(uint32_t)permutation->samples.size);
	if (index == NONE)
	{
		/* (a voice slot's line) */
		s = voice_source_find((unsigned long)permutation->samples.pad, (uint32_t)permutation->samples.file_offset,
			(uint32_t)permutation->samples.size);
		if (!s)
			return FALSE;
		stream->chunks = h2_voice.chunks + s->first_chunk;
	}
	else
	{
		s = &h2_sound_globals.sources[index];
		stream->chunks = h2_sound_globals.chunks + s->first_chunk;
	}
	stream->kind = s->kind;
	stream->channels = s->channels;
	stream->rate = (long)s->rate;
	stream->frames = s->frames;
	stream->chunk_count = s->chunk_count;
	stream->first_frame = s->first_frame;
	return TRUE;
}

int h2_sound_read(
	unsigned long dat,
	unsigned long offset,
	unsigned long size,
	void *buffer)
{
	return dat_read(dat, offset, size, buffer);
}

boolean h2_sound_source_crc(
	unsigned long pad,
	unsigned long dat_offset,
	unsigned long raw_bytes,
	unsigned long *crc)
{
	long index = source_find(pad, (uint32_t)dat_offset, (uint32_t)raw_bytes);
	struct source const *s;
	unsigned char buffer[4096];
	unsigned long value = 0;
	long k;

	if (index == NONE)
		return FALSE;
	s = &h2_sound_globals.sources[index];
	for (k = 0; k < s->chunk_count; k++)
	{
		struct h2_sound_codec_chunk const *chunk = &h2_sound_globals.chunks[s->first_chunk + k];
		unsigned long done = 0;

		while (done < chunk->bytes)
		{
			unsigned long size = chunk->bytes - done < sizeof(buffer) ? chunk->bytes - done : sizeof(buffer);

			if (!dat_read(s->dat, chunk->offset + done, size, buffer))
				return FALSE;
			crc_checksum_buffer(&value, buffer, (long)size);
			done += size;
		}
	}
	*crc = value & 0xFFFFFFFFUL;
	return TRUE;
}

long h2_sound_source_count(void)
{
	return h2_sound_globals.source_count;
}

boolean h2_sound_source_get(
	long index,
	struct h2_sound_source_info *info)
{
	struct source const *s;

	if (index < 0 || index >= h2_sound_globals.source_count)
		return FALSE;
	s = &h2_sound_globals.sources[index];
	info->dat = s->dat;
	info->pad = permutation_pad(s);
	info->dat_offset = s->dat_offset;
	info->raw_bytes = s->raw_bytes;
	info->adpcm_bytes = s->adpcm_bytes;
	info->channels = s->out_channels;
	info->rate = (long)s->out_rate;
	info->copied = h2_sound_codec_is_copy(s->kind, s->channels, (long)s->rate, (long)s->out_rate, s->out_channels);
	/* (a chain's links have no entry in the sound cache file: made as they
	load, as Custom Edition's are) */
	info->permutation = s->permutation;
	return TRUE;
}

boolean h2_sound_cache_source(
	char *name,
	long name_size,
	unsigned long *map_bytes,
	unsigned long *map_crc,
	unsigned long *dat_bytes)
{
	if (!h2_sound_globals.loaded || name_size < 1)
		return FALSE;
	snprintf(name, (size_t)name_size, "h2_%s", h2_sound_globals.map_name);
	*map_bytes = h2_sound_globals.map_bytes;
	*map_crc = h2_sound_globals.map_crc;
	*dat_bytes = h2_sound_globals.dat_bytes;
	return TRUE;
}

void *h2_sound_work(
	unsigned long *bytes)
{
	*bytes = h2_sound_globals.work_bytes;
	return h2_sound_globals.work;
}

/* ---------- the sound cache's (source/cache/xbox_sound_cache.c) */

/* the bytes a permutation takes in the sound cache: a Halo 2 one's, the Xbox
ADPCM it is made into; any other's, its samples as the map has them */
long h2_sound_cache_bytes(
	struct sound_permutation const *permutation)
{
	return h2_sound_permutation_is_h2(permutation) ? permutation->sample_buffer_size : permutation->samples.size;
}

struct cache_sink
{
	uint8_t *buffer;
	uint32_t bytes;
};

static int cache_sink_put(void *context, uint8_t const *bytes, uint32_t size, uint32_t offset)
{
	struct cache_sink *sink = (struct cache_sink *)context;

	if (offset > sink->bytes || size > sink->bytes - offset)
		return 0;
	memcpy(sink->buffer + offset, bytes, size);
	return 1;
}

static int cache_dat_read(void *context, uint32_t offset, uint32_t size, void *buffer)
{
	return dat_read((unsigned long)(uintptr_t)context, offset, size, buffer);
}

/* ---------- the transcoding thread: a permutation made into its sound
cache block off the main thread (the main menu's music, 3.7 MB of Xbox ADPCM
from WMA, took the main thread a long frame). The block is the sound
cache's loading one - locked against the cache's eviction until its loaded
flag is set, as the engine's own cache_file_read leaves it -; the thread
sets the flag (release; the cache reads it with CACHE_FILE_READ_SEEN) once
the block is whole. One thread with its own working memory: one transcode
at a time, as the codec wants. A block deleted while its job waits or runs
(sound_cache_sound_delete's HALO2 hook, h2_sound_cache_forget) is taken off
the queue or waited for; the map's sounds unloading waits for all. */

enum
{
	SOUND_JOBS_MAXIMUM = 1024,
	/* (the most the main thread waits for a short job it queued, in
	microseconds - HALO_H2_SOUND_WAIT_US another -; a long one, past
	SOUND_JOBS_LONG_BYTES of Xbox ADPCM - music -, is not waited for) */
	SOUND_JOBS_WAIT_US = 100000,
	SOUND_JOBS_LONG_BYTES = 1024 * 1024,
};

struct sound_job
{
	struct sound_permutation *permutation;
	uint8_t *buffer;
	uint32_t bytes;
	boolean *loaded;
	unsigned long pad;
	struct h2_sound_codec_stream stream;
};

static struct
{
	pthread_mutex_t lock;
	pthread_cond_t wake, done;
	boolean started;
	pthread_t thread;
	struct sound_job jobs[SOUND_JOBS_MAXIMUM];
	long first, count;
	struct sound_permutation *running;   /* (its job's; NULL none) */
	byte *work;
	unsigned long made, failed;
	unsigned long long longest_us;
} sound_jobs = { PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, PTHREAD_COND_INITIALIZER };

/* a job's block made (silence where it cannot be) */
static void sound_job_make(struct sound_job const *job)
{
	unsigned long long vita_host_time_us(void);
	unsigned long long started = vita_host_time_us(), took;
	struct h2_sound_codec_result result;
	struct cache_sink sink;
	uint8_t staging[4096];
	enum h2_sound_codec_status status;

	sink.buffer = job->buffer;
	sink.bytes = job->bytes;
	memset(job->buffer, 0, job->bytes);
	memset(&result, 0, sizeof(result));
	status = h2_sound_codec_transcode_from(&job->stream, cache_dat_read, (void *)(uintptr_t)(job->pad & 0xFF), sound_jobs.work,
		H2_SOUND_CODEC_WORK_BYTES, job->pad & (1UL << 12) ? 44100 : H2_SOUND_OUTPUT_RATE, (int)((job->pad >> 8) & 0xF),
		staging, sizeof(staging), sink.bytes, job->stream.first_frame, cache_sink_put, &sink, &result);
	took = vita_host_time_us() - started;
	if (status == _h2_sound_codec_ok)
		sound_jobs.made++;
	else if (!(sound_jobs.failed++ & (sound_jobs.failed - 1)) || sound_jobs.failed % 1000 == 0)
	{
		platform_log("h2 sound: %.32s not made for the sound cache: %s (%lu made, %lu not)", job->permutation->name,
			h2_sound_codec_status_describe(status), sound_jobs.made, sound_jobs.failed);
	}
	if (status == _h2_sound_codec_ok && ((sound_jobs.made & (sound_jobs.made - 1)) == 0 || took > sound_jobs.longest_us))
	{
		platform_log("h2 sound: %lu Halo 2 sounds made for the sound cache off the main thread (%.32s: %lu bytes in %.1f ms)",
			sound_jobs.made, job->permutation->name, (unsigned long)sink.bytes, (double)took / 1000.0);
	}
	if (took > sound_jobs.longest_us)
		sound_jobs.longest_us = took;
}

static void *sound_jobs_thread(void *unused)
{
	(void)unused;
	pthread_mutex_lock(&sound_jobs.lock);
	for (;;)
	{
		struct sound_job job;

		while (!sound_jobs.count)
			pthread_cond_wait(&sound_jobs.wake, &sound_jobs.lock);
		job = sound_jobs.jobs[sound_jobs.first];
		sound_jobs.first = (sound_jobs.first + 1) % SOUND_JOBS_MAXIMUM;
		sound_jobs.count--;
		sound_jobs.running = job.permutation;
		pthread_mutex_unlock(&sound_jobs.lock);
		sound_job_make(&job);
		pthread_mutex_lock(&sound_jobs.lock);
		/* (the block whole: the cache may use it - a block let go meanwhile
		is deleted only after this, h2_sound_cache_forget waiting for it) */
		__atomic_store_n(job.loaded, (boolean)TRUE, __ATOMIC_RELEASE);
		sound_jobs.running = NULL;
		pthread_cond_broadcast(&sound_jobs.done);
	}
	return NULL;
}

/* the thread and its working memory, the first time (FALSE: none) */
static boolean sound_jobs_start(void)
{
	static byte *allocated;

	if (sound_jobs.started)
		return TRUE;
	if (!allocated && !(allocated = (byte *)malloc(H2_SOUND_CODEC_WORK_BYTES + 16)))
		return FALSE;
	sound_jobs.work = (byte *)(((uintptr_t)(allocated) + 15) & ~(uintptr_t)15);
	if (pthread_create(&sound_jobs.thread, NULL, sound_jobs_thread, NULL) != 0)
		return FALSE;
	pthread_detach(sound_jobs.thread);
	sound_jobs.started = TRUE;
	platform_log("h2 sound: the sound cache's Halo 2 sounds made on their own thread");
	return TRUE;
}

/* a permutation's waiting job taken off the queue (NULL: every one); the
lock held */
static void sound_jobs_unqueue(struct sound_permutation const *permutation)
{
	long k, kept = 0;

	for (k = 0; k < sound_jobs.count; k++)
	{
		struct sound_job const *job = &sound_jobs.jobs[(sound_jobs.first + k) % SOUND_JOBS_MAXIMUM];

		if (!permutation || job->permutation == permutation)
			continue;
		sound_jobs.jobs[(sound_jobs.first + kept++) % SOUND_JOBS_MAXIMUM] = *job;
	}
	sound_jobs.count = kept;
}

/* (sound_cache_sound_delete's HALO2 hook) a permutation's block let go: its
job, waiting or being made, is no more */
void h2_sound_cache_forget(
	struct sound_permutation *permutation)
{
	if (!sound_jobs.started)
		return;
	pthread_mutex_lock(&sound_jobs.lock);
	sound_jobs_unqueue(permutation);
	while (sound_jobs.running == permutation)
		pthread_cond_wait(&sound_jobs.done, &sound_jobs.lock);
	pthread_mutex_unlock(&sound_jobs.lock);
}

/* every job: those waiting dropped (their blocks never loaded: the sound
cache, closing with the map, deletes them), the one being made finished */
static void sound_jobs_stop(void)
{
	if (!sound_jobs.started)
		return;
	pthread_mutex_lock(&sound_jobs.lock);
	sound_jobs_unqueue(NULL);
	while (sound_jobs.running)
		pthread_cond_wait(&sound_jobs.done, &sound_jobs.lock);
	pthread_mutex_unlock(&sound_jobs.lock);
}

/* a Halo 2 permutation's samples made into the sound cache's block (its
sample_buffer_size bytes): its stream read from its dat - sounds_neutral.dat
and the languages', or an Xbox map's own maps - and made Xbox ADPCM at its
made rate and channels on the transcoding thread above, which sets the
block's loaded flag when it is done; silence when it cannot be. FALSE for a
permutation that is not Halo 2's (the map's read, as before) */
boolean h2_sound_cache_load(
	struct sound_permutation *permutation,
	void *buffer,
	boolean *loaded)
{
	unsigned long long vita_host_time_us(void);
	static unsigned long long longest_us;
	static long wait_us = -1;
	unsigned long long started, took;
	struct sound_job job;

	if (h3_sound_cache_load(permutation, buffer, loaded))
		return TRUE;
	if (!h2_sound_permutation_is_h2(permutation))
		return FALSE;
	started = vita_host_time_us();
	memset(&job, 0, sizeof(job));
	job.permutation = permutation;
	job.buffer = (uint8_t *)buffer;
	job.bytes = (uint32_t)permutation->sample_buffer_size;
	job.loaded = loaded;
	job.pad = (unsigned long)permutation->samples.pad;
	*loaded = FALSE;
	/* (its stream from the tables here, on the main thread, which owns them;
	none, or no thread: silence at once) */
	if (!h2_sound_globals.work || !h2_sound_stream(permutation, &job.stream) || !sound_jobs_start())
	{
		memset(buffer, 0, job.bytes);
		*loaded = TRUE;
		return TRUE;
	}
	pthread_mutex_lock(&sound_jobs.lock);
	while (sound_jobs.count >= SOUND_JOBS_MAXIMUM)
	{
		pthread_mutex_unlock(&sound_jobs.lock);
		sched_yield();
		pthread_mutex_lock(&sound_jobs.lock);
	}
	sound_jobs.jobs[(sound_jobs.first + sound_jobs.count) % SOUND_JOBS_MAXIMUM] = job;
	sound_jobs.count++;
	pthread_cond_signal(&sound_jobs.wake);
	/* (a short one - an effect's, a line's: a few milliseconds - waited
	for, so it plays this frame as it did when made here, and a sound asked
	for just before a long main-thread stall - a map's or a menu's load -
	is not held back by it; a long one - music, tenths of a second - left to
	the thread, the main thread going on) */
	if (wait_us < 0)
		wait_us = setting("HALO_H2_SOUND_WAIT_US", SOUND_JOBS_WAIT_US);
	pthread_mutex_unlock(&sound_jobs.lock);
	while (job.bytes <= SOUND_JOBS_LONG_BYTES && !__atomic_load_n(loaded, __ATOMIC_ACQUIRE) &&
		vita_host_time_us() - started < (unsigned long long)wait_us)
	{
		sched_yield();
	}
	/* (the main thread's part, its longest said) */
	if ((took = vita_host_time_us() - started) > longest_us && took > 200)
	{
		longest_us = took;
		platform_log("h2 sound: %.32s queued for the sound cache in %.2f ms of the main thread (%lu bytes)", permutation->name,
			(double)took / 1000.0, (unsigned long)job.bytes);
	}
	return TRUE;
}

/* (HALO_SOUND_SOURCE_LOG=1: on a Halo 2 or Halo 3 level, where each sound
that starts on a channel comes from - the title's own maps, or the Halo 1
kit's stand-in, whose own Halo 1 samples then play: each tag the first time
it plays and every 50th time after, with its count; a silenced one, gain 0,
is not counted: sound_manager.c) */
void h2_sound_source_log(
	long definition_index,
	struct sound_permutation const *permutation,
	real gain)
{
	static int on = -1;
#if defined(HALO_VITA)
	/* (the Vita: made when the log is on, not 128 KB of its static memory for a test's log) */
	static unsigned short *counts;
#else
	static unsigned short counts[0x10000];
#endif
	boolean halo2_mode_active(void);
	boolean halo3_mode_active(void);
	struct sound_definition const *d;
	unsigned short *count;
	char const *source;

	if (on < 0)
		on = getenv("HALO_SOUND_SOURCE_LOG") && atoi(getenv("HALO_SOUND_SOURCE_LOG")) != 0;
#if defined(HALO_VITA)
	if (on > 0 && !counts && !(counts = calloc(0x10000, sizeof(*counts))))
		on = 0;
#endif
	if (!on || definition_index == NONE || !permutation || gain <= 0.f || !halo2_mode_active())
		return;
	d = sound_definition_get(definition_index);
	if (h2_sound_permutation_is_h2(permutation))
		source = halo3_mode_active() ? "halo 3" : "halo 2";
	else
		source = "HALO 1";
	count = &counts[definition_index & 0xffff];
	if (*count < 0xffff)
		(*count)++;
	if (*count == 1 || *count % 50 == 0)
		platform_log("sound source: %s: %s (class %d, played %u)", source, tag_get_name(definition_index), d ? (int)d->sound_class : -1,
			(unsigned)*count);
}

/* (HALO_H2_SOUND_DUMP=3: each sound as its channel starts - its pitch
range, the rate it plays at against its made rate, its gain, distances and
how far from the camera it is, placed or not: sound_manager.c) */
void h2_sound_start_log(
	long definition_index,
	short type,
	short range_index,
	real pitch,
	real ratio,
	real gain,
	real minimum,
	real maximum,
	short spatialization,
	real_point3d const *position)
{
	static int level = -1;
	struct sound_definition const *d;
	struct sound_pitch_range const *range;
	struct observer_result const *camera;
	real distance = 0.f;

	if (level < 0)
		level = (int)setting("HALO_H2_SOUND_DUMP", 0);
	if (level < 3 || !h2_sound_globals.loaded || definition_index == NONE)
		return;
	/* (a loop as it plays: twice a second) */
	if (type >= 16)
	{
		static long said_at[256];
		long now = game_time_get();

		if (now - said_at[definition_index & 0xff] < 15 && now >= said_at[definition_index & 0xff])
			return;
		said_at[definition_index & 0xff] = now;
	}
	d = sound_definition_get(definition_index);
	range = TAG_BLOCK_GET_ELEMENT(&d->pitch_ranges, range_index, struct sound_pitch_range);
	camera = observer_get_camera(0);
	if (camera && position)
	{
		real x = camera->position.x - position->x, y = camera->position.y - position->y, z = camera->position.z - position->z;

		distance = (real)sqrt(x * x + y * y + z * z);
	}
	platform_log("h2 sound start: %s type %d range %d/%d natural %.3f pitch %.3f plays %.3f (%.0f Hz of %d) gain %.3f dist %.2f..%.2f "
		"spatial %d at %.2f", tag_get_name(definition_index), (int)type, (int)range_index, (int)d->pitch_ranges.count, range->natural_pitch,
		pitch, ratio, ratio * (d->sample_rate == 1 ? 44100.0 : 22050.0), d->sample_rate == 1 ? 44100 : 22050, gain, minimum, maximum,
		(int)spatialization, distance);
}
