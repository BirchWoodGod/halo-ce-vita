/*
H3_MAKE_PORTABLE.H

The Halo 3 level make's sorts and float maths, the same on every machine
(#4383). The make's output is to be the same bytes from one run to the next
and from one machine to another: a server on Linux and a player on a Mac
make the same level.

Two things the C library does its own way:
- qsort's order of items that compare equal. Apple's and glibc's differ,
  and a make that sorts by a key with ties came out in another order on
  each. Here every sort the make does is a merge sort of its own, which
  keeps equals in the order given: the same order everywhere.
- the float functions (sinf, atan2f, powf...). Apple's and glibc's differ
  in the last bit for some inputs, and so did the made tags (a Mac's
  Guardian and a Linux server's in 115 bytes of one machine's tag and in
  about 30 effects). Here each goes through
  the double function and is rounded to float once: both libraries give
  the double nearest the true value, or one next to it, which round to
  the same float.

Included last, after the system's headers, by the units that make a level.
*/

#ifndef __H3_MAKE_PORTABLE_H
#define __H3_MAKE_PORTABLE_H

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------- the sort */

enum { H3_MAKE_SORT_RUN = 8 };

static void h3_make_sort_range(unsigned char *base, unsigned char *temp, size_t count, size_t size,
	int (*compare)(void const *, void const *))
{
	size_t half, i, j, k;

	if (count < 2)
		return;
	/* (a short run: insertion, which keeps equals in order too) */
	if (count <= H3_MAKE_SORT_RUN)
	{
		for (i = 1; i < count; i++)
		{
			j = i;
			if (compare(base + (j - 1) * size, base + i * size) <= 0)
				continue;
			memcpy(temp, base + i * size, size);
			while (j > 0 && compare(base + (j - 1) * size, temp) > 0)
			{
				memcpy(base + j * size, base + (j - 1) * size, size);
				j--;
			}
			memcpy(base + j * size, temp, size);
		}
		return;
	}
	half = count / 2;
	h3_make_sort_range(base, temp, half, size, compare);
	h3_make_sort_range(base + half * size, temp, count - half, size, compare);
	if (compare(base + (half - 1) * size, base + half * size) <= 0)
		return;
	/* (the two halves merged into temp, the left's first among equals;
	what is left of the right half is already where it belongs) */
	i = 0, j = half, k = 0;
	while (i < half && j < count)
	{
		if (compare(base + j * size, base + i * size) < 0)
			memcpy(temp + k * size, base + j * size, size), j++;
		else
			memcpy(temp + k * size, base + i * size, size), i++;
		k++;
	}
	while (i < half)
		memcpy(temp + k * size, base + i * size, size), i++, k++;
	memcpy(base, temp, k * size);
}

/* qsort's arguments; equals stay in the order given */
static void h3_make_sort(void *base, size_t count, size_t size, int (*compare)(void const *, void const *))
{
	unsigned char *temp;

	if (count < 2 || !size)
		return;
	temp = malloc(count * size);
	if (!temp)
	{
		/* (no room for the merge: insertion alone, slow but in order) */
		unsigned char one[256];
		unsigned char *key = size <= sizeof(one) ? one : NULL;
		size_t i, j;

		if (!key)
		{
			(qsort)(base, count, size, compare);
			return;
		}
		for (i = 1; i < count; i++)
		{
			unsigned char *b = base;

			memcpy(key, b + i * size, size);
			for (j = i; j > 0 && compare(b + (j - 1) * size, key) > 0; j--)
				memcpy(b + j * size, b + (j - 1) * size, size);
			memcpy(b + j * size, key, size);
		}
		return;
	}
	h3_make_sort_range(base, temp, count, size, compare);
	free(temp);
}

#undef qsort
#define qsort(base, count, size, compare) h3_make_sort((base), (count), (size), (compare))

/* ---------- the float functions, through double */

static __inline__ float h3_make_sinf(float x) { return (float)sin((double)x); }
static __inline__ float h3_make_cosf(float x) { return (float)cos((double)x); }
static __inline__ float h3_make_tanf(float x) { return (float)tan((double)x); }
static __inline__ float h3_make_asinf(float x) { return (float)asin((double)x); }
static __inline__ float h3_make_acosf(float x) { return (float)acos((double)x); }
static __inline__ float h3_make_atanf(float x) { return (float)atan((double)x); }
static __inline__ float h3_make_atan2f(float y, float x) { return (float)atan2((double)y, (double)x); }
static __inline__ float h3_make_expf(float x) { return (float)exp((double)x); }
static __inline__ float h3_make_exp2f(float x) { return (float)exp2((double)x); }
static __inline__ float h3_make_logf(float x) { return (float)log((double)x); }
static __inline__ float h3_make_log2f(float x) { return (float)log2((double)x); }
static __inline__ float h3_make_log10f(float x) { return (float)log10((double)x); }
static __inline__ float h3_make_powf(float x, float y) { return (float)pow((double)x, (double)y); }
static __inline__ float h3_make_cbrtf(float x) { return (float)cbrt((double)x); }
static __inline__ float h3_make_hypotf(float x, float y) { return (float)hypot((double)x, (double)y); }
static __inline__ float h3_make_sinhf(float x) { return (float)sinh((double)x); }
static __inline__ float h3_make_coshf(float x) { return (float)cosh((double)x); }
static __inline__ float h3_make_tanhf(float x) { return (float)tanh((double)x); }

#undef sinf
#undef cosf
#undef tanf
#undef asinf
#undef acosf
#undef atanf
#undef atan2f
#undef expf
#undef exp2f
#undef logf
#undef log2f
#undef log10f
#undef powf
#undef cbrtf
#undef hypotf
#undef sinhf
#undef coshf
#undef tanhf
#define sinf(x) h3_make_sinf(x)
#define cosf(x) h3_make_cosf(x)
#define tanf(x) h3_make_tanf(x)
#define asinf(x) h3_make_asinf(x)
#define acosf(x) h3_make_acosf(x)
#define atanf(x) h3_make_atanf(x)
#define atan2f(y, x) h3_make_atan2f((y), (x))
#define expf(x) h3_make_expf(x)
#define exp2f(x) h3_make_exp2f(x)
#define logf(x) h3_make_logf(x)
#define log2f(x) h3_make_log2f(x)
#define log10f(x) h3_make_log10f(x)
#define powf(x, y) h3_make_powf((x), (y))
#define cbrtf(x) h3_make_cbrtf(x)
#define hypotf(x, y) h3_make_hypotf((x), (y))
#define sinhf(x) h3_make_sinhf(x)
#define coshf(x) h3_make_coshf(x)
#define tanhf(x) h3_make_tanhf(x)

#endif
