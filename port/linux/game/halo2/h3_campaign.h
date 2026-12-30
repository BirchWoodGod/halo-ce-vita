/*
H3_CAMPAIGN.H

A Halo 3 mission's squads placed as its own scripts place them
(h3_campaign.c). A Halo 3 level here (h3_level.c) has this engine's
encounters made from Halo 3's squads (h3_characters.c); nothing runs Halo
3's scripts. This file reads the mission's script trees from the player's
map as the level is made and, while it is played, walks the parts of them
that decide when a squad appears: sleep_until on a trigger volume the
player enters, on a squad's living count, on a script global; wake, sleep,
set, if, a static script's call; ai_place, ai_erase, ai_kill,
ai_allegiance and switch_zone_set. Every other function is skipped (a
statement) or unknown (a value: a wait on an unknown value passes at
once), so cutscenes, objectives, dialogue, vehicles and command scripts do
not happen. Unknown on purpose: the counts of squads that are all vehicles'
crews (never made here), a global only command scripts set, and the
missions' own "is the cutscene played" scripts answer no.

A mission is played a structure BSP at a time (h3_level.c makes one). The
zone set the scripts and the zone sets' trigger volumes switch to says
which BSPs Halo 3 has loaded; when the player stands in another of them
than the one made, the level is made again on it with the player where he
stood, the scripts going on where they were. A death there begins that BSP
again with the scripts as they were when he came into it.

Switches: HALO_H3_SCRIPTS=0 (nothing walked: no squad is placed),
HALO_H3_SEGMENTS=0 (the BSP never changes), HALO_H3_INSERTION=n (the
mission's insertion point), HALO_H3_AI_DEBUG=1|2 (logs), and for tests
HALO_H3_AI_AUTOWALK=ticks (the player put in the next trigger volume a
script waits for him in) with HALO_H3_AI_AUTOWALK_MEET=distance (then stood
that far from the first enemy squad placed).

Desktop only (PC, not the Vita, not the null renderer build): elsewhere
the calls do nothing.
*/

#ifndef __H3_CAMPAIGN_H
#define __H3_CAMPAIGN_H

#include "cseries.h"

#include <wchar.h>

struct h3_cache;

/* (the level's make) the mission's scripts, globals, trigger volumes and
squad groups read from its scenario (its tag data's address); nothing kept
if it has no scripts or HALO_H3_SCRIPTS=0 */
void h3_campaign_gather(
	struct h3_cache *cache,
	unsigned long scenario);
/* a level with no mission - a multiplayer level: its machines gathered alone, so that its automatic doors open */
void h3_campaign_gather_machines(
	struct h3_cache *cache);
/* (the network, h3_equipment.c's message) such a level's device groups its switches set: the host's word on group
which as an entry of 44 bytes (FALSE: no such group), and a client told one */
boolean h3_campaign_net_group_entry(
	int which,
	unsigned char *entry);
void h3_campaign_net_group_told(
	unsigned char const *entry);
/* (mpbots.c) the index'th switch a computer player shut in by its door may go to and press (FALSE past the last):
the place it is pressed from (x, y, z), and the door it opens (NONE for none) */
/* (h2_hud.c) the prompt of the control a player's unit would press now, its control's own words in UTF-8 (Halo 3's
button token in them); FALSE: none */
boolean h3_campaign_control_prompt(long unit_index, char *out, long size);
boolean h3_campaign_bot_switch(
	long index,
	float *place,
	long *door);

/* (the level's make) Halo 3's squad h3_squad is this engine's encounter
(NONE: not made) */
void h3_campaign_squad_encounter(
	long h3_squad,
	short encounter);

/* (the level's make) whether the mission's scripts ever place Halo 3's
squad h3_squad (TRUE when no scripts were gathered) */
boolean h3_campaign_squad_named(
	long h3_squad);

/* (the level's make) a named squad past the encounters' limit:
its team, starting locations (x, y, z, facing) and actor variants (the
level's actor palette's), placed in a finished squad's encounter when the
scripts place it */
void h3_campaign_spare_squad(
	long h3_squad,
	short team,
	long count,
	float const (*positions)[4],
	short const *variants);

/* (the level's make, ODST Firefight) the Firefight round and set
ranges of each of a squad's starting locations, in the order they were
made ({round first, round last, set first, set last}, {0, 0} any): only
those whose ranges hold are placed */
void h3_campaign_squad_conditions(
	long h3_squad,
	long count,
	short const (*conditions)[4]);

/* (the level's make) a squad made with an encounter of its own:
its places kept as well, so that its encounter can be lent to a spare
while the squad is not in play and given back (as a spare's) when the
scripts place it - encounters shared by the level's sections */
void h3_campaign_squad_places(
	long h3_squad,
	short team,
	long count,
	float const (*positions)[4],
	short const *variants);

