/*
H3_FILM.H

Halo 3's saved films: recorded from the players' actions, played back
through the same game (h3_film.c). Each entry returns at once outside
Halo 3 and ODST.
*/

#ifndef __H3_FILM_H
#define __H3_FILM_H

struct player_action;

/* (determinism_check.c's game load) the game's seed kept for the film, or
the film's put in its place */
void h3_film_game_load(unsigned long *random_seed);
/* (determinism_check.c, players_update_before_game) whether the tick's
update queue had an update: a film starts with the game's first tick, and
records it, or plays the film's */
boolean h3_film_dequeued(boolean dequeued);
/* (players_update_before_game, after the bots') the tick's actions
recorded, or the film's put in their place */
void h3_film_actions(struct player_action *actions);
/* (determinism_check_tick_end) after each tick: a film's check written or
compared; a film ends with its game */
void h3_film_tick_end(void);
/* (main.c, each frame) a film ends when its game is left; a film played
back sets its lobby up */
void h3_film_frame(void);
/* whether a film is being played back (the bots then think nothing: the film plays them) */
boolean h3_film_playing(void);
/* (h3_campaign.c, a cinematic's scene whose structure BSP's part is being made) a mission's film's say on the switch:
1 switch now (waiting for the part), 0 hold the scene, -1 as ever; and the switch made, for the film being recorded */
long h3_film_cinematic_part_switch(void);
void h3_film_cinematic_part_switched(void);
/* (mpbots.c) whether a machine plays one of the film's bots: the game plays it as a bot */
boolean h3_film_machine_is_bot(long machine_index);
/* (network_damage.c) whether a machine plays one of the film's joined machines: its players' hits
were their reports, which the film deals (a virtual machine's are dealt by the host) */
boolean h3_film_machine_is_client(long machine_index);
/* (h3_appearance.c) a player's appearance in the film played back; FALSE when none is */
struct h3_appearance;
boolean h3_film_appearance(long player_index, struct h3_appearance *appearance);


/* ---------- the Theater (h3_theater.c, and the front ends' Theater lobbies) */

/* the folders under <save folder>/halo3/films: the recent films (the newest 25 kept) and those saved (with the clips) */
enum
{
	H3_FILM_RECENT,
	H3_FILM_SAVED,
	NUMBER_OF_H3_FILM_FOLDERS
};

/* a film as the Theater's film list shows it */
struct h3_film_entry
{
	short folder;
	/* a clip (Halo 3's file type 12), and a film this build can play (not an Xbox 360 film, nor another build's) */
	boolean clip, playable, xbox360;
	/* recorded on the other set of Halo 3's files than the one in use (files): not playable here */
	boolean other_files;
	/* a campaign or Firefight film (its cfcg chunk): a mission's plays from its level's start, Firefight's not yet */
	boolean campaign, survival;
	/* a game of this machine alone, not hosted (Forge's): its edits are not in the film, so it does not play */
	boolean local_game;
	/* a mission's film begun past its level's start - a saved game taken, RESUME's -: that state is not in the film, so it
	does not play */
	boolean resumed;
	/* its file's name in its folder */
	char file[256];
	/* its chdr's name and description */
	wchar_t name[16];
	char description[128];
	/* the map's name (guardian), the game variant's name, the game's engine (Halo 3's index, NONE none), the files it
	was played on (360, mcc) */
	char map[64];
	wchar_t variant[32];
	long engine;
	char files[16];
	/* when it was recorded (seconds since 1970), how long it is (seconds; a clip's its part's), its ticks, players */
	long long date;
	long seconds, ticks, clip_ticks;
	short players;
};

/* why a film can't be played here ("" when it can): an Xbox 360's own film, Firefight's, Forge's, one of the other set
of files, another build's */
char const *h3_film_unplayable_reason(struct h3_film_entry const *entry);
/* the films in both folders, recent first, each newest first; the count */
long h3_film_list(struct h3_film_entry *entries, long maximum);
/* a recent film kept: copied to the saved folder */
boolean h3_film_save(struct h3_film_entry const *entry);
/* START FILM: the film's game hosted on this machine alone (its lobby the film's) and played; a mission's film, its
level started as a solo game */
boolean h3_film_theater_play(struct h3_film_entry const *entry);
/* the Theater's film being played (from START FILM until it is left), and once its game is under way */
boolean h3_film_theater_active(void);
boolean h3_film_theater_watching(void);
/* (once, after it is left) whether the Theater's film was left: its lobby shown again */
boolean h3_film_theater_returned(void);
/* the same, not taken: for the front end that may not be the one shown */
boolean h3_film_theater_returning(void);
/* (game_time.c, before each tick) the game held where it is: the film's last tick, or the tick a seek goes to */
boolean h3_film_holds(void);
/* the film's ticks played, its length, the first that is shown (a clip's start) */
long h3_film_theater_tick(void);
long h3_film_theater_length(void);
long h3_film_theater_first_tick(void);
boolean h3_film_theater_at_end(void);
boolean h3_film_theater_seeking(void);
/* whether every check so far matched: the checks made and those that did not */
boolean h3_film_theater_in_sync(long *checks, long *failed);
/* the playback speed: 0 paused, up to 3 */
void h3_film_theater_set_speed(real speed);
real h3_film_theater_speed(void);
/* to that film tick: ahead simulated unseen, back from the game started over */
boolean h3_film_theater_seek(long tick);
/* a clip from start_tick to the tick played (end_tick, the playback paused there), named (NULL: a default), saved */
boolean h3_film_theater_save_clip(long start_tick, long end_tick, wchar_t const *name);
/* the control pad's EXIT: the film's game left, the Theater lobby again */
void h3_film_theater_leave(void);
/* (host_rules.c) whether the film's host watched: 1 the host's player watches, 0 not, -1 no film is played */
int h3_film_host_watches(long player_index);

#endif
