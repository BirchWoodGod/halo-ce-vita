/*
VITA_COMPARE.H

A few words compared in place, for the render worker's tests of a draw's
small keys against the last draw's (a texture's control words, a stage's
sampler state, the stencil, the viewport): each was a call of memcmp, twenty
a draw, most of whose cost was the call. The same answer as memcmp's != 0.
The words are read from any address, as vita_memory_compare.c reads them.
*/

#ifndef VITA_COMPARE_H
#define VITA_COMPARE_H

#include <stdint.h>

typedef uint32_t __attribute__((aligned(1), may_alias)) vita_word_any;

/* whether count 32-bit words at first and at second differ in any bit */
static inline __attribute__((always_inline)) int vita_words_differ(const void *first, const void *second,
	unsigned int count)
{
	const vita_word_any *a = (const vita_word_any *)first, *b = (const vita_word_any *)second;
	uint32_t difference = 0;
	unsigned int index;

	for (index = 0; index < count; index++)
		difference |= a[index] ^ b[index];
	return difference != 0;
}

#endif
