/*
VITA_ALIGNMENT_CHECK.C

(configure.py --vita-alignment-check, a test build) Each place in the game's
hot directories that read or wrote through a pointer less aligned than its
type, once, in halo.log: "alignment: pointer A at CODE". A run starts with one
made on purpose (alignment_check_self_test), without which a log with none
would say nothing. The Cortex-A9 faults on such a VLDR, LDRD or LDM, which the compiler
may use once it takes these units' pointers as aligned (configure.py
--vita-aligned hot); Vita3K does not fault, so the places are looked for
there with this build. The code's address is named by warthog.map.
*/

#include <stdint.h>
#include <stdio.h>

#include "vita_host.h"

#define PLACES 512

static uintptr_t places[PLACES];
static int place_count;

static void alignment_place(uintptr_t pointer, uintptr_t code)
{
	char line[96];
	int index, count = __atomic_load_n(&place_count, __ATOMIC_ACQUIRE);

	for (index = 0; index < count && index < PLACES; index++)
		if (places[index] == code)
			return;
	index = __atomic_fetch_add(&place_count, 1, __ATOMIC_ACQ_REL);
	if (index >= PLACES)
		return;
	places[index] = code;
	snprintf(line, sizeof(line), "alignment: pointer %08lx at %08lx", (unsigned long)pointer, (unsigned long)code);
	vita_host_log(line);
}

void __ubsan_handle_type_mismatch_minimal(uintptr_t pointer)
{
	alignment_place(pointer, (uintptr_t)__builtin_return_address(0));
}

void __ubsan_handle_alignment_assumption_minimal(void)
{
	alignment_place(0, (uintptr_t)__builtin_return_address(0));
}
