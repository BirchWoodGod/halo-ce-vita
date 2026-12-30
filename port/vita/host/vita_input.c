/*
VITA_INPUT.C

The Vita's buttons and sticks for port/vita/platform/vita_pad.c (sceCtrl, in
the wide analog mode real firmware needs for the sticks to move) merged
with a paired controller's on ports 1 to 4 (vita_ctrl_ports.c; or, with
input.paired_controllers "own", each the pad of a player of its own), and the
touch zones held on the front screen and the rear pad (sceTouch;
vita_controls.c says where the zones are and when a finger counts).

(debug) HALO_PAD_FILE=ux0:data/warthog-vita/pad.txt: presses for automated
tests in Vita3K, without typing into its window. The file is looked for every
half second; its steps, "name:hold_ms:pause_ms" separated by spaces, are
pressed one after another and the file is deleted. Names: x c z v (cross
circle square triangle), up down left right, start select, l r, w a s d (the
left stick), i j k ll (the right stick), a+b for buttons together, and the
touch zones: tl tr (the front screen's top corners), el er (its left and
right edges), rl rr (the rear pad's halves), touched at their middle (a
rear one counts after its hold time, as a finger does). gx=N, gy=N, gz=N
turn the gyroscope at N degrees a second about the Vita's x, y or z axis
while held (vita_controls.h: gy=60 turns the view left, gx=60 looks up),
instead of the sensor; (debug) HALO_GYRO_SIM=x,y,z (degrees a second) does
the same all the time. Neither teaches the gyro's bias. A step that begins
with 2, 3 or 4 (2x, 2up+x) is that player's, whose controller is there from
the start with HALO_PAD_PLAYERS=2, 3 or 4.

The gyroscope (sceMotion) is read every frame, each sample the sensor took
since the last (vita_controls.c filters them into angles, learning the bias
while the Vita lies still); it never counts as input for the idle dim (a
Vita lying on a table drifts).
*/

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/motion.h>
#include <psp2/touch.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *config_string(const char *name);

#include "vita_controls.h"
#include "vita_ctrl_ports.h"
#include "lang.h"
#include "vita_host.h"

/* bumped by the settings panel (port_config.c) */
extern volatile unsigned long halo_settings_generation;

#define MAXIMUM_PAD_STEPS 64

struct pad_step
{
	/* whose it is: 0 the first player's (the Vita's) */
	int player;
	/* pressed on the simulated paired controller (HALO_PAD_PAIRED) */
	int paired;
	unsigned int buttons;
	/* the touch zones (a bit each) */
	unsigned int touch;
	int lx, ly, rx, ry;
	/* the gyroscope's rates (degrees a second, the Vita's axes), if set */
	int gyro_set;
	float gyro[3];
	unsigned int hold_ms;
	unsigned int pause_ms;
};

static struct pad_step pad_steps[MAXIMUM_PAD_STEPS];
static int pad_step_count;
static int pad_step_index;
static unsigned long long pad_step_start;
static unsigned long long pad_last_poll;

static void pad_step_add_key(struct pad_step *step, const char *name)
{
	static const struct
	{
		const char *name;
		unsigned int buttons;
	} buttons[] = {
		{ "x", SCE_CTRL_CROSS }, { "c", SCE_CTRL_CIRCLE }, { "z", SCE_CTRL_SQUARE },
		{ "v", SCE_CTRL_TRIANGLE }, { "up", SCE_CTRL_UP }, { "down", SCE_CTRL_DOWN },
		{ "left", SCE_CTRL_LEFT }, { "right", SCE_CTRL_RIGHT }, { "start", SCE_CTRL_START },
		{ "select", SCE_CTRL_SELECT }, { "l", SCE_CTRL_LTRIGGER }, { "r", SCE_CTRL_RTRIGGER },
		/* (a paired controller's own: its triggers are the Vita's L and R bits there) */
		{ "l1", SCE_CTRL_L1 }, { "r1", SCE_CTRL_R1 }, { "l2", SCE_CTRL_LTRIGGER }, { "r2", SCE_CTRL_RTRIGGER },
		{ "l3", SCE_CTRL_L3 }, { "r3", SCE_CTRL_R3 },
	};
	int index;

	for (index = 0; index < VITA_ZONE_COUNT; index++)
		if (!strcmp(name, vita_touch_zones[index].script_name))
			step->touch |= 1u << index;
	if (name[0] == 'g' && name[1] >= 'x' && name[1] <= 'z' && name[2] == '=')
	{
		step->gyro_set = 1;
		step->gyro[name[1] - 'x'] = (float)atof(name + 3);
	}
	else if (!strcmp(name, "w"))
		step->ly = 0;
	else if (!strcmp(name, "s"))
		step->ly = 255;
	else if (!strcmp(name, "a"))
		step->lx = 0;
	else if (!strcmp(name, "d"))
		step->lx = 255;
	else if (!strcmp(name, "i"))
		step->ry = 0;
	else if (!strcmp(name, "k"))
		step->ry = 255;
	else if (!strcmp(name, "j"))
		step->rx = 0;
	else if (!strcmp(name, "ll"))
		step->rx = 255;
	for (index = 0; index < (int)(sizeof(buttons) / sizeof(buttons[0])); index++)
	{
		if (!strcmp(name, buttons[index].name))
			step->buttons |= buttons[index].buttons;
	}
}

