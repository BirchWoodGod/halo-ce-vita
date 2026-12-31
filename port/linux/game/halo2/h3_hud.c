/*
H3_HUD.C

Halo 3's HUD drawn on a Halo 3 level (h3_level.c's direct levels), in place of
this engine's unit and weapon HUD: the map's own chud tags, read from the
player's MCC Halo 3 map as the level's HUD is first drawn - nothing of them is
kept in any file.

What is read (MCC's layouts, checked against the retail guardian.map and
010_jungle.map with a local tag dump; the field
names are Assembly's Halo 3 plugins', a reference, where they still hold):
- chud_definition ('chdt'): widgets 0 (0x50 each: name string id, special HUD
  type 4, state data 8, placement data 0x14, animation data 0x20, render data
  0x2C, bitmap widgets 0x38, text widgets 0x44), low clip cutoff 0xC, low ammo
  cutoff 0x10, age cutoff 0x14;
- a bitmap widget (0x54): the same six leading fields, then the widget index
  0x38, flags 0x3C, bitmap 0x40, its sprite sequence 0x50; a text widget
  (0x48): flags 0x3C, font 0x40, string id 0x44;
- state data (0x28, twenty words: a widget is drawn when every word it sets
  shares a bit with the player's state): 0x04 the biped (1 Spartan, 2 Elite),
  0x0A the screen's layout (bit 0 a whole 720-line screen), 0x10 the sensor's
  range (bit 1 25 m), 0x16 the zoom (bit 0 none, 1 and 2 its levels), 0x18 the
  hands (bit 0 none, 1 one weapon, 2 two), 0x1A the unit (bit 0 the sensor, 2..5 the
  grenade chosen, 12..14 overshields, 15 shields), 0x1E the weapon's place
  (bit 0 the right hand, 1 the left, 2 the back), 0x24 the grenade kinds
  carried (bits 8..11), 0x26 the weapon's kind of ammunition;
- placement data (0x1C): anchor 0, origin 4 (-1 its left or top edge at the
  point, 1 its right or bottom, 0 its middle), offset 0xC, scale 0x14; anchor 12
  is the parent widget's point;
- render data (0x40): shader 0, input 4, range input 6, four local colours 8
  (blue, green, red, alpha bytes), four local scalars 0x18, six output
  colours 0x28 (0..3 the locals, 14.. the globals' dynamic colours) and six
  output scalars 0x34 (0 the input, 1 the range input, 2..5 the locals);
- chud_globals ('chgd'): a block of the bipeds' HUDs (the Spartan's first):
  28 dynamic colours from 4, the HUD attributes block 0x74 (0x64 each: the
  warp's angle 4, amount 8 and direction 0xC, the resolution 0x10, the motion
  sensor's offset 0x18 and radius 0x20, the horizontal and vertical scale
  0x28), the grenades' spacing 0x1A8;
- a bitmap ('bitm'): its sprite sequences 0x54 (0x40: sprites 0x34, 0x20
  each - left 8, right 0xC, top 0x10, bottom 0x14 of the image).

How it is drawn: what each of Halo 3's chud shaders does to a sprite's texels
(simple, meter, shield meter, gradient meter, crosshair, text: as
measured on the 360 where it was, the rest INFERRED) is worked out here on the processor into a small texture a
sprite - made again when its meter's value changes - and drawn as this
engine's screen quads. Measured on the 360: it blends the HUD in the target's stored values (32 x c,
linear); this engine draws the HUD on the finished screen, so it is a STAND-IN: each sprite is made premultiplied in
stored space (its colour x its alpha, x 32, then the output ramp) and drawn src x 1 + dst x (1 - alpha). Exact over
black; over a lit scene the screen value under the sprite is used as it is, not taken back to the stored space first
(known gap: a HUD target of its own composited at the end would fix it). ODST keeps the square root and plain
alpha blending (no ODST measurement). The numbers and words are drawn with
Halo 3's fonts where the player's files have the font package (h3_font.c:
the fonts are not in the maps), else with this engine's stroke font
(h2_hud_font.inc).

The helmet's curve is the 360's, as measured (h3_hud_warp).

The widgets' animations - the flashes, the sensor's ping, the dimming, a
weapon's picture coming and going - are the map's own, played by
h3_hud_anims.c (HALO_H3_HUD_ANIMS=0: none, each widget at rest as before).

Not Halo 3's (stated): scopes; the scoreboard, medals, messages, waypoints;
the numbers' font. The motion sensor's blips are drawn by h3_hud_tracker.c,
who shows by Halo 3's own rule (from Aaron Summers' Halo 3 decomp).

HALO_H3_HUD=0: this engine's HUD as before.
*/

#include "cseries.h"
#include "h3_level.h"
#include "h3_cache.h"
#include "h3_spartan.h"
#include "h3_survival.h"
#include "h3_equipment.h"
#include "h3_medals.h"
#include "h3_forge_ui.h"
#include "h3_hud_parts.h"
#include "h3_hud_anims.h"
#include "h3_campaign.h"
#include "h3_vehicles.h"
#include "render_epoch.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "game/player_control.h"
#include "interface/hud_definitions.h"
#include "interface/interface.h"
#include "interface/hud_draw.h"
#include "interface/motion_sensor.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "render/render.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/unit_definitions.h"
#include "units/dual_wield.h"
#include "bitmaps/bitmap_group.h"
#include "memory/data.h"
#include "render/render_cameras_internal.h"
#include "cutscene/cinematics.h"
#include "mcc_grenades.h"
#include "h3_hud_scoreboard.h"
#include "h3_hud_tracker.h"
#include "h3_font.h"
#include "h3_frame.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int h3_hud_draw(short local_player_index, long unit_index);

/* (the scopes, the zoom's view and timing, the
assault rifle's screen; HALO_H3_HUD1=0 leaves all of it as before) */
boolean h3_hud1_enabled(void)
{
	static unsigned long seen = ~0UL;
	static boolean on = TRUE;
	extern volatile unsigned long halo_settings_generation;

	if (seen != halo_settings_generation)
	{
		char const *value = getenv("HALO_H3_HUD1");

		seen = halo_settings_generation;
		on = !(value && *value && atoi(value) == 0);
	}
	return on;
}

/* (the HUD colour stored x 32 and shown through the
game's output ramp, the helmet curve's numbers, the albedo option 9's black point; HALO_H3_PV1=0 leaves all of it as before) */
boolean h3_pv1_enabled(void)
{
	static unsigned long seen = ~0UL;
	static boolean on = TRUE;
	extern volatile unsigned long halo_settings_generation;

	if (seen != halo_settings_generation)
	{
		char const *value = getenv("HALO_H3_PV1");

		seen = halo_settings_generation;
		on = !(value && *value && atoi(value) == 0);
	}
	return on;
}

#if defined(HALO_GXM_NULL) || (defined(HALO_VITA) && defined(HALO_VITA_NO_H3_HUD))

/* (the null build, and a Vita build made without Halo 3's HUD) */
int h3_hud_sandbox_draw(short local_player_index, unsigned short sandbox_state, float spent, float budget) { (void)local_player_index; (void)sandbox_state; (void)spent; (void)budget; return FALSE; }
boolean h3_hud_saved_film_draw(short local_player_index, float duration, float position, float progress, float buffered, float rate) { (void)local_player_index; (void)duration; (void)position; (void)progress; (void)buffered; (void)rate; return FALSE; }
int h3_hud_draw(short local_player_index, long unit_index)
{
	(void)local_player_index;
	(void)unit_index;
	return FALSE;
}

/* (and its parts, h3_hud_parts.h: never ready, nothing drawn) */
boolean h3_hud_parts_ready(void) { return FALSE; }
unsigned long h3_hud_parts_serial(void) { return 0; }
struct h3_cache *h3_hud_parts_cache(void) { return NULL; }
float h3_hud_parts_width(void) { return 640.0f; }
float h3_hud_parts_height(void) { return 480.0f; }
float h3_hud_parts_scale(void) { return 1.0f; }
void h3_hud_parts_point(float x, float y, boolean curved, float *screen_x, float *screen_y) { (void)curved; *screen_x = x; *screen_y = y; }
float const *h3_hud_parts_global_color(short index) { static float const white[4] = { 1.0f, 1.0f, 1.0f, 1.0f }; (void)index; return white; }
float h3_hud_parts_encode(float c) { return c; }
void h3_hud_parts_sensor(float *center, float *radius) { center[0] = center[1] = 0.0f; *radius = 0.0f; }
struct bitmap_data *h3_hud_parts_texture_new(long width, long height, unsigned char const *bgra) { (void)width; (void)height; (void)bgra; return NULL; }
void h3_hud_parts_texture_update(struct bitmap_data *bitmap, unsigned char const *bgra) { (void)bitmap; (void)bgra; }
void h3_hud_parts_texture_free(struct bitmap_data *bitmap) { (void)bitmap; }
void h3_hud_parts_quad(struct bitmap_data *bitmap, float const (*corners)[2], float u0, float v0, float u1, float v1, pixel32 color,
	boolean premultiplied) { }
void h3_hud_parts_rectangle(struct bitmap_data *bitmap, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1,
	pixel32 color, boolean curved) { }
float h3_hud_parts_text_width(char const *text, float height) { return 0.0f; }
void h3_hud_parts_text(char const *text, float x, float y, float height, float const *rgb, float alpha) { }
boolean h3_hud_parts_premultiplied(void) { return FALSE; }
pixel32 h3_hud_parts_color(float const *rgb, float alpha, boolean premultiplied) { return 0; }

#else

#undef malloc
#undef free
#undef calloc
#undef realloc
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */

void platform_log(char const *format, ...);
void platform_contiguous_side_begin(void);
void platform_contiguous_side_end(void);
extern unsigned long halo_map_generation;

#include "h2_hud_font.inc"

/* (ODST's compass strip, ui\\chud\\bitmaps\\rulers_h: where its "N" lies
across it, a share of its width - found on the strip itself) */
#define ODST_COMPASS_PHASE (h3_hud_setting("HALO_ODST_COMPASS_PHASE") ? (float)atof(h3_hud_setting("HALO_ODST_COMPASS_PHASE")) : 0.0f)

/* ---------- constants */

enum
{
	CHUD_WIDGET_SIZE = 0x50,
	CHUD_BITMAP_WIDGET_SIZE = 0x54,
	CHUD_TEXT_WIDGET_SIZE = 0x48,
	CHUD_STATE_SIZE = 0x28,
	CHUD_STATE_WORDS_READ = 20,
	/* (ODST's state data is 0x38 bytes, 28 words: eight new ones after the
	tenth - h3_hud.odst below. They are kept after Halo 3's twenty, which
	stay where Halo 3's are) */
	CHUD_ODST_STATE_SIZE = 0x38,
	CHUD_ODST_RENDER_SIZE = 0x48,
	CHUD_ODST_ATTRIBUTES_SIZE = 0x110,
	CHUD_ODST_SKIN_SIZE = 0x20C,
	CHUD_STATE_WORDS = 28,
	CHUD_PLACEMENT_SIZE = 0x1C,
	CHUD_ANIMATION_SIZE = 0x78,
	CHUD_RENDER_SIZE = 0x40,
	CHUD_ATTRIBUTES_SIZE = 0x64,

	/* (room for a large Workshop map's: Hugetowers has 105 chud definitions
	and 158 weapons and equipment. At 64, 47 of the weapons and equipment
	read last had no HUD of their own) */
#if defined(HALO_VITA)
	/* (the Vita plays no Workshop maps: the stock levels' room, 1.6 MB less of its static memory) */
	CHUD_MAXIMUM_DEFINITIONS = 64,
	CHUD_MAXIMUM_WIDGETS = 640,
	CHUD_MAXIMUM_ITEMS = 2400,
	CHUD_MAXIMUM_SOURCES = 96,
#else
	CHUD_MAXIMUM_DEFINITIONS = 192,
	CHUD_MAXIMUM_WIDGETS = 1280,
	CHUD_MAXIMUM_ITEMS = 4800,
	CHUD_MAXIMUM_SOURCES = 192,
#endif
	CHUD_MAXIMUM_VEHICLES = 48,
	CHUD_MAXIMUM_SEATS = 160,

	/* a Halo 3 vehicle's tags (MCC's layout; the 360's given in it): the object's model 0x34; the unit's
	seats 0x258 (0xD4 each: flags 0, label 4, HUD interfaces 0xA4 - 16 each: a chdt reference); the model's
	variants 0x64 (0x30 each: objects 0x20, 0x1C each: the object 0xC).
	A seat's flag 5: its rider keeps his weapons */
	CHUD_OBJE_MODEL = 0x34,
	CHUD_UNIT_SEATS = 0x258,
	CHUD_SEAT_SIZE = 0xD4,
	CHUD_SEAT_HUD = 0xA4,
	CHUD_HLMT_VARIANTS = 0x64,
	CHUD_SEAT_FLAG_WEAPONS = 5,

	/* the anchors */
	CHUD_ANCHOR_TOP_LEFT = 0,
	CHUD_ANCHOR_TOP_RIGHT,
	CHUD_ANCHOR_BOTTOM_RIGHT,
	CHUD_ANCHOR_BOTTOM_LEFT,
	CHUD_ANCHOR_CENTER,
	CHUD_ANCHOR_TOP_EDGE,
	CHUD_ANCHOR_GRENADE_A,
	CHUD_ANCHOR_GRENADE_D = 9,
	CHUD_ANCHOR_PARENT = 12,
	/* (the canvas's middle: the helmet's edges hang from it. Anchor 4 is the
	crosshair's point, which Halo 3 keeps under the middle - its lowered
	reticle; here the middle too, where this engine aims) */
	CHUD_ANCHOR_MIDDLE = 13,
	/* (the carried equipment's icon: h3_equipment.c) */
	CHUD_ANCHOR_EQUIPMENT = 15,
	/* (the middle of the canvas's bottom edge: the mission's objective line hangs from it) */
	CHUD_ANCHOR_BOTTOM_EDGE = 23,
	/* (the curved canvas's top middle as the flat pass has it: the film bar hangs from it - anchor_point) */
	CHUD_ANCHOR_CURVATURE = 36,
	/* (a widget's layer byte: 6 its collection's; 7 the flat pass - drawn after the rest without the helmet's curve) */
	CHUD_LAYER_PARENT = 6,
	CHUD_LAYER_FLAT = 7,

	/* the shaders (the globals' HUD shaders' order) */
	CHUD_SHADER_SIMPLE = 0,
	CHUD_SHADER_METER,
	CHUD_SHADER_TEXT,
	CHUD_SHADER_METER_SHIELD,
	CHUD_SHADER_METER_GRADIENT,
	CHUD_SHADER_CROSSHAIR,
	/* (Forge's budget meter, ui\chud\sandbox's scoreboard_meter: a meter of one colour) */
	CHUD_SHADER_METER_SINGLE = 9,
	/* (the film bar's meter in the Xbox 360's files, ui\chud\saved_film; MCC's is the gradient meter) */
	CHUD_SHADER_METER_DOUBLE_GRADIENT = 18,

	/* the inputs (MCC's order: Assembly's Halo 3 names two later from 4 on) */
	CHUD_INPUT_ZERO = 0,
	CHUD_INPUT_ONE,
	CHUD_INPUT_BODY = 4,            /* (body vitality: ODST's health bar) */
	CHUD_INPUT_SHIELD = 6,
	CHUD_INPUT_SHIELD_PREVIOUS,
	CHUD_INPUT_CLIP,
	CHUD_INPUT_TOTAL,
	CHUD_INPUT_HEAT,
	CHUD_INPUT_BATTERY,
	CHUD_INPUT_PICKUP,
	CHUD_INPUT_AUTOAIM,
	CHUD_INPUT_GRENADE,
	CHUD_INPUT_GRENADE_COUNT,
	/* (the score display's, ui\chud\scoreboard: the friendly and the enemy score, the score to win) */
	CHUD_INPUT_SCORE_FRIENDLY = 17,
	CHUD_INPUT_SCORE_ENEMY,
	CHUD_INPUT_SCORE_MAXIMUM,
	CHUD_INPUT_CAMERA_YAW = 28,     /* (ODST's compass) */
	/* (Forge's: the budget's fraction spent and the money left - Assembly's Halo 3 0x1E, 0x1F, two
	later here as the others from 4 on) */
	CHUD_INPUT_BUDGET_FRACTION = 32,
	CHUD_INPUT_BUDGET_LEFT = 33,
	/* (a film's, ui\chud\saved_film: its length and the time played, seconds; its progress and how far it has played,
	shares of its length (0..1, not by the 255th: MCC's meter counts to 1); a clip's start while one is recorded - two
	later here, as the others from 4 on) */
	CHUD_INPUT_FILM_DURATION = 34,
	CHUD_INPUT_FILM_POSITION = 35,
	CHUD_INPUT_FILM_PROGRESS = 37,
	CHUD_INPUT_FILM_BUFFERED = 38,
	CHUD_INPUT_FILM_RATE = 39,

	/* the state words */
	CHUD_STATE_BIPED = 0x04 / 2,
	CHUD_STATE_SCREEN = 0x0A / 2,
	CHUD_STATE_SENSOR_RANGE = 0x10 / 2,
	CHUD_STATE_ZOOM = 0x16 / 2,
	CHUD_STATE_HANDS = 0x18 / 2,
	/* (the hands word's bits) */
	CHUD_HANDS_NONE = 0x0001,
	CHUD_HANDS_ONE = 0x0002,
	CHUD_HANDS_TWO = 0x0004,
	CHUD_STATE_UNIT = 0x1A / 2,
	CHUD_STATE_AUTOAIM = 0x1C / 2,
	CHUD_STATE_WEAPON_PLACE = 0x1E / 2,
	CHUD_STATE_LOCK = 0x20 / 2,
	CHUD_STATE_GRENADES = 0x24 / 2,
	/* (the score display's: bit 0 the friendly score shown, 1 the enemy's, 2 the game type's name, 3 a player
	talking, 4 an arming meter, 5 the time left, 6 and 7 the friendly side or the enemy holds the game's object,
	8 and 9 the friendly side or the enemy has a flag, 10 a flag dropped) */
	CHUD_STATE_SCOREBOARD = 0x0C / 2,
	CHUD_STATE_AMMUNITION = 0x26 / 2,
	/* (Forge's: the sandbox state - bit 0 the default reticle, 1 on an object, 2 holding one, 3 not
	allowed, 4 a budget -, the word ui\chud\sandbox's widgets read at 0x06 as h3_cache.c gives them) */
	CHUD_STATE_SANDBOX = 0x06 / 2,
	/* (ODST's own words, kept after Halo 3's twenty: the map's 0x16..0x24) */
	CHUD_STATE_ODST_PDA = 20 + (0x20 - 0x16) / 2,
	/* (Firefight's ticker, ui\chud\survival_scoreboard: the map's 0x1C - bits 0..3 the round's backing, 9..13 the waves
	reached: wave_1 0x3E00 .. wave_5 0x2000 -) */
	CHUD_STATE_ODST_SURVIVAL_WAVE = 20 + (0x1C - 0x16) / 2,
	/* (ODST Firefight's skull icons: the map's word 0x14 - Halo 3's grenade pickup word -, the nine primary skulls' bits) */
	CHUD_STATE_ODST_SKULLS = 0x14 / 2,

	/* (ODST Firefight's numbers, survival_scoreboard's texts: the timer 41, the score's change 42, the players' scores
	43..46, the skulls' multiplier 48, the score lost 54, the set 61, the lives 64, the lives given 12 - read from the
	MCC map's texts and their names) */
	CHUD_INPUT_ODST_SURVIVAL_LIVES_GIVEN = 12,
	CHUD_INPUT_ODST_SURVIVAL_TIMER = 41,
	CHUD_INPUT_ODST_SURVIVAL_SCORE_CHANGE = 42,
	CHUD_INPUT_ODST_SURVIVAL_SCORE_1 = 43,
	CHUD_INPUT_ODST_SURVIVAL_SCORE_4 = 46,
	CHUD_INPUT_ODST_SURVIVAL_SKULLS = 48,
	CHUD_INPUT_ODST_SURVIVAL_SCORE_LOST = 54,
	CHUD_INPUT_ODST_SURVIVAL_SET = 61,
	/* (the round and the wave: how far through the set and the round, 0..1 - the ODST decomp's chud.cpp,
	evaluate_external_input -; the score's multiplier 67) */
	CHUD_INPUT_ODST_SURVIVAL_ROUND = 62,
	CHUD_INPUT_ODST_SURVIVAL_WAVE = 63,
	CHUD_INPUT_ODST_SURVIVAL_LIVES = 64,
	/* (the bonus round's: its time left, its points so far) */
	CHUD_INPUT_ODST_SURVIVAL_BONUS_TIME = 65,
	CHUD_INPUT_ODST_SURVIVAL_BONUS_SCORE = 66,
	CHUD_INPUT_ODST_SURVIVAL_MULTIPLIER = 67,

	CHUD_ITEM_BITMAP = 0,
	CHUD_ITEM_TEXT,
};

/* ---------- structures */

struct chud_placement
{
	boolean present;
	short anchor;
	float origin[2], offset[2], scale[2];
};

struct chud_render
{
	boolean present;
	short shader, input, range_input;
	float local_color[4][3];
	float local_scalar[4];
	short output_color[6], output_scalar[6];
};

enum { CHUD_MADE_BEFORE = 6 };

struct chud_item
{
	char name[32];
	unsigned char kind;
	unsigned char layer;        /* (CHUD_LAYER_PARENT: its widget's) */
	boolean hidden;             /* (its resting animation is "invisible", or the sensor's ping: not drawn) */
	/* (ODST) its resting animation's alpha, and a texture window that slides
	with its input (the compass: the window's share of the sprite across and down) */
	float rest_alpha;
	boolean slides;
	float window[2];
	unsigned short state[CHUD_STATE_WORDS];
	struct chud_placement placement;
	struct chud_render render;
	unsigned long flags;
	short font;
	/* (a text's) its string id (0x44) - a label's words: Forge's "BUDGET" - */
	unsigned long string_id;
	/* (a text's) its string is the mission's objective line (h3_campaign_text.c): "chud_campaign_objective_text" */
	boolean objective_text;
	/* (a bitmap's) its sprite's texels, RGBA, crop_width by crop_height (NULL: none) */
	long bitmap_tag;
	short sprite;
	unsigned char *crop;
	long crop_width, crop_height;
	/* its texture as last made: for these values, at this size */
	struct bitmap_data *texture;
	unsigned char *texels;
	/* (premultiplied: what of the scene shows through it, per channel - see hud_through) */
	struct bitmap_data *through;
	unsigned char *through_texels;
	long made_width, made_height, texture_width, texture_height;
	float made_key[4];
	float made_ramp;            /* (the display ramp its colours were encoded by: hud_ramp_key) */
	boolean made;
	boolean premultiplied;      /* (PV-1 stand-in) its texels made premultiplied in stored space: drawn src x 1 */
	unsigned long asked;        /* (item_bake's count when it was last asked for: which items are not on screen now) */
	/* its animations (h3_hud_anims.c; NONE: not played), and its base flags (bit 3: its appearing is played again
	when the weapon in hand changes) */
	long anim;
	unsigned char base_flags;
	/* (an item an animation's flash shades: its textures made before, for other flash steps, kept to be drawn again -
	a flash goes back and forth over the same few steps) */
	struct
	{
		struct bitmap_data *texture, *through;
		long width, height, texture_width, texture_height;
		float key[4];
		boolean premultiplied;
		unsigned long used;
	} made_before[CHUD_MADE_BEFORE];
};

struct chud_widget
{
	char name[32];
	short special;
	unsigned char base_flags;   /* (ODST: bit 0 "die on active" - the start-up lines) */
	unsigned char layer;
	unsigned short state[CHUD_STATE_WORDS];
	struct chud_placement placement;
	long first_item, item_count;
};

struct chud_definition
{
	long tag;
	char name[64];
	long first_widget, widget_count;
	long low_clip, low_ammo;
	long low_battery;           /* (the age cutoff: the battery's percent it is low from) */
};

struct chud_values
{
	unsigned short state[CHUD_STATE_WORDS];
	float shield, shield_previous;
	float body, camera_yaw;     /* (ODST: body vitality 0..1; the view's heading as a share of a turn) */
	float clip, total, heat, battery;
	float autoaim;
	short grenade_counts[4];
	short grenade;              /* (the widget's own: 0..3, NONE not a grenade's) */
	float budget_fraction, budget_left;   /* (Forge's) */
	float film_duration, film_position, film_progress, film_buffered, film_rate;   /* (a film's) */
	/* (the animations', h3_hud_anims.c) the flash scalar of the widget being drawn, and the warnings that are on: the
	bits of the state's words 0x24 (bit 1 the shields out, then a grenade kind with none left) and 0x26 (the weapon's:
	bit 0 few rounds loaded, 1 none, 2 few spare, 3 none, 4 the battery low, 5 empty, 6 too hot) a widget flashes by */
	float flash;
	unsigned short warnings[2];
};

static struct
{
	long scenario_index;
	unsigned long generation;
	boolean tried, loaded;
	long definition_count, widget_count, item_count;
	struct chud_definition definitions[CHUD_MAXIMUM_DEFINITIONS];
	struct chud_widget widgets[CHUD_MAXIMUM_WIDGETS];
	struct chud_item items[CHUD_MAXIMUM_ITEMS];
	long unit_definition;
	/* Halo 3 Forge's monitor HUD, ui\chud\sandbox (NONE: none) */
	long sandbox_definition;
	/* the Theater's film bar, ui\chud\saved_film (NONE: none) */
	long saved_film_definition;
	/* Halo 3's score display, ui\chud\scoreboard (NONE: none - the plain bars), and its two lines' string ids */
	long scoreboard_definition;
	/* (ODST Firefight, h3_survival.c) its score, set, waves and lives: ui\chud\survival_scoreboard (NONE: not a game of it) */
	long survival_definition;
	/* (and its line's words: h3_survival.c's events', in its order - the map's English for the event's string id, of the string
	list multiplayer\in_game_survival_messages; "" none) */
	char survival_event_words[32][64];
	/* the game-start cards, multiplayer_globals' "<game type> Intro UI" chud definitions (NONE: none): by
	H3_HUD_INTRO_* */
	long intro_definitions[6];
	unsigned long scoreboard_variant_string, scoreboard_time_string;
	/* the weapons' definitions: a Halo 3 weapon's name (its tag's last part), its HUD, and its weap tag (the map's) */
	long weapon_count;
	struct { char name[48]; long definition, tag; } weapons[CHUD_MAXIMUM_DEFINITIONS];
	/* the vehicles' seats (vehicle_seats_read): a vehicle by its tag's last part, the vehicles its model's
	variants attach (a Warthog's turret) and its seats - each one's label, flags and own HUD (NONE none) */
	long vehicle_count, seat_count;
	struct
	{
		char name[48];
		char children[4][48];
		long child_count;
		long first_seat, seat_count;
	} vehicles[CHUD_MAXIMUM_VEHICLES];
	struct { char label[32]; unsigned long flags; long definition; } seats[CHUD_MAXIMUM_SEATS];
	/* the globals' */
	float colors[32][3];
	float warp_angle, warp_amount, warp_direction;
	float resolution[2];
	float sensor_offset[2], sensor_radius;
	float scale[2];
	float grenade_spacing;
	/* Halo 3: ODST's (h3_level_direct_odst(); HALO_ODST_HUD=0: its HUD read
	as Halo 3's, as before - no HUD of its own is found and this engine's is
	drawn). Its chud tags' layouts, from the ODST kit's own tags (the layout
	a kit tag file carries) and checked in the MCC maps (sc100, h100): state
	data 0x38 (Halo 3's first eleven words, then skull, survival round, wave
	and lives, difficulty, the PDA's - 0x20: bit 0 PDA open, 1 closed, 2 first
	person - and two more, then Halo 3's from the zoom on, 0x10 later), render
	data 0x48 (a scissor rectangle added), the globals' skin 0x20C (grenade
	anchor position 0x1E4, spacing 0x1EC), its curvature block 0x110: nine
	curvature points, the screen transform basis 0x4C (nine pairs: the
	coefficients of a biquadratic of the canvas point, INFERRED), the virtual size 0x94, the sensor 0x9C, the safe
	frame 0xAC */
	boolean odst;
	/* (an Xbox 360 map's chud tags: h3_cache.c gives them in MCC's layout,
	but three things differ in their values - the inputs from 4 on are two
	lower (shield 4, clip 6, autoaim 11), the sensor range's word is not
	carried over (a 16-bit field on the 360, 32-bit on MCC), and the grenade
	kinds are bits 2..5 of their word, not 8..11 - read from the retail
	construct.map and guardian.map) */
	boolean x360;
	float basis[9][2];
	float grenade_origin[2];
	float north;                /* (the scenario's local north, radians) */
	struct bitmap_data *white;
	/* the view it is drawn for */
	float view_scale, view_width, view_height;
	float reticle_drop;         /* (the crosshair's drop under the middle, canvas units; 0 none) */
} h3_hud;

/* ---------- private code: bytes */

