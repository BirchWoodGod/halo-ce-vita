/*
ANDROID64_HANDHELD.C

What the app does for phones and handhelds each frame, beside the game.

The display's refresh rate follows FRAME RATE (display.max_fps): with 60 on
a 120 Hz panel the app asks Android for the panel's 60 Hz mode, so the
panel doesn't refresh twice for each frame drawn. DISPLAY and UNLIMITED
keep the fastest mode, as before. The activity picks the mode
(HaloActivity.followFrameRate); this only says what the game draws at,
when that changes.

Android's performance hints (Android 13 and later, where the device has
them): each frame says how long the game's thread worked on it, against
the time a frame has (FRAME RATE's, or the display's), so the system sets
the processor's clocks for the work there is rather than guessing.

The heat (tuning.heat_resolution, Android 11 and later): once a second the
app asks Android how close the device is to slowing itself down from heat
(its thermal headroom, 1.0 being where it does). Close for two seconds, the
game draws one step fewer lines (1080, 900, 720, 480: never under 480),
then one more step ten seconds later if it is still close; cooled for a
minute, one step back up. For the session only: display.resolution_limit
is never changed (d3d8_gl.c's screen_mode_choose asks android64_heat_lines).

Android's game modes (Android 12 and later, GameManager): the player picks
Battery or Performance for the game in the system's game settings or Game
Dashboard. In Battery mode the hints ask for power efficiency (Android 15)
and the heat steps down earlier. The system's own frame rate limit for the
mode applies as before (game_mode_config.xml).

A second screen (display.second_screen): what the game knows, five times
a second, for the app to draw on a dual-screen handheld's other panel
(port/linux/game/second_screen.c, SecondScreen.java).

The first start's picture settings by the GPU, which the app picks
(GpuPresets.java): written to config.toml on the first frame ever.

STEADY SPEED (tuning.sustained_performance) asks the activity for Android's
sustained performance mode, where the device has it.

Called on the game's thread at the end of platform_video_swap
(sdl_platform.c), once a frame. The activity's methods are found through
its own class, as in host_touch.c: the game's thread has only the system's
class loader. Android's native calls newer than the app's minimum (Android
9) are looked up in libandroid.so, so the app still starts where they
aren't.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_system.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>
#include <dlfcn.h>
#include <jni.h>
#include <math.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* the platform layer's (port/linux/src/port_config.c) */
unsigned long config_changes(void);
int config_boolean(const char *name);
long config_integer(const char *name);
int config_interpolation(void);
void platform_log(const char *format, ...) __attribute__((format(printf, 1, 2)));

void android64_handheld_frame(Uint64 waited_ns);
long android64_heat_lines(long lines);

/* ---------- the activity */

/* calls the activity's method of that name and signature, returning
nothing, with the arguments given; 0 if it isn't there (an older app) */
static int activity_call_void(const char *name, const char *signature, ...)
{
	JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
	jobject activity = env ? (jobject)SDL_GetAndroidActivity() : NULL;
	jclass activity_class;
	jmethodID method = NULL;

	if (!activity)
		return 0;
	activity_class = (*env)->GetObjectClass(env, activity);
	if (activity_class)
	{
		method = (*env)->GetMethodID(env, activity_class, name, signature);
		(*env)->DeleteLocalRef(env, activity_class);
	}
	if (method && !(*env)->ExceptionCheck(env))
	{
		va_list arguments;

		va_start(arguments, signature);
		(*env)->CallVoidMethodV(env, activity, method, arguments);
		va_end(arguments);
	}
	/* (a pending Java exception would break the thread's next JNI call) */
	if ((*env)->ExceptionCheck(env))
	{
		(*env)->ExceptionClear(env);
		method = NULL;
	}
	(*env)->DeleteLocalRef(env, activity);
	return method != NULL;
}

