/*
KING_STATE_FUZZ.C

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later

libFuzzer's entry for the size of a host's King of the Hill state
(opence_wire_king_state_plain, tools/test_host_fuzz.py builds it): each
input's first two bytes are a plain size to try (little-endian), the rest
the state, in an allocation of its own size (so that a read past it is
caught). It is tried at that plain size, at the size of the 128-slot
state this build's PCs send, and at 20 bytes less than its own: the answer
is the plain size or -1, and a block's hills are 0 to 4.
*/

#include "../../../../port/linux/include/halo_port_limits.h"
#include "../../../../source/networking/opence_wire.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* the plain King state at the network's 128 slots: score and score_tick
(4 bytes a slot), who is on the hill (1 a slot), then the hill (284) */
#define KING_STATE_WIRE_SIZE (128 * 4 * 2 + 128 + 284)

static void try_plain(unsigned char const *state, long size, long plain_size)
{
	struct opence_wire_king_hills hills;
	long result = opence_wire_king_state_plain(state, size, plain_size, &hills);

	if (result == -1)
		return;
	if (result != plain_size || plain_size <= 0)
		__builtin_trap();
	if (size == plain_size)
	{
		if (hills.count != 0)
			__builtin_trap();
	}
	else if (size != plain_size + OPENCE_WIRE_KING_HILLS_SIZE || hills.count < 0 ||
		hills.count > OPENCE_WIRE_KING_EXTRA_HILLS)
	{
		__builtin_trap();
	}
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	unsigned char *state;
	long state_size;

	if (size < 2)
		return 0;
	state_size = (long)size - 2;
	state = malloc(state_size ? (size_t)state_size : 1);
	if (!state)
		return 0;
	memcpy(state, data + 2, (size_t)state_size);
	try_plain(state, state_size, (long)(data[0] | (unsigned)data[1] << 8));
	try_plain(state, state_size, KING_STATE_WIRE_SIZE);
	try_plain(state, state_size, state_size - OPENCE_WIRE_KING_HILLS_SIZE);
	try_plain(state, state_size, state_size);
	free(state);
	return 0;
}