static unsigned long get32(unsigned char const *p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static short get16(unsigned char const *p)
{
	return (short)((unsigned short)p[0] | ((unsigned short)p[1] << 8));
}

static float getf(unsigned char const *p)
{
	float f;

	memcpy(&f, p, 4);
	return f == f && fabsf(f) < 1.0e6f ? f : 0.0f;
}

/* (a setting's text is read from the environment once, and again when the
settings change, by the line that asks: HALO_ENV_TICK. The name is a string
literal) */
#define h3_hud_setting(name) HALO_ENV_TICK("" name)

/* ---------- private code: textures */

static struct bitmap_data *texture_new(long width, long height, unsigned char const *bgra)
{
	struct bitmap_data *bitmap = malloc(sizeof(*bitmap));
	boolean made;
	void *staged = NULL;

	if (!bitmap)
		return NULL;
	memset(bitmap, 0, sizeof(*bitmap));
	bitmap->signature = BITMAP_GROUP_TAG;
	bitmap->width = (short)width;
	bitmap->height = (short)height;
	bitmap->depth = 1;
	bitmap->type = 0;
	bitmap->format = 11;   /* (A8R8G8B8) */
	bitmap->flags = FLAG(0);   /* (power of two) */
	bitmap->tag_index = NONE;
	bitmap->cache_block_index = NONE;
	/* (the pixels by an address a 32-bit field holds while they upload: a
	copy in the mode's heap where they lie outside it, h2_heap.h) */
	bitmap->base_address = (unsigned long)(__UINTPTR_TYPE__)h2_heap_address_for(bgra, (size_t)width * height * 4, &staged);
	platform_contiguous_side_begin();
	made = rasterizer_bitmap_new(bitmap) && bitmap->hardware_format;
	if (made)
		rasterizer_bitmap_changed(bitmap);
	platform_contiguous_side_end();
	bitmap->base_address = XBOX_NULL;
	if (staged)
		h2_heap_free(staged);
	if (!made)
	{
		static int told;

		if (told++ < 4)
			platform_log("h3 hud: no texture of %ld x %ld could be made", width, height);
		free(bitmap);
		return NULL;
	}
	return bitmap;
}

static void texture_update(struct bitmap_data *bitmap, unsigned char const *bgra)
{
	void *staged = NULL;

	/* (as texture_new: a heap copy where the pixels lie outside the Xbox address space) */
	bitmap->base_address = (unsigned long)(__UINTPTR_TYPE__)h2_heap_address_for(bgra, (size_t)bitmap->width * bitmap->height * 4, &staged);
	rasterizer_bitmap_changed(bitmap);
	bitmap->base_address = XBOX_NULL;
	if (staged)
		h2_heap_free(staged);
}

static void texture_free(struct bitmap_data *bitmap)
{
	if (!bitmap)
		return;
	if (bitmap->hardware_format)
		rasterizer_bitmap_delete(bitmap);
	free(bitmap);
}

static void h3_hud_discard(void)
{
	long i;

	for (i = 0; i < h3_hud.item_count; i++)
	{
		int k;

		texture_free(h3_hud.items[i].texture);
		texture_free(h3_hud.items[i].through);
		for (k = 0; k < CHUD_MADE_BEFORE; k++)
		{
			texture_free(h3_hud.items[i].made_before[k].texture);
			texture_free(h3_hud.items[i].made_before[k].through);
		}
		free(h3_hud.items[i].texels);
		free(h3_hud.items[i].through_texels);
		free(h3_hud.items[i].crop);
	}
	texture_free(h3_hud.white);
	h3_hud_anims_discard();
	memset(&h3_hud, 0, sizeof(h3_hud));
	h3_hud.scenario_index = NONE;
}

/* ---------- private code: the tags read */

static void state_read(struct h3_cache *cache, unsigned long field, unsigned short *state)
{
	long count;
	unsigned long elements;
	unsigned char const *p;
	int k;

	memset(state, 0, CHUD_STATE_WORDS * sizeof(*state));
	if (h3_hud.odst)
	{
		if (!h3_cache_block(cache, field, CHUD_ODST_STATE_SIZE, &count, &elements) || count < 1 ||
			!(p = h3_cache_at(cache, elements, CHUD_ODST_STATE_SIZE)))
		{
			return;
		}
		/* (ODST's words: Halo 3's first eleven where they are, its own eight
		after Halo 3's twenty, the rest 0x10 earlier) */
		for (k = 0; k < CHUD_ODST_STATE_SIZE / 2; k++)
			state[k < 0x16 / 2 ? k : k < 0x26 / 2 ? 20 + k - 0x16 / 2 : k - 8] = (unsigned short)get16(p + 2 * k);
		return;
	}
	if (!h3_cache_block(cache, field, CHUD_STATE_SIZE, &count, &elements) || count < 1 ||
		!(p = h3_cache_at(cache, elements, CHUD_STATE_SIZE)))
	{
		return;
	}
	for (k = 0; k < CHUD_STATE_WORDS_READ; k++)
		state[k] = (unsigned short)get16(p + 2 * k);
	if (h3_hud_setting("HALO_H3_HUD_STATE_LOG"))
	{
		char words[160];
		int at = 0;

		for (k = 0; k < 0x2C / 2 && at < 150; k++)
			at += snprintf(words + at, sizeof(words) - (size_t)at, " %04x", (unsigned)(unsigned short)get16(p + 2 * k));
		platform_log("h3 hud: state%s", words);
	}
}

static void placement_read(struct h3_cache *cache, unsigned long field, struct chud_placement *placement)
{
	long count;
	unsigned long elements;
	unsigned char const *p;

	memset(placement, 0, sizeof(*placement));
	placement->scale[0] = placement->scale[1] = 1.0f;
	if (!h3_cache_block(cache, field, CHUD_PLACEMENT_SIZE, &count, &elements) || count < 1 ||
		!(p = h3_cache_at(cache, elements, CHUD_PLACEMENT_SIZE)))
	{
		return;
	}
	placement->present = TRUE;
	placement->anchor = get16(p);
	placement->origin[0] = getf(p + 4);
	placement->origin[1] = getf(p + 8);
	placement->offset[0] = getf(p + 0xC);
	placement->offset[1] = getf(p + 0x10);
	placement->scale[0] = getf(p + 0x14);
	placement->scale[1] = getf(p + 0x18);
}

static void render_read(struct h3_cache *cache, unsigned long field, struct chud_render *render)
{
	long count;
	unsigned long elements;
	unsigned char const *p;
	int k;

	memset(render, 0, sizeof(*render));
	if (!h3_cache_block(cache, field, h3_hud.odst ? CHUD_ODST_RENDER_SIZE : CHUD_RENDER_SIZE, &count, &elements) || count < 1 ||
		!(p = h3_cache_at(cache, elements, CHUD_RENDER_SIZE)))
	{
		return;
	}
	render->present = TRUE;
	render->shader = get16(p);
	render->input = get16(p + 4);
	render->range_input = get16(p + 6);
	if (h3_hud.x360)
	{
		render->input += render->input >= 4 ? 2 : 0;
		render->range_input += render->range_input >= 4 ? 2 : 0;
	}
	for (k = 0; k < 4; k++)
	{
		render->local_color[k][0] = (float)p[8 + 4 * k + 2] / 255.0f;
		render->local_color[k][1] = (float)p[8 + 4 * k + 1] / 255.0f;
		render->local_color[k][2] = (float)p[8 + 4 * k] / 255.0f;
		render->local_scalar[k] = getf(p + 0x18 + 4 * k);
	}
	for (k = 0; k < 6; k++)
	{
		render->output_color[k] = get16(p + 0x28 + 2 * k);
		render->output_scalar[k] = get16(p + 0x34 + 2 * k);
	}
}

/* whether a widget rests unseen: its second animation (the one it plays at
rest; the others are its states' - a warning, the shields out) is the tag
"invisible", or it is the sensor's ping or a voice's ring, which only an
animation shows right */
static boolean animation_hides(struct h3_cache *cache, unsigned long field)
{
	long count, tag;
	unsigned long elements;
	char const *name;

	if (!h3_cache_block(cache, field, CHUD_ANIMATION_SIZE, &count, &elements) || count < 1)
		return FALSE;
	tag = h3_cache_reference(cache, elements + 0x14 + 4);
	name = tag != NONE ? h3_cache_tag_name(cache, tag) : NULL;
	return name && (strstr(name, "invisible") || strstr(name, "motion_tracker_ping") || strstr(name, "\\vox"));
}

/* (ODST) an item's resting look from its second animation (chud animation,
'chad': alpha 0x34 and texture 0x4C blocks, 0x20 each, keyframes first - an
alpha keyframe 8 bytes, time and value; a texture keyframe 0x14, time,
scale, offset): the alpha it ends on (the visor's lines rest at a quarter,
"dim_lines"), and a texture window that slides with the input ("yaw_slide",
the compass: 0.39 of the strip across, its offset from 0 to 1) */
static void animation_rest_read(struct h3_cache *cache, unsigned long field, struct chud_item *item)
{
	long count, tag, block_count, key_count;
	unsigned long elements, blocks, keys;
	struct h3_cache_tag t;

	item->rest_alpha = 1.0f;
	item->slides = FALSE;
	if (!h3_cache_block(cache, field, CHUD_ANIMATION_SIZE, &count, &elements) || count < 1)
		return;
	tag = h3_cache_reference(cache, elements + 0x14 + 4);
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'chad' || !t.address)
		return;
	if (h3_cache_block(cache, t.address + 0x34, 0x20, &block_count, &blocks) && block_count > 0 &&
		h3_cache_block(cache, blocks, 8, &key_count, &keys) && key_count > 0 && key_count < 64)
	{
		float alpha = h3_cache_readf(cache, keys + 8 * (unsigned long)(key_count - 1) + 4);

		if (alpha >= 0.0f && alpha <= 1.0f)
			item->rest_alpha = alpha;
	}
	if (h3_cache_block(cache, t.address + 0x4C, 0x20, &block_count, &blocks) && block_count > 0 &&
		h3_cache_block(cache, blocks, 0x14, &key_count, &keys) && key_count >= 2 && key_count < 64)
	{
		float sx = h3_cache_readf(cache, keys + 4), sy = h3_cache_readf(cache, keys + 8);
		float o0 = h3_cache_readf(cache, keys + 0xC), o1 = h3_cache_readf(cache, keys + 0x14 * (unsigned long)(key_count - 1) + 0xC);

		if (sx > 0.01f && sx <= 1.0f && sy > 0.01f && sy <= 1.0f && fabsf(o1 - o0) > 0.5f)
		{
			item->slides = TRUE;
			item->window[0] = sx;
			item->window[1] = sy;
		}
	}
}

static void name_read(struct h3_cache *cache, unsigned long string_id, char *out, unsigned long size)
{
	char const *text = h3_cache_string(cache, string_id);

	snprintf(out, size, "%s", text ? text : "");
}

/* the game-start cards' game types */
enum
{
	H3_HUD_INTRO_CTF,
	H3_HUD_INTRO_SLAYER,
	H3_HUD_INTRO_ODDBALL,
	H3_HUD_INTRO_KING,
	H3_HUD_INTRO_ASSAULT,
	H3_HUD_INTRO_COUNT
};

/* a definition read: its index, NONE */
static long definition_read(struct h3_cache *cache, long tag)
{
	struct h3_cache_tag t;
	struct chud_definition *d;
	long count, i, k;
	unsigned long widgets;

	for (i = 0; i < h3_hud.definition_count; i++)
	{
		if (h3_hud.definitions[i].tag == tag)
			return i;
	}
	if (h3_hud.definition_count >= CHUD_MAXIMUM_DEFINITIONS || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'chdt' ||
		!h3_cache_block(cache, t.address, CHUD_WIDGET_SIZE, &count, &widgets))
	{
		return NONE;
	}
	d = &h3_hud.definitions[h3_hud.definition_count];
	memset(d, 0, sizeof(*d));
	d->tag = tag;
	snprintf(d->name, sizeof(d->name), "%s", h3_cache_tag_name(cache, tag));
	d->first_widget = h3_hud.widget_count;
	d->low_clip = (long)h3_cache_read32(cache, t.address + 0xC);
	d->low_ammo = (long)h3_cache_read32(cache, t.address + 0x10);
	d->low_battery = (long)h3_cache_read32(cache, t.address + 0x14);
	for (i = 0; i < count && h3_hud.widget_count < CHUD_MAXIMUM_WIDGETS; i++)
	{
		unsigned long at = widgets + CHUD_WIDGET_SIZE * (unsigned long)i, elements;
		struct chud_widget *w = &h3_hud.widgets[h3_hud.widget_count];
		long item_count;
		int pass;

		memset(w, 0, sizeof(*w));
		name_read(cache, h3_cache_read32(cache, at), w->name, sizeof(w->name));
		w->special = h3_cache_read16(cache, at + 4);
		{
			unsigned char const *base = h3_cache_at(cache, at + 6, 2);

			w->base_flags = base ? base[0] : 0;
			w->layer = base ? base[1] : 0;
		}
		state_read(cache, at + 8, w->state);
		placement_read(cache, at + 0x14, &w->placement);
		w->first_item = h3_hud.item_count;
		for (pass = 0; pass < 2; pass++)
		{
			unsigned long size = pass ? CHUD_TEXT_WIDGET_SIZE : CHUD_BITMAP_WIDGET_SIZE;

			if (!h3_cache_block(cache, at + (pass ? 0x44 : 0x38), size, &item_count, &elements))
				continue;
			for (k = 0; k < item_count && h3_hud.item_count < CHUD_MAXIMUM_ITEMS; k++)
			{
				unsigned long ia = elements + size * (unsigned long)k;
				struct chud_item *item = &h3_hud.items[h3_hud.item_count++];

				memset(item, 0, sizeof(*item));
				item->kind = pass ? CHUD_ITEM_TEXT : CHUD_ITEM_BITMAP;
				name_read(cache, h3_cache_read32(cache, ia), item->name, sizeof(item->name));
				state_read(cache, ia + 8, item->state);
				if (h3_hud_setting("HALO_H3_HUD_STATE_LOG"))
					platform_log("h3 hud: item %s/%s", w->name, item->name);
				/* (the 360's: the motion sensor's range labels by their names -
				motion_tracker_10m, _25m, _75m, _150m: bits 0..3 of the range word,
				as the 360's own word has them) */
				if (h3_hud.x360 && !item->state[CHUD_STATE_SENSOR_RANGE] && !strncmp(item->name, "motion_tracker_", 15))
				{
					long metres = atol(item->name + 15);

					item->state[CHUD_STATE_SENSOR_RANGE] = (unsigned short)(metres == 10 ? 1 : metres == 25 ? 2 : metres == 75 ? 4 :
						metres == 150 ? 8 : 0);
				}
				placement_read(cache, ia + 0x14, &item->placement);
				item->hidden = animation_hides(cache, ia + 0x20);
				{
					unsigned char const *base = h3_cache_at(cache, ia + 6, 2);

					item->base_flags = base ? base[0] : 0;
					item->layer = base ? base[1] : CHUD_LAYER_PARENT;
				}
				/* (its animations played, they show and hide it) */
				item->anim = h3_hud.odst ? NONE : h3_hud_anims_read(cache, ia + 0x20, item->name);
				if (item->anim != NONE)
					item->hidden = FALSE;
				item->rest_alpha = 1.0f;
				/* (a widget's alpha scale (constant c31.w, 0.25 on the helmet's edges) scales the sprite's alpha.
				INFERRED: that c31.w is the last key of the alpha block of the item's second animation, as ODST's
				reading - it gives 0.25 on the edges and 1 on the tracker, the two measured points; it also gives
				motion_tracker/voice_broadcast2 0.6 and vip_info/in_vip_aura 0.3, unmeasured. Read at the
				level's load: a change of HALO_H3_PV1 needs a level reload. HALO_H3_PV1=0: ODST's only) */
				if (h3_hud.odst || h3_pv1_enabled())
					animation_rest_read(cache, ia + 0x20, item);
				render_read(cache, ia + 0x2C, &item->render);
				if (!h3_hud.odst && item->rest_alpha != 1.0f && h3_hud_setting("HALO_H3_HUD_STATE_LOG"))
					platform_log("h3 hud: item %s/%s rest alpha %.3f shader %d", w->name, item->name, item->rest_alpha, (int)item->render.shader);
				item->flags = h3_cache_read32(cache, ia + 0x3C);
				item->bitmap_tag = NONE;
				if (pass)
				{
					item->font = h3_cache_read16(cache, ia + 0x40);
					item->string_id = h3_cache_read32(cache, ia + 0x44);
					item->objective_text = item->string_id && (!strcmp(h3_cache_string(cache, item->string_id), "chud_campaign_objective_text") ||
						(h3_hud.odst && !strcmp(h3_cache_string(cache, item->string_id), "chud_survival_objective_text")));
				}
				else
				{
					unsigned char const *sprite = h3_cache_at(cache, ia + 0x50, 1);

					item->bitmap_tag = h3_cache_reference(cache, ia + 0x40);
					item->sprite = sprite ? (short)sprite[0] : 0;
				}
			}
		}
		w->item_count = h3_hud.item_count - w->first_item;
		h3_hud.widget_count++;
	}
	d->widget_count = h3_hud.widget_count - d->first_widget;
	return h3_hud.definition_count++;
}

/* whether a widget's anchor is one this draws (the screen's corners, edges
and middle, the grenades') */
static boolean anchor_known(short anchor)
{
	return (anchor >= CHUD_ANCHOR_TOP_LEFT && anchor <= CHUD_ANCHOR_GRENADE_D) || anchor == CHUD_ANCHOR_MIDDLE ||
		anchor == CHUD_ANCHOR_EQUIPMENT || anchor == 10 || anchor == 11 || anchor == 29 || anchor == 30 ||
		anchor == CHUD_ANCHOR_CURVATURE ||
		(anchor >= 31 && anchor <= 35 && h3_hud.odst && h3_hud.survival_definition != NONE);
}

/* whether an item can come to be drawn at all (what its sprite is read for) */
static boolean item_wanted(struct chud_widget const *w, struct chud_item const *item)
{
	short anchor = item->placement.present ? item->placement.anchor : CHUD_ANCHOR_PARENT;

	if (item->hidden || !item->render.present)
		return FALSE;
	/* (a scope's: the zoomed states alone - drawn with the scopes) */
	if (!h3_hud1_enabled() &&
		((w->state[CHUD_STATE_ZOOM] && !(w->state[CHUD_STATE_ZOOM] & 1)) || (item->state[CHUD_STATE_ZOOM] && !(item->state[CHUD_STATE_ZOOM] & 1))))
		return FALSE;
	if (w->state[CHUD_STATE_SCREEN] && !(w->state[CHUD_STATE_SCREEN] & 1))
		return FALSE;
	if (item->state[CHUD_STATE_SCREEN] && !(item->state[CHUD_STATE_SCREEN] & 1))
		return FALSE;
	/* (the bottom edge's middle: honoured for the mission's objective line alone - no other widget hung from it
	has been looked at) */
	if (anchor == CHUD_ANCHOR_PARENT && w->placement.present && w->placement.anchor == CHUD_ANCHOR_BOTTOM_EDGE)
		return !strcmp(w->name, "campaign_objectives");
	if (anchor == CHUD_ANCHOR_PARENT)
		return w->placement.present && anchor_known(w->placement.anchor);
	return anchor_known(anchor);
}

/* the sprites' texels: every wanted bitmap item's bitmap read (each tag
once), its sprite cut out of it */
/* (render-hud PV-7) a bitmap whose sprites are drawn less their spacing (see sprites_read) */
static boolean sprite_spacing_measured(char const *tag_name)
{
	static char const *const names[] = { "motion_tracker", "motion_tracker_meters", "grenade_scematics", "gametypes" };
	char const *last = tag_name ? strrchr(tag_name, '\\') : NULL;
	size_t k;

	last = last ? last + 1 : tag_name;
	for (k = 0; last && k < NUMBEROF(names); k++)
		if (!strcmp(last, names[k]))
			return TRUE;
	return FALSE;
}

static void sprites_read(struct h3_cache *cache)
{
	long tags[CHUD_MAXIMUM_SOURCES], count = 0, d, w, i, k;
	unsigned char *pixels[CHUD_MAXIMUM_SOURCES];
	unsigned long widths[CHUD_MAXIMUM_SOURCES], heights[CHUD_MAXIMUM_SOURCES];
	for (d = 0; d < h3_hud.definition_count; d++)
	{
		for (w = h3_hud.definitions[d].first_widget; w < h3_hud.definitions[d].first_widget + h3_hud.definitions[d].widget_count; w++)
		{
			struct chud_widget const *widget = &h3_hud.widgets[w];

			for (i = widget->first_item; i < widget->first_item + widget->item_count; i++)
			{
				struct chud_item const *item = &h3_hud.items[i];

				if (item->kind != CHUD_ITEM_BITMAP || item->bitmap_tag == NONE || !item_wanted(widget, item))
					continue;
				for (k = 0; k < count && tags[k] != item->bitmap_tag; k++)
					;
				if (k == count && count < CHUD_MAXIMUM_SOURCES)
					tags[count++] = item->bitmap_tag;
			}
		}
	}
	h3_bitmaps_read_rgba(cache, tags, count, pixels, widths, heights);
	for (d = 0; d < h3_hud.definition_count; d++)
	{
		for (w = h3_hud.definitions[d].first_widget; w < h3_hud.definitions[d].first_widget + h3_hud.definitions[d].widget_count; w++)
		{
			struct chud_widget const *widget = &h3_hud.widgets[w];

			for (i = widget->first_item; i < widget->first_item + widget->item_count; i++)
			{
				struct chud_item *item = &h3_hud.items[i];
				struct h3_cache_tag t;
				long sequence_count = 0, sprite_count = 0, x0, y0, x1, y1, y;
				unsigned long sequences = 0, sprites = 0;
				float rect[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
				boolean sequenced = FALSE;

				if (item->kind != CHUD_ITEM_BITMAP || item->bitmap_tag == NONE || !item_wanted(widget, item))
					continue;
				for (k = 0; k < count && tags[k] != item->bitmap_tag; k++)
					;
				if (k == count || !pixels[k] || !h3_cache_tag_get(cache, item->bitmap_tag, &t))
					continue;
				if (h3_cache_block(cache, t.address + 0x54, 0x40, &sequence_count, &sequences) && item->sprite < sequence_count &&
					h3_cache_block(cache, sequences + 0x40 * (unsigned long)item->sprite + 0x34, 0x20, &sprite_count, &sprites) && sprite_count > 0)
				{
					unsigned char const *p = h3_cache_at(cache, sprites, 0x20);

					if (p)
					{
						rect[0] = getf(p + 8);
						rect[1] = getf(p + 0xC);
						rect[2] = getf(p + 0x10);
						rect[3] = getf(p + 0x14);
						sequenced = TRUE;
					}
				}
				x0 = (long)(rect[0] * (float)widths[k] + 0.5f);
				x1 = (long)(rect[1] * (float)widths[k] + 0.5f);
				y0 = (long)(rect[2] * (float)heights[k] + 0.5f);
				y1 = (long)(rect[3] * (float)heights[k] + 0.5f);
				/* (render-hud PV-7: a sprite of a sequence is drawn as its rect less the bitmap's sprite spacing on every
				side - 4 texels on the HUD's bitmaps -, and the widget's origin is taken on that smaller size; its
				registration point is not used. A bitmap without sequences is drawn whole. Only on the bitmaps where it was
				measured - the motion tracker's, its range words, the grenade frames and icons, the game types' icons -: the
				places of the other widgets were fitted to the original's frames with the whole rect and would move) */
				if (sequenced && sprite_spacing_measured(h3_cache_tag_name(cache, item->bitmap_tag)))
				{
					unsigned char const *head = h3_cache_at(cache, t.address, 8);
					long spacing = head ? (long)get16(head + 6) : 0;

					if (spacing > 0 && spacing <= 16 && x1 - x0 > 2 * spacing && y1 - y0 > 2 * spacing)
					{
						x0 += spacing;
						x1 -= spacing;
						y0 += spacing;
						y1 -= spacing;
					}
				}
				if (x0 < 0 || y0 < 0 || x1 > (long)widths[k] || y1 > (long)heights[k] || x1 <= x0 || y1 <= y0)
					continue;
				item->crop_width = x1 - x0;
				item->crop_height = y1 - y0;
				item->crop = malloc((size_t)item->crop_width * (size_t)item->crop_height * 4);
				if (!item->crop)
					continue;
				for (y = 0; y < item->crop_height; y++)
					memcpy(item->crop + 4 * y * item->crop_width, pixels[k] + 4 * ((y0 + y) * (long)widths[k] + x0), (size_t)item->crop_width * 4);
				if (h3_hud_setting("HALO_H3_HUD_LOG"))
				{
					long image_count = 0;
					unsigned long images = 0;
					unsigned char const *image = h3_cache_block(cache, t.address + 0x60, 0x30, &image_count, &images) && image_count > 0 ?
						h3_cache_at(cache, images, 0x30) : NULL;

					platform_log("h3 hud: sprite %s: %ld x %ld, format %d curve %d", item->name, item->crop_width, item->crop_height,
						image ? (int)get16(image + 0xC) : -1, image ? (int)image[0x15] : -1);
				}
				/* (a test: HALO_H3_HUD_DUMP=folder, each sprite as it was read, a PAM file) */
				if (h3_hud_setting("HALO_H3_HUD_DUMP"))
				{
					char path[512], const *tag_name = h3_cache_tag_name(cache, item->bitmap_tag), *last = strrchr(tag_name, '\\');
					FILE *file;

					snprintf(path, sizeof(path), "%s/%s_%d.pam", h3_hud_setting("HALO_H3_HUD_DUMP"), last ? last + 1 : tag_name, (int)item->sprite);
					if ((file = fopen(path, "wb")) != NULL)
					{
						fprintf(file, "P7\nWIDTH %ld\nHEIGHT %ld\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", item->crop_width, item->crop_height);
						fwrite(item->crop, 4, (size_t)item->crop_width * (size_t)item->crop_height, file);
						fclose(file);
					}
				}
			}
		}
	}
	for (k = 0; k < count; k++)
		h3_bitmap_free(pixels[k]);
	platform_log("h3 hud: %ld bitmaps read for the sprites", count);
}

static void globals_read(struct h3_cache *cache)
{
	long tag = h3_cache_find_tag(cache, 'chgd', NULL), count, attribute_count, k;
	struct h3_cache_tag t;
	unsigned long bipeds, attributes;
	unsigned char const *p;

	h3_hud.resolution[0] = 1280.0f;
	h3_hud.resolution[1] = 720.0f;
	h3_hud.scale[0] = h3_hud.scale[1] = 0.87f;
	h3_hud.grenade_spacing = 53.0f;
	h3_hud.sensor_radius = 58.0f;
	for (k = 0; k < 32; k++)
		h3_hud.colors[k][0] = h3_hud.colors[k][1] = h3_hud.colors[k][2] = 1.0f;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) ||
		!h3_cache_block(cache, t.address, h3_hud.odst ? CHUD_ODST_SKIN_SIZE : 0x1C8, &count, &bipeds) || count < 1)
	{
		platform_log("h3 hud: no chud globals: its defaults");
		return;
	}
	if ((p = h3_cache_at(cache, bipeds + 4, 28 * 4)) != NULL)
	{
		for (k = 0; k < 28; k++)
		{
			h3_hud.colors[k][0] = (float)p[4 * k + 2] / 255.0f;
			h3_hud.colors[k][1] = (float)p[4 * k + 1] / 255.0f;
			h3_hud.colors[k][2] = (float)p[4 * k] / 255.0f;
		}
	}
	if (h3_hud.odst)
	{
		/* (ODST: the first curvature entry - the whole 720-line screen's) */
		if (h3_cache_block(cache, bipeds + 0x74, CHUD_ODST_ATTRIBUTES_SIZE, &attribute_count, &attributes) && attribute_count > 0 &&
			(p = h3_cache_at(cache, attributes, CHUD_ODST_ATTRIBUTES_SIZE)) != NULL)
		{
			for (k = 0; k < 9; k++)
			{
				h3_hud.basis[k][0] = getf(p + 0x4C + 8 * k);
				h3_hud.basis[k][1] = getf(p + 0x4C + 8 * k + 4);
			}
			if (get32(p + 0x94) >= 320 && get32(p + 0x94) <= 8192 && get32(p + 0x98) >= 240 && get32(p + 0x98) <= 8192)
			{
				h3_hud.resolution[0] = (float)get32(p + 0x94);
				h3_hud.resolution[1] = (float)get32(p + 0x98);
			}
			h3_hud.sensor_offset[0] = getf(p + 0x9C);
			h3_hud.sensor_offset[1] = getf(p + 0xA0);
			if (getf(p + 0xA4) > 1.0f)
				h3_hud.sensor_radius = getf(p + 0xA4);
			if (getf(p + 0xAC) > 0.3f && getf(p + 0xAC) <= 1.0f && getf(p + 0xB0) > 0.3f && getf(p + 0xB0) <= 1.0f)
			{
				h3_hud.scale[0] = getf(p + 0xAC);
				h3_hud.scale[1] = getf(p + 0xB0);
			}
		}
		h3_hud.grenade_origin[0] = h3_cache_readf(cache, bipeds + 0x1E4);
		h3_hud.grenade_origin[1] = h3_cache_readf(cache, bipeds + 0x1E8);
		if (h3_cache_readf(cache, bipeds + 0x1EC) > 8.0f && h3_cache_readf(cache, bipeds + 0x1EC) < 400.0f)
			h3_hud.grenade_spacing = h3_cache_readf(cache, bipeds + 0x1EC);
		platform_log("h3 hud: ODST globals: %gx%g, safe frame %.2f %.2f, curve middle %.3f %.3f, grenades from %.0f %.0f, %.0f apart",
			h3_hud.resolution[0], h3_hud.resolution[1], h3_hud.scale[0], h3_hud.scale[1], h3_hud.basis[8][0], h3_hud.basis[8][1],
			h3_hud.grenade_origin[0], h3_hud.grenade_origin[1], h3_hud.grenade_spacing);
		return;
	}
	if (h3_cache_block(cache, bipeds + 0x74, CHUD_ATTRIBUTES_SIZE, &attribute_count, &attributes) && attribute_count > 0 &&
		(p = h3_cache_at(cache, attributes, CHUD_ATTRIBUTES_SIZE)) != NULL)
	{
		h3_hud.warp_angle = getf(p + 4);
		h3_hud.warp_amount = getf(p + 8);
		h3_hud.warp_direction = getf(p + 0xC);
		if (get32(p + 0x10) >= 320 && get32(p + 0x10) <= 8192 && get32(p + 0x14) >= 240 && get32(p + 0x14) <= 8192)
		{
			h3_hud.resolution[0] = (float)get32(p + 0x10);
			h3_hud.resolution[1] = (float)get32(p + 0x14);
		}
		h3_hud.sensor_offset[0] = getf(p + 0x18);
		h3_hud.sensor_offset[1] = getf(p + 0x1C);
		if (getf(p + 0x20) > 1.0f)
			h3_hud.sensor_radius = getf(p + 0x20);
		if (getf(p + 0x28) > 0.3f && getf(p + 0x28) <= 1.0f && getf(p + 0x2C) > 0.3f && getf(p + 0x2C) <= 1.0f)
		{
			h3_hud.scale[0] = getf(p + 0x28);
			h3_hud.scale[1] = getf(p + 0x2C);
		}
	}
	if (h3_cache_readf(cache, bipeds + 0x1A8) > 8.0f && h3_cache_readf(cache, bipeds + 0x1A8) < 400.0f)
		h3_hud.grenade_spacing = h3_cache_readf(cache, bipeds + 0x1A8);
	platform_log("h3 hud: globals: warp angle %.4f amount %.2f direction %.2f, %gx%g, scale %.2f %.2f, sensor %.0f %.0f radius %.0f, grenades %.0f apart",
		h3_hud.warp_angle, h3_hud.warp_amount, h3_hud.warp_direction, h3_hud.resolution[0], h3_hud.resolution[1], h3_hud.scale[0],
		h3_hud.scale[1], h3_hud.sensor_offset[0], h3_hud.sensor_offset[1], h3_hud.sensor_radius, h3_hud.grenade_spacing);
}

