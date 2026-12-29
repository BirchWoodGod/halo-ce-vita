/*
VITA_CTRL_PORTS.C

The controller ports merged into one pad (vita_ctrl_ports.h says how).
Issue #39: a DualShock 4 through the DS4Vita plugin (with reVita) reached
the system but not the game, which read port 0 only. The paired ports are
read with sceCtrlPeekBufferPositive2 (as SDL's Vita joystick driver reads
them), only while sceCtrlGetControllerPortInfo says a controller is on
them; it is asked once a second, so a Vita with none paired pays one call
a second. If the system cannot say, each port is tried once a second and
read every frame while it answers.

A Vita played with its own buttons alone gets exactly what port 0 gives:
no port answers, or a paired pad lies untouched (its sticks never leave
the deadzone, so never take a stick, and it presses no button).
*/

#include "vita_ctrl_ports.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (the Vita's L and R as sceCtrlPeekBufferPositive gives them; a paired
controller's L2 and R2 as sceCtrlPeekBufferPositive2 does) */
#define CTRL_LTRIGGER 0x00000100UL
#define CTRL_RTRIGGER 0x00000200UL
/* (the buttons a game sees: the PS button, volume and such above) */
#define CTRL_GAME_BUTTONS 0x0000ffffUL

static int stick_distance(unsigned char x, unsigned char y)
{
	int dx = (int)x - 128, dy = (int)y - 128;

	if (dx < 0)
		dx = -dx;
	if (dy < 0)
		dy = -dy;
	return dx > dy ? dx : dy;
}

/* ---------- the sticks' rest (vita_ctrl_ports.h) */

void vita_stick_rest_start(struct vita_stick_rest *rest)
{
	memset(rest, 0, sizeof(*rest));
	rest->centre[0] = rest->centre[1] = 128;
}

int vita_stick_rest_sample(struct vita_stick_rest *rest, unsigned char x, unsigned char y, unsigned long long now_us)
{
	unsigned char value[2];
	int axis, still = rest->window, near = 1, middle[2];
	unsigned long long needed;

	value[0] = x;
	value[1] = y;
	for (axis = 0; axis < 2; axis++)
	{
		int low = value[axis] < rest->low[axis] ? value[axis] : rest->low[axis];
		int high = value[axis] > rest->high[axis] ? value[axis] : rest->high[axis];

		if (high - low > VITA_STICK_REST_SPREAD)
			still = 0;
	}
	if (!still)
	{
		/* (moved: a new window from this read) */
		rest->window = 1;
		rest->since = now_us;
		for (axis = 0; axis < 2; axis++)
			rest->low[axis] = rest->high[axis] = value[axis];
		return 0;
	}
	for (axis = 0; axis < 2; axis++)
	{
		if (value[axis] < rest->low[axis])
			rest->low[axis] = value[axis];
		if (value[axis] > rest->high[axis])
			rest->high[axis] = value[axis];
		middle[axis] = (rest->low[axis] + rest->high[axis] + 1) / 2;
		if (abs(middle[axis] - 128) > VITA_STICK_REST_REACH)
			return 0;
		if (abs(middle[axis] - rest->centre[axis]) > VITA_STICK_REST_NEAR)
			near = 0;
	}
	needed = !rest->learnt || near ? VITA_STICK_REST_US : VITA_STICK_REST_LONG_US;
	if (now_us - rest->since < needed)
		return 0;
	if (rest->learnt && middle[0] == rest->centre[0] && middle[1] == rest->centre[1])
		return 0;
	rest->centre[0] = (unsigned char)middle[0];
	rest->centre[1] = (unsigned char)middle[1];
	rest->learnt = 1;
	return 1;
}

unsigned char vita_stick_recentred(unsigned char value, unsigned char centre)
{
	int offset = (int)value - (int)centre, result;

	if (centre == 128 || centre == 0 || centre == 255)
		return value;
	/* (each side spread to its own end: 0 and 255 stay the ends) */
	if (offset >= 0)
		result = 128 + (offset * 127 + (255 - centre) / 2) / (255 - centre);
	else
		result = 128 - (-offset * 128 + centre / 2) / centre;
	return (unsigned char)(result < 0 ? 0 : result > 255 ? 255 : result);
}

/* a paired pad's buttons as the game sees them: its L1/R1 and L2/R2 the
Vita's L and R, its L3/R3 kept (VITA_BUTTON_L3/R3) */
static unsigned long paired_buttons(unsigned long buttons)
{
	buttons &= CTRL_GAME_BUTTONS;
	if (buttons & VITA_CTRL_L1)
		buttons |= CTRL_LTRIGGER;
	if (buttons & VITA_CTRL_R1)
		buttons |= CTRL_RTRIGGER;
	return buttons & ~(VITA_CTRL_L1 | VITA_CTRL_R1);
}

