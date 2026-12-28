/*
MAP_FACTS.H

What a multiplayer map's own file says about it, for the menus' Select Map
(port/common/ui/game/menu_map_select.c): its size, its spawn points, the
vehicles it places (how many of each kind, in each game type), and the game
types its flags make room for. Read from the map's header, tag index and
scenario only, never the whole map: a Halo PC or Custom Edition map's tag
data is read from the file, an Xbox map's (the Xbox's own and the packs',
compressed) expanded up to it. map_facts.c.

The reading is done on a thread of its own, one map at a time, the map
asked for last first, and kept for the run by the file's path and size,
so the menus never wait for it. Plain types only: the game's units
call it.
*/

#ifndef MAP_FACTS_H
#define MAP_FACTS_H

enum
{
	/* the file could not be read, or is not a map this reads */
	MAP_FACTS_NONE,
	/* asked for: being read, or waiting its turn */
	MAP_FACTS_LOADING,
	MAP_FACTS_READY,
};

/* the vehicles' kinds, by their tags' names (as game_engine.c's
game_engine_variant_vehicle_type tells them apart) */
enum
{
	MAP_FACTS_WARTHOG,
	MAP_FACTS_ROCKET_WARTHOG,
	MAP_FACTS_GHOST,
	MAP_FACTS_SCORPION,
	MAP_FACTS_BANSHEE,
	MAP_FACTS_TURRET,
	MAP_FACTS_OTHER_VEHICLE,
	MAP_FACTS_VEHICLE_KINDS
};

/* the game types (a Custom Edition vehicle's spawn flags have the first
four, in this order) */
enum
{
	MAP_FACTS_SLAYER,
	MAP_FACTS_CTF,
	MAP_FACTS_KING,
	MAP_FACTS_ODDBALL,
	MAP_FACTS_RACE,
	MAP_FACTS_GAME_TYPES
};

struct map_facts
{
	int state;
	/* the file's size in bytes (as it is on the disk: an Xbox map's
	compressed) */
	unsigned int file_size;
	/* whether its scenario was read (the rest below are 0 when not) */
	int scenario_read;
	/* its player spawn points */
	int spawns;
	/* the vehicles each game type places by the map's own placements (the
	Xbox's rule for its maps: no rocket warthog or banshee of the map's own;
	a Custom Edition map's: those whose spawn flags name the game type, every
	one in Race), and those any of them places */
	int vehicles[MAP_FACTS_GAME_TYPES][MAP_FACTS_VEHICLE_KINDS];
	int vehicles_any[MAP_FACTS_VEHICLE_KINDS];
	/* the game types its flags make room for (1 << MAP_FACTS_SLAYER...):
	Slayer always, CTF with flags, King with hills, Oddball with ball spawns,
	Race with a track */
	unsigned int game_types;
};

/* a map's facts by its path (the game's, d:\maps_ce\foo.map): READY with
them, else LOADING (asking starts the reading) or NONE. Never waits. */
int map_facts_get(const char *path, struct map_facts *facts);

#endif