static void pad_script_poll(unsigned long long now)
{
	static int checked;
	static const char *path;
	char text[2048];
	char *token, *token_end;
	FILE *file;
	size_t size;

	if (!checked)
	{
		checked = 1;
		path = getenv("HALO_PAD_FILE");
	}
	if (!path || !*path || pad_step_index < pad_step_count || now - pad_last_poll < 500000)
		return;
	pad_last_poll = now;
	file = fopen(path, "r");
	if (!file)
		return;
	size = fread(text, 1, sizeof(text) - 1, file);
	fclose(file);
	remove(path);
	text[size] = 0;

	pad_step_count = 0;
	pad_step_index = 0;
	for (token = strtok_r(text, " \t\r\n", &token_end); token && pad_step_count < MAXIMUM_PAD_STEPS;
		token = strtok_r(NULL, " \t\r\n", &token_end))
	{
		struct pad_step *step = &pad_steps[pad_step_count++];
		char *hold = strchr(token, ':');
		char *pause = hold ? strchr(hold + 1, ':') : NULL;
		char *key, *key_end;

		memset(step, 0, sizeof(*step));
		step->lx = step->ly = step->rx = step->ry = 128;
		step->hold_ms = 150;
		step->pause_ms = 1500;
		if (hold)
		{
			*hold = 0;
			step->hold_ms = (unsigned int)atoi(hold + 1);
		}
		if (pause)
		{
			*pause = 0;
			step->pause_ms = (unsigned int)atoi(pause + 1);
		}
		if (*token >= '2' && *token <= '4')
			step->player = *token++ - '1';
		else if (*token == 'p')
		{
			step->paired = 1;
			token++;
		}
		for (key = strtok_r(token, "+", &key_end); key; key = strtok_r(NULL, "+", &key_end))
			pad_step_add_key(step, key);
	}
	pad_step_start = now;
}

/* the zones the script touches now, and the gyroscope's rates it sets
(degrees a second) */
static unsigned int pad_script_touch;
static int pad_script_gyro_set;
static float pad_script_gyro[3];

/* the other players' pads, as the script has them */
static struct vita_host_pad pad_script_players[4];
/* (debug) HALO_PAD_PAIRED=1: a controller paired on port 1, which answers what the script's steps that begin
with p press on it (pl1, pr2+x, pw: its buttons by a DualShock's names, its sticks as the Vita's) */
static struct vita_host_pad pad_script_paired;

/* (debug) the Halo 2/3 probes' held pad ("gp hold", "@aim pad": test_input_hold_pad in vita_halo2.c): the
sticks (-1 to 1, up positive) and the buttons held for that many reads of the first player's pad - buttons 1 the
right trigger, 2 the left, 8 A (cross), 16 B (circle), 64 Y (triangle), 128 X (square), 1024 Back (select); the
sticks' clicks and the white and black buttons have no Vita button of their own and are not pressed */
struct vita_test_pad_hold vita_test_pad_hold;

static unsigned char test_hold_stick(float value, int up_positive)
{
	int byte = (int)(128.0f + (up_positive ? -value : value) * 127.0f);

	return (unsigned char)(byte < 0 ? 0 : byte > 255 ? 255 : byte);
}

static void test_hold_apply(struct vita_host_pad *pad)
{
	static const struct
	{
		int bit;
		unsigned int buttons;
	} map[] = {
		{ 1, SCE_CTRL_RTRIGGER }, { 2, SCE_CTRL_LTRIGGER }, { 8, SCE_CTRL_CROSS }, { 16, SCE_CTRL_CIRCLE },
		{ 64, SCE_CTRL_TRIANGLE }, { 128, SCE_CTRL_SQUARE }, { 1024, SCE_CTRL_SELECT },
	};
	int index;

	if (vita_test_pad_hold.reads <= 0)
		return;
	vita_test_pad_hold.reads--;
	for (index = 0; index < (int)(sizeof(map) / sizeof(map[0])); index++)
		if (vita_test_pad_hold.buttons & map[index].bit)
			pad->buttons |= map[index].buttons;
	if (vita_test_pad_hold.sticks[0] != 0.0f)
		pad->lx = test_hold_stick(vita_test_pad_hold.sticks[0], 0);
	if (vita_test_pad_hold.sticks[1] != 0.0f)
		pad->ly = test_hold_stick(vita_test_pad_hold.sticks[1], 1);
	if (vita_test_pad_hold.sticks[2] != 0.0f)
		pad->rx = test_hold_stick(vita_test_pad_hold.sticks[2], 0);
	if (vita_test_pad_hold.sticks[3] != 0.0f)
		pad->ry = test_hold_stick(vita_test_pad_hold.sticks[3], 1);
}