/* the activity's method of that name taking nothing and returning an int;
fallback if it isn't there */
static int activity_call_int(const char *name, int fallback)
{
	JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
	jobject activity = env ? (jobject)SDL_GetAndroidActivity() : NULL;
	jclass activity_class;
	jmethodID method = NULL;
	int value = fallback;

	if (!activity)
		return fallback;
	activity_class = (*env)->GetObjectClass(env, activity);
	if (activity_class)
	{
		method = (*env)->GetMethodID(env, activity_class, name, "()I");
		(*env)->DeleteLocalRef(env, activity_class);
	}
	if (method && !(*env)->ExceptionCheck(env))
		value = (int)(*env)->CallIntMethod(env, activity, method);
	if ((*env)->ExceptionCheck(env))
	{
		(*env)->ExceptionClear(env);
		value = fallback;
	}
	(*env)->DeleteLocalRef(env, activity);
	return value;
}

/* ---------- the frame rate */

/* the frames a second the game draws at, as FRAME RATE says: 30 is the
game's own, 0 the display's (DISPLAY, UNLIMITED) */
static float frames_wanted(void)
{
	long fps;

	if (!config_interpolation())
		return 30.0f;
	fps = config_integer("display.max_fps");
	return fps > 0 ? (float)fps : 0.0f;
}

/* the refresh rate asked for again when FRAME RATE changes */
static void frame_rate_follow(void)
{
	static float asked = -1.0f;
	float wanted = frames_wanted();

	if (wanted == asked)
		return;
	asked = wanted;
	if (activity_call_void("followFrameRate", "(F)V", (jfloat)wanted))
		platform_log("display: asked for a refresh rate for %.0f frames a second%s", (double)wanted,
			wanted > 0.0f ? "" : " (the display's fastest)");
}

/* the time a frame has, in nanoseconds: FRAME RATE's, else the display's */
static int64_t frame_budget_ns(void)
{
	float fps = frames_wanted();

	if (fps <= 0.0f)
	{
		SDL_DisplayID display = SDL_GetPrimaryDisplay();
		const SDL_DisplayMode *mode = display ? SDL_GetCurrentDisplayMode(display) : NULL;

		fps = mode && mode->refresh_rate > 0.0f ? mode->refresh_rate : 60.0f;
	}
	return (int64_t)(1000000000.0 / (double)fps);
}

/* ---------- Android's game modes (GameManager's GAME_MODE_*) */

enum
{
	_game_mode_unsupported = 0,
	_game_mode_standard = 1,
	_game_mode_performance = 2,
	_game_mode_battery = 3,
	_game_mode_custom = 4,
};

static int game_mode = _game_mode_unsupported;

static const char *game_mode_name(int mode)
{
	switch (mode)
	{
	case _game_mode_standard: return "standard";
	case _game_mode_performance: return "performance";
	case _game_mode_battery: return "battery";
	case _game_mode_custom: return "custom";
	default: return "not offered";
	}
}

/* ---------- libandroid.so's newer calls */

static void *android_library(void)
{
	static void *library;
	static int opened;

	if (!opened)
	{
		opened = 1;
		library = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
	}
	return library;
}

/* ---------- the performance hints (APerformanceHint, Android 13) */

typedef struct APerformanceHintManager APerformanceHintManager;
typedef struct APerformanceHintSession APerformanceHintSession;

static struct
{
	APerformanceHintManager *(*get_manager)(void);
	APerformanceHintSession *(*create_session)(APerformanceHintManager *, const int32_t *, size_t, int64_t);
	int (*update_target)(APerformanceHintSession *, int64_t);
	int (*report_actual)(APerformanceHintSession *, int64_t);
	int (*prefer_power_efficiency)(APerformanceHintSession *, bool);
	APerformanceHintSession *session;
	int64_t target_ns;
	int power_efficient;
	int tried;
	Uint64 last_frame;
} hints;

/* the session made for the game's thread on the first frame */
static void hints_start(void)
{
	void *library = android_library();
	APerformanceHintManager *manager;
	int32_t thread = (int32_t)gettid();

	hints.tried = 1;
	hints.power_efficient = -1;
	if (!library)
		return;
	*(void **)&hints.get_manager = dlsym(library, "APerformanceHint_getManager");
	*(void **)&hints.create_session = dlsym(library, "APerformanceHint_createSession");
	*(void **)&hints.update_target = dlsym(library, "APerformanceHint_updateTargetWorkDuration");
	*(void **)&hints.report_actual = dlsym(library, "APerformanceHint_reportActualWorkDuration");
	*(void **)&hints.prefer_power_efficiency = dlsym(library, "APerformanceHint_setPreferPowerEfficiency");
	manager = hints.get_manager && hints.create_session && hints.update_target && hints.report_actual ?
		hints.get_manager() : NULL;
	hints.target_ns = frame_budget_ns();
	hints.session = manager ? hints.create_session(manager, &thread, 1, hints.target_ns) : NULL;
	if (hints.session)
		platform_log("performance hints: on, %.1f ms a frame", (double)hints.target_ns / 1000000.0);
	else
		platform_log("performance hints: not offered on this device");
}