int vita_ctrl_ports_player(const struct vita_ctrl_ports *ports, int player, struct vita_ctrl_sample *sample)
{
	int port = ports->own_first + player - 1;

	sample->buttons = sample->full = 0;
	sample->paired = 0;
	sample->lx = sample->ly = sample->rx = sample->ry = 128;
	if (!ports->own_first || player < 1 || port >= VITA_CTRL_PORTS || !ports->own_have[port])
		return 0;
	*sample = ports->own[port];
	sample->full = sample->buttons & CTRL_GAME_BUTTONS;
	sample->buttons = paired_buttons(sample->buttons);
	sample->paired = 1;
	return 1;
}

void vita_ctrl_ports_merge(struct vita_ctrl_ports *ports, const struct vita_ctrl_sample samples[VITA_CTRL_PORTS],
	const unsigned char have[VITA_CTRL_PORTS], struct vita_ctrl_sample *merged)
{
	int port, stick, own_played, paired_played = 0, any_paired = 0;
	unsigned long own_buttons = samples[0].buttons;

	for (port = 1; port < VITA_CTRL_PORTS; port++)
		any_paired |= have[port];
	/* (a PS TV's port 0 is its first controller again: left out while that one answers) */
	if (ports->tv && any_paired)
		own_buttons = 0;
	/* the buttons: port 0's as they are, and the paired pads' */
	merged->buttons = own_buttons;
	merged->full = own_buttons & ~(VITA_CTRL_L1 | VITA_CTRL_R1);
	for (port = 1; port < VITA_CTRL_PORTS; port++)
	{
		if (!have[port])
			continue;
		merged->buttons |= paired_buttons(samples[port].buttons);
		merged->full |= samples[port].buttons & CTRL_GAME_BUTTONS;
		paired_played |= (samples[port].buttons & CTRL_GAME_BUTTONS) != 0 ||
			stick_distance(samples[port].lx, samples[port].ly) > VITA_CTRL_STICK_DEADZONE ||
			stick_distance(samples[port].rx, samples[port].ry) > VITA_CTRL_STICK_DEADZONE;
	}
	/* whose controls are being played: the side that pressed or pushed last (both at once: as it was) */
	own_played = (own_buttons & CTRL_GAME_BUTTONS) != 0 || (!(ports->tv && any_paired) &&
		(stick_distance(samples[0].lx, samples[0].ly) > VITA_CTRL_STICK_DEADZONE ||
		stick_distance(samples[0].rx, samples[0].ry) > VITA_CTRL_STICK_DEADZONE));
	if (!any_paired)
		ports->paired_playing = 0;
	else if (ports->tv || (paired_played && !own_played))
		ports->paired_playing = 1;
	else if (own_played && !paired_played)
		ports->paired_playing = 0;
	merged->paired = ports->paired_playing;
	/* each stick: the port's furthest beyond the deadzone, else the one
	that last was (port 0 to begin with, and when that one goes away) */
	for (stick = 0; stick < 2; stick++)
	{
		int best = -1, best_distance = VITA_CTRL_STICK_DEADZONE;
		const struct vita_ctrl_sample *source;

		if (ports->stick_port[stick] < 0 || ports->stick_port[stick] >= VITA_CTRL_PORTS ||
			(ports->stick_port[stick] && !have[ports->stick_port[stick]]))
			ports->stick_port[stick] = 0;
		if (ports->tv && any_paired && ports->stick_port[stick] == 0)
		{
			for (port = 1; port < VITA_CTRL_PORTS && !have[port]; port++)
				;
			ports->stick_port[stick] = port;
		}
		for (port = ports->tv && any_paired ? 1 : 0; port < VITA_CTRL_PORTS; port++)
		{
			int distance;

			if (port && !have[port])
				continue;
			distance = stick ? stick_distance(samples[port].rx, samples[port].ry) :
				stick_distance(samples[port].lx, samples[port].ly);
			if (distance > best_distance)
			{
				best = port;
				best_distance = distance;
			}
		}
		if (best >= 0)
			ports->stick_port[stick] = best;
		source = &samples[ports->stick_port[stick]];
		if (stick)
		{
			merged->rx = source->rx;
			merged->ry = source->ry;
		}
		else
		{
			merged->lx = source->lx;
			merged->ly = source->ly;
		}
	}
}

