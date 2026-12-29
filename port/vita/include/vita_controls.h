/*
VITA_CONTROLS.H

The mapping layer between the Vita's controls and the Xbox controller the
game reads (port/vita/host/vita_controls.c): the touch zones on the front
screen and the rear pad, and what the settings panel's Controls tab sets
(the Xbox button each zone presses, the Vita button of each Xbox button).
Nothing here touches the SDK, so the desktop test
(port/vita/tests/vita_controls_test.c) builds it as it is. Like
vita_host.h, the structures are of 32-bit scalars only: the platform layer
(clang, the game's ABI) and the host (VitaSDK's GCC) both use them.
*/

#ifndef __HALO_VITA_CONTROLS_H
#define __HALO_VITA_CONTROLS_H

#include <stddef.h> /* wchar_t (vita_text_name_button) */

/* ---------- touch zones */

enum
{
	VITA_TOUCH_FRONT,
	VITA_TOUCH_REAR,
};

/* the zones, in the order of their bits in vita_host_pad.touch */
enum
{
	VITA_ZONE_TOP_LEFT,
	VITA_ZONE_TOP_RIGHT,
	VITA_ZONE_LEFT_EDGE,
	VITA_ZONE_RIGHT_EDGE,
	VITA_ZONE_REAR_LEFT,
	VITA_ZONE_REAR_RIGHT,
	VITA_ZONE_COUNT
};

/* a touch on the rear pad counts once held its guard's hold time (a brush
of the fingers holding the Vita does not); a front one at once. This is
the hold of the guard Off (as before the guard) */
#define VITA_TOUCH_REAR_HOLD_US 100000ULL

/* the rear pad's guard (the panel's Rear touch guard,
HALO_TOUCH_REAR_GUARD): the hands holding the Vita rest on the pad's
border, so a finger that comes down within `edge` pixels of it never counts
(not even slid inwards), and one further in counts once held hold_ms. Off
is the pad as before the guard: no border, 0.1 s */
enum
{
	VITA_REAR_GUARD_OFF,
	VITA_REAR_GUARD_LIGHT,
	VITA_REAR_GUARD_NORMAL,
	VITA_REAR_GUARD_STRONG,
	VITA_REAR_GUARD_COUNT
};

#define VITA_REAR_GUARD_DEFAULT VITA_REAR_GUARD_NORMAL
/* (settings.txt's values and the panel's names, in the enum's order) */
#define VITA_REAR_GUARD_VALUES "off", "light", "normal", "strong"
#define VITA_REAR_GUARD_NAMES "Off", "Light", "Normal", "Strong"

struct vita_rear_guard
{
	/* the border, in the screen's pixels (VITA_TOUCH_WIDTH x HEIGHT), on
	all four sides; the hold, in milliseconds */
	int edge;
	int hold_ms;
};

extern const struct vita_rear_guard vita_rear_guards[VITA_REAR_GUARD_COUNT];

/* the guard a settings value names; VITA_REAR_GUARD_DEFAULT if none */
int vita_rear_guard_named(const char *value);

/* both panels' positions are in the screen's pixels, 960 x 544 (the rear
pad scaled to the same, as seen from the front) */
#define VITA_TOUCH_WIDTH 960
#define VITA_TOUCH_HEIGHT 544

struct vita_touch_zone
{
	int panel;
	/* the rectangle, right and bottom excluded */
	int left, top, right, bottom;
	/* the pad script's name (vita_input.c HALO_PAD_FILE) */
	const char *script_name;
};

extern const struct vita_touch_zone vita_touch_zones[VITA_ZONE_COUNT];

/* the zone a position on a panel is in, or -1 */
int vita_touch_zone_at(int panel, int x, int y);

/* one finger on a panel as the panel reports it this frame */
struct vita_touch_contact
{
	int panel;
	int id;
	int x, y;
};

#define VITA_TOUCH_TRACKED 16

/* the fingers followed from frame to frame: the zone each started in (-1:
outside every zone or in the rear pad's guarded border, so it never
counts) and since when; and the rear pad's guard (a VITA_REAR_GUARD_*, set
by the caller: zeroed, Off) */
struct vita_touch_tracker
{
	struct
	{
		int used;
		int panel, id, zone;
		unsigned long long since;
	} fingers[VITA_TOUCH_TRACKED];
	int rear_guard;
};

