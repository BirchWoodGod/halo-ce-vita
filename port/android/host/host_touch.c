/*
HOST_TOUCH.C

The on-screen touch controls between the overlay and the game. The overlay
(app/.../TouchControls.java) is an Android view over SDL's surface: it
hands its stick, buttons and view swipes over JNI on the UI thread, and the
game reads them through host imports when it reads port 0's controller
(port/common/input/host/touch_input.c). The game hands back what the overlay needs
to know: whether a menu or a cinematic is up and the input.touch_controls
setting (host_touch_scene), and how hard port 0 rumbles. It asks the
activity for the system's gesture insets (host_gesture_insets), and opens
the map importer's file picker for the Guide's IMPORT MAPS
(host_choose_map_files). While the
overlay's Options or its layout editor is open, the game is told so
(host_touch_overlay_open) and pauses as its pause menu does.

The phone's gyroscope, with the touch controls' "Gyroscope aim", is read
with the swipe: each sample goes through gyro aiming's filter (the bias
learnt while still, smoothing, a deadzone: port/common/input/host/gyro_aim.c, Lord
BirchWood's from his Vita port) and is added up as a turn of its own, to
which the game applies input.gyro_sensitivity_* and input.gyro_invert_*
(touch_input.c), as it does to a controller's.

The native 64-bit build (tools/android64_build.py) links this file too: the
game calls these functions directly there.
*/

#include "host.h"
#include "../../linux/src/gyro_aim.h"

#include <SDL3/SDL.h>
#include <android/log.h>
#include <jni.h>
#include <pthread.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

/* a press shorter than this still reaches the game: it reads the
controller once a frame and acts at 30 ticks a second, and a quick tap can
go down and up between two reads */
#define TOUCH_TAP_NS 60000000LL
/* view motion and rumble older than this are dropped: left over from the
menus, a cinematic or the app in the background */
#define TOUCH_STALE_NS 150000000LL
/* the overlay counts as open this long after it closes: going from Options
to one of its screens closes one dialog before the next opens, and the game
would run for a frame or two between them */
#define TOUCH_OVERLAY_LINGER_NS 250000000LL

/* SDL's 15 gamepad buttons, then the left and right triggers */
#define TOUCH_BUTTONS 15
#define TOUCH_INPUTS (TOUCH_BUTTONS + 2)

static pthread_mutex_t touch_lock = PTHREAD_MUTEX_INITIALIZER;
/* the SDL axes (left x, y, right x, y, left trigger, right trigger), then
the SDL button bits */
static int32_t touch_state[7];
static int64_t touch_pressed_ns[TOUCH_INPUTS];
static float look_delta[2];
static int64_t look_ns;
static int rumble_amplitude;
static int64_t rumble_ns;
static volatile int touch_scene;
/* the phone's gyroscope (nativeGyro) */
static struct gyro_filter phone_gyro;
static int64_t phone_gyro_ns;
/* its turn since the last read: yaw (left) and pitch (up), radians */
static float gyro_turn[2];
static int64_t gyro_turn_ns;
/* the overlay's Options or layout editor (nativeOverlayOpen) */
static int overlay_open;
static int64_t overlay_closed_ns;

static int64_t now_ns(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (int64_t)now.tv_sec * 1000000000LL + now.tv_nsec;
}

/* the inputs of a state as bits: buttons, then the triggers */
static uint32_t touch_inputs(const int32_t *state)
{
	return ((uint32_t)state[6] & ((1u << TOUCH_BUTTONS) - 1)) | (state[4] ? 1u << TOUCH_BUTTONS : 0) |
		(state[5] ? 1u << (TOUCH_BUTTONS + 1) : 0);
}

JNIEXPORT void JNICALL Java_com_halo_decomp_TouchControls_nativeState(
	JNIEnv *env, jclass cls, jint lx, jint ly, jint rx, jint ry,
	jint lt, jint rt, jint buttons)
{
	int32_t next[] = { lx, ly, rx, ry, lt, rt, buttons };
	uint32_t pressed;
	int64_t now = now_ns();
	int input;

	(void)env;
	(void)cls;
	pthread_mutex_lock(&touch_lock);
	pressed = touch_inputs(next) & ~touch_inputs(touch_state);
	for (input = 0; input < TOUCH_INPUTS; input++)
	{
		if (pressed & (1u << input))
			touch_pressed_ns[input] = now;
	}
	memcpy(touch_state, next, sizeof(next));
	pthread_mutex_unlock(&touch_lock);
}

/* the guest's: the overlay's controller state, with each press held for
at least TOUCH_TAP_NS */
void host_touch_read(int32_t *state)
{
	int64_t now = now_ns();
	int input;

	pthread_mutex_lock(&touch_lock);
	memcpy(state, touch_state, sizeof(touch_state));
	for (input = 0; input < TOUCH_INPUTS; input++)
	{
		if (touch_pressed_ns[input] && now - touch_pressed_ns[input] < TOUCH_TAP_NS)
		{
			if (input < TOUCH_BUTTONS)
				state[6] |= 1 << input;
			else if (!state[4 + input - TOUCH_BUTTONS])
				state[4 + input - TOUCH_BUTTONS] = 32767;
		}
	}
	pthread_mutex_unlock(&touch_lock);
}

