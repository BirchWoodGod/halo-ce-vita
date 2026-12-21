/*
VITA_CTRL_PORTS_TEST.C

The controller ports (port/vita/host/vita_ctrl_ports.c) on the desktop, with
a made-up ctrl layer: the paired pads merged into the first player's, or each
with a player of its own (own_first). Build and run:

	cc -Iport/vita/include port/vita/tests/vita_ctrl_ports_test.c \
		port/vita/host/vita_ctrl_ports.c -o build/vita_ctrl_ports_test && build/vita_ctrl_ports_test
*/

#include "vita_ctrl_ports.h"

#include <stdio.h>
#include <string.h>

static struct vita_ctrl_sample pads[VITA_CTRL_PORTS];
static unsigned char types[VITA_CTRL_PORTS];
static int failures;

static int read_vita(struct vita_ctrl_sample *sample)
{
	*sample = pads[0];
	return 1;
}

static int read_port(int port, struct vita_ctrl_sample *sample)
{
	if (!types[port])
		return -1;
	*sample = pads[port];
	return 1;
}

static int port_types(unsigned char out[VITA_CTRL_PORTS])
{
	memcpy(out, types, sizeof(types));
	return 0;
}

static void check(const char *name, int right)
{
	printf("%s: %s\n", right ? "ok" : "FAILED", name);
	failures += !right;
}

int main(void)
{
	static const struct vita_ctrl_layer layer = { read_vita, read_port, port_types, NULL };
	struct vita_ctrl_ports ports;
	struct vita_ctrl_sample first, own;
	unsigned long long now = 1;
	int port;

	memset(&ports, 0, sizeof(ports));
	for (port = 0; port < VITA_CTRL_PORTS; port++)
		pads[port].lx = pads[port].ly = pads[port].rx = pads[port].ry = 128;
	pads[0].buttons = 0x4000;
	pads[1].buttons = 0x2000 | VITA_CTRL_R1;
	pads[1].lx = 255;
	pads[2].buttons = 0x8000;
	types[1] = types[2] = 4;

	vita_ctrl_ports_read(&ports, &layer, now, &first);
	check("merged: every pad's buttons, R1 as R", first.buttons == (0x4000 | 0x2000 | 0x200 | 0x8000));
	check("merged: the stick that moved", first.lx == 255);
	check("merged: no player of its own", !vita_ctrl_ports_player(&ports, 1, &own) && !own.buttons && own.lx == 128);

	ports.own_first = 1;
	vita_ctrl_ports_read(&ports, &layer, now, &first);
	check("own: the first player has the Vita's alone", first.buttons == 0x4000 && first.lx == 128);
	check("own: port 1 is Player 2", vita_ctrl_ports_player(&ports, 1, &own) && own.buttons == (0x2000 | 0x200) &&
		own.lx == 255);
	check("own: port 2 is Player 3", vita_ctrl_ports_player(&ports, 2, &own) && own.buttons == 0x8000);
	check("own: no Player 4", !vita_ctrl_ports_player(&ports, 3, &own));

	ports.own_first = 2;
	vita_ctrl_ports_read(&ports, &layer, now, &first);
	check("PS TV: port 1 stays Player 1's", first.buttons == (0x4000 | 0x2000 | 0x200) && first.lx == 255);
	check("PS TV: port 2 is Player 2", vita_ctrl_ports_player(&ports, 1, &own) && own.buttons == 0x8000);
	check("PS TV: no Player 4 past the last port", !vita_ctrl_ports_player(&ports, 3, &own) &&
		!vita_ctrl_ports_player(&ports, 4, &own));

	types[2] = 0;
	now += VITA_CTRL_PORT_INFO_US;
	vita_ctrl_ports_read(&ports, &layer, now, &first);
	check("a pad gone: its player has none", !vita_ctrl_ports_player(&ports, 1, &own) && !own.buttons);
	return failures != 0;
}
