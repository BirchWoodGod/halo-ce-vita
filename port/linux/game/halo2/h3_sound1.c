/*
H3_SOUND1.C

Halo 3's sound played natively on a Halo 3 level (h3_sound1.h). Written
clean-room (from the original game's measured sound rules
and numbers; the tag layouts are the public Assembly plugins' - Halo3 for the
groups translated as the 360 lays them out, Halo3MCC for snd!/ugh!/scnr - read
as a reference, no code). "inferred" marks a stand-in where the original
game's rule is not yet confirmed.

What plays:
- a sound (snd!): its pitch range by the pitch (the range whose bend bounds
  hold it), one of the range's permutations at random (never the last one
  again), its XMA2 decoded by FFmpeg's xma2 decoder (the repo's own decode
  path, h3_sound.c's - FFmpeg is LGPL, linked as the repo already links it)
  into 16-bit PCM at the sample's own rate (44.1 kHz) and channels (mono or
  stereo), played through one of the port's DirectSound voices
  (dsound_sdl.c, which resamples it to the output's 48 kHz and pans it over
  stereo or 5.1). Its level in dB: its class's gain (sound_classes, by the
  play's scale between the bounds), the playback's gain base less a random
  part of its variance, the permutation's gain, the track's or detail's
  gain, the class's script gain (sound_class_set_gain), and one calibration
  for the whole mix (H3S1_MIX_DB: the original game's absolute levels, inferred).
- 3D sounds at their source (an object's - followed each frame -, or a
  point), the distance law the port's (DirectSound's inverse law from the
  minimum distance, the class's unless the playback sets its own), silent
  past the maximum distance; an attack distance fades a far layer in. 2D
  sounds (music, radio, background loops) by mix bins: a track's "front
  speakers" to the front pair, "rear speakers" to the back pair (on stereo
  output into the front pair, inferred), never the centre.
- Explosions (projectile_detonation) also feed the LFE (inferred level).
- Looping sounds (lsnd): each track's in, then its loop (a permutation after
  another, gapless: queued on the same voice), the alternate loop after
  sound_looping_set_alternate, the out on a stop (or a fade); detail sounds
  at random periods, placed at random yaw/pitch/distance from the loop (or
  the listener, for a 2D loop).
- The level's bed: the scenario's acoustics palette by the listener's
  cluster (scenario cluster data): its background sound and its inside
  sound, changed with a crossfade; its sound scenery (placements: their ssce's
  looping sound attachments) started within reach, stopped out of it.
- The mission scripts (h3_campaign.c hands the calls here):
  sound_impulse_start*, sound_looping_start/stop/set_alternate,
  sound_class_set_gain (ramped over the updates given), ai_play_line*,
  vs_play_line, cs_play_line (the mission dialogue tag's line, 3D at the
  speaker's head; on no object: 2D, wrapped in the radio static's in/out).
  Mission lines never overlap: a line started while another plays waits for
  its end (the scripts here do not wait on them: the walker's timing, and the
  game's state, are left as they were).
- Weapons: a Custom Edition sound the engine starts for one of the Halo
  3 weapons made here (h3_weapons.c: h2\weapons\h3_<name>) is played as the
  Halo 3 weapon's own sound of that class - fire, ready, reload, empty,
  charge, overheat, melee: the sounds its tag's effects and its first-person
  animations name, read from the weap tag -, the engine's kept silent. A fire
  round's sound is cut 7 updates after it starts when another follows.
- Footsteps, weapons landing, rounds hitting and melee hits: the sounds
  the objects' material effects give for the surface's global material,
  picked as the original does (material effects, below); the kit's own
  sounds for them kept silent.
- Other Custom Edition sounds the stand-in table named (shields, grenades,
  the multiplayer game's, vehicles' in and out): the Halo 3 sound of that
  row played natively (STAND-IN routing by name, below).

Not yet: AI combat chatter (the characters' dialogue - next), the vehicle
engines' scale crossfades and collisions, shell casings, occlusion.

A build with no FFmpeg (the Vita) plays the same from the level's sound
pack (../halo3/h3_sound_pack.h: every permutation made Xbox ADPCM at its own
rate and channels on the PC, from the same map): a permutation's bytes are
read from the pack into the sound pool (one block of memory of its own,
HALO_H3_SOUND1_POOL_KB, 2048 by default) instead of decoded, and its voice is
an Xbox ADPCM stream whose packets point into the pool (the mixer decodes
them as it plays them). A packet keeps its permutation from being let go
until the mixer is done with it.

A build with no FFmpeg (the Vita) plays the same from the level's sound
pack (../halo3/h3_sound_pack.h: every permutation made Xbox ADPCM at its own
rate and channels on the PC, from the same map): a permutation's bytes are
read from the pack into the sound pool (one block of memory of its own,
HALO_H3_SOUND1_POOL_KB, 2048 by default) instead of decoded, and its voice is
an Xbox ADPCM stream whose packets point into the pool (the mixer decodes
them as it plays them). A packet keeps its permutation from being let go
until the mixer is done with it.

Logs: HALO_H3_SOUND1_LOG=1 (every start), =2 (and the Custom Edition sounds
seen). HALO_H3_SOUND1_TEST="tick:cmd;..." starts sounds for tests.
*/

/* (glibc names the recursive mutex type only with its extensions on) */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include "cseries.h"
#include "h3_sound1.h"
#include "h3_cache.h"
#include "h3_level.h"
#include "tag_files/tag_groups.h"
#include "sound/sound_definitions.h"
#include "sound/sound_classes.h"
#include "sound/game_sound.h"
#include "objects/objects.h"
#include "units/units.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "physics/collisions.h"
#include "game/game_globals.h"
#include "camera/observer.h"
#include "game/players.h"
#include "game/game.h"
#include "tag_files/tag_files.h"
#include "math/real_math.h"
#include "scenario/scenario.h"
#if !defined(HALO_BINK_FFMPEG)
#include "cache/cache_files.h"
#include "xbox_adpcm_encoder.h"
#include "../halo3/h3_sound_pack.h"
#endif

#include <xtl.h>
#include <math.h>
#include <pthread.h>
/* (the 64-bit builds compile the units as strict C, which hides this one
of the POSIX threads calls; the C library has it whatever the macros) */
int pthread_mutexattr_settype(pthread_mutexattr_t *attributes, int kind);
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(HALO_BINK_FFMPEG)
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libavutil/samplefmt.h>
#endif

#undef malloc
#undef free
#undef realloc
#undef calloc
#ifdef HALO_64BIT
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */
#endif
/* (the reads of the level's map through the sound's mirror, kept once the map is closed: h3_sound_mirror.c) */
#include "../halo3/h3_sound_mirror.h"

void platform_log(char const *format, ...);
long h3_level_made_bsp(void);
boolean halo3_mode_active(void);
unsigned long long vita_host_time_us(void);
unsigned long audio_capture_frames(void);

/* ---------- constants */

enum
{
	S1_CLASSES = 54,
	S1_SOUNDS = 4096,           /* snd! tags read */
	S1_VOICES = 160,
	S1_LOOPS = 96,
	S1_TRACKS = 4,
	S1_DETAILS = 12,
	S1_RANGES = 8,
	S1_PACKETS = 48,            /* a voice's packets in flight */
	S1_PACKET_FRAMES = 4096,
	S1_AHEAD_FRAMES = 53000,    /* (~1.2 s queued ahead at 44.1 kHz: a game-thread stall does not starve it) */
	S1_TRACK_AHEAD_FRAMES = 154000, /* (a loop's track: ~3.5 s - the bed survives a level's start-up stall) */
	S1_SCENERY = 512,
	S1_WEAPONS = 40,
	S1_GUNLESS = 32,
	S1_WEAPON_SOUNDS = 48,
	S1_LINES = 16,
	S1_JOBS = 256,
	XMA_PACKET = 2048,
	/* the gestalt (MCC's layout, as translated) */
	UGH_CODECS = 0x4,
	UGH_PLAYBACKS = 0x10,
	UGH_SCALES = 0x1C,
	UGH_PITCH_PARAMETERS = 0x34,
	UGH_PITCH_RANGES = 0x40,
	UGH_PERMUTATIONS = 0x4C,
	UGH_CHUNKS = 0xA4,
	/* scnr (MCC's) */
	SCNR_SOUND_SCENERY = 0x180,
	SCNR_SOUND_SCENERY_PALETTE = 0x18C,
	SCNR_ACOUSTICS = 0x4C0,
	SCNR_CLUSTER_DATA = 0x508,
	SCNR_MISSION_DIALOGUE = 0x620,
};

/* the whole mix's calibration in dB (inferred, not yet confirmed: the original game's mix
levels against captures of it - Sandtrap's bed -41 dBFS for 2D sounds, the
rifle's burst -31 dBFS for 3D ones; with the class gains (ambient and
weapon_fire both -12 dB) the 3D sounds sit 15.5 dB under the 2D ones, the
port's own 3D half included) */
#define H3S1_MIX_DB (19.0f)
#define H3S1_3D_MAKEUP_DB (-9.5f)
/* a track's rear speakers' share (inferred: the original game's rear -44 against the front's -36/-38 dBFS) */
#define H3S1_REAR_DB (-7.0f)

/* the voices' roles */
enum
{
	_role_impulse = 0,
	_role_track,
	_role_detail,
	_role_line,
	_role_lfe,
};

/* a track's parts */
enum
{
	_part_none = 0,
	_part_in,
	_part_loop,
	_part_alt,
	_part_out,
	_part_alt_out,
};

/* ---------- structures */

struct s1_class
{
	float gain[2];
	float distance[2];
	float attack[2];
	float reverb;
	float script_gain, script_target, script_step;  /* (linear, sound_class_set_gain) */
	char const *name;
};

struct s1_permutation
{
	long resource;
	unsigned long offset, size, frames;
	int channels;
	long rate;
	float gain_db;
	/* the decoded samples (16-bit, interleaved), once made */
	short *pcm;
	unsigned long pcm_frames;
	volatile int state;         /* 0 not asked, 1 asked, 2 made, 3 failed */
	int users;
	unsigned long used_at;
};

struct s1_sound
{
	long tag;
	unsigned short flags;
	unsigned char sound_class;
	short range_count;
	float gain_db, gain_variance;
	short pitch_bounds[2];
	float distance[2], attack[2], dont_play;
	boolean own_distance[2], own_attack;
	float skip;
	int channels;
	long rate;
	long first_permutation[S1_RANGES], permutation_count[S1_RANGES];
	short bend[S1_RANGES][2];
	short last;
	float longest;              /* seconds */
	long lod_far;               /* (the far layer: <name>_lod_far, NONE none) */
	boolean read_ok;
};

struct s1_voice
{
	boolean used;
	unsigned long id;
	IDirectSoundStream *stream;
	short role;
	long sound;                 /* (s1 sound index) */
	long permutation;
	unsigned long cursor;       /* frames of the permutation submitted */
	int channels;
	long rate;
	float pitch;                /* (a factor) */
	float level_db;             /* its own level (sound, class, track...) */
	float fade, fade_target, fade_rate;  /* (linear; a second's change) */
	boolean three_d;
	short bins;                 /* (2D: 0 front, 1 rear, 2 centre) */
	long object;
	real_point3d point;
	float distance[2], attack[2];
	unsigned char sound_class;
	long loop, track;           /* (a track's voice: its loop and track) */
	short part;
	boolean waiting;            /* (its samples not made yet) */
	boolean ending;             /* (no more to queue: freed once played) */
	boolean stopping;
	long started_tick;
	unsigned long statuses[S1_PACKETS];
	unsigned long sizes[S1_PACKETS];
#if !defined(HALO_BINK_FFMPEG)
	long packet_permutation[S1_PACKETS];  /* (a packet's permutation, kept until the mixer is done with it; NONE none) */
#endif
	int next_packet;
	long lfe_of;                /* (an LFE voice: the voice it follows) */
	long next_permutation;      /* (a track's: the one it goes on with, asked for; NONE none yet) */
	short next_part;
	boolean has_lfe;
};

struct s1_track
{
	long sound[6];              /* by part (s1 sounds, NONE none) */
	float gain_db;
	float fade_in, fade_out;
	unsigned long flags;
	short effect;
	long voice;                 /* (NONE none) */
	short part;
	long pending_permutations;
	long played;
};

struct s1_detail
{
	long sound;
	float period[2];
	float gain_db;
	unsigned long flags;
	float yaw[2], pitch[2], distance[2];
	float next;                 /* seconds until it plays */
};

struct s1_loop
{
	boolean used;
	long tag;
	unsigned long flags;
	unsigned char sound_class;
	float distance[2];
	boolean three_d;
	long object;
	real_point3d point;
	float gain_db;              /* (the caller's: a placement's, the scripts') */
	float fade, fade_target, fade_rate;
	struct s1_track tracks[S1_TRACKS];
	long track_count;
	struct s1_detail details[S1_DETAILS];
	long detail_count;
	boolean alternate;
	boolean stopping;
	short owner;                /* 0 scripts, 1 background, 2 scenery, 3 weapon, 4 radio, 5 an object's (h3_sound1_object_loop_start), 6 a vehicle's engine, 7 a contact's rolling or grinding, 8 the HUD's, 9 the listener's under water */
	long owner_index;
	float scale_gain;           /* (its tracks' gain by its scale - an engine's, a contact's -: 1 whole) */
};

struct s1_scenery
{
	long loop_tag;
	long sound_tag;
	real_point3d point;
	float distance[2];
	long loop;                  /* (playing: its loop, NONE none) */
};

struct s1_weapon_sound
{
	unsigned char sound_class;
	long tag;                   /* (lsnd or snd!) */
	boolean looping;
	short source;               /* 0 a firing effect, 1 an empty effect, 2 other effects, 3 the animations */
	short barrel;               /* (a firing or empty effect's: its barrel; NONE another's) */
};

struct s1_weapon
{
	long ce_definition;         /* (the made weapon's; NONE: a vehicle's gun) */
	long vehicle_definition;    /* (a vehicle's gun: the vehicle's definition, the gun's own may be a stand-in's shared by others; else NONE) */
	char name[48];
	struct s1_weapon_sound sounds[S1_WEAPON_SOUNDS];
	long count;
	long charge_loop;           /* (playing: its loop, NONE none) */
	long charge_object;
	long charge_started;
	short shots_per_effect;     /* (its firing effect's shot count: a BR's burst plays it once) */
	long rounds;
	long fire_loop;             /* (a weapon whose fire is a looping sound - the SMG's: playing, NONE none) */
	long fire_loop_object;
	long last_round_tick;
	boolean preloaded;          /* (its sounds asked for: first seen near the listener or in a hand, or first used) */
	long foot;                  /* (its material effects: a drop's sounds) */
	unsigned char size;         /* (its sweetener size) */
	long projectile_foot[2];    /* (its barrels' projectiles' material effects: their hits' sounds) */
};

struct s1_line
{
	long tag;                   /* snd! */
	boolean radio;
	long object;
	real_point3d point;
	boolean has_point;
	char name[48];
};

struct s1_job
{
	long permutation;
};

static struct
{
	boolean wanted_read, wanted;
	boolean active;
	struct h3_cache *cache;
	char map[64];
	pthread_mutex_t lock;       /* (the jobs, the permutations' states) */
	pthread_mutex_t cache_lock; /* (the map's reads: recursive; the game's thread, the worker, h3_sound.c's decoding thread) */
	boolean locks_made;
	/* (the worker's own reader of the map: its file handle, block and page
	state its own, so the game's thread never waits behind a disc read;
	NULL: the shared cache under cache_lock, as before) */
	struct h3_cache *worker_cache;
	pthread_t thread;
	boolean thread_running;
	volatile int quit;
	pthread_cond_t work;
	struct s1_job jobs[S1_JOBS];
	long job_head, job_count;
	/* the gestalt */
	unsigned long gestalt;
	long codec_count, playback_count, scale_count, parameter_count, range_count, permutation_count, chunk_count;
	unsigned long codecs, playbacks, scales, parameters, ranges, permutations_at, chunks;
	struct s1_permutation *permutations;
	long *made_list;            /* (the permutations made - state 2 -, in no order: what decoded_trim looks through) */
	long made_count;
	unsigned long decoded_bytes, decoded_limit, decoded_peak, trimmed;
	unsigned long pool_full;    /* (no FFmpeg: reads put off for want of room in the pool) */
	unsigned long dropped_unmade;           /* (voices let go waiting for samples never made in time) */
	unsigned long opened_late, late_ticks;  /* (voices that waited for their samples, and the updates they waited) */
	unsigned long clock;
	/* sounds read */
	struct s1_sound *sounds;
	long sound_count;
	long *sound_of_tag;         /* (by the cache's tag index: s1 sound or NONE; -2 not a sound) */
	long tag_count;
	struct s1_class classes[S1_CLASSES];
	struct s1_voice voices[S1_VOICES];
	unsigned long next_id;
	struct s1_loop loops[S1_LOOPS];
	/* the bed */
	unsigned long scenario;
	long acoustics_count, cluster_data_count;
	unsigned long acoustics, cluster_data;
	long background_index;      /* (acoustics palette entry playing) */
	long background_loop[2];    /* (its background sound, its inside sound) */
	long first_background;
	/* sound scenery */
	struct s1_scenery scenery[S1_SCENERY];
	long scenery_count;
	float scenery_timer, weapons_timer;
	/* weapons */
	struct s1_weapon weapons[S1_WEAPONS];
	/* (vehicles asked for a gun's sounds that have none here) */
	long gunless[S1_GUNLESS];
	long gunless_count;
	long weapon_count, weapons_preloaded;
	/* mission dialogue */
	long dialogue_tag;
	struct s1_line line_queue[S1_LINES];
	long line_count;
	long line_voice;            /* (playing) */
	struct s1_line line_playing; /* (the line line_voice plays: kept with a checkpoint) */
	long line_ended;            /* (the tick the last one ended) */
	long radio_loop;
	long radio_static_tag;
	/* listener */
	real_point3d listener;
	real_vector3d listener_forward, listener_up;
	short listener_cluster;
	boolean listener_known;
	boolean surround;
	int log;
	unsigned long rng;
	long ticks;
	float seconds;
	/* stats */
	unsigned long started, made, failed, ce_silenced, ce_seen;
	unsigned long frame_us_total, frame_count, frame_us_max;
	/* (the game thread's cost counted from before cache_lock is taken: a
	frame = its update and every hook since the last one) */
	unsigned long hook_us;                  /* (hooks since the last update) */
	unsigned long wait_us_max, waits_over_1ms;
	unsigned long long wait_us_total;
	unsigned long frame_over[5];            /* (frames over 1, 2, 4, 8, 16 ms) */
	unsigned long first_frames_us_max;      /* (the worst of the level's first 300 frames) */
	unsigned long worker_hold_us_max;       /* (the worker's longest hold of cache_lock, the shared reader only) */
	char const *test;
	long test_next;
} s1;

/* (the update's parts' worst times: update_locked's S1_PART - and this
frame's sum of each, logged with a hitch: 0 bed and scenery, 1 loops, 2
voices opened, 3 voices fed, 4 the hooks since the last frame, 5 weapons
preloaded, 6 mission lines, 7 decoded samples let go; then two that sit
inside the others: 8 voices freed or stopped (anywhere), 9 the log's
writes) */
enum { S1_PARTS = 10, S1_PARTS_DISJOINT = 8 };
static unsigned long s1_part_max[S1_PARTS];
static unsigned long s1_part_frame[S1_PARTS];
static unsigned long s1_frees_frame, s1_trims_frame, s1_hitches_logged;
static int s1_free_depth;

static void s1_part_add(int n, unsigned long us)
{
	s1_part_frame[n] += us;
	if (us > s1_part_max[n])
		s1_part_max[n] = us;
}

/* (a made permutation's bytes held: 16-bit PCM, or the pack's Xbox ADPCM in
the pool; and how they are let go) */
#if !defined(HALO_BINK_FFMPEG)
#define S1_HELD_BYTES(q) ((q)->pcm_frames / XBOX_ADPCM_BLOCK_SAMPLES * XBOX_ADPCM_BLOCK_BYTES * (unsigned long)(q)->channels)
#define S1_SAMPLES_FREE(pointer) h3_sound_pool_free(pointer)
/* (the pool too full for a permutation just now: asked again later, not failed) */
static volatile int s1_pool_full;
#else
#define S1_HELD_BYTES(q) ((q)->pcm_frames * (unsigned long)(q)->channels * sizeof(short))
#define S1_SAMPLES_FREE(pointer) free(pointer)
#endif

/* (the log's own writes timed: part 9) */
#define platform_log(...) do { unsigned long long log_t0 = vita_host_time_us(); platform_log(__VA_ARGS__); \
	s1_part_add(9, (unsigned long)(vita_host_time_us() - log_t0)); } while (0)

/* the scripts' sound kept with the walker's checkpoint */
enum
{
	S1_SAVED_LOOPS = 24,
};

static struct
{
	boolean taken;
	long tick;
	struct
	{
		long tag;
		boolean three_d;
		long object;
		real_point3d point;
		float gain_db;
		boolean alternate;
	} loops[S1_SAVED_LOOPS];
	long loop_count;
	float gain[S1_CLASSES], target[S1_CLASSES], step[S1_CLASSES];
	/* (the mission lines asked for and not yet over: the one playing first,
	then the queue - the walker's scripts are past those calls and never ask
	again, so a revert plays them from here) */
	struct s1_line lines[S1_LINES];
	long line_count;
	unsigned long taken_count, restored_count;
} s1_checkpoint;