/* (HALO_H3_HUD_*_LOG) a definition's widgets and items logged as read: names, places, shaders, inputs, states */
static void definition_log(struct h3_cache *cache, long definition, char const *label)
{
	struct chud_definition const *d = &h3_hud.definitions[definition];
	long w, k;

	for (w = d->first_widget; w < d->first_widget + d->widget_count; w++)
	{
		struct chud_widget const *widget = &h3_hud.widgets[w];
		char state[160];
		int at = 0, j;

		state[0] = 0;
		for (j = 0; j < CHUD_STATE_WORDS && at < (int)sizeof(state) - 12; j++)
			if (widget->state[j])
				at += snprintf(state + at, sizeof(state) - (size_t)at, " %02x:%04x", j * 2, widget->state[j]);
		platform_log("h3 hud: %s widget %s special %d layer %d anchor %d offset %.0f %.0f state%s", label, widget->name, (int)widget->special,
			(int)widget->layer, widget->placement.present ? (int)widget->placement.anchor : -1, widget->placement.offset[0],
			widget->placement.offset[1], state);
		for (k = widget->first_item; k < widget->first_item + widget->item_count; k++)
		{
			struct chud_item const *item = &h3_hud.items[k];

			at = 0;
			state[0] = 0;
			for (j = 0; j < CHUD_STATE_WORDS && at < (int)sizeof(state) - 12; j++)
				if (item->state[j])
					at += snprintf(state + at, sizeof(state) - (size_t)at, " %02x:%04x", j * 2, item->state[j]);
			platform_log("h3 hud:   %s %s (string %08lx %s) bitmap %s sprite %d anchor %d origin %.1f %.1f offset %.0f %.0f scale %.2f %.2f "
				"shader %d input %d range %d scalars %d %d %d %d colours %d %d %d %d flags %lx hidden %d anim %ld state%s",
				item->kind == CHUD_ITEM_TEXT ? "text" : "bitmap", item->name, item->string_id,
				item->string_id ? h3_cache_string(cache, item->string_id) : "-",
				item->bitmap_tag != NONE ? h3_cache_tag_name(cache, item->bitmap_tag) : "-", (int)item->sprite,
				item->placement.present ? (int)item->placement.anchor : -1, item->placement.origin[0], item->placement.origin[1],
				item->placement.offset[0], item->placement.offset[1], item->placement.scale[0], item->placement.scale[1],
				(int)item->render.shader, (int)item->render.input, (int)item->render.range_input,
				(int)item->render.output_scalar[0], (int)item->render.output_scalar[1], (int)item->render.output_scalar[2],
				(int)item->render.output_scalar[3], (int)item->render.output_color[0], (int)item->render.output_color[1],
				(int)item->render.output_color[2], (int)item->render.output_color[3], item->flags, (int)item->hidden, item->anim, state);
		}
	}
}

char const *h3_maps_directory_of(char const *name);

/* (each load: what is worked out of the globals once - the curve - is worked out again) */
static unsigned long h3_hud_load_serial;

/* a tag's name's last part (objects\vehicles\warthog\warthog: warthog) into TEXT */
static void tag_last_part(struct h3_cache *cache, long tag, char *text, size_t size)
{
	char const *name = tag != NONE ? h3_cache_tag_name(cache, tag) : NULL, *last;

	last = name ? strrchr(name, '\\') : NULL;
	snprintf(text, size, "%s", last ? last + 1 : name ? name : "");
}

/* each vehicle's seats as its tags give them (CHUD_UNIT_SEATS): what a seated player's HUD shows besides a gunner's
gun - the seat's own HUD interfaces (the Warthog driver's v_driver, the Mongoose's v_mongoose) and the player's weapons
only where the seat lets him keep them (a passenger's; a driver's and a gunner's are put away) */
static void vehicle_seats_read(struct h3_cache *cache)
{
	long count = h3_cache_tag_count(cache), i;

	for (i = 0; i < count && h3_hud.vehicle_count < CHUD_MAXIMUM_VEHICLES; i++)
	{
		struct h3_cache_tag t;
		long seats, variants, k, model;
		unsigned long block;

		if (!h3_cache_tag_get(cache, i, &t) || t.group_tag != 'vehi' || !t.address)
			continue;
		{
			long v = h3_hud.vehicle_count;

			memset(&h3_hud.vehicles[v], 0, sizeof(h3_hud.vehicles[v]));
			tag_last_part(cache, i, h3_hud.vehicles[v].name, sizeof(h3_hud.vehicles[v].name));
			h3_hud.vehicles[v].first_seat = h3_hud.seat_count;
			/* (the vehicles its model's variants attach) */
			model = h3_cache_reference(cache, t.address + CHUD_OBJE_MODEL);
			{
				struct h3_cache_tag m;

				if (model != NONE && h3_cache_tag_get(cache, model, &m) && m.address &&
					h3_cache_block(cache, m.address + CHUD_HLMT_VARIANTS, 0x30, &variants, &block))
				{
					for (k = 0; k < variants; k++)
					{
						unsigned long objects;
						long object_count, n;

						if (!h3_cache_block(cache, block + 0x30 * (unsigned long)k + 0x20, 0x1C, &object_count, &objects))
							continue;
						for (n = 0; n < object_count && h3_hud.vehicles[v].child_count < 4; n++)
						{
							long child = h3_cache_reference(cache, objects + 0x1C * (unsigned long)n + 0xC);
							struct h3_cache_tag c;
							char name[48];
							long q;

							if (child == NONE || !h3_cache_tag_get(cache, child, &c) || c.group_tag != 'vehi')
								continue;
							tag_last_part(cache, child, name, sizeof(name));
							for (q = 0; q < h3_hud.vehicles[v].child_count && strcmp(h3_hud.vehicles[v].children[q], name); q++)
								;
							if (q == h3_hud.vehicles[v].child_count)
								snprintf(h3_hud.vehicles[v].children[h3_hud.vehicles[v].child_count++], 48, "%s", name);
						}
					}
				}
			}
			if (h3_cache_block(cache, t.address + CHUD_UNIT_SEATS, CHUD_SEAT_SIZE, &seats, &block))
			{
				for (k = 0; k < seats && h3_hud.seat_count < CHUD_MAXIMUM_SEATS; k++)
				{
					unsigned long at = block + CHUD_SEAT_SIZE * (unsigned long)k, huds;
					char const *label = h3_cache_string(cache, h3_cache_read32(cache, at + 4));
					long hud_count, s = h3_hud.seat_count;

					if (!label || !label[0])
						continue;
					snprintf(h3_hud.seats[s].label, sizeof(h3_hud.seats[s].label), "%s", label);
					h3_hud.seats[s].flags = h3_cache_read32(cache, at);
					h3_hud.seats[s].definition = NONE;
					if (h3_cache_block(cache, at + CHUD_SEAT_HUD, 16, &hud_count, &huds) && hud_count > 0)
						h3_hud.seats[s].definition = definition_read(cache, h3_cache_reference(cache, huds));
					h3_hud.seat_count++;
				}
			}
			h3_hud.vehicles[v].seat_count = h3_hud.seat_count - h3_hud.vehicles[v].first_seat;
			if (h3_hud_setting("HALO_H3_HUD_LOG"))
			{
				char line[512];
				int at = 0;

				for (k = 0; k < h3_hud.vehicles[v].seat_count && at < 480; k++)
				{
					long s = h3_hud.vehicles[v].first_seat + k;

					at += snprintf(line + at, sizeof(line) - (size_t)at, " %s (flags %lx%s%s)", h3_hud.seats[s].label, h3_hud.seats[s].flags,
						h3_hud.seats[s].definition != NONE ? ", HUD " : "", h3_hud.seats[s].definition != NONE ? h3_hud.definitions[h3_hud.seats[s].definition].name : "");
				}
				platform_log("h3 hud: vehicle %s: %ld attached (%s%s%s), seats:%s", h3_hud.vehicles[v].name,
					h3_hud.vehicles[v].child_count, h3_hud.vehicles[v].child_count > 0 ? h3_hud.vehicles[v].children[0] : "",
					h3_hud.vehicles[v].child_count > 1 ? " " : "", h3_hud.vehicles[v].child_count > 1 ? h3_hud.vehicles[v].children[1] : "", line);
			}
			h3_hud.vehicle_count++;
		}
	}
}

static void h3_hud_load(void)
{
	char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	char const *setting = h3_hud_setting("HALO_H3_HUD");
	struct h3_cache *cache;
	char why[H3_CACHE_WHY_SIZE];
	long count, i, unit_tag;

	if (h3_hud.tried && h3_hud.scenario_index == global_scenario_index && h3_hud.generation == halo_map_generation)
		return;
	h3_hud_discard();
	h3_hud_load_serial++;
	h3_hud.tried = TRUE;
	h3_hud.scenario_index = global_scenario_index;
	h3_hud.generation = halo_map_generation;
	h3_hud.sandbox_definition = NONE;
	h3_hud.saved_film_definition = NONE;
	h3_hud.scoreboard_definition = NONE;
	h3_hud.survival_definition = NONE;
	if (!scenario || strncmp(scenario, "h3\\", 3) || !h3_level_direct_loaded() || (setting && !atoi(setting)))
		return;
	why[0] = 0;
	cache = h3_level_map_open(scenario + 3, why, sizeof(why));
	if (!cache)
	{
		platform_log("h3 hud: %s: %s: this engine's HUD", scenario + 3, why);
		return;
	}
	h3_hud.x360 = h3_cache_is_x360(cache);
	h3_hud.odst = h3_level_direct_odst() && !(h3_hud_setting("HALO_ODST_HUD") && !atoi(h3_hud_setting("HALO_ODST_HUD")));
	globals_read(cache);
	/* the unit's: the Spartan's (ODST: the trooper's, and the scenario's north for its compass) */
	unit_tag = h3_cache_find_tag(cache, 'chdt', h3_hud.odst ? "ui\\chud\\odst_recon" : "ui\\chud\\spartan");
	if (h3_hud.odst)
	{
		long scenario_tag = h3_cache_find_tag(cache, 'scnr', NULL);
		struct h3_cache_tag st;

		if (scenario_tag != NONE && h3_cache_tag_get(cache, scenario_tag, &st))
			h3_hud.north = h3_cache_readf(cache, st.address + 0xC);
	}
	h3_hud.unit_definition = unit_tag != NONE ? definition_read(cache, unit_tag) : NONE;
	if (h3_hud.odst && h3_survival_asked())
	{
		long survival_tag = h3_cache_find_tag(cache, 'chdt', "ui\\chud\\survival_scoreboard");

		long k;

		h3_hud.survival_definition = survival_tag != NONE ? definition_read(cache, survival_tag) : NONE;
		h3_survival_metagame_read(cache);
		if (h3_hud.survival_definition != NONE && h3_hud_setting("HALO_ODST_SURVIVAL_HUD_LOG"))
			definition_log(cache, h3_hud.survival_definition, "Firefight");
		long first = 0, range = 0;

		h3_cache_unic_range(cache, h3_cache_find_tag(cache, 'unic', "multiplayer\\in_game_survival_messages"), &first, &range);
		memset(h3_hud.survival_event_words, 0, sizeof(h3_hud.survival_event_words));
		for (k = 0; k < h3_survival_event_count() && k < (long)NUMBEROF(h3_hud.survival_event_words); k++)
		{
			unsigned long id = h3_cache_string_id(cache, h3_survival_event_name(k));
			char const *text = id && range > 0 ? h3_cache_locale_text(cache, id, first, range) : NULL;
			char *out = h3_hud.survival_event_words[k];
			int n = 0;

			/* (its printable ASCII: a markup's <..> left out) */
			for (; text && *text && n < (int)sizeof(h3_hud.survival_event_words[k]) - 1; text++)
			{
				if (*text == '<')
				{
					while (*text && *text != '>')
						text++;
					if (!*text)
						break;
					continue;
				}
				if ((unsigned char)*text >= 0x20 && (unsigned char)*text < 0x7F)
					out[n++] = *text;
			}
			out[n] = 0;
			if (h3_hud_setting("HALO_H3_HUD_LOG"))
				platform_log("h3 hud: Firefight's event %s: string id %08lx, words \"%s\"", h3_survival_event_name(k), id, out);
		}
	}
	/* (Forge's monitor HUD, a multiplayer map's) */
	{
		long sandbox_tag = h3_cache_find_tag(cache, 'chdt', "ui\\chud\\sandbox");

		h3_hud.sandbox_definition = sandbox_tag != NONE ? definition_read(cache, sandbox_tag) : NONE;
		if (h3_hud.sandbox_definition != NONE && h3_hud_setting("HALO_H3_HUD_SANDBOX_LOG"))
			definition_log(cache, h3_hud.sandbox_definition, "sandbox");
	}
	/* (the Theater's film bar, a film's: ui\chud\saved_film) */
	{
		long saved_film_tag = h3_cache_find_tag(cache, 'chdt', "ui\\chud\\saved_film");

		h3_hud.saved_film_definition = saved_film_tag != NONE ? definition_read(cache, saved_film_tag) : NONE;
		if (h3_hud.saved_film_definition != NONE && h3_hud_setting("HALO_H3_HUD_SAVED_FILM_LOG"))
			definition_log(cache, h3_hud.saved_film_definition, "saved film");
	}
	/* the score display: its lines' strings by their names */
	{
		long scoreboard_tag = h3_hud_scoreboard_enabled() ? h3_cache_find_tag(cache, 'chdt', "ui\\chud\\scoreboard") : NONE;

		h3_hud.scoreboard_definition = scoreboard_tag != NONE ? definition_read(cache, scoreboard_tag) : NONE;
		if (h3_hud.scoreboard_definition != NONE)
		{
			struct chud_definition const *d = &h3_hud.definitions[h3_hud.scoreboard_definition];
			long k;

			/* (its offsets are in the interface's 1152-wide units, not the canvas's: the 360's frames put its
			parts 10/9 as far from their points as the canvas's units would) */
			for (k = d->first_widget; k < d->first_widget + d->widget_count; k++)
			{
				h3_hud.widgets[k].placement.offset[0] *= 1280.0f / 1152.0f;
				h3_hud.widgets[k].placement.offset[1] *= 1280.0f / 1152.0f;
			}
			for (k = d->widget_count > 0 ? h3_hud.widgets[d->first_widget].first_item : h3_hud.item_count; k < h3_hud.item_count; k++)
			{
				h3_hud.items[k].placement.offset[0] *= 1280.0f / 1152.0f;
				h3_hud.items[k].placement.offset[1] *= 1280.0f / 1152.0f;
				char const *name = h3_hud.items[k].string_id ? h3_cache_string(cache, h3_hud.items[k].string_id) : NULL;

				if (name && !strcmp(name, "chud_variant_name"))
					h3_hud.scoreboard_variant_string = h3_hud.items[k].string_id;
				else if (name && !strcmp(name, "chud_time_left"))
					h3_hud.scoreboard_time_string = h3_hud.items[k].string_id;
			}
		}
	}
	/* the game-start cards (hud-game-start GS-1: multiplayer_globals' Intro UI of each game type, the summary_* chud
	definitions) */
	{
		static char const *const names[H3_HUD_INTRO_COUNT] = { "summary_ctf", "summary_slayer", "summary_oddball", "summary_king",
			"summary_assault" };
		char name[96];
		long k, tag;

		for (k = 0; k < H3_HUD_INTRO_COUNT; k++)
		{
			snprintf(name, sizeof(name), "ui\\chud\\multiplayer_intro\\%s", names[k]);
			tag = h3_cache_find_tag(cache, 'chdt', name);
			h3_hud.intro_definitions[k] = tag != NONE ? definition_read(cache, tag) : NONE;
		}
	}
	/* each weapon's: the HUD its tag names */
	count = h3_cache_tag_count(cache);
	for (i = 0; i < count && h3_hud.weapon_count < CHUD_MAXIMUM_DEFINITIONS; i++)
	{
		struct h3_cache_tag t;
		unsigned long at;
		char const *name, *last;
		long definition = NONE;

		/* (and each equipment pickup's - the icon of what is carried,
		h3_equipment.c -: its chud interface at 0x21C) */
		if (!h3_cache_tag_get(cache, i, &t) || (t.group_tag != 'weap' && t.group_tag != 'eqip') || !t.address)
			continue;
		for (at = t.group_tag == 'eqip' ? 0x21C : 0; at < (t.group_tag == 'eqip' ? 0x220UL : 0x580UL) && definition == NONE; at += 4)
		{
			unsigned char const *p = h3_cache_at(cache, t.address + at, 0x10);
			long tag;
			struct h3_cache_tag referenced;

			if (!p)
				break;
			if (get32(p) != 'chdt')
				continue;
			tag = h3_cache_tag_from_datum(cache, get32(p + 0xC));
			if (tag != NONE && h3_cache_tag_get(cache, tag, &referenced) && referenced.group_tag == 'chdt')
				definition = definition_read(cache, tag);
		}
		if (definition == NONE)
			continue;
		name = h3_cache_tag_name(cache, i);
		last = strrchr(name, '\\');
		snprintf(h3_hud.weapons[h3_hud.weapon_count].name, sizeof(h3_hud.weapons[0].name), "%s", last ? last + 1 : name);
		h3_hud.weapons[h3_hud.weapon_count].tag = i;
		h3_hud.weapons[h3_hud.weapon_count++].definition = definition;
	}
	vehicle_seats_read(cache);
	sprites_read(cache);
	h3_cache_close(cache);
	{
		static unsigned char const white[4 * 4 * 4] =
		{
			255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
			255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
		};
		/* (its pixels from a copy in the heap: the bitmap's pixel field is an
		Xbox address, which the program's own data has none of on 64-bit) */
		unsigned char *pixels = malloc(sizeof(white));

		h3_hud.white = NULL;
		if (pixels)
		{
			memcpy(pixels, white, sizeof(white));
			h3_hud.white = texture_new(4, 4, pixels);
			free(pixels);
		}
	}
	h3_hud.loaded = h3_hud.unit_definition != NONE;
	platform_log("h3 hud: %s: %ld HUDs (%ld weapons'), %ld widgets, %ld bitmaps and texts%s", scenario + 3, h3_hud.definition_count,
		h3_hud.weapon_count, h3_hud.widget_count, h3_hud.item_count, h3_hud.loaded ? "" : " - no Spartan HUD: this engine's HUD");
}

/* (the whole HUD's fade: out while Halo 3's scoreboard panel shows, h3_hud_scoreboard.c) */
static float h3_hud_fade = 1.0f;
/* (Halo 3's score display being drawn: its own places for anchors 10 and 11 - Forge's budget meter keeps the old) */
static boolean h3_hud_score_display_drawn;

/* (h3_hud_scoreboard.h) the HUD's fade set, the old one returned: the scoreboard panel draws at full */
float h3_hud_fade_set(float fade)
{
	float was = h3_hud_fade;

	h3_hud_fade = fade;
	return was;
}

/* ---------- private code: where things go */

/* ---------- the helmet's curve (as measured on the 360)

A point of the canvas (0..1 across and down) is a direction between four corner
directions, turned from one to the next along great circles (top row, bottom row,
then top to bottom), and is seen from a point 0.95 behind the sphere's middle:
x = centre.x * scale / (offset_z + centre.z). With HALO_H3_PV1 (the default) the
corners are the measured numbers (+-0.0938208, +-0.078113, 0.99252), the normalisers
0.453206 and 0.544341, the offset -0.95. HALO_H3_PV1=0 keeps what this had before:
corners made from the globals' warp angle x amount (0.0942 rad) pitched by the
canvas's height over its width (0.053 - the aspect-scaled guess the measurement corrects), fitted to
17 points of the HUD at 1280x720. HALO_H3_HUD_WARP=0: flat (the corners where they
are, straight between) */

static struct
{
	boolean made, flat, pv1;
	unsigned long serial;
	float corners[4][3];        /* top left, top right, bottom left, bottom right */
	float offset_z, project[2];
} h3_hud_curve;

static void hud_corner_slerp(float const *a, float const *b, float t, float *out)
{
	float aa = a[0] * a[0] + a[1] * a[1] + a[2] * a[2], bb = b[0] * b[0] + b[1] * b[1] + b[2] * b[2], ab = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
	float c = 2.0f * ab * ab / (aa * bb) - 1.0f, angle, sine, cosine, n[3], length, dot;

	c = c > 1.0f ? 1.0f : c < -1.0f ? -1.0f : c;
	angle = 0.5f * acosf(c) * t;
	n[0] = a[1] * b[2] - a[2] * b[1];
	n[1] = a[2] * b[0] - a[0] * b[2];
	n[2] = a[0] * b[1] - a[1] * b[0];
	length = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
	if (length < 1.0e-9f)
	{
		out[0] = a[0], out[1] = a[1], out[2] = a[2];
		return;
	}
	n[0] /= length, n[1] /= length, n[2] /= length;
	sine = sinf(angle);
	cosine = cosf(angle);
	dot = (1.0f - cosine) * (a[0] * n[0] + a[1] * n[1] + a[2] * n[2]);
	out[0] = cosine * a[0] + dot * n[0] - sine * (a[1] * n[2] - a[2] * n[1]);
	out[1] = cosine * a[1] + dot * n[1] - sine * (a[2] * n[0] - a[0] * n[2]);
	out[2] = cosine * a[2] + dot * n[2] - sine * (a[0] * n[1] - a[1] * n[0]);
}

/* (the mission's objective line is being drawn: its bar and words are not where the helmet's curve would put them.
Measured at 1280x720: flat, 0.925 of the canvas across and 0.8625 down about the view's middle - the bar 568 pixels
wide for the canvas's 616, its middle 172.5 under the view's for the canvas's 200. Fitted to those frames; why this
widget is laid so is not known) */
static boolean h3_hud_objective_line;

#ifdef HALO_CONSOLE_SCREEN_QUAD_RUNS
/* (h3_hud_warp, halo_console_features.h) the points' places kept, and what they were worked out from */
enum { H3_HUD_WARP_KEPT_BITS = 11 };
static struct h3_hud_warp_kept
{
	unsigned int key[2];
	float out[2];
	boolean used;
} h3_hud_warp_kept[1 << H3_HUD_WARP_KEPT_BITS];
static struct h3_hud_warp_inputs
{
	float size[5], corners[4][3], curve[3], basis[9][2];
	boolean odst, odst_curved, flat;
} h3_hud_warp_kept_for;
#endif
/* (a widget of the flat pass is being drawn - its layer CHUD_LAYER_FLAT, the film bar's: Halo 3 draws that layer after the
rest with the curve's amount at none, so its canvas lies straight over the HUD's frame) */
static boolean h3_hud_flat_pass;

static void h3_hud_warp(float x, float y, float *out_x, float *out_y)
{
	float w = h3_hud.view_width, h = h3_hud.resolution[1];
#ifdef HALO_CONSOLE_SCREEN_QUAD_RUNS
	struct h3_hud_warp_inputs now;
	struct h3_hud_warp_kept *kept;
	unsigned int key[2];
#endif
	boolean odst_curved;

	if (h3_hud_objective_line && !h3_hud.odst)
	{
		*out_x = (0.5f * w + (x - 0.5f * w) * 0.925f) * h3_hud.view_scale;
		*out_y = (0.5f * h + (y - 0.5f * h) * 0.8625f) * h3_hud.view_scale;
		return;
	}

	if (h3_hud_objective_line && !h3_hud.odst)
	{
		*out_x = (0.5f * w + (x - 0.5f * w) * 0.925f) * h3_hud.view_scale;
		*out_y = (0.5f * h + (y - 0.5f * h) * 0.8625f) * h3_hud.view_scale;
		return;
	}

	if (!h3_hud_curve.made || h3_hud_curve.serial != h3_hud_load_serial || h3_hud_curve.pv1 != h3_pv1_enabled())
	{
		char const *setting = h3_hud_setting("HALO_H3_HUD_WARP");
		float yaw = h3_hud.warp_angle * h3_hud.warp_amount, pitch = yaw * h3_hud.resolution[1] / h3_hud.resolution[0];
		int k;

		h3_hud_curve.made = TRUE;
		h3_hud_curve.pv1 = h3_pv1_enabled();
		h3_hud_curve.serial = h3_hud_load_serial;
		h3_hud_curve.flat = (setting && !atoi(setting)) || yaw <= 0.0f || yaw > 1.0f;
		for (k = 0; k < 4; k++)
		{
			h3_hud_curve.corners[k][0] = (k & 1 ? 1.0f : -1.0f) * sinf(yaw) * cosf(pitch);
			h3_hud_curve.corners[k][1] = (k & 2 ? -1.0f : 1.0f) * sinf(pitch);
			h3_hud_curve.corners[k][2] = cosf(yaw) * cosf(pitch);
		}
		h3_hud_curve.offset_z = h3_hud.warp_direction;
		if (h3_hud_curve.pv1 && !h3_hud.odst)
		{
			/* (the corner directions and the normalisers as measured) */
			h3_hud_curve.flat = setting && !atoi(setting);
			for (k = 0; k < 4; k++)
			{
				h3_hud_curve.corners[k][0] = (k & 1 ? 1.0f : -1.0f) * 0.0938208f;
				h3_hud_curve.corners[k][1] = (k & 2 ? -1.0f : 1.0f) * 0.078113f;
				h3_hud_curve.corners[k][2] = 0.99252f;
			}
			h3_hud_curve.offset_z = -0.95f;
			h3_hud_curve.project[0] = 0.453206f;
			h3_hud_curve.project[1] = 0.544341f;
		}
		else if (!h3_hud_curve.flat && fabsf(h3_hud_curve.offset_z + h3_hud_curve.corners[1][2]) < 1.0e-4f)
			h3_hud_curve.flat = TRUE;
		if (!h3_hud_curve.flat && !(h3_hud_curve.pv1 && !h3_hud.odst))
		{
			h3_hud_curve.project[0] = (h3_hud_curve.offset_z + h3_hud_curve.corners[1][2]) / h3_hud_curve.corners[1][0];
			h3_hud_curve.project[1] = (h3_hud_curve.offset_z + h3_hud_curve.corners[1][2]) / h3_hud_curve.corners[1][1];
		}
	}
	{
		/* (ODST's curve: HALO_H3_HUD_WARP=0 flat, read here as the curve's own is read when it is made) */
		char const *flat = h3_hud.odst ? h3_hud_setting("HALO_H3_HUD_WARP") : NULL;

		odst_curved = h3_hud.odst && !(flat && !atoi(flat));
	}
#ifdef HALO_CONSOLE_SCREEN_QUAD_RUNS
	/* (a point's place kept: the curve is three turns between corner directions for every corner of every strip of
	every sprite, the same points each frame while the HUD stands still. Kept by the point for as long as everything
	the place is worked out from is the same; a point not kept is worked out as before) */
	memset(&now, 0, sizeof(now));
	now.size[0] = w, now.size[1] = h, now.size[2] = h3_hud.view_scale, now.size[3] = h3_hud.scale[0], now.size[4] = h3_hud.scale[1];
	now.odst = h3_hud.odst, now.odst_curved = odst_curved, now.flat = h3_hud_curve.flat;
	memcpy(now.corners, h3_hud_curve.corners, sizeof(now.corners));
	now.curve[0] = h3_hud_curve.offset_z, now.curve[1] = h3_hud_curve.project[0], now.curve[2] = h3_hud_curve.project[1];
	if (odst_curved)
		memcpy(now.basis, h3_hud.basis, sizeof(now.basis));
	if (memcmp(&now, &h3_hud_warp_kept_for, sizeof(now)))
	{
		h3_hud_warp_kept_for = now;
		memset(h3_hud_warp_kept, 0, sizeof(h3_hud_warp_kept));
	}
	memcpy(&key[0], &x, 4);
	memcpy(&key[1], &y, 4);
	kept = &h3_hud_warp_kept[(unsigned int)((key[0] * 2654435761U) ^ (key[1] * 2246822519U)) >> (32 - H3_HUD_WARP_KEPT_BITS)];
	if (kept->used && kept->key[0] == key[0] && kept->key[1] == key[1])
	{
		*out_x = kept->out[0];
		*out_y = kept->out[1];
		return;
	}
#endif
	if (odst_curved)
	{
		/* (ODST's HUD transform, INFERRED - not measured: the canvas's point, -1..1 across and down, a
		biquadratic of the globals' nine basis pairs - x2y2, x2y, x2, xy2, xy,
		x, y2, y, 1 -, then the safe frame's share of the view about its middle) */
		float nx = 2.0f * x / w - 1.0f, ny = 2.0f * y / h - 1.0f, xx = nx * nx, yy = ny * ny, o[2];
		int k;

		for (k = 0; k < 2; k++)
		{
			o[k] = h3_hud.basis[0][k] * xx * yy + h3_hud.basis[1][k] * xx * ny + h3_hud.basis[2][k] * xx + h3_hud.basis[3][k] * nx * yy +
				h3_hud.basis[4][k] * nx * ny + h3_hud.basis[5][k] * nx + h3_hud.basis[6][k] * yy + h3_hud.basis[7][k] * ny + h3_hud.basis[8][k];
		}
		x = 0.5f * w + 0.5f * w * h3_hud.scale[0] * o[0];
		y = 0.5f * h + 0.5f * h * h3_hud.scale[1] * o[1];
	}
	else if (h3_hud_curve.flat || h3_hud_flat_pass)
	{
		x = 0.5f * w + (x - 0.5f * w) * h3_hud.scale[0];
		y = 0.5f * h + (y - 0.5f * h) * h3_hud.scale[1];
	}
	else
	{
		float top[3], bottom[3], centre[3], length, denominator;

		hud_corner_slerp(h3_hud_curve.corners[0], h3_hud_curve.corners[1], x / w, top);
		hud_corner_slerp(h3_hud_curve.corners[2], h3_hud_curve.corners[3], x / w, bottom);
		hud_corner_slerp(top, bottom, y / h, centre);
		length = sqrtf(centre[0] * centre[0] + centre[1] * centre[1] + centre[2] * centre[2]);
		denominator = h3_hud_curve.offset_z + centre[2] / length;
		if (fabsf(denominator) < 1.0e-5f)
			denominator = 1.0e-5f;
		x = 0.5f * w + 0.5f * w * h3_hud.scale[0] * (centre[0] / length) * h3_hud_curve.project[0] / denominator;
		y = 0.5f * h - 0.5f * h * h3_hud.scale[1] * (centre[1] / length) * h3_hud_curve.project[1] / denominator;
	}
	*out_x = x * h3_hud.view_scale;
	*out_y = y * h3_hud.view_scale;
#ifdef HALO_CONSOLE_SCREEN_QUAD_RUNS
	kept->used = TRUE;
	kept->key[0] = key[0], kept->key[1] = key[1];
	kept->out[0] = *out_x, kept->out[1] = *out_y;
#endif
}

