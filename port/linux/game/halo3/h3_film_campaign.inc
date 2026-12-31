/*
H3_FILM_CAMPAIGN.INC

A Halo 3 film of a campaign mission, or of a game of Firefight (included by
../halo2/h3_film.c, whose file and records these add to).

A multiplayer game is its players' actions from a seed, tick after tick. A
campaign game is also what the main loop does between ticks: it saves the
game when the scripts ask and the moment is safe, goes back to the save
when the player dies or asks, switches the structure BSP, ends a cutscene
at the player's press. The loop does these once a frame, after however
many ticks the frame ran, so the same game played again does them a tick or
two earlier or later, and is another game from there.

Halo 3 put the whole game state into a campaign film where one was loaded
(saved_film.cpp's c_saved_film::write_game_state, from game_state.cpp's
loads). This engine's game state is not one block (the Halo 3 level's
parts, the scripts and the physics keep theirs beside it), but its save and
its revert are the same work from the same state. So a campaign film keeps
when the loop acted, not what it loaded:

- 'M', a pass of the loop's start that had something asked of it: what was
  asked (H3_FILM_REQUEST_*), the structure BSP asked for, whether the game
  was paused, and the game's tick after it (a revert goes back to the
  save's). A pass asked the same as the one before it, with no tick
  between, does nothing (the loop's timers count ticks) and is left out;
- 's', a step of the wait for a safe moment to save (main_save_map_private
  counts the ticks since its last step, so a step with no tick since the
  last and nothing else between them does nothing, and is left out);
- 'K', the player's press that skips a cutscene (it is read from the pad
  between ticks, not from the player's actions).

Each stands in the stream between the two ticks it came between. Played
back, a frame runs one tick at most, and none while one of them is next
(h3_film_main_tick_limit), the
loop's start does nothing until the film's next record is its pass
(h3_film_main_requests_begin holds it), and the same for the save's wait,
so the save, the revert and the switch come between the same two ticks,
from the same state, and give the same game.

A film ends where the game is another one: the mission won, the level
started over, the game left. The next game is the next film, as Halo 3's.

The campaign's own settings are in the chunk cfcg, after cfst: the
difficulty, whether it is Firefight, and the chunk's own version (2: a
cinematic's structure BSP switch is in the stream, 'B'). Films with it are
version 6 (the Theater's multiplayer films are version 5); a multiplayer
film has none of these records.
*/

void main_revert_map(void);
void main_skip_cinematic(void);
void main_set_difficulty(short difficulty);
unsigned long main_port_film_requests(short *structure_bsp_index);
short game_difficulty_level_get(void);
boolean game_time_get_paused(void);
void game_time_set_paused(boolean paused);
boolean h3_menu_scene(void);
boolean h3_survival_asked(void);
extern short player_spawn_count;
extern short global_structure_bsp_index;

/* what the loop is asked (main.c's main_port_film_requests) */
enum
{
	H3_FILM_REQUEST_SWITCH_BSP = 1UL << 0,
	H3_FILM_REQUEST_LOST = 1UL << 1,
	H3_FILM_REQUEST_WON = 1UL << 2,
	H3_FILM_REQUEST_RESPAWN = 1UL << 3,
	H3_FILM_REQUEST_SAVE_DONE = 1UL << 4,
	H3_FILM_REQUEST_MAP_CHANGE = 1UL << 5,
	H3_FILM_REQUEST_REVERT = 1UL << 6,
	H3_FILM_REQUEST_SKIP_CINEMATIC = 1UL << 7,
	H3_FILM_REQUEST_RESET = 1UL << 8,
	H3_FILM_REQUEST_LOAD_CORE = 1UL << 9,
	H3_FILM_REQUEST_MAIN_MENU = 1UL << 10,
	H3_FILM_REQUEST_LAST_SOLO = 1UL << 11,
	H3_FILM_REQUEST_DEMOS = 1UL << 12,
	H3_FILM_REQUEST_SKIP_TICKS = 1UL << 13,
	H3_FILM_REQUEST_QUEUE_MAP = 1UL << 14,
	H3_FILM_REQUEST_COOP_RESTART = 1UL << 15,
	H3_FILM_REQUEST_SAVING = 1UL << 16,
	/* (a pass's record only) the game was paused */
	H3_FILM_PASS_PAUSED = 1UL << 31,

