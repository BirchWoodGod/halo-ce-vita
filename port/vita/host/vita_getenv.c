/*
VITA_GETENV.C

The settings' lookups kept. The game reads its settings from the
environment where it uses them, many of them every frame or every tick
(getenv from a HUD item's draw, a bot's step, a model's pass), and the C
library's getenv walks the whole environment comparing names: env.txt and
the host's own settings make that a hundred strings a call.

getenv is wrapped at the link (port/vita/build.py): a name's answer is kept
in a table by the name's hash and given again until the environment changes
(setenv, unsetenv and putenv, wrapped too, empty the table). The answers are
the library's own pointers, as before. HALO_GETENV_KEEP=0 in env.txt: every
call goes to the library, as before.

Threads: readers take no lock. A writer (a lookup's first answer, a change of
the environment) holds the one writer's flag and makes the sequence odd while
it writes; a reader that saw the sequence odd or changed asks the library.
*/

#include <stdlib.h>
#include <string.h>

char *__real_getenv(const char *name);
int __real_setenv(const char *name, const char *value, int overwrite);
int __real_unsetenv(const char *name);
int __real_putenv(char *string);

enum
{
	GETENV_SLOTS = 1024,
	GETENV_NAME = 44
};

static struct
{
	/* (the last byte is never written: a reader's compare ends inside the name whatever a writer does) */
	char name[GETENV_NAME];
	char *value;
} getenv_kept[GETENV_SLOTS];
static volatile unsigned long getenv_sequence;
static volatile long getenv_writer;
static int getenv_off;
/* (a --vita-perf-log build's line: the calls and those the table did not answer) */
unsigned long vita_getenv_calls, vita_getenv_asked;

static int getenv_write_begin(void)
{
	if (__atomic_exchange_n(&getenv_writer, 1, __ATOMIC_ACQUIRE))
		return 0;
	__atomic_store_n(&getenv_sequence, getenv_sequence + 1, __ATOMIC_RELEASE);
	return 1;
}

static void getenv_write_end(void)
{
	__atomic_store_n(&getenv_sequence, getenv_sequence + 1, __ATOMIC_RELEASE);
	__atomic_store_n(&getenv_writer, 0, __ATOMIC_RELEASE);
}

char *__wrap_getenv(const char *name)
{
	unsigned long hash = 2166136261UL, length = 0, sequence;
	char *value;

	vita_getenv_calls++;
	if (!name || getenv_off)
		return __real_getenv(name);
	while (name[length])
		hash = (hash ^ (unsigned char)name[length++]) * 16777619UL;
	if (length && length < GETENV_NAME - 1)
	{
		unsigned long slot = (hash ^ (hash >> 10)) & (GETENV_SLOTS - 1);

		sequence = __atomic_load_n(&getenv_sequence, __ATOMIC_ACQUIRE);
		if (!(sequence & 1) && !strcmp(getenv_kept[slot].name, name))
		{
			value = getenv_kept[slot].value;
			if (__atomic_load_n(&getenv_sequence, __ATOMIC_ACQUIRE) == sequence)
				return value;
		}
		vita_getenv_asked++;
		value = __real_getenv(name);
		if (getenv_write_begin())
		{
			memcpy(getenv_kept[slot].name, name, length + 1);
			getenv_kept[slot].value = value;
			getenv_write_end();
		}
		return value;
	}
	vita_getenv_asked++;
	return __real_getenv(name);
}

/* the environment changes: the table emptied around the library's call (a writer waits its turn: changes are rare
and short) */
static void getenv_change_begin(void)
{
	while (!getenv_write_begin())
		;
	memset(getenv_kept, 0, sizeof(getenv_kept));
}

static void getenv_change_end(void)
{
	char *setting = __real_getenv("HALO_GETENV_KEEP");

	getenv_off = setting && *setting == '0';
	getenv_write_end();
}

int __wrap_setenv(const char *name, const char *value, int overwrite)
{
	int result;

	getenv_change_begin();
	result = __real_setenv(name, value, overwrite);
	getenv_change_end();
	return result;
}

int __wrap_unsetenv(const char *name)
{
	int result;

	getenv_change_begin();
	result = __real_unsetenv(name);
	getenv_change_end();
	return result;
}

int __wrap_putenv(char *string)
{
	int result;

	getenv_change_begin();
	result = __real_putenv(string);
	getenv_change_end();
	return result;
}