/* an anchor's point on the canvas: its corners, edges and middle, the
grenades' along the top from its left corner (the globals' spacing) */
static float h3_hud_scores[3];

/* (a score's width past a lone digit's, in canvas units: Halo 3's HUD-numbers font, each pen step the glyph's advance
and 1.3 units more, as number_draw places it; 0 without the font) */
static float score_extra_width(float score)
{
	struct h3_font_glyph glyph;
	char text[16];
	float width = 0.0f;
	long k;

	if (!h3_font_ready() || !h3_font_glyph(6, L'0', &glyph))
		return 0.0f;
	width = -((float)glyph.advance + 1.3f);
	snprintf(text, sizeof(text), "%ld", (long)floorf(score + 0.5f));
	for (k = 0; text[k]; k++)
	{
		if (!h3_font_glyph(6, (wchar_t)(unsigned char)text[k], &glyph))
			return 0.0f;
		width += (float)glyph.advance + 1.3f;
	}
	return width;
}

static boolean anchor_point(short anchor, float *x, float *y)
{
	float w = h3_hud.view_width, h = h3_hud.resolution[1];

	switch (anchor)
	{
	case CHUD_ANCHOR_TOP_LEFT: *x = 0.0f, *y = 0.0f; break;
	case CHUD_ANCHOR_TOP_RIGHT: *x = w, *y = 0.0f; break;
	case CHUD_ANCHOR_BOTTOM_RIGHT: *x = w, *y = h; break;
	case CHUD_ANCHOR_BOTTOM_LEFT: *x = 0.0f, *y = h; break;
	case CHUD_ANCHOR_CENTER:
		/* (the crosshair's point: under the middle by Halo 3's lowered
		reticle where the view has it - field_of_view.c -, the canvas's point
		whose place through the curve is that far down) */
		*x = 0.5f * w, *y = 0.5f * h;
		if (h3_hud.reticle_drop > 0.0f)
		{
			float low = 0.5f * h, high = 0.5f * h + 2.0f * h3_hud.reticle_drop, ox, oy;
			int k;

			for (k = 0; k < 20; k++)
			{
				float middle = 0.5f * (low + high);

				h3_hud_warp(0.5f * w, middle, &ox, &oy);
				if (oy / h3_hud.view_scale < 0.5f * h + h3_hud.reticle_drop)
					low = middle;
				else
					high = middle;
			}
			*y = 0.5f * (low + high);
			if (h3_hud_setting("HALO_H3_HUD_LOG"))
			{
				static int logged;

				if (logged++ < 3)
				{
					h3_hud_warp(0.5f * w, *y, &ox, &oy);
					platform_log("h3 hud: the crosshair's point: drop %.2f, canvas y %.2f -> view %.2f %.2f (view scale %.3f, canvas %.0f x %.0f)",
						h3_hud.reticle_drop, *y, ox, oy, h3_hud.view_scale, w, h);
				}
			}
		}
		break;
	case CHUD_ANCHOR_MIDDLE: *x = 0.5f * w, *y = 0.5f * h; break;
	/* (the flat pass's anchor, the film bar's: where the curved canvas's top middle lies between its top left and bottom
	right corners on the screen, as a share of the flat canvas - Halo 3 works it out from the curve before it draws
	the flat layer, so a flat widget hangs under the curved HUD's top middle) */
	case CHUD_ANCHOR_CURVATURE:
	{
		boolean flat = h3_hud_flat_pass, line = h3_hud_objective_line;
		float corner[2], far_corner[2], top[2];

		h3_hud_flat_pass = h3_hud_objective_line = FALSE;
		h3_hud_warp(0.0f, 0.0f, &corner[0], &corner[1]);
		h3_hud_warp(w, h, &far_corner[0], &far_corner[1]);
		h3_hud_warp(0.5f * w, 0.0f, &top[0], &top[1]);
		h3_hud_flat_pass = flat;
		h3_hud_objective_line = line;
		*x = far_corner[0] - corner[0] > 1.0e-3f ? w * (top[0] - corner[0]) / (far_corner[0] - corner[0]) : 0.5f * w;
		*y = far_corner[1] - corner[1] > 1.0e-3f ? h * (top[1] - corner[1]) / (far_corner[1] - corner[1]) : 0.0f;
		break;
	}
	case CHUD_ANCHOR_TOP_EDGE: *x = 0.5f * w, *y = 0.0f; break;
	case CHUD_ANCHOR_BOTTOM_EDGE: *x = 0.5f * w, *y = h; break;
	/* (the equipment's point: the grenades' row, its x not in the globals
	read - fitted to the tag test's bubble shield icon at 1280x720: its left
	edge 14 px right of the frag grenade's frame, its middle 60 px under
	the frame's top) */
	case CHUD_ANCHOR_EQUIPMENT: *x = 37.0f, *y = 0.0f; break;
	/* (the scoreboard's places - S.B. Friendly 10, S.B. Enemy 11 -: score_meter_draw's two bars' right
	ends, the friendly over the enemy. Forge's budget bar hangs from the friendly's) */
	/* (ODST Firefight's score display: 31 its top bar's, 32..35 the players' bars' - each bar right-justified at its point, its
	emblem 160 to the left. STAND-IN: the canvas's top right corner for all five, the bars' own offsets under it - which
	anchor is where in ODST is not read; solo shows the first bar alone) */
	case 31: case 32: case 33: case 34: case 35:
		if (!h3_hud.odst || h3_hud.survival_definition == NONE)
			return FALSE;
		*x = w, *y = 0.0f;
		break;
	/* (29, 30: the score display's markers beside its friendly and enemy bars, at their points) */
	case 29: case 30:
		if (!h3_hud_score_display_drawn)
			return FALSE;
		anchor = (short)(anchor - 19);
		/* (the marker keeps its place beside its side's score, which ends at a fixed point and grows to the left: it
		moves left by the score's width past one digit's - "-1" one minus sign's step, "-10" a minus and a digit's) */
		if (anchor_point(anchor, x, y))
		{
			*x -= score_extra_width(h3_hud_scores[anchor == 10 ? 0 : 1]);
			return TRUE;
		}
		return FALSE;
	case 10: case 11:
		if (h3_hud_score_display_drawn)
		{
			/* (Halo 3's score display, ui\chud\scoreboard: its bars' right ends - the friendly's on top, the
			enemy's a spacing under it. Fitted to the 360's frames: the friendly bar's corner at the canvas's
			right edge + 8, 21 over its bottom; the spacing is the HUD globals' 26 in the interface's units) */
			*x = w + 8.0f, *y = h - 21.0f + (anchor == 11 ? 26.0f * 1280.0f / 1152.0f : 0.0f);
			break;
		}
		*x = w - 30.0f, *y = h - 40.0f - (anchor == 10 ? 2.0f * 14.0f + 4.0f : 14.0f);
		break;
	default:
		if (anchor >= CHUD_ANCHOR_GRENADE_A && anchor <= CHUD_ANCHOR_GRENADE_D)
		{
			*x = h3_hud.grenade_spacing * (float)(anchor - CHUD_ANCHOR_GRENADE_A);
			*y = 0.0f;
			/* (ODST's globals also hold a "grenade anchor position", 30 -38: the
			tag test's frame has the grenades where the canvas's corner alone
			puts them - within 2 pixels -, so it is not added) */
			break;
		}
		return FALSE;
	}
	return TRUE;
}

/* an item's point (its placement's, on its widget's) and scale */
static boolean item_point(struct chud_widget const *w, struct chud_item const *item, float *x, float *y, float scale[2])
{
	float px = 0.0f, py = 0.0f, sx = 1.0f, sy = 1.0f;
	short anchor = item->placement.present ? item->placement.anchor : CHUD_ANCHOR_PARENT;

	if (anchor == CHUD_ANCHOR_PARENT)
	{
		if (!w->placement.present || !anchor_point(w->placement.anchor, &px, &py))
			return FALSE;
		px += w->placement.offset[0];
		py += w->placement.offset[1];
		sx = w->placement.scale[0];
		sy = w->placement.scale[1];
	}
	else if (!anchor_point(anchor, &px, &py))
		return FALSE;
	*x = px + item->placement.offset[0] * sx;
	*y = py + item->placement.offset[1] * sy;
	scale[0] = sx * (item->placement.present ? item->placement.scale[0] : 1.0f);
	scale[1] = sy * (item->placement.present ? item->placement.scale[1] : 1.0f);
	return TRUE;
}

/* ---------- private code: the shaders */

/* (the score display's inputs: the friendly and the enemy score, the score to win) */
static float input_value(short input, struct chud_values const *values)
{
	switch (input)
	{
	case CHUD_INPUT_ONE: return 1.0f;
	case CHUD_INPUT_BODY: return h3_hud.odst ? 255.0f * values->body : 0.0f;
	case CHUD_INPUT_CAMERA_YAW: return h3_hud.odst ? values->camera_yaw : 0.0f;
	case CHUD_INPUT_SHIELD: return 255.0f * values->shield;
	case CHUD_INPUT_SHIELD_PREVIOUS: return 255.0f * values->shield_previous;
	case CHUD_INPUT_CLIP: return values->clip;
	case CHUD_INPUT_TOTAL: return values->total;
	case CHUD_INPUT_HEAT: return 255.0f * values->heat;
	case CHUD_INPUT_BATTERY: return 100.0f * values->battery;
	case CHUD_INPUT_AUTOAIM: return values->autoaim;
	/* (a pickup's number - the count's twin that swells and fades -: what the pickup gave) */
	case CHUD_INPUT_PICKUP: return h3_hud_anims_enabled() ? (float)h3_hud_anims_gained(values->grenade) : 0.0f;
	case CHUD_INPUT_GRENADE_COUNT: return values->grenade != NONE ? (float)values->grenade_counts[values->grenade] : 0.0f;
	case CHUD_INPUT_BUDGET_FRACTION: return 255.0f * values->budget_fraction;
	case CHUD_INPUT_BUDGET_LEFT: return values->budget_left;
	case CHUD_INPUT_FILM_DURATION: return values->film_duration;
	case CHUD_INPUT_FILM_POSITION: return values->film_position;
	case CHUD_INPUT_FILM_PROGRESS: return values->film_progress;
	case CHUD_INPUT_FILM_BUFFERED: return values->film_buffered;
	case CHUD_INPUT_FILM_RATE: return values->film_rate;
	case CHUD_INPUT_SCORE_FRIENDLY: return h3_hud_scores[0];
	case CHUD_INPUT_SCORE_ENEMY: return h3_hud_scores[1];
	case CHUD_INPUT_SCORE_MAXIMUM: return h3_hud_scores[2];
	default: break;
	}
	/* (ODST Firefight's, h3_survival.c: the score, the set from 1, the lives) */
	if (h3_hud.odst && h3_survival_state()->on)
	{
		struct h3_survival_state const *survival = h3_survival_state();

		switch (input)
		{
		case CHUD_INPUT_ODST_SURVIVAL_SCORE_1: return (float)survival->score;
		case CHUD_INPUT_ODST_SURVIVAL_SET: return (float)(survival->set < 0 ? 1 : survival->set + 1);
		case CHUD_INPUT_ODST_SURVIVAL_LIVES: return (float)(survival->lives < 0 ? 0 : survival->lives);
		case CHUD_INPUT_ODST_SURVIVAL_ROUND:
			return survival->round >= 0 && survival->rounds_per_set > 1 ? (float)survival->round / (float)(survival->rounds_per_set - 1) : 0.0f;
		case CHUD_INPUT_ODST_SURVIVAL_WAVE:
			return survival->wave >= 0 && survival->waves_per_round > 1 ? (float)survival->wave / (float)(survival->waves_per_round - 1) : 0.0f;
		case CHUD_INPUT_ODST_SURVIVAL_MULTIPLIER: return h3_survival_score_scale();
		case CHUD_INPUT_ODST_SURVIVAL_SKULLS: return h3_survival_skull_bonus();
		case CHUD_INPUT_ODST_SURVIVAL_BONUS_TIME: return (float)h3_survival_bonus_ticks_left() / 30.0f;
		case CHUD_INPUT_ODST_SURVIVAL_BONUS_SCORE: return (float)(survival->bonus_timer_since != NONE ? survival->score - survival->bonus_score_start : 0);
		default: break;
		}
	}
	return 0.0f;
}

/* an input as a share of its whole (0..1): what an animation driven by it is
played at */
static float input_fraction(short input, struct chud_values const *values)
{
	float value = input_value(input, values);

	switch (input)
	{
	case CHUD_INPUT_SHIELD:
	case CHUD_INPUT_SHIELD_PREVIOUS:
	case CHUD_INPUT_BODY:
	case CHUD_INPUT_HEAT:
	case CHUD_INPUT_BUDGET_FRACTION: value /= 255.0f; break;
	case CHUD_INPUT_BATTERY: value /= 100.0f; break;
	default: break;
	}
	return PIN(value, 0.0f, 1.0f);
}

static float output_scalar(struct chud_render const *render, int k, struct chud_values const *values)
{
	short which = render->output_scalar[k];

	if (which == 0)
		return input_value(render->input, values);
	if (which == 1)
		return input_value(render->range_input, values);
	if (which >= 2 && which <= 5)
		return render->local_scalar[which - 2];
	/* (6: the widget's animations' flash) */
	if (which == 6)
		return values->flash;
	return 0.0f;
}

/* (the score display's two sides' colours: its meters' output colours 6 and 7) */
static float h3_hud_score_colors[2][3] = { { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } };

static float const *output_color(struct chud_render const *render, int k)
{
	static float const white[3] = { 1.0f, 1.0f, 1.0f };
	short which = render->output_color[k];

	if (which == 6 || which == 7)
		return h3_hud_score_colors[which - 6];
	if (which >= 0 && which <= 3)
		return render->local_color[which];
	if (which >= 14 && which < 14 + 28)
		return h3_hud.colors[which - 14];
	return white;
}

static boolean h3_hud_gamma(void)
{
	static int on = -1;

	if (on < 0)
		on = !(h3_hud_setting("HALO_H3_HUD_GAMMA") && !atoi(h3_hud_setting("HALO_H3_HUD_GAMMA")));
	return on;
}

/* (as measured on the 360: a HUD colour c is stored 32 x c, linearly, in the 10-bit float target (3-bit exponent, bias 3, 7-bit
mantissa, below 0.25 without the hidden bit; 1 and over clip at code 1023); the screen shows its 10 bits as a plain
0..1023 number through the game's display ramp, the same as the level's picture (h3_frame_display_ramp, at the player's
brightness setting). So c reaches the screen as ramp(code(32 c)): at the default 1 -> 1.0, 0.5 -> 0.701, 0.25 -> 0.491,
0.125 -> 0.344. HALO_H3_PV1=0: the square root, as before. ODST: the square root too - this was measured on Halo 3 only) */
static float hud_encode(float c)
{
	if (!h3_pv1_enabled() || h3_hud.odst)
		return sqrtf(c > 0.0f ? c : 0.0f);
	/* (code 1023, the top - 32 c from 31.875 -: white is 255 on the 360's screen, not 254) */
	if (c >= 31.875f / 32.0f)
		return 1.0f;
	return h3_frame_display_ramp(c);
}

/* (what the encoded colours depend on besides the colour: the ramp's exponent - the brightness setting - and its
BT.709 re-encode) */
static float hud_ramp_key(void)
{
	return h3_frame_ramp_exponent() * (h3_frame_ramp_bt709() ? -1.0f : 1.0f);
}

/* (the 360's sprites blend in the stored space. STAND-IN, see the header: the sprite's colour x its alpha is
encoded, and drawn src x 1 + dst x (1 - alpha); over black that is what the 360 shows. Halo 3 with HALO_H3_PV1 and the gamma on) */
static boolean hud_premultiplied(void)
{
	return h3_hud_gamma() && h3_pv1_enabled() && !h3_hud.odst;
}

/* (the 360 blends the HUD in its own x32 target and shows target and scene through its ramp together (PV-1); this
engine draws each sprite on the finished, already encoded picture. Over a dark scene that gives the same; over a bright
one a stored-space blend lets more of the scene through in some channels and less in others than an alpha blend of the
encoded values does - a dim blue sprite over the sand stays bluer and darker on the 360, ours went pale. So: for a texel
of encoded colour e (hud_encode of colour x alpha) and alpha a, what the 360 shows over a scene value d is
encode(decode(e) + decode(d) (1 - a)) - decode the inverse of hud_encode. Its line through d = 0 fitted over d 0..1 (least
squares) is e + m d; m per channel is drawn as a multiply of the scene, then the sprite over it as before. Measured check (tracker disc body
over sand 247 213 153, HUD colour and alpha as ours): 162 161 146 by the formula, 161 160 147 on the 360's frame - our
alpha blend gave 135 168 169. HALO_H3_HUD_BLEND=0: the alpha blend as before) */
static boolean hud_through_enabled(void)
{
	static int on = -1;

	if (on < 0)
		on = !(h3_hud_setting("HALO_H3_HUD_BLEND") && !atoi(h3_hud_setting("HALO_H3_HUD_BLEND")));
	return on;
}

/* (decode: the colour c, 0..1, whose hud_encode is e) */
static float hud_decode(float e)
{
	float low = 0.0f, high = 1.0f;
	int k;

	if (e <= 0.0f)
		return 0.0f;
	if (e >= 1.0f)
		return 1.0f;
	for (k = 0; k < 24; k++)
	{
		float middle = 0.5f * (low + high);

		if (hud_encode(middle) < e)
			low = middle;
		else
			high = middle;
	}
	return 0.5f * (low + high);
}

#define HUD_THROUGH_STEPS 32
#define HUD_THROUGH_SAMPLES 24

/* the share m of the scene that shows through a texel of encoded colour e and alpha a (see above) */
static float hud_through(float e, float a)
{
	static float table[HUD_THROUGH_STEPS + 1][HUD_THROUGH_STEPS + 1];
	static boolean made;
	static int made_pv1 = -1;
	static float made_ramp;
	float fe, fa, m0, m1;
	int ie, ia;

	if (!made || made_pv1 != (int)h3_pv1_enabled() || made_ramp != hud_ramp_key())
	{
		float scene[HUD_THROUGH_SAMPLES + 1], sum_dd = 0.0f;
		int i, j, k;

		for (k = 0; k <= HUD_THROUGH_SAMPLES; k++)
		{
			float d = (float)k / (float)HUD_THROUGH_SAMPLES;

			scene[k] = hud_decode(d);
			sum_dd += d * d;
		}
		for (i = 0; i <= HUD_THROUGH_STEPS; i++)
		{
			float alpha = (float)i / (float)HUD_THROUGH_STEPS;

			for (j = 0; j <= HUD_THROUGH_STEPS; j++)
			{
				float encoded = (float)j / (float)HUD_THROUGH_STEPS, stored = hud_decode(encoded), sum = 0.0f, m;

				for (k = 1; k <= HUD_THROUGH_SAMPLES; k++)
				{
					float d = (float)k / (float)HUD_THROUGH_SAMPLES;

					sum += d * (hud_encode(stored + scene[k] * (1.0f - alpha)) - encoded);
				}
				m = sum / sum_dd;
				table[i][j] = m < 0.0f ? 0.0f : m > 1.0f ? 1.0f : m;
			}
		}
		made = TRUE;
		made_pv1 = (int)h3_pv1_enabled();
		made_ramp = hud_ramp_key();
	}
	e = e < 0.0f ? 0.0f : e > 1.0f ? 1.0f : e;
	a = a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a;
	fe = e * (float)HUD_THROUGH_STEPS;
	fa = a * (float)HUD_THROUGH_STEPS;
	ie = (int)fe > HUD_THROUGH_STEPS - 1 ? HUD_THROUGH_STEPS - 1 : (int)fe;
	ia = (int)fa > HUD_THROUGH_STEPS - 1 ? HUD_THROUGH_STEPS - 1 : (int)fa;
	fe -= (float)ie;
	fa -= (float)ia;
	m0 = table[ia][ie] + (table[ia][ie + 1] - table[ia][ie]) * fe;
	m1 = table[ia + 1][ie] + (table[ia + 1][ie + 1] - table[ia + 1][ie]) * fe;
	return m0 + (m1 - m0) * fa;
}

/* a quad's vertex colour: white at this alpha; premultiplied, the alpha in every channel (a fade of the whole sprite
scales its encoded colour too - INFERRED: the 360 fades the stored value, so ramp(code(32 c a f)), not f x ramp(..)) */
static pixel32 hud_vertex_color(float alpha, boolean premultiplied)
{
	pixel32 a = (pixel32)(255.0f * (alpha < 0.0f ? 0.0f : alpha > 1.0f ? 1.0f : alpha) + 0.5f);

	return premultiplied ? (a << 24) | (a << 16) | (a << 8) | a : (a << 24) | 0xFFFFFFUL;
}

/* a texel through the item's shader (as measured on the 360 where it was, INFERRED where a case says so): t the sprite's
RGBA (0..1), u its place across the sprite; out its colour and alpha (premultiplied: not encoded - item_bake encodes) */
static void shade(struct chud_render const *render, float const scalar[6], float const *t, float u, float out[4])
{
	float const *a = output_color(render, 0), *b = output_color(render, 1), *c = output_color(render, 2), *d = output_color(render, 3);
	int k;

	switch (render->shader)
	{
	case CHUD_SHADER_METER:
		/* (blue the texel's meter value - a round's number; filled
		when the amount >= it: the primary and secondary colours by green, else the
		empty colour at t.a x the empty alpha scalar (D here). INFERRED: the filled
		part's alpha t.a x scalar C - no filled alpha was measured) */
		if (255.0f * t[2] - scalar[0] < 0.5f)
		{
			for (k = 0; k < 3; k++)
				out[k] = a[k] * t[1] + b[k] * (1.0f - t[1]);
			out[3] = t[3] * scalar[2];
		}
		else
		{
			for (k = 0; k < 3; k++)
				out[k] = c[k];
			out[3] = t[3] * scalar[3];
		}
		/* (a meter whose second scalar is its animations' flash: the bullets, the red glow behind a weapon's panel, the
		shield bar's bleed. The flash brings the empty part to the fourth colour, the flash colour, and from the empty
		alpha to full - the spent rounds flash solid red while the rounds left stay blue. A sprite whose empty colour
		is already its flash colour - a glow that is a flash and nothing else - keeps its empty alpha: the original's
		glow is faint) */
		if (render->output_scalar[1] == 6 && scalar[1] > 0.0f && !(255.0f * t[2] - scalar[0] < 0.5f) &&
			render->output_color[2] != render->output_color[3])
		{
			float flash = scalar[1] > 1.0f ? 1.0f : scalar[1];

			for (k = 0; k < 3; k++)
				out[k] += (d[k] - out[k]) * flash;
			out[3] = t[3] * (scalar[3] + (1.0f - scalar[3]) * flash);
		}
		break;
	case CHUD_SHADER_METER_SHIELD:
	{
		/* (measured, colour only: the meter's value across the sprite; up to the
		amount the primary and secondary colours, from there to the amount it
		had - the damage just taken - the flash colour coming in over a quarter
		of the gap, past that the empty colour D.
		INFERRED (the measurement did not separate alpha): both alpha formulas below,
		the empty part's second colour E and its blend by scalar E (flash_amount)) */
		float const *e = output_color(render, 4);
		float value = 255.0f * u, regular = scalar[0], previous = scalar[1], radius = 0.25f * (previous - regular);
		float flash = 0.0f, flash_amount = scalar[4];

		if (value > regular)
			flash = radius > 0.0f && value < regular + radius ? (value - regular) / radius : 1.0f;
		if (value <= previous)
		{
			for (k = 0; k < 3; k++)
				out[k] = (a[k] * (1.0f - t[1]) + b[k] * t[1]) * (1.0f - flash) + c[k] * flash;
			out[3] = t[3] * (1.0f - flash) + t[3] * scalar[2] * flash;
		}
		else
		{
			for (k = 0; k < 3; k++)
				out[k] = d[k] * (1.0f - flash_amount) + e[k] * flash_amount;
			out[3] = t[3] * ((1.0f - flash_amount) * scalar[3] + flash_amount);
		}
		break;
	}
	case CHUD_SHADER_METER_GRADIENT:
	{
		/* (INFERRED, no rule yet: the value across the sprite to scalar E, the
		meter's most; a gradient of scalar B's width up to the amount in the
		gradient colour, the empty colour past it) */
		float most = scalar[4] > 0.0f ? scalar[4] : 255.0f, value = most * u, edge = scalar[0], width = scalar[1];
		float low = edge - width, high = edge, blend = 0.25f * width, flash = 0.0f;

		if (most - edge < blend)
			low += blend - (most - edge), high += blend - (most - edge);
		if (value > low)
			flash = value <= high && high > low ? (value - low) / (high - low) : 1.0f;
		flash = flash * flash * flash * flash;
		if (value <= edge)
		{
			for (k = 0; k < 3; k++)
				out[k] = a[k] * (1.0f - t[1]) + b[k] * t[1] + c[k] * flash;
			out[3] = t[3] * (1.0f - flash) + t[3] * scalar[2] * flash;
		}
		else
		{
			for (k = 0; k < 3; k++)
				out[k] = d[k];
			out[3] = t[3] * scalar[3];
		}
		break;
	}
	case CHUD_SHADER_METER_DOUBLE_GRADIENT:
		/* (the film bar's meter in the Xbox 360's files: two amounts, shares of the sprite's width - scalar F the share
		played, scalar B the film's progress. STAND-IN, to measure on an Xbox 360: drawn as MCC's files draw the same bar
		with their gradient meter - the played share in the primary colour at the sprite's alpha, the rest clear; what the
		second amount, the second colour (red) and scalars A, C, D and E (300, 300, 0.4, 0.6) do is not known) */
		for (k = 0; k < 3; k++)
			out[k] = a[k];
		out[3] = u <= scalar[5] ? t[3] : 0.0f;
		break;
	case CHUD_SHADER_METER_SINGLE:
		/* (Forge's budget meter: its value - the first scalar, the input: the money's share spent -
		across the sprite, as Halo 3's own budget meter shows (MCC's Halo 3 Forge, public
		pictures: an opaque bar in the primary colour, the spent share at its left lightened towards
		white): the whole sprite in the primary colour at its own alpha, the spent part lightened.
		INFERRED, no rule measured yet - to measure on an Xbox 360) */
		/* (the score display's, ui\chud\scoreboard: the score - the first scalar - against the score to win
		- the second - across the sprite: the share scored in the side's colour, the rest a faint wash of it, as
		the 360's meter at 0 shows. STAND-IN: the scored part's look is not measured) */
		if (h3_hud_score_display_drawn)
		{
			for (k = 0; k < 3; k++)
				out[k] = a[k];
			out[3] = scalar[1] > 0.0f && u * scalar[1] < scalar[0] ? t[3] : 0.3f * t[3];
		}
		else if (255.0f * u <= scalar[0])
		{
			for (k = 0; k < 3; k++)
				out[k] = 0.45f * a[k] + 0.55f;
			out[3] = t[3];
		}
		else
		{
			for (k = 0; k < 3; k++)
				out[k] = a[k];
			out[3] = t[3];
		}
		break;
	case CHUD_SHADER_CROSSHAIR:
		/* (the neutral colour, else the friendly one - which state value picks which is INFERRED: the
		hostile at 1, the friendly at -1; the measurement did not hit the hostile pattern) */
		a = scalar[0] >= 1.0f ? b : scalar[0] <= -1.0f ? c : a;
		for (k = 0; k < 3; k++)
			out[k] = a[k];
		out[3] = t[3];
		break;
	default:
		/* (measured on Simple and Really Simple: the primary and secondary colours by green,
		the highlight colour by blue. INFERRED: the same for every other shader type that lands here) */
		for (k = 0; k < 3; k++)
			out[k] = a[k] * t[1] + b[k] * (1.0f - t[1]) + c[k] * t[2];
		out[3] = t[3];
		break;
	}
	for (k = 0; k < 4; k++)
		out[k] = out[k] < 0.0f ? 0.0f : out[k] > 1.0f ? 1.0f : out[k];
	/* (the colour is stored 32 x c and shown through the output ramp, hud_encode; before it was the square root
	into the gamma 2 frame. HALO_H3_HUD_GAMMA=0: as it is) */
	if (h3_hud_gamma() && !hud_premultiplied())
	{
		for (k = 0; k < 3; k++)
			out[k] = hud_encode(out[k]);
	}
}

/* (item_bake) how many items were asked for, ever: an item's stamp */
static unsigned long item_bakes;

/* a console with no room for an item's texture (the Vita's memory window: each weapon's icon, ammunition and crosshair
are textures of their own, kept once made): the textures of the items not asked for in the last frames - other
weapons' - are let go, to be made again when they are next on screen. How many items lost theirs */
static long items_let_go(struct chud_item const *keep)
{
	enum { STALE_BAKES = 1024 };
	long i, count = 0;

	for (i = 0; i < h3_hud.item_count; i++)
	{
		struct chud_item *item = &h3_hud.items[i];
		boolean had = item->texture != NULL || item->through != NULL;
		int k;

		if (item == keep || item_bakes - item->asked < STALE_BAKES)
			continue;
		texture_free(item->texture);
		texture_free(item->through);
		item->texture = NULL;
		item->through = NULL;
		item->made = FALSE;
		for (k = 0; k < CHUD_MADE_BEFORE; k++)
		{
			had = had || item->made_before[k].texture != NULL;
			texture_free(item->made_before[k].texture);
			texture_free(item->made_before[k].through);
			memset(&item->made_before[k], 0, sizeof(item->made_before[k]));
		}
		count += had ? 1 : 0;
	}
	if (count)
		platform_log("h3 hud: no room for a texture: %ld items' textures not on screen let go", count);
	return count;
}