/* ---------- the routing of Custom Edition sounds with no Halo 3 source here
(STAND-IN routing by name, until these are derived from the tags: the
interface, grenades/explosions, vehicles; the footsteps' rows only where the
players' bipeds' material effects are not read). Played natively. */
static struct
{
	char const *ce;
	char const *h3;
} const s1_routes[] =
{
	{ "sound\\sfx\\weapons\\frag grenade\\throwgren", "weapons\\frag_grenade\\frag_throw" },
	{ "sound\\sfx\\weapons\\frag grenade\\expl", "weapons\\frag_grenade\\frag_expl" },
	{ "sound\\sfx\\weapons\\frag grenade\\bouncedirt", "weapons\\frag_grenade\\frag_bnc_dirt" },
	{ "sound\\sfx\\weapons\\frag grenade\\bouncemetal", "weapons\\frag_grenade\\frag_bnc_metal" },
	{ "sound\\sfx\\weapons\\weapon_pickup_ammo\\grenade_ammo", "weapons\\frag_grenade\\frag_ammo" },
	{ "sound\\sfx\\weapons\\plasma grenade\\plasmagrenexpl", "weapons\\plasma_grenade\\plasma_expl_h3" },
	{ "sound\\sfx\\weapons\\weapon_pickup_ammo\\grenade_plas_ammo", "weapons\\plasma_grenade\\grenade_plas_ammo" },
	{ "sound\\sfx\\weapons\\needler\\expl", "weapons\\needler\\expl" },
	{ "sound\\sfx\\impulse\\impacts\\needler_super_expl", "weapons\\needler\\needler_super_expl" },
	{ "sound\\sfx\\weapons\\weapon_pickup_ammo\\pistol_ammo", "weapons\\magnum\\magnum_ammo" },
	{ "sound\\sfx\\weapons\\weapon_pickup_ammo\\shotgun_ammo", "weapons\\shotgun\\shotgun_ammo" },
	{ "sound\\sfx\\weapons\\weapon_pickup_ammo\\sniper_ammo", "weapons\\sniper_rifle\\sniper_ammo" },
	{ "sound\\sfx\\weapons\\weapon_pickup_ammo\\rocket_ammo", "weapons\\rocket_launcher\\rocket_ammo" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\dirt\\walk", "characters\\footsteps\\chief\\dirt\\walk" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\dirt\\run", "characters\\footsteps\\chief\\dirt\\run" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\dirt\\shuffle", "characters\\footsteps\\chief\\dirt\\shuffle" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\dirt\\jump", "characters\\footsteps\\chief\\dirt\\jump" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\gravel\\walk", "characters\\footsteps\\chief\\gravel\\walk" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\gravel\\run", "characters\\footsteps\\chief\\gravel\\run" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\gravel\\jump", "characters\\footsteps\\chief\\gravel\\jump" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\grtcement\\walk", "characters\\footsteps\\chief\\concrete_h3\\run" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\grtcement\\run", "characters\\footsteps\\chief\\concrete_h3\\run" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\grtcement\\shuffle", "characters\\footsteps\\chief\\concrete_h3\\shuf" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\grtcement\\jump", "characters\\footsteps\\chief\\concrete_h3\\jump" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\grating\\walk", "characters\\footsteps\\chief\\grating\\walk" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\grating\\run", "characters\\footsteps\\chief\\grating\\run" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\wood\\walk", "characters\\footsteps\\chief\\organic_wood\\run" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\wood\\run", "characters\\footsteps\\chief\\organic_wood\\run" },
	{ "sound\\sfx\\vehicles\\warthog_engine_start", "vehicles\\warthog\\new_warthog_left\\track1\\in" },
	{ "sound\\sfx\\vehicles\\warthog_engine_stop", "vehicles\\warthog\\new_warthog_left\\track1\\out" },
	{ "sound\\sfx\\vehicles\\warthog_7_in", "vehicles\\warthog\\new_warthog_right\\track1\\in" },
	{ "sound\\sfx\\vehicles\\warthog_7_out", "vehicles\\warthog\\new_warthog_right\\track1\\out" },
	{ "sound\\sfx\\vehicles\\ghost_in", "vehicles\\ghost\\ghost_left\\track1\\in" },
	{ "sound\\sfx\\vehicles\\ghost_out", "vehicles\\ghost\\ghost_left\\track1\\out" },
	{ "sound\\sfx\\ui\\shield_hit", "game_sfx\\ui\\shield_hit" },
	{ "sound\\sfx\\ui\\pickup_health", "game_sfx\\multiplayer\\pickup_health" },
	{ "sound\\sfx\\ui\\pickup_invis", "game_sfx\\multiplayer\\pickup_invis" },
	{ "sound\\sfx\\ui\\countdown_for_respawn", "game_sfx\\multiplayer\\countdown_for_respawn" },
	{ "sound\\sfx\\ui\\player_respawn", "game_sfx\\multiplayer\\player_respawn" },
	{ "sound\\sfx\\ui\\teleporter_activate", "game_sfx\\multiplayer\\teleporter_activate" },
	{ "sound\\sfx\\ui\\cursor", "game_sfx\\ui\\button_based_ui_sounds\\cursor_vertical" },
	{ "sound\\sfx\\ui\\forward", "game_sfx\\ui\\button_based_ui_sounds\\a_button" },
	{ "sound\\sfx\\ui\\back", "game_sfx\\ui\\button_based_ui_sounds\\b_button" },
	{ NULL, NULL }
};

/* (a Custom Edition sound's route, by its tag index: the s1 sound, NONE none,
-2 not looked at yet) */
static long *s1_route_of_ce;
static long s1_route_ce_count;

static char const *const s1_class_names[S1_CLASSES] =
{
	"projectile_impact", "projectile_detonation", "projectile_flyby", "projectile_detonation_lod", "weapon_fire",
	"weapon_ready", "weapon_reload", "weapon_empty", "weapon_charge", "weapon_overheat", "weapon_idle", "weapon_melee",
	"weapon_animation", "object_impacts", "particle_impacts", "weapon_fire_lod", "unused1_impacts", "unused2_impacts",
	"unit_footsteps", "unit_dialog", "unit_animation", "unit_unused", "vehicle_collision", "vehicle_engine",
	"vehicle_animation", "vehicle_engine_lod", "device_door", "device_unused0", "device_machinery", "device_stationary",
	"device_unused1", "device_unused2", "music", "ambient_nature", "ambient_machinery", "ambient_stationary", "huge_ass",
	"object_looping", "cinematic_music", "unknown_unused0", "unknown_unused1", "ambient_flock", "no_pad",
	"no_pad_stationary", "mission_unused0", "cortana_mission", "cortana_gravemind_channel", "mission_dialog",
	"cinematic_dialog", "scripted_cinematic_foley", "game_event", "ui", "test", "multilingual_test",
};

static long h3_sound1_script_call_locked(char const *name, struct h3_sound1_argument const *a, long count);
static long route_of_ce(long definition_index);
static long footstep_route(char const *name);
static long s1m_vehicle_tag(long definition_index);
long h3_level_object_h3_tag(long definition_index);
char const *h3_characters_biped_h3_name(char const *biped_tag_name);
static void s1m_forget(void);
static void s1v_forget(void);
static void s1v_engines_read(void);
static void s1h_forget(void);
static void s1h_update(void);
static void s1v_engines_update(float dt);
static void s1v_contacts_update(void);
static void s1m_silence_kit(void);
static void s1m_mirror_walk(void);

/* ---------- private code: small things */

static unsigned long s1_random(void)
{
	/* (this file's own: the game's seeds are never drawn from, S-replays) */
	s1.rng ^= s1.rng << 13;
	s1.rng ^= s1.rng >> 17;
	s1.rng ^= s1.rng << 5;
	return s1.rng;
}

static float s1_random_real(float lo, float hi)
{
	return lo + (hi - lo) * (float)(s1_random() & 0xFFFFFF) / 16777215.0f;
}

static float db_to_gain(float db)
{
	return powf(10.0f, db / 20.0f);
}

static unsigned long field32(unsigned long address)
{
	return h3_cache_read32(s1.cache, address);
}

static short field16(unsigned long address)
{
	return h3_cache_read16(s1.cache, address);
}

static float fieldf(unsigned long address)
{
	return h3_cache_readf(s1.cache, address);
}

static unsigned char field8(unsigned long address)
{
	unsigned char const *p = h3_cache_at(s1.cache, address, 1);

	return p ? *p : 0;
}

static boolean s1_log(int level)
{
	return s1.log >= level;
}

/* (tests: a switch - HALO_H3_SOUND1_NO_BED, _NO_DETAILS. Its text is read
from the environment once, and again when the settings change, by the line
that asks: HALO_ENV_TICK. The name is a string literal) */
static boolean s1_test_switch_of(char const *v)
{
	return v && atoi(v);
}

#define s1_test_switch(name) s1_test_switch_of(HALO_ENV_TICK("" name))

/* ---------- private code: the gestalt and the sounds' tags */

static boolean gestalt_read(void)
{
	long tag = h3_cache_find_tag(s1.cache, 'ugh!', NULL);
	struct h3_cache_tag t;

	if (tag == NONE || !h3_cache_tag_get(s1.cache, tag, &t) || !t.address)
		return FALSE;
	s1.gestalt = t.address;
	if (!h3_cache_block(s1.cache, t.address + UGH_CODECS, 3, &s1.codec_count, &s1.codecs) ||
		!h3_cache_block(s1.cache, t.address + UGH_PLAYBACKS, 0x44, &s1.playback_count, &s1.playbacks) ||
		!h3_cache_block(s1.cache, t.address + UGH_SCALES, 0x14, &s1.scale_count, &s1.scales) ||
		!h3_cache_block(s1.cache, t.address + UGH_PITCH_PARAMETERS, 0xE, &s1.parameter_count, &s1.parameters) ||
		!h3_cache_block(s1.cache, t.address + UGH_PITCH_RANGES, 0xC, &s1.range_count, &s1.ranges) ||
		!h3_cache_block(s1.cache, t.address + UGH_PERMUTATIONS, 0x14, &s1.permutation_count, &s1.permutations_at) ||
		!h3_cache_block(s1.cache, t.address + UGH_CHUNKS, 0x20, &s1.chunk_count, &s1.chunks))
	{
		return FALSE;
	}
	s1.permutations = calloc((size_t)(s1.permutation_count > 0 ? s1.permutation_count : 1), sizeof(*s1.permutations));
	s1.made_list = malloc((size_t)(s1.permutation_count > 0 ? s1.permutation_count : 1) * sizeof(*s1.made_list));
	s1.made_count = 0;
	return s1.permutations != NULL && s1.made_list != NULL;
}

static void classes_read(void)
{
	long tag = h3_cache_find_tag(s1.cache, 'sncl', NULL), count = 0, i;
	unsigned long at = 0;
	struct h3_cache_tag t;

	for (i = 0; i < S1_CLASSES; i++)
	{
		s1.classes[i].gain[0] = s1.classes[i].gain[1] = -6.0f;
		s1.classes[i].distance[0] = 1.0f;
		s1.classes[i].distance[1] = 20.0f;
		s1.classes[i].script_gain = s1.classes[i].script_target = 1.0f;
		s1.classes[i].name = s1_class_names[i];
	}
	if (tag == NONE || !h3_cache_tag_get(s1.cache, tag, &t) || !t.address ||
		!h3_cache_block(s1.cache, t.address, 0x98, &count, &at))
	{
		platform_log("h3 sound1: no sound classes (sncl): the classes' defaults are stand-ins");
		return;
	}
	for (i = 0; i < count && i < S1_CLASSES; i++)
	{
		unsigned long o = at + 0x98 * (unsigned long)i;
		struct s1_class *c = &s1.classes[i];

		c->reverb = fieldf(o + 0x10);
		c->attack[0] = fieldf(o + 0x34);
		c->attack[1] = fieldf(o + 0x38);
		c->distance[0] = fieldf(o + 0x3C);
		c->distance[1] = fieldf(o + 0x40);
		c->gain[0] = fieldf(o + 0x44);
		c->gain[1] = fieldf(o + 0x48);
		if (s1_log(2))
			platform_log("h3 sound1: class %ld %s: distances %.1f..%.1f, attack %.1f..%.1f, gain %.1f..%.1f, reverb %.1f", i, c->name,
				c->distance[0], c->distance[1], c->attack[0], c->attack[1], c->gain[0], c->gain[1], c->reverb);
	}
}

static long tag_index_of(unsigned long group, char const *name)
{
	return h3_cache_find_tag(s1.cache, group, name);
}

/* a sound tag read (the cache's tag index): its s1 index, NONE if it is not one */
static long sound_get(long tag)
{
	struct h3_cache_tag t;
	struct s1_sound *s;
	short playback, scale, codec, first_range;
	long r, index;
	unsigned char const *codec_bytes;

	if (tag < 0 || tag >= s1.tag_count)
		return NONE;
	if (s1.sound_of_tag[tag] != NONE - 1)
		return s1.sound_of_tag[tag] < 0 ? NONE : s1.sound_of_tag[tag];
	s1.sound_of_tag[tag] = NONE;
	if (s1.sound_count >= S1_SOUNDS || !h3_cache_tag_get(s1.cache, tag, &t) || t.group_tag != 'snd!' || !t.address)
		return NONE;
	index = s1.sound_count;
	s = &s1.sounds[index];
	memset(s, 0, sizeof(*s));
	s->tag = tag;
	s->last = NONE;
	s->lod_far = NONE;
	s->flags = (unsigned short)field16(t.address);
	s->sound_class = field8(t.address + 2);
	s->range_count = field8(t.address + 3);
	codec = field16(t.address + 4);
	first_range = field16(t.address + 6);
	playback = field16(t.address + 0xC);
	scale = field16(t.address + 0xE);
	(void)scale;
	if (s->sound_class >= S1_CLASSES)
		s->sound_class = 0;
	if (s->range_count > S1_RANGES)
		s->range_count = S1_RANGES;
	if (codec < 0 || codec >= s1.codec_count || first_range < 0 || first_range + s->range_count > s1.range_count ||
		!(codec_bytes = h3_cache_at(s1.cache, s1.codecs + 3 * (unsigned long)codec, 3)) || codec_bytes[2] != 7)
	{
		return NONE;
	}
	s->channels = codec_bytes[1] == 1 ? 2 : 1;
	s->rate = codec_bytes[0] == 1 ? 44100 : codec_bytes[0] == 2 ? 32000 : codec_bytes[0] == 3 ? 48000 : 22050;
	/* the class's distances unless the playback sets its own (its flags
	bits 0..3: the don't-play, attack, minimum and maximum distances
	ignored - the class's then) */
	s->distance[0] = s1.classes[s->sound_class].distance[0];
	s->distance[1] = s1.classes[s->sound_class].distance[1];
	s->attack[0] = s1.classes[s->sound_class].attack[0];
	s->attack[1] = s1.classes[s->sound_class].attack[1];
	if (playback >= 0 && playback < s1.playback_count)
	{
		unsigned long o = s1.playbacks + 0x44 * (unsigned long)playback;
		unsigned long ignore = field32(o);

		if (!(ignore & 4) && fieldf(o + 0xC) > 0.0f)
			s->distance[0] = fieldf(o + 0xC), s->own_distance[0] = TRUE;
		if (!(ignore & 8) && fieldf(o + 0x10) > 0.0f)
			s->distance[1] = fieldf(o + 0x10), s->own_distance[1] = TRUE;
		if (!(ignore & 2) && fieldf(o + 0x8) > 0.0f)
			s->attack[1] = fieldf(o + 0x8), s->own_attack = TRUE;
		if (!(ignore & 1))
			s->dont_play = fieldf(o + 0x4);
		s->skip = fieldf(o + 0x14);
		s->gain_db = fieldf(o + 0x1C);
		s->gain_variance = fieldf(o + 0x20);
		s->pitch_bounds[0] = field16(o + 0x24);
		s->pitch_bounds[1] = field16(o + 0x26);
	}
	for (r = 0; r < s->range_count; r++)
	{
		unsigned long o = s1.ranges + 0xC * (unsigned long)(first_range + r);
		unsigned long encoded = field32(o + 8);
		short parameter = field16(o + 2);
		long k;

		s->first_permutation[r] = (long)(encoded & 0xFFFFF);
		s->permutation_count[r] = (long)((encoded >> 20) & 0x3F);
		s->bend[r][0] = -32768;
		s->bend[r][1] = 32767;
		if (parameter >= 0 && parameter < s1.parameter_count)
		{
			s->bend[r][0] = field16(s1.parameters + 0xE * (unsigned long)parameter + 2);
			s->bend[r][1] = field16(s1.parameters + 0xE * (unsigned long)parameter + 4);
		}
		if (s->first_permutation[r] + s->permutation_count[r] > s1.permutation_count)
			s->permutation_count[r] = 0;
		for (k = 0; k < s->permutation_count[r]; k++)
		{
			long p = s->first_permutation[r] + k;
			struct s1_permutation *q = &s1.permutations[p];
			unsigned long pa = s1.permutations_at + 0x14 * (unsigned long)p;
			long first_chunk = (long)field32(pa + 8), chunk_count = field16(pa + 0xC), c;
			signed char gain = (signed char)field8(pa + 0xE);

			if (q->size)
				continue;
			q->frames = field32(pa + 4);
			q->gain_db = (float)gain;
			q->channels = s->channels;
			q->rate = s->rate;
			q->resource = (long)(field32(t.address + 0x18) & 0xFFFF);
			if (chunk_count < 1 || first_chunk < 0 || first_chunk + chunk_count > s1.chunk_count)
				continue;
			q->offset = field32(s1.chunks + 0x20 * (unsigned long)first_chunk);
			q->size = field32(s1.chunks + 0x20 * (unsigned long)first_chunk + 4) & 0x3FFFFFFUL;
			for (c = 1; c < chunk_count; c++)
			{
				unsigned long at = s1.chunks + 0x20 * (unsigned long)(first_chunk + c);

				if (field32(at) != q->offset + q->size)
					break;
				q->size += field32(at + 4) & 0x3FFFFFFUL;
			}
			if (c < chunk_count || q->size % XMA_PACKET)
				q->size = 0;
			if (q->rate > 0 && (float)q->frames / (float)q->rate > s->longest)
				s->longest = (float)q->frames / (float)q->rate;
		}
	}
	/* (its far layer, where the map has one: <name>_lod_far - inferred
	pairing by name) */
	{
		char name[256];

		snprintf(name, sizeof(name), "%s_lod_far", h3_cache_tag_name(s1.cache, tag));
		s->lod_far = tag_index_of('snd!', name);
	}
	s->read_ok = TRUE;
	s1.sound_count++;
	s1.sound_of_tag[tag] = index;
	return index;
}

static long sound_named(char const *name)
{
	char path[256];

	snprintf(path, sizeof(path), "sound\\%s", name);
	return sound_get(tag_index_of('snd!', path));
}

/* whether a sound can play here: a permutation of it with samples on the
disc that has not failed to decode (the engine's own sound is kept silent
only for one that can) */
static boolean sound_decodable(long sound)
{
	long r, k;

	if (sound == NONE)
		return FALSE;
	for (r = 0; r < s1.sounds[sound].range_count; r++)
	{
		for (k = 0; k < s1.sounds[sound].permutation_count[r]; k++)
		{
			struct s1_permutation const *q = &s1.permutations[s1.sounds[sound].first_permutation[r] + k];

			if (q->size && q->state != 3)
				return TRUE;
		}
	}
	return FALSE;
}

/* ---------- private code: decoding (the worker thread) */

#if defined(HALO_BINK_FFMPEG)
static boolean permutation_decode(struct s1_permutation *q, short **out, unsigned long *out_frames)
{
	struct h3_resource r;
	unsigned char *stream = NULL;
	AVCodecContext *context = NULL;
	AVPacket *packet = NULL;
	AVFrame *frame = NULL;
	boolean ok = FALSE, have_resource = FALSE;
	unsigned long at, capacity, frames = 0;
	uint8_t extra[34];
	unsigned long mask = q->channels == 2 ? 3 : 4;
	const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_XMA2);
	short *pcm = NULL;

	if (!codec)
		return FALSE;
	/* (a damaged map's frame count: no more than its stream could hold - 64
	samples a byte -, and no buffer size that wraps) */
	if (q->channels < 1 || q->frames > q->size * 64UL || q->frames > (64UL << 20) / (unsigned long)q->channels)
		return FALSE;
	/* (the worker's own reader: no lock - the game's thread reads through
	the other; without one, the shared reader under cache_lock as before) */
	if (s1.worker_cache)
	{
		if (h3_cache_resource_get(s1.worker_cache, q->resource, &r))
		{
			have_resource = TRUE;
			if ((stream = malloc(q->size)) && !h3_resource_data_read(s1.worker_cache, &r, q->offset, q->size, stream))
			{
				free(stream);
				stream = NULL;
			}
			h3_resource_free(&r);
		}
	}
	else
	{
		unsigned long long held = 0;

		pthread_mutex_lock(&s1.cache_lock);
		held = vita_host_time_us();
		if (h3_cache_resource_get(s1.cache, q->resource, &r))
		{
			have_resource = TRUE;
			if ((stream = malloc(q->size)) && !h3_resource_data_read(s1.cache, &r, q->offset, q->size, stream))
			{
				free(stream);
				stream = NULL;
			}
			h3_resource_free(&r);
		}
		held = vita_host_time_us() - held;
		if ((unsigned long)held > s1.worker_hold_us_max)
			s1.worker_hold_us_max = (unsigned long)held;
		pthread_mutex_unlock(&s1.cache_lock);
	}
	if (!have_resource || !stream)
		goto done;
	/* XMA2WAVEFORMATEX's extension (as h3_sound.c gives it) */
	memset(extra, 0, sizeof(extra));
	extra[0] = 1;
	extra[2] = (uint8_t)mask;
	extra[6] = (uint8_t)q->frames, extra[7] = (uint8_t)(q->frames >> 8), extra[8] = (uint8_t)(q->frames >> 16), extra[9] = (uint8_t)(q->frames >> 24);
	extra[12] = 1;
	extra[31] = 4;
	extra[32] = 1;
	context = avcodec_alloc_context3(codec);
	packet = av_packet_alloc();
	frame = av_frame_alloc();
	if (!context || !packet || !frame)
		goto done;
	context->sample_rate = (int)q->rate;
	av_channel_layout_default(&context->ch_layout, q->channels);
	context->block_align = XMA_PACKET;
	context->extradata = av_mallocz(sizeof(extra) + AV_INPUT_BUFFER_PADDING_SIZE);
	if (!context->extradata)
		goto done;
	memcpy(context->extradata, extra, sizeof(extra));
	context->extradata_size = sizeof(extra);
	if (avcodec_open2(context, codec, NULL) < 0)
		goto done;
	capacity = q->frames + 4096;
	if (!(pcm = malloc(capacity * (unsigned long)q->channels * sizeof(short))))
		goto done;
	for (at = 0; at <= q->size; at += XMA_PACKET)
	{
		if (at < q->size)
		{
			if (av_new_packet(packet, XMA_PACKET) < 0)
				break;
			memcpy(packet->data, stream + at, XMA_PACKET);
			avcodec_send_packet(context, packet);
			av_packet_unref(packet);
		}
		else
			avcodec_send_packet(context, NULL);
		while (avcodec_receive_frame(context, frame) == 0)
		{
			int n, c, channels = frame->ch_layout.nb_channels;

			/* (wmapro's output is planar floats: any other format not read) */
			if (frame->format != AV_SAMPLE_FMT_FLTP || channels < 1)
			{
				av_frame_unref(frame);
				continue;
			}

			for (n = 0; n < frame->nb_samples && frames < capacity; n++, frames++)
			{
				for (c = 0; c < q->channels; c++)
				{
					/* (wmapro's: planar floats) */
					float v = ((float const *)frame->extended_data[c < channels ? c : 0])[n];
					int sample = (int)lrintf(v * 32767.0f);

					pcm[frames * (unsigned long)q->channels + (unsigned long)c] =
						(short)(sample > 32767 ? 32767 : sample < -32768 ? -32768 : sample);
				}
			}
			av_frame_unref(frame);
		}
	}
	/* (the stream's samples, as the permutation counts them) */
	if (frames > q->frames && q->frames)
		frames = q->frames;
	ok = frames > 0;
done:
	if (context)
		avcodec_free_context(&context);
	av_packet_free(&packet);
	av_frame_free(&frame);
	free(stream);
	if (!ok)
	{
		free(pcm);
		pcm = NULL;
	}
	*out = pcm;
	*out_frames = frames;
	return ok;
}
#else
/* (no FFmpeg) a permutation's Xbox ADPCM read from the level's sound pack into the pool: its frames whole blocks */
static boolean permutation_decode(struct s1_permutation *q, short **out, unsigned long *out_frames)
{
	long p = (long)(q - s1.permutations);
	int channels = 1;
	unsigned long bytes = h3_sound_pack_bytes(p, &channels), blocks, frames;
	void *samples;

	*out = NULL;
	*out_frames = 0;
	if (!bytes || channels != q->channels)
		return FALSE;
	blocks = bytes / (XBOX_ADPCM_BLOCK_BYTES * (unsigned long)channels);
	frames = (q->frames + XBOX_ADPCM_BLOCK_SAMPLES - 1) / XBOX_ADPCM_BLOCK_SAMPLES * XBOX_ADPCM_BLOCK_SAMPLES;
	if (!blocks)
		return FALSE;
	if (!(samples = h3_sound_pool_alloc(bytes)))
	{
		s1_pool_full = 1;
		return FALSE;
	}
	if (!h3_sound_pack_read(p, samples, bytes))
	{
		h3_sound_pool_free(samples);
		return FALSE;
	}
	*out = samples;
	*out_frames = frames < blocks * XBOX_ADPCM_BLOCK_SAMPLES ? frames : blocks * XBOX_ADPCM_BLOCK_SAMPLES;
	return TRUE;
}
#endif

static void *worker(void *unused)
{
	(void)unused;
	pthread_mutex_lock(&s1.lock);
	while (!s1.quit)
	{
		long p;
		struct s1_permutation *q;
		short *pcm = NULL;
		unsigned long frames = 0;
		boolean ok;

		if (!s1.job_count)
		{
			pthread_cond_wait(&s1.work, &s1.lock);
			continue;
		}
		p = s1.jobs[s1.job_head].permutation;
		s1.job_head = (s1.job_head + 1) % S1_JOBS;
		s1.job_count--;
		q = &s1.permutations[p];
		pthread_mutex_unlock(&s1.lock);
		{
			unsigned long long at = vita_host_time_us();

			ok = permutation_decode(q, &pcm, &frames);
#if !defined(HALO_BINK_FFMPEG)
			/* (the pack's samples are not PCM: nothing to measure) */
			if (0)
#else
			if (s1.log >= 3 && ok)
#endif
			{
				double sum = 0.0;
				unsigned long n;

				for (n = 0; n < frames * (unsigned long)q->channels; n++)
					sum += (double)pcm[n] * (double)pcm[n];
				platform_log("h3 sound1: permutation %ld decoded in %.1f ms (%lu frames, %d ch, %.1f dBFS RMS)", p,
					(double)(vita_host_time_us() - at) / 1000.0, frames, q->channels,
					sum > 0.0 ? 10.0 * log10(sum / (double)(frames * (unsigned long)q->channels) / (32768.0 * 32768.0)) : -180.0);
			}
		}
		pthread_mutex_lock(&s1.lock);
		if (ok)
		{
			q->pcm = pcm;
			q->pcm_frames = frames;
			s1.decoded_bytes += S1_HELD_BYTES(q);
			if (s1.decoded_bytes > s1.decoded_peak)
				s1.decoded_peak = s1.decoded_bytes;
			q->state = 2;
			s1.made_list[s1.made_count++] = p;
			s1.made++;
		}
#if !defined(HALO_BINK_FFMPEG)
		else if (s1_pool_full)
		{
			/* (asked again when it is next wanted, once others are let go) */
			s1_pool_full = 0;
			q->state = 0;
			s1.pool_full++;
		}
#endif
		else
		{
			q->state = 3;
			s1.failed++;
		}
	}
	pthread_mutex_unlock(&s1.lock);
	return NULL;
}

/* the decoded samples over the budget let go: the least recently used ones
no voice plays (on the game's thread) */
static void decoded_trim(void)
{
	enum { TRIM_CANDIDATES = 64 };
	long candidates[TRIM_CANDIDATES];

	while (s1.decoded_bytes > s1.decoded_limit)
	{
		long m, k, count = 0;

		/* (one pass over the permutations made finds the oldest no voice
		plays - up to 64, in age order -, let go oldest first: a pass over
		the whole gestalt for each one let go cost 2-7 ms of a frame on the
		Vita, where a small budget is over its limit most of the time) */
		pthread_mutex_lock(&s1.lock);
		for (m = 0; m < s1.made_count; m++)
		{
			long p = s1.made_list[m];
			struct s1_permutation const *q = &s1.permutations[p];

			if (q->state != 2 || q->users ||
				(count == TRIM_CANDIDATES && q->used_at >= s1.permutations[candidates[TRIM_CANDIDATES - 1]].used_at))
			{
				continue;
			}
			k = count < TRIM_CANDIDATES ? count++ : TRIM_CANDIDATES - 1;
			for (; k > 0 && s1.permutations[candidates[k - 1]].used_at > q->used_at; k--)
				candidates[k] = candidates[k - 1];
			candidates[k] = p;
		}
		for (k = 0; k < count && s1.decoded_bytes > s1.decoded_limit; k++)
		{
			struct s1_permutation *q = &s1.permutations[candidates[k]];

			s1.trimmed++;
			s1_trims_frame++;
			s1.decoded_bytes -= S1_HELD_BYTES(q);
			S1_SAMPLES_FREE(q->pcm);
			q->pcm = NULL;
			q->state = 0;
			for (m = 0; m < s1.made_count; m++)
			{
				if (s1.made_list[m] == candidates[k])
				{
					s1.made_list[m] = s1.made_list[--s1.made_count];
					break;
				}
			}
		}
		pthread_mutex_unlock(&s1.lock);
		if (!count)
			return;
	}
}

static boolean permutation_ask(long p, boolean urgent);

/* a permutation asked for (made on the worker thread, before those only
preloaded): TRUE once its samples are there */
static boolean permutation_ready(long p)
{
	return permutation_ask(p, TRUE);
}

static boolean permutation_ask(long p, boolean urgent)
{
	struct s1_permutation *q;

	if (p < 0 || p >= s1.permutation_count)
		return FALSE;
	q = &s1.permutations[p];
	q->used_at = ++s1.clock;
	if (q->state == 2)
		return TRUE;
	if (q->state == 0 && q->size)
	{
		pthread_mutex_lock(&s1.lock);
		if (s1.job_count < S1_JOBS)
		{
			if (urgent)
			{
				s1.job_head = (s1.job_head + S1_JOBS - 1) % S1_JOBS;
				s1.jobs[s1.job_head].permutation = p;
			}
			else
				s1.jobs[(s1.job_head + s1.job_count) % S1_JOBS].permutation = p;
			s1.job_count++;
			q->state = 1;
			pthread_cond_signal(&s1.work);
		}
		pthread_mutex_unlock(&s1.lock);
	}
	else if (q->state == 1 && urgent)
	{
		long k;

		/* (already asked, behind others: moved to the front) */
		pthread_mutex_lock(&s1.lock);
		for (k = 1; k < s1.job_count; k++)
		{
			long slot = (s1.job_head + k) % S1_JOBS;

			if (s1.jobs[slot].permutation == p)
			{
				s1.jobs[slot].permutation = s1.jobs[s1.job_head].permutation;
				s1.jobs[s1.job_head].permutation = p;
				break;
			}
		}
		pthread_mutex_unlock(&s1.lock);
	}
	return FALSE;
}

/* every permutation of a sound asked for ahead of its first play */
static void sound_preload(long sound)
{
	long r, k;

	if (sound == NONE)
		return;
	for (r = 0; r < s1.sounds[sound].range_count; r++)
	{
		for (k = 0; k < s1.sounds[sound].permutation_count[r]; k++)
			permutation_ask(s1.sounds[sound].first_permutation[r] + k, FALSE);
	}
}

/* ---------- private code: voices */

static long sound_pick_permutation(long sound, float pitch_cents)
{
	struct s1_sound *s = &s1.sounds[sound];
	long r, range = 0, count, pick;

	for (r = 0; r < s->range_count; r++)
	{
		if (pitch_cents >= s->bend[r][0] && pitch_cents <= s->bend[r][1] && s->permutation_count[r])
		{
			range = r;
			break;
		}
	}
	count = s->permutation_count[range];
	if (count < 1)
		return NONE;
	pick = (long)(s1_random() % (unsigned long)count);
	/* (never the same take twice in a row) */
	if (count > 1 && s->first_permutation[range] + pick == s->last)
		pick = (pick + 1 + (long)(s1_random() % (unsigned long)(count - 1))) % count;
	s->last = (short)(s->first_permutation[range] + pick);
	return s->first_permutation[range] + pick;
}

static boolean object_alive(long object)
{
	return object != NONE && object_try_and_get(object) != NULL;
}

static void voice_source_point(struct s1_voice const *v, real_point3d *point)
{
	*point = v->point;
	if (object_alive(v->object))
		object_get_origin(v->object, point);
}

static float distance_to_listener(real_point3d const *p)
{
	float dx = p->x - s1.listener.x, dy = p->y - s1.listener.y, dz = p->z - s1.listener.z;

	return sqrtf(dx * dx + dy * dy + dz * dz);
}

/* a voice's level now, linear (its own, its class's script gain, its fade,
the calibration; a 3D one's attack fade and its maximum distance) */
static float voice_gain(struct s1_voice const *v)
{
	float gain = db_to_gain(v->level_db + H3S1_MIX_DB) * v->fade * s1.classes[v->sound_class].script_gain;

	if (v->loop != NONE && v->loop >= 0 && v->loop < S1_LOOPS && s1.loops[v->loop].used)
		gain *= s1.loops[v->loop].scale_gain;
	if (v->three_d)
	{
		real_point3d p;
		float d;

		voice_source_point(v, &p);
		d = distance_to_listener(&p);
		if (v->distance[1] > 0.0f && d > v->distance[1])
			return 0.0f;
		/* (a far layer's attack: silent nearer than its lower bound, whole
		from its upper - inferred) */
		if (v->attack[1] > 0.0f && v->attack[1] > v->attack[0])
		{
			float t = (d - v->attack[0]) / (v->attack[1] - v->attack[0]);

			gain *= t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
		}
		gain *= db_to_gain(H3S1_3D_MAKEUP_DB);
	}
	return gain;
}

static LONG millibels(float gain)
{
	float mb;

	if (gain <= 1.0e-5f)
		return -10000;
	mb = 2000.0f * log10f(gain);
	return mb < -10000.0f ? -10000 : mb > 2400.0f ? 2400 : (LONG)mb;
}

/* a voice on speakers off the front pair only (the back pair, the
subwoofer): the port mixes nothing of a 2D voice whose front gains are
silent (dsound_sdl.c's mix_voice "turned all the way down"), so its stream
plays at 0 dB with the front pair at -56 dB (under the quiet floor's knee: out
at about -96 dB) and its level in its own bins */
static void voice_bins_level(struct s1_voice *v, float gain)
{
	LONG level = millibels(gain);
	DWORD mask = v->role == _role_lfe ? 0xB : (DSMIXBIN_FRONT_LEFT | DSMIXBIN_FRONT_RIGHT | DSMIXBIN_BACK_LEFT | DSMIXBIN_BACK_RIGHT);
	LONG volumes[4];

	volumes[0] = volumes[1] = -5600;
	volumes[2] = volumes[3] = level <= -10000 ? -10000 : level - (v->channels == 1 && v->role != _role_lfe ? 301 : 0);
	IDirectSoundStream_SetVolume(v->stream, 0);
	IDirectSoundStream_SetMixBinVolumes(v->stream, mask, volumes);
}

static boolean voice_off_front(struct s1_voice const *v)
{
	return !v->three_d && (v->role == _role_lfe || (v->bins == 1 && s1.surround));
}

/* the voice's place, volume and bins sent to its stream */
static void voice_apply(struct s1_voice *v)
{
	float gain = voice_gain(v);

	if (!v->stream)
		return;
	if (v->role == _role_lfe)
	{
		struct s1_voice const *of = v->lfe_of >= 0 ? &s1.voices[v->lfe_of] : NULL;
		real_point3d p;
		float d, lfe = 0.0f;

		/* (the subwoofer's share of an explosion: 17.5 dB under the front
		speakers' level of it - its gain at the listener less 30 dB here -,
		none past 20 units - inferred from two measured explosions) */
		if (of && of->used)
		{
			voice_source_point(of, &p);
			d = distance_to_listener(&p);
			lfe = voice_gain(of) * db_to_gain(-30.0f - H3S1_3D_MAKEUP_DB) *
				(d <= of->distance[0] ? 1.0f : of->distance[0] / d);
			if (d > 20.0f)
				lfe = 0.0f;
		}
		voice_bins_level(v, lfe);
		if (s1_log(2) && (s1.ticks % 15) == 0)
			platform_log("h3 sound1: LFE voice %lu of %ld: %.4f (%ld mB) cursor %lu ending %d", v->id, v->lfe_of, lfe, (long)millibels(lfe), v->cursor,
				(int)v->ending);
		return;
	}
	if (voice_off_front(v))
	{
		voice_bins_level(v, gain);
		return;
	}
	IDirectSoundStream_SetVolume(v->stream, millibels(gain));
	if (v->three_d)
	{
		real_point3d p;
		float d[3], left[3], f[3], u[3];

		/* (the engine's listener stands at the origin facing +x, +z up -
		sound_manager.c's refresh_listener: its voices are placed relative
		to the camera. So are these: forward, left, up of the camera, as the
		engine's DSOUND_POINT3D lays them out) */
		voice_source_point(v, &p);
		d[0] = p.x - s1.listener.x, d[1] = p.y - s1.listener.y, d[2] = p.z - s1.listener.z;
		f[0] = s1.listener_forward.i, f[1] = s1.listener_forward.j, f[2] = s1.listener_forward.k;
		u[0] = s1.listener_up.i, u[1] = s1.listener_up.j, u[2] = s1.listener_up.k;
		left[0] = u[1] * f[2] - u[2] * f[1];
		left[1] = u[2] * f[0] - u[0] * f[2];
		left[2] = u[0] * f[1] - u[1] * f[0];
		IDirectSoundStream_SetPosition(v->stream, d[0] * f[0] + d[1] * f[1] + d[2] * f[2], d[0] * u[0] + d[1] * u[1] + d[2] * u[2],
			d[0] * left[0] + d[1] * left[1] + d[2] * left[2], DS3D_IMMEDIATE);
	}
}

static boolean voice_open(struct s1_voice *v)
{
	WAVEFORMATEX format;
	DSSTREAMDESC description;
	LPDIRECTSOUNDSTREAM stream = NULL;

	memset(&format, 0, sizeof(format));
#if !defined(HALO_BINK_FFMPEG)
	/* (the pack's samples: Xbox ADPCM, decoded by the mixer as it plays them) */
	format.wFormatTag = WAVE_FORMAT_XBOX_ADPCM;
	format.nChannels = (WORD)v->channels;
	format.nSamplesPerSec = (DWORD)v->rate;
	format.wBitsPerSample = 4;
	format.nBlockAlign = (WORD)(XBOX_ADPCM_BLOCK_BYTES * v->channels);
	format.nAvgBytesPerSec = (DWORD)(v->rate / XBOX_ADPCM_BLOCK_SAMPLES * XBOX_ADPCM_BLOCK_BYTES * v->channels);
#else
	format.wFormatTag = WAVE_FORMAT_PCM;
	format.nChannels = (WORD)v->channels;
	format.nSamplesPerSec = (DWORD)v->rate;
	format.wBitsPerSample = 16;
	format.nBlockAlign = (WORD)(2 * v->channels);
	format.nAvgBytesPerSec = (DWORD)(v->rate * 2 * v->channels);
#endif
	memset(&description, 0, sizeof(description));
	description.dwFlags = v->three_d ? DSSTREAMCAPS_CTRL3D : 0;
	description.lpwfxFormat = &format;
	if (IDirectSound_CreateSoundStream(NULL, &description, &stream, NULL) != DS_OK || !stream)
		return FALSE;
	v->stream = stream;
	if (v->pitch != 1.0f)
		IDirectSoundStream_SetFrequency(stream, (DWORD)((float)v->rate * v->pitch));
	if (v->three_d)
	{
		DSI3DL2BUFFER i3dl2;

		IDirectSoundStream_SetMode(stream, DS3DMODE_NORMAL, DS3D_IMMEDIATE);
		IDirectSoundStream_SetMinDistance(stream, v->distance[0] > 0.05f ? v->distance[0] : 0.05f, DS3D_IMMEDIATE);
		IDirectSoundStream_SetMaxDistance(stream, v->distance[1] > v->distance[0] ? v->distance[1] : v->distance[0] + 1.0f, DS3D_IMMEDIATE);
		/* (the class's reverb gain on the room send - inferred) */
		memset(&i3dl2, 0, sizeof(i3dl2));
		i3dl2.lRoom = i3dl2.lRoomHF = (LONG)(s1.classes[v->sound_class].reverb * 100.0f);
		if (i3dl2.lRoom < -10000)
			i3dl2.lRoom = i3dl2.lRoomHF = -10000;
		IDirectSoundStream_SetI3DL2Source(stream, &i3dl2, DS3D_IMMEDIATE);
	}
	else
	{
		/* (2D: front pair, back pair; the LFE's to the subwoofer alone; on
		stereo output the back pair's into the front - inferred) */
		DWORD mask = v->role == _role_lfe ? 0x8 : (v->bins == 1 && s1.surround) ? (DSMIXBIN_BACK_LEFT | DSMIXBIN_BACK_RIGHT) :
			(DSMIXBIN_FRONT_LEFT | DSMIXBIN_FRONT_RIGHT);

		if (voice_off_front(v))
		{
			/* (the back pair or the subwoofer: voice_bins_level, from voice_apply) */
			IDirectSoundStream_SetMixBins(stream, v->role == _role_lfe ? 0xB :
				(DSMIXBIN_FRONT_LEFT | DSMIXBIN_FRONT_RIGHT | DSMIXBIN_BACK_LEFT | DSMIXBIN_BACK_RIGHT));
		}
		else if (v->channels == 1)
		{
			LONG volumes[2] = { -301, -301 };

			IDirectSoundStream_SetMixBins(stream, mask);
			IDirectSoundStream_SetMixBinVolumes(stream, mask, volumes);
		}
		else
			IDirectSoundStream_SetMixBins(stream, mask);
	}
	voice_apply(v);
	if (v->role == _role_lfe && s1_log(1))
		platform_log("h3 sound1: LFE voice of %ld opened (%d ch)", v->lfe_of, v->channels);
	return TRUE;
}

static void voice_free_body(long index);

/* (a voice freed: timed, part 8 - its stream flushed and let go takes the
mixer's lock) */
static void voice_free(long index)
{
	unsigned long long t0;

	if (!s1.voices[index].used)
		return;
	if (s1_free_depth++)
	{
		voice_free_body(index);
		s1_free_depth--;
		return;
	}
	t0 = vita_host_time_us();
	voice_free_body(index);
	s1_frees_frame++;
	s1_part_add(8, (unsigned long)(vita_host_time_us() - t0));
	s1_free_depth--;
}

static void voice_free_body(long index)
{
	struct s1_voice *v = &s1.voices[index];

	if (!v->used)
		return;
	if (v->stream)
	{
		IDirectSoundStream_Flush(v->stream);
		IDirectSoundStream_Release(v->stream);
	}
	if (v->permutation != NONE && s1.permutations[v->permutation].users > 0)
		s1.permutations[v->permutation].users--;
#if !defined(HALO_BINK_FFMPEG)
	/* (its stream flushed: the mixer holds none of its packets now) */
	{
		int k;

		for (k = 0; k < S1_PACKETS; k++)
		{
			if (v->packet_permutation[k] != NONE && s1.permutations[v->packet_permutation[k]].users > 0)
				s1.permutations[v->packet_permutation[k]].users--;
		}
	}
#endif
	if (v->has_lfe)
	{
		long k;

		for (k = 0; k < S1_VOICES; k++)
		{
			if (s1.voices[k].used && s1.voices[k].role == _role_lfe && s1.voices[k].lfe_of == index)
				voice_free(k);
		}
	}
	if (v->loop != NONE && v->track != NONE && s1.loops[v->loop].used && s1.loops[v->loop].tracks[v->track].voice == index)
		s1.loops[v->loop].tracks[v->track].voice = NONE;
	if (s1.line_voice == index)
	{
		s1.line_voice = NONE;
		s1.line_ended = s1.ticks;
	}
	memset(v, 0, sizeof(*v));
	v->loop = v->track = NONE;
	v->permutation = NONE;
	v->object = NONE;
	v->lfe_of = NONE;
}

static long voice_new(void)
{
	long i, quietest = NONE;

	for (i = 0; i < S1_VOICES; i++)
	{
		if (!s1.voices[i].used)
		{
			memset(&s1.voices[i], 0, sizeof(s1.voices[i]));
			s1.voices[i].used = TRUE;
			s1.voices[i].id = ++s1.next_id;
			s1.voices[i].loop = s1.voices[i].track = NONE;
			s1.voices[i].permutation = NONE;
			s1.voices[i].object = NONE;
			s1.voices[i].lfe_of = NONE;
			s1.voices[i].next_permutation = NONE;
			s1.voices[i].fade = s1.voices[i].fade_target = 1.0f;
#if !defined(HALO_BINK_FFMPEG)
			{
				int k;

				for (k = 0; k < S1_PACKETS; k++)
					s1.voices[i].packet_permutation[k] = NONE;
			}
#endif
			return i;
		}
		/* (all taken: the oldest impulse gives way) */
		if (s1.voices[i].role == _role_impulse && (quietest == NONE || s1.voices[i].id < s1.voices[quietest].id))
			quietest = i;
	}
	if (quietest == NONE)
		return NONE;
	voice_free(quietest);
	return voice_new();
}

/* where a track's voice goes once its permutation is queued to its end: the
next permutation to queue on it (the same format), NONE none (it ends) */
static long track_next(struct s1_voice *v);

