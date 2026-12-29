/*
GAME_ENGINE_MULTIPLAYER_SOUNDS.C

symbols in this file:
000A1460 0060:
	_code_000a1460 (0000)
000A14C0 0020:
	_code_000a14c0 (0000)
000A14E0 0050:
	_game_engine_update_multiplayer_sound (0000)
000A1530 0080:
	_code_000a1530 (0000)
000A15B0 0050:
	_game_engine_play_multiplayer_sound (0000)
000A1600 0030:
	_game_engine_intialize_queued_sounds (0000)
002DE530 002b:
	_data_002de530 (0000)
0043EB78 002c:
	_bss_0043eb78 (0000)
*/

/* ---------- headers */

#include "cseries.h"

#include "game/game_globals.h"
#include "objects/objects.h"
#include "scenario/scenario.h"
#include "sound/game_sound.h"
#include "sound/sound_definitions.h"

/* ---------- constants */

enum multiplayer_information_sound
{
	_multiplayer_sound_play_ball,
	_multiplayer_sound_game_over,
	_multiplayer_sound_one_minute_to_win,
	_multiplayer_sound_30_seconds_to_win,
	_multiplayer_sound_red_team_minute_to_win,
	_multiplayer_sound_red_team_30_seconds_to_win,
	_multiplayer_sound_blue_team_minute_to_win,
	_multiplayer_sound_blue_team_30_seconds_to_win,
	_multiplayer_sound_blue_team_has_the_flag,
	_multiplayer_sound_blue_team_flag_returned,
	_multiplayer_sound_blue_team_score,
	_multiplayer_sound_red_team_has_the_flag,
	_multiplayer_sound_red_team_flag_returned,
	_multiplayer_sound_red_team_score,
	_multiplayer_sound_double_kill,
	_multiplayer_sound_triple_kill,
	_multiplayer_sound_killtacular,
	_multiplayer_sound_running_riot,
	_multiplayer_sound_killing_spree,
	_multiplayer_sound_oddball,
	_multiplayer_sound_race,
	_multiplayer_sound_slayer,
	_multiplayer_sound_capture_the_flag,
	_multiplayer_sound_warthog,
	_multiplayer_sound_ghost,
	_multiplayer_sound_scorpion,
	_multiplayer_sound_countdown_timer,
	_multiplayer_sound_teleporter_activate,
	_multiplayer_sound_flag_failure,
	_multiplayer_sound_countdown_for_respawn,
	_multiplayer_sound_hill_move,
	_multiplayer_sound_player_respawn,
	_multiplayer_sound_team_king_of_the_hill,
	_multiplayer_sound_team_oddball,
	_multiplayer_sound_team_race,
	_multiplayer_sound_team_slayer,
	_multiplayer_sound_king_of_the_hill,
	_multiplayer_sound_blue_team_ctf,
	_multiplayer_sound_red_team_ctf,
	_multiplayer_sound_hill_contested,
	_multiplayer_sound_hill_controlled,
	_multiplayer_sound_hill_occupied,
	_multiplayer_sound_countdown_timer_end,
	_multiplayer_sound_ting,
	NUMBER_OF_MULTIPLAYER_INFORMATION_SOUNDS
};

enum
{
	MAXIMUM_QUEUED_MULTIPLAYER_SOUNDS = 5,
	MULTIPLAYER_SOUND_QUEUE_INITIAL_DELAY_TICKS = 2 * TICKS_PER_SECOND,
};

/* ---------- macros */

/* ---------- structures */

struct queued_multiplayer_sound
{
	long sound_index;
	long delay_ticks;
};

struct multiplayer_sound_queue
{
	long count;
	struct queued_multiplayer_sound sounds[MAXIMUM_QUEUED_MULTIPLAYER_SOUNDS];
};

struct game_globals_multiplayer_sound_view
{
	byte unused[0x164];
	struct tag_block multiplayer_information;
};

typedef char verify_multiplayer_sound_queue_size[sizeof(struct multiplayer_sound_queue) == 0x2C ? 1 : -1];
typedef char verify_game_globals_multiplayer_information_offset[
	offsetof(struct game_globals_multiplayer_sound_view, multiplayer_information) == 0x164 ? 1 : -1];