/* the zones held this frame (a bit per zone): each finger counts for the
zone it started in, while it stays down, once held long enough for its
panel (the rear: its guard's hold, and never one that started in the
guard's border); several fingers each count on their own. *started (if
given) is how many fingers came down this frame */
unsigned long vita_touch_update(struct vita_touch_tracker *tracker, const struct vita_touch_contact *contacts,
	int count, unsigned long long now_us, int *started);

/* ---------- the menus' pointer (the front screen, while the menus are up)

The game's menus take a pointer as the desktop's mouse (halo_ui_pointer.h,
ui_widget.c): the item under it takes the focus, a click presses A on it, a
screen's button key presses that button. On the Vita the front screen is it
(d3d8_gxm.c halo_ui_pointer_update): a finger highlights what it is on, and
lifted where it came down (within VITA_TAP_SLOP pixels, before
VITA_TAP_MICROSECONDS) is a tap, the click. */
#define VITA_TAP_SLOP 24
#define VITA_TAP_MICROSECONDS 600000ULL

struct vita_touch_pointer
{
	int down, id;
	int start_x, start_y;
	short x, y;
	unsigned long long since;
};

/* this frame's front fingers (the first one counts; the rear pad's never)
in the screen's pixels: nonzero while there is a pointer (a finger down,
or the frame it lifted), *x and *y where it is in the menus' 640x480 (the
game screen_width wide, drawn as high as the screen and centred, the menus'
640 in its middle: negative or past 640 in its margins), *moved when it
moved or came down, *tap on the frame a tap ended */
int vita_touch_pointer(struct vita_touch_pointer *pointer, const struct vita_touch_contact *contacts, int count,
	unsigned long long now_us, int screen_width, short *x, short *y, int *tap, int *moved);

/* where a place on the front screen is in the menus' 640x480 (as above: the
game screen_width wide, drawn as high as the screen and centred) */
void vita_touch_to_menus(int screen_width, int touch_x, int touch_y, short *x, short *y);

/* ---------- the Xbox controller's buttons */

/* what a touch zone presses, and what each remappable row is: the Xbox
controller's buttons (Start stays on Start). A to the right trigger are in
XINPUT_GAMEPAD_A..RIGHT_TRIGGER's order, so VITA_XBOX_A + n is analog
button n */
enum
{
	VITA_XBOX_OFF,
	VITA_XBOX_A,
	VITA_XBOX_B,
	VITA_XBOX_X,
	VITA_XBOX_Y,
	VITA_XBOX_BLACK,
	VITA_XBOX_WHITE,
	VITA_XBOX_LEFT_TRIGGER,
	VITA_XBOX_RIGHT_TRIGGER,
	VITA_XBOX_LEFT_STICK,
	VITA_XBOX_RIGHT_STICK,
	VITA_XBOX_BACK,
	VITA_XBOX_COUNT
};

/* the Xbox buttons as settings.txt values and as the panel shows them (in
the enum's order; macros, for the panel's row initialisers): each with
what it does in play where that fits the value column in every language
(20 characters), so that a touch zone is set to zoom without knowing it
is the right stick's click (testers looked for a zoom choice); the
triggers' do not fit in Spanish and are plain */
#define VITA_XBOX_VALUES "off", "a", "b", "x", "y", "black", "white", "lt", "rt", "ls", "rs", "back"
#define VITA_XBOX_NAMES "Off", "A (jump)", "B (melee)", "X (reload, action)", "Y (switch weapon)", \
	"Black (grenade type)", "White (flashlight)", "Left trigger", "Right trigger", "Left stick (crouch)", \
	"Right stick (zoom)", "Back (scoreboard)"

/* (two letters each, for the panel's zone diagram) */
#define VITA_XBOX_SHORT_NAMES "", "A", "B", "X", "Y", "Bl", "Wh", "LT", "RT", "LS", "RS", "Bk"

/* the Xbox buttons by what they do in Halo's default controller layout, as
the panel names them with the Button icons PlayStation (below), and in two
letters */
#define VITA_XBOX_ACTION_NAMES "Off", "Jump", "Melee", "Action", "Switch weapon", "Switch grenades", "Flashlight", \
	"Throw grenade", "Fire", "Crouch", "Zoom", "Scoreboard"
#define VITA_XBOX_ACTION_SHORT_NAMES "", "Jp", "Me", "Ac", "Sw", "Sg", "Fl", "Gr", "Fi", "Cr", "Zm", "Sc"

/* the Xbox button a settings value names; VITA_XBOX_OFF if none */
int vita_xbox_named(const char *value);