	/* the loop's start acts on these within the game: a pass with any is recorded */
	H3_FILM_REQUESTS_IN_GAME = H3_FILM_REQUEST_SWITCH_BSP | H3_FILM_REQUEST_LOST | H3_FILM_REQUEST_RESPAWN |
		H3_FILM_REQUEST_SAVE_DONE | H3_FILM_REQUEST_REVERT | H3_FILM_REQUEST_SKIP_CINEMATIC | H3_FILM_REQUEST_SKIP_TICKS,
	/* these make it another game: the film ends before them */
	H3_FILM_REQUESTS_OTHER_GAME = H3_FILM_REQUEST_WON | H3_FILM_REQUEST_MAP_CHANGE | H3_FILM_REQUEST_RESET |
		H3_FILM_REQUEST_LOAD_CORE | H3_FILM_REQUEST_MAIN_MENU | H3_FILM_REQUEST_LAST_SOLO | H3_FILM_REQUEST_DEMOS |
		H3_FILM_REQUEST_QUEUE_MAP | H3_FILM_REQUEST_COOP_RESTART,
};

enum
{
	/* (2: a cinematic's switch to a scene's structure BSP is in the stream, 'B'; a version 1 film plays without them) */
	H3_FILM_CAMPAIGN_CHUNK_VERSION = 2,
	/* a pass's record after its type: requests (4), structure BSP (2), the tick after it (4) */
	H3_FILM_PASS_SIZE = 10,
};

static struct
{
	/* recording: the pass under way, written at its end */
	boolean pass_open;
	unsigned long pass_requests;
	short pass_bsp;
	/* playback: the film's pass under way; its tick after, and the pause put on for it */
	boolean pass_playing;
	long pass_tick_after;
	boolean pass_pause_changed;
	/* the film's own skip being applied (any other while it plays is the viewer's) */
	boolean applying_skip;
	/* recording: the last pass written: where the stream stood after it, what it was asked, the tick it left */
	long last_pass_position;
	unsigned long last_pass_requests;
	long last_pass_tick;
	/* recording: the last step of the save's wait written was at this tick, and whether anything has come since */
	long step_tick;
	boolean step_fresh;
	boolean told_requests;
	boolean told_difficulty;
	long passes, save_steps, skips;
} h3_film_campaign;

static boolean h3_film_campaign_level(void)
{
	struct scenario *scenario = global_scenario_try_and_get();

	return scenario && scenario->type == _scenario_type_solo && !game_engine_running() && !h3_menu_scene();
}

/* a game a film is of, under way: a multiplayer game, or a campaign level */
static boolean h3_film_game_on(void)
{
	return !main_menu_is_active() && game_in_progress() && (game_engine_running() || h3_film_campaign_level());
}

static boolean h3_film_is_campaign(void)
{
	return h3_film.campaign.campaign != 0;
}

/* (recording, as the film begins) */
static void h3_film_campaign_begin(void)
{
	csmemset(&h3_film.campaign, 0, sizeof(h3_film.campaign));
	csmemset(&h3_film_campaign, 0, sizeof(h3_film_campaign));
	h3_film_campaign.step_fresh = TRUE;
	if (!h3_film_campaign_level())
		return;
	h3_film.campaign.version = H3_FILM_CAMPAIGN_CHUNK_VERSION;
	h3_film.campaign.campaign = 1;
	h3_film.campaign.difficulty = game_difficulty_level_get();
	h3_film.campaign.survival = h3_survival_asked() ? 1 : 0;
	h3_film.campaign.players = player_spawn_count;
	h3_film.campaign.structure_bsp = global_structure_bsp_index;
	h3_film.setup.version = H3_FILM_VERSION_CAMPAIGN;
}

static void h3_film_campaign_write_chunk(void)
{
	unsigned char header[H3_FILM_BLF_HEADER];

	if (!h3_film_is_campaign())
		return;
	h3_film_chunk_header(header, "cfcg", H3_FILM_BLF_HEADER + (long)sizeof(h3_film.campaign), 1, 1);
	h3_film_put(header, sizeof(header));
	h3_film_put(&h3_film.campaign, sizeof(h3_film.campaign));
}