static void log_types(const struct vita_ctrl_ports *ports, const struct vita_ctrl_layer *layer, int result)
{
	char line[96];

	if (!layer->log)
		return;
	if (result < 0)
		snprintf(line, sizeof(line), "pad: the controller ports are unknown (0x%08x); trying ports 1-4 each second",
			(unsigned int)result);
	else
		snprintf(line, sizeof(line), "pad: controller ports 0-4: types %u %u %u %u %u", ports->types[0],
			ports->types[1], ports->types[2], ports->types[3], ports->types[4]);
	layer->log(line);
}

static void ask_ports(struct vita_ctrl_ports *ports, const struct vita_ctrl_layer *layer)
{
	unsigned char types[VITA_CTRL_PORTS];
	int result, port, known, changed;

	memset(types, 0, sizeof(types));
	result = layer->port_types ? layer->port_types(types) : -1;
	known = result >= 0;
	for (port = 1; port < VITA_CTRL_PORTS; port++)
		ports->live[port] = known ? types[port] != VITA_CTRL_TYPE_UNPAIRED : 1;
	changed = !ports->asked || known != ports->types_known || (known && memcmp(types, ports->types, sizeof(types)));
	ports->types_known = known;
	if (known)
		memcpy(ports->types, types, sizeof(types));
	if (changed)
		log_types(ports, layer, result);
}

void vita_ctrl_ports_read(struct vita_ctrl_ports *ports, const struct vita_ctrl_layer *layer,
	unsigned long long now_us, struct vita_ctrl_sample *merged)
{
	struct vita_ctrl_sample samples[VITA_CTRL_PORTS];
	unsigned char have[VITA_CTRL_PORTS];
	int port;

	if (!ports->asked || now_us - ports->asked_at >= VITA_CTRL_PORT_INFO_US)
	{
		ask_ports(ports, layer);
		ports->asked = 1;
		ports->asked_at = now_us;
	}
	for (port = 0; port < VITA_CTRL_PORTS; port++)
	{
		samples[port].buttons = 0;
		samples[port].lx = samples[port].ly = samples[port].rx = samples[port].ry = 128;
		have[port] = 0;
	}
	layer->read_vita(&samples[0]);
	have[0] = 1;
	for (port = 1; port < VITA_CTRL_PORTS; port++)
	{
		if (!ports->live[port])
			continue;
		if (layer->read_port(port, &samples[port]) >= 0)
			have[port] = 1;
		else
		{
			/* (not again until the ports are next asked for) */
			ports->live[port] = 0;
			samples[port].buttons = 0;
			samples[port].lx = samples[port].ly = samples[port].rx = samples[port].ry = 128;
		}
	}
	/* each port's sticks: where they rest learnt, and spread from there */
	if (!ports->rest_started)
	{
		ports->rest_started = 1;
		for (port = 0; port < VITA_CTRL_PORTS; port++)
		{
			vita_stick_rest_start(&ports->rest[port][0]);
			vita_stick_rest_start(&ports->rest[port][1]);
		}
	}
	for (port = 0; port < VITA_CTRL_PORTS; port++)
	{
		struct vita_ctrl_sample *sample = &samples[port];
		int learnt;

		if (!have[port])
			continue;
		learnt = vita_stick_rest_sample(&ports->rest[port][0], sample->lx, sample->ly, now_us);
		learnt |= vita_stick_rest_sample(&ports->rest[port][1], sample->rx, sample->ry, now_us);
		if (learnt && layer->log)
		{
			char line[112];

			snprintf(line, sizeof(line), "pad: port %d's sticks rest at %u %u (left) and %u %u (right)%s", port,
				ports->rest[port][0].centre[0], ports->rest[port][0].centre[1], ports->rest[port][1].centre[0],
				ports->rest[port][1].centre[1], ports->rest_on ? "" : "; not used (Stick centre off)");
			layer->log(line);
		}
		if (!ports->rest_on)
			continue;
		sample->lx = vita_stick_recentred(sample->lx, ports->rest[port][0].centre[0]);
		sample->ly = vita_stick_recentred(sample->ly, ports->rest[port][0].centre[1]);
		sample->rx = vita_stick_recentred(sample->rx, ports->rest[port][1].centre[0]);
		sample->ry = vita_stick_recentred(sample->ry, ports->rest[port][1].centre[1]);
	}
	/* (the ports with players of their own: kept, and not merged) */
	for (port = 1; port < VITA_CTRL_PORTS; port++)
	{
		ports->own_have[port] = ports->own_first && port >= ports->own_first && have[port];
		if (!ports->own_have[port])
			continue;
		ports->own[port] = samples[port];
		have[port] = 0;
	}
	vita_ctrl_ports_merge(ports, samples, have, merged);
}