/* the Vita buttons an Xbox button can be put on (in play), as settings.txt
values and as the panel shows them; "none" leaves it on no button */
#define VITA_BUTTON_CHOICES 12
#define VITA_BUTTON_VALUES "cross", "circle", "square", "triangle", "l", "r", "up", "down", "left", "right", \
	"select", "none"
#define VITA_BUTTON_NAMES "Cross", "Circle", "Square", "Triangle", "L", "R", "D-pad up", "D-pad down", \
	"D-pad left", "D-pad right", "Select", "None"

/* the Vita button (a VITA_BUTTON_* bit, 0 for none) a settings value names,
or `fallback` if it names none */
unsigned long vita_button_named(const char *value, unsigned long fallback);
/* the name (a VITA_BUTTON_NAMES entry, a touch zone's row, or "None") of what
holds Xbox button `xbox` in the settings now: an English key for T() */
const char *vita_xbox_button_name(int xbox_button);

/* the settings variable of each zone's Xbox button, and of each Xbox
button's Vita button (NULL for Off) */
extern const char *const vita_touch_variables[VITA_ZONE_COUNT];
extern const char *const vita_xbox_variables[VITA_XBOX_COUNT];
/* each Xbox button's Vita button as shipped (the README's layout) */
extern const unsigned long vita_xbox_defaults[VITA_XBOX_COUNT];

/* ---------- each game's buttons

Halo keeps the table above (vita_xbox_defaults; each button moved by its
setting, as Halo CE Vita's Button layout page moved it). Halo 2 and Halo 3
have their own, by ACTION: the rows above are then what the button does in
Halo's default layout (A is jump, X is action and reload, White is the
flashlight, which is Halo 3's equipment), and the Xbox button pressed is the
one the game's own layout has that action on (Halo 3's action is its right
bumper, the Xbox's Black; its equipment X). So Square reloads in all three,
and a touch zone set to RELOAD reloads in all three.

A game's buttons are a preset's, and any action's own setting over it:
	Vita        Halo CE Vita's places (the table above)
	Rear touch  the same, and the rear pad's left half crouches, its right
	            half zooms (where no zone setting says otherwise)
	Jumper      L jumps, Cross throws the grenade */
enum
{
	VITA_GAME_HALO = 0,
	VITA_GAME_HALO2 = 2,
	VITA_GAME_HALO3 = 3,
};

enum
{
	VITA_PRESET_VITA,
	VITA_PRESET_REAR_TOUCH,
	VITA_PRESET_JUMPER,
	VITA_PRESET_COUNT
};
#define VITA_PRESET_VALUES "vita", "rear_touch", "jumper"

/* a game's preset setting (NULL for Halo, which has none), and the setting
of the button of one of its actions (a VITA_XBOX_*; NULL for Off): a
VITA_BUTTON_VALUES name, or "default" for the preset's (Halo: as shipped) */
const char *vita_preset_variable(int game);
const char *vita_action_variable(int game, int xbox_button);
int vita_preset_named(const char *value);
/* a preset's button for an action, and its zones' actions */
unsigned long vita_preset_button(int preset, int xbox_button);
int vita_preset_zone(int preset, int zone);

/* the game's twelve controls (input_abstraction.c's _game_control_*,
controller_layout.h's CONTROLLER_ACTION_*) and the game's numbering of the
Xbox buttons (CONTROLLER_BUTTON_*: the analog eight, the D-pad's four,
Start, Back, the sticks' clicks), as a layout table has them */
#define VITA_LAYOUT_ACTIONS 12

/* ---------- the mapping */

struct vita_controls_config
{
	/* each zone's Xbox button, and each Xbox button's Vita button */
	int zone_xbox[VITA_ZONE_COUNT];
	unsigned long xbox_button[VITA_XBOX_COUNT];
	/* the settings' Crouch (input.crouch_toggle, HALO_CROUCH_TOGGLE), and the
	Xbox button crouch is on (the left stick's click, unless the game's
	layout has it elsewhere) */
	int crouch_toggle;
	int crouch_xbox;
};

/* Halo's: the zones' Xbox buttons and the Xbox buttons' Vita buttons from
the settings, defaults for what is unset */
void vita_controls_config_load(struct vita_controls_config *config);
/* a game's: its preset and its actions' settings, each on the Xbox button
the game's layout (VITA_LAYOUT_ACTIONS entries; NULL: Halo's default) has
the action on. VITA_GAME_HALO: vita_controls_config_load */
void vita_controls_config_load_game(struct vita_controls_config *config, int game, const unsigned char *layout);