static boolean h3_film_campaign_read_chunk(unsigned char const *chunk, long chunk_size)
{
	if (chunk_size - H3_FILM_BLF_HEADER != (long)sizeof(h3_film.campaign))
		return FALSE;
	memcpy(&h3_film.campaign, chunk + H3_FILM_BLF_HEADER, sizeof(h3_film.campaign));
	return h3_film.campaign.version >= 1 && h3_film.campaign.version <= H3_FILM_CAMPAIGN_CHUNK_VERSION;
}

/* (playback, each frame until the film's first tick) the campaign's settings the film's, for whatever starts its level */
static void h3_film_campaign_playback_frame(void)
{
	if (!h3_film_is_campaign() || h3_film.started)
		return;
	main_set_difficulty((short)h3_film.campaign.difficulty);
}

/* (playback, at the film's first tick) */
static void h3_film_campaign_playback_started(void)
{
	if (!h3_film_is_campaign())
		return;
	if (game_difficulty_level_get() != h3_film.campaign.difficulty)
		platform_log("film: the game's difficulty is %d, the film's %ld", (int)game_difficulty_level_get(), h3_film.campaign.difficulty);
	if ((h3_survival_asked() ? 1 : 0) != h3_film.campaign.survival)
		platform_log("film: the film is %s Firefight, this game %s", h3_film.campaign.survival ? "of" : "not of",
			h3_survival_asked() ? "is" : "is not");
	if (!h3_film_campaign_level())
		platform_log("film: the film is of a campaign level, this game is not one");
}

static boolean h3_film_campaign_playing(void)
{
	return h3_film.mode == _h3_film_playing && h3_film.started && !h3_film.ended && h3_film_is_campaign();
}

static boolean h3_film_campaign_recording(void)
{
	return h3_film.mode == _h3_film_recording && h3_film.file && h3_film_is_campaign();
}

/* (playback, between two ticks) the film's next record, the ones played wherever they stand played first: a joined
machine's hits reported between ticks, the player's cutscene skip */
static long h3_film_next_between(void)
{
	for (;;)
	{
		h3_film_apply_client_records(_h3_film_record_damage_between);
		if (h3_film_peek() != _h3_film_record_skip)
			return h3_film_peek();
		h3_film_get_byte();
		h3_film_campaign.skips++;
		platform_log("film: the cutscene skipped before tick %ld, as recorded", (long)game_time_get());
		h3_film_campaign.applying_skip = TRUE;
		main_skip_cinematic();
		h3_film_campaign.applying_skip = FALSE;
	}
}

/* (playback, as a tick begins) whatever stood between the ticks has been played by now: a pass or a save step still
there was missed (ticks run outside the main loop) */
static void h3_film_campaign_tick_begins(long tick)
{
	long type;

	if (!h3_film_is_campaign())
		return;
	type = h3_film_next_between();
	while (type == _h3_film_record_pass || type == _h3_film_record_save_step || type == _h3_film_record_part)
	{
		h3_film_mismatch(tick, type == _h3_film_record_pass ? "the film's pass of the main loop was not made before this tick" :
			type == _h3_film_record_part ? "the film's cinematic switched its structure BSP in the tick before, this one did not" :
			"the film's step of the save's wait was not made before this tick");
		if (h3_film.ended)
			return;
		h3_film_get_byte();
		if (type == _h3_film_record_pass)
			h3_film.cursor = MIN(h3_film.cursor + H3_FILM_PASS_SIZE, h3_film.stream_end);
		type = h3_film_next_between();
	}
}

/* ---------- the hooks (main.c, game_time.c) */