/* an item's texture made for these values at this size on the view (pixels):
each texel of it the mean of the sprite's texels under it, shaded */
static boolean item_bake(struct chud_item *item, struct chud_values const *values, long width, long height)
{
	float scalar[6], key[4];
	long tw = 4, th = 4, x, y;
	int k;
	boolean premultiplied = hud_premultiplied(), through;
	boolean dynamic = item->render.shader == CHUD_SHADER_METER || item->render.shader == CHUD_SHADER_METER_SHIELD ||
		item->render.shader == CHUD_SHADER_METER_SINGLE || item->render.shader == CHUD_SHADER_METER_DOUBLE_GRADIENT ||
		item->render.shader == CHUD_SHADER_METER_GRADIENT || item->render.shader == CHUD_SHADER_CROSSHAIR;
	/* (a meter that counts to less than 255 - the film bar's, to 1: MCC's gradient meter by its most, the 360's by its
	two shares - is made again by the texel of its width, not by the whole number) */
	boolean shares = item->render.shader == CHUD_SHADER_METER_DOUBLE_GRADIENT;
	float step = 1.0f;

	if (!item->crop || width < 1 || height < 1)
		return FALSE;
	item->asked = ++item_bakes;
	if (width > (item->slides ? 2048 : 1024))
		width = item->slides ? 2048 : 1024;
	if (height > 1024)
		height = 1024;
	for (k = 0; k < 6; k++)
		scalar[k] = output_scalar(&item->render, k, values);
	/* (what the texture depends on: a meter's amounts, by the 255th) */
	/* (a scalar that is the animations' flash is kept as it comes: definition_draw gives it by the sixteenth) */
	if (shares)
		step = 1.0f / (float)width;
	else if (item->render.shader == CHUD_SHADER_METER_GRADIENT && scalar[4] > 0.0f && scalar[4] < 255.0f)
		step = scalar[4] / (float)width;
	key[0] = dynamic ? (item->render.output_scalar[0] == 6 ? scalar[0] : step * floorf(scalar[shares ? 5 : 0] / step + 0.5f)) : 0.0f;
	key[1] = dynamic ? (item->render.output_scalar[1] == 6 ? scalar[1] : step * floorf(scalar[1] / step + 0.5f)) : 0.0f;
	key[2] = dynamic ? floorf(scalar[4] * 16.0f + 0.5f) : 0.0f;
	key[3] = dynamic ? values->flash : 0.0f;
	/* (the display ramp changed - the brightness setting -: every texture of the item made again, none made before
	drawn) */
	if (item->made_ramp != hud_ramp_key())
	{
		item->made = FALSE;
		for (k = 0; k < CHUD_MADE_BEFORE; k++)
			item->made_before[k].width = -1;
		item->made_ramp = hud_ramp_key();
	}
	if (item->made && item->made_width == width && item->made_height == height && !memcmp(key, item->made_key, sizeof(key)) &&
		item->premultiplied == premultiplied)
		return item->texture != NULL;
	/* (shaded by an animation's flash: a texture made before for these values is drawn again, and the one made last
	kept for later in the place of the one longest unused) */
	if (dynamic && (item->render.output_scalar[0] == 6 || item->render.output_scalar[1] == 6 || item->render.output_scalar[4] == 6))
	{
		static unsigned long uses;
		int found = -1, spare = 0;

		for (k = 0; k < CHUD_MADE_BEFORE; k++)
		{
			if (item->made_before[k].texture && item->made_before[k].width == width && item->made_before[k].height == height &&
				!memcmp(key, item->made_before[k].key, sizeof(key)) && item->made_before[k].premultiplied == premultiplied)
			{
				found = k;
			}
			if (item->made_before[k].used < item->made_before[spare].used)
				spare = k;
		}
		if (found >= 0)
			spare = found;
		if (found >= 0 || (item->made && item->texture))
		{
			struct bitmap_data *texture = item->made_before[spare].texture, *through = item->made_before[spare].through;
			long w = item->made_before[spare].width, h = item->made_before[spare].height;
			long t_w = item->made_before[spare].texture_width, t_h = item->made_before[spare].texture_height;
			boolean was_premultiplied = item->made_before[spare].premultiplied;
			float was_key[4];

			memcpy(was_key, item->made_before[spare].key, sizeof(was_key));
			item->made_before[spare].texture = item->made ? item->texture : NULL;
			item->made_before[spare].through = item->made ? item->through : NULL;
			item->made_before[spare].width = item->made_width;
			item->made_before[spare].height = item->made_height;
			item->made_before[spare].texture_width = item->texture_width;
			item->made_before[spare].texture_height = item->texture_height;
			memcpy(item->made_before[spare].key, item->made_key, sizeof(item->made_key));
			item->made_before[spare].premultiplied = item->premultiplied;
			item->made_before[spare].used = ++uses;
			if (!item->made && item->texture)
				texture_free(item->texture);
			if (!item->made && item->through)
				texture_free(item->through);
			if (found >= 0)
			{
				item->texture = texture;
				item->through = through;
				item->made = TRUE;
				item->made_width = w;
				item->made_height = h;
				item->texture_width = t_w;
				item->texture_height = t_h;
				memcpy(item->made_key, was_key, sizeof(item->made_key));
				item->premultiplied = was_premultiplied;
				return TRUE;
			}
			/* (the one let go to make room: of the size the item's texels are, it is written again below rather than
			freed and a new one made - a flashing meter let one go and made one with every frame) */
			if (texture && item->texels && t_w == item->texture_width && t_h == item->texture_height)
			{
				item->texture = texture;
				item->through = through;
			}
			else
			{
				texture_free(texture);
				texture_free(through);
				item->texture = NULL;
				item->through = NULL;
			}
			item->made = FALSE;
		}
	}
	scalar[shares ? 5 : 0] = dynamic ? key[0] : scalar[shares ? 5 : 0];
	scalar[1] = dynamic ? key[1] : scalar[1];
	while (tw < width + 1)
		tw *= 2;
	while (th < height + 1)
		th *= 2;
	if (!item->texture || item->texture_width != tw || item->texture_height != th)
	{
		texture_free(item->texture);
		texture_free(item->through);
		free(item->texels);
		free(item->through_texels);
		item->texture = NULL;
		item->through = NULL;
		item->through_texels = NULL;
		item->texels = calloc((size_t)tw * (size_t)th, 4);
		item->texture_width = tw;
		item->texture_height = th;
		if (!item->texels)
			return FALSE;
	}
	else
		memset(item->texels, 0, (size_t)tw * (size_t)th * 4);
	/* (premultiplied and not a scope mask: what shows through it, halved - the double multiply doubles it -, divided by
	what the sprite's own pass lets through; 0.5 - all of the scene - where it is clear) */
	through = premultiplied && hud_through_enabled() && !(h3_hud1_enabled() && (item->flags & 7) == 7);
	if (through && !item->through_texels)
		item->through_texels = malloc((size_t)tw * (size_t)th * 4);
	if (item->through_texels)
		memset(item->through_texels, 0x80, (size_t)tw * (size_t)th * 4);
	for (y = 0; y < height; y++)
	{
		long sy0 = y * item->crop_height / height, sy1 = (y + 1) * item->crop_height / height;

		if (sy1 <= sy0)
			sy1 = sy0 + 1;
		for (x = 0; x < width; x++)
		{
			long sx0 = x * item->crop_width / width, sx1 = (x + 1) * item->crop_width / width, sx, sy;
			float sum[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
			unsigned char *o = item->texels + 4 * (y * tw + x);

			if (sx1 <= sx0)
				sx1 = sx0 + 1;
			for (sy = sy0; sy < sy1 && sy < item->crop_height; sy++)
			{
				for (sx = sx0; sx < sx1 && sx < item->crop_width; sx++)
				{
					unsigned char const *s = item->crop + 4 * (sy * item->crop_width + sx);
					float t[4], out[4];

					for (k = 0; k < 4; k++)
						t[k] = (float)s[k] / 255.0f;
					shade(&item->render, scalar, t, ((float)sx + 0.5f) / (float)item->crop_width, out);
					/* (the colours weighed by their alpha: a clear texel's colour is nothing) */
					sum[0] += out[0] * out[3];
					sum[1] += out[1] * out[3];
					sum[2] += out[2] * out[3];
					sum[3] += out[3];
				}
			}
			if (sum[3] > 0.0f)
			{
				float n = (float)((sy1 - sy0) * (sx1 - sx0));

				if (premultiplied)
				{
					/* (stored-space stand-in: the mean of colour x alpha, linear as the stored value is, then encoded) */
					o[0] = (unsigned char)(255.0f * hud_encode(sum[2] / n) + 0.5f);
					o[1] = (unsigned char)(255.0f * hud_encode(sum[1] / n) + 0.5f);
					o[2] = (unsigned char)(255.0f * hud_encode(sum[0] / n) + 0.5f);
					if (through && item->through_texels)
					{
						unsigned char *t = item->through_texels + 4 * (y * tw + x);

						float clear = 1.0f - sum[3] / n;

						for (k = 0; k < 3; k++)
						{
							float m = clear > 1.0f / 512.0f ? 0.5f * hud_through((float)o[k] / 255.0f, sum[3] / n) / clear : 0.5f;

							t[k] = (unsigned char)(255.0f * (m > 1.0f ? 1.0f : m) + 0.5f);
						}
					}
				}
				else
				{
					o[0] = (unsigned char)(255.0f * sum[2] / sum[3] + 0.5f);
					o[1] = (unsigned char)(255.0f * sum[1] / sum[3] + 0.5f);
					o[2] = (unsigned char)(255.0f * sum[0] / sum[3] + 0.5f);
				}
				o[3] = (unsigned char)(255.0f * sum[3] / n + 0.5f);
				/* (a scope mask's black is blended in linear light on the 360 - its frame a gamma target -,
				this engine's HUD in the screen's encoded values: the alpha that darkens the encoded value as much,
				1 - (1 - a)^(1/2) for the 360's gamma ramp taken as 2.0 (INFERRED; the masks' alphas 0.52 / 0.88 give
				x0.69 battle rifle / x0.35 sniper outside, measured x0.70 / x0.28-0.29)) */
				if (h3_hud1_enabled() && (item->flags & 7) == 7)
					o[3] = (unsigned char)(255.0f * (1.0f - sqrtf(1.0f - (float)o[3] / 255.0f)) + 0.5f);
			}
		}
	}
	if (!item->texture)
	{
		item->texture = texture_new(tw, th, item->texels);
		if (!item->texture && items_let_go(item))
			item->texture = texture_new(tw, th, item->texels);
	}
	else
		texture_update(item->texture, item->texels);
	if (through && item->through_texels)
	{
		if (!item->through)
		{
			item->through = texture_new(tw, th, item->through_texels);
			if (!item->through && items_let_go(item))
				item->through = texture_new(tw, th, item->through_texels);
		}
		else
			texture_update(item->through, item->through_texels);
	}
	else if (item->through)
	{
		texture_free(item->through);
		item->through = NULL;
	}
	item->made = TRUE;
	item->premultiplied = premultiplied;
	item->made_width = width;
	item->made_height = height;
	memcpy(item->made_key, key, sizeof(key));
	return item->texture != NULL;
}

/* ---------- private code: drawing */

static void quad_draw_blend(struct bitmap_data *bitmap, float const (*corners)[2], float u0, float v0, float u1, float v1, pixel32 color,
	boolean premultiplied, short blend);

static void quad_vertices(float const (*corners)[2], float u0, float v0, float u1, float v1, pixel32 color, boolean premultiplied,
	struct dynamic_screen_vertex *vertices);

static void quad_draw(struct bitmap_data *bitmap, float const (*corners)[2], float u0, float v0, float u1, float v1, pixel32 color,
	boolean premultiplied)
{
	quad_draw_blend(bitmap, corners, u0, v0, u1, v1, color, premultiplied, premultiplied ? 7 : 0);
}

/* (blend: the framebuffer blend function - 0 alpha blend; 2 double multiply, 2 x dst x src; 7 src x 1 + dst x (1 - src
alpha)) */
static void quad_draw_blend(struct bitmap_data *bitmap, float const (*corners)[2], float u0, float v0, float u1, float v1, pixel32 color,
	boolean premultiplied, short blend)
{
	struct dynamic_screen_vertex vertices[4];
	struct rasterizer_dynamic_screen_geometry_parameters parameters;

	quad_vertices(corners, u0, v0, u1, v1, color, premultiplied, vertices);
	csmemset(&parameters, 0, sizeof(parameters));
	parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
	parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
	parameters.framebuffer_blend_function = blend;
	parameters.map[0] = bitmap;
	if (h3_hud_setting("HALO_H3_HUD_QUAD_LOG"))
	{
		static int told;

		if (told++ < 40)
			platform_log("h3 hud: quad %.0f %.0f .. %.0f %.0f, colour %08lx, blend %d, texture %p (%d x %d, hardware %lx)", corners[0][0],
				corners[0][1], corners[2][0], corners[2][1], (unsigned long)color, (int)blend, (void *)bitmap, bitmap ? bitmap->width : 0,
				bitmap ? bitmap->height : 0, bitmap ? (unsigned long)bitmap->hardware_format : 0UL);
	}
	rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
}

/* a quad's four vertices (top left, top right, bottom right, bottom left), its colour through the HUD's fade */
static void quad_vertices(float const (*corners)[2], float u0, float v0, float u1, float v1, pixel32 color, boolean premultiplied,
	struct dynamic_screen_vertex *vertices)
{
	short k;

	if (h3_hud_fade < 1.0f)
	{
		float f = h3_hud_fade > 0.0f ? h3_hud_fade : 0.0f;

		color = premultiplied ? ((pixel32)((color >> 24) * f) << 24) | ((pixel32)(((color >> 16) & 0xFF) * f) << 16) |
			((pixel32)(((color >> 8) & 0xFF) * f) << 8) | (pixel32)((color & 0xFF) * f) : ((pixel32)((color >> 24) * f) << 24) | (color & 0xFFFFFFUL);
	}
	/* (top left, top right, bottom right, bottom left) */
	for (k = 0; k < 4; k++)
	{
		vertices[k].position.x = corners[k][0];
		vertices[k].position.y = corners[k][1];
		vertices[k].texture_coordinates.x = k == 1 || k == 2 ? u1 : u0;
		vertices[k].texture_coordinates.y = k >= 2 ? v1 : v0;
		vertices[k].color = color;
	}
}

#ifdef HALO_CONSOLE_SCREEN_QUAD_RUNS
/* (halo_console_features.h) a sprite's strips as one run: quads that follow one another with one texture and blend */
void rasterizer_psuedo_dynamic_screen_quad_run_draw(struct rasterizer_dynamic_screen_geometry_parameters *parameters,
	struct dynamic_screen_vertex *vertices, long quad_count);

static void quad_run_draw(struct bitmap_data *bitmap, struct dynamic_screen_vertex *vertices, long quad_count, short blend)
{
	struct rasterizer_dynamic_screen_geometry_parameters parameters;

	csmemset(&parameters, 0, sizeof(parameters));
	parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
	parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
	parameters.framebuffer_blend_function = blend;
	parameters.map[0] = bitmap;
	rasterizer_psuedo_dynamic_screen_quad_run_draw(&parameters, vertices, quad_count);
}
#endif

/* (the animations', h3_hud_anims.c: definition_draw sets them for a sprite and puts them back) the window of its
texture a sprite is drawn with - where it starts and its share, across and down - and its turn (radians, clockwise)
about a point of the canvas */
static float item_window[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
static float item_turn[3];

/* a sprite's corner on the screen: turned, then through the curve */
static void item_corner(float x, float y, float *out_x, float *out_y)
{
	if (item_turn[0] != 0.0f)
	{
		float dx = x - item_turn[1], dy = y - item_turn[2], c = cosf(item_turn[0]), n = sinf(item_turn[0]);

		x = item_turn[1] + dx * c - dy * n;
		y = item_turn[2] + dx * n + dy * c;
	}
	h3_hud_warp(x, y, out_x, out_y);
}

/* a rectangle of the canvas drawn with an item's texture, in strips across
so that it follows the curve */
static void item_draw_rectangle(struct chud_item const *item, float x0, float y0, float x1, float y1, boolean mirror_x, boolean mirror_y,
	float alpha)
{
	long strips = (long)(fabsf(x1 - x0) / 48.0f) + 1, s;
	float u_most = (float)item->made_width / (float)item->texture_width, v_most = (float)item->made_height / (float)item->texture_height;
	pixel32 color = hud_vertex_color(alpha, item->premultiplied);
	/* (whole - not faded -, with what shows through it made: the scene multiplied by that over what the sprite's own
	pass lets through (a double multiply: 2 x texel x scene, the texel half of it), then the sprite as before - its
	colour added, the scene x (1 - its alpha) -, so the target's alpha is written as before; see hud_through. A fading
	sprite as before alone) */
	boolean two = item->premultiplied && item->through && alpha >= 1.0f && h3_hud_fade >= 1.0f;
#ifdef HALO_CONSOLE_SCREEN_QUAD_RUNS
	struct dynamic_screen_vertex run_through[16 * 4], run_texture[16 * 4];
	boolean run;
#endif

	if (strips > 16)
		strips = 16;
#ifdef HALO_CONSOLE_SCREEN_QUAD_RUNS
	run = strips > 1 && !h3_hud_setting("HALO_H3_HUD_QUAD_LOG") && !(h3_hud_setting("HALO_H3_HUD_QUAD_RUNS") && !atoi(h3_hud_setting("HALO_H3_HUD_QUAD_RUNS")));
#endif
	for (s = 0; s < strips; s++)
	{
		float f0 = (float)s / (float)strips, f1 = (float)(s + 1) / (float)strips;
		float xa = x0 + (x1 - x0) * f0, xb = x0 + (x1 - x0) * f1;
		float corners[4][2];
		float ua = (item_window[0] + item_window[2] * (mirror_x ? 1.0f - f0 : f0)) * u_most;
		float ub = (item_window[0] + item_window[2] * (mirror_x ? 1.0f - f1 : f1)) * u_most;
		float va = item_window[1] * v_most, vb = (item_window[1] + item_window[3]) * v_most;

		item_corner(xa, y0, &corners[0][0], &corners[0][1]);
		item_corner(xb, y0, &corners[1][0], &corners[1][1]);
		item_corner(xb, y1, &corners[2][0], &corners[2][1]);
		item_corner(xa, y1, &corners[3][0], &corners[3][1]);
#ifdef HALO_CONSOLE_SCREEN_QUAD_RUNS
		/* (the strips lie side by side and share their edges' corners: all of the first pass, then all of the second,
		colours every pixel as strip by strip does) */
		if (run)
		{
			if (two)
				quad_vertices((float const (*)[2])corners, ua, mirror_y ? vb : va, ub, mirror_y ? va : vb, 0xFFFFFFFFUL, FALSE, &run_through[4 * s]);
			quad_vertices((float const (*)[2])corners, ua, mirror_y ? vb : va, ub, mirror_y ? va : vb, color, two || item->premultiplied,
				&run_texture[4 * s]);
			continue;
		}
#endif
		if (two)
		{
			quad_draw_blend(item->through, (float const (*)[2])corners, ua, mirror_y ? vb : va, ub, mirror_y ? va : vb, 0xFFFFFFFFUL, FALSE, 2);
			quad_draw_blend(item->texture, (float const (*)[2])corners, ua, mirror_y ? vb : va, ub, mirror_y ? va : vb, color, TRUE, 7);
		}
		else
			quad_draw(item->texture, (float const (*)[2])corners, ua, mirror_y ? vb : va, ub, mirror_y ? va : vb, color, item->premultiplied);
	}
#ifdef HALO_CONSOLE_SCREEN_QUAD_RUNS
	if (run)
	{
		if (two)
			quad_run_draw(item->through, run_through, strips, 2);
		quad_run_draw(item->texture, run_texture, strips, two || item->premultiplied ? 7 : 0);
	}
#endif
}

/* (ODST's compass) a rectangle of the canvas drawn with a window of an item's
texture that wraps: the window's middle at `middle` of the sprite across
(0..1, wrapped), window[0] of it wide; strips cut where the sprite wraps */
static void item_draw_window(struct chud_item const *item, float x0, float y0, float x1, float y1, float middle, float alpha)
{
	float u_most = (float)item->made_width / (float)item->texture_width, v_most = (float)item->made_height / (float)item->texture_height;
	pixel32 color = hud_vertex_color(alpha, item->premultiplied);
	float start = middle - 0.5f * item->window[0], v0 = 0.5f * (1.0f - item->window[1]) * v_most, v1 = 0.5f * (1.0f + item->window[1]) * v_most;
	float f = 0.0f;
	int guard = 0;

	start -= floorf(start);
	while (f < 1.0f - 1.0e-5f && guard++ < 64)
	{
		float u = start + f * item->window[0], whole = floorf(u + 1.0e-6f), f1 = f + 1.0f / 14.0f, ua, ub, xa, xb;
		float corners[4][2];

		/* (to the sprite's edge at most) */
		if (start + f1 * item->window[0] > whole + 1.0f)
			f1 = (whole + 1.0f - start) / item->window[0];
		if (f1 > 1.0f)
			f1 = 1.0f;
		if (f1 <= f + 1.0e-6f)
			f1 = f + 1.0e-4f;
		ua = (u - whole) * u_most;
		ub = (start + f1 * item->window[0] - whole) * u_most;
		xa = x0 + (x1 - x0) * f;
		xb = x0 + (x1 - x0) * f1;
		h3_hud_warp(xa, y0, &corners[0][0], &corners[0][1]);
		h3_hud_warp(xb, y0, &corners[1][0], &corners[1][1]);
		h3_hud_warp(xb, y1, &corners[2][0], &corners[2][1]);
		h3_hud_warp(xa, y1, &corners[3][0], &corners[3][1]);
		quad_draw(item->texture, (float const (*)[2])corners, ua, v0, ub, v1, color, item->premultiplied);
		f = f1;
	}
}

/* a scope mask's darkening past its four mirrored quarters: the canvas round the box x0..x0+wide by
y0..y0+high and its mirror about (twice_x / 2, twice_y / 2) drawn with the sprite's corner texel away from the point,
out past the screen's edges (the warp's curve too) */
static void item_draw_beyond(struct chud_item const *item, float x0, float y0, float wide, float high, float twice_x, float twice_y,
	float alpha)
{
	float u_most = (float)item->made_width / (float)item->texture_width, v_most = (float)item->made_height / (float)item->texture_height;
	float left = x0 < twice_x - x0 - wide ? x0 : twice_x - x0 - wide, top = y0 < twice_y - y0 - high ? y0 : twice_y - y0 - high;
	float right = left + 2.0f * wide, bottom = top + 2.0f * high;
	float far_x0 = -0.5f * h3_hud.view_width, far_x1 = 1.5f * h3_hud.view_width;
	float far_y0 = -0.5f * h3_hud.resolution[1], far_y1 = 1.5f * h3_hud.resolution[1];
	/* (the texel at the sprite's corner away from the point: the box's far corner, half a texel in) */
	float u = (x0 >= 0.5f * twice_x ? item->made_width - 0.5f : 0.5f) / (float)item->texture_width;
	float v = (y0 >= 0.5f * twice_y ? item->made_height - 0.5f : 0.5f) / (float)item->texture_height;
	pixel32 color = hud_vertex_color(alpha, item->premultiplied);
	float boxes[4][4];
	int b;

	(void)u_most;
	(void)v_most;
	boxes[0][0] = far_x0, boxes[0][1] = far_y0, boxes[0][2] = far_x1, boxes[0][3] = top;
	boxes[1][0] = far_x0, boxes[1][1] = bottom, boxes[1][2] = far_x1, boxes[1][3] = far_y1;
	boxes[2][0] = far_x0, boxes[2][1] = top, boxes[2][2] = left, boxes[2][3] = bottom;
	boxes[3][0] = right, boxes[3][1] = top, boxes[3][2] = far_x1, boxes[3][3] = bottom;
	for (b = 0; b < 4; b++)
	{
		long strips = (long)(fabsf(boxes[b][2] - boxes[b][0]) / 48.0f) + 1, k;

		if (strips > 48)
			strips = 48;
		for (k = 0; k < strips; k++)
		{
			float xa = boxes[b][0] + (boxes[b][2] - boxes[b][0]) * (float)k / (float)strips;
			float xb = boxes[b][0] + (boxes[b][2] - boxes[b][0]) * (float)(k + 1) / (float)strips;
			float corners[4][2];

			h3_hud_warp(xa, boxes[b][1], &corners[0][0], &corners[0][1]);
			h3_hud_warp(xb, boxes[b][1], &corners[1][0], &corners[1][1]);
			h3_hud_warp(xb, boxes[b][3], &corners[2][0], &corners[2][1]);
			h3_hud_warp(xa, boxes[b][3], &corners[3][0], &corners[3][1]);
			quad_draw(item->texture, (float const (*)[2])corners, u, v, u, v, color, item->premultiplied);
		}
	}
}

/* a line of the stroke font: its cap top at the canvas's (x, y), its cap
height (canvas units) */
/* one stroke of the stroke font, (ax, ay) to (bx, by) on the canvas, half its width either side */
static void stroke_draw(float ax, float ay, float bx, float by, float half, pixel32 color, boolean premultiplied)
{
	float dx = bx - ax, dy = by - ay, length = sqrtf(dx * dx + dy * dy), nx, ny;
	float corners[4][2];

	if (length < 1.0e-4f)
		return;
	dx /= length, dy /= length;
	nx = -dy * half, ny = dx * half;
	/* (the ends a half width longer: the joins closed) */
	ax -= dx * half, ay -= dy * half, bx += dx * half, by += dy * half;
	h3_hud_warp(ax + nx, ay + ny, &corners[0][0], &corners[0][1]);
	h3_hud_warp(bx + nx, by + ny, &corners[1][0], &corners[1][1]);
	h3_hud_warp(bx - nx, by - ny, &corners[2][0], &corners[2][1]);
	h3_hud_warp(ax - nx, ay - ny, &corners[3][0], &corners[3][1]);
	/* (clockwise on the screen) */
	if ((corners[1][0] - corners[0][0]) * (corners[2][1] - corners[0][1]) - (corners[1][1] - corners[0][1]) * (corners[2][0] - corners[0][0]) < 0.0f)
	{
		float swap[2];

		memcpy(swap, corners[0], sizeof(swap)), memcpy(corners[0], corners[3], sizeof(swap)), memcpy(corners[3], swap, sizeof(swap));
		memcpy(swap, corners[1], sizeof(swap)), memcpy(corners[1], corners[2], sizeof(swap)), memcpy(corners[2], swap, sizeof(swap));
	}
	quad_draw(h3_hud.white, (float const (*)[2])corners, 0.5f, 0.5f, 0.5f, 0.5f, color, premultiplied);
}

/* the stroke font's letter for a character: '$' its S, '+' its '-', and a small letter its capital (the font has
capitals only: a line in Halo 3's words - a kill message, "You killed ..." - kept only its capitals without this) */
static int stroke_wanted(char c)
{
	if (c == '$')
		return 'S';
	if (c == '+')
		return '-';
	if (c >= 'a' && c <= 'z')
		return c - 'a' + 'A';
	return (unsigned char)c;
}

/* a line's width in the stroke font ('$' as its S) */
static float text_width(char const *text, float height)
{
	float width = 0.0f;

	for (; *text; text++)
	{
		int wanted = stroke_wanted(*text);
		long i;

		for (i = 0; i < (long)NUMBEROF(h2_font_glyphs); i++)
		{
			if (h2_font_glyphs[i].ch == wanted)
			{
				width += h2_font_glyphs[i].advance * height;
				break;
			}
		}
	}
	return width;
}

static void text_draw(char const *text, float x, float y, float height, float const *rgb, float alpha)
{
	boolean gamma = h3_hud_gamma(), premultiplied = hud_premultiplied();
	/* (stored-space stand-in: premultiplied, the encoded colour is of colour x alpha) */
	float f = premultiplied ? (alpha < 0.0f ? 0.0f : alpha > 1.0f ? 1.0f : alpha) : 1.0f;
	pixel32 color = ((pixel32)(255.0f * alpha + 0.5f) << 24) | ((pixel32)(255.0f * (gamma ? hud_encode(f * rgb[0]) : rgb[0]) + 0.5f) << 16) |
		((pixel32)(255.0f * (gamma ? hud_encode(f * rgb[1]) : rgb[1]) + 0.5f) << 8) | (pixel32)(255.0f * (gamma ? hud_encode(f * rgb[2]) : rgb[2]) + 0.5f);
	float half = 0.5f * H2_FONT_STROKE * height;

	if (!h3_hud.white)
		return;
	for (; *text; text++)
	{
		long glyph = NONE, i, s;
		/* (the font has no '$' - Forge's money, "$487" -: its S with a bar through it) */
		boolean dollar = *text == '$';
		/* (nor a '+' - a pickup's "+96" -: its '-' with an upright bar of the same length through the middle) */
		boolean plus = *text == '+';
		int wanted = stroke_wanted(*text);

		for (i = 0; i < (long)NUMBEROF(h2_font_glyphs); i++)
		{
			if (h2_font_glyphs[i].ch == wanted)
				glyph = i;
		}
		if (glyph == NONE)
			continue;
		for (s = h2_font_glyphs[glyph].first_stroke; s < h2_font_glyphs[glyph].first_stroke + h2_font_glyphs[glyph].stroke_count; s++)
		{
			long n = h2_font_strokes[s].count, p;

			for (p = 0; p < (h2_font_strokes[s].closed ? n : n - 1); p++)
			{
				float const *a = h2_font_points[h2_font_strokes[s].first + p], *b = h2_font_points[h2_font_strokes[s].first + (p + 1) % n];

				stroke_draw(x + a[0] * height, y + a[1] * height, x + b[0] * height, y + b[1] * height, half, color, premultiplied);
			}
		}
		if (plus && h2_font_glyphs[glyph].stroke_count > 0 && h2_font_strokes[h2_font_glyphs[glyph].first_stroke].count >= 2)
		{
			long first = h2_font_strokes[h2_font_glyphs[glyph].first_stroke].first;
			float const *a = h2_font_points[first], *b = h2_font_points[first + 1];
			float middle_x = x + 0.5f * (a[0] + b[0]) * height, middle_y = y + 0.5f * (a[1] + b[1]) * height, reach = 0.5f * fabsf(b[0] - a[0]) * height;

			stroke_draw(middle_x, middle_y - reach, middle_x, middle_y + reach, half, color, premultiplied);
		}
		if (dollar)
		{
			float middle = x + 0.5f * (h2_font_glyphs[glyph].advance - H2_FONT_STROKE) * height;

			stroke_draw(middle, y - 0.08f * height, middle, y + 1.08f * height, half, color, premultiplied);
		}
		x += h2_font_glyphs[glyph].advance * height;
	}
}

/* a number in Halo 3's font of its text widget (the HUD numbers' font, conduit-18 on the disc): a font pixel is a
canvas unit times its scale, each pen step the glyph's advance and 1.3 units more (the line's width every step's,
the last one's too), the line placed by its origin (-1 starting at x, 0 centred on it, 1 ending at it) on its
baseline, and every glyph's corner put through the helmet's curve - which leans the digits as the original's are;
its colour through the HUD's colour write, no shadow. FALSE without the font (the stroke font then) */
static boolean text_steps_draw(char const *text, short font, float x, float baseline, float origin, float scale, float const *rgb, float alpha,
	float step);

static boolean number_draw(char const *text, short font, float x, float baseline, float origin, float scale, float const *rgb, float alpha)
{
	return text_steps_draw(text, font, x, baseline, origin, scale, rgb, alpha, 1.3f);
}

/* (number_draw's, each pen step the glyph's advance and `step` units more) */
static boolean wide_steps_draw(wchar_t const *text, short font, float x, float baseline, float origin, float scale, float const *rgb, float alpha,
	float step);

static boolean text_steps_draw(char const *text, short font, float x, float baseline, float origin, float scale, float const *rgb, float alpha,
	float step)
{
	wchar_t wide[64];
	long n;

	for (n = 0; text[n] && n < (long)NUMBEROF(wide) - 1; n++)
		wide[n] = (wchar_t)(unsigned char)text[n];
	wide[n] = 0;
	return wide_steps_draw(wide, font, x, baseline, origin, scale, rgb, alpha, step);
}

/* (the same for any letters; this port's own face - H3_FONT_OURS - is drawn without Halo 3's fonts installed) */
static boolean wide_steps_draw(wchar_t const *text, short font, float x, float baseline, float origin, float scale, float const *rgb, float alpha,
	float step)
{
	struct h3_font_glyph glyphs[64];
	boolean gamma = h3_hud_gamma(), ready = h3_font_ready() || font == H3_FONT_OURS;
	float width = 0.0f, pen;
	pixel32 color;
	long n, k;

	if (!ready || alpha <= 0.0f)
		return !ready ? FALSE : TRUE;
	for (n = 0; text[n] && n < (long)NUMBEROF(glyphs); n++)
	{
		if (!h3_font_glyph(font, text[n], &glyphs[n]))
			return FALSE;
		width += (float)glyphs[n].advance + step;
	}
	color = ((pixel32)(255.0f * (alpha > 1.0f ? 1.0f : alpha) + 0.5f) << 24) |
		((pixel32)(255.0f * (gamma ? hud_encode(rgb[0]) : rgb[0]) + 0.5f) << 16) |
		((pixel32)(255.0f * (gamma ? hud_encode(rgb[1]) : rgb[1]) + 0.5f) << 8) |
		(pixel32)(255.0f * (gamma ? hud_encode(rgb[2]) : rgb[2]) + 0.5f);
	pen = x - 0.5f * (origin + 1.0f) * width * scale;
	for (k = 0; k < n; k++)
	{
		struct h3_font_glyph const *g = &glyphs[k];
		float x0 = pen + scale * (float)g->origin_x, y0 = baseline - scale * (float)g->origin_y;
		float x1 = x0 + scale * (float)g->width, y1 = y0 + scale * (float)g->height;
		float corners[4][2];

		if (g->width > 0 && g->height > 0 && g->texture)
		{
			h3_hud_warp(x0, y0, &corners[0][0], &corners[0][1]);
			h3_hud_warp(x1, y0, &corners[1][0], &corners[1][1]);
			h3_hud_warp(x1, y1, &corners[2][0], &corners[2][1]);
			h3_hud_warp(x0, y1, &corners[3][0], &corners[3][1]);
			quad_draw(g->texture, (float const (*)[2])corners, g->u0, g->v0, g->u1, g->v1, color, FALSE);
		}
		pen += scale * ((float)g->advance + step);
	}
	return TRUE;
}

extern struct game_variant global_variant;   /* (game_engine.c) */

/* a rectangle of the canvas filled with one colour, through the curve */
static void rectangle_draw(float x0, float y0, float x1, float y1, pixel32 color)
{
	float corners[4][2];

	if (!h3_hud.white || x1 <= x0 || y1 <= y0)
		return;
	h3_hud_warp(x0, y0, &corners[0][0], &corners[0][1]);
	h3_hud_warp(x1, y0, &corners[1][0], &corners[1][1]);
	h3_hud_warp(x1, y1, &corners[2][0], &corners[2][1]);
	h3_hud_warp(x0, y1, &corners[3][0], &corners[3][1]);
	quad_draw(h3_hud.white, (float const (*)[2])corners, 0.5f, 0.5f, 0.5f, 0.5f, color, FALSE);
}

/* ---------- the medals (h3_medals.c)

The medals a kill earned, in a row from the left: each the map's own picture
(its sprite of the HUD globals' medal sheet), the newest first, held four
seconds and faded over the last of them. Their size and spacing are the HUD
globals' medal scale and width; where the row sits is this engine's choice
(the left edge, under the middle - INFERRED: no measurement of Halo 3's
medal anchor here). */
static struct
{
	unsigned long serial;
	struct bitmap_data *textures[H3_MEDALS_MAXIMUM];
	boolean tried[H3_MEDALS_MAXIMUM];
} h3_hud_medals;

static void medals_discard(void)
{
	long k;

	for (k = 0; k < H3_MEDALS_MAXIMUM; k++)
	{
		texture_free(h3_hud_medals.textures[k]);
		h3_hud_medals.textures[k] = NULL;
		h3_hud_medals.tried[k] = FALSE;
	}
}

static struct bitmap_data *medal_texture(long medal)
{
	unsigned char const *rgba;
	unsigned char *bgra;
	long width, height, side = 16, x, y;

	if (medal < 0 || medal >= H3_MEDALS_MAXIMUM)
		return NULL;
	if (h3_hud_medals.tried[medal])
		return h3_hud_medals.textures[medal];
	h3_hud_medals.tried[medal] = TRUE;
	if (!h3_medals_sprite(medal, &rgba, &width, &height))
		return NULL;
	/* (a square power of two: the sprite in its middle) */
	while (side < width || side < height)
		side *= 2;
	if (side > 512 || !(bgra = calloc((size_t)side * (size_t)side, 4)))
		return NULL;
	for (y = 0; y < height; y++)
	{
		for (x = 0; x < width; x++)
		{
			unsigned char const *in = rgba + 4 * (y * width + x);
			unsigned char *out = bgra + 4 * ((y + (side - height) / 2) * side + x + (side - width) / 2);

			out[0] = in[2];
			out[1] = in[1];
			out[2] = in[0];
			out[3] = in[3];
		}
	}
	h3_hud_medals.textures[medal] = texture_new(side, side, bgra);
	free(bgra);
	return h3_hud_medals.textures[medal];
}

static void medals_draw(short local_player_index)
{
	long medals[H3_MEDALS_SHOWN], count, k;
	float seconds[H3_MEDALS_SHOWN], scale = 1.0f, spacing = 64.0f, size, x, y;

	if (h3_hud_medals.serial != h3_hud_load_serial)
	{
		medals_discard();
		h3_hud_medals.serial = h3_hud_load_serial;
	}
	count = h3_medals_shown(local_player_index, medals, seconds, H3_MEDALS_SHOWN);
	if (count <= 0)
		return;
	h3_medals_layout(&scale, &spacing);
	size = spacing;
	x = 0.5f * h3_hud.view_width - 0.5f * h3_hud.scale[0] * h3_hud.view_width + 16.0f;
	y = 0.62f * h3_hud.view_height;
	for (k = 0; k < count; k++)
	{
		struct bitmap_data *texture = medal_texture(medals[k]);
		float alpha = seconds[k] > 3.5f ? (4.0f - seconds[k]) * 2.0f : seconds[k] < 0.1f ? seconds[k] * 10.0f : 1.0f;
		float corners[4][2], x0 = x + (float)k * spacing * scale, s = size * scale;

		if (!texture)
			continue;
		alpha = alpha < 0.0f ? 0.0f : alpha > 1.0f ? 1.0f : alpha;
		h3_hud_warp(x0, y, &corners[0][0], &corners[0][1]);
		h3_hud_warp(x0 + s, y, &corners[1][0], &corners[1][1]);
		h3_hud_warp(x0 + s, y + s, &corners[2][0], &corners[2][1]);
		h3_hud_warp(x0, y + s, &corners[3][0], &corners[3][1]);
		quad_draw(texture, (float const (*)[2])corners, 0.0f, 0.0f, 1.0f, 1.0f, ((pixel32)(255.0f * alpha + 0.5f) << 24) | 0xFFFFFFUL, FALSE);
	}
}

/* whether any player still in the game is on the team (game_engine.c's
team_has_players answers for the first player's team alone) */
static boolean score_meter_team_present(long team_index)
{
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (!player->quit_out_of_game && player->team_index == team_index)
			return TRUE;
	}
	return FALSE;
}

static void definition_draw(short local_player_index, long definition, struct chud_values *values);

/* (intro_draw) the card being drawn, and which of its collections: "ffa_" or "team_" ones; the sided cards' never (no
offense or defense here yet: the neutral card) */
static long h3_hud_intro_drawing = NONE;
static boolean h3_hud_intro_teams;

static boolean intro_collection_wanted(char const *name)
{
	if (!strncmp(name, "ffa_", 4))
		return !h3_hud_intro_teams;
	if (!strncmp(name, "team_", 5))
		return h3_hud_intro_teams;
	return strncmp(name, "sided_", 6) != 0;
}
static boolean state_holds(unsigned short const *wanted, unsigned short const *state);

/* Halo 3's score display (multiplayer), the HUD definition ui\chud\scoreboard: its meters filled by the
two sides' scores (the player's or his team's, the best other's) against the score to win, in their
colours (h3_hud_scoreboard.c), each one's number beside it, the game type's name and the time left over
them - in Halo 3's font where installed. FALSE when it has none (the plain bars then) */
static boolean score_display_draw(short local_player_index)
{
	struct h3_hud_scoreboard_values game;
	struct chud_definition const *d;
	struct chud_values values;
	wchar_t lines[2][48];
	boolean time_left;
	long w, i;

	char const *off = h3_hud_setting("HALO_H3_HUD_SCORE");

	if (off && !atoi(off))
		return TRUE;
	if (h3_hud.scoreboard_definition == NONE || !h3_hud_scoreboard_enabled() || !h3_hud_scoreboard_values(local_player_index, &game))
		return FALSE;
	time_left = h3_hud_scoreboard_text("chud_time_left", lines[1], (long)NUMBEROF(lines[1]));
	h3_hud_scoreboard_text("chud_variant_name", lines[0], (long)NUMBEROF(lines[0]));
	/* (its widgets ask the biped - a Spartan here -, the screen's view - unzoomed - and the game's words) */
	memset(&values, 0, sizeof(values));
	values.grenade = NONE;
	values.state[CHUD_STATE_BIPED] = 0x0001;
	values.state[CHUD_STATE_SCREEN] = 0x0001;
	values.state[CHUD_STATE_ZOOM] = 0x0001;
	values.state[CHUD_STATE_SCOREBOARD] = (unsigned short)(0x0001 | (game.enemy_present ? 0x0002 : 0) | 0x0004 | (time_left ? 0x0020 : 0));
	/* (who holds the game's object: CTF's flags its own bits, the ball's and the others' 6 and 7) */
	if (global_variant.game_engine_index == game_engine_ctf)
		values.state[CHUD_STATE_SCOREBOARD] |= (unsigned short)((game.friendly_holds ? 0x0100 : 0) | (game.enemy_holds ? 0x0200 : 0));
	else
		values.state[CHUD_STATE_SCOREBOARD] |= (unsigned short)((game.friendly_holds ? 0x0040 : 0) | (game.enemy_holds ? 0x0080 : 0));
	/* (tests: HALO_H3_HUD_SCORE_TEST=N, the friendly score shown as N) */
	if (h3_hud_setting("HALO_H3_HUD_SCORE_TEST"))
		game.friendly = atol(h3_hud_setting("HALO_H3_HUD_SCORE_TEST"));
	h3_hud_scores[0] = (float)game.friendly;
	h3_hud_scores[1] = (float)game.enemy;
	h3_hud_scores[2] = (float)(game.goal > 0 ? game.goal : MAX(MAX(game.friendly, game.enemy), 1));
	/* (the sides' colours changed - another leader, another team -: its meters made again) */
	if (memcmp(h3_hud_score_colors[0], game.friendly_color, sizeof(h3_hud_score_colors[0])) ||
		memcmp(h3_hud_score_colors[1], game.enemy_color, sizeof(h3_hud_score_colors[1])))
	{
		d = &h3_hud.definitions[h3_hud.scoreboard_definition];
		for (w = d->first_widget; w < d->first_widget + d->widget_count; w++)
			for (i = h3_hud.widgets[w].first_item; i < h3_hud.widgets[w].first_item + h3_hud.widgets[w].item_count; i++)
				h3_hud.items[i].made = FALSE;
	}
	memcpy(h3_hud_score_colors[0], game.friendly_color, sizeof(h3_hud_score_colors[0]));
	memcpy(h3_hud_score_colors[1], game.enemy_color, sizeof(h3_hud_score_colors[1]));
	h3_hud_score_display_drawn = TRUE;
	definition_draw(local_player_index, h3_hud.scoreboard_definition, &values);
	/* its texts: the numbers (an input's value), the two lines (their strings') - right-justified, their
	baselines at their points */
	d = &h3_hud.definitions[h3_hud.scoreboard_definition];
	for (w = d->first_widget; w < d->first_widget + d->widget_count; w++)
	{
		struct chud_widget const *widget = &h3_hud.widgets[w];

		if (!state_holds(widget->state, values.state))
			continue;
		for (i = widget->first_item; i < widget->first_item + widget->item_count; i++)
		{
			struct chud_item const *item = &h3_hud.items[i];
			float x, y, scale[2], tall, origin;
			wchar_t text[48];
			char ascii[48];
			int k;

			if (item->kind != CHUD_ITEM_TEXT || !item->render.present || !state_holds(item->state, values.state) ||
				!item_point(widget, item, &x, &y, scale))
				continue;
			if (item->string_id && item->string_id == h3_hud.scoreboard_variant_string)
				memcpy(text, lines[0], sizeof(text));
			else if (item->string_id && item->string_id == h3_hud.scoreboard_time_string)
				memcpy(text, lines[1], sizeof(text));
			else if (item->render.input == CHUD_INPUT_SCORE_FRIENDLY || item->render.input == CHUD_INPUT_SCORE_ENEMY)
			{
				snprintf(ascii, sizeof(ascii), "%ld", (long)floorf(input_value(item->render.input, &values) + 0.5f));
				for (k = 0; ascii[k]; k++)
					text[k] = (wchar_t)ascii[k];
				text[k] = 0;
			}
			else
				continue;
			if (!text[0])
				continue;
			/* (Halo 3's full-screen HUD font; else the stroke font, its caps 12 units high) */
			/* (a number starts at its point, its baseline 13 units over it - level with its bar's marker -, as the
			360's frames show; the lines end at theirs) */
			origin = item->placement.origin[0];
			if (h3_hud_setting("HALO_H3_HUD_LOG") && (game_time_get() % 60) == 0)
				platform_log("h3 hud: score text %d (input %d) at %.1f %.1f origin %.1f %.1f font %d", (int)text[0], (int)item->render.input, x, y,
					item->placement.origin[0], item->placement.origin[1], (int)item->font);
			if (item->render.input == CHUD_INPUT_SCORE_FRIENDLY || item->render.input == CHUD_INPUT_SCORE_ENEMY)
			{
				/* (a score: Halo 3's HUD-numbers font as the ammo's, leaning with the curve, ending 8.6 units right of
				its point - growing to the left as it gets longer -, its baseline 13.3 over it, level with its bar's marker) */
				if (number_draw(ascii, 6, x + 8.6f, y - 13.3f, 1.0f, fabsf(scale[1]), output_color(&item->render, 0), 1.0f))
					continue;
				origin = -1.0f;
				y -= 13.0f;
			}
			/* (the time left: Halo 3's HUD-numbers font, ending at its point, its baseline 8 units over it) */
			if (item->string_id && item->string_id == h3_hud.scoreboard_time_string)
			{
				for (k = 0; text[k] && k < (int)sizeof(ascii) - 1; k++)
					ascii[k] = text[k] < 0x80 ? (char)text[k] : '?';
				ascii[k] = 0;
				if (number_draw(ascii, 6, x, y - 8.0f, 1.0f, fabsf(scale[1]), output_color(&item->render, 0), 1.0f))
					continue;
			}
			if (h3_hud_scoreboard_text_draw(text, 6, x, y, origin, fabsf(scale[1]), output_color(&item->render, 0), h3_hud_fade))
				continue;
			tall = 12.0f * fabsf(scale[1]);
			for (k = 0; text[k] && k < (int)sizeof(ascii) - 1; k++)
				ascii[k] = text[k] < 0x80 ? (char)text[k] : '?';
			ascii[k] = 0;
			text_draw(ascii, x - 0.5f * (origin + 1.0f) * text_width(ascii, tall), y - tall, tall,
				output_color(&item->render, 0), 1.0f);
		}
	}
	h3_hud_score_display_drawn = FALSE;
	return TRUE;
}

/* the score meter (multiplayer: Slayer, CTF and the others): Halo 3's sits
in the bottom right corner, two bars - the player's (or his team's) score
under the leader's (or, when he leads, the next best's) -, each filled to
its share of the score to win and its number beside it. The map's own
score widgets are not read yet: this is drawn with this HUD's stroke font
and flat bars, in the team's colour (red, blue) in team games, the player's
own white over the leader's grey otherwise. HALO_H3_HUD_SCORE=0: none */
static void score_meter_draw(short local_player_index)
{
	long player_index = local_player_get_player_index(local_player_index);
	struct player_datum *me = player_index != NONE ? player_try_and_get(player_index) : NULL;
	long goal = global_variant.universal_variant.score_to_win, scores[2], best_other = NONE, most;
	boolean teams = global_variant.universal_variant.teams &&
		!__extension__ ({ boolean h3_gametypes_scored_by_player(void); h3_gametypes_scored_by_player(); });
	float colors[2][3] = { { 1.0f, 1.0f, 1.0f }, { 0.55f, 0.55f, 0.55f } };
	float right = h3_hud.view_width - 30.0f, bottom = h3_hud.resolution[1] - 40.0f, bar = 150.0f, tall = 14.0f;
	int row;

	if (!me || !game_engine || !game_engine->get_player_score || score_display_draw(local_player_index))
		return;
	{
		char const *off = h3_hud_setting("HALO_H3_HUD_SCORE");

		if (off && !atoi(off))
			return;
	}
	if (teams)
	{
		long team;
		static float const team_colors[8][3] = {
			{ 0.85f, 0.15f, 0.12f }, { 0.20f, 0.40f, 0.95f }, { 0.25f, 0.8f, 0.25f }, { 0.95f, 0.85f, 0.2f },
			{ 0.6f, 0.3f, 0.9f }, { 0.95f, 0.55f, 0.15f }, { 0.6f, 0.4f, 0.2f }, { 0.95f, 0.5f, 0.7f } };

		scores[0] = game_engine_get_team_score(me->team_index);
		for (team = 0; team < 8; team++)
		{
			long s;

			if (team == me->team_index || !score_meter_team_present(team))
				continue;
			s = game_engine_get_team_score(team);
			if (best_other == NONE || s > scores[1])
				scores[1] = s, best_other = team;
		}
		if (me->team_index >= 0 && me->team_index < 8)
			memcpy(colors[0], team_colors[me->team_index], sizeof(colors[0]));
		if (best_other != NONE)
			memcpy(colors[1], team_colors[best_other], sizeof(colors[1]));
	}
	else
	{
		struct data_iterator iterator;
		struct player_datum *other;

		scores[0] = game_engine->get_player_score(player_index, _get_score_individual);
		data_iterator_new(&iterator, player_data);
		while ((other = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			long s;

			if (iterator.datum_index == player_index)
				continue;
			s = game_engine->get_player_score(iterator.datum_index, _get_score_individual);
			if (best_other == NONE || s > scores[1])
				scores[1] = s, best_other = iterator.datum_index;
		}
	}
	if (best_other == NONE)
		scores[1] = 0;
	/* (King of the Hill's and a timed Oddball's scores are ticks held: shown in seconds, as Halo 3's points are, against
	the goal in seconds - a game of Halo 3's lobby counts its score to win in seconds (h3_net_score_seconds), any
	other in this engine's minutes) */
	if (global_variant.game_engine_index == game_engine_king ||
		(global_variant.game_engine_index == game_engine_oddball &&
			global_variant.game_engine_variant.oddball.oddball_ball_type != 2 /* (_oddball_terminator: scored by kills) */))
	{
		int h3_net_score_seconds(void);

		scores[0] /= TICKS_PER_SECOND;
		scores[1] /= TICKS_PER_SECOND;
		if (!h3_net_score_seconds())
			goal *= 60;
	}
	most = goal > 0 ? goal : MAX(MAX(scores[0], scores[1]), 1);
	/* (the top row the other's, the bottom row the player's) */
	for (row = 0; row < 2; row++)
	{
		long score = scores[row ? 0 : 1];
		float const *rgb = colors[row ? 0 : 1];
		float y1 = bottom - (row ? 0.0f : tall + 7.0f), y0 = y1 - tall, share = PIN((float)score / (float)most, 0.0f, 1.0f);
		pixel32 fill = 0xD0000000UL | ((pixel32)(255.0f * rgb[0]) << 16) | ((pixel32)(255.0f * rgb[1]) << 8) | (pixel32)(255.0f * rgb[2]);
		char text[16];

		if (!row && best_other == NONE)
			continue;
		rectangle_draw(right - bar - 1.5f, y0 - 1.5f, right + 1.5f, y1 + 1.5f, 0x90A0A0A0UL);
		rectangle_draw(right - bar, y0, right, y1, 0xB0101418UL);
		rectangle_draw(right - bar, y0, right - bar + bar * share, y1, fill);
		snprintf(text, sizeof(text), "%ld", score);
		text_draw(text, right - bar - 10.0f - 0.75f * tall * (float)strlen(text), y0 + 1.0f, tall - 2.0f, rgb, 1.0f);
	}
}

static boolean state_holds(unsigned short const *wanted, unsigned short const *state)
{
	int k;

	for (k = 0; k < CHUD_STATE_WORDS; k++)
	{
		if (wanted[k] && !(wanted[k] & state[k]))
			return FALSE;
	}
	return TRUE;
}

/* a zoomed weapon's scope drawn this frame: the shield bar, the motion tracker and the score's corner
gone, as retail's zoomed frames - none of their widgets carries a zoom state, so the rule is the special HUD types
(3 the shield meter, 6 the motion tracker; INFERRED that it is by type) */
static boolean h3_hud1_zoomed;
/* the scope under the rest of the HUD: 1 its zoom-only items alone (drawn first), 2 the rest; 0 all */
static int h3_hud1_pass;

/* whether an item is a scope's - drawn in the zoomed states alone */
static boolean h3_hud1_scope_item(struct chud_widget const *widget, struct chud_item const *item)
{
	unsigned short zoom = item->state[CHUD_STATE_ZOOM] ? item->state[CHUD_STATE_ZOOM] : widget->state[CHUD_STATE_ZOOM];

	return zoom && !(zoom & 1);
}

/* a HUD text's font: it names it in the HUD's own order, here the font package's ids in that order */
static short hud_text_font(short font)
{
	static short const hud_fonts[] = { 6, 5, 0, 1, 2, 3, 4, 7, 8, 9, 10 };

	return font >= 0 && font < (short)NUMBEROF(hud_fonts) ? hud_fonts[font] : 4;
}

/* a number text shown as a time (its flags: bit 0 a number, the scalar its string names - "chud_out_a" the first -, and
the time bit - 12 in an Xbox 360 map, 13 in MCC's, whose text flags count one more from there): minutes and seconds,
hours before them when there are any, each two digits. An Xbox 360 map's text flags are not in the layout read (its
tags' translation to MCC's leaves them out), so its film bar's two texts are taken as the times MCC's same texts
are flagged: STAND-IN until the flags are read. FALSE: not such a text */
static boolean film_time_text(struct chud_item const *item, float value, char *text, size_t size)
{
	long whole = (long)MAX(value, 0.0f), hours = whole / 3600, minutes = whole / 60 % 60, seconds = whole % 60;

	if (!h3_hud.x360 && (item->flags & (FLAG(0) | FLAG(13))) != (FLAG(0) | FLAG(13)))
		return FALSE;
	if (hours)
		snprintf(text, size, "%02ld:%02ld:%02ld", hours, minutes, seconds);
	else
		snprintf(text, size, "%02ld:%02ld", minutes, seconds);
	return TRUE;
}

/* a film bar's time at its point: Halo 3's font of the text, a font pixel a canvas
unit times the text's scale, the line placed by its origin - across: -1 from the point, 0 centred on it, 1 ending at
it; down: its box, the font's ascent and descent, likewise -, in its first output colour. INFERRED: the placing by the
origin (as the HUD's numbers'), not measured for these texts. Without Halo 3's fonts - MCC's files - this port's face,
its capitals (11 of its pixels) 15 units tall, as tall as Halo 3's font draws these digits from an Xbox 360's files on
this engine: STAND-IN */
static void film_time_draw(struct chud_item const *item, char const *text, float x, float y, float size, float alpha)
{
	short font = hud_text_font(item->font);
	float const *rgb = output_color(&item->render, 0);
	float high = (float)(h3_font_ascent(font) + h3_font_descent(font)) * size;
	float top = y - 0.5f * (item->placement.origin[1] + 1.0f) * high;

	if (h3_font_ready() && text_steps_draw(text, font, x, top + (float)h3_font_ascent(font) * size, item->placement.origin[0], size, rgb, alpha, 0.0f))
		return;
	if (h3_font_has(H3_FONT_OURS, L'0'))
	{
		wchar_t wide[16];
		float cx, cy, lx, ly, pixels, measure;
		long count;

		for (count = 0; text[count] && count < (long)NUMBEROF(wide) - 1; count++)
			wide[count] = (wchar_t)(unsigned char)text[count];
		wide[count] = 0;
		h3_hud_warp(x, y, &cx, &cy);
		h3_hud_warp(x, y + 10.0f, &lx, &ly);
		pixels = size * (15.0f / 11.0f) * (ly - cy) / 10.0f;
		measure = h3_font_measure(H3_FONT_OURS, wide, count) * pixels;
		/* (its box here its capitals) */
		h3_font_draw(H3_FONT_OURS, wide, count, cx - 0.5f * (item->placement.origin[0] + 1.0f) * measure,
			cy + (1.0f - 0.5f * (item->placement.origin[1] + 1.0f)) * 11.0f * pixels, pixels, h3_hud_parts_color(rgb, alpha, FALSE), 0);
	}
	/* (no face at all: the HUD's stroke digits, as its numbers') */
	else
		text_draw(text, x - 0.5f * (item->placement.origin[0] + 1.0f) * text_width(text, 9.0f * size),
			y - 0.5f * (item->placement.origin[1] + 1.0f) * 9.0f * size, 9.0f * size, rgb, alpha);
}

/* a HUD's widgets drawn for the player's values */
static void definition_draw(short local_player_index, long definition, struct chud_values *values)
{
	struct chud_definition const *d = &h3_hud.definitions[definition];
	boolean log = h3_hud_setting("HALO_H3_HUD_LOG") && (game_time_get() % 60) == 0;
	/* (the widgets' animations played, h3_hud_anims.c: a widget whose states do not hold is still asked - it may
	be leaving) */
	boolean animated = h3_hud_anims_enabled() && !h3_hud.odst;
	long w, i;

	for (w = d->first_widget; w < d->first_widget + d->widget_count; w++)
	{
		struct chud_widget const *widget = &h3_hud.widgets[w];
		boolean widget_shown, objective, survival_line = FALSE;
		wchar_t const *objective_words = NULL;

		/* (the HUD's start-up wipe: lines only its animation shows right) */
		if (!animated && !strncmp(widget->name, "init_wipe", 9))
			continue;
		/* (a game-start card: its collections for this game, intro_draw) */
		if (definition == h3_hud_intro_drawing && !intro_collection_wanted(widget->name))
			continue;
		/* (ODST: the widgets that "die on active" are its start-up lines; not Firefight's score display's) */
		if (h3_hud.odst && (widget->base_flags & 1) && definition != h3_hud.survival_definition)
			continue;
		widget_shown = state_holds(widget->state, values->state);
		/* (the mission's objective line - the collection "campaign_objectives", a bar and its words -: its state
		is the line's being up, h3_campaign_text.c; its animations fade it in and out) */
		objective = !strcmp(widget->name, "campaign_objectives");
		if (objective)
			widget_shown = h3_campaign_text_line(&objective_words);
		/* (ODST Firefight's line - survival_state, a yellow bar and its words -: up while an event of the scripts' is,
		h3_survival.c, its words the map's English for the event's string id) */
		else if (h3_hud.odst && !strncmp(widget->name, "survival_state", 14))
		{
			static wchar_t survival_words[64];
			long event = h3_survival_event_shown(NULL);
			char const *words = event >= 0 && event < (long)NUMBEROF(h3_hud.survival_event_words) ? h3_hud.survival_event_words[event] : "";
			long k;

			if (widget_shown && words[0])
			{
				long n = 0;

				/* (its token: the bonus round's target, the scripts') */
				for (k = 0; words[k] && n < (long)NUMBEROF(survival_words) - 1; k++)
				{
					if (!strncmp(words + k, "#bonus_round_target_score", 25))
					{
						char number[16];
						int d;

						snprintf(number, sizeof(number), "%ld", h3_survival_state()->bonus_target);
						for (d = 0; number[d] && n < (long)NUMBEROF(survival_words) - 1; d++)
							survival_words[n++] = (wchar_t)number[d];
						k += 24;
						continue;
					}
					survival_words[n++] = (wchar_t)(unsigned char)words[k];
				}
				/* (its trailing space left out) */
				while (n > 0 && survival_words[n - 1] == L' ')
					n--;
				survival_words[n] = 0;
				objective_words = survival_words;
				survival_line = TRUE;
			}
			else
				widget_shown = FALSE;
		}
		if (!widget_shown && !animated)
		{
			if (log)
				platform_log("h3 hud: %s/%s: not in this state", d->name, widget->name);
			continue;
		}
		if (h3_hud1_zoomed && (widget->special == 3 || widget->special == 6))
			continue;
		values->grenade = widget->placement.present && widget->placement.anchor >= CHUD_ANCHOR_GRENADE_A &&
			widget->placement.anchor <= CHUD_ANCHOR_GRENADE_D ? (short)(widget->placement.anchor - CHUD_ANCHOR_GRENADE_A) : NONE;
		for (i = widget->first_item; i < widget->first_item + widget->item_count; i++)
		{
			struct chud_item *item = &h3_hud.items[i];
			float x, y, scale[2], alpha = 1.0f, grow[2] = { 1.0f, 1.0f };
			struct h3_hud_anim_pose pose;
			boolean posed = FALSE;

			boolean item_holds = objective ? widget_shown : state_holds(item->state, values->state);

			h3_hud_objective_line = objective;
			/* (the film bar's layer: the flat pass - the mission's objective line is of the same layer, laid as measured) */
			h3_hud_flat_pass = definition == h3_hud.saved_film_definition &&
				(item->layer == CHUD_LAYER_PARENT ? widget->layer : item->layer) == CHUD_LAYER_FLAT;
			if (!item_wanted(widget, item) || (!animated && !item_holds) || !item_point(widget, item, &x, &y, scale))
				continue;
			if (h3_hud1_pass && (h3_hud1_pass == 1) != h3_hud1_scope_item(widget, item))
				continue;
			/* (tests only: HALO_HUD1_NO_MASK=1 the scopes' masks not drawn - their darkening measured against it) */
			if ((item->flags & 7) == 7 && h3_hud_setting("HALO_HUD1_NO_MASK"))
				continue;
			values->flash = 0.0f;
			/* (its animations: where they put it, how large and how clear, its flash; a scope's parts come as
			hud1_zoom.c times them, not by their own) */
			if (animated && item->anim != NONE && !(h3_hud1_enabled() && h3_hud1_scope_item(widget, item)))
			{
				float externals[2];
				float const *parent = !item->placement.present || item->placement.anchor == CHUD_ANCHOR_PARENT ? widget->placement.scale : grow;
				boolean flashing = (((item->state[CHUD_STATE_GRENADES] | widget->state[CHUD_STATE_GRENADES]) & values->warnings[0]) ||
					((item->state[CHUD_STATE_AMMUNITION] | widget->state[CHUD_STATE_AMMUNITION]) & values->warnings[1]));

				externals[0] = input_fraction(item->render.input, values);
				externals[1] = input_fraction(item->render.range_input, values);
				if (!h3_hud_anims_widget(item->anim, widget_shown && item_holds, flashing, values->grenade, externals,
					(item->base_flags & 8) != 0, (widget->base_flags & 1) != 0, &pose))
					continue;
				posed = TRUE;
				/* (its position is to the right and up; the film bar's the other way across - Halo 3 adds an animation's
				position to the sprite's own origin, so the sprite goes against it: the film's arrow runs the bar's 400 units
				from its left end on a track of 0 to -400. The HUD's other animations keep the way they were laid: to check) */
				x += (h3_hud_flat_pass ? -1.0f : 1.0f) * pose.position[0] * parent[0];
				y -= pose.position[1] * parent[1];
				grow[0] = fabsf(pose.scale[0]);
				grow[1] = fabsf(pose.scale[1]);
				alpha = pose.alpha;
				values->flash = floorf(16.0f * PIN(pose.flash, 0.0f, 1.0f) + 0.5f) / 16.0f;
			}
			else if (!widget_shown || !item_holds)
				continue;
			/* (a grenade kind the player has none of: dimmed - Halo 3's
			"dim_lines" animation, here a plain third) */
			else if (values->grenade != NONE && values->grenade_counts[values->grenade] <= 0)
				alpha = 0.35f;
			if (posed)
				;
			/* (Firefight's line: its parts rest clear - its animations bring them in, not played on ODST's HUD -: up whole
			while the event is, faded in over its first quarter second and out over its last half) */
			else if (survival_line)
			{
				long age = 0;

				h3_survival_event_shown(&age);
				alpha *= PIN(MIN((float)age / 8.0f, (float)(120 - age) / 15.0f), 0.0f, 1.0f);
			}
			else if (h3_hud.odst)
				alpha *= item->rest_alpha;
			/* (the widget's alpha scale on Simple and Really Simple sprites - the helmet's edges 0.25; where the scale is
			read from is INFERRED, see animation_rest_read's caller. INFERRED: the meters keep none (none was measured on them,
			so none is applied); not the scopes' items, not an item whose rest is clear: those are the flashes, whose animations
			this HUD does not play) */
			else if (h3_pv1_enabled() && item->rest_alpha > 0.0f && !h3_hud1_scope_item(widget, item) &&
				(item->render.shader == CHUD_SHADER_SIMPLE || item->render.shader == 24))
				alpha *= item->rest_alpha;
			/* (the objective line's words: the font's own steps at the text's scale, the line's box - the font's ascent and
			descent - placed by the text's origin about its point, centred across as measured; white as its shader's colour.
			Without Halo 3's fonts - MCC's files - this port's small-text face, sized to stand as tall: STAND-IN) */
			if (item->kind == CHUD_ITEM_TEXT && item->objective_text)
			{
				short font = hud_text_font(item->font);
				float size = fabsf(scale[1]) * grow[1], high, top;

				if (!objective_words || !objective_words[0])
					continue;
				high = (float)(h3_font_ascent(font) + h3_font_descent(font)) * size;
				top = y - 0.5f * (item->placement.origin[1] + 1.0f) * high;
				if (!wide_steps_draw(objective_words, font, x, top + (float)h3_font_ascent(font) * size, 0.0f, size, output_color(&item->render, 0),
					alpha, 0.0f) && h3_font_has(H3_FONT_OURS, L'A'))
				{
					/* (no font of Halo 3's: this port's face - capitals 11 of its pixels, the line's font's 20 -, one
					straight line centred where the curve puts the point, as large as the curve makes the canvas there) */
					float middle = top + 0.5f * high, cx, cy, lx, ly, pixels, measure;
					long count = (long)wcslen(objective_words);

					h3_hud_warp(x, middle, &cx, &cy);
					h3_hud_warp(x, middle + 10.0f, &lx, &ly);
					pixels = size * (20.0f / 11.0f) * (ly - cy) / 10.0f;
					measure = h3_font_measure(H3_FONT_OURS, objective_words, count) * pixels;
					h3_font_draw(H3_FONT_OURS, objective_words, count, cx - 0.5f * measure, cy + 5.5f * pixels, pixels,
						h3_hud_parts_color(output_color(&item->render, 0), alpha, FALSE), 0);
				}
				continue;
			}
			if (item->kind == CHUD_ITEM_TEXT && (definition == h3_hud.scoreboard_definition || definition == h3_hud_intro_drawing))
				continue;
			if (item->kind == CHUD_ITEM_TEXT)
			{
				char text[16];
				float value = input_value(item->render.input, values);

				scale[0] *= grow[0];
				scale[1] *= grow[1];

				/* (a number: the strings' "chud_out_a" is the input's value; the
				pickups' counts are not shown) */
				/* (Forge's label - the sandbox's "BUDGET" over its meter -: its string's
				words, the map's English, in capitals) */
				if (item->render.input == CHUD_INPUT_ZERO && item->string_id && definition == h3_hud.sandbox_definition)
				{
					char words[48];
					int c;

					if (!h3_forge_ui_string(item->string_id, words, sizeof(words)))
						continue;
					for (c = 0; words[c]; c++)
						if (words[c] >= 'a' && words[c] <= 'z')
							words[c] = (char)(words[c] - 'a' + 'A');
					/* (right-justified at its point, which is its baseline: over the meter's right end,
					as Halo 3's) */
					text_draw(words, x - text_width(words, 9.0f * fabsf(scale[1])), y - 9.0f * fabsf(scale[1]), 9.0f * fabsf(scale[1]),
						output_color(&item->render, 0), alpha);
					if (log)
						platform_log("h3 hud: %s/%s/%s: \"%s\" at %.0f %.0f", d->name, widget->name, item->name, words, x, y);
					continue;
				}
				/* (a scope's words - "5x", "10x", "DIST / ELEV" - its string's, the map's English, in its
				output colour; right-justified at its point where its origin is its right, else from it) */
				if (h3_hud1_enabled() && item->render.input == CHUD_INPUT_ZERO && item->string_id &&
					(item->state[CHUD_STATE_ZOOM] & 6) && !(item->state[CHUD_STATE_ZOOM] & 1))
				{
					char words[48];
					float tall = 9.0f * fabsf(scale[1]);

					if (!h3_forge_ui_string(item->string_id, words, sizeof(words)))
						continue;
					text_draw(words, item->placement.origin[0] > 0.0f ? x - text_width(words, tall) : x, y - 0.5f * tall, tall,
						output_color(&item->render, 0), alpha);
					continue;
				}
				/* (the film bar's times - a number shown as a time, "02:15") */
				if (definition == h3_hud.saved_film_definition)
				{
					if (film_time_text(item, value, text, sizeof(text)))
						film_time_draw(item, text, x, y, fabsf(scale[1]), alpha);
					continue;
				}
				if ((item->render.input == CHUD_INPUT_PICKUP && !posed) || item->render.input == CHUD_INPUT_ZERO)
					continue;
				/* (Firefight's: the score, the set and the lives shown; the timer - no time limit read -, the score's
				changes, the other players', the skulls' multiplier and the lives given are not kept: not shown) */
				if (definition == h3_hud.survival_definition && item->render.input != CHUD_INPUT_ODST_SURVIVAL_SCORE_1 &&
					item->render.input != CHUD_INPUT_ODST_SURVIVAL_SET && item->render.input != CHUD_INPUT_ODST_SURVIVAL_LIVES &&
					item->render.input != CHUD_INPUT_ODST_SURVIVAL_BONUS_TIME && item->render.input != CHUD_INPUT_ODST_SURVIVAL_BONUS_SCORE)
					continue;
				snprintf(text, sizeof(text), "%ld", (long)(value + 0.5f));
				/* (the bonus round's time left: "0:42", rounded up) */
				if (definition == h3_hud.survival_definition && item->render.input == CHUD_INPUT_ODST_SURVIVAL_BONUS_TIME)
				{
					long seconds = (long)ceilf(value);

					snprintf(text, sizeof(text), "%ld:%02ld", seconds / 60, seconds % 60);
				}
				/* (Forge's money left: "$2317", as Halo 3's budget meter) */
				if (item->render.input == CHUD_INPUT_BUDGET_LEFT)
					snprintf(text, sizeof(text), "$%ld", (long)(value + 0.5f));
				/* (Halo 3's font 8 - the HUD's small numbers - has its cap top 6
				units under the text's point and caps 9 units high: the tag
				test's frames) */
				/* (Forge's money - the sandbox's - right-justified at its point, its baseline:
				left of the meter, as Halo 3's "$2317") */
				if (definition == h3_hud.sandbox_definition && item->render.input == CHUD_INPUT_BUDGET_LEFT)
					text_draw(text, x - text_width(text, 9.0f * fabsf(scale[1])), y - 9.0f * fabsf(scale[1]), 9.0f * fabsf(scale[1]),
						output_color(&item->render, 0), alpha);
				/* (a pickup's "+N": grown about the middle of the text as it is at rest) */
				else if (item->render.input == CHUD_INPUT_PICKUP)
				{
					float rest = 9.0f * fabsf(scale[1]) / grow[1], tall = 9.0f * fabsf(scale[1]);
					float middle_x, middle_y;

					float const *rgb = output_color(&item->render, 0);
					float faded[3];
					int c;

					snprintf(text, sizeof(text), "+%ld", (long)(value + 0.5f));
					middle_x = x + 0.5f * text_width(text, rest);
					middle_y = y + 6.0f * scale[1] / grow[1] + 0.5f * rest;
					/* (it fades out as the original's does, its shown colour by its alpha over what is behind: the colour
					whose stored value, premultiplied, is alpha x the stored value of its own) */
					for (c = 0; c < 3; c++)
					{
						float low = 0.0f, high = rgb[c], goal = alpha * hud_encode(rgb[c]);
						int step;

						for (step = 0; step < 20 && alpha > 0.0f && hud_premultiplied() && h3_hud_gamma(); step++)
						{
							float mid = 0.5f * (low + high);

							if (hud_encode(alpha * mid) < goal)
								low = mid;
							else
								high = mid;
						}
						faded[c] = alpha > 0.0f && hud_premultiplied() && h3_hud_gamma() ? 0.5f * (low + high) : rgb[c];
					}
					/* (in Halo 3's font: centred on its point, grown about its middle - 7.5 units, half a digit, over
					its baseline) */
					if (!number_draw(text, item->font, x, y + (5.4f - 7.5f) * fabsf(scale[1]) / grow[1] + 7.5f * fabsf(scale[1]),
						0.0f, fabsf(scale[1]), faded, alpha))
						text_draw(text, middle_x - 0.5f * text_width(text, tall), middle_y - 0.5f * tall, tall, faded, alpha);
				}
				/* (Halo 3's font of the widget, centred on its point, its baseline 5.4 units under it) */
				else if (!number_draw(text, item->font, x, y + 5.4f * fabsf(scale[1]), 0.0f, fabsf(scale[1]), output_color(&item->render, 0), alpha))
					text_draw(text, x, y + 6.0f * scale[1], 9.0f * fabsf(scale[1]), output_color(&item->render, 0), alpha);
				if (log)
					platform_log("h3 hud: %s/%s/%s: \"%s\" at %.0f %.0f, font %d flags %lx origin %.1f %.1f scale %.2f %.2f", d->name, widget->name, item->name, text, x, y,
						(int)item->font, (unsigned long)item->flags, item->placement.origin[0], item->placement.origin[1], scale[0], scale[1]);
			}
			else
			{
				/* (its animations' scale is about its point; its texture is made at its size at rest) */
				float wide = (float)item->crop_width * fabsf(scale[0]) * grow[0], high = (float)item->crop_height * fabsf(scale[1]) * grow[1];
				float x0 = x - 0.5f * (item->placement.origin[0] + 1.0f) * wide, y0 = y - 0.5f * (item->placement.origin[1] + 1.0f) * high;

				if (h3_hud.odst && item->slides && item->crop)
				{
					/* (the compass: the strip's window slid by the heading) */
					if (!item_bake(item, values, (long)(wide / item->window[0] * h3_hud.view_scale + 0.5f), (long)(high * h3_hud.view_scale + 0.5f)))
						continue;
					item_draw_window(item, x0, y0, x0 + wide, y0 + high, input_value(item->render.input, values), alpha);
					continue;
				}
				{
					/* (the time the sprites' making takes, for the animations' log: a flash makes its sprite again) */
					double made = h3_hud_anims_clock();
					boolean baked = item->crop && item_bake(item, values, (long)(wide / grow[0] * h3_hud.view_scale + 0.5f),
						(long)(high / grow[1] * h3_hud.view_scale + 0.5f));

					h3_hud_anims_measure(made);
					if (!baked)
						continue;
				}
				if (posed)
				{
					item_turn[0] = pose.rotation[0];
					item_turn[1] = x;
					item_turn[2] = y;
					if (pose.textured)
					{
						item_window[0] = PIN(pose.texture_offset[0], 0.0f, 1.0f);
						item_window[1] = PIN(pose.texture_offset[1], 0.0f, 1.0f);
						item_window[2] = PIN(pose.texture_scale[0], 0.0f, 1.0f - item_window[0]);
						item_window[3] = PIN(pose.texture_scale[1], 0.0f, 1.0f - item_window[1]);
					}
				}
				item_draw_rectangle(item, x0, y0, x0 + wide, y0 + high, scale[0] < 0.0f, scale[1] < 0.0f, alpha);
				/* (flag 0: drawn again mirrored about its point - the helmet's
				other corner) */
				if (item->flags & 1)
					item_draw_rectangle(item, 2.0f * x - x0 - wide, y0, 2.0f * x - x0, y0 + high, !(scale[0] < 0.0f), scale[1] < 0.0f, alpha);
				/* (flag 1 drawn again mirrored about its point up and down - with flag 0 into all four quarters,
				a scope's mask -; flag 2 the sprite's far corner texel out to the screen's edges round them - the mask's
				darkening past the bitmap. INFERRED meanings of the flags: what the scope items carry, 7 the masks, 1 and 2
				their paired marks) */
				if (h3_hud1_enabled() && (item->flags & 2))
				{
					float my0 = 2.0f * y - y0 - high;

					item_draw_rectangle(item, x0, my0, x0 + wide, my0 + high, scale[0] < 0.0f, !(scale[1] < 0.0f), alpha);
					if (item->flags & 1)
						item_draw_rectangle(item, 2.0f * x - x0 - wide, my0, 2.0f * x - x0, my0 + high, !(scale[0] < 0.0f), !(scale[1] < 0.0f), alpha);
				}
				if (h3_hud1_enabled() && (item->flags & 7) == 7)
					item_draw_beyond(item, x0, y0, wide, high, 2.0f * x, 2.0f * y, alpha);
				item_turn[0] = 0.0f;
				item_window[0] = item_window[1] = 0.0f;
				item_window[2] = item_window[3] = 1.0f;
				if (log)
					platform_log("h3 hud: %s/%s/%s: shader %d at %.1f %.1f, %.0f x %.0f (sprite %ldx%ld), input %d range %d scalars %d %d %d %d %d %d",
						d->name, widget->name, item->name, (int)item->render.shader, x0, y0, wide, high, item->crop_width, item->crop_height,
						(int)item->render.input, (int)item->render.range_input, (int)item->render.output_scalar[0], (int)item->render.output_scalar[1],
						(int)item->render.output_scalar[2], (int)item->render.output_scalar[3], (int)item->render.output_scalar[4],
						(int)item->render.output_scalar[5]);
				/* this engine's blips on Halo 3's motion sensor: its disc's middle */
				if (widget->special == 6 && i == widget->first_item && !h3_hud.odst)
				{
					point2d point;
					float sx, sy;

					h3_hud_warp(x0 + 0.5f * wide, y0 + 0.5f * high, &sx, &sy);
					point.x = (short)(sx + 0.5f);
					point.y = (short)(sy + 0.5f);
					/* (Halo 3's contacts on its disc, h3_hud_tracker.c; else this engine's motion sensor) */
					if (!h3_hud_tracker_draw(local_player_index, alpha))
					{
						/* (the map's ping is played: the engine's sweep is not drawn over it) */
						h3_hud_anims_sensor(animated);
						motion_sensor_draw_screen(local_player_index, local_player_count() > 1, &point);
						h3_hud_anims_sensor(FALSE);
					}
					/* (a radar jammer's false contacts, h3_equipment.c: the
					disc's own points, the enemy's red) */
					{
						float noise[32][2];
						short n = h3_equipment_sensor_noise(local_player_index, noise, 32), q;

						for (q = 0; q < n && h3_hud.white; q++)
						{
							float cx = x0 + 0.5f * wide * (1.0f + 0.85f * noise[q][0]), cy = y0 + 0.5f * high * (1.0f + 0.85f * noise[q][1]);
							float size = 0.03f * wide, corners[4][2];

							h3_hud_warp(cx - size, cy - size, &corners[0][0], &corners[0][1]);
							h3_hud_warp(cx + size, cy - size, &corners[1][0], &corners[1][1]);
							h3_hud_warp(cx + size, cy + size, &corners[2][0], &corners[2][1]);
							h3_hud_warp(cx - size, cy + size, &corners[3][0], &corners[3][1]);
							quad_draw(h3_hud.white, (float const (*)[2])corners, 0.5f, 0.5f, 0.5f, 0.5f, 0xE0FF3020UL, FALSE);
						}
					}
				}
			}
		}
		h3_hud_objective_line = FALSE;
		h3_hud_flat_pass = FALSE;
	}
}

/* the HUD of a weapon of this engine's: its tag's name holds Halo 3's
("h2\\weapons\\h3_assault_rifle ...": h3_weapons.c); NONE none */
static long weapon_definition(long definition_index)
{
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL, *at;
	char token[48];
	long k, n = 0;

	if (name && h3_hud.odst && !strstr(name, "h3_"))
	{
		/* (ODST: its own weapons are not made yet - the player holds the kit's
		stand-in rifle and pistol -, and a stand-in is shown by the HUD of the
		ODST weapon of its kind: the assault rifle's, the Automag's, the
		silenced SMG's. HALO_ODST_HUD_STANDIN=0: this engine's weapon HUD for them) */
		static char const *const kinds[][2] = { { "assault", "assault_rifle" }, { "magnum", "automag" }, { "pistol", "automag" }, { "smg", "smg_silenced" } };

		if (h3_hud_setting("HALO_ODST_HUD_STANDIN") && !atoi(h3_hud_setting("HALO_ODST_HUD_STANDIN")))
			return NONE;
		for (n = 0; n < (long)NUMBEROF(kinds); n++)
		{
			if (!strstr(name, kinds[n][0]))
				continue;
			for (k = 0; k < h3_hud.weapon_count; k++)
			{
				if (!strcmp(h3_hud.weapons[k].name, kinds[n][1]))
					return h3_hud.weapons[k].definition;
			}
		}
		return NONE;
	}
	if (!name || !(at = strstr(name, "h3_")))
		return NONE;
	for (at += 3; *at && *at != ' ' && *at != '\\' && n < (long)sizeof(token) - 1; at++)
		token[n++] = *at;
	token[n] = 0;
	for (k = 0; k < h3_hud.weapon_count; k++)
	{
		if (!strcmp(h3_hud.weapons[k].name, token))
			return h3_hud.weapons[k].definition;
	}
	return NONE;
}

/* (FALSE: the weapon has no Halo 3 HUD - a stand-in of the kit's) */
static boolean weapon_draw_hud(short local_player_index, long weapon_index, long hud, struct chud_values *values, unsigned short place);

static boolean weapon_draw(short local_player_index, long weapon_index, struct chud_values *values, unsigned short place)
{
	struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;

	return weapon && weapon_draw_hud(local_player_index, weapon_index, weapon_definition(weapon->definition_index), values, place);
}

/* a weapon's values drawn by the Halo 3 HUD hud (NONE: FALSE, none) */
static boolean weapon_draw_hud(short local_player_index, long weapon_index, long hud, struct chud_values *values, unsigned short place)
{
	struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;
	struct weapon_definition *definition;
	boolean magazine;

	if (!weapon || hud == NONE)
		return FALSE;
	definition = weapon_definition_get(weapon->definition_index);
	magazine = definition->weapon.magazines.count > 0 && definition->weapon.heat_loss_per_second <= 0.0f;
	values->clip = (float)weapon->weapon.magazines[0].rounds_loaded;
	values->total = (float)weapon->weapon.magazines[0].rounds_total;
	values->heat = weapon->weapon.heat;
	values->battery = 1.0f - weapon->weapon.age;
	values->state[CHUD_STATE_WEAPON_PLACE] = place;
	/* (the weapon's kind of ammunition: rounds - bits 0 and 1 -, or a battery
	- 4, 5 and 6; what Halo 3 sets of these when is the game's own) */
	values->state[CHUD_STATE_AMMUNITION] = magazine ? 0x0003 : 0x0070;
	/* (the animations': the weapon's warnings, and a pickup of rounds for it) */
	if (h3_hud_anims_enabled() && !h3_hud.odst)
	{
		struct chud_definition const *d = &h3_hud.definitions[hud];

		h3_hud_anims_weapon(weapon_index, (long)weapon->weapon.magazines[0].rounds_loaded + (long)weapon->weapon.magazines[0].rounds_total);
		values->warnings[1] = (unsigned short)(magazine ?
			(values->clip <= (float)d->low_clip ? 0x0001 : 0) | (values->clip <= 0.0f ? 0x0002 : 0) |
			(values->total <= (float)d->low_ammo ? 0x0004 : 0) | (values->total <= 0.0f ? 0x0008 : 0) :
			(100.0f * values->battery <= (float)d->low_battery ? 0x0010 : 0) | (values->battery <= 0.0f ? 0x0020 : 0) |
			((weapon->weapon.flags & 1) ? 0x0040 : 0));
		values->state[CHUD_STATE_AUTOAIM] = (unsigned short)(0x0001 | ((h3_hud_anims_pickups() & 0x10) ? 0x0002 : 0));
	}
	definition_draw(local_player_index, hud, values);
	return TRUE;
}

/* a vehicle of vehicle_seats_read's by its tag's last part; NONE none */
static long vehicle_find(char const *name)
{
	long v;

	for (v = 0; v < h3_hud.vehicle_count; v++)
	{
		if (!strcmp(h3_hud.vehicles[v].name, name))
			return v;
	}
	return NONE;
}

/* (h3_hud_draw) a seated unit's seat as the vehicles' tags give it (vehicle_seats_read): its own HUD (NONE none) and
whether its rider keeps his weapons. The made vehicle is named after its Halo 3 vehicle (h2\\vehicles\\warthog: warthog);
a seat the vehicle's own tag does not hold is one of the vehicles it attaches (the Warthog's gunner seat is its
turret's). FALSE: not seated, or a seat the tags do not hold (drawn as before). HALO_H3_HUD_SEATS=0: as before */
static boolean seat_hud_find(struct unit_datum const *unit, long *seat_hud, boolean *keeps_weapons)
{
	struct object_datum *vehicle;
	struct unit_definition const *definition;
	struct unit_seat const *seat;
	static char const *const stock[][2] =
	{
		{ "W-driver", "warthog_d" }, { "W-passenger", "warthog_p" }, { "W-gunner", "warthog_g" }, { "G-driver", "ghost_d" },
	};
	char const *name, *last, *label;
	long found = NONE, v, k, c;

	if ((h3_hud_setting("HALO_H3_HUD_SEATS") && !atoi(h3_hud_setting("HALO_H3_HUD_SEATS"))) ||
		unit->object.parent_object_index == NONE || unit->unit.parent_seat_index == NONE ||
		!(vehicle = object_try_and_get(unit->object.parent_object_index)) || !TEST_FLAG(_object_mask_unit, vehicle->object.type))
	{
		return FALSE;
	}
	definition = unit_definition_get(vehicle->definition_index);
	if (unit->unit.parent_seat_index < 0 || unit->unit.parent_seat_index >= definition->unit.seats.count ||
		!(name = tag_get_name(vehicle->definition_index)))
	{
		return FALSE;
	}
	seat = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, unit->unit.parent_seat_index, struct unit_seat);
	label = seat->label;
	/* (the made Warthog and Ghost keep their stand-in's labels for Halo 3's: h2_vehicles.c) */
	for (k = 0; k < (long)NUMBEROF(stock); k++)
	{
		if (!strcmp(label, stock[k][0]))
			label = stock[k][1];
	}
	last = strrchr(name, '\\');
	last = last ? last + 1 : name;
	if ((v = vehicle_find(last)) == NONE)
		return FALSE;
	/* (the seat on the vehicle itself, else on one it attaches) */
	for (c = -1; c < h3_hud.vehicles[v].child_count && found == NONE; c++)
	{
		long o = c < 0 ? v : vehicle_find(h3_hud.vehicles[v].children[c]);

		if (o == NONE)
			continue;
		for (k = h3_hud.vehicles[o].first_seat; k < h3_hud.vehicles[o].first_seat + h3_hud.vehicles[o].seat_count; k++)
		{
			if (!strcmp(h3_hud.seats[k].label, label))
			{
				found = k;
				break;
			}
		}
	}
	if (found == NONE)
		return FALSE;
	*seat_hud = h3_hud.seats[found].definition;
	*keeps_weapons = TEST_FLAG(h3_hud.seats[found].flags, CHUD_SEAT_FLAG_WEAPONS);
	return TRUE;
}

/* whether a weapon's Halo 3 HUD has scope items of its own (drawn in the zoomed states) - the stand-in screen
effect of the weapon's tag is left off only where they are */
boolean h3_hud1_weapon_has_scope(long weapon_index)
{
	struct weapon_datum *weapon = weapon_index != NONE ? weapon_try_and_get(weapon_index) : NULL;
	long hud, w, i;
	struct chud_definition const *d;

	if (!h3_hud.loaded || !weapon || (hud = weapon_definition(weapon->definition_index)) == NONE)
		return FALSE;
	d = &h3_hud.definitions[hud];
	for (w = d->first_widget; w < d->first_widget + d->widget_count; w++)
	{
		struct chud_widget const *widget = &h3_hud.widgets[w];

		for (i = widget->first_item; i < widget->first_item + widget->item_count; i++)
		{
			if (h3_hud1_scope_item(widget, &h3_hud.items[i]))
				return TRUE;
		}
	}
	return FALSE;
}

/* ---------- public code */

/* ---------- the game-start card

(hud-game-start GS-1..GS-8) The game type's card under the crosshair at the start of a multiplayer game - "Slayer /
Kill the enemy" with the game type's icon on a panel -: the map's own summary chud definition of the game type, its
FFA or team collections, drawn in the frames of the first 150 updates (5 s, the game engine's round-start period)
with no fade of its own and gone at once after. Its panel's middle reaches from cap to cap (GS-4); its two lines are
the strings its text widgets name, in Halo 3's HUD font along the helmet curve, the top-left of each at its point,
each pen step the glyph's advance and 1 unit more (fitted to the original's "Slayer" and "Kill the enemy"). Not drawn after a respawn. Not
yet: the sided one-flag card (offense / defense), the card in the dead view (GS-9), the team card's Meter
Single-Color shading measured (the team colour as its colour here). HALO_H3_HUD_INTRO=0: none */
enum
{
	H3_HUD_INTRO_UPDATES = 150
};

static void intro_draw(short local_player_index)
{
	char const *off = h3_hud_setting("HALO_H3_HUD_INTRO");
	struct chud_definition const *d;
	struct chud_values values;
	long which, definition, w, i;
	float saved[8];
	long saved_item[8];
	int saved_count = 0, k;

	/* (the frame drawn after update n is drawn at game time n + 1: updates 0..149 are game times 1..150) */
	if ((off && !atoi(off)) || !game_engine_running() || game_time_get() > H3_HUD_INTRO_UPDATES)
		return;
	switch (global_variant.game_engine_index)
	{
	case game_engine_ctf: which = H3_HUD_INTRO_CTF; break;
	case game_engine_slayer: which = H3_HUD_INTRO_SLAYER; break;
	case game_engine_oddball: which = H3_HUD_INTRO_ODDBALL; break;
	case game_engine_king: which = H3_HUD_INTRO_KING; break;
	case game_engine_bomb: which = H3_HUD_INTRO_ASSAULT; break;
	default: return;
	}
	if ((definition = h3_hud.intro_definitions[which]) == NONE || definition < 0 || definition >= h3_hud.definition_count)
		return;
	d = &h3_hud.definitions[definition];
	h3_hud_intro_teams = game_engine_has_teams();
	/* (its collections are picked by name; every state of theirs - the round-start period, the game's FFA or team,
	the team's side - taken as holding) */
	memset(&values, 0, sizeof(values));
	values.grenade = NONE;
	for (k = 0; k < CHUD_STATE_WORDS; k++)
		values.state[k] = 0xFFFF;
	/* (GS-4: the panel's middle - the one sprite stretched across, its help bitmap's centre half - from the left
	cap's inner edge to the right cap's: twice the caps' offset wide) */
	for (w = d->first_widget; w < d->first_widget + d->widget_count; w++)
	{
		struct chud_widget const *widget = &h3_hud.widgets[w];
		float reach = 0.0f;

		if (!intro_collection_wanted(widget->name))
			continue;
		for (i = widget->first_item; i < widget->first_item + widget->item_count; i++)
		{
			struct chud_item const *item = &h3_hud.items[i];

			if (item->kind == CHUD_ITEM_BITMAP && item->placement.present && fabsf(item->placement.origin[0]) > 0.5f &&
				fabsf(item->placement.offset[0]) > reach)
				reach = fabsf(item->placement.offset[0]);
		}
		for (i = widget->first_item; i < widget->first_item + widget->item_count && reach > 0.0f; i++)
		{
			struct chud_item *item = &h3_hud.items[i];

			if (item->kind == CHUD_ITEM_BITMAP && item->placement.present && fabsf(item->placement.origin[0]) < 0.5f &&
				item->placement.scale[0] > 4.0f && item->crop_width > 0 && saved_count < (int)NUMBEROF(saved_item))
			{
				saved_item[saved_count] = i;
				saved[saved_count++] = item->placement.scale[0];
				item->placement.scale[0] = 2.0f * reach / (float)item->crop_width;
			}
		}
	}
	h3_hud_intro_drawing = definition;
	definition_draw(local_player_index, definition, &values);
	h3_hud_intro_drawing = NONE;
	for (k = 0; k < saved_count; k++)
		h3_hud.items[saved_item[k]].placement.scale[0] = saved[k];
	/* (GS-6: the title and the description, the strings their widgets name, in the widget's font scaled by the
	widget, the text's top-left at its point - its baseline the font's ascent under it -; the title white (Simple:
	its colours a + c), the description the text shader's colour a) */
	for (w = d->first_widget; w < d->first_widget + d->widget_count; w++)
	{
		struct chud_widget const *widget = &h3_hud.widgets[w];

		if (!intro_collection_wanted(widget->name))
			continue;
		for (i = widget->first_item; i < widget->first_item + widget->item_count; i++)
		{
			struct chud_item const *item = &h3_hud.items[i];
			float x, y, scale[2], rgb[3];
			char words[96];
			wchar_t text[96];
			float const *a = output_color(&item->render, 0), *c = output_color(&item->render, 2);
			short font;

			if (item->kind != CHUD_ITEM_TEXT || !item->string_id || !item_point(widget, item, &x, &y, scale) ||
				!h3_forge_ui_string(item->string_id, words, sizeof(words)))
				continue;
			for (k = 0; words[k] && k < (int)NUMBEROF(text) - 1; k++)
				text[k] = (wchar_t)(unsigned char)words[k];
			text[k] = 0;
			for (k = 0; k < 3; k++)
				rgb[k] = item->render.shader == CHUD_SHADER_TEXT ? a[k] : fminf(1.0f, a[k] + c[k]);
			/* (their font reads 0 as the score display's do: the full-screen HUD font, 6 - conduit-18 -, as measured) */
			font = item->font > 0 ? item->font : 6;
			if (h3_hud_setting("HALO_H3_HUD_LOG") && (game_time_get() % 30) == 0)
				platform_log("h3 hud: card text \"%s\" font %d shader %d at %.1f %.1f scale %.2f origin %.1f ascent %d", words, (int)font,
					(int)item->render.shader, x, y, scale[1], item->placement.origin[0], (int)h3_font_ascent(font));
			if (!text_steps_draw(words, font, x, y + (float)h3_font_ascent(font) * fabsf(scale[1]), item->placement.origin[0], fabsf(scale[1]),
				rgb, h3_hud_fade, 1.0f))
				h3_hud_scoreboard_text_draw(text, font, x, y + (float)h3_font_ascent(font) * fabsf(scale[1]),
					item->placement.origin[0], fabsf(scale[1]), rgb, h3_hud_fade);
		}
	}
}

int h3_hud_draw(
	short local_player_index,
	long unit_index)
{
	struct unit_datum *unit;
	struct chud_values values;
	long weapon_index = NONE, left_weapon_index, gunner_hud = NONE;
	float width, height;
	boolean weapon_drawn;
	boolean campaign = !game_engine_running();
	boolean seated, keeps_weapons = TRUE;
	long seat_hud = NONE;

	h3_hud_load();
	/* (ODST: VISR follows the player's flashlight - the PC's flashlight key,
	as MCC binds VISR to it - h3_frame.c draws it) */
	{
		extern void h3_frame_visr_set(int on);

		h3_frame_visr_set(h3_hud.odst && unit_index != NONE && unit_try_and_get(unit_index) && unit_get_current_flashlight_state(unit_index));
	}
	if (!h3_hud.loaded || unit_index == NONE || !(unit = unit_try_and_get(unit_index)))
		return FALSE;
	/* (Halo 3's scoreboard panel hides the whole HUD while it shows, fading it as the panel fades in) */
	if ((h3_hud_fade = 1.0f - h3_hud_scoreboard_panel_shown()) <= 0.0f)
		return TRUE;
	width = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	height = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	if (width < 16.0f || height < 16.0f)
		return FALSE;
	h3_hud.view_scale = height / h3_hud.resolution[1];
	h3_hud.view_width = width / h3_hud.view_scale;
	h3_hud.view_height = h3_hud.resolution[1];
	/* (the crosshair under the middle where the view's reticle is lowered:
	in the canvas's units) */
	{
		extern short field_of_view_h3_reticle_pixels(short local_player_index, short half_height);

		h3_hud.reticle_drop = (float)field_of_view_h3_reticle_pixels(local_player_index, (short)(0.5f * height)) / h3_hud.view_scale;
	}

	memset(&values, 0, sizeof(values));
	values.grenade = NONE;
	values.shield = PIN(unit->object.shield_vitality, 0.0f, 1.0f);
	values.shield_previous = PIN(unit->object.shield_vitality + unit->object.recent_shield_damage, values.shield, 1.0f);
	values.grenade_counts[0] = unit->unit.grenade_counts[0];
	values.grenade_counts[1] = unit->unit.grenade_counts[1];
	/* (a Halo 3 multiplayer level's spike and firebomb grenades: the extra
	grenade layer's counts, mcc_grenades.c) */
	if (mcc_grenades_active())
	{
		values.grenade_counts[2] = mcc_grenades_get(unit_index, 2);
		values.grenade_counts[3] = mcc_grenades_get(unit_index, 3);
	}
	values.autoaim = player_control_get_target_object_index(local_player_index) != NONE &&
		player_control_get_autoaim_level(local_player_index) > 0.0f ? 1.0f : 0.0f;
	left_weapon_index = dual_wield_left_weapon(unit_index);
	if (unit->unit.current_weapon_index != NONE)
		weapon_index = unit->unit.weapon_object_indices[unit->unit.current_weapon_index];
	/* (seated: his weapons' HUDs only where the seat lets him keep them) */
	seated = seat_hud_find(unit, &seat_hud, &keeps_weapons);
	if (seated && !keeps_weapons)
		weapon_index = left_weapon_index = NONE;
	/* (the animations': the HUD made anew for another unit, the pickups, and the warnings widgets flash by - the
	shields out, each grenade kind with none left: the 360's bits 2..5 of their word, MCC's 8..11) */
	if (!h3_hud.odst)
		h3_hud_anims_begin(local_player_index, unit_index, weapon_index, values.grenade_counts);
	if (h3_hud_anims_enabled() && !h3_hud.odst)
	{
		short kind;

		values.warnings[0] = (unsigned short)(values.shield <= 0.0f ? 0x0002 : 0);
		for (kind = 0; kind < 4; kind++)
		{
			if (values.grenade_counts[kind] <= 0)
				values.warnings[0] |= (unsigned short)((h3_hud.x360 ? 0x0004 : 0x0100) << kind);
		}
		/* (the word a grenade's pickup shows its count's twin by) */
		values.state[0x14 / 2] = (unsigned short)(h3_hud_anims_pickups() & 0x000F);
	}

	values.body = PIN(unit->object.body_vitality, 0.0f, 1.0f);
	{
		/* (the compass: the view's heading from the scenario's north, a share
		of a turn; ODST_COMPASS_PHASE where north lies on the strip) */
		float yaw = atan2f(render.camera.forward.j, render.camera.forward.i);

		values.camera_yaw = h3_hud.odst ? ODST_COMPASS_PHASE - (yaw - h3_hud.north) / (2.0f * 3.14159265f) : 0.0f;
	}
	values.state[CHUD_STATE_BIPED] = 0x0001;
	values.state[CHUD_STATE_SCREEN] = 0x0001;
	values.state[CHUD_STATE_SENSOR_RANGE] = 0x0002;
	/* (bit 0 not zoomed, 1 and 2 the zoom's levels. The scopes are not drawn
	yet - their masks and rulers -, so a zoomed weapon keeps its plain
	crosshair: always "not zoomed". HALO_H3_HUD_ZOOM_STATE=1: Halo 3's states,
	nothing drawn while zoomed) */
	values.state[CHUD_STATE_ZOOM] = (unsigned short)(unit->unit.current_zoom_level == NONE || !h3_hud_setting("HALO_H3_HUD_ZOOM_STATE") ? 1 :
		unit->unit.current_zoom_level == 0 ? 2 : 4);
	/* (Halo 3's zoom states - the scope and its marks drawn, the shield bar and the motion tracker
	gone - from the update after next after the press, as hud1_zoom.c times them) */
	h3_hud1_zoomed = FALSE;
	if (h3_hud1_enabled())
	{
		boolean hud1_zoom_scope_level(short local_player_index, short *level);
		short level = unit->unit.current_zoom_level;

		hud1_zoom_scope_level(local_player_index, &level);
		values.state[CHUD_STATE_ZOOM] = (unsigned short)(level == NONE ? 1 : level == 0 ? 2 : 4);
		h3_hud1_zoomed = level != NONE;
	}
	/* (bit 0 no weapon in hand - the unarmed crosshair -, bit 1 one, bit 2 two: while a second weapon is
	held Halo 3 sets the two-weapon bit in place of the one-weapon bit. The Spartan HUD's grenade widgets ask
	for bit 0 or 1, so they go while dual wielding and the left weapon's rounds take their corner, as in
	Halo 3. HALO_H3_HUD_DUAL_HANDS=0: the one-weapon bit while dual wielding too, as before) */
	values.state[CHUD_STATE_HANDS] = (unsigned short)(weapon_index == NONE ? CHUD_HANDS_NONE :
		left_weapon_index != NONE && !(h3_hud_setting("HALO_H3_HUD_DUAL_HANDS") && !atoi(h3_hud_setting("HALO_H3_HUD_DUAL_HANDS"))) ?
		CHUD_HANDS_TWO : CHUD_HANDS_ONE);
	/* (the unit: the sensor, the grenade chosen, shields; bit 7 is set of
	everything the Spartan's HUD shows in play; bit 8 the helmet's edges, which
	the tag test shows in the campaign and not in a multiplayer game) */
	/* (with the animations played bit 8, first person, in a multiplayer game too: the helmet's edges dim from full to
	their rest at the spawn, and the start-up wipe runs, as on the original's multiplayer levels) */
	values.state[CHUD_STATE_UNIT] = (unsigned short)(0x0001 | 0x0080 | 0x8000 |
		(campaign || (h3_hud_anims_enabled() && !h3_hud.odst) ? 0x0100 : 0) |
		(unit->unit.current_grenade_index >= 0 && unit->unit.current_grenade_index < 4 ? 0x0004 << unit->unit.current_grenade_index : 0));
	values.state[CHUD_STATE_AUTOAIM] = 0x0001;
	values.state[CHUD_STATE_LOCK] = 0x0001;
	/* (the grenade kinds' places: all four in a multiplayer game, the frag's
	and the plasma's in the campaign's first missions - the tag test's frames -;
	and the bit the shield's parts ask) */
	values.state[CHUD_STATE_GRENADES] = (unsigned short)(campaign ? 0x0302 : 0x0F02);
	/* (the 360's grenade kinds: bits 2..5) */
	if (h3_hud.x360)
		values.state[CHUD_STATE_GRENADES] = (unsigned short)(campaign ? 0x000E : 0x003E);
	if (h3_hud.odst)
	{
		/* (ODST: the PDA closed, first person; the four grenade kinds' places;
		the health bar's states - "health minor / major / critical", bits 2..4
		of the same word - once the body is hurt: the globals' health
		thresholds are all 1, and the bar is not drawn at full health) */
		values.state[CHUD_STATE_ODST_PDA] = 0x0006;
		values.state[CHUD_STATE_UNIT] |= 0x0100;
		/* (Firefight's Fog skull: the motion sensor off - the unit word's bit 1 for bit 0, as Halo 3 gives its sensor's widgets
		with the skull on, chud.cpp) */
		if (h3_survival_skull_on(_h3_skull_fog))
			values.state[CHUD_STATE_UNIT] = (unsigned short)((values.state[CHUD_STATE_UNIT] & ~0x0001) | 0x0002);
		values.state[CHUD_STATE_GRENADES] = (unsigned short)(0x0F00 | (values.body < 0.999f ? 0x001C : 0));
		/* (Firefight, h3_survival.c: the game engine word's survival bit - 0x8000; infection 0x1000, VIP 0x0800 and
		juggernaut 0x0100 by the widgets that ask them - and the show word's 0x40, the two survival_state asks.
		HALO_ODST_SURVIVAL_HUD=0: not shown) */
		if (h3_survival_state()->on && !(h3_hud_setting("HALO_ODST_SURVIVAL_HUD") && !atoi(h3_hud_setting("HALO_ODST_SURVIVAL_HUD"))))
		{
			values.state[0] |= 0x8000;
			values.state[0x0E / 2] |= 0x0040;
		}
	}

	/* (tests: HALO_H3_HUD_BACKDROP=RRGGBB, the view filled with a colour
	under the HUD - two of them give the HUD's own colour and alpha a pixel) */
	{
		char const *backdrop = h3_hud_setting("HALO_H3_HUD_BACKDROP");

		if (backdrop && h3_hud.white)
		{
			float corners[4][2] = { { 0.0f, 0.0f }, { 0.0f, 0.0f }, { 0.0f, 0.0f }, { 0.0f, 0.0f } };

			corners[1][0] = corners[2][0] = width;
			corners[2][1] = corners[3][1] = height;
			quad_draw(h3_hud.white, (float const (*)[2])corners, 0.5f, 0.5f, 0.5f, 0.5f, 0xFF000000UL | (strtoul(backdrop, NULL, 16) & 0xFFFFFFUL), FALSE);
		}
	}
	if (h3_hud_setting("HALO_H3_HUD_LOG") && (game_time_get() % 60) == 0)
		platform_log("h3 hud: values: shield %.2f (was %.2f) body %.2f grenades %d %d %d %d (chosen %d of %d) unit state %04x grenades state %04x",
			values.shield, values.shield_previous, values.body, (int)values.grenade_counts[0], (int)values.grenade_counts[1],
			(int)values.grenade_counts[2], (int)values.grenade_counts[3], (int)unit->unit.current_grenade_index,
			mcc_grenades_active() ? (int)mcc_grenades_type_count() : 2, values.state[CHUD_STATE_UNIT], values.state[CHUD_STATE_GRENADES]);
	/* (the scope - mask and marks - under the HUD it keeps: the grenades and the weapon's panel drawn
	over its darkening, as retail's zoomed frames show them) */
	if (h3_hud1_zoomed)
	{
		h3_hud1_pass = 1;
		weapon_draw(local_player_index, weapon_index, &values, 0x0001);
		h3_hud1_pass = 2;
	}
	definition_draw(local_player_index, h3_hud.unit_definition, &values);
	/* (ODST Firefight: its ticker - the round's backing, the waves reached, the set, the lives - and the score) */
	if (h3_hud.survival_definition != NONE && h3_survival_state()->on && !h3_hud1_zoomed &&
		!(h3_hud_setting("HALO_ODST_SURVIVAL_HUD") && !atoi(h3_hud_setting("HALO_ODST_SURVIVAL_HUD"))))
	{
		struct h3_survival_state const *survival = h3_survival_state();
		short round = survival->bonus ? 3 : (short)PIN(survival->round, 0, 2), wave = (short)PIN(survival->wave, 0, 4);
		unsigned short pickups = values.state[CHUD_STATE_ODST_SKULLS];

		/* (the skulls on, for its skull icons - the word is the weapons' pickup word again after it) */
		values.state[CHUD_STATE_ODST_SKULLS] = h3_survival_skulls();
		/* (bit 6: the bonus round's clock up - its widget's) */
		values.state[CHUD_STATE_ODST_SURVIVAL_WAVE] = (unsigned short)((1 << round) | (survival->wave >= 0 && !survival->bonus ?
			1 << (9 + wave) : 0) | (survival->bonus_timer_shown ? 1 << 6 : 0));
		definition_draw(local_player_index, h3_hud.survival_definition, &values);
		values.state[CHUD_STATE_ODST_SKULLS] = pickups;
	}
	/* (a gunner - the Warthog's, the Elephant turret's, a mounted turret's: the gun of the vehicle he sits in, by
	its Halo 3 weapon's HUD - its reticle, rounds and heat -, the gun Halo 3 makes his. He holds no weapon of his own
	there, so nothing was drawn: no reticle. HALO_H3_HUD_GUNNER=0: as before) */
	{
		struct object_datum *vehicle = unit->object.parent_object_index != NONE ? object_try_and_get(unit->object.parent_object_index) : NULL;
		struct unit_datum *vehicle_unit = (struct unit_datum *)vehicle;
		char const *setting = h3_hud_setting("HALO_H3_HUD_GUNNER");

		if (vehicle && vehicle->object.type == _object_type_vehicle && vehicle_unit->unit.gunner_object_index == unit_index &&
			vehicle_unit->unit.current_weapon_index != NONE && !(setting && !atoi(setting)))
		{
			long gun = h3_vehicles_gun(tag_get_name(vehicle->definition_index)), k;

			for (k = 0; gun != NONE && k < h3_hud.weapon_count; k++)
			{
				if (h3_hud.weapons[k].tag == gun)
				{
					weapon_index = vehicle_unit->unit.weapon_object_indices[vehicle_unit->unit.current_weapon_index];
					gunner_hud = h3_hud.weapons[k].definition;
					break;
				}
			}
		}
	}
	weapon_drawn = gunner_hud != NONE ? weapon_draw_hud(local_player_index, weapon_index, gunner_hud, &values, 0x0001) :
		weapon_draw(local_player_index, weapon_index, &values, 0x0001);
	if (left_weapon_index != NONE)
		weapon_draw(local_player_index, left_weapon_index, &values, 0x0002);
	/* (the seat's own HUD) */
	if (seated && seat_hud != NONE)
		definition_draw(local_player_index, seat_hud, &values);
	/* (the weapon on the back: its HUD's backpack widgets; none while the seat puts his weapons away) */
	if (!seated || keeps_weapons)
	{
		short slot;

		for (slot = 0; slot < (short)NUMBEROF(unit->unit.weapon_object_indices); slot++)
		{
			long holstered = unit->unit.weapon_object_indices[slot];

			if (holstered != NONE && holstered != weapon_index && holstered != left_weapon_index)
			{
				weapon_draw(local_player_index, holstered, &values, 0x0004);
				break;
			}
		}
	}
	if (!campaign && !h3_hud.odst && !h3_hud1_zoomed)
		score_meter_draw(local_player_index);
	if (!campaign && !h3_hud.odst)
		intro_draw(local_player_index);
	if (!campaign && !h3_hud.odst)
		medals_draw(local_player_index);
	/* (the equipment carried, h3_equipment.c: its pickup's own HUD - its icon) */
	{
		char const *carried = h3_equipment_carried(local_player_index);
		long k;

		for (k = 0; carried && k < h3_hud.weapon_count; k++)
		{
			if (!strcmp(h3_hud.weapons[k].name, carried))
			{
				values.state[CHUD_STATE_WEAPON_PLACE] = 0;
				values.state[CHUD_STATE_AMMUNITION] = 0;
				values.warnings[1] = 0;
				definition_draw(local_player_index, h3_hud.weapons[k].definition, &values);
				break;
			}
		}
	}
	h3_hud1_pass = 0;
	/* (2: the weapon in hand has no Halo 3 HUD - this engine's weapon HUD,
	its crosshair, is drawn for it) */
	return weapon_drawn || weapon_index == NONE ? 1 : 2;
}

/* (Forge: forge_halo3.inc) Halo 3 Forge's monitor HUD - the map's
ui\chud\sandbox -, drawn while the local player is the monitor (no unit: the Spartan's HUD is
not drawn); FALSE when there is none (this engine's Forge lines then). Its state words as the
Spartan's in a multiplayer game; HALO_H3_HUD_SANDBOX=0: not drawn */
int h3_hud_sandbox_draw(
	short local_player_index,
	unsigned short sandbox_state,
	float spent,
	float budget)
{
	struct chud_values values;
	float width, height;
	char const *setting = h3_hud_setting("HALO_H3_HUD_SANDBOX");

	h3_hud_load();
	if (!h3_hud.loaded || h3_hud.sandbox_definition == NONE || (setting && !atoi(setting)))
		return FALSE;
	width = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	height = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	if (width < 16.0f || height < 16.0f)
		return FALSE;
	h3_hud.view_scale = height / h3_hud.resolution[1];
	h3_hud.view_width = width / h3_hud.view_scale;
	h3_hud.view_height = h3_hud.resolution[1];
	h3_hud.reticle_drop = 0.0f;
	memset(&values, 0, sizeof(values));
	values.grenade = NONE;
	values.shield = 1.0f;
	values.body = 1.0f;
	values.state[CHUD_STATE_BIPED] = 0x0001;
	values.state[CHUD_STATE_SCREEN] = 0x0001;
	values.state[CHUD_STATE_SENSOR_RANGE] = 0x0002;
	values.state[CHUD_STATE_ZOOM] = 0x0001;
	values.state[CHUD_STATE_HANDS] = CHUD_HANDS_NONE;
	values.state[CHUD_STATE_UNIT] = 0x0001 | 0x0080;
	values.state[CHUD_STATE_AUTOAIM] = 0x0001;
	values.state[CHUD_STATE_LOCK] = 0x0001;
	values.state[CHUD_STATE_SANDBOX] = (unsigned short)(sandbox_state | (budget > 0.0f ? 0x0010 : 0));
	values.budget_fraction = budget > 0.0f ? PIN(spent / budget, 0.0f, 1.0f) : 0.0f;
	values.budget_left = budget > spent ? budget - spent : 0.0f;
	if (h3_hud_anims_enabled())
		h3_hud_anims_begin(local_player_index, NONE, NONE, values.grenade_counts);
	definition_draw(local_player_index, h3_hud.sandbox_definition, &values);
	return TRUE;
}

/* (h3_theater_ui.inc) Halo 3's film bar - the map's ui\chud\saved_film -, its external inputs the film's as Halo 3
fills them: its length and the time played (seconds), its progress and how far it has played (shares of its length),
and a clip's start (a share of its length) while one is recorded. The canvas is h3_hud_canvas_begin's. FALSE when the
map has none */
boolean h3_hud_saved_film_draw(
	short local_player_index,
	float duration,
	float position,
	float progress,
	float buffered,
	float rate)
{
	struct chud_definition const *d;
	struct chud_values values;
	long w, i;

	h3_hud_load();
	if (!h3_hud.loaded || h3_hud.saved_film_definition == NONE)
		return FALSE;
	d = &h3_hud.definitions[h3_hud.saved_film_definition];
	memset(&values, 0, sizeof(values));
	values.grenade = NONE;
	values.state[CHUD_STATE_BIPED] = 0x0001;
	values.state[CHUD_STATE_SCREEN] = 0x0001;
	/* (a film being played: the bit of the first state word its widgets ask - 15 in an Xbox 360 map, 14 in MCC's) */
	for (w = d->first_widget; w < d->first_widget + d->widget_count; w++)
	{
		values.state[0] |= h3_hud.widgets[w].state[0];
		for (i = h3_hud.widgets[w].first_item; i < h3_hud.widgets[w].first_item + h3_hud.widgets[w].item_count; i++)
			values.state[0] |= h3_hud.items[i].state[0];
	}
	values.film_duration = duration;
	values.film_position = position;
	values.film_progress = PIN(progress, 0.0f, 1.0f);
	values.film_buffered = PIN(buffered, 0.0f, 1.0f);
	values.film_rate = rate;
	/* (its animations on the clock of the HUD drawn before it - none begun here: a HUD begun for no unit would start
	the watched player's HUD's animations over with every frame) */
	definition_draw(local_player_index, h3_hud.saved_film_definition, &values);
	return TRUE;
}

/* (h3_warm.c, the loading screen still up) the level's HUD read now, as its first draw reads it */
void h3_hud_read(void)
{
	h3_hud_load();
}

/* ---------- the HUD's parts in files of their own (h3_hud_parts.h) */

boolean h3_hud_parts_ready(void)
{
	return h3_hud.loaded && !h3_hud.odst;
}

unsigned long h3_hud_parts_serial(void)
{
	return h3_hud_load_serial;
}

/* (h3_theater.c) the canvas set for the view being drawn without the HUD itself (the Theater's film bar and control
pad over a view with no HUD): FALSE when Halo 3's HUD is not read for this level */
boolean h3_hud_canvas_begin(void)
{
	float width = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	float height = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);

	h3_hud_load();
	if (!h3_hud.loaded || width < 16.0f || height < 16.0f || h3_hud.resolution[1] <= 0.0f)
		return FALSE;
	h3_hud.view_scale = height / h3_hud.resolution[1];
	h3_hud.view_width = width / h3_hud.view_scale;
	h3_hud.view_height = h3_hud.resolution[1];
	return TRUE;
}