/* (the level's make) nothing gathered, no squads: a level that is not a
mission's */
void h3_campaign_clear(void);

/* a tick of the game (hs_runtime.c) */
void h3_campaign_update(void);

/* (h2_ai_object_cannot_die, a Halo 3 level's) whether the mission's
scripts pinned the object's vitality: ai_cannot_die, object_cannot_die */
boolean h3_campaign_object_pinned(
	long object_index);

/* Halo 3's scenario kill triggers: read with the level (h3_level.c), applied
each tick (hs_runtime.c) */
struct h3_cache;
void h3_kill_volumes_gather(struct h3_cache *cache, unsigned long scenario);
void h3_kill_volumes_update(void);

/* a mission's own words on screen (h3_campaign_text.c): its chapter titles,
the HUD's objective line and the primary objectives, read with the level and
raised by the mission's scripts */
enum
{
	H3_CAMPAIGN_TEXT_OBJECTIVES_SHOW,
	H3_CAMPAIGN_TEXT_OBJECTIVES_FINISH,
	H3_CAMPAIGN_TEXT_OBJECTIVES_CLEAR
};

void h3_campaign_text_load(struct h3_cache *cache, unsigned long scenario);
void h3_campaign_text_clear(void);
long h3_campaign_text_title_named(char const *name, long index);
boolean h3_campaign_text_title_show(long title);
boolean h3_campaign_text_line_show(long title);
boolean h3_campaign_text_line(wchar_t const **words);
char const *h3_campaign_text_title_words(long title);
void h3_campaign_text_objectives(int what, long index);
long h3_campaign_text_objective_count(void);
wchar_t const *h3_campaign_text_objective(long index, boolean *shown, boolean *finished);
char const *h3_campaign_text_objective_words(long index);
void h3_campaign_text_nav_point(boolean on, long flag, float const *position, float offset);
void h3_campaign_text_checkpoint(boolean restore);
/* (the network, h3_equipment.c) the host's word on the text its scripts raised, for a co-op joiner: entry 'which' (0
to 16) as 44 bytes (FALSE: none), and a joiner told one */
boolean h3_campaign_text_net_entry(int which, unsigned char *entry);
void h3_campaign_text_net_told(unsigned char const *entry);
/* (the network, h3_equipment.c) a scripted sound call the host played, kept in slot 'which' (0 to 15) for its co-op
joiners, as 44 bytes (FALSE: none), and a joiner told one (played once) */
boolean h3_campaign_net_sound_entry(int which, unsigned char *entry);
void h3_campaign_net_sound_told(unsigned char const *entry);
/* (the network, h3_equipment.c) the scripts' looping sounds playing on the host, for its co-op joiners: slot 'which'
(0 to 15) as 44 bytes (FALSE: none), and a joiner told one (its loops made to match) */
boolean h3_campaign_net_loop_entry(int which, unsigned char *entry);
void h3_campaign_net_loop_told(unsigned char const *entry);
/* (the network, h3_equipment.c) the host's machines' positions and its scripts' named objects' states, for its co-op
joiners: entry 'which' (0 to 31) as 44 bytes (FALSE: none), a joiner told one, and each tick of a joiner its machines
and named objects made to match */
boolean h3_campaign_net_devices_entry(int which, unsigned char *entry);
void h3_campaign_net_devices_told(unsigned char const *entry);
void h3_campaign_coop_client_devices(void);
/* (h3_level_parts.inc, a structure BSP loaded, before the objects are connected to it) the items at rest with no floor
of it under them left out of the map, and those left out that have one put back */
void h3_campaign_park_objects(long bsp);
/* (the network, h3_equipment.c) the items the host has out of the map, for its co-op joiners: slot 'which' (0 to 63)
as 44 bytes (FALSE: none), and a joiner told one (its copies made to match) */
boolean h3_campaign_net_park_entry(int which, unsigned char *entry);
void h3_campaign_net_park_told(unsigned char const *entry);
void h3_campaign_text_draw(short local_player_index);

/* what a multiplayer level's scripts ask for, read without running them: a
function's calls with their constant arguments, and a trigger volume (its
forward, left and up axes, its corner, its size along each axis) */
enum
{
	H3_SCRIPT_CALL_ARGUMENTS = 8
};

struct h3_trigger_box
{
	char name[48];
	float axis[3][3], corner[3], extents[3];
};

long h3_script_calls_find(struct h3_cache *cache, unsigned long scenario, char const *function, long argument_count,
	unsigned long (*arguments)[H3_SCRIPT_CALL_ARGUMENTS], long maximum);
boolean h3_trigger_box_read(struct h3_cache *cache, unsigned long scenario, long index, struct h3_trigger_box *box);

#endif