/* (main.c, the loop's start, before it does what it has been asked) TRUE: not now (a film played back, whose next
record is not this pass) */
boolean h3_film_main_requests_begin(void)
{
	unsigned long requests;
	short bsp;

	h3_film_campaign.pass_open = FALSE;
	h3_film_campaign.pass_playing = FALSE;
	if (!h3_film.read || !h3_film_title())
		return FALSE;
	if (h3_film_campaign_recording())
	{
		requests = main_port_film_requests(&bsp);
		if (requests & H3_FILM_REQUESTS_OTHER_GAME)
		{
			h3_film_finish(requests & H3_FILM_REQUEST_WON ? "the mission won" :
				requests & (H3_FILM_REQUEST_RESET | H3_FILM_REQUEST_COOP_RESTART) ? "the level started over" : "the game was left");
			return FALSE;
		}
		requests &= H3_FILM_REQUESTS_IN_GAME;
		if (!requests)
			return FALSE;
		requests |= game_time_get_paused() ? H3_FILM_PASS_PAUSED : 0;
		/* (a pass asked the same as the last, with no tick and nothing else of the film's since: the loop's timers count
		ticks and what it could do it did the last time, so this one does nothing, and is left out) */
		if (h3_film.position == h3_film_campaign.last_pass_position && requests == h3_film_campaign.last_pass_requests &&
			(long)game_time_get() == h3_film_campaign.last_pass_tick)
		{
			return FALSE;
		}
		h3_film_campaign.pass_open = TRUE;
		h3_film_campaign.pass_requests = requests;
		h3_film_campaign.pass_bsp = bsp;
		return FALSE;
	}
	if (h3_film_campaign_playing())
	{
		unsigned char record[H3_FILM_PASS_SIZE];
		unsigned long recorded;
		boolean paused;

		requests = main_port_film_requests(&bsp);
		/* (the viewer leaving, or the game over: the loop as ever) */
		if (requests & H3_FILM_REQUESTS_OTHER_GAME)
			return FALSE;
		if (h3_film_next_between() != _h3_film_record_pass)
			return TRUE;
		h3_film_get_byte();
		if (!h3_film_get(record, sizeof(record)))
			return FALSE;
		recorded = h3_film_read_long(record);
		h3_film_campaign.pass_tick_after = (long)h3_film_read_long(record + 6);
		h3_film_campaign.pass_playing = TRUE;
		h3_film_campaign.passes++;
		requests &= H3_FILM_REQUESTS_IN_GAME;
		/* (asked from outside the game's ticks when recorded - the pause menu's revert -: asked now) */
		if ((recorded & H3_FILM_REQUEST_REVERT) && !(requests & H3_FILM_REQUEST_REVERT))
		{
			main_revert_map();
			requests |= H3_FILM_REQUEST_REVERT;
		}
		if (requests != (recorded & H3_FILM_REQUESTS_IN_GAME) && !h3_film_campaign.told_requests)
		{
			h3_film_campaign.told_requests = TRUE;
			platform_log("film: before tick %ld the main loop is asked %08lx here, %08lx in the film", (long)game_time_get(), requests,
				recorded & H3_FILM_REQUESTS_IN_GAME);
		}
		/* (the loop's timers stand still in a paused game: paused or not as it was) */
		paused = recorded & H3_FILM_PASS_PAUSED ? TRUE : FALSE;
		h3_film_campaign.pass_pause_changed = paused != game_time_get_paused();
		if (h3_film_campaign.pass_pause_changed)
			game_time_set_paused(paused);
		return FALSE;
	}
	return FALSE;
}

/* (main.c, after the loop's start) the pass recorded with the tick it left the game at, or the film's checked */
void h3_film_main_requests_end(void)
{
	if (h3_film_campaign.pass_open)
	{
		h3_film_campaign.pass_open = FALSE;
		/* (the pass may have ended the film: a revert with no save starts the level over) */
		if (h3_film_campaign_recording())
		{
			unsigned char record[1 + H3_FILM_PASS_SIZE];

			record[0] = _h3_film_record_pass;
			h3_film_store_long(record + 1, h3_film_campaign.pass_requests);
			h3_film_store_short(record + 5, (unsigned long)(unsigned short)h3_film_campaign.pass_bsp);
			h3_film_store_long(record + 7, (unsigned long)game_time_get());
			h3_film_put(record, sizeof(record));
			h3_film_campaign.passes++;
			h3_film_campaign.step_fresh = TRUE;
			h3_film_campaign.last_pass_position = h3_film.position;
			h3_film_campaign.last_pass_requests = h3_film_campaign.pass_requests;
			h3_film_campaign.last_pass_tick = (long)game_time_get();
		}
	}
	if (h3_film_campaign.pass_playing)
	{
		h3_film_campaign.pass_playing = FALSE;
		if (h3_film_campaign.pass_pause_changed)
			game_time_set_paused(!game_time_get_paused());
		if (h3_film_campaign_playing())
		{
			long tick = game_time_get();

			if (tick != h3_film_campaign.pass_tick_after)
			{
				char what[96];

				snprintf(what, sizeof(what), "the main loop's pass left the game at tick %ld, the film's at %ld", tick,
					h3_film_campaign.pass_tick_after);
				h3_film_mismatch(tick, what);
			}
			h3_film.expected_tick = tick;
		}
	}
}