static void pad_script_apply(struct vita_host_pad *pad, unsigned long long now)
{
	int player;

	for (player = 1; player < 4; player++)
	{
		memset(&pad_script_players[player], 0, sizeof(pad_script_players[player]));
		pad_script_players[player].lx = pad_script_players[player].ly = 128;
		pad_script_players[player].rx = pad_script_players[player].ry = 128;
	}
	memset(&pad_script_paired, 0, sizeof(pad_script_paired));
	pad_script_paired.lx = pad_script_paired.ly = pad_script_paired.rx = pad_script_paired.ry = 128;
	pad_script_touch = 0;
	pad_script_gyro_set = 0;
	while (pad_step_index < pad_step_count)
	{
		const struct pad_step *step = &pad_steps[pad_step_index];
		unsigned long long elapsed_ms = (now - pad_step_start) / 1000;

		if (elapsed_ms < step->hold_ms)
		{
			if (step->player)
				pad = &pad_script_players[step->player];
			else if (step->paired)
				pad = &pad_script_paired;
			pad->buttons |= step->buttons;
			pad_script_touch = step->touch;
			pad_script_gyro_set = step->gyro_set;
			memcpy(pad_script_gyro, step->gyro, sizeof(pad_script_gyro));
			if (step->lx != 128)
				pad->lx = step->lx;
			if (step->ly != 128)
				pad->ly = step->ly;
			if (step->rx != 128)
				pad->rx = step->rx;
			if (step->ry != 128)
				pad->ry = step->ry;
			return;
		}
		if (elapsed_ms < step->hold_ms + step->pause_ms)
			return;
		pad_step_start += (unsigned long long)(step->hold_ms + step->pause_ms) * 1000;
		pad_step_index++;
	}
}

/* when the player last pressed a button, moved a stick or put a finger on
a touch panel (process time,
us): the heartbeat stops telling the system the Vita is in use a while after
it, so an untouched Vita dims and sleeps as its settings say (an OLED screen
left on the pause menu would otherwise show the HUD for hours) */
volatile unsigned long long vita_host_last_input_us;
/* when the game's thread last read the pad (it does every frame; not while
it is inside a load), and whether a cutscene was playing then: what
vita_main.c's awake thread goes by */
volatile unsigned long long vita_host_last_pad_read_us;
/* what the last input was, for the awake thread's log: the pad's whole word
in the high half (bit 63: a touch), the four stick values in the low */
volatile unsigned long long vita_host_last_input_what;
/* (select to square: the buttons a person presses) */
#define INPUT_BUTTONS 0xFFFFul
volatile int vita_host_cutscene_playing;
unsigned char cinematic_in_progress(void);
unsigned char game_time_initialized(void);

/* a stick is input when it changes or is pushed well out, not for where it
rests: a worn stick rests off its middle (the dev Vita's left stick at 93 of
255, its right at 155), and taken as input for that it held the system's
standby off for as long as the game ran. Each axis keeps the value its last
input was at */
#define STICK_CHANGE 10
#define STICK_PUSHED 72

static int stick_moved_from(unsigned char value, unsigned char *reference)
{
	int change = (int)value - (int)*reference;

	if (change > STICK_CHANGE || change < -STICK_CHANGE)
	{
		*reference = value;
		return 1;
	}
	return value < 128 - STICK_PUSHED || value > 128 + STICK_PUSHED;
}

/* each panel's active area (sceTouchGetPanelInfo), to scale its positions
to the screen's pixels */
static int touch_left[2], touch_top[2], touch_width[2], touch_height[2];
static struct vita_touch_tracker touch_tracker;