/* a frame's work: the time since the last frame, less its wait */
static void hints_frame(Uint64 now, Uint64 waited_ns)
{
	int64_t target, work;
	int efficient;

	if (!hints.tried)
		hints_start();
	if (!hints.session)
		return;
	target = frame_budget_ns();
	if (llabs(target - hints.target_ns) * 100 > hints.target_ns)
	{
		hints.target_ns = target;
		hints.update_target(hints.session, target);
		platform_log("performance hints: %.1f ms a frame", (double)target / 1000000.0);
	}
	efficient = game_mode == _game_mode_battery;
	if (efficient != hints.power_efficient && hints.prefer_power_efficiency)
	{
		hints.prefer_power_efficiency(hints.session, efficient ? true : false);
		if (hints.power_efficient >= 0 || efficient)
			platform_log("performance hints: %s", efficient ? "power efficiency first (battery mode)" : "as usual");
	}
	hints.power_efficient = efficient;
	if (hints.last_frame && now > hints.last_frame)
	{
		work = (int64_t)(now - hints.last_frame) - (int64_t)waited_ns;
		/* (a frame of seconds: a load, or the app away; not a frame's work) */
		if (work > 0 && work < 1000000000ll)
			hints.report_actual(hints.session, work);
	}
	hints.last_frame = now;
}

/* ---------- the heat (AThermal, Android 11) */

typedef struct AThermalManager AThermalManager;

static struct
{
	AThermalManager *(*acquire_manager)(void);
	float (*headroom)(AThermalManager *, int);
	int (*status)(AThermalManager *);
	AThermalManager *manager;
	int tried;
	int said_none;
	int last_status;
	/* the steps fewer the game draws now (0 to 3), and the seconds the
	device has been close to its limit, or cool, in a row */
	volatile int steps;
	int hot_seconds;
	int cool_seconds;
	Uint64 stepped_at;
} heat = { .last_status = -1 };

/* the lines one step down from these: 1080, 900, 720, 480 */
static long lines_below(long lines)
{
	static const long steps[] = { 1080, 900, 720, 480 };
	int index;

	for (index = 0; index < (int)(sizeof(steps) / sizeof(steps[0])); index++)
	{
		if (steps[index] < lines)
			return steps[index];
	}
	return 480;
}

long android64_heat_lines(long lines)
{
	int steps = heat.steps;

	if (steps <= 0 || lines <= 480)
		return 0;
	while (steps-- > 0 && lines > 480)
		lines = lines_below(lines);
	return lines;
}

static void heat_start(void)
{
	void *library = android_library();

	heat.tried = 1;
	if (!library)
		return;
	*(void **)&heat.acquire_manager = dlsym(library, "AThermal_acquireManager");
	*(void **)&heat.headroom = dlsym(library, "AThermal_getThermalHeadroom");
	*(void **)&heat.status = dlsym(library, "AThermal_getCurrentThermalStatus");
	heat.manager = heat.acquire_manager ? heat.acquire_manager() : NULL;
	if (!heat.manager)
		platform_log("heat: Android doesn't say this device's heat (before Android 11)");
}