/* packets queued on a voice: up to S1_AHEAD_FRAMES ahead */
static void voice_feed(long index)
{
	struct s1_voice *v = &s1.voices[index];
	unsigned long pending = 0;
	int k;

	if (!v->stream || v->waiting)
		return;
	for (k = 0; k < S1_PACKETS; k++)
	{
		if (v->statuses[k] == XMEDIAPACKET_STATUS_PENDING)
			pending += v->sizes[k];
	}
	/* (a track's next permutation chosen and asked for 2 s before its end, so it is made in time) */
	if (v->role == _role_track && v->next_permutation == NONE && !v->ending &&
		s1.permutations[v->permutation].pcm_frames < v->cursor + (unsigned long)(2 * v->rate))
	{
		v->next_permutation = track_next(v);
		if (v->next_permutation != NONE)
			permutation_ready(v->next_permutation);
	}
	while (pending < (v->role == _role_track ? S1_TRACK_AHEAD_FRAMES : S1_AHEAD_FRAMES) && !v->ending)
	{
		struct s1_permutation *q = &s1.permutations[v->permutation];
		unsigned long count;
		XMEDIAPACKET packet;
		int slot = v->next_packet;

		if (v->statuses[slot] == XMEDIAPACKET_STATUS_PENDING)
			break;
		if (v->cursor >= q->pcm_frames)
		{
			long next;

			/* (the next chosen once, then waited for: track_next moves the track on) */
			if (v->role == _role_track && v->next_permutation == NONE)
				v->next_permutation = track_next(v);
			next = v->role == _role_track ? v->next_permutation : NONE;

			if (next == NONE || !permutation_ready(next))
			{
				/* (its next not made yet: try again next frame) */
				if (next != NONE)
					break;
				v->ending = TRUE;
				break;
			}
			if (s1.permutations[next].channels != v->channels || s1.permutations[next].rate != v->rate)
			{
				v->ending = TRUE;
				break;
			}
			q->users--;
			v->permutation = next;
			v->next_permutation = NONE;
			v->cursor = 0;
			q = &s1.permutations[next];
			q->users++;
		}
		count = q->pcm_frames - v->cursor;
		if (count > S1_PACKET_FRAMES)
			count = S1_PACKET_FRAMES;
		memset(&packet, 0, sizeof(packet));
#if !defined(HALO_BINK_FFMPEG)
		/* (whole blocks: cursor and count are; the slot's last packet done, its permutation let be) */
		packet.pvBuffer = (unsigned char *)q->pcm + v->cursor / XBOX_ADPCM_BLOCK_SAMPLES * XBOX_ADPCM_BLOCK_BYTES * (unsigned long)v->channels;
		packet.dwMaxSize = count / XBOX_ADPCM_BLOCK_SAMPLES * XBOX_ADPCM_BLOCK_BYTES * (unsigned long)v->channels;
		if (v->packet_permutation[slot] != NONE && s1.permutations[v->packet_permutation[slot]].users > 0)
			s1.permutations[v->packet_permutation[slot]].users--;
		v->packet_permutation[slot] = v->permutation;
		q->users++;
#else
		packet.pvBuffer = q->pcm + v->cursor * (unsigned long)v->channels;
		packet.dwMaxSize = count * 2 * (unsigned long)v->channels;
#endif
		packet.pdwStatus = &v->statuses[slot];
		v->statuses[slot] = XMEDIAPACKET_STATUS_PENDING;
		v->sizes[slot] = count;
		if (IDirectSoundStream_Process(v->stream, &packet, NULL) != S_OK)
		{
			v->statuses[slot] = XMEDIAPACKET_STATUS_SUCCESS;
			break;
		}
		v->next_packet = (slot + 1) % S1_PACKETS;
		v->cursor += count;
		pending += count;
	}
}

static boolean voice_finished(struct s1_voice const *v)
{
	int k;

	if (!v->ending)
		return FALSE;
	for (k = 0; k < S1_PACKETS; k++)
	{
		if (v->statuses[k] == XMEDIAPACKET_STATUS_PENDING)
			return FALSE;
	}
	return TRUE;
}

/* a voice started: the sound's permutation (by pitch), its level, its place */
struct s1_play
{
	long sound;
	float level_db;             /* (added: track, detail, line gains) */
	float scale;                /* (0..1: the class gain's place between its bounds) */
	float pitch_cents;
	boolean three_d;
	long object;
	real_point3d point;
	short bins;
	short role;
	long loop, track;
	short part;
	float fade_in;              /* (seconds; 0 none) */
	long permutation;           /* (NONE: picked here) */
};

static void play_defaults(struct s1_play *p, long sound)
{
	memset(p, 0, sizeof(*p));
	p->sound = sound;
	p->scale = 1.0f;
	p->object = NONE;
	p->loop = p->track = NONE;
	p->permutation = NONE;
}

/* whether the class's gain bounds are added to a play's level: yes - the
original game's per-play levels are the tags' own (the track's -11 dB, the rifle's -5
dB), the class's a stage of its own: music (class gain 0) sits +10 dB over a
bed (ambient -12) only with it, and the far frag's layer (-15) under
the near one's (-12). Inferred; HALO_H3_SOUND1_CLASS_GAIN=0 leaves them out
(the mix then 12 dB lower than calibrated) */
static boolean s1_class_gains(void)
{
	static int wanted = -1;

	if (wanted < 0)
		wanted = !(getenv("HALO_H3_SOUND1_CLASS_GAIN") && !atoi(getenv("HALO_H3_SOUND1_CLASS_GAIN")));
	return wanted > 0;
}

static long play(struct s1_play const *p)
{
	struct s1_sound *s;
	struct s1_class const *c;
	long index, permutation;
	struct s1_voice *v;
	float pitch;

	if (!s1.active || p->sound == NONE)
		return NONE;
	s = &s1.sounds[p->sound];
	c = &s1.classes[s->sound_class];
	if (p->role == _role_impulse && s->skip > 0.0f && s1_random_real(0.0f, 1.0f) < s->skip)
		return NONE;
	pitch = p->pitch_cents;
	if (s->pitch_bounds[1] > s->pitch_bounds[0])
		pitch += s1_random_real((float)s->pitch_bounds[0], (float)s->pitch_bounds[1]);
	permutation = p->permutation != NONE ? p->permutation : sound_pick_permutation(p->sound, pitch);
	if (permutation == NONE || !s1.permutations[permutation].size)
		return NONE;
	if ((index = voice_new()) == NONE)
		return NONE;
	v = &s1.voices[index];
	v->role = p->role;
	v->sound = p->sound;
	v->sound_class = s->sound_class;
	v->permutation = permutation;
	v->channels = s1.permutations[permutation].channels;
	v->rate = s1.permutations[permutation].rate;
	v->pitch = powf(2.0f, pitch / 1200.0f);
	v->level_db = (s1_class_gains() ? c->gain[0] + (c->gain[1] - c->gain[0]) * p->scale : 0.0f) + s->gain_db -
		(s->gain_variance > 0.0f ? s1_random_real(0.0f, s->gain_variance) : 0.0f) + s1.permutations[permutation].gain_db + p->level_db;
	v->three_d = p->three_d;
	v->object = p->object;
	v->point = p->point;
	v->bins = p->bins;
	v->distance[0] = s->distance[0];
	v->distance[1] = s->distance[1];
	v->attack[0] = s->own_attack ? 0.0f : s->attack[0];
	v->attack[1] = s->attack[1];
	if (!(v->attack[1] > v->attack[0]))
		v->attack[0] = v->attack[1] = 0.0f;
	v->loop = p->loop;
	v->track = p->track;
	v->part = p->part;
	v->started_tick = s1.ticks;
	v->fade = v->fade_target = 1.0f;
	if (p->fade_in > 0.0f)
	{
		v->fade = 0.0f;
		v->fade_rate = 1.0f / p->fade_in;
	}
	s1.permutations[permutation].users++;
	v->waiting = TRUE;
	s1.started++;
	if (s1_log(1))
		platform_log("h3 sound1: %lu %s %s (%s) %.1f dB%s perm %ld %d ch %ld Hz at %.1f %.1f %.1f (object %lx, %.1f wu, distances %.1f..%.1f) tick %ld frame %lu",
			v->id, p->role == _role_track ? "track" : p->role == _role_detail ? "detail" : p->role == _role_line ? "line" : "impulse",
			h3_cache_tag_name(s1.cache, s->tag), c->name, v->level_db, v->three_d ? " 3D" : p->bins == 1 ? " 2D rear" : " 2D",
			permutation, v->channels, v->rate, p->point.x, p->point.y, p->point.z, (unsigned long)p->object,
			v->three_d ? distance_to_listener(&p->point) : 0.0f, v->distance[0], v->distance[1], s1.ticks, audio_capture_frames());
	/* (explosions: the subwoofer's share) */
	if (s->sound_class == 1 && v->three_d && s1.surround)
	{
		long l = voice_new();

		if (l != NONE)
		{
			struct s1_voice *w = &s1.voices[l];

			v = &s1.voices[index];
			*w = *v;
			w->id = ++s1.next_id;
			w->role = _role_lfe;
			w->three_d = FALSE;
			w->lfe_of = index;
			w->loop = w->track = NONE;
			w->has_lfe = FALSE;
			s1.permutations[permutation].users++;
			v->has_lfe = TRUE;
		}
	}
	return index;
}

static void voice_stop(long index, float fade_seconds)
{
	struct s1_voice *v;

	if (index == NONE || !s1.voices[index].used)
		return;
	v = &s1.voices[index];
	if (fade_seconds <= 0.0f)
	{
		voice_free(index);
		return;
	}
	v->stopping = TRUE;
	v->fade_target = 0.0f;
	v->fade_rate = 1.0f / fade_seconds;
}

/* ---------- private code: looping sounds */

static long loop_start(long tag, boolean three_d, long object, real_point3d const *point, float gain_db, short owner, long owner_index);
static void loop_stop(long index, boolean immediately);

static long reference_sound(unsigned long address)
{
	long tag = h3_cache_reference(s1.cache, address);

	return tag == NONE ? NONE : sound_get(tag);
}

/* a track's next part's sound: in -> loop -> (alt) -> out */
static void track_start_part(long loop, long track, short part, float fade_in)
{
	struct s1_loop *l = &s1.loops[loop];
	struct s1_track *t = &l->tracks[track];
	struct s1_play p;
	long sound = t->sound[part];

	if (sound == NONE)
		return;
	play_defaults(&p, sound);
	p.role = _role_track;
	p.loop = loop;
	p.track = track;
	p.part = part;
	p.level_db = t->gain_db + l->gain_db;
	p.three_d = l->three_d;
	p.object = l->object;
	p.point = l->point;
	p.bins = t->effect == 2 ? 1 : 0;
	if (t->effect == 2)
		p.level_db += H3S1_REAR_DB;
	p.fade_in = fade_in;
	t->part = part;
	t->voice = play(&p);
	if (t->voice != NONE && l->three_d)
	{
		/* (the loop's distances where it sets them) */
		if (l->distance[1] > 0.0f)
		{
			s1.voices[t->voice].distance[0] = l->distance[0] > 0.0f ? l->distance[0] : s1.voices[t->voice].distance[0];
			s1.voices[t->voice].distance[1] = l->distance[1];
		}
	}
}

static long track_next(struct s1_voice *v)
{
	struct s1_loop *l;
	struct s1_track *t;
	short part;

	if (v->loop == NONE || v->track == NONE || !s1.loops[v->loop].used)
		return NONE;
	l = &s1.loops[v->loop];
	t = &l->tracks[v->track];
	part = v->part;
	switch (part)
	{
	case _part_in:
		part = l->alternate && t->sound[_part_alt] != NONE ? _part_alt : _part_loop;
		break;
	case _part_loop:
	case _part_alt:
		if (l->stopping)
			part = part == _part_alt && t->sound[_part_alt_out] != NONE ? _part_alt_out : _part_out;
		else if (l->alternate && t->sound[_part_alt] != NONE)
			part = _part_alt;
		else
			part = _part_loop;
		/* (not a loop: its permutations once each, then it ends) */
		if ((l->flags & 2) && !l->stopping && ++t->played >= s1.sounds[t->sound[v->part]].permutation_count[0])
			part = _part_out;
		break;
	default:
		return NONE;
	}
	if (part >= 6 || t->sound[part] == NONE)
		return NONE;
	v->part = part;
	t->part = part;
	v->sound = t->sound[part];
	return sound_pick_permutation(t->sound[part], 0.0f);
}

static long loop_start(long tag, boolean three_d, long object, real_point3d const *point, float gain_db, short owner, long owner_index)
{
	struct h3_cache_tag ht;
	struct s1_loop *l;
	long i, count = 0;
	unsigned long at = 0;

	if (!s1.active || tag == NONE || !h3_cache_tag_get(s1.cache, tag, &ht) || ht.group_tag != 'lsnd' || !ht.address)
		return NONE;
	for (i = 0; i < S1_LOOPS && s1.loops[i].used; i++)
		;
	if (i == S1_LOOPS)
		return NONE;
	l = &s1.loops[i];
	memset(l, 0, sizeof(*l));
	l->used = TRUE;
	l->tag = tag;
	l->flags = field32(ht.address);
	l->distance[0] = fieldf(ht.address + 0xC);
	l->distance[1] = fieldf(ht.address + 0x10);
	l->sound_class = (unsigned char)field16(ht.address + 0x24);
	if (l->sound_class >= S1_CLASSES)
		l->sound_class = 0;
	l->three_d = three_d;
	l->object = object;
	if (point)
		l->point = *point;
	l->gain_db = gain_db;
	l->fade = l->fade_target = 1.0f;
	l->scale_gain = 1.0f;
	l->owner = owner;
	l->owner_index = owner_index;
	if (h3_cache_block(s1.cache, ht.address + 0x28, 0x90, &count, &at))
	{
		long k;

		for (k = 0; k < count && l->track_count < S1_TRACKS; k++)
		{
			unsigned long o = at + 0x90 * (unsigned long)k;
			struct s1_track *t = &l->tracks[l->track_count++];

			t->flags = field32(o + 4);
			t->gain_db = fieldf(o + 8);
			t->fade_in = fieldf(o + 0xC);
			t->fade_out = fieldf(o + 0x10);
			t->sound[_part_none] = NONE;
			t->sound[_part_in] = reference_sound(o + 0x14);
			t->sound[_part_loop] = reference_sound(o + 0x24);
			t->sound[_part_out] = reference_sound(o + 0x34);
			t->sound[_part_alt] = reference_sound(o + 0x44);
			t->sound[_part_alt_out] = reference_sound(o + 0x54);
			t->effect = field16(o + 0x64);
			t->voice = NONE;
		}
	}
	count = 0;
	if (h3_cache_block(s1.cache, ht.address + 0x34, 0x3C, &count, &at))
	{
		long k;

		for (k = 0; k < count && l->detail_count < S1_DETAILS; k++)
		{
			unsigned long o = at + 0x3C * (unsigned long)k;
			struct s1_detail *d = &l->details[l->detail_count++];

			d->sound = reference_sound(o + 4);
			d->period[0] = fieldf(o + 0x14);
			d->period[1] = fieldf(o + 0x18);
			d->gain_db = fieldf(o + 0x1C);
			d->flags = field32(o + 0x20);
			d->yaw[0] = fieldf(o + 0x24);
			d->yaw[1] = fieldf(o + 0x28);
			d->pitch[0] = fieldf(o + 0x2C);
			d->pitch[1] = fieldf(o + 0x30);
			d->distance[0] = fieldf(o + 0x34);
			d->distance[1] = fieldf(o + 0x38);
			/* (bit 2: start with the loop; else a period first) */
			d->next = (d->flags & 4) ? s1_random_real(0.0f, 1.0f) : s1_random_real(d->period[0], d->period[1]);
			sound_preload(d->sound);
		}
	}
	/* (music that stops the other music: bit 2) */
	if (l->flags & 4)
	{
		long k;

		for (k = 0; k < S1_LOOPS; k++)
		{
			if (k != i && s1.loops[k].used && (s1.loops[k].sound_class == 32 || s1.loops[k].sound_class == 38))
				loop_stop(k, FALSE);
		}
	}
	for (count = 0; count < l->track_count; count++)
	{
		struct s1_track *t = &l->tracks[count];

		sound_preload(t->sound[_part_in]);
		sound_preload(t->sound[_part_loop]);
		track_start_part(i, count, t->sound[_part_in] != NONE ? _part_in : _part_loop, 0.0f);
	}
	if (s1_log(1))
		platform_log("h3 sound1: loop %ld %s started (%ld tracks, %ld details, %s, owner %d) tick %ld", i, h3_cache_tag_name(s1.cache, tag),
			l->track_count, l->detail_count, three_d ? "3D" : "2D", (int)owner, s1.ticks);
	return i;
}

static void loop_stop(long index, boolean immediately)
{
	struct s1_loop *l;
	long k;

	if (index == NONE || !s1.loops[index].used)
		return;
	l = &s1.loops[index];
	if (immediately)
	{
		for (k = 0; k < l->track_count; k++)
			voice_stop(l->tracks[k].voice, 0.0f);
		l->used = FALSE;
		return;
	}
	if (l->stopping)
		return;
	l->stopping = TRUE;
	for (k = 0; k < l->track_count; k++)
	{
		struct s1_track *t = &l->tracks[k];
		struct s1_voice *v;

		if (t->voice == NONE || !s1.voices[t->voice].used)
			continue;
		v = &s1.voices[t->voice];
		/* (no out: a fade - the track's fade out time, else 1 s, inferred) */
		if (t->sound[_part_out] == NONE)
			voice_stop(t->voice, t->fade_out > 0.0f ? t->fade_out : 1.0f);
		else
		{
			/* (the out starts now, the loop fading under it in 0.3 s - its
			samples queued ahead are not waited out; inferred: in the original game the
			out plays when the script stops it) */
			short out = v->part == _part_alt && t->sound[_part_alt_out] != NONE ? _part_alt_out : _part_out;

			voice_stop(t->voice, v->part == _part_in ? 0.05f : 0.3f);
			track_start_part(index, k, out, 0.0f);
		}
	}
	if (s1_log(1))
		platform_log("h3 sound1: loop %ld %s stopping tick %ld", index, h3_cache_tag_name(s1.cache, l->tag), s1.ticks);
}

static void loop_update(long index, float dt)
{
	struct s1_loop *l = &s1.loops[index];
	long k;
	boolean any = FALSE;
	real_point3d centre = l->point;

	if (l->object != NONE)
	{
		if (!object_alive(l->object))
		{
			loop_stop(index, FALSE);
			l->object = NONE;
		}
		else
			object_get_origin(l->object, &centre);
	}
	for (k = 0; k < l->track_count; k++)
	{
		if (l->tracks[k].voice != NONE && s1.voices[l->tracks[k].voice].used)
			any = TRUE;
	}
	if (l->stopping && !any)
	{
		l->used = FALSE;
		return;
	}
	/* (a stopped loop's details stop with it: none start) */
	if (l->stopping)
		return;
	for (k = 0; k < l->detail_count; k++)
	{
		struct s1_detail *d = &l->details[k];
		struct s1_play p;
		float yaw, pitch, distance, cp;

		if ((d->next -= dt) > 0.0f || d->sound == NONE || s1_test_switch("HALO_H3_SOUND1_NO_DETAILS"))
			continue;
		d->next = s1_random_real(d->period[0], d->period[1] > d->period[0] ? d->period[1] : d->period[0] + 1.0f);
		/* (bits 0/1: only without / only with the alternate) */
		if (((d->flags & 1) && l->alternate) || ((d->flags & 2) && !l->alternate))
			continue;
		play_defaults(&p, d->sound);
		p.role = _role_detail;
		p.level_db = d->gain_db + l->gain_db;
		/* (all directions / distances when a pair of bounds is 0) */
		yaw = (d->yaw[0] == 0.0f && d->yaw[1] == 0.0f) ? s1_random_real(-3.14159f, 3.14159f) : s1_random_real(d->yaw[0], d->yaw[1]);
		pitch = (d->pitch[0] == 0.0f && d->pitch[1] == 0.0f) ? 0.0f : s1_random_real(d->pitch[0], d->pitch[1]);
		/* (the pitch kept near the horizon: a detail straight overhead or
		underfoot pans nowhere - inferred) */
		pitch *= 0.35f;
		distance = (d->distance[0] == 0.0f && d->distance[1] == 0.0f) ? s1_random_real(5.0f, 20.0f) :
			s1_random_real(d->distance[0], d->distance[1]);
		if (!l->three_d)
			centre = s1.listener;
		cp = cosf(pitch);
		p.three_d = TRUE;
		p.point.x = centre.x + distance * cp * cosf(yaw);
		p.point.y = centre.y + distance * cp * sinf(yaw);
		p.point.z = centre.z + distance * sinf(pitch);
		{
			long v = play(&p);

			/* (a detail's distance bounds are where it plays, not how far it is
			heard: the sound's own distances unless it would be out of reach) */
			if (v != NONE && s1.voices[v].distance[1] < distance + 1.0f)
				s1.voices[v].distance[1] = distance + 1.0f;
		}
	}
	(void)any;
}

/* ---------- private code: the bed (acoustics palette by cluster) */

static long acoustics_of_cluster(short cluster)
{
	long bsp = h3_level_made_bsp(), count = 0;
	unsigned long at = 0;

	if (bsp < 0 || bsp >= s1.cluster_data_count || cluster < 0)
		return NONE;
	if (!h3_cache_block(s1.cache, s1.cluster_data + 0x68 * (unsigned long)bsp + 0x10, 4, &count, &at) || cluster >= count)
		return NONE;
	return field16(at + 4 * (unsigned long)cluster);
}

/* (before the listener's cluster is known: the BSP's most used entry,
inferred) */
static long acoustics_most_used(void)
{
	long bsp = h3_level_made_bsp(), count = 0, i, best = NONE, votes[64];
	unsigned long at = 0;

	if (bsp < 0)
		bsp = 0;
	if (bsp >= s1.cluster_data_count || !h3_cache_block(s1.cache, s1.cluster_data + 0x68 * (unsigned long)bsp + 0x10, 4, &count, &at))
		return s1.acoustics_count > 0 ? 0 : NONE;
	memset(votes, 0, sizeof(votes));
	for (i = 0; i < count; i++)
	{
		short a = field16(at + 4 * (unsigned long)i);

		if (a >= 0 && a < 64)
			votes[a]++;
	}
	for (i = 0; i < 64; i++)
	{
		if (votes[i] && (best == NONE || votes[i] > votes[best]))
			best = i;
	}
	return best;
}

static void background_update(void)
{
	long entry = s1.listener_known ? acoustics_of_cluster(s1.listener_cluster) : NONE;
	long tags[2], k;

	if (entry == NONE)
		entry = s1.background_index != NONE ? s1.background_index : acoustics_most_used();
	if (entry == s1.background_index || entry == NONE || entry >= s1.acoustics_count)
		return;
	tags[0] = h3_cache_reference(s1.cache, s1.acoustics + 0x54 * (unsigned long)entry + 0x1C);
	tags[1] = h3_cache_reference(s1.cache, s1.acoustics + 0x54 * (unsigned long)entry + 0x2C);
	for (k = 0; k < 2; k++)
	{
		long playing = s1.background_loop[k] != NONE && s1.loops[s1.background_loop[k]].used ? s1.loops[s1.background_loop[k]].tag : NONE;

		if (playing == tags[k] && tags[k] != NONE)
			continue;
		if (s1.background_loop[k] != NONE)
			loop_stop(s1.background_loop[k], FALSE);
		s1.background_loop[k] = NONE;
		if (tags[k] != NONE)
		{
			s1.background_loop[k] = loop_start(tags[k], FALSE, NONE, NULL, 0.0f, 1, entry);
			/* (a change of bed fades in: 1 s, inferred) */
			if (s1.background_loop[k] != NONE && s1.background_index != NONE)
			{
				long t;

				for (t = 0; t < s1.loops[s1.background_loop[k]].track_count; t++)
				{
					long v = s1.loops[s1.background_loop[k]].tracks[t].voice;

					if (v != NONE)
						s1.voices[v].fade = 0.0f, s1.voices[v].fade_rate = 1.0f;
				}
			}
		}
	}
	if (s1_log(1))
		platform_log("h3 sound1: bed: acoustics %ld (cluster %d): %s (loop %ld), %s (loop %ld) tick %ld", entry, (int)s1.listener_cluster,
			tags[0] != NONE ? h3_cache_tag_name(s1.cache, tags[0]) : "none", s1.background_loop[0],
			tags[1] != NONE ? h3_cache_tag_name(s1.cache, tags[1]) : "none", s1.background_loop[1], s1.ticks);
	s1.background_index = entry;
}

/* ---------- private code: sound scenery */

static void scenery_read(void)
{
	long count = 0, palette_count = 0, i;
	unsigned long at = 0, palette = 0;

	if (!h3_cache_block(s1.cache, s1.scenario + SCNR_SOUND_SCENERY, 0x70, &count, &at) ||
		!h3_cache_block(s1.cache, s1.scenario + SCNR_SOUND_SCENERY_PALETTE, 0x10, &palette_count, &palette))
	{
		return;
	}
	for (i = 0; i < count && s1.scenery_count < S1_SCENERY; i++)
	{
		unsigned long o = at + 0x70 * (unsigned long)i;
		short type = field16(o);
		long ssce, k, attachments = 0;
		unsigned long attached = 0;
		struct h3_cache_tag t;
		struct s1_scenery *sc;

		if (type < 0 || type >= palette_count || (ssce = h3_cache_reference(s1.cache, palette + 0x10 * (unsigned long)type)) == NONE ||
			!h3_cache_tag_get(s1.cache, ssce, &t) || !t.address)
		{
			continue;
		}
		sc = &s1.scenery[s1.scenery_count];
		memset(sc, 0, sizeof(*sc));
		sc->loop_tag = sc->sound_tag = NONE;
		sc->loop = NONE;
		sc->point.x = fieldf(o + 8);
		sc->point.y = fieldf(o + 0xC);
		sc->point.z = fieldf(o + 0x10);
		/* (its distances: the placement's override, else the ssce's, else the looping sound's) */
		sc->distance[0] = fieldf(o + 0x5C);
		sc->distance[1] = fieldf(o + 0x60);
		if (!(sc->distance[1] > 0.0f))
		{
			sc->distance[0] = fieldf(t.address + 0xF8);
			sc->distance[1] = fieldf(t.address + 0xFC);
		}
		/* (its object's attachments: the looping sound) */
		if (h3_cache_block(s1.cache, t.address + 0xBC, 0x20, &attachments, &attached))
		{
			for (k = 0; k < attachments; k++)
			{
				long a = h3_cache_reference(s1.cache, attached + 0x20 * (unsigned long)k);
				struct h3_cache_tag at2;

				if (a != NONE && h3_cache_tag_get(s1.cache, a, &at2) && at2.group_tag == 'lsnd')
				{
					sc->loop_tag = a;
					break;
				}
			}
		}
		if (sc->loop_tag == NONE)
			continue;
		if (!(sc->distance[1] > 0.0f))
		{
			struct h3_cache_tag lt;

			if (h3_cache_tag_get(s1.cache, sc->loop_tag, &lt) && lt.address)
			{
				sc->distance[0] = fieldf(lt.address + 0xC);
				sc->distance[1] = fieldf(lt.address + 0x10);
			}
		}
		if (!(sc->distance[1] > 0.0f))
			sc->distance[1] = 20.0f;
		s1.scenery_count++;
	}
	platform_log("h3 sound1: %ld sound scenery placements of %ld with a looping sound", s1.scenery_count, count);
}

static void scenery_update(void)
{
	long i;

	for (i = 0; i < s1.scenery_count; i++)
	{
		struct s1_scenery *sc = &s1.scenery[i];
		float d = distance_to_listener(&sc->point);
		boolean playing = sc->loop != NONE && s1.loops[sc->loop].used && s1.loops[sc->loop].owner == 2 &&
			s1.loops[sc->loop].owner_index == i && !s1.loops[sc->loop].stopping;

		/* (started within reach, stopped a little past it) */
		if (!playing && d < sc->distance[1])
		{
			sc->loop = loop_start(sc->loop_tag, TRUE, NONE, &sc->point, 0.0f, 2, i);
			if (sc->loop != NONE)
			{
				s1.loops[sc->loop].distance[0] = sc->distance[0];
				s1.loops[sc->loop].distance[1] = sc->distance[1];
			}
		}
		else if (playing && d > sc->distance[1] + 5.0f)
		{
			loop_stop(sc->loop, FALSE);
			sc->loop = NONE;
		}
	}
}

/* ---------- private code: weapons */

/* (weapon_read: the barrel whose effects are being read, NONE outside them) */
static short s1_reading_barrel = NONE;

static void weapon_sound_add(struct s1_weapon *w, long tag, short source)
{
	struct h3_cache_tag t;
	long k;

	if (tag == NONE || w->count >= S1_WEAPON_SOUNDS || !h3_cache_tag_get(s1.cache, tag, &t) || !t.address)
		return;
	for (k = 0; k < w->count; k++)
	{
		if (w->sounds[k].tag == tag)
			return;
	}
	if (t.group_tag == 'snd!')
	{
		long s = sound_get(tag);

		if (s == NONE)
			return;
		w->sounds[w->count].sound_class = s1.sounds[s].sound_class;
		w->sounds[w->count].looping = FALSE;
	}
	else if (t.group_tag == 'lsnd')
	{
		w->sounds[w->count].sound_class = (unsigned char)field16(t.address + 0x24);
		w->sounds[w->count].looping = TRUE;
	}
	else
		return;
	w->sounds[w->count].tag = tag;
	w->sounds[w->count].source = source;
	w->sounds[w->count].barrel = s1_reading_barrel;
	w->count++;
}

/* an effect's sound parts (effe: events 0x2C (0x44), parts 0x20 (0x60): group 0xC, tag 0x10) */
static void weapon_effect_sounds(struct s1_weapon *w, long effect, short source)
{
	struct h3_cache_tag t;
	long events = 0, e;
	unsigned long event_at = 0;

	if (effect == NONE || !h3_cache_tag_get(s1.cache, effect, &t) || t.group_tag != 'effe' || !t.address)
		return;
	/* (its looping sound, 0x38) */
	weapon_sound_add(w, h3_cache_reference(s1.cache, t.address + 0x38), source);
	if (!h3_cache_block(s1.cache, t.address + 0x2C, 0x44, &events, &event_at))
		return;
	for (e = 0; e < events; e++)
	{
		long parts = 0, k;
		unsigned long part_at = 0;

		if (!h3_cache_block(s1.cache, event_at + 0x44 * (unsigned long)e + 0x20, 0x60, &parts, &part_at))
			continue;
		for (k = 0; k < parts; k++)
			weapon_sound_add(w, h3_cache_reference(s1.cache, part_at + 0x60 * (unsigned long)k + 0x10), source);
	}
}

/* a Halo 3 weapon's sounds read: a made weapon's (its definition here), or
a vehicle's gun's (the vehicle's definition) */
static struct s1_weapon *weapon_read(long ce_definition, long vehicle_definition, long tag, char const *h3_short)
{
	struct s1_weapon *w;
	long i, count = 0, k;
	unsigned long at = 0;
	struct h3_cache_tag t;

	if (s1.weapon_count >= S1_WEAPONS || tag == NONE || !h3_cache_tag_get(s1.cache, tag, &t) || t.group_tag != 'weap' || !t.address)
		return NULL;
	w = &s1.weapons[s1.weapon_count];
	memset(w, 0, sizeof(*w));
	w->ce_definition = ce_definition;
	w->vehicle_definition = vehicle_definition;
	w->charge_loop = NONE;
	w->fire_loop = NONE;
	w->shots_per_effect = 1;
	snprintf(w->name, sizeof(w->name), "%s", h3_short);
	/* (its material effects, the object's 0x80, and its sweetener size, 0x1A; its first two barrels'
	projectiles' (the barrel's 0x98) - what its drops and its rounds' hits play) */
	w->foot = h3_cache_reference(s1.cache, t.address + 0x80);
	w->size = field8(t.address + 0x1A);
	w->projectile_foot[0] = w->projectile_foot[1] = NONE;
	if (h3_cache_block(s1.cache, t.address + 0x43C, 0x134, &count, &at))
	{
		for (i = 0; i < count && i < 2; i++)
		{
			long projectile = h3_cache_reference(s1.cache, at + 0x134 * (unsigned long)i + 0x98);
			struct h3_cache_tag pt;

			if (projectile != NONE && h3_cache_tag_get(s1.cache, projectile, &pt) && pt.group_tag == 'proj' && pt.address)
				w->projectile_foot[i] = h3_cache_reference(s1.cache, pt.address + 0x80);
		}
	}
	if (s1_log(1))
		platform_log("h3 sound1: weapon %s: material effects %s, size %d; its rounds' %s, %s", w->name,
			w->foot != NONE ? h3_cache_tag_name(s1.cache, w->foot) : "none", (int)w->size,
			w->projectile_foot[0] != NONE ? h3_cache_tag_name(s1.cache, w->projectile_foot[0]) : "none",
			w->projectile_foot[1] != NONE ? h3_cache_tag_name(s1.cache, w->projectile_foot[1]) : "none");
	/* barrels 0x43C (0x134): firing effects 0x128 (0xC4: firing 4, misfire 0x14, empty 0x24, secondary 0x34) */
	if (h3_cache_block(s1.cache, t.address + 0x43C, 0x134, &count, &at))
	{
		for (i = 0; i < count; i++)
		{
			long effects = 0;
			unsigned long effect_at = 0;

			if (!h3_cache_block(s1.cache, at + 0x134 * (unsigned long)i + 0x128, 0xC4, &effects, &effect_at))
				continue;
			for (k = 0; k < effects; k++)
			{
				unsigned long o = effect_at + 0xC4 * (unsigned long)k;

				/* (its shot count: the effect plays once in that many rounds) */
				if (i == 0 && k == 0)
					w->shots_per_effect = field16(o + 2) > 0 ? field16(o + 2) : 1;

				s1_reading_barrel = (short)i;
				weapon_effect_sounds(w, h3_cache_reference(s1.cache, o + 0x4), 0);
				weapon_effect_sounds(w, h3_cache_reference(s1.cache, o + 0x24), 1);
				s1_reading_barrel = NONE;
				weapon_effect_sounds(w, h3_cache_reference(s1.cache, o + 0x14), 2);
			}
		}
	}
	/* triggers 0x430 (0x90): charging effect 0x30, discharge 0x64 */
	if (h3_cache_block(s1.cache, t.address + 0x430, 0x90, &count, &at))
	{
		for (i = 0; i < count; i++)
		{
			weapon_effect_sounds(w, h3_cache_reference(s1.cache, at + 0x90 * (unsigned long)i + 0x30), 2);
			weapon_effect_sounds(w, h3_cache_reference(s1.cache, at + 0x90 * (unsigned long)i + 0x64), 2);
		}
	}
	/* magazines 0x424 (0x80): reloading 0x34, chambering 0x54 */
	if (h3_cache_block(s1.cache, t.address + 0x424, 0x80, &count, &at))
	{
		for (i = 0; i < count; i++)
		{
			weapon_effect_sounds(w, h3_cache_reference(s1.cache, at + 0x80 * (unsigned long)i + 0x34), 2);
			weapon_effect_sounds(w, h3_cache_reference(s1.cache, at + 0x80 * (unsigned long)i + 0x54), 2);
		}
	}
	/* the object's attachments (0xBC, 0x20: type 0): its looping sounds - the laser's charge */
	if (h3_cache_block(s1.cache, t.address + 0xBC, 0x20, &count, &at))
	{
		for (i = 0; i < count; i++)
		{
			long a = h3_cache_reference(s1.cache, at + 0x20 * (unsigned long)i);
			struct h3_cache_tag at2;

			if (a == NONE || !h3_cache_tag_get(s1.cache, a, &at2))
				continue;
			if (at2.group_tag == 'lsnd')
				weapon_sound_add(w, a, 2);
			else if (at2.group_tag == 'effe')
				weapon_effect_sounds(w, a, 2);
		}
	}
	/* ready 0x1A4, overheated 0x1E0, detonation 0x200; pickup/zoom sounds 0x3A0.. */
	weapon_effect_sounds(w, h3_cache_reference(s1.cache, t.address + 0x1A4), 2);
	weapon_effect_sounds(w, h3_cache_reference(s1.cache, t.address + 0x1E0), 2);
	/* the first-person animations' sounds (first person 0x3FC: jmad at 0x10; its sound references 0x20, 0x14 each) */
	if (h3_cache_block(s1.cache, t.address + 0x3FC, 0x20, &count, &at) && count > 0)
	{
		long jmad = h3_cache_reference(s1.cache, at + 0x10), refs = 0;
		struct h3_cache_tag jt;
		unsigned long ref_at = 0;

		if (jmad != NONE && h3_cache_tag_get(s1.cache, jmad, &jt) && jt.address &&
			h3_cache_block(s1.cache, jt.address + 0x20, 0x14, &refs, &ref_at))
		{
			for (k = 0; k < refs; k++)
				weapon_sound_add(w, h3_cache_reference(s1.cache, ref_at + 0x14 * (unsigned long)k), 3);
		}
	}
	/* (its sounds are not asked for here: weapons_preload_update asks for a
	weapon's when one is first near the listener or in a hand;
	decoding every weapon's at the level's load used too much) */
	if (s1_log(1))
	{
		for (k = 0; k < w->count; k++)
			platform_log("h3 sound1: weapon %s: %s (%s, from %d)", w->name, h3_cache_tag_name(s1.cache, w->sounds[k].tag),
				s1_class_names[w->sounds[k].sound_class], (int)w->sounds[k].source);
	}
	s1.weapon_count++;
	return w;
}