/* ---------- prototypes */

/* game_engine_play_multiplayer_sound_immediate */
static void _game_engine_play_multiplayer_sound(
	long sound_index);
#if defined(HALO_PORT_VOICE_AUDIO) && defined(HALO_CUSTOM_EDITION)
/* port: the hit tone where the map has no ting (port/linux/game/hit_sound.c):
read as the map loads and after a settings change, never at a hit */
void hit_sound_map_loaded(boolean map_has_ting);
void hit_sound_update(void);
void hit_sound_play(void);
#endif
/* game_engine_queue_multiplayer_sound */
static void push_queued_sound(
	long sound_index,
	long delay_ticks);
/* game_engine_get_multiplayer_sound_duration */
static long get_sound_length_in_ticks(
	long sound_index);

/* ---------- globals */

static boolean sound_is_queueable[_multiplayer_sound_ting] =
{
	TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE,
	TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE,
	TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE,
	TRUE, TRUE,
	FALSE, FALSE, FALSE, FALSE, FALSE, FALSE,
	TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE,
	TRUE, TRUE, FALSE,
};

static long mp_sound_queue_count = 0;
static struct queued_multiplayer_sound mp_sound_queue[
	MAXIMUM_QUEUED_MULTIPLAYER_SOUNDS] = { 0 };

/* ---------- public code */

static void _game_engine_play_multiplayer_sound(
	long sound_index)
{
	struct game_globals_multiplayer_sound_view *game_globals;
	struct game_globals_multiplayer_information *multiplayer_information;
	struct tag_reference *sound;

	global_scenario_get();
	game_globals = (struct game_globals_multiplayer_sound_view *)scenario_get_game_globals();
#ifndef HALO_CONSOLE_NO_FORGE
	/* port: a campaign mission's globals have no multiplayer information (a
	Forge game on one, port/common/modes/forge/game/forge_ai.inc): no announcer */
	if (game_globals->multiplayer_information.count <= 0)
		return;
#endif
	multiplayer_information = TAG_BLOCK_GET_ELEMENT(
		&game_globals->multiplayer_information,
		0,
		struct game_globals_multiplayer_information);
	if (multiplayer_information && sound_index < multiplayer_information->sounds.count)
	{
		sound = TAG_BLOCK_GET_ELEMENT(
			&multiplayer_information->sounds,
			sound_index,
			struct tag_reference);
		if (sound && sound->index != NONE)
			unspatialized_impulse_sound_new(sound->index, 1.0f);
	}

	return;
}

static void push_queued_sound(
	long sound_index,
	long delay_ticks)
{
	if (mp_sound_queue_count < MAXIMUM_QUEUED_MULTIPLAYER_SOUNDS)
	{
		mp_sound_queue[mp_sound_queue_count].sound_index = sound_index;
		mp_sound_queue[mp_sound_queue_count].delay_ticks = delay_ticks;
		mp_sound_queue_count++;
	}

	return;
}

void game_engine_update_multiplayer_sound(
	void)
{
	long i;

#if defined(HALO_PORT_VOICE_AUDIO) && defined(HALO_CUSTOM_EDITION)
	hit_sound_update();
#endif
	if (mp_sound_queue_count && --mp_sound_queue[0].delay_ticks == 0)
	{
		for (i = 1; i < mp_sound_queue_count; i++)
			mp_sound_queue[i - 1] = mp_sound_queue[i];

		if (--mp_sound_queue_count)
			_game_engine_play_multiplayer_sound(mp_sound_queue[0].sound_index);
	}

	return;
}

