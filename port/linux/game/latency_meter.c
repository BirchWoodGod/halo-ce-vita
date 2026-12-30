/*
LATENCY_METER.C

The ping meter of a network game, after Lord BirchWood's latency meter in
his Vita port: "Ping 45 ms" with four bars at the top right of the screen,
green below 80 ms, yellow below 150, red from there, while a network game
(multiplayer or co-op) is played. display.ping_meter turns it on; it is off
by default, as the Xbox had none.

What it shows is the scoreboard's Ping column (game_engine.c): a player's
round trip as the host measures it (network_distributed.c's
distributed_player_ping). Nothing is sent for it.

- A client shows its own player's, from the table of pings the host sends
  every two seconds. Before one comes (or with a host that sends none), it
  shows the round trip it times itself from the host's echo of its ticks
  (distributed_own_round_trip_ticks), else "Ping -- ms". When the host has
  sent nothing for two seconds, it shows "Connection problem" instead, before
  the game's own warning (network_client_manager.c, at five seconds).
- The host shows "Max ping": its slowest client's. Alone, it shows nothing.

Never drawn over the menus, the game's end, or a cutscene (but a connection
problem shows over one).

display.net_info (off by default) adds the network info overlay under it,
the facts Halo 2 kept as debug text tokens and never drew (net_info_rules.h):
the share of the host's ticks that never came ("Loss", a client's), this
machine's game traffic up and down in kbit/s, and its NAT's kind as Xbox Live
named them (Open, Moderate, Strict) from what internet play learned. All of
it is measured here; nothing is sent for it. A build without the game list
(a console's) shows the ping and the loss.
*/

#include "cseries.h"
#include "cutscene/cinematics.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "interface/interface.h"
#include "interface/ui_widget.h"
#include "math/integer_math.h"
#include "memory/data.h"
#include "networking/network_client_manager.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "text/draw_string.h"
#include "text/font_group.h"
#include "text/unicode.h"

#include "network_distributed.h"
#include "latency_meter.h"
#include "net_info_rules.h"
#ifdef HALO_GAME_BROWSER
#include "../src/p2p.h"
#endif

/* ---------- constants */

enum
{
	/* the colors' bounds (milliseconds): green below the first, yellow
	below the second, red from it; four bars below the first, three below
	the second, two below the third, then one */
	LATENCY_GOOD_MILLISECONDS = 80,
	LATENCY_FAIR_MILLISECONDS = 150,
	LATENCY_POOR_MILLISECONDS = 250,
	LATENCY_BARS = 4,
	/* the host silent this long is a connection problem ... */
	LATENCY_SILENT_MILLISECONDS = 2000,
	/* ... but a frame of this machine's own this long starts its count over */
	LATENCY_STALL_MILLISECONDS = 500,
	/* the largest number shown */
	LATENCY_MAXIMUM_MILLISECONDS = 9999,
	/* the meter's place: its right edge from the window's, its bars' width
	and gap, and the gap before the text (all in window pixels) */
	LATENCY_RIGHT_MARGIN = 12,
	LATENCY_BAR_WIDTH = 4,
	LATENCY_BAR_GAP = 1,
	LATENCY_TEXT_GAP = 4,
	/* the network info's lines under the meter, and how often its numbers
	are taken (a window of this long) */
	NET_INFO_LINES = 3,
	NET_INFO_WINDOW_MILLISECONDS = 2000,
};

/* draw_string's justifications (as ui_widget.c and hud_messaging.c have them) */
enum
{
	_text_justification_left,
	_text_justification_right,
	_text_justification_center,
};

/* its top: this share of the screen's height down, under the shields and
health at the top right */
#define LATENCY_TOP_FRACTION 0.15f

/* ---------- prototypes */

int config_boolean(char const *name);
unsigned long config_changes(void);
unsigned long system_milliseconds(void);
#ifdef HALO_GAME_BROWSER
/* xnet.c's: the game's datagrams and stream bytes each way */
void xnet_datagram_counts(unsigned long *sent, unsigned long *sent_bytes, unsigned long *received,
	unsigned long *received_bytes);
void xnet_stream_counts(unsigned long *writes, unsigned long *written_bytes, unsigned long *reads,
	unsigned long *read_bytes);
#endif

/* ---------- globals */

/* the network info's window: the host's ticks heard in it, the bytes when
it began, and the last whole window's numbers (NONE: none yet) */
static struct
{
	unsigned long started;
	struct net_info_ticks ticks;
	unsigned long up_bytes;
	unsigned long down_bytes;
	long loss;
	long up_kbits;
	long down_kbits;
} net_info;

/* ---------- private code */