/* once a second: the device's headroom, and a step down or up */
static void heat_second(Uint64 now)
{
	static const char *const status_names[] =
	{
		"none", "light", "moderate", "severe", "critical", "emergency", "shutdown"
	};
	float headroom, hot = game_mode == _game_mode_battery ? 0.85f : 0.95f;
	int steps = heat.steps;

	if (!heat.tried)
		heat_start();
	if (!heat.manager)
		return;
	if (heat.status)
	{
		int status = heat.status(heat.manager);

		if (status != heat.last_status && status >= 0 && status < 7)
			platform_log("heat: the device says %s", status_names[status]);
		heat.last_status = status;
	}
	if (!heat.headroom)
		return;
	/* (ten seconds ahead: in time to step down before the system slows) */
	headroom = heat.headroom(heat.manager, 10);
	if (isnan(headroom))
	{
		if (!heat.said_none)
			platform_log("heat: this device doesn't say its thermal headroom");
		heat.said_none = 1;
		return;
	}
	if (!config_boolean("tuning.heat_resolution"))
	{
		heat.hot_seconds = heat.cool_seconds = 0;
		steps = 0;
	}
	else if (headroom >= hot)
	{
		heat.cool_seconds = 0;
		if (++heat.hot_seconds >= 2 && steps < 3 && (!heat.stepped_at || now - heat.stepped_at >= 10000))
			steps++;
	}
	else if (headroom < 0.75f)
	{
		heat.hot_seconds = 0;
		if (++heat.cool_seconds >= 60 && steps > 0)
		{
			steps--;
			heat.cool_seconds = 0;
		}
	}
	else
		heat.hot_seconds = heat.cool_seconds = 0;
	if (steps != heat.steps)
	{
		platform_log("heat: headroom %.2f, %s", (double)headroom,
			steps > heat.steps ? "drawing one step fewer lines for now" :
			steps ? "one step back up" : "drawing at RESOLUTION again");
		heat.steps = steps;
		heat.stepped_at = now;
	}
}

/* ---------- a second screen (second_screen.c, SecondScreen.java) */

/* port/linux/game/second_screen.c's */
int second_screen_snapshot(char *text, int size);
int config_write(const char *name, const char *value);

/* the snapshot, five times a second, while the app shows a second screen
(it says so every two seconds: "secondScreenShown"); a "mode off" once
display.second_screen is turned off, so the screen goes back to dark */
/* the player's pick in the app's question, from the UI thread: an index
into second_screen_values plus one, 0 for none, written to config.toml on
the game's thread (config_write is the game thread's) */
static const char *const second_screen_values[] = { "off", "tracker", "scoreboard", "map", "chat" };
static atomic_int second_screen_picked;

static void second_screen_frame(Uint64 ms)
{
	static Uint64 sent_at, asked_at;
	static int shown, was_on;
	static char text[8192];
	JNIEnv *env;
	jobject activity;
	jclass activity_class;
	jmethodID method = NULL;
	jstring string;
	int length;

	{
		int picked = atomic_exchange(&second_screen_picked, 0);

		if (picked > 0 && picked <= (int)(sizeof(second_screen_values) / sizeof(*second_screen_values)))
		{
			config_write("display.second_screen", second_screen_values[picked - 1]);
			platform_log("second screen: %s, the player's pick", second_screen_values[picked - 1]);
		}
	}
	if (!asked_at || ms - asked_at >= 2000)
	{
		shown = activity_call_int("secondScreenShown", 0);
		asked_at = ms;
	}
	if (!shown || (sent_at && ms - sent_at < 200))
		return;
	sent_at = ms;
	length = second_screen_snapshot(text, (int)sizeof(text));
	if (!length)
	{
		if (!was_on)
			return;
		snprintf(text, sizeof(text), "mode off\n");
	}
	was_on = length > 0;
	/* (NewStringUTF takes modified UTF-8, with no four-byte sequences: a
	name's emoji goes as a question mark) */
	for (char *at = text; *at; at++)
		if ((unsigned char)*at >= 0xF0)
		{
			*at = '?';
			while ((((unsigned char)at[1]) & 0xC0) == 0x80)
				memmove(at + 1, at + 2, strlen(at + 2) + 1);
		}
	env = (JNIEnv *)SDL_GetAndroidJNIEnv();
	activity = env ? (jobject)SDL_GetAndroidActivity() : NULL;
	if (!activity)
		return;
	activity_class = (*env)->GetObjectClass(env, activity);
	if (activity_class)
	{
		method = (*env)->GetMethodID(env, activity_class, "secondScreen", "(Ljava/lang/String;)V");
		(*env)->DeleteLocalRef(env, activity_class);
	}
	string = method && !(*env)->ExceptionCheck(env) ? (*env)->NewStringUTF(env, text) : NULL;
	if (string)
	{
		(*env)->CallVoidMethod(env, activity, method, string);
		(*env)->DeleteLocalRef(env, string);
	}
	if ((*env)->ExceptionCheck(env))
		(*env)->ExceptionClear(env);
	(*env)->DeleteLocalRef(env, activity);
}

