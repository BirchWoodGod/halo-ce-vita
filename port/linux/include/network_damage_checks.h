/*
NETWORK_DAMAGE_CHECKS.H

The host's stricter checks of its clients' hit reports (port/linux/game/
network_damage.c), each a dedicated server's setting (server/docs/
settings.md, the hit_ settings): every one off unless set, the host then
checking a report as it always has. Nothing here goes on the wire: each is
the host's own judgment of a report it already gets.

- region: a headshot (a hit on any material that takes more than the
  body) checked by the host's own ray through its copy of the target, not
  taken on the client's word (a headshot where the impact was the chest
  becomes a body shot).
- shots: each shot's hit (not a grenade's, an explosion's, a melee blow's
  or a vehicle's) paid for by a shot the host saw that player fire; one
  that comes before its shot waits a few ticks for it.
- rate_percent, burst_milliseconds: how far a player's hits may outrun
  their weapons (200 and 3000 unless set: Halo's own margin and burst).
- aim_degrees: a shot's impact within this cone of where the host had the
  shooter aiming since it was fired (0 off).
- explosions: an explosion's epicenter on the path of a projectile the
  host had of that player's.
- melee: a melee blow from behind (an instant kill) decided from where the
  host has the striker, not where the client put them.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef NETWORK_DAMAGE_CHECKS_H
#define NETWORK_DAMAGE_CHECKS_H

#define NETWORK_DAMAGE_RATE_PERCENT_DEFAULT 200
#define NETWORK_DAMAGE_RATE_PERCENT_MINIMUM 100
#define NETWORK_DAMAGE_RATE_PERCENT_MAXIMUM 400
#define NETWORK_DAMAGE_BURST_MILLISECONDS_DEFAULT 3000
#define NETWORK_DAMAGE_BURST_MILLISECONDS_MINIMUM 250
#define NETWORK_DAMAGE_AIM_DEGREES_MAXIMUM 90

struct network_damage_checks
{
	int region;
	int shots;
	int rate_percent;
	int burst_milliseconds;
	int aim_degrees;
	int explosions;
	int melee;
};

/* every check off, the margin and burst Halo's own */
void network_damage_checks_default(struct network_damage_checks *checks);
/* the host's checks from now on (pinned to their ranges) */
void network_damage_set_checks(struct network_damage_checks const *checks);
struct network_damage_checks const *network_damage_get_checks(void);

/* (game_events.c, from weapons.c) a trigger of the owner's (a unit, or a
vehicle's gunner or driver) made count projectiles: the host notes the shot
for its player */
void network_damage_note_shots(long owner_object_index, short count);

#endif