static boolean latency_meter_enabled(
	void)
{
	static unsigned long changes_seen;
	static boolean enabled;
	static boolean read;
	unsigned long changes = config_changes();

	if (!read || changes != changes_seen)
	{
		enabled = config_boolean("display.ping_meter") ? TRUE : FALSE;
		changes_seen = changes;
		read = TRUE;
	}
	return enabled;
}

/* the bars a round trip earns, and their color */
static short latency_bars(
	long milliseconds,
	real_argb_color *color)
{
	short bars;

	color->alpha = 1.0f;
	if (milliseconds < LATENCY_GOOD_MILLISECONDS)
	{
		bars = 4;
		color->red = 0.35f;
		color->green = 1.0f;
		color->blue = 0.35f;
	}
	else if (milliseconds < LATENCY_FAIR_MILLISECONDS)
	{
		bars = 3;
		color->red = 1.0f;
		color->green = 0.85f;
		color->blue = 0.25f;
	}
	else
	{
		bars = milliseconds < LATENCY_POOR_MILLISECONDS ? 2 : 1;
		color->red = 1.0f;
		color->green = 0.3f;
		color->blue = 0.3f;
	}
	return bars;
}

static pixel32 latency_pixel(
	real_argb_color const *color)
{
	return ((pixel32)(PIN(color->alpha, 0.0f, 1.0f) * 255.0f + 0.5f) << 24) |
		((pixel32)(PIN(color->red, 0.0f, 1.0f) * 255.0f + 0.5f) << 16) |
		((pixel32)(PIN(color->green, 0.0f, 1.0f) * 255.0f + 0.5f) << 8) |
		(pixel32)(PIN(color->blue, 0.0f, 1.0f) * 255.0f + 0.5f);
}

static boolean net_info_enabled(
	void)
{
	static unsigned long changes_seen;
	static boolean enabled;
	static boolean read;
	unsigned long changes = config_changes();

	if (!read || changes != changes_seen)
	{
		enabled = config_boolean("display.net_info") ? TRUE : FALSE;
		changes_seen = changes;
		read = TRUE;
	}
	return enabled;
}

static boolean latency_meter_shown(
	void)
{
	short connection;

	/* (the settings first: off, nothing else is asked each frame) */
	if (!latency_meter_enabled() && !net_info_enabled())
		return FALSE;
	connection = game_connection();
	return (connection == _game_connection_network_client || connection == _game_connection_network_server) &&
		game_in_progress() && !main_menu_is_active() && !game_engine_showing_postgame();
}

/* (a client) its own player's ping, NONE when it has none */
static long latency_own_ping(
	void)
{
	short local_player_index;
	real round_trip_ticks;

	for (local_player_index = local_player_get_next(NONE);
		local_player_index != NONE;
		local_player_index = local_player_get_next(local_player_index))
	{
		long player_index = local_player_get_player_index(local_player_index);

		if (player_index != NONE)
		{
			long ping = distributed_player_ping((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index));

			if (ping != NONE)
				return ping;
		}
	}
	round_trip_ticks = distributed_own_round_trip_ticks();
	if (round_trip_ticks > 0.0f)
		return (long)(round_trip_ticks * 1000.0f / TICKS_PER_SECOND + 0.5f);
	return NONE;
}

/* (a client) when this machine began listening without a break: its first
frame with the meter up, or its first after a frame of its own that took
longer than LATENCY_STALL_MILLISECONDS (a level loading, a BSP switching).
Its own wait is not the host's silence: what came meanwhile is read in the
frames after. Only the first of such frames in a row starts it over, so a
machine slow all the time still shows a host gone quiet */
static struct
{
	boolean listening;
	boolean stalled;
	unsigned long since;
	unsigned long last_frame;
} latency_listening;

/* (a client) how long the host has been silent: its connection's stream and
its game messages both quiet, and this machine listening all that time;
NONE when it isn't playing in a host's game */
static long latency_host_silent_milliseconds(
	void)
{
	unsigned long now = system_milliseconds();
	long silent = network_game_client_silent_milliseconds();
	long messages = distributed_host_silent_milliseconds();
	boolean stalled = latency_listening.listening && now - latency_listening.last_frame > LATENCY_STALL_MILLISECONDS;

	if (!latency_listening.listening || (stalled && !latency_listening.stalled))
		latency_listening.since = now;
	latency_listening.stalled = stalled;
	latency_listening.listening = TRUE;
	latency_listening.last_frame = now;
	if (silent != NONE && messages != NONE)
		silent = MIN(silent, messages);
	if (silent != NONE)
		silent = MIN(silent, (long)MIN(now - latency_listening.since, 3600000UL));
	return silent;
}