/* what the mapping remembers between frames (the crouch toggle) */
struct vita_controls_state
{
	int crouched;
	int crouch_was_down;
};

/* the Xbox controller's digital buttons (XINPUT_GAMEPAD_*) and its analog
buttons by index (A B X Y BLACK WHITE, left and right triggers) */
#define VITA_PAD_DPAD_UP 0x0001
#define VITA_PAD_DPAD_DOWN 0x0002
#define VITA_PAD_DPAD_LEFT 0x0004
#define VITA_PAD_DPAD_RIGHT 0x0008
#define VITA_PAD_START 0x0010
#define VITA_PAD_BACK 0x0020
#define VITA_PAD_LEFT_THUMB 0x0040
#define VITA_PAD_RIGHT_THUMB 0x0080

struct vita_controls_output
{
	unsigned long digital;
	unsigned char analog[8];
};

/* `menus`: in play, in the game's menus, or in a Halo 2 or Halo 3 game's
own menus, where L and R are the bumpers too (they change tabs there) */
enum
{
	VITA_MAP_PLAY,
	VITA_MAP_MENUS,
	VITA_MAP_TITLE_MENUS,
};

/* the Xbox controller's buttons for the Vita's buttons and the touch zones
held. In the game's menus the layout is fixed (the D-pad is the D-pad,
Cross and Circle A and B) and the touch zones do nothing; in play each Xbox
button is its Vita button's or a zone's (crouch through the crouch toggle) */
void vita_controls_map(const struct vita_controls_config *config, struct vita_controls_state *state,
	unsigned long buttons, unsigned long touch, int menus, struct vita_controls_output *output);

/* a paired controller played as the Xbox's, button for button (the
settings' Paired layout "original", Halo 2 and Halo 3): `buttons` with its
bumpers as VITA_BUTTON_L1 and R1, its triggers as VITA_BUTTON_L and R, its
sticks' clicks as VITA_BUTTON_L3 and R3. Cross Circle Square Triangle are A
B X Y, L1 and R1 White and Black, the D-pad nothing in play; crouch through
the crouch toggle */
void vita_controls_map_pad(const struct vita_controls_config *config, struct vita_controls_state *state,
	unsigned long buttons, int menus, struct vita_controls_output *output);

/* ---------- the sticks' dead zone (their rest: vita_ctrl_ports.h)

The settings' Stick dead zone (input.stick_dead_zone): how far a stick is
pushed before the game moves. "xbox" hands the game the stick as it is (the
game's own dead range, each axis by itself: 27% of the way, Halo 3's left
stick 24%); "5", "10" and "15" take that share off around the rest first
(Halo CE Vita's Stick deadzone: for a stick that drifts); "small" and
"medium" start the game's range at their own, smaller share of each axis, so
that the whole way past it is the game's whole range */
enum
{
	VITA_DEAD_ZONE_SMALL,
	VITA_DEAD_ZONE_MEDIUM,
	VITA_DEAD_ZONE_XBOX,
	VITA_DEAD_ZONE_COUNT
};
/* (per mille of the way from the rest to the end) */
#define VITA_DEAD_ZONE_PER_MILLE 120, 200, 0
/* the setting read: the dead zone, and *extra the percent taken off around the rest (0 to 99) */
int vita_dead_zone_named(const char *value, int *extra);
/* an axis (-32767..32767, the rest at 0) for the game, whose own dead range
is game_range (of 32767): the dead zone's share dead, the game's range
starting where it ends. VITA_DEAD_ZONE_XBOX: the axis as it is */
int vita_dead_zone_axis(int value, int dead_zone, int game_range);

