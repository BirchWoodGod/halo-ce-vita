/*
VITA_CTRL_PORTS.H

The controller ports merged into one pad (port/vita/host/vita_ctrl_ports.c,
read by vita_input.c): port 0 is the Vita's own buttons and sticks (on a
PS TV, its first paired controller), ports 1 to 4 the paired DualShocks
(a PS TV's, or a pad a plugin puts there on a Vita). Their buttons are
ORed; each stick is the port's whose stick last left the centre's
deadzone (furthest from the centre when several did), so a resting pad
never fights the one being played. A paired pad's L1/R1 and L2/R2 are the
Vita's L and R; its L3/R3 come through as VITA_BUTTON_L3/R3 (the Xbox
sticks' clicks, vita_controls.c).

Or, for split screen (own_first set), the ports from own_first on are kept
out of that pad, each the controller of a player of its own: port own_first
the second player's, the next the third's.

The ctrl layer is a table of calls, faked by the desktop test
(port/vita/tests/vita_ctrl_ports_test.c).
*/

#ifndef __HALO_VITA_CTRL_PORTS_H
#define __HALO_VITA_CTRL_PORTS_H

/* port 0 and the four paired controllers' */
#define VITA_CTRL_PORTS 5
/* how often the paired controllers are asked for (process time, us) */
#define VITA_CTRL_PORT_INFO_US 1000000ULL
/* how far a stick must leave the centre (of 128) to take the stick */
#define VITA_CTRL_STICK_DEADZONE 24

/* the controller types sceCtrlGetControllerPortInfo gives
(SceCtrlExternalInputMode) */
#define VITA_CTRL_TYPE_UNPAIRED 0

/* the buttons a paired controller reports that the Vita's own do not
(sceCtrlPeekBufferPositive2) */
#define VITA_CTRL_L1 0x00000400UL
#define VITA_CTRL_R1 0x00000800UL

/* ---------- the sticks' rest

A worn stick rests off its middle (the dev Vita's left stick at 93 of 255,
its right at 155), and the game's dead range is measured from 128: such a
stick sits at the range's edge (or past it, Halo 3's being smaller) and the
player walks or turns with no thumb on it, while a push the other way has
twice as far to go. So where each stick rests is learnt (the settings'
Stick centre, input.stick_centre "auto"; "off" takes 128 as before) and its
values are spread again from there to both ends.

A rest is learnt from the stick lying still: both axes within
VITA_STICK_REST_SPREAD of where they were for VITA_STICK_REST_US, no further
than VITA_STICK_REST_REACH from 128 (further is a thumb holding it). The
first one is taken as it is; later ones only near the one known
(VITA_STICK_REST_NEAR: the rest wandering as the stick warms), or after
VITA_STICK_REST_LONG_US of lying still elsewhere (the first was learnt with
a thumb on the stick). */
#define VITA_STICK_REST_SPREAD 3
#define VITA_STICK_REST_REACH 56
#define VITA_STICK_REST_NEAR 10
#define VITA_STICK_REST_US 600000ULL
#define VITA_STICK_REST_LONG_US 4000000ULL

struct vita_stick_rest
{
	/* where the stick rests (x, y); 128, 128 until learnt */
	unsigned char centre[2];
	int learnt;
	/* the window it has lain still in: its lowest and highest values, since when */
	unsigned char low[2], high[2];
	unsigned long long since;
	int window;
};

/* zeroed, then this: the middle until a rest is learnt */
void vita_stick_rest_start(struct vita_stick_rest *rest);
/* one read of the stick (0..255 each axis); 1 when the rest changed */
int vita_stick_rest_sample(struct vita_stick_rest *rest, unsigned char x, unsigned char y, unsigned long long now_us);
/* a value as a stick resting at 128 would give it: the rest at 128, each side spread to its end */
unsigned char vita_stick_recentred(unsigned char value, unsigned char centre);

struct vita_ctrl_sample
{
	/* SCE_CTRL_* bits (the Vita's: VITA_BUTTON_*, vita_host.h) */
	unsigned long buttons;
	unsigned char lx, ly, rx, ry;
	/* (a merged or a player's sample) the buttons with a paired pad's bumpers
	kept apart (VITA_CTRL_L1 and R1; its L2 and R2, and the Vita's own L and
	R, the Vita's L and R bits), and whether a paired pad is the one being
	played: the last to press a button or push a stick was one, not the
	Vita's own controls */
	unsigned long full;
	int paired;
};

struct vita_ctrl_layer
{
	/* port 0 (sceCtrlPeekBufferPositive): the Vita's own buttons */
	int (*read_vita)(struct vita_ctrl_sample *sample);
	/* a paired controller, port 1 to 4 (sceCtrlPeekBufferPositive2); <0 if
	none answers */
	int (*read_port)(int port, struct vita_ctrl_sample *sample);
	/* each port's controller type (sceCtrlGetControllerPortInfo); <0 if
	the system cannot say */
	int (*port_types)(unsigned char types[VITA_CTRL_PORTS]);
	/* a line for halo.log (may be NULL) */
	void (*log)(const char *line);
};

struct vita_ctrl_ports
{
	/* when the ports were last asked for, and whether they have been */
	unsigned long long asked_at;
	int asked;
	/* the types last seen (logged when they change), and whether the
	system could say */
	unsigned char types[VITA_CTRL_PORTS];
	int types_known;
	/* the paired ports read every frame */
	unsigned char live[VITA_CTRL_PORTS];
	/* each stick's port (left, right) */
	int stick_port[2];
	/* a PS TV (the caller's): port 0 is its first controller over again, with
	the bumpers as L and R and no L2 and R2, so it is left out while a
	paired port answers */
	int tv;
	/* whether a paired pad was the last one played (vita_ctrl_sample.paired) */
	int paired_playing;
	/* where each port's sticks rest (left, right), learnt as they lie still,
	and whether the samples are spread from there (rest_on: the caller's, the
	settings' Stick centre; zeroed, off: the sticks as the ports give them) */
	struct vita_stick_rest rest[VITA_CTRL_PORTS][2];
	int rest_started;
	int rest_on;
	/* the first port with a player of its own (0: none), and those ports'
	last samples, for the players that have one */
	int own_first;
	struct vita_ctrl_sample own[VITA_CTRL_PORTS];
	unsigned char own_have[VITA_CTRL_PORTS];
};

/* the ports' state merged: the Vita's own (port 0) always, the paired
controllers' every frame while paired, asked for once a second; each
port's sticks from where they rest, with rest_on */
void vita_ctrl_ports_read(struct vita_ctrl_ports *ports, const struct vita_ctrl_layer *layer,
	unsigned long long now_us, struct vita_ctrl_sample *merged);

/* the controller of its own a player (1 to 3: the second to the fourth) had
at the last read; 0 without one, and *sample then at rest */
int vita_ctrl_ports_player(const struct vita_ctrl_ports *ports, int player, struct vita_ctrl_sample *sample);

/* (the merge alone) samples[port] for the ports have[port] says answered;
port 0 always has */
void vita_ctrl_ports_merge(struct vita_ctrl_ports *ports, const struct vita_ctrl_sample samples[VITA_CTRL_PORTS],
	const unsigned char have[VITA_CTRL_PORTS], struct vita_ctrl_sample *merged);

#endif