static void weapons_read(void)
{
	long i;

	/* (this level's made weapons: h2\weapons\h3_<name> - h3_weapons.c -,
	each the Halo 3 weapon of that short name) */
	for (i = 0; i < s1.tag_count; i++)
	{
		struct h3_cache_tag t;
		char const *name, *slash;
		char ce[160];
		long definition;

		if (!h3_cache_tag_get(s1.cache, i, &t) || t.group_tag != 'weap' || !t.address)
			continue;
		name = h3_cache_tag_name(s1.cache, i);
		slash = strrchr(name, '\\');
		snprintf(ce, sizeof(ce), "h2\\weapons\\h3_%s", slash ? slash + 1 : name);
		if ((definition = tag_loaded(WEAPON_DEFINITION_TAG, ce)) != NONE)
			weapon_read(definition, NONE, i, slash ? slash + 1 : name);
	}
	platform_log("h3 sound1: %ld weapons given their own sounds", s1.weapon_count);
}

/* a weapon's sounds asked for ahead of their first play (its looping
sounds' parts when the loop starts) */
static void weapon_preload(struct s1_weapon *w, char const *why)
{
	long k;
	unsigned long before = s1.decoded_bytes;

	if (w->preloaded)
		return;
	w->preloaded = TRUE;
	for (k = 0; k < w->count; k++)
	{
		if (!w->sounds[k].looping)
			sound_preload(sound_get(w->sounds[k].tag));
	}
	s1.weapons_preloaded++;
	if (s1_log(1))
		platform_log("h3 sound1: weapon %s's sounds asked for (%s; %lu KB held) tick %ld", w->name, why, before / 1024, s1.ticks);
}

/* (every 0.5 s) the weapons in play: one in a unit's hand or within 30
units of the listener has its sounds asked for, two weapons a scan at most
(bounded, the decoding spread over the level's first seconds); none past
three quarters of the decoded budget - the first use asks then */
static void weapons_preload_update(void)
{
	struct object_iterator iterator;
	struct object_datum *o;
	long asked = 0;

	if (s1.weapons_preloaded >= s1.weapon_count || s1.decoded_bytes > s1.decoded_limit / 4 * 3)
		return;
	object_iterator_new(&iterator, _object_mask_weapon, 0);
	while ((o = object_iterator_next(&iterator)) != NULL && asked < 2)
	{
		long k;

		for (k = 0; k < s1.weapon_count; k++)
		{
			struct s1_weapon *w = &s1.weapons[k];
			real_point3d centre;

			if (w->preloaded || w->ce_definition != o->definition_index)
				continue;
			centre = o->object.bounding_sphere_center;
			if (o->object.parent_object_index != NONE || (s1.listener_known && distance_to_listener(&centre) < 30.0f))
			{
				weapon_preload(w, o->object.parent_object_index != NONE ? "in a hand" : "near the listener");
				asked++;
			}
			break;
		}
	}
}

/* a Halo 3 vehicle's gun: its first child object's unit weapon (the default
variant's objects - the Warthog's turret's -, hlmt 0x64: 0x30 each, objects
0x20: 0x1C each, the object 0xC), else its own (the unit's weapons 0x24C, 16
each; not a horn), as h3_vehicles.c picks the gun it gives the vehicle */
static long vehicle_gun_tag(long vehicle_tag)
{
	struct h3_cache_tag t, ht, ct;
	long model, count = 0, i;
	unsigned long at = 0;

	if (vehicle_tag == NONE || !h3_cache_tag_get(s1.cache, vehicle_tag, &t) || !t.address)
		return NONE;
	model = h3_cache_reference(s1.cache, t.address + 0x34);
	if (model != NONE && h3_cache_tag_get(s1.cache, model, &ht) && ht.address &&
		h3_cache_block(s1.cache, ht.address + 0x64, 0x30, &count, &at) && count > 0)
	{
		unsigned long wanted = field32(t.address + 0x30), variant = at;
		long objects = 0;
		unsigned long object_at = 0;

		for (i = 0; i < count; i++)
		{
			if (wanted && field32(at + 0x30 * (unsigned long)i) == wanted)
				variant = at + 0x30 * (unsigned long)i;
		}
		if (h3_cache_block(s1.cache, variant + 0x20, 0x1C, &objects, &object_at))
		{
			for (i = 0; i < objects; i++)
			{
				long child = h3_cache_reference(s1.cache, object_at + 0x1C * (unsigned long)i + 0xC), weapons = 0;
				unsigned long weapon_at = 0;

				if (child != NONE && h3_cache_tag_get(s1.cache, child, &ct) && ct.group_tag == 'vehi' && ct.address &&
					h3_cache_block(s1.cache, ct.address + 0x24C, 16, &weapons, &weapon_at) && weapons > 0 &&
					h3_cache_reference(s1.cache, weapon_at) != NONE)
				{
					return h3_cache_reference(s1.cache, weapon_at);
				}
			}
		}
	}
	if (h3_cache_block(s1.cache, t.address + 0x24C, 16, &count, &at) && count > 0)
	{
		long weapon = h3_cache_reference(s1.cache, at);

		if (weapon != NONE && !strstr(h3_cache_tag_name(s1.cache, weapon), "_horn"))
			return weapon;
	}
	return NONE;
}

/* a vehicle's gun's sounds (read the first time it is asked for), NULL when
this level's files have no such vehicle or it has no gun */
static struct s1_weapon *weapon_of_vehicle(long definition_index)
{
	long k, vehicle_tag, tag;
	char const *name, *slash;

	for (k = 0; k < s1.weapon_count; k++)
	{
		if (s1.weapons[k].vehicle_definition == definition_index)
			return &s1.weapons[k];
	}
	for (k = 0; k < s1.gunless_count; k++)
	{
		if (s1.gunless[k] == definition_index)
			return NULL;
	}
	vehicle_tag = h3_level_object_h3_tag(definition_index);
	if (vehicle_tag == NONE)
		vehicle_tag = s1m_vehicle_tag(definition_index);
	tag = vehicle_gun_tag(vehicle_tag);
	name = tag != NONE ? h3_cache_tag_name(s1.cache, tag) : NULL;
	slash = name ? strrchr(name, '\\') : NULL;
	platform_log("h3 sound1: vehicle %s: its gun %s", tag_get_name(definition_index), name ? name : "none in this level's files");
	if (name)
	{
		struct s1_weapon *w = weapon_read(NONE, definition_index, tag, slash ? slash + 1 : name);

		if (w)
			return w;
	}
	if (s1.gunless_count < S1_GUNLESS)
		s1.gunless[s1.gunless_count++] = definition_index;
	return NULL;
}

static struct s1_weapon *weapon_of_object(long object, long *weapon_object)
{
	struct object_datum *o = object_try_and_get(object), *vehicle = NULL;
	long k;

	if (!o)
		return NULL;
	if (o->object.type != _object_type_weapon)
	{
		/* (a unit: its weapon in hand) */
		long w = NONE;

		if (o->object.type == _object_type_biped || o->object.type == _object_type_vehicle)
		{
			struct unit_datum *u = (struct unit_datum *)o;

			if (u->unit.current_weapon_index >= 0 && u->unit.current_weapon_index < MAXIMUM_WEAPONS_PER_UNIT)
				w = u->unit.weapon_object_indices[u->unit.current_weapon_index];
		}
		if (o->object.type == _object_type_vehicle)
			vehicle = o;
		if (w == NONE || !(o = object_try_and_get(w)) || o->object.type != _object_type_weapon)
			return NULL;
		object = w;
	}
	*weapon_object = object;
	for (k = 0; k < s1.weapon_count; k++)
	{
		if (s1.weapons[k].ce_definition == o->definition_index)
		{
			weapon_preload(&s1.weapons[k], "first used");
			return &s1.weapons[k];
		}
	}
	/* (a vehicle's gun - this engine's is a stand-in's, which several
	vehicles may share -: the Halo 3 vehicle's own gun's sounds) */
	if (!vehicle && o->object.parent_object_index != NONE)
		vehicle = object_try_and_get(o->object.parent_object_index);
	if (vehicle && vehicle->object.type == _object_type_vehicle)
	{
		struct s1_weapon *w = weapon_of_vehicle(vehicle->definition_index);

		if (w)
			weapon_preload(w, "first used");
		return w;
	}
	return NULL;
}

/* a weapon's sound of a class (fire: from its firing effect first; empty: its empty effect's) */
static struct s1_weapon_sound const *weapon_sound_of_class(struct s1_weapon const *w, unsigned char sound_class)
{
	long k, best = NONE;

	for (k = 0; k < w->count; k++)
	{
		struct s1_weapon_sound const *s = &w->sounds[k];

		if (s->sound_class != sound_class)
			continue;
		if (best == NONE || (sound_class == 4 && s->source == 0 && w->sounds[best].source != 0) ||
			(sound_class == 7 && s->source == 1 && w->sounds[best].source != 1))
		{
			best = k;
		}
	}
	return best == NONE ? NULL : &w->sounds[best];
}

/* a weapon's looping sound of its attachments that its fire or charge
plays: the charge's (a weapon with a fire sound of its own: the laser's
"charging"), or the fire's (one with none: the SMG's loop - its first, not a
dual wielder's left/right; inferred) */
static struct s1_weapon_sound const *weapon_loop_sound(struct s1_weapon const *w, boolean charge)
{
	long k;
	boolean own_fire = FALSE;

	for (k = 0; k < w->count; k++)
	{
		if (!w->sounds[k].looping && w->sounds[k].source == 0 && w->sounds[k].sound_class == 4)
			own_fire = TRUE;
	}
	if (charge != own_fire)
		return NULL;
	for (k = 0; k < w->count; k++)
	{
		if (w->sounds[k].looping && (w->sounds[k].sound_class == 4 || w->sounds[k].sound_class == 8))
			return &w->sounds[k];
	}
	return NULL;
}

/* whether a weapon's own sound plays for the engine's sound of a class:
the fire (4) by h3_sound1_weapon_round - its firing effect's sounds or its
looping fire -, the empty click (7) by its empty effect's, the reload (6) by
h3_sound1_unit_event, others by the class's sound itself (ws) - each only
when it decodes (a build or a map whose samples fail: the engine's sound) */
static boolean weapon_plays_class(struct s1_weapon const *w, unsigned char sound_class, struct s1_weapon_sound const *ws)
{
	long k;

	if (sound_class == 4 || sound_class == 7)
	{
		for (k = 0; k < w->count; k++)
		{
			struct s1_weapon_sound const *x = &w->sounds[k];

			if (sound_class == 4 && x->looping && (x->sound_class == 4 || x->sound_class == 8) && weapon_loop_sound(w, FALSE) == x)
				return TRUE;
			if (x->looping || (sound_class == 4 ? !(x->source == 0 && (x->sound_class == 4 || x->sound_class == 9 || x->sound_class == 15)) :
					x->source != 1))
			{
				continue;
			}
			if (sound_decodable(sound_get(x->tag)))
				return TRUE;
		}
		return FALSE;
	}
	if (!ws)
		return FALSE;
	if (sound_class == 6)
	{
		for (k = 0; k < w->count; k++)
		{
			if (w->sounds[k].sound_class == 6 && !w->sounds[k].looping && sound_decodable(sound_get(w->sounds[k].tag)))
				return TRUE;
		}
		return FALSE;
	}
	if (ws->looping)
		return TRUE;
	return sound_decodable(sound_get(ws->tag));
}

static void weapon_charge_stop(struct s1_weapon *w)
{
	if (w->charge_loop != NONE)
		loop_stop(w->charge_loop, FALSE);
	w->charge_loop = NONE;
}

/* ---------- private code: mission dialogue */

static long line_sound(char const *line, long object)
{
	long count = 0, i;
	unsigned long at = 0;
	struct h3_cache_tag t;

	(void)object;
	if (s1.dialogue_tag == NONE || !h3_cache_tag_get(s1.cache, s1.dialogue_tag, &t) || !t.address ||
		!h3_cache_block(s1.cache, t.address, 0x14, &count, &at))
	{
		return NONE;
	}
	for (i = 0; i < count; i++)
	{
		unsigned long o = at + 0x14 * (unsigned long)i;
		long variants = 0;
		unsigned long variant_at = 0;

		if (strcmp(h3_cache_string(s1.cache, field32(o)), line))
			continue;
		/* (its first variant: inferred - the speaker's designation not matched) */
		if (h3_cache_block(s1.cache, o + 4, 0x18, &variants, &variant_at) && variants > 0)
			return sound_get(h3_cache_reference(s1.cache, variant_at + 4));
		return NONE;
	}
	return NONE;
}

static void line_begin(struct s1_line const *line)
{
	struct s1_play p;
	long s = sound_get(line->tag);

	if (s == NONE)
		return;
	play_defaults(&p, s);
	p.role = _role_line;
	if (line->radio)
	{
		p.three_d = FALSE;
		if (s1.radio_static_tag != NONE)
		{
			if (s1.radio_loop != NONE)
				loop_stop(s1.radio_loop, TRUE);
			/* (the radio static at -10 dB: its in with the line) */
			s1.radio_loop = loop_start(s1.radio_static_tag, FALSE, NONE, NULL, 0.0f, 4, 0);
		}
	}
	else
	{
		p.three_d = line->has_point || line->object != NONE;
		p.object = line->object;
		p.point = line->point;
		/* (at the speaker's head: 0.6 units over his origin, inferred) */
		if (line->object == NONE)
			p.point.z += 0.0f;
	}
	s1.line_voice = play(&p);
	s1.line_playing = *line;
	if (s1.line_voice != NONE)
	{
		/* (a line's voice keeps its speaker's head: its origin raised) */
		s1.voices[s1.line_voice].distance[1] = s1.voices[s1.line_voice].distance[1] > 0.0f ? s1.voices[s1.line_voice].distance[1] : 45.0f;
	}
	if (s1_log(1))
		platform_log("h3 sound1: line %s (%s) %s tick %ld", line->name, h3_cache_tag_name(s1.cache, line->tag),
			line->radio ? "radio" : line->object != NONE ? "at its speaker" : line->has_point ? "at a point" : "2D", s1.ticks);
}

static void lines_update(void)
{
	/* (the line ended: the radio's out, the next line - 10 updates on, as the
	missions' scripts sleep between their lines; inferred: the
	walker here does not wait on a line, so its sleeps are already spent) */
	if (s1.line_voice != NONE && s1.voices[s1.line_voice].used)
		return;
	if (s1.line_voice != NONE)
		s1.line_ended = s1.ticks;
	s1.line_voice = NONE;
	if (s1.radio_loop != NONE)
	{
		loop_stop(s1.radio_loop, FALSE);
		s1.radio_loop = NONE;
	}
	if (s1.line_count > 0 && s1.ticks - s1.line_ended >= 10)
	{
		struct s1_line line = s1.line_queue[0];

		memmove(s1.line_queue, s1.line_queue + 1, (size_t)(s1.line_count - 1) * sizeof(s1.line_queue[0]));
		s1.line_count--;
		line_begin(&line);
	}
}

/* ---------- private code: the listener */

static void listener_update(void)
{
	struct observer_result const *camera = observer_get_camera(0);

	s1.listener_known = FALSE;
	if (!camera)
		return;
	s1.listener = camera->position;
	s1.listener_forward = camera->forward;
	s1.listener_up = camera->up;
	s1.listener_cluster = camera->location.cluster_index;
	s1.listener_known = camera->location.cluster_index != NONE;
}

/* ---------- private code: tests (HALO_H3_SOUND1_TEST="tick:what=name;...": impulse=<snd>, loop=<lsnd>, stop=<lsnd>, line=<line>, radio=<line>) */

static void test_update(void)
{
	while (s1.test && s1.test_next >= 0)
	{
		char const *cue = s1.test;
		long k, tick;
		char what[16], name[200];

		for (k = 0; k < s1.test_next && cue; k++)
		{
			cue = strchr(cue, ';');
			if (cue)
				cue++;
		}
		if (!cue || !*cue || sscanf(cue, "%ld:%15[^=]=%199[^;]", &tick, what, name) != 3)
		{
			s1.test_next = -1;
			return;
		}
		if (s1.ticks < tick)
			return;
		s1.test_next++;
		{
			struct h3_sound1_argument a[3];

			memset(a, 0, sizeof(a));
			if (!strcmp(what, "impulse"))
			{
				struct s1_play p;
				long s = sound_named(name);

				if (s != NONE)
				{
					play_defaults(&p, s);
					play(&p);
				}
			}
			else if (!strcmp(what, "loop") || !strcmp(what, "stop") || !strcmp(what, "alt"))
			{
				char path[256];
				long tag;

				snprintf(path, sizeof(path), "%s", name);
				tag = tag_index_of('lsnd', path);
				a[0].kind = H3_SOUND1_ARGUMENT_TAG;
				a[0].datum = (unsigned long)tag;
				a[1].kind = H3_SOUND1_ARGUMENT_NONE;
				a[2].kind = H3_SOUND1_ARGUMENT_NUMBER;
				a[2].number = 1.0f;
				if (tag != NONE)
					h3_sound1_script_call(!strcmp(what, "loop") ? "sound_looping_start" : !strcmp(what, "stop") ? "sound_looping_stop" :
						"sound_looping_set_alternate", a, 3);
			}
			else if (!strcmp(what, "line") || !strcmp(what, "radio"))
			{
				a[0].kind = H3_SOUND1_ARGUMENT_NONE;
				a[1].kind = H3_SOUND1_ARGUMENT_TEXT;
				snprintf(a[1].text, sizeof(a[1].text), "%s", name);
				if (!strcmp(what, "line"))
				{
					long player = local_player_get_player_index(0);

					a[0].kind = H3_SOUND1_ARGUMENT_POINT;
					if (player != NONE && player_get(player)->unit_index != NONE)
					{
						real_point3d p;

						object_get_origin(player_get(player)->unit_index, &p);
						a[0].point[0] = p.x + 1.0f;
						a[0].point[1] = p.y;
						a[0].point[2] = p.z + 0.6f;
					}
				}
				h3_sound1_script_call(!strcmp(what, "line") ? "ai_play_line" : "ai_play_line_on_object", a, 2);
			}
			platform_log("h3 sound1: test %s %s tick %ld", what, name, s1.ticks);
		}
	}
}

/* ---------- private code: the clock going back, the checkpoint */

/* the sound clock's stamps moved by delta ticks (the game's clock went back:
a revert), so each "ticks since" stays what it was */
static void clock_moved(long delta)
{
	long i;

	for (i = 0; i < S1_VOICES; i++)
	{
		if (s1.voices[i].used)
			s1.voices[i].started_tick += delta;
	}
	for (i = 0; i < s1.weapon_count; i++)
		s1.weapons[i].last_round_tick += delta;
	s1.line_ended += delta;
}

/* the mission lines dropped - queued or playing, with the radio's static:
the scripts that asked for them went back - and the next one free to start */
static void lines_drop(void)
{
	long dropped = s1.line_count + (s1.line_voice != NONE);

	s1.line_count = 0;
	if (s1.line_voice != NONE)
	{
		long v = s1.line_voice;

		s1.line_voice = NONE;
		voice_stop(v, 0.1f);
	}
	if (s1.radio_loop != NONE)
	{
		loop_stop(s1.radio_loop, FALSE);
		s1.radio_loop = NONE;
	}
	s1.line_ended = s1.ticks - 10;
	if (dropped && s1_log(1))
		platform_log("h3 sound1: %ld mission lines dropped (the scripts went back) tick %ld", dropped, s1.ticks);
}

static void checkpoint_locked(int what)
{
	long now = (long)game_time_get(), i, k;
	boolean matched[S1_SAVED_LOOPS];

	if (!s1.active)
		return;
	if (what == H3_SOUND1_CHECKPOINT_TAKE)
	{
		s1_checkpoint.taken = TRUE;
		s1_checkpoint.tick = now;
		s1_checkpoint.loop_count = 0;
		for (i = 0; i < S1_LOOPS && s1_checkpoint.loop_count < S1_SAVED_LOOPS; i++)
		{
			struct s1_loop const *l = &s1.loops[i];

			if (!l->used || l->owner != 0 || l->stopping)
				continue;
			k = s1_checkpoint.loop_count++;
			s1_checkpoint.loops[k].tag = l->tag;
			s1_checkpoint.loops[k].three_d = l->three_d;
			s1_checkpoint.loops[k].object = l->object;
			s1_checkpoint.loops[k].point = l->point;
			s1_checkpoint.loops[k].gain_db = l->gain_db;
			s1_checkpoint.loops[k].alternate = l->alternate;
		}
		for (i = 0; i < S1_CLASSES; i++)
		{
			s1_checkpoint.gain[i] = s1.classes[i].script_gain;
			s1_checkpoint.target[i] = s1.classes[i].script_target;
			s1_checkpoint.step[i] = s1.classes[i].script_step;
		}
		/* (the lines: the playing one from its start, then the queue) */
		s1_checkpoint.line_count = 0;
		if (s1.line_voice != NONE && s1.voices[s1.line_voice].used)
			s1_checkpoint.lines[s1_checkpoint.line_count++] = s1.line_playing;
		for (i = 0; i < s1.line_count && s1_checkpoint.line_count < S1_LINES; i++)
			s1_checkpoint.lines[s1_checkpoint.line_count++] = s1.line_queue[i];
		s1_checkpoint.taken_count++;
		if (s1_log(1))
			platform_log("h3 sound1: checkpoint kept at tick %ld: %ld script loops, the classes' script gains, %ld mission lines",
				now, s1_checkpoint.loop_count, s1_checkpoint.line_count);
		return;
	}
	/* (the clock back to the checkpoint's: the stamps with it, the lines dropped) */
	if (now < s1.ticks)
		clock_moved(now - s1.ticks);
	s1.ticks = now;
	lines_drop();
	for (i = 0; i < s1.weapon_count; i++)
	{
		struct s1_weapon *w = &s1.weapons[i];

		weapon_charge_stop(w);
		if (w->fire_loop != NONE)
			loop_stop(w->fire_loop, FALSE);
		w->fire_loop = NONE;
	}
	memset(matched, 0, sizeof(matched));
	if (what == H3_SOUND1_CHECKPOINT_BEGIN || !s1_checkpoint.taken)
	{
		/* (the scripts from their start: none of their loops, the classes whole) */
		for (i = 0; i < S1_LOOPS; i++)
		{
			if (s1.loops[i].used && s1.loops[i].owner == 0 && !s1.loops[i].stopping)
				loop_stop(i, FALSE);
		}
		for (i = 0; i < S1_CLASSES; i++)
		{
			s1.classes[i].script_gain = s1.classes[i].script_target = 1.0f;
			s1.classes[i].script_step = 0.0f;
		}
		if (s1_log(1))
			platform_log("h3 sound1: the scripts begin again: their loops stopped, the classes' gains whole tick %ld", now);
		return;
	}
	/* (each script loop playing: kept if the checkpoint had it, else stopped) */
	for (i = 0; i < S1_LOOPS; i++)
	{
		struct s1_loop *l = &s1.loops[i];

		if (!l->used || l->owner != 0 || l->stopping)
			continue;
		for (k = 0; k < s1_checkpoint.loop_count; k++)
		{
			if (!matched[k] && s1_checkpoint.loops[k].tag == l->tag)
				break;
		}
		if (k < s1_checkpoint.loop_count)
		{
			matched[k] = TRUE;
			l->alternate = s1_checkpoint.loops[k].alternate;
		}
		else
			loop_stop(i, FALSE);
	}
	/* (one the checkpoint had and stopped since: started again) */
	for (k = 0; k < s1_checkpoint.loop_count; k++)
	{
		long object = s1_checkpoint.loops[k].object, loop;

		if (matched[k])
			continue;
		loop = loop_start(s1_checkpoint.loops[k].tag, s1_checkpoint.loops[k].three_d, object_alive(object) ? object : NONE,
			&s1_checkpoint.loops[k].point, s1_checkpoint.loops[k].gain_db, 0, 0);
		if (loop != NONE)
			s1.loops[loop].alternate = s1_checkpoint.loops[k].alternate;
	}
	for (i = 0; i < S1_CLASSES; i++)
	{
		s1.classes[i].script_gain = s1_checkpoint.gain[i];
		s1.classes[i].script_target = s1_checkpoint.target[i];
		s1.classes[i].script_step = s1_checkpoint.step[i];
	}
	/* (the lines the checkpoint had, queued again - the playing one first,
	from its start - the next free to start now; a speaker gone since: the
	line at the point it had) */
	s1.line_count = 0;
	for (k = 0; k < s1_checkpoint.line_count && s1.line_count < S1_LINES; k++)
	{
		struct s1_line line = s1_checkpoint.lines[k];

		if (line.object != NONE && !object_alive(line.object))
		{
			line.object = NONE;
			line.has_point = !line.radio;
		}
		s1.line_queue[s1.line_count++] = line;
	}
	s1_checkpoint.restored_count++;
	if (s1_log(1))
		platform_log("h3 sound1: back to the checkpoint of tick %ld: %ld script loops as they were, the classes' script gains, %ld mission "
			"lines queued again, the line clock (tick %ld)", s1_checkpoint.tick, s1_checkpoint.loop_count, s1.line_count, now);
}

/* ---------- public code */

boolean h3_sound1_wanted(void)
{
	if (!s1.wanted_read)
	{
		char const *setting = getenv("HALO_H3_SOUND1");

		s1.wanted_read = TRUE;
		s1.wanted = !(setting && !atoi(setting));
#if !defined(HALO_BINK_FFMPEG)
		/* (a build without FFmpeg decodes no Halo 3 sample: it plays a level's
		sound pack, h3_sound.c opens it - without one the engine's own sound is kept) */
		if (s1.wanted)
			platform_log("h3 sound1: this build has no FFmpeg (no XMA2 decoder): Halo 3 levels play their sound packs");
#endif
	}
	return s1.wanted;
}

void h3_sound1_cache_lock(boolean take)
{
	if (!s1.locks_made)
		return;
	if (take)
		pthread_mutex_lock(&s1.cache_lock);
	else
		pthread_mutex_unlock(&s1.cache_lock);
}

boolean h3_sound1_active(void)
{
	return s1.active;
}

/* (h3_sound.c, the sound's lock held, before its mirror is made) what the
sound may read of the level's map later read now, so the mirror holds it:
every sound tag's definition (while the sounds' table has room for them all
and the sounds still to come), the acoustics of every cluster */
/* (h3_sound.c, its cache closed) the cache the sound's reads name: the mirror's
token for it, never dereferenced (every read goes through the mirror) */
void h3_sound1_mirror_rebind(struct h3_cache *cache)
{
	if (s1.cache)
		s1.cache = cache;
}

void h3_sound1_mirror_walk(void)
{
	long i, tags, sounds = 0, read = 0;
	struct h3_cache_tag t;

	if (!s1.cache)
		return;
	tags = h3_cache_tag_count(s1.cache);
	for (i = 0; i < tags; i++)
	{
		if (h3_cache_tag_get(s1.cache, i, &t) && t.group_tag == 'snd!')
			sounds++;
	}
	if (s1.sound_count + sounds <= S1_SOUNDS - 256)
	{
		for (i = 0; i < tags; i++)
		{
			if (h3_cache_tag_get(s1.cache, i, &t) && t.group_tag == 'snd!' && sound_get(i) != NONE)
				read++;
		}
	}
	acoustics_most_used();
	s1m_mirror_walk();
	/* (each acoustics entry's two loops, as the bed asks them: background_update) */
	for (i = 0; i < s1.acoustics_count; i++)
	{
		h3_cache_reference(s1.cache, s1.acoustics + 0x54 * (unsigned long)i + 0x1C);
		h3_cache_reference(s1.cache, s1.acoustics + 0x54 * (unsigned long)i + 0x2C);
	}
	platform_log("h3 sound1: %s: before the mirror: %ld of the level's %ld sound tags read (%ld in the sounds' table)", s1.map, read,
		sounds, s1.sound_count);
}