/* (the host) its slowest client's ping, NONE with no client's known */
static long latency_slowest_client_ping(
	void)
{
	long slowest = NONE;
	short player_index;

	for (player_index = 0; player_index < MAXIMUM_TRACKED_PLAYERS; player_index++)
	{
		/* (its own players' are 0, as on the scoreboard: not a client's) */
		long ping = distributed_player_machine(player_index) != NONE ? distributed_player_ping(player_index) : NONE;

		if (ping != NONE && ping > slowest)
			slowest = ping;
	}
	return slowest;
}

/* the game's bytes so far each way (0 without the game list's sockets) */
static void net_info_bytes(
	unsigned long *up,
	unsigned long *down)
{
	*up = *down = 0;
#ifdef HALO_GAME_BROWSER
	{
		unsigned long datagrams[4], streams[4];

		xnet_datagram_counts(&datagrams[0], &datagrams[1], &datagrams[2], &datagrams[3]);
		xnet_stream_counts(&streams[0], &streams[1], &streams[2], &streams[3]);
		*up = datagrams[1] + streams[1];
		*down = datagrams[3] + streams[3];
	}
#endif
}

static void net_info_start(
	unsigned long now)
{
	net_info.started = now;
	net_info_ticks_reset(&net_info.ticks);
	net_info_bytes(&net_info.up_bytes, &net_info.down_bytes);
}

/* the window's numbers, once it has run its time */
static void net_info_update(
	void)
{
	unsigned long now = system_milliseconds();
	unsigned long elapsed = now - net_info.started;
	unsigned long up, down;
	long newest = net_info.ticks.newest;

	if (!net_info.started)
	{
		net_info.loss = net_info.up_kbits = net_info.down_kbits = NONE;
		net_info_start(now);
		return;
	}
	if (elapsed < NET_INFO_WINDOW_MILLISECONDS)
		return;
	net_info_bytes(&up, &down);
	net_info.loss = net_info_loss_percent(net_info.ticks.heard, net_info.ticks.skipped);
	if (net_info.loss < 0)
		net_info.loss = NONE;
#ifdef HALO_GAME_BROWSER
	net_info.up_kbits = net_info_kbits(up - net_info.up_bytes, elapsed);
	net_info.down_kbits = net_info_kbits(down - net_info.down_bytes, elapsed);
#endif
	net_info_start(now);
	/* (the next window's first tick is told against this one's last) */
	net_info.ticks.newest = newest;
}

/* the NAT's word, "--" when internet play is off or still looking */
static char const *net_info_nat_text(
	void)
{
#ifdef HALO_GAME_BROWSER
	struct p2p_reach reach;

	if (p2p_hosting_reach(&reach))
		return net_info_nat_word(net_info_nat(reach.upnp == P2P_UPNP_FORWARDED, reach.strict, reach.settled,
			reach.stun_answers));
#endif
	return net_info_nat_word(NET_INFO_NAT_UNKNOWN);
}

/* ---------- public code */

void latency_meter_host_tick(
	long game_time)
{
	if (net_info.started)
		net_info_tick_heard(&net_info.ticks, game_time);
}

