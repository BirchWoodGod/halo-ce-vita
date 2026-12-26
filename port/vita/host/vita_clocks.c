/*
VITA_CLOCKS.C

The clocks by what the game is doing (Sierra-III's battery handoff, Oct 21
2026): play at the top clocks main has always asked for (444/222/222/166,
from Bruno Santana's build: ARM, bus, GPU, crossbar), lower ones where
nothing waits on the CPU or the GPU. The device decides when
(d3d8_gxm.c clocks_governor: the menus, pause and loading screens after a
second of them, play at once); this sets them.

  play     main's floors, raised to and never lowered from more (a PSVshell
           or other overclocking plugin's 500 MHz stays)
  loading  the GPU and crossbar at idle's, the ARM and bus at play's (the
           load is the CPU's work: a slower CPU would only make it longer)
  idle     HALO_CLOCK_IDLE=arm/bus/gpu/xbar (default 333/222/111/111, the
           system's own for a game)

No clock is ever set below the one found at start: an overclocking
plugin's choice stands, and the idle clocks are then at most what the
system gave the game.

The battery's charge goes to halo.log once a minute (vita_host_battery_log,
from the heartbeat thread), so a tester's log shows the drain:
HALO_BATTERY_LOG=1 on, 0 off; unset (the Dev tab's Battery log: Auto), on
in a pre-release build (an insider's, a beta's), off in a release.
*/

#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>
#include <psp2/rtc.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "vita_host.h"
#include "vita_version.h"

/* the clocks of each level: ARM, bus, GPU, crossbar */
static int found[4], play[4], loading[4], idle[4];
static int current = -1, started;

static int at_least(int value, int floor)
{
	return value > floor ? value : floor;
}

void vita_host_clocks_start(void)
{
	found[0] = scePowerGetArmClockFrequency();
	found[1] = scePowerGetBusClockFrequency();
	found[2] = scePowerGetGpuClockFrequency();
	found[3] = scePowerGetGpuXbarClockFrequency();
	/* the clocks the game needs as floors: raised to them, never lowered
	from more (a 500 MHz profile of PSVshell or another overclocking plugin
	stays; 444/222/222/166 are the system's highest otherwise) - from
	Bruno Santana's modified build. Asked for always, even when found
	already there: on the dev Vita (2026-12-08) every other launch found the
	GPU at 222 still from the game before, asked nothing, and the system then
	put it back to its own 111 for the whole game (the GPU's time doubled) */
	scePowerSetArmClockFrequency(at_least(found[0], 444));
	scePowerSetBusClockFrequency(at_least(found[1], 222));
	scePowerSetGpuClockFrequency(at_least(found[2], 222));
	scePowerSetGpuXbarClockFrequency(at_least(found[3], 166));
	play[0] = at_least(scePowerGetArmClockFrequency(), at_least(found[0], 444));
	play[1] = at_least(scePowerGetBusClockFrequency(), at_least(found[1], 222));
	play[2] = at_least(scePowerGetGpuClockFrequency(), at_least(found[2], 222));
	play[3] = at_least(scePowerGetGpuXbarClockFrequency(), at_least(found[3], 166));
	current = VITA_CLOCKS_PLAY;
	started = 1;
}

/* (at the first change, once env.txt is read) the lower levels' clocks */
static void lower_clocks_configure(void)
{
	static int configured;
	const char *setting = getenv("HALO_CLOCK_IDLE");
	int wanted[4] = { 333, 222, 111, 111 }, index;
	char message[160];

	if (configured)
		return;
	configured = 1;
	if (setting)
		sscanf(setting, "%d/%d/%d/%d", &wanted[0], &wanted[1], &wanted[2], &wanted[3]);
	for (index = 0; index < 4; index++)
	{
		/* (never below what the system gave, never above play's) */
		idle[index] = at_least(wanted[index], found[index]);
		if (idle[index] > play[index])
			idle[index] = play[index];
		loading[index] = index < 2 ? play[index] : idle[index];
	}
	snprintf(message, sizeof(message), "clocks: found %d/%d/%d/%d at start; play %d/%d/%d/%d, idle %d/%d/%d/%d",
		found[0], found[1], found[2], found[3], play[0], play[1], play[2], play[3], idle[0], idle[1], idle[2], idle[3]);
	vita_host_log(message);
}