void h3_sound1_level_loaded(struct h3_cache *cache, char const *map_name)
{
	long i;
	char const *log = getenv("HALO_H3_SOUND1_LOG");

	h3_sound1_level_unloaded();
	if (!cache || !h3_sound1_wanted())
		return;
#if !defined(HALO_BINK_FFMPEG)
	/* (no FFmpeg: the level's sound pack, opened by h3_sound.c, or nothing) */
	if (!h3_sound_pack_is_open())
		return;
#endif
	s1.log = log ? atoi(log) : 0;
	s1.cache = cache;
	snprintf(s1.map, sizeof(s1.map), "%s", map_name ? map_name : "");
	s1.rng = 0x9E3779B9UL;
	s1.tag_count = h3_cache_tag_count(cache);
	if (!s1.locks_made)
	{
		pthread_mutexattr_t recursive;

		pthread_mutex_init(&s1.lock, NULL);
		pthread_cond_init(&s1.work, NULL);
		pthread_mutexattr_init(&recursive);
#if defined(__GLIBC__)
		pthread_mutexattr_settype(&recursive, PTHREAD_MUTEX_RECURSIVE_NP);
#else
		pthread_mutexattr_settype(&recursive, PTHREAD_MUTEX_RECURSIVE);
#endif
		pthread_mutex_init(&s1.cache_lock, &recursive);
		pthread_mutexattr_destroy(&recursive);
		s1.locks_made = TRUE;
	}
	if (!gestalt_read())
	{
		platform_log("h3 sound1: %s: no sound gestalt: no Halo 3 sound", s1.map);
		return;
	}
	s1.sounds = calloc(S1_SOUNDS, sizeof(*s1.sounds));
	s1.sound_of_tag = malloc((size_t)(s1.tag_count > 0 ? s1.tag_count : 1) * sizeof(long));
	if (!s1.sounds || !s1.sound_of_tag)
		return;
	for (i = 0; i < s1.tag_count; i++)
		s1.sound_of_tag[i] = NONE - 1;
	/* (the decoded samples' budget: 64 MB - an earlier 96 filled at the load
with every weapon's. HALO_H3_SOUND1_MB= another) */
	s1.decoded_limit = 64UL << 20;
	{
		char const *limit = getenv("HALO_H3_SOUND1_MB");

		if (limit && atoi(limit) > 16)
			s1.decoded_limit = (unsigned long)atoi(limit) << 20;
	}
#if !defined(HALO_BINK_FFMPEG)
	/* (no FFmpeg: the pack's samples in the pool - made once, kept for the
	next level -, three quarters of it the budget, the rest room for the parts
	not lying side by side) */
	{
		char const *pool_kb = getenv("HALO_H3_SOUND1_POOL_KB");
		/* (2 MB: with 1 MB, Guardian with 4 bots let four times as many sounds go unplayed, their samples not read in time) */
		unsigned long bytes = (pool_kb && atoi(pool_kb) >= 256 ? (unsigned long)atoi(pool_kb) : 2048UL) << 10;

		if (!h3_sound_pool_make(bytes))
		{
			platform_log("h3 sound1: %s: the sound pool (%lu KB) cannot be made: no Halo 3 sound", s1.map, bytes >> 10);
			return;
		}
		s1.decoded_limit = h3_sound_pool_size() / 4 * 3;
		s1.pool_full = 0;
	}
#endif
	classes_read();
	for (i = 0; i < S1_VOICES; i++)
	{
		memset(&s1.voices[i], 0, sizeof(s1.voices[i]));
		s1.voices[i].loop = s1.voices[i].track = NONE;
	}
	memset(s1.loops, 0, sizeof(s1.loops));
	s1.background_index = NONE;
	s1.background_loop[0] = s1.background_loop[1] = NONE;
	s1.line_voice = NONE;
	s1.radio_loop = NONE;
	s1.line_count = 0;
	s1.line_ended = -1000;
	memset(&s1_checkpoint, 0, sizeof(s1_checkpoint));
	s1.quit = 0;
	/* (the worker's own reader of the map: it shares the
	tag section's translation with the caches already open, its file handle
	and page state are its own. HALO_H3_SOUND1_WORKER_CACHE=0, or a map
	whose translation would be made again: the shared reader under the lock) */
	{
		char const *own = getenv("HALO_H3_SOUND1_WORKER_CACHE");
		unsigned long long opened = vita_host_time_us();
		char why[160] = "";

		s1.worker_cache = NULL;
#if !defined(HALO_BINK_FFMPEG)
		/* (no FFmpeg: the worker reads the pack, never the map) */
		own = "0";
#endif
		if (!(own && !atoi(own)) && map_name)
		{
			s1.worker_cache = h3_level_map_open(map_name, why, sizeof(why));
			if (s1.worker_cache && !h3_cache_translation_shared(s1.worker_cache, cache))
			{
				h3_cache_close(s1.worker_cache);
				s1.worker_cache = NULL;
				snprintf(why, sizeof(why), "its tag section would be translated again");
			}
		}
		platform_log("h3 sound1: %s: the decoding worker reads %s (%.1f ms)%s%s", s1.map,
#if !defined(HALO_BINK_FFMPEG)
			"the level's sound pack, never the map",
#else
			s1.worker_cache ? "through its own reader: the game's thread does not wait on its disc reads" : "through the shared reader, under the lock",
#endif
			(double)(vita_host_time_us() - opened) / 1000.0, s1.worker_cache || (own && !atoi(own)) ? "" : ": ",
			s1.worker_cache || (own && !atoi(own)) ? "" : why);
	}
	if (!s1.thread_running && pthread_create(&s1.thread, NULL, worker, NULL) == 0)
		s1.thread_running = TRUE;
	{
		DWORD speakers = 0;

		IDirectSound_GetSpeakerConfig(NULL, &speakers);
		s1.surround = (speakers & DSSPEAKER_ENABLE_AC3) != 0;
	}
	s1.active = TRUE;
	/* the scenario's bed, scenery, dialogue */
	{
		long scenario = h3_cache_find_tag(cache, 'scnr', NULL);
		struct h3_cache_tag t;

		if (scenario != NONE && h3_cache_tag_get(cache, scenario, &t) && t.address)
		{
			long count = 0;
			unsigned long at = 0;

			s1.scenario = t.address;
			h3_cache_block(cache, t.address + SCNR_ACOUSTICS, 0x54, &s1.acoustics_count, &s1.acoustics);
			h3_cache_block(cache, t.address + SCNR_CLUSTER_DATA, 0x68, &s1.cluster_data_count, &s1.cluster_data);
			s1.dialogue_tag = NONE;
			if (h3_cache_block(cache, t.address + SCNR_MISSION_DIALOGUE, 0x10, &count, &at) && count > 0)
				s1.dialogue_tag = h3_cache_reference(cache, at);
			scenery_read();
		}
	}
	s1.radio_static_tag = tag_index_of('lsnd', "sound\\dsp_effects\\radio_static\\radio_static");
	weapons_read();
	s1m_silence_kit();
	s1v_forget();
	s1v_engines_read();
	/* (the bed's loops asked for now, so they are there by update 3) */
	{
		long entry = acoustics_most_used();

		if (entry != NONE && entry < s1.acoustics_count)
		{
			long k;

			for (k = 0; k < 2; k++)
			{
				long tag = h3_cache_reference(cache, s1.acoustics + 0x54 * (unsigned long)entry + (k ? 0x2C : 0x1C));
				struct h3_cache_tag lt;
				long tracks = 0, n;
				unsigned long track_at = 0;

				if (tag != NONE && h3_cache_tag_get(cache, tag, &lt) && lt.address &&
					h3_cache_block(cache, lt.address + 0x28, 0x90, &tracks, &track_at))
				{
					for (n = 0; n < tracks; n++)
					{
						sound_preload(reference_sound(track_at + 0x90 * (unsigned long)n + 0x14));
						sound_preload(reference_sound(track_at + 0x90 * (unsigned long)n + 0x24));
					}
				}
			}
		}
	}
#if !defined(HALO_BINK_FFMPEG)
	/* (no FFmpeg - the Vita -: the level's Custom Edition sounds' Halo 3
	routes found now, in the load, not at their first play - a tag name's
	search of the map on the game's thread mid-play; HALO_H3_SOUND1_ROUTES_AT_LOAD=0: as they come) */
	{
		char const *at_load = getenv("HALO_H3_SOUND1_ROUTES_AT_LOAD");

		if (!(at_load && !atoi(at_load)))
		{
			unsigned long long t0 = vita_host_time_us();
			struct tag_iterator iterator;
			long ce, routed = 0, seen = 0;

			tag_iterator_new(&iterator, SOUND_DEFINITION_TAG);
			while ((ce = tag_iterator_next(&iterator)) != NONE)
			{
				seen++;
				routed += route_of_ce(ce) != NONE;
			}
			platform_log("h3 sound1: %s: %ld of the level's %ld Custom Edition sounds routed to Halo 3's in the load (%.1f ms)", s1.map,
				routed, seen, (double)(vita_host_time_us() - t0) / 1000.0);
		}
	}
#endif
	s1.test = getenv("HALO_H3_SOUND1_TEST");
	s1.test_next = 0;
	s1.ticks = 0;
	s1.seconds = 0.0f;
	platform_log("h3 sound1: %s: Halo 3's own sound (%ld classes, %ld permutations in the gestalt, %ld acoustics, %ld clusters' data, "
		"dialogue %s, %s output; HALO_H3_SOUND1=0: B.3)", s1.map, (long)S1_CLASSES, s1.permutation_count, s1.acoustics_count,
		s1.cluster_data_count, s1.dialogue_tag != NONE ? h3_cache_tag_name(cache, s1.dialogue_tag) : "none", s1.surround ? "5.1" : "stereo");
}

void h3_sound1_level_unloaded(void)
{
	long i;

	if (!s1.active && !s1.sounds)
		return;
	if (s1.active)
		platform_log("h3 sound1: %s: %lu sounds started, %lu permutations made (%lu not, %lu KB held at most, %lu let go over the "
			"budget, %ld of %ld weapons' sounds asked for), %lu engine sounds kept silent of %lu; sound %.3f ms a frame on average, %.3f at most (%.3f in the first 300 frames), frames over 1/2/4/8/16 ms "
			"%lu/%lu/%lu/%lu/%lu of %lu, lock wait %.3f ms at most (%lu over 1 ms), the worker's longest hold %.3f ms", s1.map, s1.started,
			s1.made, s1.failed, s1.decoded_peak / 1024, s1.trimmed, s1.weapons_preloaded, s1.weapon_count, s1.ce_silenced, s1.ce_seen,
			s1.frame_count ? (double)s1.frame_us_total / s1.frame_count / 1000.0 : 0.0, (double)s1.frame_us_max / 1000.0,
			(double)s1.first_frames_us_max / 1000.0, s1.frame_over[0], s1.frame_over[1], s1.frame_over[2], s1.frame_over[3],
			s1.frame_over[4], s1.frame_count, (double)s1.wait_us_max / 1000.0, s1.waits_over_1ms, (double)s1.worker_hold_us_max / 1000.0);
#if !defined(HALO_BINK_FFMPEG)
	if (s1.active)
		platform_log("h3 sound1: %s: the sound pool %lu KB (budget %lu KB): %lu reads put off for want of room", s1.map,
			h3_sound_pool_size() >> 10, s1.decoded_limit >> 10, s1.pool_full);
#endif
	for (i = 0; i < S1_VOICES; i++)
		voice_free(i);
	memset(s1.loops, 0, sizeof(s1.loops));
	s1.active = FALSE;
	/* (the worker's queue emptied and its current job waited out) */
	if (s1.thread_running)
	{
		pthread_mutex_lock(&s1.lock);
		s1.job_count = 0;
		s1.quit = 1;
		pthread_cond_signal(&s1.work);
		pthread_mutex_unlock(&s1.lock);
		pthread_join(s1.thread, NULL);
		s1.thread_running = FALSE;
	}
	if (s1.worker_cache)
		h3_cache_close(s1.worker_cache);
	s1.worker_cache = NULL;
	if (s1.permutations)
	{
		for (i = 0; i < s1.permutation_count; i++)
			S1_SAMPLES_FREE(s1.permutations[i].pcm);
	}
	free(s1.permutations);
	free(s1.made_list);
	s1.made_list = NULL;
	s1.made_count = 0;
	free(s1.sounds);
	free(s1.sound_of_tag);
	free(s1_route_of_ce);
	s1_route_of_ce = NULL;
	s1_route_ce_count = 0;
	s1m_forget();
	s1v_forget();
	s1h_forget();
	s1.permutations = NULL;
	s1.sounds = NULL;
	s1.sound_of_tag = NULL;
	s1.sound_count = 0;
	s1.decoded_bytes = 0;
	s1.scenery_count = 0;
	s1.weapon_count = 0;
	s1.gunless_count = 0;
	s1.weapons_preloaded = 0;
	s1.weapons_timer = 0.0f;
	s1.cache = NULL;
	s1.started = s1.made = s1.failed = s1.ce_silenced = s1.ce_seen = 0;
	s1.frame_us_total = s1.frame_count = s1.frame_us_max = 0;
	s1.hook_us = s1.wait_us_max = s1.waits_over_1ms = s1.first_frames_us_max = s1.worker_hold_us_max = 0;
	s1.wait_us_total = 0;
	s1.decoded_peak = 0;
	s1.trimmed = 0;
	s1.dropped_unmade = s1.opened_late = s1.late_ticks = 0;
	memset(s1.frame_over, 0, sizeof(s1.frame_over));
	memset(s1_part_max, 0, sizeof(s1_part_max));
	memset(s1_part_frame, 0, sizeof(s1_part_frame));
	s1_frees_frame = s1_trims_frame = s1_hitches_logged = 0;
}

/* (the update's parts timed: the worst of each, logged with the frame
figures - where a hitch comes from: 0 bed and scenery, 1 loops, 2 voices
opened, 3 voices fed, 4 the rest) */
#define S1_PART(n, statement) do { unsigned long long part_t0 = vita_host_time_us(); statement; \
	s1_part_add(n, (unsigned long)(vita_host_time_us() - part_t0)); } while (0)

static void h3_sound1_update_locked(real dt)
{
	long i;
	long tick_now;

	if (!s1.active)
		return;
	if (dt < 0.0f || dt > 0.25f)
		dt = dt < 0.0f ? 0.0f : 0.25f;
	s1.seconds += dt;
	tick_now = (long)game_time_get();
	/* (the clock went back - a revert, or the scripts begun again - before
	the walker told: the stamps move with it, the lines are dropped) */
	if (tick_now < s1.ticks)
	{
		clock_moved(tick_now - s1.ticks);
		s1.ticks = tick_now;
		lines_drop();
	}
	s1.ticks = tick_now;
	listener_update();
	test_update();
	/* (the classes' script gains ramp: a step an update) */
	for (i = 0; i < S1_CLASSES; i++)
	{
		struct s1_class *c = &s1.classes[i];

		if (c->script_gain != c->script_target)
		{
			float step = c->script_step * dt * 30.0f;

			if (step <= 0.0f || fabsf(c->script_target - c->script_gain) <= step)
				c->script_gain = c->script_target;
			else
				c->script_gain += c->script_target > c->script_gain ? step : -step;
		}
	}
	if (!s1_test_switch("HALO_H3_SOUND1_NO_BED"))
		S1_PART(0, background_update());
	if ((s1.scenery_timer -= dt) <= 0.0f && !s1_test_switch("HALO_H3_SOUND1_NO_BED"))
	{
		s1.scenery_timer = 0.25f;
		S1_PART(0, scenery_update());
	}
	if ((s1.weapons_timer -= dt) <= 0.0f)
	{
		s1.weapons_timer = 0.5f;
		S1_PART(5, weapons_preload_update());
	}
	for (i = 0; i < S1_LOOPS; i++)
	{
		if (s1.loops[i].used)
			S1_PART(1, loop_update(i, dt));
	}
	S1_PART(1, s1v_engines_update(dt));
	S1_PART(1, s1v_contacts_update());
	S1_PART(4, s1h_update());
	S1_PART(6, lines_update());
	for (i = 0; i < S1_WEAPONS && i < s1.weapon_count; i++)
	{
		struct s1_weapon *w = &s1.weapons[i];

		/* (a looping fire 5 updates after its last round: its out) */
		if (w->fire_loop != NONE && (!s1.loops[w->fire_loop].used || s1.ticks - w->last_round_tick > 5 || s1.ticks < w->last_round_tick))
		{
			if (s1.loops[w->fire_loop].used)
				loop_stop(w->fire_loop, FALSE);
			w->fire_loop = NONE;
		}
		/* (a charge not let go in 3 s: stopped, inferred) */
		if (w->charge_loop != NONE && (!s1.loops[w->charge_loop].used || s1.seconds - (float)w->charge_started / 1000.0f > 3.0f))
			weapon_charge_stop(w);
	}
	/* the voices: started once their samples are made, fed, faded, freed */
	for (i = 0; i < S1_VOICES; i++)
	{
		struct s1_voice *v = &s1.voices[i];

		if (!v->used)
			continue;
		if (v->waiting)
		{
			struct s1_permutation *q = &s1.permutations[v->permutation];

			if (q->state == 3 || (s1.ticks - v->started_tick > 90 && v->role != _role_track))
			{
				/* (never made, or made too late to matter for an impulse) */
				s1.dropped_unmade++;
				voice_free(i);
				continue;
			}
			if (!permutation_ready(v->permutation))
				continue;
			if (s1.ticks > v->started_tick)
			{
				s1.opened_late++;
				s1.late_ticks += (unsigned long)(s1.ticks - v->started_tick);
			}
			v->waiting = FALSE;
			{
				boolean opened;

				S1_PART(2, opened = voice_open(v));
				if (!opened)
					v->waiting = TRUE;
			}
			if (v->waiting)
			{
				v->waiting = FALSE;
				voice_free(i);
				continue;
			}
		}
		if (v->fade != v->fade_target)
		{
			float step = v->fade_rate * dt;

			if (step <= 0.0f || fabsf(v->fade_target - v->fade) <= step)
				v->fade = v->fade_target;
			else
				v->fade += v->fade_target > v->fade ? step : -step;
		}
		if (v->stopping && v->fade <= 0.0f)
		{
			voice_free(i);
			continue;
		}
		/* (an attached sound's object gone: it plays on where it was) */
		if (v->object != NONE)
		{
			if (object_alive(v->object))
				object_get_origin(v->object, &v->point);
			else
				v->object = NONE;
		}
		/* (a stopping loop's track: what is queued ahead is let play, the out follows - track_next) */
		voice_apply(v);
		if (v->role == _role_lfe)
		{
			struct s1_voice const *of = v->lfe_of != NONE ? &s1.voices[v->lfe_of] : NULL;

			if (!of || !of->used)
			{
				voice_free(i);
				continue;
			}
		}
		S1_PART(3, voice_feed(i));
		if (voice_finished(v))
		{
			voice_free(i);
			continue;
		}
	}
	S1_PART(7, decoded_trim());
	{
		/* (the cost, every 1800 frames: the game thread's share - counted in
		entry_unlock, from before the lock, the hooks included; the decoding
		is the worker's) */
		if (s1.frame_count > 0 && (s1.frame_count + 1) % 1800 == 0)
		{
			long voices = 0, loops = 0;

			for (i = 0; i < S1_VOICES; i++)
				voices += s1.voices[i].used;
			for (i = 0; i < S1_LOOPS; i++)
				loops += s1.loops[i].used;
			platform_log("h3 sound1: %s: %lu frames, sound %.3f ms a frame on average (%.3f at most, %.3f in the first 300), lock wait "
				"%.3f ms at most (%lu over 1 ms), frames over 1/2/4/8/16 ms %lu/%lu/%lu/%lu/%lu, %ld voices, %ld loops, %lu KB decoded held, "
				"%lu sounds started, %lu permutations made, %lu engine sounds kept silent; worst parts ms: bed %.2f loops %.2f opens %.2f "
				"feeds %.2f one hook %.2f weapons %.2f lines %.2f trim %.2f one free %.2f one log write %.2f", s1.map, s1.frame_count,
				(double)s1.frame_us_total / s1.frame_count / 1000.0, (double)s1.frame_us_max / 1000.0,
				(double)s1.first_frames_us_max / 1000.0, (double)s1.wait_us_max / 1000.0, s1.waits_over_1ms, s1.frame_over[0],
				s1.frame_over[1], s1.frame_over[2], s1.frame_over[3], s1.frame_over[4], voices, loops,
				s1.decoded_bytes / 1024, s1.started, s1.made, s1.ce_silenced, s1_part_max[0] / 1000.0, s1_part_max[1] / 1000.0,
				s1_part_max[2] / 1000.0, s1_part_max[3] / 1000.0, s1_part_max[4] / 1000.0, s1_part_max[5] / 1000.0,
				s1_part_max[6] / 1000.0, s1_part_max[7] / 1000.0, s1_part_max[8] / 1000.0, s1_part_max[9] / 1000.0);
#if !defined(HALO_BINK_FFMPEG)
			/* (the pool: what its size costs) */
			platform_log("h3 sound1: %s: the sound pool %lu KB: %lu permutations made, %lu let go, %lu reads put off for want of "
				"room; %lu sounds started late (%.1f updates on average), %lu let go waiting for their samples", s1.map,
				h3_sound_pool_size() >> 10, s1.made, s1.trimmed, s1.pool_full, s1.opened_late,
				s1.opened_late ? (double)s1.late_ticks / (double)s1.opened_late : 0.0, s1.dropped_unmade);
#endif
		}
	}
}

/* ---------- private code: Halo 3's material effects (footsteps, drops, impacts)

How the original picks the sound of a step, a weapon landing or a round
hitting a surface (Halo 3's effects/material_effects.cpp
material_effect_find_effects, units/bipeds.cpp biped_make_footstep,
physics/impacts.cpp impacts_find_material_effects, items/projectiles.cpp;
summers-aaron/halo-3 fd0106503): the object's material effects tag (foot,
the object's 0x80) has one entry an effect type (walk, run, sliding,
shuffle, jump, jump land, ..., 10 + size a collision, 15 impact, 16 fizzle,
17 overpenetrate, 18 attach, 19 bounce, 20 ricochet); each entry two lists
of materials (0xC the sounds, 0x18 the effects; 0x28 each: the tag 0, a
second tag 0x10, the global material 0x24, the sweetener mode 0x26). The
entry of the surface's global material is looked for, then of its parent's
and so on; none in the object's tag: the same in the foot tag of the
object's own global material (and its parents'). A type with no materials
falls back (fizzle and overpenetrate to impact, bounce to fizzle, ricochet
to bounce, bodyfall to jump land). With the sweetener on, the surface
material's sweetener sound of the object's size is added (the globals'
materials, 0x464, 0x170 each: parent 8, sounds 0x40). A sound list's tags
play as sounds; an effect list's tags are effects, whose sound parts play */

enum
{
	S1_MATG_MATERIALS = 0x464,
	S1_MATERIAL_SIZE = 0x170,
	S1_SBSP_COLLISION_MATERIALS = 0x28,
	S1_COLLISION_MATERIAL_SIZE = 0x18,
	S1_SURFACE_MATERIALS = 1024,
	S1_SILENT = -3,             /* (a route: the engine's sound kept silent, nothing played for it) */
	S1_CHARACTERS = 48,
};

static struct
{
	boolean read;
	long material_count;
	unsigned long materials;
	/* (the made structure BSP's collision materials' global materials) */
	long surface_bsp;
	long surface_count;
	short surface[S1_SURFACE_MATERIALS];
	/* (the players' bipeds: Spartan, Elite - their foot tags and sizes) */
	long biped_foot[2];
	unsigned char biped_size[2];
	short biped_material[2][2]; /* (its model's materials' global materials: its body's, its shield's) */
	long biped_melee_sound[2];  /* (its own melee sound, obje 0x90: a melee hit on it) */
	long biped_dialog[2][2];    /* (its violent and quiet deaths: dialog\combat\<name>\dth, dth_slnt) */
	/* (the level's made characters' bipeds: each one's Halo 3 biped's material effects and size, NONE none) */
	struct
	{
		long ce_definition;
		long foot;
		unsigned char size;
	} characters[S1_CHARACTERS];
	long character_count;
	long ce_elite;              /* (the made Elite biped's definition) */
	long ce_spartan;            /* (the kit's player biped, a Spartan's) */
	unsigned long played, missed;
	char last_surface[160];     /* (the last surface looked at, for the log) */
	boolean known;              /* (the last object definition looked up: its Halo 3 tag) */
	long known_definition, known_tag;
} s1m;

boolean h3_level_parts_on(void);
long h3_level_parts_installed(void);
short h2_effects_surface_material(char const *name);
char const *h2_effects_material_stand_in(short type, long k);

static boolean s1m_material_valid(short m)
{
	return m >= 0 && m < s1m.material_count;
}

static unsigned long s1m_material(short m)
{
	return s1m.materials + S1_MATERIAL_SIZE * (unsigned long)m;
}

static short s1m_parent(short m)
{
	return (short)field16(s1m_material(m) + 8);
}

/* (the original's material_effects_fallback_effect_type) */
static short s1m_fallback(short type)
{
	switch (type)
	{
	case 16: case 17: return 15;
	case 19: return 16;
	case 20: return 19;
	case 13: return 14;
	case 8: return 5;
	default: return NONE;
	}
}

/* a foot tag's entry of the effect type (or its fallback) with materials in
the list (0xC sounds, 0x18 effects): the list's material entry of material
or its nearest parent, 0 none */
static unsigned long s1m_find_material(long foot, short effect_type, unsigned long list, short material)
{
	struct h3_cache_tag t;
	long types = 0, count = 0, k;
	unsigned long entries = 0, elements = 0;
	short type, current, guard;

	if (foot == NONE || !h3_cache_tag_get(s1.cache, foot, &t) || t.group_tag != 'foot' || !t.address ||
		!h3_cache_block(s1.cache, t.address, 0x24, &types, &entries))
	{
		return 0;
	}
	for (type = effect_type; type != NONE; type = s1m_fallback(type))
	{
		if (type < types && h3_cache_block(s1.cache, entries + 0x24 * (unsigned long)type + list, 0x28, &count, &elements) && count > 0)
			break;
	}
	if (type == NONE)
		return 0;
	for (current = material, guard = 0; s1m_material_valid(current) && guard < 32; current = s1m_parent(current), guard++)
	{
		for (k = 0; k < count; k++)
		{
			unsigned long e = elements + 0x28 * (unsigned long)k;

			if (field16(e + 0x24) == current)
				return e;
		}
	}
	return 0;
}

/* the object's own foot tag's entry, else the one of its own global
material's (or its parents') foot tag (global_material_material_effect_find_material_recursive) */
static unsigned long s1m_find(long foot, short own_material, short effect_type, unsigned long list, short target)
{
	unsigned long e = s1m_find_material(foot, effect_type, list, target);
	short current, guard;

	for (current = own_material, guard = 0; !e && s1m_material_valid(current) && guard < 32; current = s1m_parent(current), guard++)
	{
		long own_foot = h3_cache_reference(s1.cache, s1m_material(current) + 0x154);

		if (own_foot != NONE)
			e = s1m_find_material(own_foot, effect_type, list, target);
	}
	return e;
}

/* a tag's sounds onto the list (a sound; an effect's sound parts), at most room */
static int s1m_add_sounds(long tag, long *sounds, int count, int room)
{
	struct h3_cache_tag t;
	long events = 0, e, k, n;
	unsigned long event_at = 0;
	long found[8];
	int found_count = 0;

	if (tag == NONE || !h3_cache_tag_get(s1.cache, tag, &t) || !t.address)
		return count;
	if (t.group_tag == 'snd!')
		found[found_count++] = tag;
	else if (t.group_tag == 'effe' && h3_cache_block(s1.cache, t.address + 0x2C, 0x44, &events, &event_at))
	{
		/* (effe: events 0x2C (0x44), parts 0x20 (0x60): its tag at 0x10) */
		for (e = 0; e < events && found_count < 8; e++)
		{
			long parts = 0;
			unsigned long part_at = 0;

			if (!h3_cache_block(s1.cache, event_at + 0x44 * (unsigned long)e + 0x20, 0x60, &parts, &part_at))
				continue;
			for (k = 0; k < parts && found_count < 8; k++)
			{
				long part = h3_cache_reference(s1.cache, part_at + 0x60 * (unsigned long)k + 0x10);
				struct h3_cache_tag pt;

				if (part != NONE && h3_cache_tag_get(s1.cache, part, &pt) && pt.group_tag == 'snd!')
					found[found_count++] = part;
			}
		}
	}
	for (k = 0; k < found_count && count < room; k++)
	{
		long sound = sound_get(found[k]);

		for (n = 0; n < count && sounds[n] != sound; n++)
			;
		if (sound != NONE && n == count)
			sounds[count++] = sound;
	}
	return count;
}

/* the sounds Halo 3 plays for an effect type of an object (its foot tag,
its own global material) on a surface's global material, the object's
sweetener size (0 small, 1 medium, 2 large; NONE none): their s1 sounds */
static int s1m_sounds(long foot, short own_material, short target, short effect_type, short size, long *sounds, int room)
{
	short resolved = effect_type == 13 ? 14 : effect_type;
	boolean looping = effect_type == 13 || effect_type == 14;
	unsigned long first = s1m_find(foot, own_material, resolved, 0xC, target);
	unsigned long second = s1m_find(foot, own_material, effect_type, 0x18, target);
	unsigned long surface = s1m_material_valid(target) ? s1m_material(target) : 0;
	int count = 0;

	if (first)
	{
		count = s1m_add_sounds(h3_cache_reference(s1.cache, first), sounds, count, room);
		count = s1m_add_sounds(h3_cache_reference(s1.cache, first + 0x10), sounds, count, room);
		/* (the sweetener: the surface's effect sound of that size, or its looping one) */
		if (field8(first + 0x26) == 1 && size >= 0 && size < 3 && surface && !looping)
			count = s1m_add_sounds(h3_cache_reference(s1.cache, surface + 0x40 + 0x10 * (unsigned long)size), sounds, count, room);
	}
	if (second)
	{
		count = s1m_add_sounds(h3_cache_reference(s1.cache, second), sounds, count, room);
		count = s1m_add_sounds(h3_cache_reference(s1.cache, second + 0x10), sounds, count, room);
		if (field8(second + 0x26) == 1 && size >= 0 && size < 3 && surface && !looping)
			count = s1m_add_sounds(h3_cache_reference(s1.cache, surface + 0xC0 + 0x10 * (unsigned long)size), sounds, count, room);
	}
	return count;
}

/* the H3 bipd named by a name part pair: its foot tag and size */
static void s1m_biped_read(int which, char const *a, char const *b)
{
	long i;

	s1m.biped_foot[which] = NONE;
	for (i = 0; i < s1.tag_count; i++)
	{
		struct h3_cache_tag t;
		char const *name;

		if (!h3_cache_tag_get(s1.cache, i, &t) || t.group_tag != 'bipd' || !t.address)
			continue;
		name = h3_cache_tag_name(s1.cache, i);
		if (!name || !strstr(name, a) || !strstr(name, b))
			continue;
		s1m.biped_foot[which] = h3_cache_reference(s1.cache, t.address + 0x80);
		s1m.biped_size[which] = field8(t.address + 0x1A);
		s1m.biped_melee_sound[which] = h3_cache_reference(s1.cache, t.address + 0x90);
		/* (its model, the object's 0x34: the hlmt's materials, 0x7C (0x14 each, the global material at 0x10)) */
		{
			long model = h3_cache_reference(s1.cache, t.address + 0x34), count = 0;
			struct h3_cache_tag mt;
			unsigned long materials = 0;

			long k;

			/* (the Spartan's: hard_metal_thin_hum_masterchief its body, energy_shield_thin_hum_masterchief its shield) */
			s1m.biped_material[which][0] = s1m.biped_material[which][1] = NONE;
			if (model != NONE && h3_cache_tag_get(s1.cache, model, &mt) && mt.address &&
				h3_cache_block(s1.cache, mt.address + 0x7C, 0x14, &count, &materials))
			{
				for (k = 0; k < count; k++)
				{
					short m = (short)field16(materials + 0x14 * (unsigned long)k + 0x10);
					char const *global = s1m_material_valid(m) ? h3_cache_string(s1.cache, field32(s1m_material(m))) : NULL;
					int shield = global && strstr(global, "shield") ? 1 : 0;

					if (global && s1m.biped_material[which][shield] == NONE)
						s1m.biped_material[which][shield] = m;
				}
			}
		}
		platform_log("h3 sound1: %s's footsteps: %s (size %d), its materials %d and %d (shield), its melee sound %s", name,
			s1m.biped_foot[which] != NONE ? h3_cache_tag_name(s1.cache, s1m.biped_foot[which]) : "no material effects", (int)s1m.biped_size[which],
			(int)s1m.biped_material[which][0], (int)s1m.biped_material[which][1],
			s1m.biped_melee_sound[which] != NONE ? h3_cache_tag_name(s1.cache, s1m.biped_melee_sound[which]) : "none");
		if (s1m.biped_foot[which] != NONE)
			return;
	}
}

/* the kit's sounds that start outside h3_sound1_ce_impulse (looping
sounds, a weapon's charging) and that Halo 3 has none of here: made silent
for the level, their gains 0, as Halo 2's silent rows (h2_sound.c) */
/* (h3_sound1_mirror_walk) every global material's name asked, as the
footsteps, impacts and vehicles' contacts ask them in play */
static void s1m_mirror_walk(void)
{
	short m;

	for (m = 0; m < s1m.material_count; m++)
		h3_cache_string(s1.cache, field32(s1m_material(m)));
}

static void s1m_silence_kit(void)
{
	static char const *const silent[] =
	{
		/* (the kit plasma rifle's charge: Halo 3's plasma rifle has no charge; the plasma pistol's is its own, played here) */
		"sound\\sfx\\weapons\\plasma rifle\\startcharge",
		NULL
	};
	long k, silenced = 0;

	for (k = 0; silent[k]; k++)
	{
		long tag_index = tag_loaded(SOUND_DEFINITION_TAG, silent[k]);
		struct sound_definition *d = tag_index != NONE ? (struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, tag_index) : NULL;

		if (!d)
			continue;
		d->gain_modifier = 0.0f;
		d->zero_gain_modifier = 0.0f;
		d->one_gain_modifier = 0.0f;
		silenced++;
	}
	platform_log("h3 sound1: %ld kit sounds Halo 3 has none of made silent", silenced);
}

/* (a level's: read again on the next) */
static void s1m_forget(void)
{
	if (s1m.read && s1.map[0])
		platform_log("h3 sound1: %s: %lu material effect sounds played, %lu events with none", s1.map, s1m.played, s1m.missed);
	memset(&s1m, 0, sizeof(s1m));
}

static void s1m_read(void)
{
	long matg = tag_index_of('matg', NULL);
	struct h3_cache_tag t;

	memset(&s1m, 0, sizeof(s1m));
	s1m.surface_bsp = NONE;
	s1m.biped_foot[0] = s1m.biped_foot[1] = NONE;
	s1m.read = TRUE;
	if (matg == NONE || !h3_cache_tag_get(s1.cache, matg, &t) || !t.address ||
		!h3_cache_block(s1.cache, t.address + S1_MATG_MATERIALS, S1_MATERIAL_SIZE, &s1m.material_count, &s1m.materials))
	{
		s1m.material_count = 0;
		return;
	}
	s1m_biped_read(0, "masterchief", "mp");
	s1m_biped_read(1, "elite", "mp");
	/* (a campaign level's files hold the campaign's player bipeds, not the multiplayer ones) */
	if (s1m.biped_foot[0] == NONE)
		s1m_biped_read(0, "characters\\masterchief\\masterchief", "masterchief");
	if (s1m.biped_foot[1] == NONE)
		s1m_biped_read(1, "characters\\dervish\\dervish", "dervish");
	s1m.biped_dialog[0][0] = sound_named("dialog\\combat\\masterchief\\dth");
	s1m.biped_dialog[0][1] = sound_named("dialog\\combat\\masterchief\\dth_slnt");
	s1m.biped_dialog[1][0] = sound_named("dialog\\combat\\elite_mp\\dth");
	s1m.biped_dialog[1][1] = sound_named("dialog\\combat\\elite_mp\\dth_slnt");
	s1m.ce_elite = tag_loaded('bipd', "h3\\characters\\mp_elite");
	s1m.ce_spartan = tag_loaded('bipd', "characters\\cyborg_mp\\cyborg_mp");
	platform_log("h3 sound1: %ld global materials; footsteps from the bipeds' material effects", s1m.material_count);
}

/* the global material of a structure surface's collision material (the
made BSP's: its nth sbsp's, 0x28: 0x18 each, the global material at 0x10) */
static short s1m_surface_material(short collision_material)
{
	long bsp = h3_level_parts_on() ? h3_level_parts_installed() : h3_level_made_bsp();

	if (bsp != s1m.surface_bsp)
	{
		long i, order = 0;
		unsigned long elements = 0;

		s1m.surface_bsp = bsp;
		s1m.surface_count = 0;
		for (i = 0; i < s1.tag_count && bsp != NONE; i++)
		{
			struct h3_cache_tag t;

			if (!h3_cache_tag_get(s1.cache, i, &t) || t.group_tag != 'sbsp')
				continue;
			if (order++ != bsp)
				continue;
			if (t.address && h3_cache_block(s1.cache, t.address + S1_SBSP_COLLISION_MATERIALS, S1_COLLISION_MATERIAL_SIZE,
				&s1m.surface_count, &elements))
			{
				long k;

				if (s1m.surface_count > S1_SURFACE_MATERIALS)
					s1m.surface_count = S1_SURFACE_MATERIALS;
				for (k = 0; k < s1m.surface_count; k++)
					s1m.surface[k] = (short)field16(elements + S1_COLLISION_MATERIAL_SIZE * (unsigned long)k + 0x10);
			}
			break;
		}
	}
	return collision_material >= 0 && collision_material < s1m.surface_count ? s1m.surface[collision_material] : NONE;
}