/* ---------- button icons

The panel's Button icons (HALO_BUTTON_ICONS, Controls > Button layout):
Xbox (the default: VITA_BUTTON_ICONS_DEFAULT, below) leaves the game's
button icons as they are; PlayStation shows in their place the Vita button
each Xbox button is on now, the mapping above's (in the menus the fixed
layout, in play the Button layout and the touch zones), drawn by the game's
HUD (source/interface/hud_draw.c) from these in the Halo 3 menus' look
(app0:menus/halo3/glyph_atlas.png) */
enum
{
	/* on no Vita button (Black in the menus, a button set to None and no
	zone): the Xbox's icon stays */
	VITA_GLYPH_NONE,
	VITA_GLYPH_CROSS,
	VITA_GLYPH_CIRCLE,
	VITA_GLYPH_SQUARE,
	VITA_GLYPH_TRIANGLE,
	VITA_GLYPH_L,
	VITA_GLYPH_R,
	VITA_GLYPH_UP,
	VITA_GLYPH_DOWN,
	VITA_GLYPH_LEFT,
	VITA_GLYPH_RIGHT,
	VITA_GLYPH_START,
	VITA_GLYPH_SELECT,
	/* the touch zones, in VITA_ZONE_*'s order */
	VITA_GLYPH_TOUCH_TOP_LEFT,
	VITA_GLYPH_TOUCH_TOP_RIGHT,
	VITA_GLYPH_TOUCH_LEFT_EDGE,
	VITA_GLYPH_TOUCH_RIGHT_EDGE,
	VITA_GLYPH_TOUCH_REAR_LEFT,
	VITA_GLYPH_TOUCH_REAR_RIGHT,
	VITA_GLYPH_COUNT
};

#define VITA_BUTTON_ICONS_VALUES "xbox", "playstation"
#define VITA_BUTTON_ICONS_NAMES "Xbox", "PlayStation"

/* THE default of the Button icons, the one place it is set: 0 Xbox, 1
PlayStation (an index into VITA_BUTTON_ICONS_VALUES). The settings panel's
row starts on it (vita_settings.c), and HALO_BUTTON_ICONS unset or not
known is it (vita_button_icons_playstation; the Linux harness's too) */
#define VITA_BUTTON_ICONS_DEFAULT 0

/* whether HALO_BUTTON_ICONS asks for PlayStation's (the default,
VITA_BUTTON_ICONS_DEFAULT, if unset or not known) */
int vita_button_icons_playstation(void);

/* the glyph of the Vita button an Xbox controller button is on: the
button as the game numbers it (A B X Y Black White, the left and right
triggers, the D-pad's up down left right, Start, Back, the left and right
sticks' clicks: 0 to 15), in the menus or in play. A button on a Vita
button is that button, else the first touch zone set to it, else none (in
play the D-pad is none: the game reads it only in the menus) */
int vita_button_glyph(const struct vita_controls_config *config, int gamepad_button, int menus);

/* the first xbox_name in text that is a word of its own (the score hint's
"BACK") replaced by vita_name, the rest of text moved after it and cut
short to fit capacity characters with its 0; 1 if replaced, 0 if text
has no such word or vita_name does not fit */
int vita_text_name_button(wchar_t *text, int capacity, const wchar_t *xbox_name, const wchar_t *vita_name);

/* ---------- gyro aiming

The Vita's gyroscope (sceMotion, vita_input.c) turns the view as the Vita
turns. Its axes, the Vita held in landscape facing the player: x along the
screen's long edge (to the right), y along the short edge (up), z out of
the screen (towards the player); angular velocity in radians a second,
positive counter-clockwise looking down the axis. So, held upright:
turning the Vita left (yaw) is +y, tilting its top edge towards the player
(the view looking up, as if seen through the Vita) is +x, turning it like a
steering wheel to the left (roll) is +z.

Each sample goes through vita_gyro_filter_sample (the bias learnt while the
Vita lies still, smoothing of small motion, a deadzone) into an angle;
vita_gyro_accumulate turns the angles of a frame into the game's yaw (left
positive) and pitch (up positive), which vita_gyro_take hands to the game's
look code once a frame (port/linux/src/xinput_sdl.c halo_linux_mouse_look:
added to the facing change directly, like mouse aim, so no stick
acceleration, no clipping at full deflection). */

enum
{
	VITA_GYRO_OFF,
	VITA_GYRO_ON,
	/* only while the weapon is zoomed */
	VITA_GYRO_ZOOMED,
	/* only while the gyro button is held */
	VITA_GYRO_HOLD,
	VITA_GYRO_MODES
};

enum
{
	VITA_GYRO_TURN_YAW,
	VITA_GYRO_TURN_ROLL,
};