JNIEXPORT void JNICALL Java_com_halo_decomp_TouchControls_nativeLook(
	JNIEnv *env, jclass cls, jfloat dx, jfloat dy)
{
	(void)env;
	(void)cls;
	pthread_mutex_lock(&touch_lock);
	look_delta[0] += dx;
	look_delta[1] += dy;
	look_ns = now_ns();
	pthread_mutex_unlock(&touch_lock);
}

JNIEXPORT void JNICALL Java_com_halo_decomp_TouchControls_nativeLookReset(JNIEnv *env, jclass cls)
{
	(void)env;
	(void)cls;
	pthread_mutex_lock(&touch_lock);
	look_delta[0] = look_delta[1] = 0.0f;
	gyro_turn[0] = gyro_turn[1] = 0.0f;
	pthread_mutex_unlock(&touch_lock);
}

/* a gyroscope sample from the overlay, in the display's axes (x right, y
up, z out of it; radians a second; GyroscopeAim.java), at time (the
sensor's nanoseconds). restart (GyroscopeAim's): 1 after a gap or a pause,
the time starts over and the bias learnt is kept; 2 after a rotation (or
the first sample), the filter starts over. The accelerometer's latest
reading (metres a second squared), when has_accel, tells the filter
whether the phone lies still. The deadzone is gyro aiming's default:
input.gyro_deadzone is the controllers' */
JNIEXPORT void JNICALL Java_com_halo_decomp_TouchControls_nativeGyro(
	JNIEnv *env, jclass cls, jlong time, jfloat x, jfloat y, jfloat z, jint restart,
	jboolean has_accel, jfloat ax, jfloat ay, jfloat az)
{
	float rate[3];
	float accel[3];
	float angle[3] = { 0.0f, 0.0f, 0.0f };
	float dt;

	(void)env;
	(void)cls;
	rate[0] = x;
	rate[1] = y;
	rate[2] = z;
	/* (in g: SDL's SDL_STANDARD_GRAVITY) */
	accel[0] = ax / 9.80665f;
	accel[1] = ay / 9.80665f;
	accel[2] = az / 9.80665f;
	pthread_mutex_lock(&touch_lock);
	if (restart >= 2)
		gyro_filter_reset(&phone_gyro);
	if (restart >= 1)
		phone_gyro_ns = 0;
	dt = phone_gyro_ns && time > phone_gyro_ns ? (float)(time - phone_gyro_ns) * 1.0e-9f : 0.0f;
	phone_gyro_ns = time;
	gyro_filter_sample(&phone_gyro, rate, has_accel ? accel : NULL, dt, GYRO_AIM_DEADZONE_DEFAULT * 0.017453292f,
		angle);
	if (angle[0] != 0.0f || angle[1] != 0.0f)
	{
		/* (the turn about the display's y turns the view across, about its
		x up and down: the directions the overlay's gyroscope aim had
		when it was a swipe) */
		gyro_turn[0] -= angle[1];
		gyro_turn[1] -= angle[0];
		gyro_turn_ns = now_ns();
	}
	pthread_mutex_unlock(&touch_lock);
}

/* the guest's: the view swipe since the last read, in the overlay's
logical pixels with its sensitivity applied (delta[0], delta[1]), then the
phone gyroscope's turn since the last read, yaw (left) and pitch (up) in
radians, before the input.gyro_* settings (delta[2], delta[3]) */
void host_touch_look_read(float *delta)
{
	int64_t now = now_ns();

	pthread_mutex_lock(&touch_lock);
	memcpy(delta, look_delta, sizeof(look_delta));
	if (now - look_ns > TOUCH_STALE_NS)
		delta[0] = delta[1] = 0.0f;
	look_delta[0] = look_delta[1] = 0.0f;
	delta[2] = gyro_turn[0];
	delta[3] = gyro_turn[1];
	if (now - gyro_turn_ns > TOUCH_STALE_NS)
		delta[2] = delta[3] = 0.0f;
	gyro_turn[0] = gyro_turn[1] = 0.0f;
	pthread_mutex_unlock(&touch_lock);
}

/* the guest's: port 0's motors (XInputSetState), each 0..65535; the game
sends them every frame, and zero while paused or with the profile's
vibration off */
void host_touch_rumble(unsigned int low, unsigned int high)
{
	unsigned int strength = low > high ? low : high;

	pthread_mutex_lock(&touch_lock);
	rumble_amplitude = strength ? 64 + (int)(strength * 191u / 65535u) : 0;
	rumble_ns = now_ns();
	pthread_mutex_unlock(&touch_lock);
}

