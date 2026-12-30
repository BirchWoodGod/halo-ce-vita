/*
GAME_STATE_TAIL.H

The CPU game state's unused tail (game_state_port_cpu_region): the bytes
past every allocation, which every checkpoint, revert and saved game carries
whole. No game_state_malloc call takes them, so the allocation checksum and
every older saved game stay as they were. The port's parts share them so:

  the head, from the first 16-byte boundary past the allocations:
    0 to 1,155       an OpenSauce map's lightmap and sky sets and its
                     scripts' runtime values (opensauce.h), while one is
                     loaded
    2,048 to 4,943   scripts' nav points past the Xbox's 4 per local player
                     (source/interface/hud_nav_points.c)
    up to 8,192      the head's end (GAME_STATE_TAIL_HEAD_BYTES)

  the end, down from the tail's last byte: an MCC map's checkpoint footer,
  its object names and its script threads (or a Halo 3 level's live
  grenades in the threads' place), and below the threads an MCC map's
  larger squad and platoon arrays (port/common/mcc/game/mcc_checkpoint.c).
  None of it comes below the head's end.

Each part checks its own room, and keeps a magic word of its own so a saved
game from before it (whose tail has none of it) loads with that part empty.
*/

#ifndef __GAME_STATE_TAIL_H
#define __GAME_STATE_TAIL_H

enum
{
	GAME_STATE_TAIL_NAV_POINTS_OFFSET = 2048,
	GAME_STATE_TAIL_HEAD_BYTES = 8192,
};

/* the head's start: the first 16-byte boundary past the allocations */
#define GAME_STATE_TAIL_HEAD(used) (((used) + 15) & ~15UL)

#endif /* __GAME_STATE_TAIL_H */
