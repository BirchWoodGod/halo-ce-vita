/*
OPENSAUCE_SCRIPTS.H

The script functions and globals OpenSauce's maps call that the game lacks
(port/common/modes/opensauce/game/opensauce_scripts.c): OpenSauce's own and the Halo PC
ones its maps lean on. Only on a map with an OpenSauce header
(opensauce.h): elsewhere there are none, so no other map's scripts or the
console ever meet them. And after them, on any map, the Halo PC globals the
map's own scripts name (Halo PC's functions are hs.c's).

Functions are numbered after Halo's and Stubbs mode's (hs.c); globals are
designated after the scenario's own (hs.c, hs_runtime.c), their values kept
in the scripts' globals like the scenario's.
*/

#ifndef OPENSAUCE_SCRIPTS_H
#define OPENSAUCE_SCRIPTS_H

struct hs_function_definition;

#if defined(HALO_CUSTOM_EDITION) && defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)

#define OPENSAUCE_SCRIPTS

/* how many functions there are (none but on an OpenSauce map), one by its
index among them, a name's index (NONE) */
long opensauce_script_function_count(void);
struct hs_function_definition *opensauce_script_function_get(long index);
long opensauce_script_function_find(char const *name);

/* how many globals there are (none but on an OpenSauce map), a name's index
(NONE), and one's type, name and starting value */
short opensauce_script_global_count(void);
short opensauce_script_global_find(char const *name);
short opensauce_script_global_type(short index);
char const *opensauce_script_global_name(short index);
long opensauce_script_global_initial(short index);

/* one of OpenSauce's boolean globals, as the map's scripts last set it
(otherwise, where the map has none: not an OpenSauce map, or its scripts
don't run) */
boolean opensauce_script_global_boolean(char const *name, boolean otherwise);

/* Halo PC's globals a map's scripts name (opensauce_scripts.c), counted
with OpenSauce's: none taken, then while the map's scripts load, up to room
of them taken as they are named (opensauce_script_global_find), then no more */
void opensauce_script_globals_reset(void);
void opensauce_script_globals_collect(short room);

/* an OpenSauce map's tags loaded: its runtime values (runtime_integer_*,
runtime_vector_*) claimed in the game state, all 0 */
void opensauce_scripts_map_loaded(void);
/* a new game of the map (game_initialize_for_new_map: its start, Restart
Level, a revert with no checkpoint, a playlist's next game): the runtime
values all 0 again, as OpenSauce's InitializeForNewMap */
void opensauce_scripts_initialize_for_new_map(void);
/* a map unloaded: what the functions kept starts over */
void opensauce_scripts_map_unloaded(void);
/* a game state loaded (a checkpoint's revert, a saved game): the runtime
values as they were saved */
void opensauce_scripts_game_state_loaded(void);

#else

static __inline long opensauce_script_function_count(void) { return 0; }
static __inline struct hs_function_definition *opensauce_script_function_get(long index) { (void)index; return 0; }
static __inline long opensauce_script_function_find(char const *name) { (void)name; return -1; }
static __inline short opensauce_script_global_count(void) { return 0; }
static __inline short opensauce_script_global_find(char const *name) { (void)name; return -1; }
static __inline short opensauce_script_global_type(short index) { (void)index; return 0; }
static __inline char const *opensauce_script_global_name(short index) { (void)index; return ""; }
static __inline long opensauce_script_global_initial(short index) { (void)index; return 0; }
static __inline boolean opensauce_script_global_boolean(char const *name, boolean otherwise)
{
	(void)name;
	return otherwise;
}
static __inline void opensauce_script_globals_reset(void) { }
static __inline void opensauce_script_globals_collect(short room) { (void)room; }
static __inline void opensauce_scripts_map_loaded(void) { }
static __inline void opensauce_scripts_initialize_for_new_map(void) { }
static __inline void opensauce_scripts_map_unloaded(void) { }
static __inline void opensauce_scripts_game_state_loaded(void) { }

#endif

#endif