/* the player's pick when the app offers a second screen it has found
(HaloActivity's offer, once): written to config.toml as the row would */
JNIEXPORT void JNICALL Java_com_halo_decomp_HaloActivity_nativeSecondScreenChoose(JNIEnv *env, jclass cls,
	jstring choice)
{
	const char *value = choice ? (*env)->GetStringUTFChars(env, choice, NULL) : NULL;

	(void)cls;
	if (!value)
		return;
	for (int index = 0; index < (int)(sizeof(second_screen_values) / sizeof(*second_screen_values)); index++)
		if (!strcmp(value, second_screen_values[index]))
			atomic_store(&second_screen_picked, index + 1);
	(*env)->ReleaseStringUTFChars(env, choice, value);
}

/* ---------- the first start's picture by the GPU (GpuPresets.java) */

/* first_start_preset.txt, beside config.toml, which the app writes before
the first start ever: "<setting> <value>" lines, written to config.toml as
the rows would write them, then the file deleted. Only the two settings
the app picks */
static void first_start_preset(void)
{
	const char *root = getenv("HALO_DATA_ROOT");
	char path[1024], line[128];
	FILE *file;

	if (!root || !*root)
		return;
	snprintf(path, sizeof(path), "%s/first_start_preset.txt", root);
	file = fopen(path, "r");
	if (!file)
		return;
	while (fgets(line, sizeof(line), file))
	{
		char *value = strchr(line, ' '), *end;

		if (!value)
			continue;
		*value++ = 0;
		for (end = value; *end && *end != '\n' && *end != '\r'; end++)
			;
		*end = 0;
		if ((!strcmp(line, "display.resolution_limit") && (!strcmp(value, "480") || !strcmp(value, "720") ||
			!strcmp(value, "900") || !strcmp(value, "1080"))) ||
			(!strcmp(line, "display.anti_aliasing") && (!strcmp(value, "off") || !strcmp(value, "fxaa") ||
			!strcmp(value, "msaa2x"))))
		{
			config_write(line, value);
			platform_log("first start: %s = %s, for this device's GPU", line, value);
		}
	}
	fclose(file);
	remove(path);
}

/* ---------- each frame */

/* STEADY SPEED, when it changes */
static void sustained_follow(void)
{
	static int asked = -1;
	int wanted = config_boolean("tuning.sustained_performance") ? 1 : 0;

	if (wanted == asked)
		return;
	asked = wanted;
	activity_call_void("setSustainedPerformance", "(Z)V", (jboolean)(wanted ? JNI_TRUE : JNI_FALSE));
}

/* waited_ns: how long this frame waited for its turn (FRAME RATE's limit) */
void android64_handheld_frame(Uint64 waited_ns)
{
	static unsigned long read_at = (unsigned long)-1;
	static Uint64 second_at, mode_at;
	Uint64 now = SDL_GetTicksNS(), ms = now / 1000000u;

	if (read_at == (unsigned long)-1)
		first_start_preset();
	if (read_at != config_changes())
	{
		read_at = config_changes();
		frame_rate_follow();
		sustained_follow();
	}
	/* (the game mode the player picked, every two seconds: the system
	doesn't say when it changes) */
	if (!mode_at || ms - mode_at >= 2000)
	{
		int mode = activity_call_int("gameMode", _game_mode_unsupported);

		if (mode != game_mode || !mode_at)
			platform_log("game mode: %s", game_mode_name(mode));
		game_mode = mode;
		mode_at = ms;
	}
	hints_frame(now, waited_ns);
	second_screen_frame(ms);
	if (!second_at || ms - second_at >= 1000)
	{
		second_at = ms;
		heat_second(ms);
	}
}
