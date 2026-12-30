/*
ANDROID64_HANDHELD.C

What the app does for phones and handhelds each frame, beside the game.

The display's refresh rate follows FRAME RATE (display.max_fps): with 60 on
a 120 Hz panel the app asks Android for the panel's 60 Hz mode, so the
panel doesn't refresh twice for each frame drawn. DISPLAY and UNLIMITED
keep the fastest mode, as before. The activity picks the mode
(HaloActivity.followFrameRate); this only says what the game draws at,
when that changes.

Called on the game's thread at the end of platform_video_swap
(sdl_platform.c), once a frame. The activity's methods are found through
its own class, as in host_touch.c: the game's thread has only the system's
class loader.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_system.h>
#include <jni.h>

/* the platform layer's (port/linux/src/port_config.c) */
unsigned long config_changes(void);
long config_integer(const char *name);
int config_interpolation(void);
void platform_log(const char *format, ...) __attribute__((format(printf, 1, 2)));

void android64_handheld_frame(Uint64 waited_ns);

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

/* calls the activity's method of that name with a float; 0 if it isn't
there (an older app) */
static int activity_call_float(const char *name, float value)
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
		method = (*env)->GetMethodID(env, activity_class, name, "(F)V");
		(*env)->DeleteLocalRef(env, activity_class);
	}
	if (method && !(*env)->ExceptionCheck(env))
		(*env)->CallVoidMethod(env, activity, method, (jfloat)value);
	/* (a pending Java exception would break the thread's next JNI call) */
	if ((*env)->ExceptionCheck(env))
	{
		(*env)->ExceptionClear(env);
		method = NULL;
	}
	(*env)->DeleteLocalRef(env, activity);
	return method != NULL;
}

/* the refresh rate asked for again when FRAME RATE changes */
static void frame_rate_follow(void)
{
	static unsigned long read_at = (unsigned long)-1;
	static float asked = -1.0f;
	float wanted;

	if (read_at == config_changes())
		return;
	read_at = config_changes();
	wanted = frames_wanted();
	if (wanted == asked)
		return;
	asked = wanted;
	if (activity_call_float("followFrameRate", wanted))
		platform_log("display: asked for a refresh rate for %.0f frames a second%s", (double)wanted,
			wanted > 0.0f ? "" : " (the display's fastest)");
}

/* waited_ns: how long this frame waited for its turn (FRAME RATE's limit) */
void android64_handheld_frame(Uint64 waited_ns)
{
	(void)waited_ns;
	frame_rate_follow();
}