/* (STAND-IN: an object's surface - this engine's collision models keep
only this engine's material type -: the first of the globals' materials of
that type by its name, h2_effects_surface_material's rule) */
static short s1m_material_of_type(short type)
{
	short m;
	long k;
	char const *name;

	for (m = 0; m < s1m.material_count && type != NONE; m++)
	{
		if (h2_effects_surface_material(h3_cache_string(s1.cache, field32(s1m_material(m)))) == type)
			return m;
	}
	/* (a type no Halo 3 material's name stands for - the sentinel's and the
	monitor's, the Halo 2 vehicles' armor -: the material h2_effects.c's
	impacts give it) */
	for (k = 0; type != NONE && (name = h2_effects_material_stand_in(type, k)) != NULL; k++)
	{
		for (m = 0; m < s1m.material_count; m++)
		{
			if (!strcmp(h3_cache_string(s1.cache, field32(s1m_material(m))), name))
				return m;
		}
	}
	return NONE;
}

/* a player's biped: its Halo 3 biped's (the Spartan's or the Elite's); NONE another object */
static int s1m_player_biped(long object_index)
{
	struct object_datum const *o = object_try_and_get(object_index);

	if (!o || o->object.type != _object_type_biped || o->definition_index == NONE)
		return -1;
	if (o->definition_index == s1m.ce_elite)
		return 1;
	/* (the kit's player biped; a campaign level's player's, whatever stands in for it) */
	return o->definition_index == s1m.ce_spartan || ((struct unit_datum const *)o)->unit.player_index != NONE ? 0 : -1;
}

/* a made character's biped (h3_characters.c's h3\characters\<name>): its
Halo 3 biped's material effects (the object's 0x80) and sweetener size
(0x1A), read the first time it steps; NONE: not a made character's */
static long s1m_character(long definition_index)
{
	long k;
	char const *path;
	struct h3_cache_tag t;
	long tag;

	for (k = 0; k < s1m.character_count; k++)
	{
		if (s1m.characters[k].ce_definition == definition_index)
			return k;
	}
	if (s1m.character_count >= S1_CHARACTERS || !(path = h3_characters_biped_h3_name(tag_get_name(definition_index))))
		return NONE;
	k = s1m.character_count++;
	s1m.characters[k].ce_definition = definition_index;
	s1m.characters[k].foot = NONE;
	tag = h3_cache_find_tag(s1.cache, 'bipd', path);
	if (tag != NONE && h3_cache_tag_get(s1.cache, tag, &t) && t.address)
	{
		s1m.characters[k].foot = h3_cache_reference(s1.cache, t.address + 0x80);
		s1m.characters[k].size = field8(t.address + 0x1A);
	}
	platform_log("h3 sound1: %s (%s)'s footsteps: %s (size %d)", tag_get_name(definition_index), path,
		s1m.characters[k].foot != NONE ? h3_cache_tag_name(s1.cache, s1m.characters[k].foot) : "no material effects", (int)s1m.characters[k].size);
	return k;
}

/* a player's material by this engine's type: its shield's (the cyborg's
and the Elite's energy shield types) or its body's */
static short s1m_player_material(int which, short material_type)
{
	int shield = material_type == _material_cyborg_energy_shield || material_type == _material_elite_energy_shield;

	return s1m.biped_material[which][shield] != NONE ? s1m.biped_material[which][shield] : s1m.biped_material[which][!shield];
}

/* a Halo 3 object's surface's global material: its collision model's
material (the model's 0x10; materials 0x14, 4 each: the name) of that index
named in the model's materials (hlmt 0x7C, 0x14 each: the name, its global
material at 0x10) - h3_level.c's prop_collision_types' rule; its first
material where the index is none of them */
static short s1m_object_tag_material(long tag, short material_index)
{
	struct h3_cache_tag t, mt, ct;
	long model, collision, named = 0, count = 0, k;
	unsigned long names = 0, materials = 0;
	unsigned long name = 0;

	if (tag == NONE || !h3_cache_tag_get(s1.cache, tag, &t) || !t.address ||
		(model = h3_cache_reference(s1.cache, t.address + 0x34)) == NONE || !h3_cache_tag_get(s1.cache, model, &mt) || !mt.address ||
		!h3_cache_block(s1.cache, mt.address + 0x7C, 0x14, &named, &names) || named < 1)
	{
		return NONE;
	}
	collision = h3_cache_reference(s1.cache, mt.address + 0x10);
	if (material_index >= 0 && collision != NONE && h3_cache_tag_get(s1.cache, collision, &ct) && ct.address &&
		h3_cache_block(s1.cache, ct.address + 0x14, 4, &count, &materials) && material_index < count)
	{
		name = field32(materials + 4 * (unsigned long)material_index);
	}
	for (k = 0; k < named && name; k++)
	{
		if (field32(names + 0x14 * (unsigned long)k) == name)
			return (short)field16(names + 0x14 * (unsigned long)k + 0x10);
	}
	return (short)field16(names + 0x10);
}

/* a vehicle's Halo 3 vehicle in this level's files: the one its tag's last
part names (h2_vehicles.c makes h2\vehicles\banshee from
objects\vehicles\banshee\banshee), NONE if this level has none */
static long s1m_vehicle_tag(long definition_index)
{
	char const *name = tag_get_name(definition_index), *last;
	char path[160];
	long tag, i;

	if (!name || !(last = strrchr(name, '\\')) || !last[1])
		return NONE;
	last++;
	snprintf(path, sizeof(path), "objects\\vehicles\\%s\\%s", last, last);
	tag = h3_cache_find_tag(s1.cache, 'vehi', path);
	/* (one kept elsewhere - a mounted turret, objects\weapons\turret\... -: the vehicle of that last part) */
	for (i = 0; tag == NONE && i < s1.tag_count; i++)
	{
		struct h3_cache_tag t;
		char const *h3_name, *slash;

		if (!h3_cache_tag_get(s1.cache, i, &t) || t.group_tag != 'vehi' || !t.address)
			continue;
		h3_name = h3_cache_tag_name(s1.cache, i);
		slash = h3_name ? strrchr(h3_name, '\\') : NULL;
		if (slash && !strcmp(slash + 1, last))
			tag = i;
	}
	return tag;
}

/* an object's surface: a player's, its Halo 3 biped model's material of that type; a level object's, its Halo 3
object's; NONE another's */
static short s1m_object_material(long object_index, short material_type, short material_index)
{
	struct object_datum const *o = object_try_and_get(object_index);
	int which = s1m_player_biped(object_index);

	if (which >= 0)
		return s1m_player_material(which, material_type);
	if (!o)
		return NONE;
	if (!s1m.known || o->definition_index != s1m.known_definition)
	{
		s1m.known = TRUE;
		s1m.known_definition = o->definition_index;
		s1m.known_tag = h3_level_object_h3_tag(o->definition_index);
		if (s1m.known_tag == NONE && o->object.type == _object_type_vehicle)
			s1m.known_tag = s1m_vehicle_tag(o->definition_index);
	}
	return s1m_object_tag_material(s1m.known_tag, material_index);
}

static short s1m_collision_material(struct collision_result const *c)
{
	short m = NONE;
	struct object_datum const *o = c->type == _collision_result_object ? object_try_and_get(c->object_index) : NULL;

	snprintf(s1m.last_surface, sizeof(s1m.last_surface), "collision %d, this engine's type %d, material %d%s%s", (int)c->type,
		(int)c->material_type, (int)c->material_index, o ? ", object " : "", o ? tag_get_name(o->definition_index) : "");

	if (c->type == _collision_result_structure)
		m = s1m_surface_material(c->material_index);
	else if (c->type == _collision_result_object)
		m = s1m_object_material(c->object_index, c->material_type, c->material_index);
	if (!s1m_material_valid(m))
		m = s1m_material_of_type(c->material_type);
	return m;
}

/* the original's proximity: only near a listener (material_effect_find_effects's radii) */
static boolean s1m_near(real_point3d const *point, short effect_type)
{
	float radius = effect_type == 12 ? 40.0f : effect_type == 13 || effect_type == 14 ? 15.0f :
		effect_type == 15 || effect_type == 17 ? 70.0f : effect_type >= 11 ? 20.0f : 10.0f;

	return s1.listener_known && distance_to_listener(point) <= radius;
}

/* (HALO_H3_SOUND1_LOG=1: a lookup that found nothing - the foot tag's
materials for that type in both lists and the surface's parents, once a foot and type) */
static void s1m_log_missed(long foot, short effect_type, short target)
{
	static struct { long foot; short type; } seen[64];
	static long seen_count;
	struct h3_cache_tag t;
	long types = 0, k, list;
	unsigned long entries = 0;
	char text[900];
	int n = 0;
	short current, guard;

	for (k = 0; k < seen_count; k++)
	{
		if (seen[k].foot == foot && seen[k].type == effect_type)
			return;
	}
	if (seen_count < 64)
	{
		seen[seen_count].foot = foot;
		seen[seen_count++].type = effect_type;
	}
	if (foot == NONE || !h3_cache_tag_get(s1.cache, foot, &t) || !t.address || !h3_cache_block(s1.cache, t.address, 0x24, &types, &entries))
		return;
	n += snprintf(text + n, sizeof(text) - n, "h3 sound1: %s type %d (of %ld):", h3_cache_tag_name(s1.cache, foot), (int)effect_type, types);
	for (list = 0; list < 2 && effect_type < types; list++)
	{
		long count = 0;
		unsigned long elements = 0;

		h3_cache_block(s1.cache, entries + 0x24 * (unsigned long)effect_type + (list ? 0x18 : 0xC), 0x28, &count, &elements);
		n += snprintf(text + n, sizeof(text) - n, " list %ld:", list);
		for (k = 0; k < count && n < (int)sizeof(text) - 80; k++)
		{
			short m = (short)field16(elements + 0x28 * (unsigned long)k + 0x24);

			n += snprintf(text + n, sizeof(text) - n, " %s", s1m_material_valid(m) ? h3_cache_string(s1.cache, field32(s1m_material(m))) : "?");
		}
	}
	n += snprintf(text + n, sizeof(text) - n, "; the surface's chain:");
	for (current = target, guard = 0; s1m_material_valid(current) && guard < 32 && n < (int)sizeof(text) - 80; current = s1m_parent(current), guard++)
		n += snprintf(text + n, sizeof(text) - n, " %s", h3_cache_string(s1.cache, field32(s1m_material(current))));
	platform_log("%s", text);
}

/* Halo 3's sounds of the event played at the point: whether any played */
static boolean s1m_play(char const *what, long foot, short own_material, short target, short effect_type, short size,
	real_point3d const *point, float scale)
{
	long sounds[8];
	int count, k;

	if (!s1m.read)
		s1m_read();
	if (!s1m.material_count || !s1m_near(point, effect_type))
		return FALSE;
	count = s1m_sounds(foot, own_material, target, effect_type, size, sounds, 8);
	if (s1_log(1))
		platform_log("h3 sound1: %s: type %d on %s (%d): %d sounds%s%s", what, (int)effect_type,
			s1m_material_valid(target) ? h3_cache_string(s1.cache, field32(s1m_material(target))) : "?", (int)target, count,
			count ? ", the first " : "", count ? h3_cache_tag_name(s1.cache, s1.sounds[sounds[0]].tag) : "");
	if (!count)
	{
		s1m.missed++;
		if (s1_log(1))
			s1m_log_missed(foot, effect_type, target);
	}
	if (!s1m_material_valid(target) && s1_log(1))
		platform_log("h3 sound1: %s: no surface material (%s)", what, s1m.last_surface);
	for (k = 0; k < count; k++)
	{
		struct s1_play p;

		sound_preload(sounds[k]);
		play_defaults(&p, sounds[k]);
		p.scale = scale >= 0.0f && scale <= 1.0f ? scale : 1.0f;
		p.three_d = TRUE;
		p.point = *point;
		play(&p);
		s1m.played++;
	}
	return count > 0;
}

/* ---------- private code: vehicles' and particles' impacts, contacts and engines

How the original sounds a vehicle touching things (Halo 3's
physics/impacts.cpp c_impact::update_state and update_effects,
physics/havok_vehicle_physics.cpp; summers-aaron/halo-3 fd0106503):
- a collision: the impact's speed into the surface between 0.6 and 4 wu/s
  for a vehicle (0.3..2 for a character) scales its sound, the vehicle's
  material effects' type 10 + its sweetener size on the surface's material
  (impacts_find_material_effects), at most one in half a second;
- a contact (a friction point - a wheel - on the ground, or the hull):
  rolling while its speed is over 0.05 wu/s and its sideways slip under an
  eighth of it (volume (speed - 0.05) / (7 - 0.05)), else grinding while the
  slip is over 0.05 (volume (slip - 0.05) / (4 - 0.05)); a vehicle's
  contacts on one surface material are one sound (the grinding ones when
  they are as many as the rolling ones, their volumes averaged). The sound
  is the material effects' rolling entry's looping sound (type 14; grinding
  looks up rolling's and plays the loop's alternate), with the surface
  material's looping sweetener where the entry asks; started after 3
  updates in the state, stopped half a second after its last.
- a particle's first collision: its prt3's collision attachments (prt3
  flags 0, attachments 4 - 0x14 each: the tag 0, the event 0x10, 1 a
  collision): a sound played at it, or a material effects tag's type 10
  (particle_impact) on the surface, small when the prt3's flag 4 is set,
  its volume the speed less 0.5 wu/s (effects/particle.cpp
  particle_handle_collision_event, particle_movement_definitions.cpp). */

enum
{
	S1V_VEHICLES = 48,
	S1V_CONTACTS = 24,
	S1V_ENGINES = 24,
	S1V_ENGINE_LOOPS = 4,
	S1V_PARTICLES = 96,
	S1V_PARTICLE_SEEN = 256,
	S1V_OBJECT_ATTACHMENTS = 0xBC,
};

/* (a vehicle definition's Halo 3 vehicle: its foot, size, material) */
struct s1v_vehicle
{
	long ce_definition;
	long tag;
	long foot;
	short size;
	short material;
	short wheel_material;       /* (its first friction point's collision global material: its wheels' contacts') */
};

struct s1v_contact
{
	boolean used;
	long vehicle;               /* (the object) */
	short material;             /* (the surface's global material) */
	boolean wheel;              /* (its wheels' - their material's, no material effects of the vehicle's -, else the hull's) */
	long tick;                  /* (the update its points were added in) */
	short rolling, grinding;
	float rolling_volume, grinding_volume;
	real_point3d point;
	short state;                /* (2 rolling, 3 grinding, 1 neither) */
	short in_state;             /* (updates in a sounding state) */
	short quiet;                /* (updates since it last sounded) */
	long loop[2];
	float volume;
};

struct s1v_engine
{
	long ce_definition;
	short function_index;       /* (the stand-in's loop's scale: this engine's object function, NONE none) */
	long tags[S1V_ENGINE_LOOPS];
	long tag_count;
};

static struct
{
	boolean read;
	struct s1v_vehicle vehicles[S1V_VEHICLES];
	long vehicle_count;
	struct { long object; long tick; } crashes[16];
	struct s1v_contact contacts[S1V_CONTACTS];
	struct s1v_engine engines[S1V_ENGINES];
	long engine_count;
	struct { long object; long engine; long loops[S1V_ENGINE_LOOPS]; } engine_objects[S1V_VEHICLES];
	float engines_timer;
	struct { long ce_definition; long prt3; } particles[S1V_PARTICLES];
	long particle_count;
	long particle_seen[S1V_PARTICLE_SEEN];
	long particle_seen_next;
	unsigned long crashes_played, contacts_started, particle_sounds;
} s1v;

static void s1v_forget(void)
{
	long k;

	if (s1v.read && s1.map[0])
		platform_log("h3 sound1: %s: %lu vehicle collisions, %lu rolling/grinding loops, %lu particle collisions sounded", s1.map,
			s1v.crashes_played, s1v.contacts_started, s1v.particle_sounds);
	memset(&s1v, 0, sizeof(s1v));
	for (k = 0; k < S1V_PARTICLE_SEEN; k++)
		s1v.particle_seen[k] = NONE;
	s1v.read = FALSE;
}

/* (the H3 object's own global material: its model's first named material) */
static short s1v_own_material(long tag)
{
	return s1m_object_tag_material(tag, NONE);
}

/* a vehicle definition's Halo 3 vehicle (its foot, size, material), NULL if this level has none */
static struct s1v_vehicle *s1v_vehicle_of(long definition_index)
{
	long k;
	struct s1v_vehicle *v;
	struct h3_cache_tag t;

	for (k = 0; k < s1v.vehicle_count; k++)
	{
		if (s1v.vehicles[k].ce_definition == definition_index)
			return s1v.vehicles[k].tag != NONE ? &s1v.vehicles[k] : NULL;
	}
	if (s1v.vehicle_count >= S1V_VEHICLES)
		return NULL;
	v = &s1v.vehicles[s1v.vehicle_count++];
	memset(v, 0, sizeof(*v));
	v->ce_definition = definition_index;
	v->tag = h3_level_object_h3_tag(definition_index);
	if (v->tag == NONE)
		v->tag = s1m_vehicle_tag(definition_index);
	v->foot = NONE;
	v->material = NONE;
	if (v->tag != NONE && h3_cache_tag_get(s1.cache, v->tag, &t) && t.address)
	{
		v->foot = h3_cache_reference(s1.cache, t.address + 0x80);
		v->size = (short)(signed char)field8(t.address + 0x1A);
		v->material = s1v_own_material(v->tag);
		/* (the havok vehicle physics, 0x338: friction points 0x48, 0x4C each, the collision global material 0x40) */
		{
			long count = 0;
			unsigned long at = 0;

			v->wheel_material = NONE;
			if (h3_cache_block(s1.cache, t.address + 0x338 + 0x48, 0x4C, &count, &at) && count > 0)
				v->wheel_material = (short)field16(at + 0x40);
			if (!s1m_material_valid(v->wheel_material))
				v->wheel_material = v->material;
		}
	}
	platform_log("h3 sound1: vehicle %s: %s, material effects %s, size %d, material %s, its wheels' %s", tag_get_name(definition_index),
		v->tag != NONE ? h3_cache_tag_name(s1.cache, v->tag) : "no Halo 3 vehicle",
		v->foot != NONE ? h3_cache_tag_name(s1.cache, v->foot) : "none", (int)v->size,
		s1m_material_valid(v->material) ? h3_cache_string(s1.cache, field32(s1m_material(v->material))) : "none",
		s1m_material_valid(v->wheel_material) ? h3_cache_string(s1.cache, field32(s1m_material(v->wheel_material))) : "none");
	return v->tag != NONE ? v : NULL;
}

/* the surface's global material under a point (structure or object), the
engine's material type the stand-in where neither tells */
static short s1v_surface_under(long ignore, real_point3d const *point, real_vector3d const *normal, short material_type)
{
	struct collision_result collision;
	real_point3d from = *point;
	real_vector3d down;

	from.x += normal->i * 0.1f;
	from.y += normal->j * 0.1f;
	from.z += normal->k * 0.1f;
	down.i = -normal->i * 0.5f;
	down.j = -normal->j * 0.5f;
	down.k = -normal->k * 0.5f;
	if (collision_test_vector(_collision_test_objects_sight_blocking_flags | FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit),
		&from, &down, ignore, &collision))
	{
		return s1m_collision_material(&collision);
	}
	return s1m_material_of_type(material_type);
}

/* the surface material of a contact the engine found (its object, its
collision material index, its material type) */
static short s1v_contact_material(long object_index, short material_index, short material_type)
{
	struct collision_result c;

	memset(&c, 0, sizeof(c));
	c.type = object_index != NONE ? _collision_result_object : _collision_result_structure;
	c.object_index = object_index;
	c.material_index = material_index;
	c.material_type = material_type;
	return s1m_collision_material(&c);
}

/* (vehicles.c's create_crashing_effects) a vehicle's hull hitting the
ground or a wall, its speed change an update */
static void h3_sound1_vehicle_crash_locked(long vehicle_index, real_point3d const *point, real_vector3d const *normal, real speed)
{
	struct object_datum const *o = object_try_and_get(vehicle_index);
	struct s1v_vehicle *v;
	float per_second = speed * (float)TICKS_PER_SECOND, scale;
	long k, slot = 0, oldest = 0x7FFFFFFF;

	if (!s1m.read)
		s1m_read();
	if (!o || o->object.type != _object_type_vehicle || !(v = s1v_vehicle_of(o->definition_index)) || v->foot == NONE)
		return;
	/* (Halo 3's vehicle impact: 0.6 .. 4 wu/s) */
	if (per_second <= 0.6f)
		return;
	scale = (MIN(per_second, 4.0f) - 0.6f) / (4.0f - 0.6f);
	/* (one an object in half a second: impacts_minimum_collision_time) */
	for (k = 0; k < (long)NUMBEROF(s1v.crashes); k++)
	{
		if (s1v.crashes[k].object == vehicle_index && s1v.crashes[k].tick != 0)
		{
			if (s1.ticks >= s1v.crashes[k].tick && s1.ticks - s1v.crashes[k].tick < TICKS_PER_SECOND / 2)
				return;
			slot = k;
			oldest = -1;
			break;
		}
		if (s1v.crashes[k].tick < oldest)
		{
			oldest = s1v.crashes[k].tick;
			slot = k;
		}
	}
	s1v.crashes[slot].object = vehicle_index;
	s1v.crashes[slot].tick = s1.ticks ? s1.ticks : 1;
	if (s1m_play("vehicle collision", v->foot, v->material, s1v_surface_under(vehicle_index, point, normal, NONE),
		(short)(10 + PIN(v->size, 0, 2)), PIN(v->size, 0, 2), point, scale))
	{
		s1v.crashes_played++;
	}
}

/* the looping sounds of a contact's state on a surface: the rolling
entry's (first list) loop, and the surface material's looping sweetener
where the entry asks (material_effect_find_effects for types 13/14) */
static int s1v_contact_loops(long foot, short own_material, short target, short size, long *tags)
{
	unsigned long e = s1m_find(foot, own_material, 14, 0xC, target);
	int count = 0;
	struct h3_cache_tag t;
	long tag;

	if (!e)
		return 0;
	tag = h3_cache_reference(s1.cache, e);
	if (tag != NONE && h3_cache_tag_get(s1.cache, tag, &t) && t.group_tag == 'lsnd')
		tags[count++] = tag;
	if (field8(e + 0x26) == 1 && size >= 0 && s1m_material_valid(target))
	{
		tag = h3_cache_reference(s1.cache, s1m_material(target) + 0x70);
		if (tag != NONE && h3_cache_tag_get(s1.cache, tag, &t) && t.group_tag == 'lsnd')
			tags[count++] = tag;
	}
	return count;
}

/* a loop's gain by a scale 0..1: its class's gain bounds (inferred: the
original's impact and engine loops pass their scale to the sound) */
static float s1v_scale_gain(long loop, float scale)
{
	struct s1_class const *c;

	if (loop == NONE || !s1.loops[loop].used)
		return 1.0f;
	c = &s1.classes[s1.loops[loop].sound_class];
	scale = PIN(scale, 0.0f, 1.0f);
	if (c->gain[1] - c->gain[0] < 0.5f)
		return 0.25f + 0.75f * scale;
	return db_to_gain((c->gain[0] - c->gain[1]) * (1.0f - scale));
}

static void s1v_contact_end(struct s1v_contact *c)
{
	int k;

	for (k = 0; k < 2; k++)
	{
		if (c->loop[k] != NONE && s1.loops[c->loop[k]].used && s1.loops[c->loop[k]].owner == 7)
			loop_stop(c->loop[k], FALSE);
		c->loop[k] = NONE;
	}
	c->used = FALSE;
}

/* a contact's update's points summed: its state, its loops started,
switched (rolling / grinding: the alternate), scaled or stopped */
static void s1v_contact_settle(struct s1v_contact *c)
{
	struct object_datum const *o = object_try_and_get(c->vehicle);
	struct s1v_vehicle *v = o ? s1v_vehicle_of(o->definition_index) : NULL;
	short state = 1;
	float volume = 0.0f;
	int k;

	if (!v || (!c->wheel && v->foot == NONE))
	{
		s1v_contact_end(c);
		return;
	}
	if (c->grinding > 0 && c->grinding >= c->rolling)
	{
		state = 3;
		volume = c->grinding_volume / (float)c->grinding;
	}
	else if (c->rolling > 0)
	{
		state = 2;
		volume = c->rolling_volume / (float)c->rolling;
	}
	c->rolling = c->grinding = 0;
	c->rolling_volume = c->grinding_volume = 0.0f;
	if (state == 1)
	{
		/* (quiet half a second: its loops stopped) */
		if (++c->quiet > TICKS_PER_SECOND / 2)
			s1v_contact_end(c);
		c->in_state = 0;
		return;
	}
	c->quiet = 0;
	c->in_state = (short)MIN(c->in_state + 1, 126);
	c->state = state;
	c->volume = volume;
	if (c->loop[0] == NONE && c->loop[1] == NONE && c->in_state > 2 && s1m_near(&c->point, state == 3 ? 13 : 14))
	{
		long tags[2];
		/* (a wheel's contact carries its friction point's material, not the
		vehicle's material effects - impacts_find_material_effects reads the
		object's only for a contact with no material of its own -; the hull's
		the vehicle's) */
		int count = c->wheel ? s1v_contact_loops(NONE, v->wheel_material, c->material, PIN(v->size, 0, 2), tags) :
			s1v_contact_loops(v->foot, v->material, c->material, PIN(v->size, 0, 2), tags);

		if (s1_log(1))
			platform_log("h3 sound1: vehicle %s %s %s on %s: %d loops%s%s", tag_get_name(o->definition_index), c->wheel ? "wheels" : "hull",
				state == 3 ? "grinding" : "rolling",
				s1m_material_valid(c->material) ? h3_cache_string(s1.cache, field32(s1m_material(c->material))) : "?", count,
				count ? ", the first " : "", count ? h3_cache_tag_name(s1.cache, tags[0]) : "");
		for (k = 0; k < count; k++)
		{
			c->loop[k] = loop_start(tags[k], TRUE, c->vehicle, &c->point, 0.0f, 7, (long)(c - s1v.contacts));
			if (c->loop[k] != NONE)
				s1v.contacts_started++;
		}
		if (!count)
			s1m.missed++;
	}
	for (k = 0; k < 2; k++)
	{
		if (c->loop[k] == NONE)
			continue;
		if (!s1.loops[c->loop[k]].used || s1.loops[c->loop[k]].owner != 7)
		{
			c->loop[k] = NONE;
			continue;
		}
		s1.loops[c->loop[k]].alternate = state == 3;
		s1.loops[c->loop[k]].scale_gain = s1v_scale_gain(c->loop[k], volume);
		s1.loops[c->loop[k]].point = c->point;
	}
}

/* (h2_vehicle_physics.c) one of a vehicle's points touching this update:
a wheel's (its speed over the ground and its sideways slip past its
threshold, wu/s), or the hull's (the body's speed, and the point's own
speed along the surface - its sliding) */
static void h3_sound1_vehicle_contact_locked(long vehicle_index, real_point3d const *point, long object_index, short material_index,
	short material_type, real speed, real slip, boolean wheel)
{
	struct object_datum const *o = object_try_and_get(vehicle_index);
	struct s1v_contact *c = NULL;
	short material;
	long k, free_slot = NONE;

	if (!s1m.read)
		s1m_read();
	if (!o || o->object.type != _object_type_vehicle || !s1v_vehicle_of(o->definition_index))
		return;
	material = s1v_contact_material(object_index, material_index, material_type);
	for (k = 0; k < S1V_CONTACTS; k++)
	{
		struct s1v_contact *e = &s1v.contacts[k];

		if (!e->used)
		{
			if (free_slot == NONE)
				free_slot = k;
			continue;
		}
		/* (a vehicle's earlier update summed as its next begins) */
		if (e->vehicle == vehicle_index && e->tick != s1.ticks)
		{
			e->tick = s1.ticks;
			s1v_contact_settle(e);
			if (!e->used)
			{
				if (free_slot == NONE)
					free_slot = k;
				continue;
			}
		}
		if (e->vehicle == vehicle_index && e->material == material && e->wheel == wheel)
			c = e;
	}
	if (!c)
	{
		if (free_slot == NONE)
			return;
		c = &s1v.contacts[free_slot];
		memset(c, 0, sizeof(*c));
		c->used = TRUE;
		c->vehicle = vehicle_index;
		c->material = material;
		c->wheel = wheel;
		c->tick = s1.ticks;
		c->loop[0] = c->loop[1] = NONE;
	}
	c->point = *point;
	/* (impacts.cpp's rolling and sliding rule: a friction point's bounds - rolling while its speed is over 8 times its
	slip, whole at 7 wu/s -, or a body's own contact's - over 1.25 times, whole at 0.5) */
	if (speed > 0.05f && (slip < 0.001f || speed / slip > (wheel ? 8.0f : 1.25f)))
	{
		float top = wheel ? 7.0f : 0.5f;

		c->rolling++;
		c->rolling_volume += (MIN(speed, top) - 0.05f) / (top - 0.05f);
	}
	else if (slip > 0.05f)
	{
		c->grinding++;
		c->grinding_volume += (MIN(slip, 4.0f) - 0.05f) / (4.0f - 0.05f);
	}
}

/* the contacts of vehicles that touched nothing this update: summed as quiet */
static void s1v_contacts_update(void)
{
	long k;

	for (k = 0; k < S1V_CONTACTS; k++)
	{
		struct s1v_contact *c = &s1v.contacts[k];

		if (c->used && c->tick != s1.ticks && (s1.ticks < c->tick || s1.ticks - c->tick > 1))
		{
			c->tick = s1.ticks;
			if (!object_alive(c->vehicle))
				s1v_contact_end(c);
			else
				s1v_contact_settle(c);
		}
	}
}

/* (the level's start) the made vehicles whose stand-in's engine is another
vehicle's - the Banshee, Hornet, Chopper and Wraith are made from the
Ghost, the Mongoose from the Warthog -: the stand-in's looping sounds taken
off, the Halo 3 vehicle's own (its object's attachments, 0xBC: 0x20 each,
the tag 0, the primary scale's string id 0x18) played on each of its
objects here, by the scale function the stand-in's loop followed. Its
boost's loops are h2_vehicles.c's; the engine's pitch does not follow
(inferred) */
static void s1v_engines_read(void)
{
	/* (h2_vehicles.c's made vehicles: h2\vehicles\<name>) */
	static char const *const names[] =
	{
		"banshee", "hornet", "brute_chopper", "wraith", "mongoose", "mauler", "behemoth", "warthog", "warthog_gauss", "warthog_troop",
		"ghost", "scorpion", "shade", "plasma_cannon", "machinegun_turret", NULL
	};
	long i;

	s1v.engine_count = 0;
	for (i = 0; names[i] && s1v.engine_count < S1V_ENGINES; i++)
	{
		char made[64], *last;
		char const *name = made;
		long definition_index;
		struct object_definition *definition;
		struct s1v_engine *e;
		struct h3_cache_tag t;
		long k, attachments = 0, h3_tag;
		unsigned long at = 0;
		boolean other = FALSE;
		short function_index = NONE;

		snprintf(made, sizeof(made), "h2\\vehicles\\%s", names[i]);
		definition_index = tag_loaded('vehi', made);
		if (definition_index == NONE || !(definition = object_definition_get(definition_index)))
			continue;
		last = made + 12;
		for (k = 0; k < definition->object.attachments.count; k++)
		{
			struct object_attachment_definition const *a =
				TAG_BLOCK_GET_ELEMENT(&definition->object.attachments, k, struct object_attachment_definition);
			char const *loop_name = a->type.group_tag == LOOPING_SOUND_DEFINITION_TAG && a->type.index != NONE ? tag_get_name(a->type.index) : NULL;

			if (loop_name && !strstr(loop_name, last))
			{
				other = TRUE;
				if (function_index == NONE)
					function_index = (short)(a->primary_scale_function_reference - 1);
			}
		}
		if (!other || (h3_tag = s1m_vehicle_tag(definition_index)) == NONE || !h3_cache_tag_get(s1.cache, h3_tag, &t) || !t.address ||
			!h3_cache_block(s1.cache, t.address + S1V_OBJECT_ATTACHMENTS, 0x20, &attachments, &at))
		{
			continue;
		}
		e = &s1v.engines[s1v.engine_count];
		memset(e, 0, sizeof(*e));
		e->ce_definition = definition_index;
		e->function_index = function_index;
		for (k = 0; k < attachments && e->tag_count < S1V_ENGINE_LOOPS; k++)
		{
			unsigned long q = at + 0x20 * (unsigned long)k;
			long tag = h3_cache_reference(s1.cache, q);
			struct h3_cache_tag lt;
			char const *scale = field32(q + 0x18) ? h3_cache_string(s1.cache, field32(q + 0x18)) : "";
			char const *tag_name = h3_cache_tag_name(s1.cache, tag);

			if (tag == NONE || !h3_cache_tag_get(s1.cache, tag, &lt) || lt.group_tag != 'lsnd' || (scale && strstr(scale, "boost")) ||
				(tag_name && strstr(tag_name, "boost")))
			{
				continue;
			}
			e->tags[e->tag_count++] = tag;
			platform_log("h3 sound1: %s's engine: %s (scale %s)", name, h3_cache_tag_name(s1.cache, tag), scale && scale[0] ? scale : "none");
		}
		if (!e->tag_count)
			continue;
		/* (the stand-in's loops off: Halo 3's own play here) */
		for (k = 0; k < definition->object.attachments.count; k++)
		{
			struct object_attachment_definition *a =
				TAG_BLOCK_GET_ELEMENT(&definition->object.attachments, k, struct object_attachment_definition);
			char const *loop_name = a->type.group_tag == LOOPING_SOUND_DEFINITION_TAG && a->type.index != NONE ? tag_get_name(a->type.index) : NULL;

			if (loop_name && !strstr(loop_name, last))
			{
				platform_log("h3 sound1: %s: the stand-in's %s taken off (by function %d)", name, loop_name, (int)function_index);
				a->type.index = NONE;
			}
		}
		s1v.engine_count++;
	}
}

