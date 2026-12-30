/*
OPENSAUCE_UNITS.H

OpenSauce's unit extensions (port/common/modes/opensauce/game/opensauce_units.c): on a map
with an OpenSauce header, a unit's tag may carry a mounted state, and its
seats may carry seat extensions (who may enter them, a boarding animation
with key frame actions, what a melee or a grenade does from them, a seat
another seat boards). OpenSauce lets bipeds have seats too. Nothing here
does anything on any other map: the calls from the game's own code give the
game's own answer there, and are empty where there are no OpenSauce maps.

The host decides: a boarding starts, a key frame's action is done, a seat is
taken by a boarder, only where the game's units think (a local game, or a
network game's host); a client plays what its host sends.
*/

#ifndef OPENSAUCE_UNITS_H
#define OPENSAUCE_UNITS_H

struct unit_datum;

/* the animation state functions of units.c for OpenSauce's own states
(boarding, ejecting, mounted: past the game's), one property at a time
(declared on every build: units.c names them, and the stubs below take them) */
enum
{
	_opensauce_unit_state_interruptable = 0,
	_opensauce_unit_state_loops,
	_opensauce_unit_state_weapon_ik,
	_opensauce_unit_state_vehicle_ik,
	_opensauce_unit_state_busy,
};

#if defined(HALO_CUSTOM_EDITION) && defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
#define OPENSAUCE_UNITS

/* whether the loaded map is OpenSauce's (opensauce_map_active): only then is
a unit's or a seat's extension read */
boolean opensauce_units_active(
	void);

/* whether units may take a biped's seats, and the AI be sent into them: an
OpenSauce map, and no machine in the game this machine hosts without
Delta's biped_seats (an older build would drop the seat entry) */
boolean opensauce_units_biped_seats_allowed(
	void);

/* each tick, before the objects update (game.c): every unit's boarding,
ejecting and mounted states step on (the host's) */
void opensauce_units_update(
	void);

/* units.c's unit_can_enter_seat on an OpenSauce map, as OpenSauce's: who is
in the seat (into *occupant_unit_index, if given) and whether unit_index
may take it */
boolean opensauce_units_can_enter_seat(
	long unit_index,
	long target_unit_index,
	short seat_index,
	long *occupant_unit_index);

boolean opensauce_units_state_property(
	short state,
	short property,
	short desired_state);

/* a unit's animation in one of those states reached a key frame, or its
end (units.c) */
void opensauce_units_animation_key_frame(
	long unit_index,
	boolean final);

/* a seated unit's grenade leaves its hand (units.c): TRUE if its seat's
extension planted it (or let it go) instead of the game's throw */
boolean opensauce_units_seated_grenade_release(
	long unit_index);

/* whether a seated unit's seat keeps it from throwing a grenade (units.c):
NONE where the game's own check (the weapon's) decides */
short opensauce_units_seat_prevents_grenade(
	long unit_index,
	long weapon_index);

/* a seated player's melee, from a seat that allows it (bipeds.c, each
tick) */
void opensauce_units_biped_seated_melee(
	long biped_index);

/* whether a biped rides another biped's seat on an OpenSauce map (bipeds.c):
then it is updated as a vehicle's rider, as OpenSauce has it */
boolean opensauce_units_rides_biped(
	long biped_index);

/* a unit with seats that is not a vehicle, on an OpenSauce map: the biped
whose seats a network client is told a rider took (network_objects.c) */
struct unit_datum *opensauce_units_seat_parent(
	long object_index);

/* whether a rider lives on when its vehicle dies (damage.c): its seat says
so */
boolean opensauce_units_rider_survives(
	long unit_index);

/* the AI's (actions.c, actor_perception.c, actors.c): whether an enemy
seated in a seat that boards the actor's own keeps it from leaving its
vehicle; whether an actor ignores another rider of its own parent; whether
an enemy attached to an actor's unit alarms it (a rider of its seats may
not) */
boolean opensauce_units_boarder_of(
	long unit_index,
	long other_unit_index);
boolean opensauce_units_ignores_seated(
	long unit_index,
	long other_unit_index);
boolean opensauce_units_rider_alarms(
	long rider_index);

#else
#define opensauce_units_active() FALSE
#define opensauce_units_biped_seats_allowed() FALSE
static __inline void opensauce_units_update(void) { }
static __inline boolean opensauce_units_can_enter_seat(long unit_index, long target_unit_index, short seat_index,
	long *occupant_unit_index)
{
	(void)unit_index;
	(void)target_unit_index;
	(void)seat_index;
	(void)occupant_unit_index;
	return FALSE;
}
static __inline boolean opensauce_units_state_property(short state, short property, short desired_state)
{
	(void)state;
	(void)property;
	(void)desired_state;
	return FALSE;
}
static __inline void opensauce_units_animation_key_frame(long unit_index, boolean final)
{
	(void)unit_index;
	(void)final;
}
static __inline boolean opensauce_units_seated_grenade_release(long unit_index)
{
	(void)unit_index;
	return FALSE;
}
static __inline short opensauce_units_seat_prevents_grenade(long unit_index, long weapon_index)
{
	(void)unit_index;
	(void)weapon_index;
	return NONE;
}
static __inline void opensauce_units_biped_seated_melee(long biped_index) { (void)biped_index; }
static __inline boolean opensauce_units_rides_biped(long biped_index)
{
	(void)biped_index;
	return FALSE;
}
static __inline struct unit_datum *opensauce_units_seat_parent(long object_index)
{
	(void)object_index;
	return NULL;
}
static __inline boolean opensauce_units_rider_survives(long unit_index)
{
	(void)unit_index;
	return FALSE;
}
static __inline boolean opensauce_units_boarder_of(long unit_index, long other_unit_index)
{
	(void)unit_index;
	(void)other_unit_index;
	return FALSE;
}
static __inline boolean opensauce_units_ignores_seated(long unit_index, long other_unit_index)
{
	(void)unit_index;
	(void)other_unit_index;
	return FALSE;
}
static __inline boolean opensauce_units_rider_alarms(long rider_index)
{
	(void)rider_index;
	return TRUE;
}
#endif

#endif
