/*
SHADOWRUN_TEST_CARRY.H

A test's switch (HALO_SHADOWRUN_TEST_CARRY): the first local player walks
the artifact to its capture point (port/common/modes/shadowrun/game/shadowrun_test_carry.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef SHADOWRUN_TEST_CARRY_H
#define SHADOWRUN_TEST_CARRY_H

/* (player_control.c, after the buy menu's) the local player's stick and
buttons, when the switch is set */
void shadowrun_test_carry_input(short local_player_index, real *throttle_forward, real *throttle_left,
	unsigned long *unit_control_flags);

#endif