struct h3_cache *h3_hud_parts_cache(void)
{
	char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	char why[H3_CACHE_WHY_SIZE];

	if (!scenario || strncmp(scenario, "h3\\", 3) || !h3_level_direct_loaded())
		return NULL;
	why[0] = 0;
	return h3_level_map_open(scenario + 3, why, sizeof(why));
}

float h3_hud_parts_width(void)
{
	return h3_hud.view_width;
}

float h3_hud_parts_height(void)
{
	return h3_hud.view_height;
}

float h3_hud_parts_scale(void)
{
	return h3_hud.view_scale;
}

void h3_hud_parts_point(float x, float y, boolean curved, float *screen_x, float *screen_y)
{
	if (curved)
	{
		h3_hud_warp(x, y, screen_x, screen_y);
	}
	else
	{
		*screen_x = x * h3_hud.view_scale;
		*screen_y = y * h3_hud.view_scale;
	}
}

float const *h3_hud_parts_global_color(short index)
{
	return h3_hud.colors[index >= 0 && index < (short)NUMBEROF(h3_hud.colors) ? index : 0];
}

float h3_hud_parts_encode(float c)
{
	return h3_hud_gamma() ? hud_encode(c) : c;
}

void h3_hud_parts_sensor(float *center, float *radius)
{
	center[0] = h3_hud.sensor_offset[0];
	center[1] = h3_hud.sensor_offset[1];
	*radius = h3_hud.sensor_radius;
}