/* (main.c, before the save's wait takes a step) TRUE: not now */
boolean h3_film_main_save_step(void)
{
	short bsp;
	boolean saving;

	if (!h3_film.read || !h3_film_title())
		return FALSE;
	if (h3_film_campaign_recording())
	{
		long tick = (long)game_time_get();

		/* (a paused game's step does nothing; nor does one with no tick since the last, the wait counting ticks, unless
		something came between them: the save asked for, a pass of the loop, a skip) */
		if (!(main_port_film_requests(&bsp) & H3_FILM_REQUEST_SAVING))
			h3_film_campaign.step_fresh = TRUE;
		else if (!game_time_get_paused() && (h3_film_campaign.step_fresh || tick != h3_film_campaign.step_tick))
		{
			h3_film_put_byte(_h3_film_record_save_step);
			h3_film_campaign.save_steps++;
			h3_film_campaign.step_fresh = FALSE;
			h3_film_campaign.step_tick = tick;
		}
		return FALSE;
	}
	if (!h3_film_campaign_playing())
		return FALSE;
	saving = main_port_film_requests(&bsp) & H3_FILM_REQUEST_SAVING ? TRUE : FALSE;
	if (h3_film_next_between() == _h3_film_record_save_step)
	{
		if (saving && game_time_get_paused())
			return TRUE;
		h3_film_get_byte();
		h3_film_campaign.save_steps++;
		if (!saving)
			h3_film_mismatch((long)game_time_get(), "the film's game waited to save here, this one does not");
		return FALSE;
	}
	return saving;
}

/* (game_time.c, before each tick) TRUE: no tick yet, the main loop has the film's next record to play first */
boolean h3_film_main_waits(void)
{
	long type;

	if (!h3_film_campaign_playing() || h3_film.in_tick)
		return FALSE;
	type = h3_film_next_between();
	return type == _h3_film_record_pass || type == _h3_film_record_save_step;
}

/* (game_time.c, each frame) the most ticks the frame may run: 0 while the main loop has the film's next record to
play, else 1 (the loop then comes round between every two ticks, where the film's records stand); -1: as ever */
long h3_film_main_tick_limit(void)
{
	if (!h3_film.read || !h3_film_campaign_playing())
		return -1;
	return h3_film_main_waits() ? 0 : 1;
}

/* (main.c's main_skip_cinematic, the player's press or a script's) TRUE: not taken - the viewer's, while a film plays */
boolean h3_film_skip_asked(void)
{
	if (!h3_film.read || !h3_film_title() || h3_film.in_tick)
		return FALSE;
	if (h3_film_campaign_recording())
	{
		h3_film_put_byte(_h3_film_record_skip);
		h3_film_campaign.skips++;
		h3_film_campaign.step_fresh = TRUE;
		return FALSE;
	}
	return h3_film_campaign_playing() && !h3_film_campaign.applying_skip;
}

/* (h3_campaign.c, a cinematic's scene waiting for its structure BSP's part, made on a worker) The tick the part is
ready at is the worker's wall-clock time, and the scene holds its frame, and its script, until it is: so the same
mission played again switched some ticks earlier or later, and was another game from there. A film of it keeps the
tick of the switch ('B', in the tick); played back, the scene holds until the film's tick and switches there, the
game waiting for the part when it is not made yet. 1: switch now (the part waited for); 0: hold, not yet; -1: as
ever (no film of a mission, or one of version 1) */
long h3_film_cinematic_part_switch(void)
{
	if (!h3_film.read || !h3_film_title() || !h3_film_campaign_playing() || h3_film.campaign.version < 2)
		return -1;
	if (h3_film_peek() != _h3_film_record_part)
		return 0;
	h3_film_get_byte();
	platform_log("film: the cinematic's structure BSP switched at tick %ld, as recorded", (long)game_time_get());
	return 1;
}

/* (h3_campaign.c) the scene switched to its structure BSP: kept in the film being recorded */
void h3_film_cinematic_part_switched(void)
{
	if (!h3_film.read || !h3_film_title() || !h3_film_campaign_recording() || !h3_film.in_tick)
		return;
	h3_film_put_byte(_h3_film_record_part);
}