/* each made vehicle of those: its Halo 3 loops started when it is near,
stopped when it is gone or far, their gain by the stand-in's function */
static void s1v_engines_update(float dt)
{
	long k, n;
	struct object_iterator iterator;
	struct object_datum *o;

	if (!s1v.engine_count)
		return;
	/* (gone ones' loops stopped) */
	for (k = 0; k < S1V_VEHICLES; k++)
	{
		long object = s1v.engine_objects[k].object;

		if (!object || object == NONE)
			continue;
		if (!object_alive(object))
		{
			for (n = 0; n < S1V_ENGINE_LOOPS; n++)
			{
				long loop = s1v.engine_objects[k].loops[n];

				if (loop != NONE && s1.loops[loop].used && s1.loops[loop].owner == 6 && s1.loops[loop].owner_index == object)
					loop_stop(loop, FALSE);
			}
			s1v.engine_objects[k].object = NONE;
			continue;
		}
		/* (the gain each update, by its function) */
		{
			struct s1v_engine const *e = &s1v.engines[s1v.engine_objects[k].engine];
			real value = 1.0f;

			if (e->function_index >= 0 && !object_get_function_value(object, e->function_index, &value))
				value = 1.0f;
			for (n = 0; n < S1V_ENGINE_LOOPS; n++)
			{
				long loop = s1v.engine_objects[k].loops[n];

				if (loop != NONE && s1.loops[loop].used && s1.loops[loop].owner == 6 && s1.loops[loop].owner_index == object)
					s1.loops[loop].scale_gain = s1v_scale_gain(loop, value);
			}
		}
	}
	if ((s1v.engines_timer -= dt) > 0.0f)
		return;
	s1v.engines_timer = 0.25f;
	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while ((o = object_iterator_next(&iterator)) != NULL)
	{
		long object = iterator.index, engine = NONE, slot = NONE;

		for (k = 0; k < s1v.engine_count && engine == NONE; k++)
		{
			if (s1v.engines[k].ce_definition == o->definition_index)
				engine = k;
		}
		if (engine == NONE)
			continue;
		for (k = 0; k < S1V_VEHICLES; k++)
		{
			if (s1v.engine_objects[k].object == object)
				break;
			if (slot == NONE && (!s1v.engine_objects[k].object || s1v.engine_objects[k].object == NONE))
				slot = k;
		}
		if (k < S1V_VEHICLES || slot == NONE)
			continue;
		s1v.engine_objects[slot].object = object;
		s1v.engine_objects[slot].engine = engine;
		for (n = 0; n < S1V_ENGINE_LOOPS; n++)
		{
			real_point3d zero = { 0.0f, 0.0f, 0.0f };

			s1v.engine_objects[slot].loops[n] = n < s1v.engines[engine].tag_count ?
				loop_start(s1v.engines[engine].tags[n], TRUE, object, &zero, 0.0f, 6, object) : NONE;
		}
	}
}

/* a made particle's Halo 3 prt3 (h2_effects.c names it h2\particles\<the
prt3's last name part> <n>): the first prt3 of that name with collision
attachments, NONE none */
static long s1v_particle_prt3(long definition_index)
{
	char const *name = tag_get_name(definition_index), *space;
	char short_name[64];
	long k, i;

	for (k = 0; k < s1v.particle_count; k++)
	{
		if (s1v.particles[k].ce_definition == definition_index)
			return s1v.particles[k].prt3;
	}
	if (s1v.particle_count >= S1V_PARTICLES)
		return NONE;
	k = s1v.particle_count++;
	s1v.particles[k].ce_definition = definition_index;
	s1v.particles[k].prt3 = NONE;
	if (!name || strncmp(name, "h2\\particles\\", 13) || !(space = strrchr(name, ' ')) || space - (name + 13) >= (long)sizeof(short_name))
		return NONE;
	memcpy(short_name, name + 13, (size_t)(space - (name + 13)));
	short_name[space - (name + 13)] = 0;
	for (i = 0; i < s1.tag_count; i++)
	{
		struct h3_cache_tag t;
		char const *tag_name, *last;
		long count = 0;
		unsigned long at = 0;

		if (!h3_cache_tag_get(s1.cache, i, &t) || t.group_tag != 'prt3' || !t.address || !(tag_name = h3_cache_tag_name(s1.cache, i)))
			continue;
		last = strrchr(tag_name, '\\');
		if (strcmp(last ? last + 1 : tag_name, short_name) || !h3_cache_block(s1.cache, t.address + 4, 0x14, &count, &at) || count < 1)
			continue;
		s1v.particles[k].prt3 = i;
		break;
	}
	if (s1_log(1))
		platform_log("h3 sound1: particle %s: %s", name, s1v.particles[k].prt3 != NONE ? h3_cache_tag_name(s1.cache, s1v.particles[k].prt3) :
			"no Halo 3 particle with collision attachments");
	return s1v.particles[k].prt3;
}

/* (particles.c) a particle hitting the structure */
static void h3_sound1_particle_collision_locked(long definition_index, long particle_index, real_point3d const *point,
	real_vector3d const *normal, real_vector3d const *velocity, short material_type)
{
	long prt3, count = 0, k;
	unsigned long at = 0, flags;
	struct h3_cache_tag t;
	float intensity;
	short target = NONE;

	if (!s1m.read)
		s1m_read();
	/* (its first collision only) */
	for (k = 0; k < S1V_PARTICLE_SEEN; k++)
	{
		if (s1v.particle_seen[k] == particle_index)
			return;
	}
	if ((prt3 = s1v_particle_prt3(definition_index)) == NONE || !h3_cache_tag_get(s1.cache, prt3, &t) || !t.address)
		return;
	flags = field32(t.address);
	/* (prt3 flag 7: it has collision attachments) */
	if (!(flags & (1UL << 7)) || !h3_cache_block(s1.cache, t.address + 4, 0x14, &count, &at))
		return;
	s1v.particle_seen[s1v.particle_seen_next] = particle_index;
	s1v.particle_seen_next = (s1v.particle_seen_next + 1) % S1V_PARTICLE_SEEN;
	intensity = PIN(magnitude3d(velocity) * (float)TICKS_PER_SECOND - 0.5f, 0.0f, 1.0f);
	for (k = 0; k < count; k++)
	{
		unsigned long e = at + 0x14 * (unsigned long)k;
		long tag = h3_cache_reference(s1.cache, e);
		struct h3_cache_tag at_tag;

		if (field8(e + 0x10) != 1 || tag == NONE || !h3_cache_tag_get(s1.cache, tag, &at_tag))
			continue;
		if (at_tag.group_tag == 'foot')
		{
			if (target == NONE)
				target = s1v_surface_under(NONE, point, normal, material_type);
			if (s1m_play("particle", tag, NONE, target, 10, (flags & (1UL << 4)) ? 0 : NONE, point, intensity))
				s1v.particle_sounds++;
		}
		else if (at_tag.group_tag == 'snd!' && s1m_near(point, 10))
		{
			long sound = sound_get(tag);
			struct s1_play p;

			if (sound == NONE)
				continue;
			sound_preload(sound);
			play_defaults(&p, sound);
			p.three_d = TRUE;
			p.point = *point;
			if (play(&p) != NONE)
				s1v.particle_sounds++;
		}
	}
}

/* ---------- private code: the HUD's sounds, the listener under water

The HUD's sounds (Halo 3's interface/chud/chud.cpp chud_play_sound and
c_chud_update_user_data::get_sound_flags; summers-aaron/halo-3 fd0106503):
the HUD globals (chgd) hold a row a biped's HUD (0x1C8 each, the Spartan's
first, the Elite's second), each with up to 8 sounds (0x80), a sound or a
looping sound latched to states (see s1h_read for what of them arrives here).
The states of the player's shield: 1 recharging, 2 hit, 4 low (under a
quarter, not empty), 8 empty - this engine's unit HUD works out the same four
(hud_unit.c), given here. A sound plays once when one of its states comes
on; a looping sound plays while one is on. Halo 3 sets no state for the
body's health: nothing plays for it. Its other states (16 up: a weapon's
lock, ready and overheat, the game types' roles) are not told here.

Under water (sound/game_sound.cpp's listener update, the same source): when
the listener's camera goes under, the globals' default acoustics (sgp!)
play their enter sound (0x28), their background looping sound (0x10, its
gain 0x24) while under, and their exit sound (0x38) coming out - with one
local player only. Their reverb (0) is not played here */

enum
{
	S1H_SOUNDS = 8,
	S1H_SKINS = 2,
};

static struct
{
	boolean read;
	long skins;
	long counts[S1H_SKINS];
	struct
	{
		long tag;
		boolean looping;
		unsigned long mask;
		float scale;
	} sounds[S1H_SKINS][S1H_SOUNDS];
	int skin;
	long loops[S1H_SOUNDS];
	unsigned short on;
	float told;                 /* (s1.seconds of the HUD's last word) */
	boolean water;              /* (the files have default acoustics) */
	long water_background, water_enter, water_exit;
	float water_background_gain;
	boolean underwater;
	long water_loop;
	unsigned long played, water_played;
} s1h;

static void s1h_forget(void)
{
	long k;

	if (s1h.read && s1.map[0])
		platform_log("h3 sound1: %s: %lu HUD sounds, %lu water sounds played", s1.map, s1h.played, s1h.water_played);
	memset(&s1h, 0, sizeof(s1h));
	for (k = 0; k < S1H_SOUNDS; k++)
		s1h.loops[k] = NONE;
	s1h.water_loop = NONE;
}

static void s1h_read(void)
{
	long tag = tag_index_of('chgd', NULL), count = 0, k, i;
	unsigned long at = 0;
	struct h3_cache_tag t;

	s1h_forget();
	s1h.read = TRUE;
	/* (a row's sounds, 0x80: read here in MCC's layout - 0x14 each, the states
	first - as the Xbox 360 map's tags are handed over; the 360's own entry
	holds the sound and the Elite's beside the states, which that layout has
	no place for, so the references do not arrive. STAND-IN until they do: an
	entry's sound is the level's tag of the name the retail files give that
	state, the Elite's HUD its "dervish" one, at the whole scale) */
	if (tag != NONE && h3_cache_tag_get(s1.cache, tag, &t) && t.address && h3_cache_block(s1.cache, t.address, 0x1C8, &count, &at))
	{
		static struct
		{
			unsigned long state;
			unsigned long group;
			char const *names[S1H_SKINS];
		} const stand_ins[] =
		{
			{ 2, 'snd!', { "sound\\game_sfx\\ui\\shield_hit", "sound\\game_sfx\\ui\\shield_hit" } },
			{ 1, 'lsnd', { "sound\\game_sfx\\ui\\shield_charge\\shield_charge", "sound\\game_sfx\\ui\\shield_charge_dervish\\shield_charge_dervish" } },
			{ 4, 'lsnd', { "sound\\game_sfx\\ui\\shield_low\\shield_low", "sound\\game_sfx\\ui\\shield_low_dervish\\shield_low_dervish" } },
			{ 8, 'lsnd', { "sound\\game_sfx\\ui\\shield_depleted\\shield_depleted", "sound\\game_sfx\\ui\\shield_depleted_dervish\\shield_depleted_dervish" } },
		};

		for (k = 0; k < count && k < S1H_SKINS; k++)
		{
			long sounds = 0;
			unsigned long sound_at = 0;

			s1h.skins = k + 1;
			if (!h3_cache_block(s1.cache, at + 0x1C8 * (unsigned long)k + 0x80, 0x14, &sounds, &sound_at))
				continue;
			for (i = 0; i < sounds && i < S1H_SOUNDS; i++)
			{
				unsigned long mask = field32(sound_at + 0x14 * (unsigned long)i);
				long n, sound = NONE;

				for (n = 0; n < (long)NUMBEROF(stand_ins) && sound == NONE; n++)
				{
					if (stand_ins[n].state == mask)
						sound = h3_cache_find_tag(s1.cache, stand_ins[n].group, stand_ins[n].names[k]);
				}
				s1h.sounds[k][i].tag = sound;
				s1h.sounds[k][i].mask = mask;
				s1h.sounds[k][i].scale = 1.0f;
				if (sound != NONE)
				{
					struct h3_cache_tag st;

					s1h.sounds[k][i].looping = h3_cache_tag_get(s1.cache, sound, &st) && st.group_tag == 'lsnd';
					if (!s1h.sounds[k][i].looping)
						sound_preload(sound_get(sound));
				}
				platform_log("h3 sound1: HUD %ld sound %ld: states %lx: %s", k, i, mask,
					sound != NONE ? h3_cache_tag_name(s1.cache, sound) : "none known here");
			}
			s1h.counts[k] = MIN(sounds, S1H_SOUNDS);
		}
	}
	s1h.water_background = s1h.water_enter = s1h.water_exit = NONE;
	/* (the default acoustics: the level's one tag of its group, the one the
	globals' sound globals name; used only when its references are of the
	groups they should be) */
	{
		long acoustics = tag_index_of('sgp!', NULL);

		if (acoustics != NONE && h3_cache_tag_get(s1.cache, acoustics, &t) && t.address)
		{
			struct h3_cache_tag rt;
			long background = h3_cache_reference(s1.cache, t.address + 0x10), enter = h3_cache_reference(s1.cache, t.address + 0x28);
			long leave = h3_cache_reference(s1.cache, t.address + 0x38);

			if (background != NONE && !(h3_cache_tag_get(s1.cache, background, &rt) && rt.group_tag == 'lsnd'))
				background = NONE;
			if (enter != NONE && !(h3_cache_tag_get(s1.cache, enter, &rt) && rt.group_tag == 'snd!'))
				enter = NONE;
			if (leave != NONE && !(h3_cache_tag_get(s1.cache, leave, &rt) && rt.group_tag == 'snd!'))
				leave = NONE;
			s1h.water = enter != NONE || leave != NONE || background != NONE;
			s1h.water_background = background;
			s1h.water_background_gain = fieldf(t.address + 0x24);
			if (s1h.water_background_gain < -60.0f || s1h.water_background_gain > 12.0f)
				s1h.water_background_gain = 0.0f;
			s1h.water_enter = enter;
			s1h.water_exit = leave;
			if (enter != NONE)
				sound_preload(sound_get(enter));
			if (leave != NONE)
				sound_preload(sound_get(leave));
			platform_log("h3 sound1: under water: %s: enter %s, exit %s, background %s at %.1f dB", h3_cache_tag_name(s1.cache, acoustics),
				enter != NONE ? h3_cache_tag_name(s1.cache, enter) : "none", leave != NONE ? h3_cache_tag_name(s1.cache, leave) : "none",
				background != NONE ? h3_cache_tag_name(s1.cache, background) : "none", s1h.water_background_gain);
		}
	}
}

static boolean s1h_loop_playing(long loop, short owner, long owner_index)
{
	return loop != NONE && s1.loops[loop].used && s1.loops[loop].owner == owner && s1.loops[loop].owner_index == owner_index &&
		!s1.loops[loop].stopping;
}

/* the HUD's sounds for the states on now; FALSE when the files tell none
(the engine's own HUD sounds then) */
static boolean h3_sound1_hud_sounds_locked(long unit_index, unsigned long states)
{
	int skin;
	long i;

	if (!s1.active)
		return FALSE;
	if (!s1h.read)
		s1h_read();
	if (s1h.skins < 1)
		return FALSE;
	if (!s1m.read)
		s1m_read();
	skin = s1m_player_biped(unit_index) == 1 && s1h.skins > 1 ? 1 : 0;
	/* (another biped's HUD: the last one's sounds end) */
	if (skin != s1h.skin && s1h.on)
		h3_sound1_hud_sounds_locked(NONE, 0);
	if (unit_index != NONE)
		s1h.skin = skin;
	else
		skin = s1h.skin;
	s1h.told = s1.seconds;
	states &= 0xF;
	for (i = 0; i < s1h.counts[skin]; i++)
	{
		long tag = s1h.sounds[skin][i].tag;

		if (tag != NONE && (s1h.sounds[skin][i].mask & states) != 0)
		{
			if (s1h.sounds[skin][i].looping)
			{
				if (!s1h_loop_playing(s1h.loops[i], 8, i))
				{
					s1h.loops[i] = loop_start(tag, FALSE, NONE, NULL, 0.0f, 8, i);
					if (s1h.loops[i] != NONE)
					{
						s1.loops[s1h.loops[i]].scale_gain = s1v_scale_gain(s1h.loops[i], s1h.sounds[skin][i].scale);
						s1h.played++;
					}
				}
			}
			else if (!(s1h.on & (1U << i)))
			{
				struct s1_play p;

				play_defaults(&p, sound_get(tag));
				p.scale = PIN(s1h.sounds[skin][i].scale, 0.0f, 1.0f);
				if (play(&p) != NONE)
					s1h.played++;
				if (s1_log(1))
					platform_log("h3 sound1: HUD sound %s (states %lx) tick %ld", h3_cache_tag_name(s1.cache, tag), states, s1.ticks);
			}
			s1h.on |= (unsigned short)(1U << i);
		}
		else
		{
			if (s1h_loop_playing(s1h.loops[i], 8, i))
				loop_stop(s1h.loops[i], FALSE);
			s1h.loops[i] = NONE;
			s1h.on &= (unsigned short)~(1U << i);
		}
	}
	return TRUE;
}

/* (every update) the HUD's sounds ended when the HUD stopped telling its
states (no unit: dead, a cutscene); the listener going under water and
coming out */
static void s1h_update(void)
{
	struct observer_result const *camera = observer_get_camera(0);
	boolean underwater;

	if (!s1h.read)
		s1h_read();
	if (s1h.on && s1.seconds - s1h.told > 0.5f)
		h3_sound1_hud_sounds_locked(NONE, 0);
	if (!s1h.water)
		return;
	underwater = local_player_count() <= 1 && camera && camera->location.cluster_index != NONE &&
		scenario_location_underwater(&camera->location, &camera->position, NULL);
	if (underwater == s1h.underwater)
		return;
	s1h.underwater = underwater;
	{
		long tag = underwater ? s1h.water_enter : s1h.water_exit;
		struct s1_play p;

		if (tag != NONE && sound_get(tag) != NONE)
		{
			play_defaults(&p, sound_get(tag));
			if (play(&p) != NONE)
				s1h.water_played++;
		}
		if (s1_log(1))
			platform_log("h3 sound1: the listener %s water: %s tick %ld", underwater ? "under" : "out of",
				tag != NONE ? h3_cache_tag_name(s1.cache, tag) : "no sound", s1.ticks);
	}
	if (underwater)
	{
		if (s1h.water_background != NONE && !s1h_loop_playing(s1h.water_loop, 9, 0))
			s1h.water_loop = loop_start(s1h.water_background, FALSE, NONE, NULL, s1h.water_background_gain, 9, 0);
	}
	else
	{
		if (s1h_loop_playing(s1h.water_loop, 9, 0))
			loop_stop(s1h.water_loop, FALSE);
		s1h.water_loop = NONE;
	}
}

/* ---------- public code: the engine's sounds */

/* the kit's sounds of the events Halo 3 plays from its material effects
here (h3_sound1_footstep, _item_landed, _projectile_hit): its footsteps
(when the players' bipeds' material effects are read), its weapons' drops
and its material effects' impacts - kept silent, the original's own play */
static boolean kit_sound_silent(char const *name)
{
	static char const *const prefixes[] =
	{
		"sound\\sfx\\impulse\\weapon_drops\\",
		"sound\\sfx\\impulse\\material_effects\\",
		"sound\\sfx\\impulse\\impacts\\",
		"sound\\sfx\\impulse\\melee\\",
		/* (the kit's flashlight click is of the weapons' idle class: the weapon in hand's pose sound played for it. Halo 3's
		own click is not found here yet: none plays) */
		"sound\\sfx\\weapons\\assault rifle\\flashlight",
		/* (a casing landing: its Halo 3 particle's collision sounds play, h3_sound1_particle_collision) */
		"sound\\sfx\\impulse\\shellcasings\\",
		/* (the stand-in bolt's hit, a vehicle's gun's: its Halo 3 gun's projectile's material effects play, h3_sound1_projectile_hit) */
		"sound\\sfx\\weapons\\plasma rifle\\plasmahit",
		/* (the kit's announcer: h3_hud_messages.c and h3_medals.c tell Halo 3's own lines) */
		"sound\\dialog\\multiplayer1\\",
		NULL
	};
	long k;

	if (!s1m.read)
		s1m_read();
	if (!strncmp(name, "sound\\sfx\\impulse\\footsteps\\", strlen("sound\\sfx\\impulse\\footsteps\\")))
		return s1m.biped_foot[0] != NONE;
	for (k = 0; prefixes[k]; k++)
	{
		if (!strncmp(name, prefixes[k], strlen(prefixes[k])))
			return TRUE;
	}
	return FALSE;
}

static long route_of_ce(long definition_index)
{
	long k;
	char const *name;

	definition_index = (long)(definition_index & 0xFFFF);
	if (!s1_route_of_ce || definition_index >= s1_route_ce_count)
	{
		long count = definition_index + 1024, i;
		long *grown = realloc(s1_route_of_ce, (size_t)count * sizeof(long));

		if (!grown)
			return NONE;
		for (i = s1_route_of_ce ? s1_route_ce_count : 0; i < count; i++)
			grown[i] = -2;
		s1_route_of_ce = grown;
		s1_route_ce_count = count;
	}
	if (s1_route_of_ce[definition_index] != -2)
		return s1_route_of_ce[definition_index];
	s1_route_of_ce[definition_index] = NONE;
	name = tag_get_name(definition_index);
	/* (a footstep where the bipeds' material effects play: silent, the table's rows for it not used - both played before) */
	if (name && !strncmp(name, "sound\\sfx\\impulse\\footsteps\\", strlen("sound\\sfx\\impulse\\footsteps\\")) && kit_sound_silent(name))
		return s1_route_of_ce[definition_index] = S1_SILENT;
	for (k = 0; name && s1_routes[k].ce; k++)
	{
		if (!strcmp(name, s1_routes[k].ce))
		{
			s1_route_of_ce[definition_index] = sound_named(s1_routes[k].h3);
			sound_preload(s1_route_of_ce[definition_index]);
			break;
		}
	}
	if (name && s1_route_of_ce[definition_index] == NONE)
		s1_route_of_ce[definition_index] = kit_sound_silent(name) ? S1_SILENT : footstep_route(name);
	return s1_route_of_ce[definition_index];
}

/* a Custom Edition footstep of the player's kit -
sound\sfx\impulse\footsteps\cyborg\<material>\<gait> - not in the table:
Chief's own of that material and gait where the map has them
(characters\footsteps\chief\<material>\<gait>: the material's name, else
its alias; the gait's name, else its alias). Played at the tag's own level
(-8.5 .. -23.5 dB measured, with a random part). STAND-IN routing by name, used
only where the players' bipeds' material effects are not read (the
footsteps then come from h3_sound1_footstep), inferred */
static long footstep_route(char const *name)
{
	static char const *const materials[][2] =
	{
		{ "wood", "organic_wood" }, { "tree", "organic_wood" }, { "stone", "concrete_h3" }, { "cement", "concrete_h3" },
		{ "grtcement", "concrete_h3" }, { "leaves", "underbrush" }, { "water", "water_multilayer" }, { "metal", "ductwork" },
		{ "metal hollow", "ductwork" }, { "metal thin", "grating" }, { "metal thick", "grating" }, { "sand", "dirt" }, { NULL, NULL }
	};
	static char const *const gaits[][2] =
	{
		{ "shuffle", "shuf" }, { "shuf", "shuffle" }, { "walk", "run" }, { "jump", "jump_land" }, { "land", "jump_land" },
		{ "land_hard", "land" }, { NULL, NULL }
	};
	char const *prefix = "sound\\sfx\\impulse\\footsteps\\cyborg\\";
	char material[64], gait[64], path[200];
	char const *at, *slash;
	long m, g, sound = NONE;

	if (strncmp(name, prefix, strlen(prefix)))
		return NONE;
	at = name + strlen(prefix);
	if (!(slash = strchr(at, '\\')) || slash - at >= (long)sizeof(material) || strchr(slash + 1, '\\'))
		return NONE;
	memcpy(material, at, (size_t)(slash - at));
	material[slash - at] = 0;
	snprintf(gait, sizeof(gait), "%s", slash + 1);
	for (m = -1; m < 0 || materials[m][0]; m++)
	{
		char const *mat = m < 0 ? material : materials[m][1];

		if (m >= 0 && strcmp(materials[m][0], material))
			continue;
		for (g = -1; g < 0 || gaits[g][0]; g++)
		{
			char const *step = g < 0 ? gait : gaits[g][1];

			if (g >= 0 && strcmp(gaits[g][0], gait))
				continue;
			snprintf(path, sizeof(path), "characters\\footsteps\\chief\\%s\\%s", mat, step);
			if ((sound = sound_named(path)) != NONE)
				break;
		}
		if (sound != NONE)
			break;
	}
	if (s1_log(1))
		platform_log("h3 sound1: footstep %s: %s", name, sound != NONE ? h3_cache_tag_name(s1.cache, s1.sounds[sound].tag) : "none here (the kit's)");
	sound_preload(sound);
	return sound;
}

/* (the engine's sound_source: sound_manager.c's, the fields read here) */
struct s1_ce_source
{
	short spatialization_mode;
	short pad_2;
	real scale;
	real gain;
	struct sound_location location;
};

static boolean h3_sound1_ce_impulse_locked(long definition_index, struct sound_source const *source_in, long source_identifier)
{
	struct s1_ce_source const *source = (struct s1_ce_source const *)source_in;
	struct sound_definition const *definition;
	struct s1_play p;
	long sound = NONE, weapon_object = NONE;
	struct s1_weapon *w = NULL;

	if (!s1.active || definition_index == NONE || !(definition = (struct sound_definition const *)tag_get(SOUND_DEFINITION_TAG, definition_index)))
		return FALSE;
	s1.ce_seen++;
	/* (a player's death: the kit's Chief's lines - violent, quiet - are the
	dying player's Halo 3 biped's own, dialog\combat\<masterchief|elite_mp>\dth
	and dth_slnt; STAND-IN by name: this engine's death does not go through
	Halo 3's dialogue) */
	{
		char const *name = tag_get_name(definition_index);
		int quiet = name && !strcmp(name, "sound\\dialog\\chief\\deathquiet") ? 1 :
			name && !strcmp(name, "sound\\dialog\\chief\\deathviolent") ? 0 : -1;

		if (quiet >= 0)
		{
			int which = source_identifier != NONE ? s1m_player_biped(source_identifier) : 0;
			long line;

			if (!s1m.read)
				s1m_read();
			line = s1m.biped_dialog[which < 0 ? 0 : which][quiet];
			s1.ce_silenced++;
			if (line != NONE && sound_decodable(line))
			{
				play_defaults(&p, line);
				p.three_d = source->spatialization_mode != 0;
				p.object = source_identifier != NONE && object_alive(source_identifier) ? source_identifier : NONE;
				p.point = source->location.position;
				play(&p);
			}
			return TRUE;
		}
	}
	/* (the flag readied: the kit's sound is Halo 3's Elite's own,
	characters\elite\flag_ready, for an Elite holding it; a Spartan's map has
	no flag sound of its own: silent. STAND-IN by name: this engine plays it
	from the kit flag's animation, not the holder's) */
	{
		char const *name = tag_get_name(definition_index);

		if (name && !strcmp(name, "sound\\sfx\\weapons\\weapon_anims\\flag_ready"))
		{
			struct object_datum const *holder = source_identifier != NONE ? object_try_and_get(source_identifier) : NULL;
			long line = NONE;

			if (holder && holder->object.type != _object_type_biped && holder->object.parent_object_index != NONE)
				holder = object_try_and_get(holder->object.parent_object_index);
			if (!s1m.read)
				s1m_read();
			if (holder && holder->definition_index == s1m.ce_elite)
				line = sound_named("characters\\elite\\flag_ready");
			s1.ce_silenced++;
			if (line != NONE && sound_decodable(line))
			{
				play_defaults(&p, line);
				p.three_d = TRUE;
				p.object = source_identifier;
				p.point = source->location.position;
				play(&p);
			}
			return TRUE;
		}
	}
	/* (the engine's splash as its listener goes under water and comes out -
	its globals' first two sounds -: Halo 3's default acoustics play their own, s1h_update) */
	if (s1h.water)
	{
		struct game_globals *globals = scenario_get_game_globals();
		long k;

		for (k = 0; globals && k < 2 && k < globals->sounds.count; k++)
		{
			if (TAG_BLOCK_GET_ELEMENT(&globals->sounds, k, struct tag_reference)->index == definition_index)
			{
				s1.ce_silenced++;
				return TRUE;
			}
		}
	}
	sound = route_of_ce(definition_index);
	if (sound == S1_SILENT)
	{
		if (s1_log(2))
			platform_log("h3 sound1: engine sound %s (class %d) kept silent: Halo 3's material effects play", tag_get_name(definition_index),
				(int)definition->sound_class);
		s1.ce_silenced++;
		return TRUE;
	}
	/* (a weapon's sound: classes 4-10 - fire .. idle - from a weapon or the
	unit holding it; the impacts 13-15 only from the weapon itself: a unit's
	body hitting something is not its weapon's) */
	if (sound == NONE && source_identifier != NONE && definition->sound_class >= 4 && definition->sound_class <= 15)
	{
		struct object_datum const *source_object = object_try_and_get(source_identifier);

		if (definition->sound_class <= 10 || (source_object && source_object->object.type == _object_type_weapon))
			w = weapon_of_object(source_identifier, &weapon_object);
	}
	if (s1_log(2))
		platform_log("h3 sound1: engine sound %s (class %d) object %lx%s%s tick %ld", tag_get_name(definition_index), (int)definition->sound_class,
			(unsigned long)source_identifier, w ? " weapon " : "", w ? w->name : "", s1.ticks);
	if (w)
	{
		struct s1_weapon_sound const *ws = weapon_sound_of_class(w, (unsigned char)definition->sound_class);

		/* (the engine's sound kept only where none of the weapon's plays for
		it: a class it has no sound of, or none that decodes) */
		if (!weapon_plays_class(w, (unsigned char)definition->sound_class, ws))
			return FALSE;
		s1.ce_silenced++;
		/* (a round's fire and the empty click: h3_sound1_weapon_round's, from
		the weapon itself; the reload: h3_sound1_unit_event's) */
		if (definition->sound_class == 4 || definition->sound_class == 6 || definition->sound_class == 7)
			return TRUE;
		if (ws->looping)
		{
			/* (a charge's looping sound, until the shot) */
			if (w->charge_loop == NONE || !s1.loops[w->charge_loop].used)
			{
				w->charge_loop = loop_start(ws->tag, TRUE, weapon_object, NULL, 0.0f, 3, (long)(w - s1.weapons));
				w->charge_object = weapon_object;
				w->charge_started = (long)(s1.seconds * 1000.0f);
			}
			return TRUE;
		}
		sound = sound_get(ws->tag);
		play_defaults(&p, sound);
		p.three_d = TRUE;
		p.object = weapon_object;
		object_get_origin(weapon_object, &p.point);
		play(&p);
		return TRUE;
	}
	if (sound == NONE || !sound_decodable(sound))
		return FALSE;
	s1.ce_silenced++;
	play_defaults(&p, sound);
	p.scale = source->scale >= 0.0f && source->scale <= 1.0f ? source->scale : 1.0f;
	if (source->spatialization_mode != 0)
	{
		p.three_d = TRUE;
		p.object = source_identifier;
		p.point = source->location.position;
		if (p.object != NONE && !object_alive(p.object))
			p.object = NONE;
	}
	play(&p);
	/* (an explosion's far layer. Placed with its near sound's distance
	law - the near one's minimum distance, not its own 45 -: the original game's far frag
	(42 wu) then 10 dB under the near one (12.6 wu) as retail, the first version's 6 dB
	loud with the far layer whole inside its own minimum; inferred.
	HALO_H3_SOUND1_FAR_OWN=1: its own distances, as the first version) */
	if (p.three_d && s1.sounds[sound].lod_far != NONE && sound_get(s1.sounds[sound].lod_far) != NONE)
	{
		long far;

		play_defaults(&p, sound_get(s1.sounds[sound].lod_far));
		p.three_d = TRUE;
		p.point = source->location.position;
		far = play(&p);
		if (far != NONE && !s1_test_switch("HALO_H3_SOUND1_FAR_OWN"))
			s1.voices[far].distance[0] = s1.sounds[sound].distance[0];
	}
	return TRUE;
}