struct bitmap_data *h3_hud_parts_texture_new(long width, long height, unsigned char const *bgra)
{
	return texture_new(width, height, bgra);
}

void h3_hud_parts_texture_update(struct bitmap_data *bitmap, unsigned char const *bgra)
{
	texture_update(bitmap, bgra);
}

void h3_hud_parts_texture_free(struct bitmap_data *bitmap)
{
	texture_free(bitmap);
}

void h3_hud_parts_quad(struct bitmap_data *bitmap, float const (*corners)[2], float u0, float v0, float u1, float v1, pixel32 color,
	boolean premultiplied)
{
	if (!bitmap)
	{
		bitmap = h3_hud.white;
		u0 = v0 = u1 = v1 = 0.5f;
	}
	if (bitmap)
		quad_draw(bitmap, corners, u0, v0, u1, v1, color, premultiplied);
}

void h3_hud_parts_rectangle(struct bitmap_data *bitmap, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1,
	pixel32 color, boolean curved)
{
	float corners[4][2];

	if (x1 <= x0 || y1 <= y0)
		return;
	h3_hud_parts_point(x0, y0, curved, &corners[0][0], &corners[0][1]);
	h3_hud_parts_point(x1, y0, curved, &corners[1][0], &corners[1][1]);
	h3_hud_parts_point(x1, y1, curved, &corners[2][0], &corners[2][1]);
	h3_hud_parts_point(x0, y1, curved, &corners[3][0], &corners[3][1]);
	h3_hud_parts_quad(bitmap, (float const (*)[2])corners, u0, v0, u1, v1, color, FALSE);
}

float h3_hud_parts_text_width(char const *text, float height)
{
	return text_width(text, height);
}

void h3_hud_parts_text(char const *text, float x, float y, float height, float const *rgb, float alpha)
{
	text_draw(text, x, y, height, rgb, alpha);
}

boolean h3_hud_parts_premultiplied(void)
{
	return hud_premultiplied();
}

pixel32 h3_hud_parts_color(float const *rgb, float alpha, boolean premultiplied)
{
	boolean gamma = h3_hud_gamma();
	float a = alpha < 0.0f ? 0.0f : alpha > 1.0f ? 1.0f : alpha, f = premultiplied ? a : 1.0f;
	pixel32 color = (pixel32)(255.0f * a + 0.5f) << 24;
	short k;

	for (k = 0; k < 3; k++)
	{
		float c = f * (rgb[k] < 0.0f ? 0.0f : rgb[k] > 1.0f ? 1.0f : rgb[k]);

		color |= (pixel32)(255.0f * (gamma ? hud_encode(c) : c) + 0.5f) << (16 - 8 * k);
	}
	return color;
}

#endif
