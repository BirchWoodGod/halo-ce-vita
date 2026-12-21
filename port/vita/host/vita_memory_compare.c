/*
VITA_MEMORY_COMPARE.C

memcmp in place of the C library's, which compares a word at a time in a
seven-instruction loop, and a byte at a time when either address is not a
multiple of four. The renderer compares the states, keys and constants of
every draw with the last one's: a fifth of the render worker's work in a b30
fight. Here 32 bytes a turn, from any address (the Cortex-A9 loads a word
from any address of ordinary memory; no LDRD or LDM, which need a multiple
of four). The result's sign is the C library's: the first differing byte's.
*/

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef uint32_t __attribute__((aligned(1), may_alias)) word_any;

__attribute__((optimize("O2", "no-tree-loop-distribute-patterns"), hot))
int memcmp(const void *first, const void *second, size_t size)
{
	const unsigned char *a = (const unsigned char *)first, *b = (const unsigned char *)second;

	while (size >= 32)
	{
		const word_any *x = (const word_any *)a, *y = (const word_any *)b;

		__builtin_prefetch(a + 64);
		__builtin_prefetch(b + 64);
		if (((x[0] ^ y[0]) | (x[1] ^ y[1]) | (x[2] ^ y[2]) | (x[3] ^ y[3])))
			break;
		if (((x[4] ^ y[4]) | (x[5] ^ y[5]) | (x[6] ^ y[6]) | (x[7] ^ y[7])))
			break;
		a += 32;
		b += 32;
		size -= 32;
	}
	while (size >= 4)
	{
		uint32_t x = *(const word_any *)a, y = *(const word_any *)b;

		if (x != y)
		{
			/* (the lowest address's byte first) */
			x = __builtin_bswap32(x);
			y = __builtin_bswap32(y);
			return x < y ? -1 : 1;
		}
		a += 4;
		b += 4;
		size -= 4;
	}
	while (size--)
	{
		int difference = (int)*a++ - (int)*b++;

		if (difference)
			return difference;
	}
	return 0;
}