void latency_meter_draw(
	void)
{
	long font_index;
	struct font_header *font;
	short line_height;
	short bar_height;
	short top;
	short right;
	short bars = 0;
	short index;
	long ping;
	long silent;
	boolean ping_row = TRUE;
	boolean info = net_info_enabled();
	wchar_t text[32];
	real_argb_color color;
	rectangle2d bounds;

	if (!latency_meter_shown())
	{
		latency_listening.listening = FALSE;
		net_info.started = 0;
		return;
	}
	if (info)
		net_info_update();
	silent = game_connection() == _game_connection_network_client ? latency_host_silent_milliseconds() : NONE;
	if (cinematic_in_progress() && silent < LATENCY_SILENT_MILLISECONDS)
		return;
	font_index = interface_get_tag_index(_interface_font_terminal);
	if (font_index == NONE)
		return;
	font = font_definition_get(font_index);
	line_height = (short)(font->ascending_height + font->descending_height + font->leading_height);
	if (line_height <= 0)
		return;
	if (game_connection() == _game_connection_network_server)
	{
		ping = latency_slowest_client_ping();
		if (ping == NONE)
		{
			/* (alone: no ping to show, only the network info) */
			if (!info)
				return;
			ping_row = FALSE;
		}
		else
		{
			bars = latency_bars(ping, &color);
			usnprintf(text, NUMBEROF(text), L"Max ping %ld ms", MIN(ping, (long)LATENCY_MAXIMUM_MILLISECONDS));
		}
	}
	else if (silent >= LATENCY_SILENT_MILLISECONDS)
	{
		/* (pulsing, with the bars dark) */
		color.alpha = system_milliseconds() % 1000 < 500 ? 1.0f : 0.45f;
		color.red = 1.0f;
		color.green = 0.3f;
		color.blue = 0.3f;
		usnprintf(text, NUMBEROF(text), L"Connection problem");
	}
	else
	{
		ping = latency_own_ping();
		if (ping == NONE)
		{
			color.alpha = 1.0f;
			color.red = color.green = color.blue = 0.6f;
			usnprintf(text, NUMBEROF(text), L"Ping -- ms");
		}
		else
		{
			bars = latency_bars(ping, &color);
			usnprintf(text, NUMBEROF(text), L"Ping %ld ms", MIN(ping, (long)LATENCY_MAXIMUM_MILLISECONDS));
		}
	}
	text[NUMBEROF(text) - 1] = 0;

	bounds = render.camera.window_bounds;
	offset_rectangle2d(&bounds, (short)-render.camera.viewport_bounds.x0, (short)-render.camera.viewport_bounds.y0);
	top = (short)(bounds.y0 + (bounds.y1 - bounds.y0) * LATENCY_TOP_FRACTION);
	right = (short)(bounds.x1 - LATENCY_RIGHT_MARGIN);
	if (ping_row)
	{
		rectangle2d text_bounds = bounds;

		/* the bars, rising left to right, as many lit as earned */
		bar_height = (short)MAX(line_height - 4, 4);
		for (index = 0; index < LATENCY_BARS; index++)
		{
			rectangle2d bar;
			real_argb_color bar_color = color;
			short height = (short)(bar_height * (index + 1) / LATENCY_BARS);

			if (index >= bars)
			{
				bar_color.red = bar_color.green = bar_color.blue = 0.25f;
				bar_color.alpha = 0.6f * color.alpha;
			}
			bar.x0 = (short)(right - (LATENCY_BARS - index) * (LATENCY_BAR_WIDTH + LATENCY_BAR_GAP) + LATENCY_BAR_GAP);
			bar.x1 = (short)(bar.x0 + LATENCY_BAR_WIDTH);
			bar.y1 = (short)(top + line_height - 2);
			bar.y0 = (short)(bar.y1 - height);
			draw_quad(&bar, latency_pixel(&bar_color));
		}
		/* the text, right-justified to their left */
		text_bounds.x1 = (short)(right - LATENCY_BARS * (LATENCY_BAR_WIDTH + LATENCY_BAR_GAP) - LATENCY_TEXT_GAP);
		text_bounds.y0 = top;
		text_bounds.y1 = (short)(top + line_height);
		draw_string_set_draw_mode(font_index, NONE, _text_justification_right, 0, &color);
		rasterizer_draw_unicode_string(&text_bounds, NULL, NULL, 0, text);
		top = (short)(top + line_height);
	}
	/* the network info's lines under it, right-justified to the bars' edge */
	if (info)
	{
		real_argb_color info_color;
		short line;

		info_color.alpha = 1.0f;
		info_color.red = info_color.green = info_color.blue = 0.85f;
		draw_string_set_draw_mode(font_index, NONE, _text_justification_right, 0, &info_color);
		for (line = 0; line < NET_INFO_LINES; line++)
		{
			rectangle2d line_bounds = bounds;

			switch (line)
			{
			case 0:
				/* (a client's: the host's ticks it heard) */
				if (game_connection() != _game_connection_network_client)
					continue;
				if (net_info.loss == NONE)
					usnprintf(text, NUMBEROF(text), L"Loss --");
				else
					usnprintf(text, NUMBEROF(text), L"Loss %ld%%", net_info.loss);
				break;
			case 1:
				if (net_info.up_kbits == NONE || net_info.down_kbits == NONE)
					usnprintf(text, NUMBEROF(text), L"Up -- Down --");
				else
					usnprintf(text, NUMBEROF(text), L"Up %ld Down %ld kbps", MIN(net_info.up_kbits, 99999L),
						MIN(net_info.down_kbits, 99999L));
				break;
			default:
				usnprintf(text, NUMBEROF(text), L"NAT %hs", net_info_nat_text());
				break;
			}
			text[NUMBEROF(text) - 1] = 0;
			line_bounds.x1 = right;
			line_bounds.y0 = top;
			line_bounds.y1 = (short)(top + line_height);
			rasterizer_draw_unicode_string(&line_bounds, NULL, NULL, 0, text);
			top = (short)(top + line_height);
		}
	}
}
