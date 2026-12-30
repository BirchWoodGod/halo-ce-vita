/*
CHAT.H

Text chat between Chupathingy machines, bridged to OpenCE's (chat.c;
docs/delta/peer.md, Chat).
*/

#ifndef __CHAT_H
#define __CHAT_H

/* each frame, from the main loop (main.c): the host's routing, the lines
heard, the keys */
void chat_update(void);

/* over the HUD of a local player (hud.c): the recent lines, the line
being typed, the log */
void chat_draw(short local_player_index);
/* ... over the carnage report, which covers the players' views
(render.c's render_nonplayer_frame, after the report is drawn): the same
lines below its rule, left of its prompt */
void chat_draw_report(void);

/* the same lines in the overlay, in the area left to right, top to bottom
(the menus' 640x480 units, the lines up from its bottom), for the lobby
(lobby_screen.c), whose screens the overlay draws over the game's picture
and its lines. Builds with the overlay (HALO_GAME_BROWSER) */
void chat_draw_overlay(float left, float top, float right, float bottom);

/* the host's (a dedicated server's sv_say, its notices): a server line to
every Chupathingy machine of the game, and this machine's own player; 0 if
no machine could take it */
int chat_server_say(char const *text);

/* the host's notice to one OpenCE machine, over OpenCE's chat (as its
welcome is sent): 0 if it could not be sent (not hosting a game in
progress, a Chupathingy machine, or OpenCE's chat off here) */
int chat_host_notice_to_machine(short machine, char const *text);

/* (the host) a server message to one machine alone: a Chupathingy game's
chat line, an OpenCE game's host notice (while its chat is bridged); 0 if
that game cannot be told */
int chat_host_notice(int machine_index, char const *text);

/* (the host: a dedicated server's OPs, server_commands.c) what a player's
line is to the OPs, asked as the host hears it, before anything else sees it
(the player's slot in the network game's list): plain, taken (the line is
said to nobody: "!op <code>" or an OP's command), tagged (an OP's line,
"[OP] " before its text) or refused (one claiming "[OP]" from a player who
is none). NULL for none */
enum
{
	CHAT_OP_LINE_PLAIN,
	CHAT_OP_LINE_TAKEN,
	CHAT_OP_LINE_TAGGED,
	CHAT_OP_LINE_REFUSED
};
void chat_set_op_check(int (*check)(int machine_index, int slot, char const *text, int length));

/* a note of this machine's own in the chat (as its refusals are): what
came of the player's ask to change teams (team_change.c) */
void chat_note(char const *text);
/* (network_test.c's) a line said to everyone, as a player typed it */
void chat_test_say(char const *text);
/* the log's last lines, newest last, as UTF-8 (a second screen's) */
int chat_recent_lines(char lines[][160], int maximum);

/* (network_distributed.c) one of OpenCE's chat messages
(_distributed_message_chat_up, _down or _config; delta_chat_bridge.h): its
first entry (size bytes; NULL or 0 for a malformed message, dropped and
logged once), from a machine (the host's, NONE on a client), and whether it
came over the sender's stream (anything else is dropped) */
void chat_bridge_message(long machine_index, int type, void const *entry, int size, int from_stream);
/* (network_distributed.c) one of OpenCE's lobby chat messages, between a
network game's rounds (DELTA_CHAT_BRIDGE_LOBBY_UP, _DOWN or _CONFIG): its
entry (size bytes), from a machine (the host's, NONE on a client), over the
sender's stream (network_distributed_lobby_message takes no other) */
void chat_bridge_lobby_message(long machine_index, int type, void const *entry, int size);

/* (network_distributed.c, a client) the host's notice for the console
(_distributed_message_notice), printable ASCII: also a system line of the
chat, whatever chat the host has (an OpenCE host sends its server
messages, its message of the day and its dedicated server's word that way,
and so may a Delta one); a line the chat had in the last few seconds,
either way, is left out */
void chat_host_console_notice(char const *text);

/* the host's mode (enum delta_chat_mode) and whether it filters blocked
words: a dedicated server's settings (a player's host reads network.chat
and network.chat_filter) */
void chat_host_set(int mode, int filter);
int chat_host_mode(void);
int chat_host_filter(void);

/* whether OpenCE players may chat in this host's games (over OpenCE's own
chat, bridged), while its chat is on: a dedicated server's chat_legacy, or
a player's host's network.chat_legacy */
void chat_host_set_legacy(int legacy);
int chat_host_legacy(void);

/* whether the host repeats the announcer's multi-kills and sprees in the
chat (network_distributed.c): a dedicated server's chat_announcer, a
player's host's network.chat_announcer. Off unless set, as retail had none */
void chat_host_set_announcer(int on);
int chat_host_announcer(void);

/* (the host) a line to everyone of the game: the server's line to every
Chupathingy machine and this one's own player, the host's notice to each
OpenCE machine with a player in it; 1 if anyone was told */
int chat_host_say_everyone(char const *text);
/* ... the announcer's line (a multi-kill, a spree), only while
chat_host_announcer() is on: 0 when off */
int chat_host_announce(char const *text);

/* (a dedicated server's) the seconds a player's chat pauses once they say
too much too fast (0: none; 5 unless set), and the welcome each Chupathingy
player is sent as they join (NULL or empty: none) */
void chat_host_set_cooldown(int seconds);
/* (the host) each chat pause twice the last for a player who keeps on, from
the cooldown again after a quiet stretch: off unless set */
void chat_host_set_cooldown_grows(int grows);
int chat_host_cooldown_grows(void);
int chat_host_cooldown(void);
void chat_host_set_welcome(char const *text);
char const *chat_host_welcome(void);
/* (a dedicated server's welcome_everyone) the welcome reaches every player:
OpenCE players too whether or not their chat is on (the OpenCE line's text
in its place when that is set), and Custom Edition players (server_ce.c,
unless ce_welcome is set). Off unless set */
void chat_host_set_welcome_everyone(int everyone);
int chat_host_welcome_everyone(void);

/* the line each OpenCE player (no Delta session) is sent once a join, a few
seconds after they spawn, that this is a Chupathingy game (opence_welcome.h):
on or off, and its text (1 to 63 characters of printable ASCII without '|';
NULL, empty or another: the default). A dedicated server's opence_welcome
and opence_welcome_text; a player's host reads network.opence_welcome, with
the default text. Off unless set */
void chat_host_set_opence_welcome(int on, char const *text);
int chat_host_opence_welcome(void);
char const *chat_host_opence_welcome_text(void);

/* this copy's own mute of a machine's player (the chat log's M, and the
Guide's Players here): whether they are muted, and muted or not. wchar_t
is the game's UTF-16. To ask, machine NONE matches the name on any machine,
and name NULL anyone muted on the machine */
/* (#2974) names with their Quake color codes as chat shows them: out
without the codes (its length); for the overlay, UTF-8 and each byte's code
(all 0 with chat.colors off), and that drawn, each run in its color (its
width) */
long chat_plain_name(wchar_t const *name, wchar_t *out, long size);
int chat_overlay_name(wchar_t const *name, char *out, byte *codes, int size);
float chat_overlay_name_draw(int font, float size, float x, float y, unsigned int color, char const *text,
	byte const *codes);

boolean chat_local_muted(short machine, wchar_t const *name);
void chat_local_mute(short machine, wchar_t const *name, boolean mute);

/* (the dedicated server's) whether a machine's player is signed in as a
moderator with a role here: its lines are marked as a moderator's */
void chat_set_moderator_check(int (*check)(int machine_index));

#endif