static void h3_sound1_weapon_round_locked(long weapon_index, short trigger_index, short kind)
{
	long weapon_object = NONE, k;
	struct s1_weapon *w;
	struct s1_play p;

	boolean own_barrel = FALSE;

	if (!s1.active || !(w = weapon_of_object(weapon_index, &weapon_object)))
		return;
	/* (a vehicle's gun of several barrels - the Banshee's bolts and its bomb -:
	a trigger's round plays that barrel's sounds, this engine's trigger the
	barrel's place; a hand weapon's rounds play as before) */
	if (w->vehicle_definition != NONE)
	{
		for (k = 0; k < w->count && !own_barrel; k++)
			own_barrel = w->sounds[k].barrel == trigger_index && w->sounds[k].source == (kind == 2 ? 1 : 0);
	}
	if (kind == 0)
	{
		struct s1_weapon_sound const *fire_loop = weapon_loop_sound(w, FALSE);

		/* (the shot ends a charge) */
		weapon_charge_stop(w);
		w->last_round_tick = s1.ticks;
		/* (a fire that is a looping sound: kept going while rounds come - stopped in h3_sound1_update) */
		if (fire_loop)
		{
			if (w->fire_loop == NONE || !s1.loops[w->fire_loop].used || s1.loops[w->fire_loop].stopping)
			{
				w->fire_loop = loop_start(fire_loop->tag, TRUE, weapon_object, NULL, 0.0f, 3, (long)(w - s1.weapons));
				w->fire_loop_object = weapon_object;
			}
			return;
		}
		/* (a firing effect of several shots - the battle rifle's burst - once in that many rounds) */
		if (w->shots_per_effect > 1 && (w->rounds++ % w->shots_per_effect) != 0)
			return;
	}
	for (k = 0; k < w->count; k++)
	{
		struct s1_weapon_sound const *ws = &w->sounds[k];
		long sound, n;

		/* (a round: its firing effect's sounds, the fire and its far layer; a
		round with none loaded: its empty effect's click) */
		if (ws->looping || !(kind == 0 ? ws->source == 0 && (ws->sound_class == 4 || ws->sound_class == 9 || ws->sound_class == 15) :
				kind == 2 ? ws->source == 1 : FALSE))
		{
			continue;
		}
		if (own_barrel && ws->barrel != trigger_index)
			continue;
		if ((sound = sound_get(ws->tag)) == NONE)
			continue;
		/* (a burst's sound - the battle rifle's fire_burst_h3, 3.2 s: one take holds the burst - not started again by
		the burst's next rounds: a fire sound over 1.5 s long is not restarted within 10 updates; inferred) */
		if (s1.sounds[sound].longest > 1.5f)
		{
			boolean recent = FALSE;

			for (n = 0; n < S1_VOICES && !recent; n++)
			{
				struct s1_voice const *v = &s1.voices[n];

				recent = v->used && v->sound == sound && v->object == weapon_object && s1.ticks - v->started_tick < 10;
			}
			if (recent)
				continue;
		}
		/* (a round's sound cut 7 updates after it starts once another follows: at most 3 overlap) */
		for (n = 0; n < S1_VOICES; n++)
		{
			struct s1_voice *v = &s1.voices[n];

			if (v->used && v->role == _role_impulse && v->sound == sound && v->object == weapon_object && s1.ticks - v->started_tick >= 6)
				voice_stop(n, 0.02f);
		}
		play_defaults(&p, sound);
		p.three_d = TRUE;
		p.object = weapon_object;
		object_get_origin(weapon_object, &p.point);
		play(&p);
	}
}

/* (weapons.c's reload, units.c's melee, HALO2 hooks) a Halo 3 weapon's own
sound of a class (6 reload, 11 melee) for an object: a weapon, or a unit's
weapon in hand. A weapon with several of the class: the first its
first-person animations name (inferred: which reload/melee take of a
weapon plays - the empty or the full reload, the left or right of a dual
pair - was not measured) */
static void h3_sound1_unit_event_locked(long object_index, short sound_class)
{
	long weapon_object = NONE;
	struct s1_weapon *w;
	struct s1_weapon_sound const *ws;
	struct s1_play p;
	long k, count = 0, pick = NONE;

	if (!s1.active || !(w = weapon_of_object(object_index, &weapon_object)))
		return;
	/* (a charge: its looping sound, until the shot) */
	if (sound_class == 8)
	{
		ws = weapon_loop_sound(w, TRUE);
		if (ws && (w->charge_loop == NONE || !s1.loops[w->charge_loop].used))
		{
			w->charge_loop = loop_start(ws->tag, TRUE, weapon_object, NULL, 0.0f, 3, (long)(w - s1.weapons));
			w->charge_object = weapon_object;
			w->charge_started = (long)(s1.seconds * 1000.0f);
		}
		return;
	}
	for (k = 0; k < w->count; k++)
	{
		if (w->sounds[k].sound_class == (unsigned char)sound_class && !w->sounds[k].looping)
		{
			/* (melee: one of its takes at random) */
			if (sound_class == 11 ? (s1_random() % (unsigned long)(++count)) == 0 : pick == NONE)
				pick = k;
		}
	}
	if (pick == NONE)
		return;
	ws = &w->sounds[pick];
	/* (one swing heard once: the player's melee and the unit's both report it) */
	for (k = 0; k < S1_VOICES; k++)
	{
		struct s1_voice const *v = &s1.voices[k];

		if (v->used && v->object == weapon_object && v->sound_class == (unsigned char)sound_class && s1.ticks - v->started_tick < 5)
			return;
	}
	play_defaults(&p, sound_get(ws->tag));
	p.three_d = TRUE;
	p.object = weapon_object;
	object_get_origin(weapon_object, &p.point);
	play(&p);
}

/* ---------- public code: the scripts */

static char const *const s1_script_functions[] =
{
	"sound_impulse_start", "sound_impulse_start_effect", "sound_impulse_start_with_subtitle", "sound_impulse_trigger",
	"sound_impulse_start_3d", "sound_looping_start", "sound_looping_stop", "sound_looping_stop_immediately",
	"sound_looping_set_alternate", "sound_class_set_gain", "ai_play_line", "ai_play_line_at_player", "ai_play_line_on_object",
	"ai_play_line_on_point_set", "vs_play_line", "cs_play_line", "sound_impulse_stop", NULL
};

boolean h3_sound1_script_function(char const *name)
{
	long k;

	if (!s1.active || !name)
		return FALSE;
	for (k = 0; s1_script_functions[k]; k++)
	{
		if (!strcmp(name, s1_script_functions[k]))
			return TRUE;
	}
	return FALSE;
}

static long argument_tag(struct h3_sound1_argument const *a, unsigned long group)
{
	struct h3_cache_tag t;
	long tag;

	if (a->kind != H3_SOUND1_ARGUMENT_TAG)
		return NONE;
	tag = h3_cache_tag_from_datum(s1.cache, a->datum);
	if (tag == NONE && (long)a->datum >= 0 && (long)a->datum < s1.tag_count)
		tag = (long)a->datum;
	if (tag == NONE || !h3_cache_tag_get(s1.cache, tag, &t) || t.group_tag != group)
		return NONE;
	return tag;
}

static void argument_place(struct h3_sound1_argument const *a, struct s1_play *p)
{
	p->three_d = FALSE;
	if (a->kind == H3_SOUND1_ARGUMENT_OBJECT && object_alive(a->object))
	{
		p->three_d = TRUE;
		p->object = a->object;
		object_get_origin(a->object, &p->point);
	}
	else if (a->kind == H3_SOUND1_ARGUMENT_POINT)
	{
		p->three_d = TRUE;
		p->point.x = a->point[0];
		p->point.y = a->point[1];
		p->point.z = a->point[2];
	}
}

static long ticks_of(long sound, long voice)
{
	if (voice != NONE && s1.voices[voice].used && s1.voices[voice].permutation != NONE)
	{
		struct s1_permutation const *q = &s1.permutations[s1.voices[voice].permutation];

		return q->rate > 0 ? (long)ceilf(30.0f * (float)q->frames / (float)q->rate) : 0;
	}
	return sound != NONE ? (long)ceilf(30.0f * s1.sounds[sound].longest) : 0;
}

static long h3_sound1_script_call_locked(char const *name, struct h3_sound1_argument const *a, long count)
{
	if (!s1.active || !name)
		return -1;
	if (s1_log(1))
		platform_log("h3 sound1: script %s (%ld arguments) tick %ld", name, count, s1.ticks);
	if (!strncmp(name, "sound_impulse_start", 19) || !strcmp(name, "sound_impulse_trigger"))
	{
		long tag = count > 0 ? argument_tag(&a[0], 'snd!') : NONE, sound = tag != NONE ? sound_get(tag) : NONE, voice;
		struct s1_play p;

		if (sound == NONE)
			return -1;
		play_defaults(&p, sound);
		if (count > 1)
			argument_place(&a[1], &p);
		if (count > 2 && a[2].kind == H3_SOUND1_ARGUMENT_NUMBER && a[2].number > 0.0f)
			p.level_db = 20.0f * log10f(a[2].number);
		voice = play(&p);
		return ticks_of(sound, voice);
	}
	if (!strcmp(name, "sound_looping_start"))
	{
		long tag = count > 0 ? argument_tag(&a[0], 'lsnd') : NONE, k;
		struct s1_play p;

		if (tag == NONE)
			return -1;
		/* (one of a tag at a time from the scripts: started again, the last one stopped) */
		for (k = 0; k < S1_LOOPS; k++)
		{
			if (s1.loops[k].used && s1.loops[k].owner == 0 && s1.loops[k].tag == tag && !s1.loops[k].stopping)
				loop_stop(k, FALSE);
		}
		play_defaults(&p, NONE);
		if (count > 1)
			argument_place(&a[1], &p);
		loop_start(tag, p.three_d, p.object, &p.point,
			count > 2 && a[2].kind == H3_SOUND1_ARGUMENT_NUMBER && a[2].number > 0.0f ? 20.0f * log10f(a[2].number) : 0.0f, 0, 0);
		return 0;
	}
	if (!strncmp(name, "sound_looping_stop", 18) || !strcmp(name, "sound_looping_set_alternate"))
	{
		long tag = count > 0 ? argument_tag(&a[0], 'lsnd') : NONE, k;

		if (tag == NONE)
			return -1;
		for (k = 0; k < S1_LOOPS; k++)
		{
			if (!s1.loops[k].used || s1.loops[k].owner != 0 || s1.loops[k].tag != tag)
				continue;
			if (!strcmp(name, "sound_looping_set_alternate"))
				s1.loops[k].alternate = count > 1 && a[1].kind == H3_SOUND1_ARGUMENT_NUMBER ? a[1].number != 0.0f : TRUE;
			else
				loop_stop(k, !strcmp(name, "sound_looping_stop_immediately"));
		}
		return 0;
	}
	if (!strcmp(name, "sound_class_set_gain"))
	{
		char const *which = count > 0 && a[0].kind == H3_SOUND1_ARGUMENT_TEXT ? a[0].text : "";
		float gain = count > 1 && a[1].kind == H3_SOUND1_ARGUMENT_NUMBER ? a[1].number : 1.0f;
		float ticks = count > 2 && a[2].kind == H3_SOUND1_ARGUMENT_NUMBER ? a[2].number : 0.0f;
		long k;

		/* (a class named by the start of its name, "" all - inferred) */
		for (k = 0; k < S1_CLASSES; k++)
		{
			struct s1_class *c = &s1.classes[k];

			if (strncmp(c->name, which, strlen(which)))
				continue;
			c->script_target = gain < 0.0f ? 0.0f : gain;
			if (ticks <= 0.0f)
				c->script_gain = c->script_target, c->script_step = 0.0f;
			else
				c->script_step = fabsf(c->script_target - c->script_gain) / ticks;
		}
		return 0;
	}
	if (!strncmp(name, "ai_play_line", 12) || !strcmp(name, "vs_play_line") || !strcmp(name, "cs_play_line"))
	{
		struct s1_line line;
		struct h3_sound1_argument const *speaker = NULL, *text = NULL;
		long k, sound;

		/* (the line: the last text argument; the speaker: the first argument but for cs_play_line) */
		for (k = 0; k < count; k++)
		{
			if (a[k].kind == H3_SOUND1_ARGUMENT_TEXT)
				text = &a[k];
		}
		if (strcmp(name, "cs_play_line") && count > 0)
			speaker = &a[0];
		if (!text || (sound = line_sound(text->text, NONE)) == NONE)
			return -1;
		memset(&line, 0, sizeof(line));
		line.tag = s1.sounds[sound].tag;
		line.object = NONE;
		snprintf(line.name, sizeof(line.name), "%s", text->text);
		/* (ai_play_line_on_object with no object: the radio) */
		line.radio = !strcmp(name, "ai_play_line_on_object") && (!speaker || speaker->kind == H3_SOUND1_ARGUMENT_NONE);
		if (speaker && speaker->kind == H3_SOUND1_ARGUMENT_OBJECT && object_alive(speaker->object))
		{
			line.object = speaker->object;
			object_get_origin(speaker->object, &line.point);
		}
		else if (speaker && speaker->kind == H3_SOUND1_ARGUMENT_POINT)
		{
			line.has_point = TRUE;
			line.point.x = speaker->point[0];
			line.point.y = speaker->point[1];
			line.point.z = speaker->point[2];
		}
		else if (!line.radio && !strcmp(name, "ai_play_line_at_player"))
		{
			long player = local_player_get_player_index(0);

			if (player != NONE && player_get(player)->unit_index != NONE)
				line.object = player_get(player)->unit_index;
		}
		sound_preload(sound);
		if (s1.line_voice != NONE || s1.line_count > 0 || s1.ticks - s1.line_ended < 10)
		{
			if (s1.line_count < S1_LINES)
				s1.line_queue[s1.line_count++] = line;
		}
		else
			line_begin(&line);
		return ticks_of(sound, NONE);
	}
	return -1;
}

/* (every entry: cache_lock taken - its wait counted - and the call timed
from before it) */
static unsigned long long entry_lock(void)
{
	unsigned long long t0 = vita_host_time_us(), waited;

	pthread_mutex_lock(&s1.cache_lock);
	waited = vita_host_time_us() - t0;
	s1.wait_us_total += waited;
	if ((unsigned long)waited > s1.wait_us_max)
		s1.wait_us_max = (unsigned long)waited;
	if (waited > 1000)
		s1.waits_over_1ms++;
	return t0;
}

static void entry_unlock(unsigned long long t0, boolean frame)
{
	unsigned long us;

	pthread_mutex_unlock(&s1.cache_lock);
	us = (unsigned long)(vita_host_time_us() - t0);
	if (!frame)
	{
		s1.hook_us += us;
		s1_part_add(4, us);
		return;
	}
	/* (a frame: the update and the hooks since the last one) */
	us += s1.hook_us;
	s1.hook_us = 0;
	s1.frame_us_total += us;
	s1.frame_count++;
	if (us > s1.frame_us_max)
		s1.frame_us_max = us;
	if (s1.frame_count <= 300 && us > s1.first_frames_us_max)
		s1.first_frames_us_max = us;
	s1.frame_over[0] += us > 1000;
	s1.frame_over[1] += us > 2000;
	s1.frame_over[2] += us > 4000;
	s1.frame_over[3] += us > 8000;
	s1.frame_over[4] += us > 16000;
	/* (a hitch: this frame's parts - logged at any log level, the first 64) */
	if (us > 4000 && s1_hitches_logged < 64)
	{
		unsigned long timed = 0;
		int n;

		for (n = 0; n < S1_PARTS_DISJOINT; n++)
			timed += s1_part_frame[n];
		s1_hitches_logged++;
		platform_log("h3 sound1: hitch: the frame's sound took %.2f ms: bed %.2f loops %.2f opens %.2f feeds %.2f hooks %.2f weapons %.2f "
			"lines %.2f trim %.2f (%lu let go), not in a part %.2f; inside those: frees %.2f (%lu), log %.2f; lock wait at most %.2f so "
			"far, %lu KB decoded held, tick %ld", (double)us / 1000.0, s1_part_frame[0] / 1000.0, s1_part_frame[1] / 1000.0,
			s1_part_frame[2] / 1000.0, s1_part_frame[3] / 1000.0, s1_part_frame[4] / 1000.0, s1_part_frame[5] / 1000.0,
			s1_part_frame[6] / 1000.0, s1_part_frame[7] / 1000.0, s1_trims_frame,
			(double)(us > timed ? us - timed : 0) / 1000.0, s1_part_frame[8] / 1000.0, s1_frees_frame, s1_part_frame[9] / 1000.0,
			(double)s1.wait_us_max / 1000.0, s1.decoded_bytes / 1024, s1.ticks);
	}
	memset(s1_part_frame, 0, sizeof(s1_part_frame));
	s1_frees_frame = s1_trims_frame = 0;
}

void h3_sound1_update(real dt)
{
	unsigned long long t0;

	if (!s1.active)
		return;
	t0 = entry_lock();
	h3_sound1_update_locked(dt);
	entry_unlock(t0, TRUE);
}

/* ---------- public code: Halo 3's material effects */

/* (bipeds.c) a biped's step, shuffle, jump or landing - this engine's
events 0-5 are Halo 3's walk, run, sliding, shuffle, jump and jump land - at
its contact point: the surface under it found as this engine's own step
does (0.15 above, 0.3 down), the biped's foot tag (the Spartan's or the
Elite's) and its size; no material of its own (biped_make_footstep passes
none) */
static void h3_sound1_footstep_locked(long biped_index, short event_index, real_point3d const *point)
{
	struct object_datum const *o = object_try_and_get(biped_index);
	struct collision_result collision;
	real_point3d from = *point;
	real_vector3d down = { 0.0f, 0.0f, -0.3f };
	int which;
	long foot;
	short size;

	if (!s1m.read)
		s1m_read();
	if (!o || event_index < 0 || event_index > 5)
		return;
	which = s1m_player_biped(biped_index);
	if (which >= 0)
	{
		foot = s1m.biped_foot[which];
		size = (short)s1m.biped_size[which];
	}
	else
	{
		/* (a level's character - a Marine, a Grunt, a Brute -: its own Halo 3 biped's) */
		long k = s1m_character(o->definition_index);

		if (k == NONE)
			return;
		foot = s1m.characters[k].foot;
		size = (short)s1m.characters[k].size;
	}
	if (foot == NONE)
		return;
	from.z += 0.15f;
	if (!collision_test_vector(_collision_test_objects_sight_blocking_flags | FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit),
		&from, &down, biped_index, &collision))
	{
		return;
	}
	s1m_play("footstep", foot, NONE, s1m_collision_material(&collision), event_index, size, &collision.point, 1.0f);
}

/* (items.c) a weapon landing or bouncing: its own foot tag, the collision
type of its size (10 + size: impacts_find_material_effects), on the surface */
static void h3_sound1_item_landed_locked(long item_index, struct collision_result const *collision, real scale)
{
	struct object_datum const *o = object_try_and_get(item_index);
	long k;

	if (!o || o->object.type != _object_type_weapon)
		return;
	for (k = 0; k < s1.weapon_count; k++)
	{
		struct s1_weapon const *w = &s1.weapons[k];

		if (w->ce_definition == o->definition_index && w->foot != NONE)
		{
			s1m_play(w->name, w->foot, NONE, s1m_collision_material(collision), (short)(10 + w->size), (short)w->size, &collision->point, scale);
			return;
		}
	}
}

/* (projectiles.c) a round hitting: its Halo 3 projectile's foot tag (the
made projectile is h2\weapons\h3_<weapon> bullet, or bullet 2 for the second
barrel's), the effect type of the response (this engine's: disappear a
fizzle - Halo 3's fizzle is made a disappear (h2_weapons.c), a needle's on
metal; a fizzle with no entry falls back to an impact -, detonate an impact,
reflect a ricochet, overpenetrate, attach), small */
static void h3_sound1_projectile_hit_locked(long projectile_index, struct collision_result const *collision, short response)
{
	static short const types[] = { 16, 15, 20, 17, 18 };
	struct object_datum const *o = object_try_and_get(projectile_index);
	char const *name = o ? tag_get_name(o->definition_index) : NULL;
	char const *prefix = "h2\\weapons\\h3_";
	long k;

	if (!name || response < 0 || response >= (short)NUMBEROF(types))
		return;
	/* (a vehicle's gun's round - the stand-in gun's own projectile, fired by
	the vehicle or its rider -: the Halo 3 gun's barrel's projectile's material
	effects, the barrel the stand-in gun's trigger that fires this projectile) */
	if (strncmp(name, prefix, strlen(prefix)))
	{
		struct object_datum const *owner = o->object.owner_object_index != NONE ? object_try_and_get(o->object.owner_object_index) : NULL;
		struct s1_weapon *w;
		int barrel = 0;

		while (owner && owner->object.type != _object_type_vehicle && owner->object.parent_object_index != NONE)
			owner = object_try_and_get(owner->object.parent_object_index);
		if (!owner || owner->object.type != _object_type_vehicle || !(w = weapon_of_vehicle(owner->definition_index)))
			return;
		{
			struct unit_datum const *u = (struct unit_datum const *)owner;
			long gun = u->unit.current_weapon_index >= 0 && u->unit.current_weapon_index < MAXIMUM_WEAPONS_PER_UNIT ?
				u->unit.weapon_object_indices[u->unit.current_weapon_index] : NONE;
			struct object_datum const *gun_object = gun != NONE ? object_try_and_get(gun) : NULL;
			struct weapon_definition const *definition = gun_object && gun_object->object.type == _object_type_weapon ?
				(struct weapon_definition const *)tag_get(WEAPON_DEFINITION_TAG, gun_object->definition_index) : NULL;

			for (k = 0; definition && k < definition->weapon.triggers.count && k < 2; k++)
			{
				if (TAG_BLOCK_GET_ELEMENT(&definition->weapon.triggers, k, struct weapon_trigger_definition)->projectile.index == o->definition_index)
					barrel = (int)k;
			}
		}
		if (w->projectile_foot[barrel] != NONE)
			s1m_play(w->name, w->projectile_foot[barrel], NONE, s1m_collision_material(collision), types[response], 0, &collision->point, 1.0f);
		return;
	}
	name += strlen(prefix);
	for (k = 0; k < s1.weapon_count; k++)
	{
		struct s1_weapon const *w = &s1.weapons[k];
		size_t n = strlen(w->name);
		int barrel;

		if (strncmp(name, w->name, n) || strncmp(name + n, " bullet", 7))
			continue;
		barrel = !strcmp(name + n, " bullet 2") ? 1 : 0;
		if (w->projectile_foot[barrel] != NONE)
			s1m_play(w->name, w->projectile_foot[barrel], NONE, s1m_collision_material(collision), types[response], 0, &collision->point, 1.0f);
		return;
	}
}

/* (units.c's unit_melee_sound) a melee strike landing on this engine's
material type: Halo 3's unit_cause_melee_effects (units/units.cpp) plays the
target's own melee sound (the object's 0x90), else the surface material's
melee sweetener of the striker's size (the material's sounds 5-7). This
engine knows the type only: a character's types are a player struck (an
Elite's 14 and 30, else a Spartan), the others the first global material of
that type (STAND-IN by name). Melee-only weapons keep their own sounds */
static void h3_sound1_melee_hit_locked(long unit_index, short material_type)
{
	struct object_datum const *o = object_try_and_get(unit_index);
	int striker, struck = -1;
	short size, m = NONE;
	long tag = NONE;
	struct s1_play p;
	long sound;

	if (!s1m.read)
		s1m_read();
	if (!o || !s1m.material_count || material_type == NONE)
		return;
	striker = s1m_player_biped(unit_index);
	size = striker >= 0 ? (short)s1m.biped_size[striker] : 1;
	if ((material_type >= _material_grunt && material_type <= _material_monitor) || material_type == _material_elite_energy_shield ||
		material_type == _material_hunter_shield)
	{
		struck = material_type == _material_elite || material_type == _material_elite_energy_shield ? 1 : 0;
	}
	if (struck >= 0)
	{
		tag = s1m.biped_melee_sound[struck];
		m = s1m_player_material(struck, material_type);
	}
	else
		m = s1m_material_of_type(material_type);
	if (tag == NONE && s1m_material_valid(m) && size >= 0 && size < 3)
		tag = h3_cache_reference(s1.cache, s1m_material(m) + 0x40 + 0x10 * (unsigned long)(5 + size));
	sound = sound_get(tag);
	if (s1_log(1))
		platform_log("h3 sound1: melee on type %d (%s): %s", (int)material_type,
			s1m_material_valid(m) ? h3_cache_string(s1.cache, field32(s1m_material(m))) : "?", sound != NONE ? h3_cache_tag_name(s1.cache, tag) : "none");
	if (sound == NONE)
		return;
	play_defaults(&p, sound);
	p.three_d = TRUE;
	p.object = unit_index;
	object_get_origin(unit_index, &p.point);
	play(&p);
}

void h3_sound1_melee_hit(long unit_index, short material_type)
{
	unsigned long long t0;

	if (!s1.active)
		return;
	t0 = entry_lock();
	h3_sound1_melee_hit_locked(unit_index, material_type);
	entry_unlock(t0, FALSE);
}

void h3_sound1_footstep(long biped_index, short event_index, real_point3d const *point)
{
	unsigned long long t0;

	if (!s1.active)
		return;
	t0 = entry_lock();
	h3_sound1_footstep_locked(biped_index, event_index, point);
	entry_unlock(t0, FALSE);
}

void h3_sound1_item_landed(long item_index, struct collision_result const *collision, real scale)
{
	unsigned long long t0;

	if (!s1.active)
		return;
	t0 = entry_lock();
	h3_sound1_item_landed_locked(item_index, collision, scale);
	entry_unlock(t0, FALSE);
}

void h3_sound1_projectile_hit(long projectile_index, struct collision_result const *collision, short response)
{
	unsigned long long t0;

	if (!s1.active)
		return;
	t0 = entry_lock();
	h3_sound1_projectile_hit_locked(projectile_index, collision, response);
	entry_unlock(t0, FALSE);
}

void h3_sound1_vehicle_crash(long vehicle_index, real_point3d const *point, real_vector3d const *normal, real speed)
{
	unsigned long long t0;

	if (!s1.active)
		return;
	t0 = entry_lock();
	h3_sound1_vehicle_crash_locked(vehicle_index, point, normal, speed);
	entry_unlock(t0, FALSE);
}

void h3_sound1_vehicle_contact(long vehicle_index, real_point3d const *point, long object_index, short material_index, short material_type,
	real speed, real slip, boolean wheel)
{
	unsigned long long t0;

	if (!s1.active)
		return;
	t0 = entry_lock();
	h3_sound1_vehicle_contact_locked(vehicle_index, point, object_index, material_index, material_type, speed, slip, wheel);
	entry_unlock(t0, FALSE);
}

void h3_sound1_particle_collision(long definition_index, long particle_index, real_point3d const *point, real_vector3d const *normal,
	real_vector3d const *velocity, short material_type)
{
	unsigned long long t0;

	if (!s1.active)
		return;
	t0 = entry_lock();
	h3_sound1_particle_collision_locked(definition_index, particle_index, point, normal, velocity, material_type);
	entry_unlock(t0, FALSE);
}

boolean h3_sound1_hud_sounds(long unit_index, unsigned long states)
{
	boolean result;
	unsigned long long t0;

	if (!s1.active)
		return FALSE;
	t0 = entry_lock();
	result = h3_sound1_hud_sounds_locked(unit_index, states);
	entry_unlock(t0, FALSE);
	return result;
}

boolean h3_sound1_ce_impulse(long definition_index, struct sound_source const *source_in, long source_identifier)
{
	boolean result;
	unsigned long long t0;

	if (!s1.active)
		return FALSE;
	t0 = entry_lock();
	result = h3_sound1_ce_impulse_locked(definition_index, source_in, source_identifier);
	entry_unlock(t0, FALSE);
	return result;
}

void h3_sound1_weapon_round(long weapon_index, short trigger_index, short kind)
{
	unsigned long long t0;

	if (!s1.active)
		return;
	t0 = entry_lock();
	h3_sound1_weapon_round_locked(weapon_index, trigger_index, kind);
	entry_unlock(t0, FALSE);
}

void h3_sound1_unit_event(long object_index, short sound_class)
{
	unsigned long long t0;

	if (!s1.active)
		return;
	t0 = entry_lock();
	h3_sound1_unit_event_locked(object_index, sound_class);
	entry_unlock(t0, FALSE);
}

long h3_sound1_object_loop_start(char const *name, long object_index)
{
	long count, i, tag = NONE, loop = NONE;
	size_t length = name ? strlen(name) : 0;
	unsigned long long t0;

	if (!s1.active || !length || object_index == NONE)
		return NONE;
	t0 = entry_lock();
	count = h3_cache_tag_count(s1.cache);
	for (i = 0; i < count && tag == NONE; i++)
	{
		struct h3_cache_tag t;
		char const *tag_name;

		if (h3_cache_tag_get(s1.cache, i, &t) && t.group_tag == 'lsnd' && (tag_name = h3_cache_tag_name(s1.cache, i)) != NULL &&
			strlen(tag_name) >= length && !strcmp(tag_name + strlen(tag_name) - length, name))
		{
			tag = i;
		}
	}
	if (tag != NONE)
	{
		real_point3d point = { 0.0f, 0.0f, 0.0f };

		loop = loop_start(tag, TRUE, object_index, &point, 0.0f, 5, object_index);
	}
	entry_unlock(t0, FALSE);
	return loop;
}

void h3_sound1_object_loop_stop(long loop, long object_index)
{
	unsigned long long t0;

	if (!s1.active || loop < 0 || loop >= S1_LOOPS)
		return;
	t0 = entry_lock();
	if (s1.loops[loop].used && s1.loops[loop].owner == 5 && s1.loops[loop].owner_index == object_index)
		loop_stop(loop, FALSE);
	entry_unlock(t0, FALSE);
}

long h3_sound1_script_call(char const *name, struct h3_sound1_argument const *a, long count)
{
	long result;
	unsigned long long t0;

	if (!s1.active)
		return -1;
	t0 = entry_lock();
	result = h3_sound1_script_call_locked(name, a, count);
	entry_unlock(t0, FALSE);
	return result;
}

/* (h3_medals.c) a sound of the level's map by its tag's name, played
unplaced as the announcer's lines are: its length in ticks; -1 when it is
not in the map or nothing played */
long h3_sound1_play_named(char const *tag_name)
{
	long result = -1;
	unsigned long long t0;

	if (!s1.active || !tag_name || !tag_name[0])
		return -1;
	t0 = entry_lock();
	{
		long tag = tag_index_of('snd!', tag_name), sound = tag != NONE ? sound_get(tag) : NONE, voice;
		struct s1_play p;

		if (sound != NONE)
		{
			play_defaults(&p, sound);
			p.role = _role_line;
			voice = play(&p);
			if (voice != NONE)
				result = ticks_of(sound, voice);
		}
	}
	entry_unlock(t0, FALSE);
	return result;
}

int h3_sound1_named_samples(char const *tag_name, short **pcm, unsigned long *frames, int *channels, long *rate, float *gain)
{
	int result = -1;
	unsigned long long t0;

	if (!s1.active || !tag_name || !tag_name[0])
		return -1;
	t0 = entry_lock();
	{
		long tag = tag_index_of('snd!', tag_name), sound = tag != NONE ? sound_get(tag) : NONE;
		struct s1_sound const *s = sound != NONE ? &s1.sounds[sound] : NULL;
		long p = s && s->range_count > 0 && s->permutation_count[0] > 0 ? s->first_permutation[0] : NONE;
		struct s1_permutation const *q = p != NONE ? &s1.permutations[p] : NULL;

		if (q && q->state != 3)
		{
			result = 0;
			if (permutation_ask(p, TRUE) && q->pcm && q->pcm_frames)
			{
				size_t size = (size_t)q->pcm_frames * (size_t)q->channels * sizeof(short);
				struct s1_class const *c = &s1.classes[s->sound_class];

				if ((*pcm = malloc(size)) != NULL)
				{
					memcpy(*pcm, q->pcm, size);
					*frames = q->pcm_frames;
					*channels = q->channels;
					*rate = q->rate;
					/* (as play() and voice_gain() level a 2D voice of it, its variance left out) */
					*gain = db_to_gain((s1_class_gains() ? c->gain[1] : 0.0f) + s->gain_db + q->gain_db + H3S1_MIX_DB) * c->script_gain;
					result = 1;
				}
			}
		}
	}
	entry_unlock(t0, FALSE);
	return result;
}

/* (h3_sound1_kept_play's voices: a stream each, let go once played) */
static struct
{
	IDirectSoundStream *stream;
	unsigned long status;
} s1_kept[8];

boolean h3_sound1_kept_play(short const *pcm, unsigned long frames, int channels, long rate, float gain)
{
	WAVEFORMATEX format;
	DSSTREAMDESC description;
	XMEDIAPACKET packet;
	LPDIRECTSOUNDSTREAM stream = NULL;
	int k, free_slot = -1;

	if (!pcm || !frames || channels < 1 || channels > 2 || rate <= 0)
		return FALSE;
	for (k = 0; k < (int)(sizeof(s1_kept) / sizeof(s1_kept[0])); k++)
	{
		if (s1_kept[k].stream && s1_kept[k].status != XMEDIAPACKET_STATUS_PENDING)
		{
			IDirectSoundStream_Release(s1_kept[k].stream);
			s1_kept[k].stream = NULL;
		}
		if (!s1_kept[k].stream && free_slot < 0)
			free_slot = k;
	}
	if (free_slot < 0)
		return FALSE;
	memset(&format, 0, sizeof(format));
	format.wFormatTag = WAVE_FORMAT_PCM;
	format.nChannels = (WORD)channels;
	format.nSamplesPerSec = (DWORD)rate;
	format.wBitsPerSample = 16;
	format.nBlockAlign = (WORD)(2 * channels);
	format.nAvgBytesPerSec = (DWORD)(rate * 2 * channels);
	memset(&description, 0, sizeof(description));
	description.lpwfxFormat = &format;
	if (IDirectSound_CreateSoundStream(NULL, &description, &stream, NULL) != DS_OK || !stream)
		return FALSE;
	IDirectSoundStream_SetMixBins(stream, DSMIXBIN_FRONT_LEFT | DSMIXBIN_FRONT_RIGHT);
	if (channels == 1)
	{
		LONG volumes[2] = { -301, -301 };

		IDirectSoundStream_SetMixBinVolumes(stream, DSMIXBIN_FRONT_LEFT | DSMIXBIN_FRONT_RIGHT, volumes);
	}
	IDirectSoundStream_SetVolume(stream, millibels(gain));
	memset(&packet, 0, sizeof(packet));
	packet.pvBuffer = (void *)pcm;
	packet.dwMaxSize = (DWORD)(frames * 2 * (unsigned long)channels);
	packet.pdwStatus = &s1_kept[free_slot].status;
	s1_kept[free_slot].status = XMEDIAPACKET_STATUS_PENDING;
	if (IDirectSoundStream_Process(stream, &packet, NULL) != S_OK)
	{
		IDirectSoundStream_Release(stream);
		return FALSE;
	}
	s1_kept[free_slot].stream = stream;
	return TRUE;
}


void h3_sound1_checkpoint(int what)
{
	unsigned long long t0;

	if (!s1.active)
		return;
	t0 = entry_lock();
	checkpoint_locked(what);
	entry_unlock(t0, FALSE);
}