void vita_host_clocks_set(int level)
{
	static const char *const names[3] = { "play", "loading", "idle" };
	const int *clocks;
	unsigned long long before;
	char message[128];

	if (!started || level == current || level < VITA_CLOCKS_PLAY || level > VITA_CLOCKS_IDLE)
		return;
	lower_clocks_configure();
	clocks = level == VITA_CLOCKS_PLAY ? play : level == VITA_CLOCKS_LOADING ? loading : idle;
	before = sceKernelGetProcessTimeWide();
	/* (up: the bus before what runs on it; down: after) */
	if (level < current)
	{
		scePowerSetBusClockFrequency(clocks[1]);
		scePowerSetGpuXbarClockFrequency(clocks[3]);
		scePowerSetGpuClockFrequency(clocks[2]);
		scePowerSetArmClockFrequency(clocks[0]);
	}
	else
	{
		scePowerSetArmClockFrequency(clocks[0]);
		scePowerSetGpuClockFrequency(clocks[2]);
		scePowerSetGpuXbarClockFrequency(clocks[3]);
		scePowerSetBusClockFrequency(clocks[1]);
	}
	current = level;
	snprintf(message, sizeof(message), "clocks: %s, %d/%d/%d/%d now (set in %llu us)", names[level],
		scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency(),
		scePowerGetGpuXbarClockFrequency(), (unsigned long long)(sceKernelGetProcessTimeWide() - before));
	vita_host_log(message);
}

/* (the heartbeat thread) the clocks of the level the game is at asked for
again when the system has lowered one under it since (see
vita_host_clocks_start), said in halo.log */
void vita_host_clocks_check(void)
{
	const int *clocks;
	int now[4];
	char message[160];

	if (!started || current < VITA_CLOCKS_PLAY || current > VITA_CLOCKS_IDLE)
		return;
	if (current != VITA_CLOCKS_PLAY)
		lower_clocks_configure();
	clocks = current == VITA_CLOCKS_PLAY ? play : current == VITA_CLOCKS_LOADING ? loading : idle;
	now[0] = scePowerGetArmClockFrequency();
	now[1] = scePowerGetBusClockFrequency();
	now[2] = scePowerGetGpuClockFrequency();
	now[3] = scePowerGetGpuXbarClockFrequency();
	if (now[0] >= clocks[0] && now[1] >= clocks[1] && now[2] >= clocks[2] && now[3] >= clocks[3])
		return;
	if (now[0] < clocks[0])
		scePowerSetArmClockFrequency(clocks[0]);
	if (now[1] < clocks[1])
		scePowerSetBusClockFrequency(clocks[1]);
	if (now[2] < clocks[2])
		scePowerSetGpuClockFrequency(clocks[2]);
	if (now[3] < clocks[3])
		scePowerSetGpuXbarClockFrequency(clocks[3]);
	snprintf(message, sizeof(message), "clocks: found %d/%d/%d/%d under the level's %d/%d/%d/%d, asked again: %d/%d/%d/%d now",
		now[0], now[1], now[2], now[3], clocks[0], clocks[1], clocks[2], clocks[3], scePowerGetArmClockFrequency(),
		scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency(), scePowerGetGpuXbarClockFrequency());
	vita_host_log(message);
}