/* the phone's vibration strength, 0 or 64..255 */
JNIEXPORT jint JNICALL Java_com_halo_decomp_TouchControls_nativeRumble(JNIEnv *env, jclass cls)
{
	int amplitude;

	(void)env;
	(void)cls;
	pthread_mutex_lock(&touch_lock);
	amplitude = now_ns() - rumble_ns > TOUCH_STALE_NS ? 0 : rumble_amplitude;
	pthread_mutex_unlock(&touch_lock);
	return amplitude;
}

/* whether the overlay's Options (and the screens it opens) or its layout
editor is up, from the UI thread at every change of its state */
JNIEXPORT void JNICALL Java_com_halo_decomp_TouchControls_nativeOverlayOpen(
	JNIEnv *env, jclass cls, jboolean open)
{
	(void)env;
	(void)cls;
	pthread_mutex_lock(&touch_lock);
	if (overlay_open && !open)
		overlay_closed_ns = now_ns();
	overlay_open = open ? 1 : 0;
	pthread_mutex_unlock(&touch_lock);
}

/* the guest's, at every read of port 0: 1 while the overlay's Options or
layout editor is open, or closed less than TOUCH_OVERLAY_LINGER_NS ago */
int host_touch_overlay_open(void)
{
	int open;

	pthread_mutex_lock(&touch_lock);
	open = overlay_open || (overlay_closed_ns && now_ns() - overlay_closed_ns < TOUCH_OVERLAY_LINGER_NS);
	pthread_mutex_unlock(&touch_lock);
	return open;
}

/* the guest's, at every read of port 0: _touch_scene_* bits
(port/common/input/host/touch_input.c) */
void host_touch_scene(int scene)
{
	touch_scene = scene;
}

/* 0 until the game has read its controller once */
JNIEXPORT jint JNICALL Java_com_halo_decomp_TouchControls_nativeScene(JNIEnv *env, jclass cls)
{
	(void)env;
	(void)cls;
	return touch_scene;
}

/* asks the activity for Android's system gesture insets via JNI
(HaloActivity.getSystemGestureInsetsPixels); the game calls it at every
finger down because the insets change when the phone rotates; the method is
found on the activity's own class because the game's native thread has the
system's class loader, which does not know the app's classes; a change is
logged so the log shows the value the game works with; all 0 on any failure
(the touch controls then use the whole screen) */
void host_gesture_insets(int *insets)
{
	static int logged[4] = { -1, -1, -1, -1 };
	JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
	jobject activity = (jobject)SDL_GetAndroidActivity();
	jint values[4] = { 0, 0, 0, 0 };
	int index;

	if (env && activity)
	{
		jclass activity_class = (*env)->GetObjectClass(env, activity);
		jmethodID method = activity_class ? (*env)->GetMethodID(env, activity_class, "getSystemGestureInsetsPixels", "()[I") : NULL;
		jintArray array = method ? (jintArray)(*env)->CallObjectMethod(env, activity, method) : NULL;

		if (array && !(*env)->ExceptionCheck(env) && (*env)->GetArrayLength(env, array) == 4)
			(*env)->GetIntArrayRegion(env, array, 0, 4, values);
		/* a Java exception left pending would break the next JNI call of the
		thread, and a failed read must leave zeros */
		if ((*env)->ExceptionCheck(env))
		{
			(*env)->ExceptionClear(env);
			for (index = 0; index < 4; index++)
				values[index] = 0;
		}
		if (array)
			(*env)->DeleteLocalRef(env, array);
		if (activity_class)
			(*env)->DeleteLocalRef(env, activity_class);
		(*env)->DeleteLocalRef(env, activity);
	}
	for (index = 0; index < 4; index++)
		insets[index] = (int)values[index];
	if (memcmp(logged, insets, sizeof(logged)))
	{
		memcpy(logged, insets, sizeof(logged));
		__android_log_print(ANDROID_LOG_INFO, HOST_LOG_TAG, "system gesture insets %d,%d,%d,%d", insets[0], insets[1], insets[2], insets[3]);
	}
}

/* the map importer (HaloActivity.chooseMapFiles, which opens the system's
file picker on the UI thread), for the Delta Guide's IMPORT MAPS, the way in
with a controller; the method is found on the activity's own class, as in
host_gesture_insets. 1 if it was asked, else 0 */
int host_choose_map_files(void)
{
	JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
	jobject activity = (jobject)SDL_GetAndroidActivity();
	int asked = 0;

	if (env && activity)
	{
		jclass activity_class = (*env)->GetObjectClass(env, activity);
		jmethodID method = activity_class ? (*env)->GetMethodID(env, activity_class, "chooseMapFiles", "()V") : NULL;

		if (method)
		{
			(*env)->CallVoidMethod(env, activity, method);
			asked = 1;
		}
		/* (a pending Java exception would break the thread's next JNI call) */
		if ((*env)->ExceptionCheck(env))
		{
			(*env)->ExceptionClear(env);
			asked = 0;
		}
		if (activity_class)
			(*env)->DeleteLocalRef(env, activity_class);
		(*env)->DeleteLocalRef(env, activity);
	}
	__android_log_print(ANDROID_LOG_INFO, HOST_LOG_TAG, "map import %s", asked ? "opened" : "did not open");
	return asked;
}