/* the settings (the panel's Controls tab and Gyro settings page): HALO_GYRO off/on/zoomed/hold,
HALO_GYRO_BUTTON (a VITA_BUTTON_VALUES name; default l), HALO_GYRO_SENS
(percent, 1:1 at 100; default 150), HALO_GYRO_INVERT_Y 0/1, HALO_GYRO_TURN
yaw/roll, HALO_GYRO_ASSIST 0/1 (default 1: the stick's aim assist, its friction
and adhesion, also on the gyro's turns; 0: no aim assist at all while the
gyro is on, in any mode but off (vita_gyro_unassisted): none on the gyro's
turns, none on the stick's, no autoaim bending the player's shots towards a
target: source/game/player_control.c, source/game/aim_assist.c. With the
gyro off the switch is ignored: Halo's own aim assist) */
#define VITA_GYRO_DEFAULT_SENS 150

struct vita_gyro_config
{
	int mode;
	unsigned long button;
	/* view radians per radian the Vita turns */
	float sensitivity;
	int invert_y;
	int turn;
	/* the stick's aim assist on the gyro's turns too (HALO_GYRO_ASSIST);
	off, no aim assist at all while the gyro is on */
	int assist;
};

void vita_gyro_config_load(struct vita_gyro_config *config);

/* whether the player has no aim assist at all: the gyro on (any mode but
off: in the zoomed and hold modes too while not zoomed or held, the
setting's own choice) and its Gyro aim assist off. With the gyro off the
switch is ignored and the stick keeps Halo's aim assist */
int vita_gyro_unassisted(const struct vita_gyro_config *config);

/* rates below this (radians a second, after the bias: 0.75 degrees) are
taken as none, and above it reduced by it */
#define VITA_GYRO_DEADZONE 0.01309f
/* small motion is smoothed (hand tremor): fully below the first rate, not
at all above the second (radians a second: 5 and 15 degrees), with this
time constant (seconds) */
#define VITA_GYRO_SMOOTH_LOW 0.08727f
#define VITA_GYRO_SMOOTH_HIGH 0.26180f
#define VITA_GYRO_SMOOTH_TIME 0.040f
/* still (the bias learnt): a second in which no axis' rate moves more than
2 degrees a second (from lowest to highest), the accelerometer no more than
0.03 g, and the mean rate is under 6 degrees a second */
#define VITA_GYRO_STILL_TIME 1.0f
#define VITA_GYRO_STILL_SPREAD 0.03491f
#define VITA_GYRO_STILL_ACCEL 0.03f
#define VITA_GYRO_STILL_MEAN 0.10472f
/* a gap longer than this (seconds) between two samples integrates nothing */
#define VITA_GYRO_MAXIMUM_GAP 0.05f

struct vita_gyro_filter
{
	/* the bias (radians a second per axis), and how many still seconds
	it was learnt from */
	float bias[3];
	int still_count;
	/* the current still window */
	float window_time;
	float window_sum[3];
	float window_low[3], window_high[3];
	float accel_low[3], accel_high[3];
	/* the smoothed rate (after the bias) and the last rate given out (after
	the deadzone), for the panel's line */
	float smoothed[3];
	float rate[3];
};

/* one sample: rate (radians a second, the Vita's axes), accel (g; NULL for
none), dt (seconds since the previous sample); calibrate 0 for a sample
that is not the sensor's (the pad script's): it never teaches the bias.
Adds the angle turned (radians per axis) to angle[] */
void vita_gyro_filter_sample(struct vita_gyro_filter *filter, const float rate[3], const float accel[3], float dt,
	int calibrate, float angle[3]);

/* whether the gyro aims now, before the zoom (vita_gyro_take): not in the
menus, and in hold mode only while the button is held */
int vita_gyro_active(const struct vita_gyro_config *config, unsigned long buttons, int menus);

/* the yaw and pitch (the game's radians) for the angles the Vita turned */
void vita_gyro_look(const struct vita_gyro_config *config, const float angle[3], float *yaw, float *pitch);

/* what has turned since the game last took it */
struct vita_gyro_state
{
	float yaw, pitch;
	int active;
	/* pad reads since the game last took it: more than a few (a
	cinematic, the game paused) and what turned meanwhile is dropped */
	int unconsumed;
};

#define VITA_GYRO_MAXIMUM_UNCONSUMED 4

/* a pad read's angles; active is vita_gyro_active's answer. Inactive (or
just becoming active) drops what was waiting: the aim starts afresh */
void vita_gyro_accumulate(struct vita_gyro_state *state, const struct vita_gyro_config *config,
	const float angle[3], int active);

/* the yaw and pitch since the last call, zero and 0 if none (and dropped
in zoomed mode while not zoomed) */
int vita_gyro_take(struct vita_gyro_state *state, const struct vita_gyro_config *config, int zoomed, float *yaw,
	float *pitch);

#endif