static long get_sound_length_in_ticks(
	long sound_index)
{
	struct game_globals_multiplayer_sound_view *game_globals;
	struct game_globals_multiplayer_information *multiplayer_information;
	struct tag_reference *sound;

	global_scenario_get();
	game_globals = (struct game_globals_multiplayer_sound_view *)scenario_get_game_globals();
#ifndef HALO_CONSOLE_NO_FORGE
	/* port: none on a campaign mission (above) */
	if (game_globals->multiplayer_information.count <= 0)
		return 0;
#endif
	multiplayer_information = TAG_BLOCK_GET_ELEMENT(
		&game_globals->multiplayer_information,
		0,
		struct game_globals_multiplayer_information);
	if (!multiplayer_information)
		return 0;
	if (sound_index >= multiplayer_information->sounds.count)
		return 0;

	sound = TAG_BLOCK_GET_ELEMENT(
		&multiplayer_information->sounds,
		sound_index,
		struct tag_reference);
	if (!sound)
		return 0;
	if (sound->index == NONE)
		return 0;

	return (long)(sound_definition_get(sound->index)->longest_permutation_length * TICKS_PER_SECOND) / 1000;
}

void game_engine_play_multiplayer_sound(
	long sound_index)
{
#ifdef HALO_SERVER
	/* port: Custom Edition players' clients hear the game's sounds as
	Custom Edition's own server sends them (port/common/server/host/server_ce.c) */
	void server_ce_multiplayer_sound(long sound_index);

	server_ce_multiplayer_sound(sound_index);
#endif
	if (sound_is_queueable[sound_index])
	{
		push_queued_sound(
			sound_index,
			get_sound_length_in_ticks(sound_index) + 5);
		if (mp_sound_queue_count == 1)
			_game_engine_play_multiplayer_sound(sound_index);
	}
	else
	{
		_game_engine_play_multiplayer_sound(sound_index);
	}

	return;
}

#ifdef HALO_GAME_BROWSER
/* port: whether the map's globals have a multiplayer sound (not all have
the last ones: a game type's fallback) */
boolean game_engine_multiplayer_sound_exists(
	long sound_index)
{
	struct game_globals_multiplayer_sound_view *game_globals =
		(struct game_globals_multiplayer_sound_view *)scenario_get_game_globals();
	struct game_globals_multiplayer_information *multiplayer_information;
	struct tag_reference *sound;

	if (!game_globals || game_globals->multiplayer_information.count <= 0)
		return FALSE;
	multiplayer_information = TAG_BLOCK_GET_ELEMENT(
		&game_globals->multiplayer_information,
		0,
		struct game_globals_multiplayer_information);
	if (!multiplayer_information || sound_index < 0 || sound_index >= multiplayer_information->sounds.count)
		return FALSE;
	sound = TAG_BLOCK_GET_ELEMENT(&multiplayer_information->sounds, sound_index, struct tag_reference);
	return sound && sound->index != NONE;
}
#endif


/* port: audio.hit_sounds' tone, played at once, never queued, at the tag's
own gain: the globals' "ting" (sound 0x2B, which Halo PC's HUD played on a
hit; Custom Edition's maps have it, at full gain), or, on the Xbox's maps,
whose globals end at countdown_timer_end and have no ting, hit_sound.c's
(the ting of the player's own Custom Edition files, or a sound file of
theirs, or none). The damage code (source/objects/damage.c) asks for it. */
void game_engine_play_hit_sound(
	void)
{
#ifdef HALO_GAME_BROWSER
	if (game_engine_multiplayer_sound_exists(_multiplayer_sound_ting))
		_game_engine_play_multiplayer_sound(_multiplayer_sound_ting);
#if defined(HALO_PORT_VOICE_AUDIO) && defined(HALO_CUSTOM_EDITION)
	else
		hit_sound_play();
#endif
#endif
	return;
}

void game_engine_intialize_queued_sounds(
	void)
{
	csmemset(
		mp_sound_queue,
		0,
		sizeof(mp_sound_queue));
	mp_sound_queue_count = 1;
	mp_sound_queue[0].sound_index = NONE;
	mp_sound_queue[0].delay_ticks = MULTIPLAYER_SOUND_QUEUE_INITIAL_DELAY_TICKS;
#if defined(HALO_PORT_VOICE_AUDIO) && defined(HALO_CUSTOM_EDITION)
	hit_sound_map_loaded(game_engine_multiplayer_sound_exists(_multiplayer_sound_ting));
#endif

	return;
}

/* ---------- private code */
