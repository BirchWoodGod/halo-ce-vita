/*
TRACE.C

The call trace's printing and memory (tools/test_render_device_calltrace.py),
built without the game's headers: the game's prefix header reroutes the C
library (memset to csmemset, printf), which the stand-ins below replace.
*/

#define _GNU_SOURCE
#include <stdarg.h>
#include <stdio.h>
#include <sys/mman.h>

void trace(char const *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	vprintf(format, arguments);
	va_end(arguments);
	fflush(stdout);
}

/* a note outside the trace (stderr): what the harness checks across files,
such as the layouts each moved file makes */
void trace_note(char const *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	vfprintf(stderr, format, arguments);
	va_end(arguments);
}

/* memory at a fixed host address (inside the Xbox address window, so that
xbox_address takes what the stand-ins make) */
void *trace_map(unsigned long long at, unsigned long bytes)
{
#ifdef MAP_FIXED_NOREPLACE
	return mmap((void *)at, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
#else
	return mmap((void *)at, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0);
#endif
}

/* (the game's pow is its own: halo_pow) */
double trace_pow(double base, double exponent)
{
	extern double pow(double, double);

	return pow(base, exponent);
}

/* (and its cos and sin: halo_cos and halo_sin) */
double trace_cos(double angle)
{
	extern double cos(double);

	return cos(angle);
}

double trace_sin(double angle)
{
	extern double sin(double);

	return sin(angle);
}