/* (the heartbeat thread, every 2 s) a line a minute: the charge in percent
and mAh, what went since the last line, the voltage, the charger, the
clocks' level */
void vita_host_battery_log(void)
{
	static const char *const names[3] = { "play", "loading", "idle" };
	static unsigned long long last;
	static int last_capacity = -1;
	unsigned long long now = sceKernelGetProcessTimeWide();
	const char *setting = getenv("HALO_BATTERY_LOG");
	int on = setting && setting[0] ? atoi(setting) != 0 : strchr(HALO_VITA_VERSION, '-') != NULL;
	int percent, capacity, full, volts, charging, online;
	char since[48], message[224];

	if (!on || (last && now - last < 60000000ULL))
		return;
	percent = scePowerGetBatteryLifePercent();
	capacity = scePowerGetBatteryRemainCapacity();
	full = scePowerGetBatteryFullCapacity();
	volts = scePowerGetBatteryVolt();
	charging = scePowerIsBatteryCharging();
	online = scePowerIsPowerOnline();
	if (last && last_capacity >= 0 && capacity >= 0)
		snprintf(since, sizeof(since), ", %+d mAh in %.1f min", capacity - last_capacity, (now - last) / 60000000.0);
	else
		since[0] = 0;
	snprintf(message, sizeof(message), "battery: %d%%, %d of %d mAh%s, %d.%03d V, %s, clocks %s %d/%d/%d/%d, up %llu min",
		percent, capacity, full, since, volts / 1000, volts % 1000,
		charging ? "charging" : online ? "on the charger" : "on battery", current >= 0 ? names[current] : "unset",
		scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency(),
		scePowerGetGpuXbarClockFrequency(), now / 60000000ULL);
	vita_host_log(message);
	last = now;
	last_capacity = capacity;
}

/* (the Delta Guide's battery, platform_power_state) 1 on the battery, 2
charging (or on the charger, full), and the charge in percent (-1 when the
system does not say) */
int vita_host_power_state(int *percent)
{
	int life = scePowerGetBatteryLifePercent();

	*percent = life >= 0 && life <= 100 ? life : -1;
	return scePowerIsBatteryCharging() || scePowerIsPowerOnline() ? 2 : 1;
}

/* (linked as localtime, --wrap=localtime: the C library's gives a wrong
date on the Vita - a screenshot's name read 1965) a moment's local time from
the system's clock and its time zone, worked out here */
struct tm *__wrap_localtime(const time_t *moment)
{
	static struct tm out;
	long long seconds = (long long)*moment, days, era, day_of_era, year_of_era, day_of_year, month_index;
	SceRtcTick utc, local;

	/* (ticks are microseconds since 0001-01-01; 1970's is 62135596800 s on) */
	if (seconds > -62135596800ll)
	{
		utc.tick = (unsigned long long)(seconds + 62135596800ll) * 1000000ull;
		if (sceRtcConvertUtcToLocalTime(&utc, &local) >= 0)
			seconds = (long long)(local.tick / 1000000ull) - 62135596800ll;
	}
	days = seconds >= 0 ? seconds / 86400 : -((-seconds + 86399) / 86400);
	seconds -= days * 86400;
	memset(&out, 0, sizeof(out));
	out.tm_hour = (int)(seconds / 3600);
	out.tm_min = (int)(seconds / 60 % 60);
	out.tm_sec = (int)(seconds % 60);
	out.tm_wday = (int)((days % 7 + 11) % 7); /* (1970-01-01 was a Thursday) */
	/* (the civil date of a day count: 400-year eras from 0000-03-01) */
	days += 719468;
	era = (days >= 0 ? days : days - 146096) / 146097;
	day_of_era = days - era * 146097;
	year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
	day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
	month_index = (5 * day_of_year + 2) / 153;
	out.tm_mday = (int)(day_of_year - (153 * month_index + 2) / 5 + 1);
	out.tm_mon = (int)(month_index < 10 ? month_index + 2 : month_index - 10);
	out.tm_year = (int)(year_of_era + era * 400 + (out.tm_mon < 2)) - 1900;
	{
		static const short before[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
		int year = out.tm_year + 1900;
		int leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;

		out.tm_yday = before[out.tm_mon] + out.tm_mday - 1 + (leap && out.tm_mon > 1);
	}
	return &out;
}