static void touch_start(void)
{
	int panel;

	for (panel = 0; panel < 2; panel++)
	{
		SceTouchPanelInfo info;

		sceTouchSetSamplingState(panel ? SCE_TOUCH_PORT_BACK : SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
		memset(&info, 0, sizeof(info));
		if (sceTouchGetPanelInfo(panel ? SCE_TOUCH_PORT_BACK : SCE_TOUCH_PORT_FRONT, &info) >= 0 &&
			info.maxAaX > info.minAaX && info.maxAaY > info.minAaY)
		{
			touch_left[panel] = info.minAaX;
			touch_top[panel] = info.minAaY;
			touch_width[panel] = info.maxAaX - info.minAaX + 1;
			touch_height[panel] = info.maxAaY - info.minAaY + 1;
		}
		else
		{
			/* (the panels' usual areas: front 1920 x 1088, rear 1920 x
			782 from y 108) */
			touch_left[panel] = 0;
			touch_top[panel] = panel ? 108 : 0;
			touch_width[panel] = 1920;
			touch_height[panel] = panel ? 782 : 1088;
		}
	}
}

/* the fingers on both panels (and the script's), in screen pixels: the
zones they hold this frame; *started is how many came down */
/* this frame's front fingers, for the menus' pointer (vita_host_front_touches) */
static struct vita_touch_contact front_touches[SCE_TOUCH_MAX_REPORT];
static int front_touch_count;

int vita_host_front_touches(struct vita_touch_contact *out, int maximum)
{
	int index;

	for (index = 0; index < front_touch_count && index < maximum; index++)
		out[index] = front_touches[index];
	return index;
}

static unsigned int touch_read(unsigned long long now, int *started)
{
	struct vita_touch_contact contacts[2 * SCE_TOUCH_MAX_REPORT + VITA_ZONE_COUNT];
	int count = 0, panel, index;
	static unsigned long settings_seen;
	static int settings_read, touch_buttons = 1;

	/* the rear pad's guard (the panel's Rear touch guard; read again
	after a change in the settings panel) */
	if (!settings_read || settings_seen != halo_settings_generation)
	{
		settings_read = 1;
		settings_seen = halo_settings_generation;
		/* (input.rear_touch_guard and input.touch_controls, the game's
		settings for the Vita: port_config.c; their rows are the controller's
		TOUCH AND GYRO page, tools/vita_menus.py) */
		touch_tracker.rear_guard = vita_rear_guard_named(config_string("input.rear_touch_guard"));
		touch_buttons = strcmp(config_string("input.touch_controls"), "off") != 0;
	}

	for (panel = 0; panel < 2; panel++)
	{
		SceTouchData data;

		memset(&data, 0, sizeof(data));
		if (sceTouchPeek(panel ? SCE_TOUCH_PORT_BACK : SCE_TOUCH_PORT_FRONT, &data, 1) < 0)
			continue;
		for (index = 0; index < (int)data.reportNum && index < SCE_TOUCH_MAX_REPORT; index++)
		{
			struct vita_touch_contact *contact = &contacts[count++];

			contact->panel = panel ? VITA_TOUCH_REAR : VITA_TOUCH_FRONT;
			contact->id = data.report[index].id;
			contact->x = (data.report[index].x - touch_left[panel]) * VITA_TOUCH_WIDTH / touch_width[panel];
			contact->y = (data.report[index].y - touch_top[panel]) * VITA_TOUCH_HEIGHT / touch_height[panel];
		}
	}
	/* (the front fingers kept for the menus' pointer) */
	front_touch_count = 0;
	for (index = 0; index < count && front_touch_count < SCE_TOUCH_MAX_REPORT; index++)
		if (contacts[index].panel == VITA_TOUCH_FRONT)
			front_touches[front_touch_count++] = contacts[index];
	/* (the touch buttons off: no finger presses one; the menus' pointer
	still follows the front screen) */
	if (!touch_buttons)
		count = 0;
	for (index = 0; index < VITA_ZONE_COUNT; index++)
		if (pad_script_touch & (1u << index))
		{
			const struct vita_touch_zone *zone = &vita_touch_zones[index];
			struct vita_touch_contact *contact = &contacts[count++];

			contact->panel = zone->panel;
			/* (ids the panels never report) */
			contact->id = 0x100 + index;
			contact->x = (zone->left + zone->right) / 2;
			contact->y = (zone->top + zone->bottom) / 2;
		}
	return (unsigned int)vita_touch_update(&touch_tracker, contacts, count, now, started);
}

/* ---------- the gyroscope */

#define GYRO_RECORDS 64
#define DEGREES 0.017453293f

static struct vita_gyro_filter gyro_filter;
static int gyro_sampling;
static unsigned int gyro_counter, gyro_timestamp;
static int gyro_have_sample;
/* when the sensor last gave a sample, and the simulation last ran
(process time, us) */
static unsigned long long gyro_sensor_seen, gyro_simulated_at;
/* the sensor's samples counted over its first seconds, for halo.log */
static unsigned long long gyro_counted_since;
static int gyro_counted, gyro_count_logged;
/* HALO_GYRO_SIM's rates (degrees a second) */
static int gyro_sim_set = -1;
static float gyro_sim[3];

static void gyro_start(void)
{
	int result = sceMotionStartSampling();

	/* (SDL's sensor driver may have started it already) */
	gyro_sampling = result >= 0 || (unsigned int)result == SCE_MOTION_ERROR_ALREADY_SAMPLING;
	if (gyro_sampling)
		sceMotionReset();
	{
		const char *sim = getenv("HALO_GYRO_SIM");

		gyro_sim_set = sim && *sim && sscanf(sim, "%f,%f,%f", &gyro_sim[0], &gyro_sim[1], &gyro_sim[2]) >= 1;
	}
	{
		char line[96];

		snprintf(line, sizeof(line), "gyro: sampling %s (0x%08x)%s", gyro_sampling ? "on" : "off",
			(unsigned int)result, gyro_sim_set ? ", HALO_GYRO_SIM set" : "");
		vita_host_log(line);
	}
}

/* the angles the Vita turned since the last read (radians, its axes) */
static void gyro_read(unsigned long long now, float angle[3])
{
	static SceMotionSensorState records[GYRO_RECORDS];
	int simulated = pad_script_gyro_set || gyro_sim_set > 0;
	int count = 0, index;

	angle[0] = angle[1] = angle[2] = 0.0f;
	if (gyro_sampling)
	{
		memset(records, 0, sizeof(records));
		if (sceMotionGetSensorState(records, GYRO_RECORDS) >= 0)
			count = GYRO_RECORDS;
	}
	/* the records not seen before, oldest first (sorted by their counter) */
	for (index = 1; index < count; index++)
	{
		SceMotionSensorState record = records[index];
		int at = index;

		while (at > 0 && records[at - 1].counter > record.counter)
		{
			records[at] = records[at - 1];
			at--;
		}
		records[at] = record;
	}
	for (index = 0; index < count; index++)
	{
		const SceMotionSensorState *record = &records[index];
		float rate[3], accel[3], dt;

		if (gyro_have_sample && (int)(record->counter - gyro_counter) <= 0)
			continue;
		if (!record->counter && !record->timestamp)
			continue;
		dt = gyro_have_sample ? (float)(unsigned int)(record->timestamp - gyro_timestamp) * 1e-6f : 0.0f;
		gyro_have_sample = 1;
		gyro_counter = record->counter;
		gyro_timestamp = record->timestamp;
		gyro_sensor_seen = now;
		gyro_counted++;
		/* (a simulation in place of the sensor: its samples only counted) */
		if (simulated)
			continue;
		rate[0] = record->gyro.x;
		rate[1] = record->gyro.y;
		rate[2] = record->gyro.z;
		accel[0] = record->accelerometer.x;
		accel[1] = record->accelerometer.y;
		accel[2] = record->accelerometer.z;
		vita_gyro_filter_sample(&gyro_filter, rate, accel, dt, 1, angle);
	}
	/* (once, in halo.log: how often the sensor samples, and the bias then;
	a hardware report says whether the gyro works) */
	if (!gyro_counted_since)
		gyro_counted_since = now;
	else if (!gyro_count_logged && now - gyro_counted_since >= 5000000)
	{
		char line[128];

		gyro_count_logged = 1;
		snprintf(line, sizeof(line), "gyro: %d sensor samples a second; bias %+.2f %+.2f %+.2f deg/s (%d still seconds)",
			gyro_counted / 5, gyro_filter.bias[0] / DEGREES, gyro_filter.bias[1] / DEGREES,
			gyro_filter.bias[2] / DEGREES, gyro_filter.still_count);
		vita_host_log(line);
	}
	if (simulated)
	{
		float rate[3];
		float dt = gyro_simulated_at ? (float)(now - gyro_simulated_at) * 1e-6f : 0.0f;

		for (index = 0; index < 3; index++)
			rate[index] = ((pad_script_gyro_set ? pad_script_gyro[index] : 0.0f) +
				(gyro_sim_set > 0 ? gyro_sim[index] : 0.0f)) * DEGREES;
		/* (in samples of 5 ms, as the sensor's, however long the frame
		took - Vita3K's are 120 ms - up to a quarter of a second) */
		if (dt > 0.25f)
			dt = 0.25f;
		while (dt > 0.0f)
		{
			float step = dt > 0.005f ? 0.005f : dt;

			vita_gyro_filter_sample(&gyro_filter, rate, NULL, step, 0, angle);
			dt -= step;
		}
		gyro_simulated_at = now;
	}
	else
		gyro_simulated_at = 0;
}

void vita_gyro_status(char *text, int size)
{
	unsigned long long now = sceKernelGetProcessTimeWide();
	int rate[3], axis;

	for (axis = 0; axis < 3; axis++)
	{
		float degrees = gyro_filter.rate[axis] / DEGREES;

		rate[axis] = degrees > 999.0f ? 999 : degrees < -999.0f ? -999 : (int)(degrees + (degrees < 0 ? -0.5f : 0.5f));
	}
	/* (the settings panel's line: in the language chosen, lang.c) */
	if (!gyro_sampling && !gyro_simulated_at)
		snprintf(text, (size_t)size, "%s", T("Gyro: no sensor"));
	else if (!gyro_simulated_at && (!gyro_sensor_seen || now - gyro_sensor_seen > 1000000))
		snprintf(text, (size_t)size, "%s", T("Gyro: no samples"));
	else
		/* (degrees a second, the game's way round: yaw left +, pitch up +) */
		snprintf(text, (size_t)size, T("Gyro: yaw %+d pitch %+d roll %+d %s"), rate[1], rate[0], rate[2],
			gyro_simulated_at ? T("simulated") : gyro_filter.still_count ? T("learnt") : T("lay still"));
}

/* ---------- the controller ports (vita_ctrl_ports.c) */

static void ctrl_sample_from(struct vita_ctrl_sample *sample, const SceCtrlData *data)
{
	sample->buttons = data->buttons;
	sample->lx = data->lx;
	sample->ly = data->ly;
	sample->rx = data->rx;
	sample->ry = data->ry;
}

/* the samples the system took since the last read (up to a second's: a
frame of the game can take that long - the live lobby going live, a
screen's first frame), a button pressed in any of them pressed now, the
sticks as the newest has them: a tap shorter than the frame it fell in was
lost when only the newest sample was read (the owner, insider.15: Cross on
BROWSE GAMES as the lobby went live, a 400 ms frame, did nothing). Each
port's newest time kept */
#define CTRL_SAMPLES 64
static unsigned long long ctrl_newest[1 + VITA_CTRL_PORTS];

static void ctrl_sample_latched(struct vita_ctrl_sample *sample, const SceCtrlData *data, int count, int slot)
{
	unsigned int buttons = 0;
	int index, newest = 0;

	for (index = 1; index < count; index++)
	{
		if (data[index].timeStamp > data[newest].timeStamp)
			newest = index;
	}
	for (index = 0; index < count; index++)
	{
		if (data[index].timeStamp > ctrl_newest[slot])
			buttons |= data[index].buttons;
	}
	ctrl_sample_from(sample, &data[newest]);
	sample->buttons = data[newest].buttons | buttons;
	if (data[newest].timeStamp > ctrl_newest[slot])
		ctrl_newest[slot] = data[newest].timeStamp;
}

/* (debug) HALO_PAD_REST=lx,ly,rx,ry: the Vita's own sticks as worn ones give them, resting at these values in
place of 128 (an emulator's rest in the middle): each value moved by as much, held at the ends */
static void ctrl_test_rest(struct vita_ctrl_sample *sample)
{
	static int read, shift[4];
	unsigned char *axes[4] = { &sample->lx, &sample->ly, &sample->rx, &sample->ry };
	int index;

	if (!read)
	{
		const char *text = getenv("HALO_PAD_REST");
		int rest[4] = { 128, 128, 128, 128 };

		read = 1;
		if (text && sscanf(text, "%d,%d,%d,%d", &rest[0], &rest[1], &rest[2], &rest[3]) >= 1)
			for (index = 0; index < 4; index++)
				shift[index] = rest[index] - 128;
	}
	for (index = 0; index < 4; index++)
	{
		int value = *axes[index] + shift[index];

		*axes[index] = (unsigned char)(value < 0 ? 0 : value > 255 ? 255 : value);
	}
}

static int ctrl_read_vita(struct vita_ctrl_sample *sample)
{
	SceCtrlData data[CTRL_SAMPLES];
	int result, index;

	memset(data, 0, sizeof(data));
	for (index = 0; index < CTRL_SAMPLES; index++)
		data[index].lx = data[index].ly = data[index].rx = data[index].ry = 128;
	result = sceCtrlPeekBufferPositive(0, data, CTRL_SAMPLES);
	if (result > 0)
		ctrl_sample_latched(sample, data, result > CTRL_SAMPLES ? CTRL_SAMPLES : result, 0);
	else
		ctrl_sample_from(sample, &data[0]);
	ctrl_test_rest(sample);
	return result;
}

static int ctrl_test_paired(void)
{
	static int paired = -1;

	if (paired < 0)
		paired = getenv("HALO_PAD_PAIRED") && atoi(getenv("HALO_PAD_PAIRED"));
	return paired;
}

static int ctrl_read_port(int port, struct vita_ctrl_sample *sample)
{
	SceCtrlData data[CTRL_SAMPLES];
	int result, index;

	if (port == 1 && ctrl_test_paired())
	{
		sample->buttons = pad_script_paired.buttons;
		sample->lx = pad_script_paired.lx ? pad_script_paired.lx : 128;
		sample->ly = pad_script_paired.ly ? pad_script_paired.ly : 128;
		sample->rx = pad_script_paired.rx ? pad_script_paired.rx : 128;
		sample->ry = pad_script_paired.ry ? pad_script_paired.ry : 128;
		return 1;
	}

	memset(data, 0, sizeof(data));
	for (index = 0; index < CTRL_SAMPLES; index++)
		data[index].lx = data[index].ly = data[index].rx = data[index].ry = 128;
	result = sceCtrlPeekBufferPositive2(port, data, CTRL_SAMPLES);
	if (result > 0 && port >= 1 && port <= VITA_CTRL_PORTS)
		ctrl_sample_latched(sample, data, result > CTRL_SAMPLES ? CTRL_SAMPLES : result, port);
	else if (result >= 0)
		ctrl_sample_from(sample, &data[0]);
	return result;
}

static int ctrl_port_types(unsigned char types[VITA_CTRL_PORTS])
{
	SceCtrlPortInfo info;
	int result, port;

	memset(&info, 0, sizeof(info));
	result = sceCtrlGetControllerPortInfo(&info);
	for (port = 0; port < VITA_CTRL_PORTS; port++)
		types[port] = info.port[port];
	if (ctrl_test_paired())
	{
		types[1] = SCE_CTRL_TYPE_DS4;
		return 0;
	}
	return result;
}

static const struct vita_ctrl_layer ctrl_layer = { ctrl_read_vita, ctrl_read_port, ctrl_port_types, vita_host_log };
static struct vita_ctrl_ports ctrl_ports;

/* (debug) HALO_TEST_CHECKPOINTS=T1,T2,... (or T1/T2/...): at each of those times (seconds
from the program's start) the game saves a checkpoint (the odd ones: the
first, third, ...) or reverts to the last (the even ones), as the game's
game_save_totally_unsafe and game_revert do: tests of checkpoints and reverts
without anyone at the Vita. Read with the pad, on the game's thread */
void main_save_map_nonsafe(void);
void main_revert_map(void);

static void test_checkpoints_poll(unsigned long long now)
{
	static int checked, count, next;
	static unsigned long long times[32];

	if (!checked)
	{
		const char *text = getenv("HALO_TEST_CHECKPOINTS");

		checked = 1;
		while (text && *text && count < 32)
		{
			char *end;
			double seconds = strtod(text, &end);

			if (end == text)
				break;
			times[count++] = (unsigned long long)(seconds * 1000000.0);
			text = *end == ',' || *end == '/' ? end + 1 : end;
		}
	}
	if (next >= count || now < times[next])
		return;
	if (next % 2 == 0)
		main_save_map_nonsafe();
	else
		main_revert_map();
	vita_host_log(next % 2 == 0 ? "test: checkpoint asked for (HALO_TEST_CHECKPOINTS)" :
		"test: revert asked for (HALO_TEST_CHECKPOINTS)");
	next++;
}

/* the settings' Stick centre (0 off, 1 auto: every game, 2 halo2_3: Halo 2 and Halo 3 only) and the game played */
static int stick_centre_choice, stick_centre_game;

void vita_host_pad_game(int game)
{
	stick_centre_game = game;
	ctrl_ports.rest_on = stick_centre_choice == 1 || (stick_centre_choice == 2 && game != 0);
}

/* whose the paired controllers are (input.paired_controllers, read again
after a change in the settings): the first player's, or players' of their
own. On a PS TV the first of them is the first player's either way: it has no
buttons of its own */
static void ctrl_players_read(void)
{
	static unsigned long settings_seen;
	static int settings_read;
	const char *stick_centre;

	if (settings_read && settings_seen == halo_settings_generation)
		return;
	settings_read = 1;
	settings_seen = halo_settings_generation;
	/* (the settings' Stick centre: each stick from where it rests, in every game or in Halo 2 and Halo 3 only) */
	stick_centre = config_string("input.stick_centre");
	stick_centre_choice = !strcmp(stick_centre, "auto") ? 1 : !strcmp(stick_centre, "off") ? 0 : 2;
	vita_host_pad_game(stick_centre_game);
	/* ((debug) HALO_PAD_TV=1: as a PS TV) */
	ctrl_ports.tv = sceKernelGetModel() == SCE_KERNEL_MODEL_VITATV || (getenv("HALO_PAD_TV") && atoi(getenv("HALO_PAD_TV")));
	if (strcmp(config_string("input.paired_controllers"), "own"))
		ctrl_ports.own_first = 0;
	else
		ctrl_ports.own_first = sceKernelGetModel() == SCE_KERNEL_MODEL_VITATV ? 2 : 1;
}

int vita_host_player_pad_read(int player, struct vita_host_pad *pad)
{
	static int script_players = -1;
	struct vita_ctrl_sample sample;
	const struct vita_host_pad *script = &pad_script_players[player];
	int connected = vita_ctrl_ports_player(&ctrl_ports, player, &sample);

	if (script_players < 0)
		script_players = getenv("HALO_PAD_PLAYERS") ? atoi(getenv("HALO_PAD_PLAYERS")) : 0;
	memset(pad, 0, sizeof(*pad));
	pad->buttons = sample.buttons;
	pad->full = sample.full;
	pad->paired = sample.paired;
	pad->lx = sample.lx;
	pad->ly = sample.ly;
	pad->rx = sample.rx;
	pad->ry = sample.ry;
	if (player < script_players)
	{
		connected = 1;
		pad->buttons |= script->buttons;
		if (script->lx != 128)
			pad->lx = script->lx;
		if (script->ly != 128)
			pad->ly = script->ly;
		if (script->rx != 128)
			pad->rx = script->rx;
		if (script->ry != 128)
			pad->ry = script->ry;
	}
	return connected;
}

void vita_host_pad_read(struct vita_host_pad *pad)
{
	static int started;
	struct vita_ctrl_sample data;
	unsigned long long now;
	static unsigned char stick_at[4][4] = { { 128, 128, 128, 128 }, { 128, 128, 128, 128 }, { 128, 128, 128, 128 },
		{ 128, 128, 128, 128 } };
	int touches_started = 0;
	int sticks;
	int player;

	if (!started)
	{
		started = 1;
		sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
		/* (the paired controllers' calls take the extended mode) */
		sceCtrlSetSamplingModeExt(SCE_CTRL_MODE_ANALOG_WIDE);
		touch_start();
		gyro_start();
	}
	now = sceKernelGetProcessTimeWide();
	test_checkpoints_poll(now);
	/* the Vita's buttons and sticks, and a paired controller's (port 1 to
	4: a PS TV's DualShocks, or a pad a plugin puts there) */
	ctrl_players_read();
	vita_ctrl_ports_read(&ctrl_ports, &ctrl_layer, now, &data);
	pad->buttons = data.buttons;
	pad->full = data.full;
	pad->paired = data.paired;
	pad->lx = data.lx;
	pad->ly = data.ly;
	pad->rx = data.rx;
	pad->ry = data.ry;

	pad_script_poll(now);
	{
		unsigned long before = pad->buttons;

		pad_script_apply(pad, now);
		test_hold_apply(pad);
		/* (what a test presses on the Vita's own buttons) */
		pad->full |= pad->buttons & ~before;
	}
	pad->touch = touch_read(now, &touches_started);
	gyro_read(now, pad->gyro);
	/* (a finger coming down is input too; one left resting on the rear
	pad is not, after its first frame; the gyroscope never is) */
	/* (the pad's word also carries states that are nobody's press: headphones
	in, the volume keys, input taken by the system; only the buttons count) */
	sticks = stick_moved_from(data.lx, &stick_at[0][0]) | stick_moved_from(data.ly, &stick_at[0][1]) |
		stick_moved_from(data.rx, &stick_at[0][2]) | stick_moved_from(data.ry, &stick_at[0][3]);
	if ((data.buttons & INPUT_BUTTONS) || (pad->buttons & INPUT_BUTTONS) || sticks || touches_started ||
		!vita_host_last_input_us)
	{
		vita_host_last_input_us = now;
		vita_host_last_input_what = ((unsigned long long)(data.buttons | pad->buttons) << 32) |
			((unsigned long long)data.lx << 24) | ((unsigned long long)data.ly << 16) |
			((unsigned long long)data.rx << 8) | data.ry | (touches_started ? 1ull << 63 : 0);
	}
	vita_host_cutscene_playing = game_time_initialized() && cinematic_in_progress();
	vita_host_last_pad_read_us = now;
	for (player = 1; player < 4; player++)
	{
		if (!vita_ctrl_ports_player(&ctrl_ports, player, &data))
			continue;
		sticks = stick_moved_from(data.lx, &stick_at[player][0]) | stick_moved_from(data.ly, &stick_at[player][1]) |
			stick_moved_from(data.rx, &stick_at[player][2]) | stick_moved_from(data.ry, &stick_at[player][3]);
		if ((data.buttons & INPUT_BUTTONS) || sticks)
			vita_host_last_input_us = now;
	}
}
