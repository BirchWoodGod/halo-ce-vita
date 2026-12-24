/*
SHADOWRUN_BUY_MENU.C

The Shadowrun prototype's buy menu, its magic wheel and its HUD, in
Shadowrun mode's ShadowRun game type only (shadowrun_mode.c,
source/game/game_engine_shadowrun.c). Read from its executable in Ghidra
and written fresh on our engine.

Its executable draws them itself, over the HUD (0x90230, its game type's
part of the post-rasterize), with Halo's text and its own quads: not
ui.map's widgets. Each local player has a menu (its 0x3F5720, 0x34 bytes
a player): open (0x724), its page (0x728: 0 the top, 1 tech, 2 magic, 3
weapons, 4 gifts), the gift page's flag (0x72C), the item under the
cursor (0x730), the stick's latches (0x734 to 0x737), the cursor's blink
(0x738, 0x73C) and the last purchase's time (0x748: one each 30 ticks).

Its items are one table (0x280F74, 29 of 24 bytes): an id, a category (0
the top page's, 1 tech, 2 magic, 3 weapons), a price (100 there, each
filled from the unit's srud: 0x86850), a name, and a tech's second price,
its removal's. The top page is Weapon, Tech, Magic, Gift and Done.

Its input (0x9B810 with 0x81B20, 0x8D670, 0x8E0C0): the move stick down
past half (and not sideways) is the next item of the page, up the one
before, each once until the stick is back in the middle; the menu's
select (abstract button 15, A) buys what is under the cursor (0x8D670),
its back (16, B) goes back to the top page or closes it (0x8E0C0), and 14
(Black) opens or closes it. Neither Done nor back closes it while its game
type holds it open (the buy phase and between rounds: 0x95840). The open
menu takes the player's movement (0x9C186). Here the keyboard's are the
jump key (select), the key on B (back) and B for the toggle.

A purchase is paid at once (the player's money, 0x178) and the item comes
with the player's next update (its player action, applied at 0xA0380 and
in the unit's update 0x168929): a weapon (the srud's reference, 0x43C
on) into the hands, dropping the one held when two are carried (0x167200);
a grenade (two at most); a magic (one of each: 0x15CF70); a tech's level
(a second purchase of one removes it). A gift is 250 to a teammate. Money
it cannot pay, or a weapon held already, is a refusal and its sound.

The magic wheel (0x725, its controller preset 15's): melee (B) held opens
it, the move stick points at one of eight places (0x81B20's radial: up the
grenade, right Teleport, up right Tree of Life, down right Summon
Elemental, down Ghost, down left Resurrection, left Gust, up left
Strangle), taken when the unit has it, and letting go selects it. With a
magic selected the grenade button casts it (0x9B810).

Approximate here, not read yet: the menu's exact layout (0x8E230 sizes it
by the font: the header two lines down, five rows a line and a half
apart around the cursor, names right-aligned to the middle, prices from
40 pixels past it), its essence cost bars (0x82410 per row), the wheel's
art (0x88560), the race menu (0x745, never opened in this build) and the
rack purchase (abstract 17, 0x86670).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "cseries/errors.h"
#include "game/game.h"
#include "game/players.h"
#include "interface/hud.h"
#include "interface/hud_messaging.h"
#include "interface/hud_draw.h"
#include "bitmaps/bitmap_group.h"
#include "input/input.h"
#include "input/input_abstraction.h"
#include "interface/player_ui.h"
#include "saved games/player_profile.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "objects/damage.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "render/render_camera_projection.h"
#include "sound/game_sound.h"
#include "tag_files/tag_groups.h"
#include "text/draw_string.h"
#include "text/text_group.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "game/game_engine.h"
#include "networking/network_game_globals.h"
#include "text/font_group.h"
#include "units/bipeds.h"
#include "units/units.h"
#include "hs/hs.h"
#include "ai/ai_script.h"
#include "camera/director.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"

boolean game_engine_running(void); /* game/game_engine.c */
boolean main_menu_is_active(void); /* interface/ui_widget.c */
#include "halo_port_limits.h"
#include "shadowrun_mode.h"
#include "shadowrun_abilities.h"
#include "shadowrun_buy_menu.h"
#include "shadowrun_content.h"
#include "shadowrun_network.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <wchar.h>

/* ---------- constants */

enum
{
	SHADOWRUN_UNIT_DATA_TAG = 0x73727564,   /* 'srud' */
	SHADOWRUN_BUY_MENU_TAG = 0x6275796D,    /* 'buym' */
	SHADOWRUN_BIPED_UNIT_DATA_INDEX = 0x468,
	/* the srud's buym reference's index (its reference at 0x4F0) */
	SHADOWRUN_UNIT_DATA_BUY_MENU_INDEX = 0x4FC,

	NUMBER_OF_SHADOWRUN_BUY_ITEMS = 32,
	/* one purchase each 30 ticks (0x748) */
	SHADOWRUN_BUY_TICKS = 30,
	/* the cursor's blink (0x73C + 15) */
	SHADOWRUN_BLINK_TICKS = 15,
	SHADOWRUN_GIFT_MONEY = 250,
	SHADOWRUN_MENU_ROWS = 5,
};

/* its categories (the table's second field, and the page shown) */
enum
{
	_shadowrun_page_top = 0,
	_shadowrun_page_tech,
	_shadowrun_page_magic,
	_shadowrun_page_weapons,
	_shadowrun_page_gifts,
};

/* its buym's sounds (references; the index at +0xC), as 0x8D670 and the
others play them */
enum
{
	_shadowrun_sound_open = 0x00,
	_shadowrun_sound_close = 0x10,
	_shadowrun_sound_page = 0x20,
	_shadowrun_sound_bought = 0x30,
	_shadowrun_sound_magic = 0x40,
	_shadowrun_sound_tech = 0x50,
	_shadowrun_sound_cannot_pay = 0x60,
	_shadowrun_sound_move = 0x70,
	_shadowrun_sound_refused = 0x80,
	_shadowrun_sound_grenade = 0xA0,
	/* (a rack: ammunition bought, 0x86801; refused, 0x867BF and 0x8682D) */
	_shadowrun_sound_rack = 0xB0,
	_shadowrun_sound_rack_refused = 0xC0,
};

/* ---------- structures */

struct shadowrun_buy_item
{
	long id;
	long category;
	long price;
	char const *name;
	long second_price;
	/* where the srud has its price (and the tech's second), and a weapon's
	reference's index (0x86850, 0x8D670) */
	short price_offset;
	short second_price_offset;
	short weapon_offset;
	/* (the 2005 build's own rows: only on its maps, whose srud has them) */
	boolean build_2005_only;
};

struct shadowrun_buy_menu
{
	boolean open;              /* 0x724 */
	boolean wheel_open;        /* 0x725 */
	/* (port: shut by the player in this buy phase, not opened again till
	the next: shadowrun_buy_menu_open_for_phase) */
	boolean shut_this_phase;
	long phase_time; /* (the last tick its buy phase opened it: a new phase after a gap) */
	boolean start_pressed;
	boolean start_held;
	boolean start_shut; /* (shut by START, still held: not the pause menu's) */
	/* (port: the keyboard's Escape or Backspace taken as back by the open
	menu, still held: Escape's START, the pause key's, is not acted on) */
	boolean back_key_taken;
	/* (and pressed while the menu was shut: Escape's START's, the pause
	key's, until it is let go; and whether it was down the last frame) */
	boolean back_key_ignored;
	boolean back_key_held;
	boolean gifts;             /* 0x72C */
	boolean blink;             /* 0x738 */
	long page;                 /* 0x728 */
	long cursor;               /* 0x730 */
	boolean up_latch, down_latch; /* 0x735, 0x737 */
	long blink_time;           /* 0x73C */
	long purchase_time;        /* 0x748 */
	long wheel_slot;           /* 0x74C */
	long wheel_place;
	long wheel_page;           /* (ours: 0 the magic, 1 the tech; X turns it) */
	/* (the 2005 assignment schemes: the wheel button held, the grid's
	cursor and its stick's latch, the slots' hold ticks and the slot a
	radio radial opened for) */
	boolean wheel_held;
	long grid_column, grid_row;
	boolean grid_latch;
	long slot_hold_ticks[3];
	long radio_slot; /* (one more than the slot; 0 none) */
	boolean reload_held;
	long grapple_ticks;        /* (a slot's Grapple: the light button held this long) */
	/* (this port: a frame's input is taken once a tick, and the buttons'
	presses as edges) */
	long input_time;
	boolean accept_held, back_held, toggle_held;
	boolean accept_pressed, back_pressed, toggle_pressed;
	/* the 2005 build's race page (its 0x413CF5: set for each player with a
	new map while its game type runs, its first opening shows it; its pick
	in 0x93A90), kept by its menu style (shadowrun_mode_style) */
	boolean races;
	/* the 2005 build's campaign loadout page (its 0x93A90 and 0x94B70 with
	no game type: the matg's loadouts listed, a row's given; FASA's buy
	button never opened it there, 0xA7AB0: ours does) */
	boolean loadouts;
	boolean race_chosen;
	/* (its race page due at this opening but the unit not here yet: a
	network client's opens before its host's unit arrives) */
	boolean races_waiting;
	/* the 2005 build's slots (its player's 0x2C, 0x44, 0x5C: LB, RB, LT;
	their item, NONE for none, as the wheel's slot: 0 the grenade, a
	magic's index + 1), their flash (0x3C, 0x40) and their buttons' last
	state; the right trigger is the weapon's */
	long slot_items[3];
	long slot_flash_time[3];
	boolean slot_held[3];
	boolean slots_set;
	/* (an item bought with a slot's button, the 2005 build's buy: its
	0xA65F0 takes LB, RB or LT in the open menu as the select button, its
	0xA7AB0 sends that slot with the purchase, and its unit's 0x17DF10 puts
	the item there, 0x174B30 for a magic, 0x174BB0 for a tech. Here it goes
	on the slot once the player has it: a network client's purchase is its
	host's. One more than the slot (0 none), its item and when it was
	bought) */
	long bought_slot;
	long bought_slot_item;
	long bought_slot_time;
	long slot_cast_ticks;
	long slot_cast_wait_ticks; /* (a network client's: shadowrun_buy_menu_player_input) */
	boolean trigger_held;
	/* (ours: the magic owned last tick, a bit for each magic's slot: one
	newly had goes on an empty LB or RB, shadowrun_slots_fill) */
	unsigned long magic_owned;
	/* (ours: the melee button, which opens the wheel when held. Held this
	many ticks; let go sooner, it melees for melee_ticks:
	shadowrun_melee_update) */
	long melee_held_ticks;
	long melee_ticks;
	boolean test_wheel; /* (HALO_SHADOWRUN_TEST_PLAN's wheel:, held until unwheel) */
	boolean test_icons; /* (its icons: every hud_buy sprite drawn, numbered) */
	/* its hints while dead (0x413CF0 the hint, from a random one with a
	new map, 0x957F5; 0x413CF4 hidden) */
	long hint_index;
	boolean hint_hidden;
	boolean hint_set;
};

/* ---------- globals */

/* its table, 0x280F74, in its order; the prices its srud gives (0x86850) */
static struct shadowrun_buy_item shadowrun_buy_items[NUMBER_OF_SHADOWRUN_BUY_ITEMS] =
{
	{ 0x04, 0, 0, "Weapon", 0, -1, -1, -1 },
	{ 0x02, 0, 0, "Tech", 0, -1, -1, -1 },
	{ 0x03, 0, 0, "Magic", 0, -1, -1, -1 },
	{ 0x06, 0, 0, "Gift", 0, -1, -1, -1 },
	{ 0x00, 0, 0, "Done", 0, -1, -1, -1 },
	{ 0x0D, 2, 100, "Ghost", 0, 0x544, -1, -1 },
	{ 0x0E, 2, 100, "Gust", 0, 0x540, -1, -1 },
	{ 0x0F, 2, 100, "Resurrection", 0, 0x59C, -1, -1 },
	{ 0x0C, 2, 100, "Strangle", 0, 0x510, -1, -1 },
	{ 0x09, 2, 100, "Teleport", 0, 0x504, -1, -1 },
	{ 0x0A, 2, 100, "Tree of Life", 0, 0x508, -1, -1 },
	{ 0x0B, 2, 100, "Summon Elemental", 0, 0x50C, -1, -1 },
	{ 0x1A, 3, 100, "Assault Rifle", 0, 0x52C, -1, 0x43C },
	{ 0x1E, 3, 100, "Flechette Pistol", 0, 0x528, -1, 0x47C },
	{ 0x10, 3, 100, "Razorclaws", 0, 0x514, -1, 0x49C },
	{ 0x11, 3, 100, "Katana", 0, 0x5A0, -1, 0x4AC },
	{ 0x1F, 3, 100, "Shotgun", 0, 0x53C, -1, 0x48C },
	{ 0x1C, 3, 100, "Mini Gun", 0, 0x534, -1, 0x45C },
	{ 0x1B, 3, 100, "Sniper Rifle", 0, 0x530, -1, 0x44C },
	{ 0x1D, 3, 100, "Rocket Launcher", 0, 0x538, -1, 0x46C },
	{ 0x07, 3, 100, "Grenade", 0, 0x524, -1, -1 },
	{ 0x08, 3, 100, "Anti-Magic Grenade", 0, 0x570, -1, -1 },
	{ 0x15, 1, 100, "Zoom", 0, 0x574, 0x588, -1 },
	{ 0x14, 1, 100, "Gecko", 0, 0x520, 0x56C, -1 },
	{ 0x13, 1, 100, "Glider", 0, 0x51C, 0x568, -1 },
	{ 0x17, 1, 100, "Hearing", 0, 0x57C, 0x590, -1 },
	{ 0x16, 1, 100, "Hologram", 0, 0x578, 0x58C, -1 },
	{ 0x19, 1, 100, "Smartlink", 0, 0x584, 0x598, -1 },
	{ 0x12, 1, 100, "Enhanced Vision", 0, 0x518, 0x564, -1 },
	/* the 2005 build's table (0x297794, 28 rows) adds these two, its srud
	pricing them (its 0x8CD70): the Rifle, its srud's ninth weapon (0x4B0),
	and the Grapple tech (its tech 5, 0x8D4F0). It also calls Ghost "Smoke"
	and drops Zoom, Gecko and Hearing, which its sruds price 99999; those
	stay in here (at that price, as its menu would show any) */
	{ 0x22, 3, 100, "Rifle", 0, 0x5A4, -1, 0x4BC, TRUE },
	{ 0x23, 1, 100, "Grapple", 0, 0x5B8, 0x5BC, -1, TRUE },
	/* ours: Spirit Animal (magic 6, its slot 7), cast code in both builds
	(2004's 0x1656C0, 2005's 0x178E50) but on neither's menu, table or
	loadouts, its srud pricing nothing: Summon Elemental's price, the other
	spell that brings a beast */
	{ 0x30, 2, 100, "Spirit Animal", 0, 0x50C, -1, -1 },
};

/* an item's row is on the open map's menu */

/* the menu shut by its player (B on its first page, Done, its button or
START): in the buy phase, kept shut till the phase ends (port: FASA's
held it open, and a player had no way out of it) */
static void shadowrun_buy_menu_shut(
	short local_player_index,
	struct shadowrun_buy_menu *menu)
{
	if (game_engine_shadowrun_menus_held())
		menu->shut_this_phase = TRUE;
	shadowrun_buy_menu_close(local_player_index);
}

static boolean shadowrun_buy_item_present(
	long item)
{
	return VALID_INDEX(item, NUMBER_OF_SHADOWRUN_BUY_ITEMS) &&
		(!shadowrun_buy_items[item].build_2005_only || shadowrun_content_2005());
}

/* the magic wheel's places (0x280F04: the slot of each; none in the
middle) */
static long const shadowrun_wheel_slots[9] = { -1, 0, 3, 1, 6, 9, 4, 2, 5 };
/* the wheel's tech page (ours: the 2005 build's slots take tech, its
0x948F0's kind byte, but its wheel's tech pages are not read): a slot's
item for a tech is this plus the tech's number */
enum { SHADOWRUN_SLOT_TECH = 100 };
static long const shadowrun_wheel_techs[9] = { -1, 1, 2, 4, 5, 6, 11, 12, 13 };
/* (ours: a third page, past the eight of 2004's wheel, for Spirit
Animal: slot 7, at its top) */
static long const shadowrun_wheel_more[9] = { -1, 7, -1, -1, -1, -1, -1, -1, -1 };

/* a wheel place's item on a page */
static long shadowrun_wheel_item(
	long page,
	long place)
{
	return page == 2 ? shadowrun_wheel_more[place] : page ? SHADOWRUN_SLOT_TECH + shadowrun_wheel_techs[place] :
		shadowrun_wheel_slots[place];
}

/* a slot's item owned (the grenade always) */
static boolean shadowrun_slot_item_owned(
	long player_index,
	long item)
{
	if (item >= SHADOWRUN_SLOT_TECH)
		return shadowrun_abilities_tech_level(player_index, item - SHADOWRUN_SLOT_TECH) > 0;
	return item == 0 || (item > 0 && shadowrun_abilities_count(player_index, item - 1) > 0);
}

/* the wheel's next page: the magic, the tech, then the third only with
Spirit Animal */
static long shadowrun_wheel_next_page(
	long player_index,
	long page)
{
	if (page == 1 && player_index != NONE && shadowrun_abilities_count(player_index, _shadowrun_magic_spirit_animal) > 0)
		return 2;
	return page == 0 ? 1 : 0;
}

/* a slot's item's name */
static char const *shadowrun_slot_item_name(
	long item)
{
	return item >= SHADOWRUN_SLOT_TECH ? shadowrun_abilities_tech_name(item - SHADOWRUN_SLOT_TECH) :
		shadowrun_abilities_slot_name(item);
}

static struct shadowrun_buy_menu shadowrun_buy_menus[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];

enum
{
	/* (ours: the melee button held this many ticks opens the wheel; let go
	sooner, it melees) */
	SHADOWRUN_WHEEL_HOLD_TICKS = 6,
	/* (FASA's weapon flag 16: a melee weapon, its fire a melee) */
	SHADOWRUN_WEAPON_MELEE_BIT = 16,
};

/* ---------- private code */

static struct shadowrun_buy_menu *shadowrun_buy_menu_get(
	short local_player_index)
{
	return VALID_INDEX(local_player_index, MAXIMUM_NUMBER_OF_LOCAL_PLAYERS) ?
		&shadowrun_buy_menus[local_player_index] : NULL;
}

/* the local player's player and unit (NONE when none) */
static long shadowrun_local_player(
	short local_player_index,
	long *unit_index)
{
	long player_index = local_player_get_player_index(local_player_index);
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	*unit_index = player ? player->unit_index : NONE;
	return player ? player_index : NONE;
}

/* the unit's srud (its biped's reference), NULL when none */
static byte const *shadowrun_unit_data(
	long unit_index)
{
	struct unit_datum *unit;
	byte const *biped_definition;
	long unit_data_index;

	if (unit_index == NONE)
		return NULL;
	unit = unit_get(unit_index);
	if (unit->object.type != _object_type_biped)
		return NULL;
	biped_definition = (byte const *)object_definition_get(unit->definition_index);
	unit_data_index = *(long const *)(biped_definition + SHADOWRUN_BIPED_UNIT_DATA_INDEX);
	return unit_data_index != NONE ? (byte const *)tag_get(SHADOWRUN_UNIT_DATA_TAG, unit_data_index) : NULL;
}

/* one of its buym's sounds, for the local player */
static void shadowrun_buy_menu_sound(
	long unit_index,
	long sound)
{
	byte const *unit_data = shadowrun_unit_data(unit_index);
	long menu_index = unit_data ? *(long const *)(unit_data + SHADOWRUN_UNIT_DATA_BUY_MENU_INDEX) : NONE;
	long player_index = unit_index != NONE ? unit_get(unit_index)->unit.player_index : NONE;
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	byte const *menu;
	long sound_index;

	/* (a host applying another machine's purchase plays nothing) */
	if (menu_index == NONE || !player || player->local_player_index == NONE)
		return;
	menu = (byte const *)tag_get(SHADOWRUN_BUY_MENU_TAG, menu_index);
	sound_index = menu ? *(long const *)(menu + sound + 0xC) : NONE;
	if (sound_index != NONE)
		unspatialized_impulse_sound_new(sound_index, 1.0f);
}

/* the prices from the unit's srud (0x86850) */
static void shadowrun_buy_menu_prices(
	long unit_index)
{
	byte const *unit_data = shadowrun_unit_data(unit_index);
	long item;

	if (!unit_data)
		return;
	for (item = 0; item < NUMBER_OF_SHADOWRUN_BUY_ITEMS; item++)
	{
		struct shadowrun_buy_item *entry = &shadowrun_buy_items[item];

		/* (the 2005 build's name for Ghost, its table's and its slot names',
		0x2A5C24) */
		if (entry->id == 0x0D)
			entry->name = shadowrun_mode_open_map_2005() ? "Smoke" : "Ghost";
		if (!shadowrun_buy_item_present(item))
			continue;
		if (entry->price_offset >= 0)
			entry->price = *(long const *)(unit_data + entry->price_offset);
		if (entry->second_price_offset >= 0)
			entry->second_price = *(long const *)(unit_data + entry->second_price_offset);
	}
	/* (the prices, once a map: the shop's audit) */
	{
		static long logged_definition = NONE;
		long definition_index = unit_get(unit_index)->definition_index;

		if (logged_definition != definition_index)
		{
			logged_definition = definition_index;
			for (item = 0; item < NUMBER_OF_SHADOWRUN_BUY_ITEMS; item++)
			{
				if (shadowrun_buy_items[item].category > 0 && shadowrun_buy_item_present(item))
					shadowrun_mode_log("shop: %s $%ld", shadowrun_buy_items[item].name, shadowrun_buy_items[item].price);
			}
		}
	}
}

/* a weapon's definition the srud names for an item, NONE when none */
static long shadowrun_buy_weapon_definition(
	long unit_index,
	struct shadowrun_buy_item const *entry)
{
	byte const *unit_data = shadowrun_unit_data(unit_index);

	/* (a weapon reference's: its group, 0xC before its index) */
	return unit_data && entry->weapon_offset >= 0 &&
		*(unsigned long const *)(unit_data + entry->weapon_offset - 0xC) == 0x77656170 /* 'weap' */ ?
		*(long const *)(unit_data + entry->weapon_offset) : NONE;
}

/* whether the unit carries a weapon of the definition (its 0x15D2B0) */
static boolean shadowrun_unit_has_weapon(
	long unit_index,
	long definition_index)
{
	short slot;

	if (unit_index == NONE || definition_index == NONE)
		return FALSE;
	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
	{
		long weapon_index = unit_inventory_get_weapon(unit_index, slot);

		if (weapon_index != NONE && object_get(weapon_index)->definition_index == definition_index)
			return TRUE;
	}
	return FALSE;
}

/* the ability (its unit's 0x490 index) a magic item gives, or the tech
number a tech item does (0x8D670's two switches) */
static long shadowrun_buy_item_ability(
	long id)
{
	switch (id)
	{
	case 0x09: return _shadowrun_magic_teleport;
	case 0x0A: return _shadowrun_magic_tree_of_life;
	case 0x0B: return _shadowrun_magic_summon_elemental;
	case 0x0C: return _shadowrun_magic_strangle;
	case 0x0D: return _shadowrun_magic_ghost;
	case 0x0E: return _shadowrun_magic_gust;
	case 0x0F: return _shadowrun_magic_resurrection;
	case 0x30: return _shadowrun_magic_spirit_animal;
	case 0x12: return 1;
	case 0x13: return 6;
	case 0x14: return 4;
	case 0x15: return 11;
	case 0x16: return 12;
	case 0x17: return 13;
	case 0x18: return 14;
	case 0x19: return 2;
	case 0x23: return 5;
	default: return NONE;
	}
}

/* how many of an item the unit has (0x86F20) */
static long shadowrun_buy_item_owned(
	long player_index,
	long unit_index,
	struct shadowrun_buy_item const *entry)
{
	switch (entry->category)
	{
	case _shadowrun_page_magic:
		return shadowrun_abilities_count(player_index, shadowrun_buy_item_ability(entry->id));
	case _shadowrun_page_tech:
		return shadowrun_abilities_tech_level(player_index, shadowrun_buy_item_ability(entry->id));
	case _shadowrun_page_weapons:
		if (entry->id == 0x07)
			return unit_index != NONE ? unit_get_grenade_count(unit_index, 0) : 0;
		if (entry->id == 0x08)
			return shadowrun_abilities_antimagic_grenades(player_index);
		return shadowrun_unit_has_weapon(unit_index, shadowrun_buy_weapon_definition(unit_index, entry)) ? 1 : 0;
	default:
		return 0;
	}
}

/* whether the unit may buy an item (0x86CC0): grenades below two, magic
and tech not had; weapons always (refused at the purchase) */
static boolean shadowrun_buy_item_available(
	long player_index,
	long unit_index,
	struct shadowrun_buy_item const *entry)
{
	switch (entry->category)
	{
	case _shadowrun_page_magic:
	case _shadowrun_page_tech:
		return shadowrun_buy_item_owned(player_index, unit_index, entry) < 1;
	case _shadowrun_page_weapons:
		if (entry->id == 0x07 || entry->id == 0x08)
			return shadowrun_buy_item_owned(player_index, unit_index, entry) < 2;
		return TRUE;
	default:
		return TRUE;
	}
}

/* the first item of a page (the cursor as a page opens) */
static long shadowrun_buy_page_first(
	long page)
{
	long item;

	for (item = 0; item < NUMBER_OF_SHADOWRUN_BUY_ITEMS; item++)
	{
		if (shadowrun_buy_items[item].category == page)
			return item;
	}
	return 0;
}

/* the player's teammates in the order its gift page lists them, the
count; the one at ordinal into *teammate (NONE past them) */
static long shadowrun_buy_teammates(
	long player_index,
	long ordinal,
	long *teammate)
{
	struct data_iterator iterator;
	struct player_datum *player;
	struct player_datum *self = player_get(player_index);
	long count = 0;

	if (teammate)
		*teammate = NONE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (iterator.datum_index == player_index || player->team_index != self->team_index)
			continue;
		if (teammate && count == ordinal)
			*teammate = iterator.datum_index;
		count++;
	}
	return count;
}

/* a weapon into the unit's hands (0x167200: the one held dropped when two
are carried) */
static boolean shadowrun_buy_give_weapon(
	long unit_index,
	long definition_index)
{
	struct object_placement_data placement_data;
	struct unit_datum *unit = unit_get(unit_index);
	long weapon_index;
	short slot;

	/* port: not while the artifact is carried (a replace deletes every
	weapon held, the artifact too: a dedicated server stopped on its
	asserts, objects.c's and weapons.c's !weapon_is_flag) */
	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
	{
		if (unit->unit.weapon_object_indices[slot] != NONE &&
			weapon_is_flag(unit->unit.weapon_object_indices[slot]))
		{
			return FALSE;
		}
	}
	object_placement_data_new(&placement_data, definition_index, NONE);
	weapon_index = object_new(&placement_data);
	if (weapon_index == NONE)
		return FALSE;
	/* (its weapon slots full: the one in hand dropped, as its 0x167200
	does. Port: the weapon slots are the host's, shadowrun_mode.c) */
	if (unit_get_weapon_count(unit_index) >= shadowrun_mode_weapon_slots())
		unit_drop_current_weapon(unit_index, TRUE);
	if (!unit_add_weapon_to_inventory(unit_index, weapon_index, _unit_add_weapon_starting))
	{
		object_delete(weapon_index);
		return FALSE;
	}
	return TRUE;
}

/* a purchase of an item of the table for a player (0x8D670 from its
price on): made (apply), or only checked, as a network client does before
it asks its host, the sound it would make played either way. TRUE when
made (or it would be) */
static boolean shadowrun_buy_item(
	long player_index,
	long unit_index,
	long item,
	boolean apply)
{
	struct shadowrun_buy_item *entry;
	long money, owned, price;
	boolean refund = FALSE;

	if (!shadowrun_buy_item_present(item) || player_index == NONE || unit_index == NONE ||
		!shadowrun_unit_data(unit_index))
	{
		return FALSE;
	}
	shadowrun_buy_menu_prices(unit_index);
	entry = &shadowrun_buy_items[item];
	if (entry->category != _shadowrun_page_magic && entry->category != _shadowrun_page_tech &&
		entry->category != _shadowrun_page_weapons)
	{
		return FALSE;
	}
	money = game_engine_shadowrun_money(player_index);
	owned = shadowrun_buy_item_owned(player_index, unit_index, entry);
	price = owned && entry->category == _shadowrun_page_tech ? entry->second_price : entry->price;
	if (money < price && price > 0)
	{
		shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_cannot_pay);
		shadowrun_mode_log("buy: player %08lX can't pay for %s ($%ld, has $%ld)", (unsigned long)player_index,
			entry->name, price, money);
		return FALSE;
	}
	money -= price;
	if (entry->category == _shadowrun_page_magic)
	{
		if (owned || (apply && !shadowrun_abilities_give(player_index, shadowrun_buy_item_ability(entry->id))))
			refund = TRUE;
		else
			shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_magic);
	}
	else if (entry->category == _shadowrun_page_tech)
	{
		/* (a second purchase removes it, at its second price) */
		if (apply)
			shadowrun_abilities_give_tech(player_index, shadowrun_buy_item_ability(entry->id), !owned);
		shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_tech);
	}
	else if (entry->id == 0x07 || entry->id == 0x08)
	{
		if (owned >= 2)
			refund = TRUE;
		else
		{
			if (apply && entry->id == 0x07)
				unit_get(unit_index)->unit.grenade_counts[0]++;
			else if (apply)
				shadowrun_abilities_add_antimagic_grenade(player_index);
			shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_grenade);
		}
	}
	else
	{
		long definition_index = shadowrun_buy_weapon_definition(unit_index, entry);

		/* (its 0x162960: a weapon its srud names, not carried) */
		if (definition_index == NONE || shadowrun_unit_has_weapon(unit_index, definition_index) ||
			(apply && !shadowrun_buy_give_weapon(unit_index, definition_index)))
		{
			refund = TRUE;
		}
		else
			shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_bought);
	}
	if (refund)
	{
		shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_refused);
		shadowrun_mode_log("buy menu: player %08lX can't have %s", (unsigned long)player_index, entry->name);
		return FALSE;
	}
	if (!apply)
		return TRUE;
	game_engine_shadowrun_set_money(player_index, money);
	shadowrun_mode_log("buy menu: player %08lX bought %s for %ld, %ld left", (unsigned long)player_index, entry->name,
		price, money);
	return TRUE;
}

/* a slot's item for a bought item (the wheel's: a magic's index + 1,
SHADOWRUN_SLOT_TECH + a tech's number, 0 the grenade); NONE for one a slot
doesn't take */
static long shadowrun_buy_item_slot_item(
	struct shadowrun_buy_item const *entry)
{
	long ability = shadowrun_buy_item_ability(entry->id);

	switch (entry->category)
	{
	case _shadowrun_page_magic:
		return ability != NONE ? ability + 1 : NONE;
	case _shadowrun_page_tech:
		return ability != NONE ? SHADOWRUN_SLOT_TECH + ability : NONE;
	case _shadowrun_page_weapons:
		return entry->id == 0x07 ? 0 : NONE;
	default:
		return NONE;
	}
}

/* an item bought with a slot's button: put on that slot once the player
has it (shadowrun_slots_take_bought). A tech already had is sold back by
its second purchase: no slot takes it */
static void shadowrun_buy_menu_bought_on_slot(
	struct shadowrun_buy_menu *menu,
	struct shadowrun_buy_item const *entry,
	long owned,
	long slot)
{
	long item = shadowrun_buy_item_slot_item(entry);

	if (!VALID_INDEX(slot, 3) || item == NONE || (entry->category == _shadowrun_page_tech && owned))
		return;
	menu->bought_slot = slot + 1;
	menu->bought_slot_item = item;
	menu->bought_slot_time = game_time_get();
}

/* the select button (0x8D670); slot, the slot whose button selected
(the 2005 build's LB, RB or LT in the open menu: 0xA65F0), NONE for the
select button itself */
static void shadowrun_buy_menu_select(
	short local_player_index,
	struct shadowrun_buy_menu *menu,
	long slot)
{
	long unit_index;
	long player_index = shadowrun_local_player(local_player_index, &unit_index);
	long now = game_time_get();
	long money, owned, price;
	struct shadowrun_buy_item *entry;

	if (player_index == NONE || unit_index == NONE || !shadowrun_unit_data(unit_index))
	{
		shadowrun_buy_menu_close(local_player_index);
		return;
	}
	/* (the campaign's loadout page: the row's loadout given, then shut) */
	if (menu->loadouts)
	{
		shadowrun_abilities_apply_loadout(player_index, menu->cursor);
		shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_page);
		shadowrun_buy_menu_close(local_player_index);
		return;
	}
	money = game_engine_shadowrun_money(player_index);
	/* (the race page: the race under the cursor, once; then the top page) */
	if (menu->races)
	{
		long race = menu->cursor;

		if (shadowrun_network_client())
			shadowrun_network_request(player_index, _shadowrun_request_race, race);
		else if (!shadowrun_abilities_set_race(player_index, race))
			return;
		shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_page);
		menu->race_chosen = TRUE;
		menu->races = FALSE;
		menu->page = _shadowrun_page_top;
		menu->cursor = 0;
		menu->purchase_time = now;
		return;
	}
	/* (a gift: 250 to the teammate under the cursor) */
	if (menu->gifts)
	{
		long teammate;

		if (money < SHADOWRUN_GIFT_MONEY)
		{
			shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_cannot_pay);
			return;
		}
		if (now < menu->purchase_time + SHADOWRUN_BUY_TICKS)
			return;
		shadowrun_buy_teammates(player_index, menu->cursor, &teammate);
		if (teammate == NONE)
			return;
		/* (a network client asks its host) */
		if (shadowrun_network_client())
			shadowrun_network_request(player_index, _shadowrun_request_gift, DATUM_INDEX_TO_ABSOLUTE_INDEX(teammate));
		else
			shadowrun_buy_menu_apply_gift(player_index, teammate);
		menu->purchase_time = now;
		return;
	}
	entry = &shadowrun_buy_items[PIN(menu->cursor, 0, NUMBER_OF_SHADOWRUN_BUY_ITEMS - 1)];
	owned = shadowrun_buy_item_owned(player_index, unit_index, entry);
	price = owned && entry->category == _shadowrun_page_tech ? entry->second_price : entry->price;
	if (money < price && price > 0)
	{
		shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_cannot_pay);
		shadowrun_mode_log("buy: player %08lX can't pay for %s ($%ld, has $%ld)", (unsigned long)player_index,
			entry->name, price, money);
		return;
	}
	menu->gifts = FALSE;
	switch (entry->id)
	{
	case 0x00:
		/* Done (port: FASA's game type held the menu open through the buy
		phase, opening it each tick; here it shuts till the next phase) */
		shadowrun_buy_menu_shut(local_player_index, menu);
		return;
	case 0x02:
	case 0x03:
	case 0x04:
	case 0x05:
	case 0x06:
		shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_page);
		menu->page = entry->id == 0x02 ? _shadowrun_page_tech : entry->id == 0x03 ? _shadowrun_page_magic :
			entry->id == 0x04 ? _shadowrun_page_weapons : entry->id == 0x06 ? _shadowrun_page_gifts : _shadowrun_page_top;
		menu->gifts = entry->id == 0x06;
		menu->cursor = menu->gifts ? 0 : shadowrun_buy_page_first(menu->page);
		return;
	default:
		break;
	}
	if (now < menu->purchase_time + SHADOWRUN_BUY_TICKS)
		return;
	/* (a network client checks it as its host will, and asks) */
	if (shadowrun_network_client())
	{
		if (shadowrun_buy_item(player_index, unit_index, menu->cursor, FALSE))
		{
			shadowrun_network_request(player_index, _shadowrun_request_buy, menu->cursor);
			menu->purchase_time = now;
			shadowrun_buy_menu_bought_on_slot(menu, entry, owned, slot);
		}
		return;
	}
	if (shadowrun_buy_item(player_index, unit_index, menu->cursor, TRUE))
	{
		menu->purchase_time = now;
		shadowrun_buy_menu_bought_on_slot(menu, entry, owned, slot);
	}
}

/* the back button (0x8E0C0): a page back to the top; the top closes,
unless its game type holds it open */
static void shadowrun_buy_menu_back(
	short local_player_index,
	struct shadowrun_buy_menu *menu)
{
	long unit_index;

	shadowrun_local_player(local_player_index, &unit_index);
	menu->gifts = FALSE;
	if (menu->loadouts)
	{
		shadowrun_buy_menu_close(local_player_index);
		return;
	}
	/* (the race page left unpicked: shown again at the next opening) */
	if (menu->races)
	{
		shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_page);
		menu->races = FALSE;
		menu->page = _shadowrun_page_top;
		menu->cursor = 0;
		return;
	}
	if (menu->page == _shadowrun_page_top)
	{
		shadowrun_buy_menu_shut(local_player_index, menu);
		return;
	}
	shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_page);
	menu->page = _shadowrun_page_top;
	menu->cursor = 0;
}

/* the stick on the open menu (0x81B20): down the next item of the page,
up the one before, round its ends; the gift page's by one */
static void shadowrun_buy_menu_move(
	short local_player_index,
	struct shadowrun_buy_menu *menu,
	real forward,
	real left)
{
	long unit_index;
	long direction = 0;

	shadowrun_local_player(local_player_index, &unit_index);
	if (fabsf(forward) < 0.25f && fabsf(left) < 0.25f)
	{
		menu->up_latch = FALSE;
		menu->down_latch = FALSE;
	}
	if (forward < -0.5f && fabsf(left) < 0.25f && !menu->down_latch)
	{
		direction = 1;
		menu->down_latch = TRUE;
	}
	else if (forward > 0.5f && fabsf(left) < 0.25f && !menu->up_latch)
	{
		direction = -1;
		menu->up_latch = TRUE;
	}
	if (!direction)
		return;
	if (menu->loadouts)
	{
		long count = shadowrun_abilities_loadout_count();

		menu->cursor = count > 0 ? (menu->cursor + direction + count) % count : 0;
	}
	else if (menu->races)
	{
		long count = shadowrun_abilities_race_count(local_player_get_player_index(local_player_index));

		menu->cursor = count > 0 ? (menu->cursor + direction + count) % count : 0;
	}
	else if (menu->gifts)
	{
		long count = shadowrun_buy_teammates(local_player_get_player_index(local_player_index), 0, NULL);

		menu->cursor = count > 0 ? (menu->cursor + direction + count) % count : 0;
	}
	else
	{
		long category = shadowrun_buy_items[menu->cursor].category;
		long item = menu->cursor;

		do
		{
			item = (item + direction + NUMBER_OF_SHADOWRUN_BUY_ITEMS) % NUMBER_OF_SHADOWRUN_BUY_ITEMS;
		}
		while (shadowrun_buy_items[item].category != category || !shadowrun_buy_item_present(item));
		menu->cursor = item;
	}
	shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_move);
}

/* the wheel's place the stick points at (0x81B20's radial), -1 for none */
static long shadowrun_wheel_place(
	real forward,
	real left)
{
	if (forward > 0.4f)
	{
		if (fabsf(left) < 0.25f)
			return 1;
		return left < -0.4f ? 2 : left > 0.4f ? 8 : -1;
	}
	if (forward < -0.4f)
	{
		if (fabsf(left) < 0.25f)
			return 5;
		return left < -0.4f ? 4 : left > 0.4f ? 6 : -1;
	}
	if (fabsf(forward) < 0.25f && left < -0.4f)
		return 3;
	if (fabsf(forward) < 0.25f && left > 0.4f)
		return 7;
	if (fabsf(forward) < 0.25f && fabsf(left) < 0.25f)
		return 0;
	return -1;
}

/* the 2005 build's grid schemes' items (ours by its tables): 1, the
periodic table (0x297288, 7 columns by 3 rows: the magic; Vision,
Smartlink, Hologram, Grapple, Glider; the grenades), 2, twin columns
(0x2973D8: the magic; the tech and the grenade) */
static long const shadowrun_periodic_table[3][7] =
{
	{ 3, 1, 6, 9, 4, 2, 5 },
	{ SHADOWRUN_SLOT_TECH + 1, SHADOWRUN_SLOT_TECH + 2, SHADOWRUN_SLOT_TECH + 12, SHADOWRUN_SLOT_TECH + 5,
		SHADOWRUN_SLOT_TECH + 6, -1, -1 },
	{ 0, -1, -1, -1, -1, -1, -1 },
};
static long const shadowrun_twin_columns[2][7] =
{
	{ 3, 1, 6, 9, 4, 2, 5 },
	{ SHADOWRUN_SLOT_TECH + 1, SHADOWRUN_SLOT_TECH + 2, SHADOWRUN_SLOT_TECH + 12, SHADOWRUN_SLOT_TECH + 5,
		SHADOWRUN_SLOT_TECH + 6, 0, -1 },
};

static long shadowrun_grid_columns(short scheme) { return scheme == 1 ? 7 : 2; }
static long shadowrun_grid_rows(short scheme) { return scheme == 1 ? 3 : 7; }

static long shadowrun_grid_item(
	short scheme,
	long column,
	long row)
{
	if (column < 0 || row < 0 || column >= shadowrun_grid_columns(scheme) || row >= shadowrun_grid_rows(scheme))
		return -1;
	return scheme == 1 ? shadowrun_periodic_table[row][column] : shadowrun_twin_columns[column][row];
}

/* the grid's cursor moved by the stick, a step a push, onto items only */
static void shadowrun_grid_move(
	struct shadowrun_buy_menu *menu,
	long player_index,
	short scheme,
	real forward,
	real left)
{
	long dx = left > 0.5f ? -1 : left < -0.5f ? 1 : 0;
	long dy = forward > 0.5f ? -1 : forward < -0.5f ? 1 : 0;
	long column = menu->grid_column, row = menu->grid_row;
	long step;

	if (!dx && !dy)
	{
		menu->grid_latch = FALSE;
		return;
	}
	if (menu->grid_latch)
		return;
	menu->grid_latch = TRUE;
	for (step = 0; step < 7; step++)
	{
		column += dx;
		row += dy;
		if (column < 0 || row < 0 || column >= shadowrun_grid_columns(scheme) || row >= shadowrun_grid_rows(scheme))
			return;
		if (shadowrun_grid_item(scheme, column, row) >= 0)
			break;
	}
	if (step == 7)
		return;
	menu->grid_column = column;
	menu->grid_row = row;
	if (shadowrun_slot_item_owned(player_index, shadowrun_grid_item(scheme, column, row)))
		menu->wheel_slot = shadowrun_grid_item(scheme, column, row);
}

/* ---------- public code */

void shadowrun_buy_menu_open(
	short local_player_index)
{
	struct shadowrun_buy_menu *menu = shadowrun_buy_menu_get(local_player_index);
	long unit_index;

	/* (its race page, once the unit it reads arrives, if the menu is
	still as it opened) */
	if (menu && menu->open && menu->races_waiting)
	{
		long player_index = local_player_get_player_index(local_player_index);

		if (menu->race_chosen || menu->page != _shadowrun_page_top || menu->cursor != 0)
			menu->races_waiting = FALSE;
		else if (shadowrun_abilities_race_count(player_index) > 1)
		{
			menu->races_waiting = FALSE;
			menu->races = TRUE;
			menu->cursor = PIN(shadowrun_abilities_race(player_index), 0, 3);
		}
	}
	/* (not under the wheel: it shuts the list, and the buy phase's
	opening each tick waits for it to close) */
	if (!menu || menu->open || menu->wheel_open)
		return;
	/* (the campaign: its loadout page, when its globals have loadouts) */
	if (!game_engine_running() && shadowrun_abilities_loadout_count() > 0 && !shadowrun_mode_online_game())
	{
		shadowrun_local_player(local_player_index, &unit_index);
		shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_open);
		menu->open = TRUE;
		menu->loadouts = TRUE;
		menu->races = FALSE;
		menu->gifts = FALSE;
		menu->cursor = 0;
		menu->up_latch = menu->down_latch = TRUE;
		menu->blink_time = game_time_get();
		menu->blink = TRUE;
		menu->purchase_time = game_time_get();
		return;
	}
	if (!game_engine_shadowrun_shop())
		return;
	menu->loadouts = FALSE;
	shadowrun_local_player(local_player_index, &unit_index);
	shadowrun_buy_menu_prices(unit_index);
	shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_open);
	menu->open = TRUE;
	menu->cursor = 0;
	menu->page = _shadowrun_page_top;
	menu->gifts = FALSE;
	/* (a stick held as it opens moves nothing until let go) */
	menu->up_latch = menu->down_latch = TRUE;
	menu->blink_time = game_time_get();
	menu->blink = TRUE;
	menu->purchase_time = game_time_get();
	/* (its first opening on a map: the race page, 2005's menu) */
	menu->races = !menu->race_chosen && shadowrun_mode_style(_shadowrun_feature_buy_menu) == _shadowrun_style_2005 &&
		shadowrun_abilities_race_count(local_player_get_player_index(local_player_index)) > 1;
	if (menu->races)
		menu->cursor = PIN(shadowrun_abilities_race(local_player_get_player_index(local_player_index)), 0, 3);
	menu->races_waiting = !menu->races && !menu->race_chosen &&
		shadowrun_mode_style(_shadowrun_feature_buy_menu) == _shadowrun_style_2005 &&
		shadowrun_abilities_race_count(local_player_get_player_index(local_player_index)) == 0;
}

void shadowrun_buy_menu_close(
	short local_player_index)
{
	struct shadowrun_buy_menu *menu = shadowrun_buy_menu_get(local_player_index);
	long unit_index;

	if (!menu || !menu->open)
		return;
	shadowrun_local_player(local_player_index, &unit_index);
	shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_close);
	menu->open = FALSE;
}

boolean shadowrun_buy_menu_takes_start(
	short local_player_index)
{
	return shadowrun_mode_active() && game_engine_shadowrun_shop() &&
		(shadowrun_mode_style(_shadowrun_feature_hud) == _shadowrun_style_2005 ||
			shadowrun_buy_menu_is_open(local_player_index) ||
			(shadowrun_buy_menu_get(local_player_index) && (shadowrun_buy_menu_get(local_player_index)->start_shut ||
				shadowrun_buy_menu_get(local_player_index)->back_key_taken))) &&
		local_player_get_player_index(local_player_index) != NONE;
}

void shadowrun_buy_menu_open_for_phase(
	short local_player_index)
{
	struct shadowrun_buy_menu *menu = shadowrun_buy_menu_get(local_player_index);

	long now = game_time_get();

	if (!menu)
		return;
	/* (a new buy phase: shut in the last one, or between the rounds, is
	forgotten) */
	if (menu->phase_time != now && menu->phase_time != now - 1)
		menu->shut_this_phase = FALSE;
	menu->phase_time = now;
	if (!menu->shut_this_phase)
		shadowrun_buy_menu_open(local_player_index);
}

boolean shadowrun_buy_menu_slot_key_taken(
	short slot)
{
	struct shadowrun_buy_menu *menu = shadowrun_mode_active() ? shadowrun_buy_menu_get(0) : NULL;

	/* (the first local player's, the keyboard's: 2005's slots, with an
	item in this one, in a game) */
	if (!menu || !menu->slots_set || !VALID_INDEX(slot, 2) || local_player_get_player_index(0) == NONE ||
		shadowrun_mode_style(_shadowrun_feature_hud) != _shadowrun_style_2005)
	{
		return FALSE;
	}
	return menu->slot_items[slot] != NONE;
}

boolean shadowrun_buy_menu_takes_input(
	short local_player_index)
{
	struct shadowrun_buy_menu *menu = shadowrun_mode_active() ? shadowrun_buy_menu_get(local_player_index) : NULL;

	return menu && (menu->open || menu->wheel_open);
}

boolean shadowrun_buy_menu_is_open(
	short local_player_index)
{
	struct shadowrun_buy_menu *menu = shadowrun_buy_menu_get(local_player_index);

	return menu && menu->open;
}

void shadowrun_buy_menu_reset(
	void)
{
	csmemset(shadowrun_buy_menus, 0, sizeof(shadowrun_buy_menus));
}

/* a rack of ammunition for the weapon in hand (its 0x86670, the right
trigger with the menu open, abstract 17): the srud's price for that weapon
(flechette 0x548, assault rifle 0x54C, sniper 0x550, minigun 0x554, rocket
0x558, shotgun 0x55C; none for the rest), a reload's rounds into its first
magazine (four for a shotgun, weapon type 1) up to its most (its 0xD3C60),
one each 30 ticks */
static long shadowrun_buy_rack_price(
	long unit_index,
	struct weapon_datum **weapon_out)
{
	static long const racks[][2] =
	{
		{ 0x47C, 0x548 }, { 0x43C, 0x54C }, { 0x44C, 0x550 }, { 0x45C, 0x554 }, { 0x46C, 0x558 }, { 0x48C, 0x55C },
	};
	byte const *unit_data = unit_index != NONE ? shadowrun_unit_data(unit_index) : NULL;
	struct unit_datum *unit;
	struct weapon_datum *weapon;
	long weapon_index, index;

	if (weapon_out)
		*weapon_out = NULL;
	if (!unit_data)
		return NONE;
	unit = unit_get(unit_index);
	weapon_index = unit->unit.current_weapon_index >= 0 ?
		unit->unit.weapon_object_indices[unit->unit.current_weapon_index] : NONE;
	weapon = weapon_index != NONE ? weapon_get(weapon_index) : NULL;
	if (!weapon)
		return NONE;
	if (weapon_out)
		*weapon_out = weapon;
	for (index = 0; index < (long)NUMBEROF(racks); index++)
	{
		if (weapon->definition_index == *(long const *)(unit_data + racks[index][0]))
			return *(long const *)(unit_data + racks[index][1]) >= 0 ? *(long const *)(unit_data + racks[index][1]) : NONE;
	}
	return NONE;
}

static boolean shadowrun_buy_rack(
	long player_index,
	long unit_index,
	boolean apply)
{
	struct weapon_datum *weapon;
	struct weapon_definition *definition;
	struct weapon_magazine_definition *magazine_definition;
	long price;
	short rounds;

	if (player_index == NONE)
		return FALSE;
	price = shadowrun_buy_rack_price(unit_index, &weapon);
	if (price < 0 || !weapon)
		return FALSE;
	if (game_engine_shadowrun_money(player_index) < price)
	{
		shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_rack_refused);
		return FALSE;
	}
	definition = weapon_definition_get(weapon->definition_index);
	if (definition->weapon.magazines.count < 1 ||
		weapon->weapon.magazines[0].rounds_total >=
			(magazine_definition = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0,
				struct weapon_magazine_definition))->rounds_total_maximum)
	{
		shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_rack_refused);
		return FALSE;
	}
	shadowrun_buy_menu_sound(unit_index, _shadowrun_sound_rack);
	if (!apply)
		return TRUE;
	rounds = (short)(magazine_definition->rounds_reloaded * (definition->weapon.weapon_type == 1 ? 4 : 1));
	weapon->weapon.magazines[0].rounds_total = (short)MIN(weapon->weapon.magazines[0].rounds_total + rounds,
		magazine_definition->rounds_total_maximum);
	game_engine_shadowrun_set_money(player_index, game_engine_shadowrun_money(player_index) - price);
	shadowrun_mode_log("buy menu: player %08lX bought a rack for %ld (%d rounds now)", (unsigned long)player_index, price,
		(int)weapon->weapon.magazines[0].rounds_total);
	return TRUE;
}

static void shadowrun_buy_menu_rack(
	short local_player_index,
	struct shadowrun_buy_menu *menu)
{
	long unit_index;
	long player_index = shadowrun_local_player(local_player_index, &unit_index);
	long now = game_time_get();

	if (player_index == NONE || now < menu->purchase_time + SHADOWRUN_BUY_TICKS)
		return;
	/* (a network client checks it as its host will, and asks) */
	if (shadowrun_network_client())
	{
		if (shadowrun_buy_rack(player_index, unit_index, FALSE))
		{
			shadowrun_network_request(player_index, _shadowrun_request_rack, 0);
			menu->purchase_time = now;
		}
		return;
	}
	if (shadowrun_buy_rack(player_index, unit_index, TRUE))
		menu->purchase_time = now;
}

/* (the host: shadowrun_network.c) another machine's player's purchase,
gift and rack, checked as their own menus check them */
/* (the host) a remote player's purchases 30 ticks apart, as its own menu
keeps them (its 0x3F5748, per local player there: the requests' players
here, by their absolute index). FALSE, and nothing kept, when too soon */
static boolean shadowrun_buy_remote_spacing(
	long player_index)
{
	static long last_purchase[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	static long last_logged[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	static long held_back[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	static boolean started;
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	long now = game_time_get();

	if (!started)
	{
		long index;

		for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
			last_purchase[index] = LONG_MIN / 2;
		started = TRUE;
	}
	if (!VALID_INDEX(absolute_index, HALO_PORT_MAXIMUM_NETWORK_PLAYERS))
		return FALSE;
	/* (a new game's clock starts again) */
	if (last_purchase[absolute_index] > now)
		last_purchase[absolute_index] = LONG_MIN / 2;
	/* (6 ticks of slack, a request's resend time: two asked 30 apart by
	the client may reach the host closer together) */
	if (now < last_purchase[absolute_index] + SHADOWRUN_BUY_TICKS - 6)
	{
		/* (a line a second per player at most, with how many it held back) */
		if (last_logged[absolute_index] > now)
			last_logged[absolute_index] = 0;
		if (!last_logged[absolute_index] || now >= last_logged[absolute_index] + 30)
		{
			shadowrun_mode_log("buy menu: player %08lX asked again within %d ticks: refused (%ld more not logged)",
				(unsigned long)player_index, SHADOWRUN_BUY_TICKS, held_back[absolute_index]);
			last_logged[absolute_index] = now ? now : 1;
			held_back[absolute_index] = 0;
		}
		else
			held_back[absolute_index]++;
		return FALSE;
	}
	last_purchase[absolute_index] = now;
	return TRUE;
}

boolean shadowrun_buy_menu_apply_item(
	long player_index,
	long item)
{
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	if (!player || !game_engine_shadowrun_shop() || !shadowrun_buy_remote_spacing(player_index))
		return FALSE;
	return shadowrun_buy_item(player_index, player->unit_index, item, TRUE);
}

boolean shadowrun_buy_menu_apply_gift(
	long player_index,
	long teammate_player_index)
{
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	struct player_datum *teammate = teammate_player_index != NONE ? player_try_and_get(teammate_player_index) : NULL;
	long money;

	if (!player || !teammate || teammate_player_index == player_index || teammate->team_index != player->team_index ||
		!game_engine_shadowrun_shop() || !shadowrun_buy_remote_spacing(player_index))
	{
		return FALSE;
	}
	money = game_engine_shadowrun_money(player_index);
	if (money < SHADOWRUN_GIFT_MONEY)
		return FALSE;
	game_engine_shadowrun_set_money(player_index, money - SHADOWRUN_GIFT_MONEY);
	game_engine_shadowrun_set_money(teammate_player_index, game_engine_shadowrun_money(teammate_player_index) +
		SHADOWRUN_GIFT_MONEY);
	shadowrun_mode_log("buy menu: player %08lX gave %d to %08lX", (unsigned long)player_index, SHADOWRUN_GIFT_MONEY,
		(unsigned long)teammate_player_index);
	return TRUE;
}

boolean shadowrun_buy_menu_apply_rack(
	long player_index)
{
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	if (!player || player->unit_index == NONE || !game_engine_shadowrun_shop() ||
		!shadowrun_buy_remote_spacing(player_index))
	{
		return FALSE;
	}
	return shadowrun_buy_rack(player_index, player->unit_index, TRUE);
}

/* port: ours: a bot's shopping (mpbots.c, the host's bots, each of their
ticks; its shop's game types only). Every two seconds, staggered by the
bot's slot: with an empty weapon slot, the first gun it can pay for in
its order (half the bots lean to the shotgun, close up, the other half to
the rifles, at range), else a grenade while it has fewer than two. Bought
as a player's purchase is, through the menu's own purchase */
void shadowrun_buy_menu_bot_update(
	long player_index)
{
	static char const *const close_guns[] = { "Shotgun", "Assault Rifle", "Rifle", "Mini Gun", "Flechette Pistol" };
	static char const *const far_guns[] = { "Assault Rifle", "Rifle", "Sniper Rifle", "Shotgun", "Flechette Pistol" };
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	long absolute_index = player_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : 0;
	char const *const *guns = absolute_index % 2 ? close_guns : far_guns;
	long unit_index, index, item;

	if (!player || player->unit_index == NONE || !shadowrun_mode_active() || !game_engine_shadowrun_shop() ||
		shadowrun_network_client() || (game_time_get() + absolute_index * 7) % (2 * TICKS_PER_SECOND) != 0 ||
		!shadowrun_unit_data(player->unit_index))
	{
		return;
	}
	unit_index = player->unit_index;
	shadowrun_buy_menu_prices(unit_index);
	if (unit_get_weapon_count(unit_index) < shadowrun_mode_weapon_slots())
	{
		for (index = 0; index < 5; index++)
		{
			for (item = 0; item < NUMBER_OF_SHADOWRUN_BUY_ITEMS; item++)
			{
				struct shadowrun_buy_item const *entry = &shadowrun_buy_items[item];

				if (entry->category == _shadowrun_page_weapons && !strcmp(entry->name, guns[index]))
					break;
			}
			if (item >= NUMBER_OF_SHADOWRUN_BUY_ITEMS || !shadowrun_buy_item_present(item) ||
				shadowrun_buy_items[item].price > game_engine_shadowrun_money(player_index) ||
				shadowrun_buy_item_owned(player_index, unit_index, &shadowrun_buy_items[item]) ||
				shadowrun_buy_weapon_definition(unit_index, &shadowrun_buy_items[item]) == NONE)
			{
				continue;
			}
			if (shadowrun_buy_item(player_index, unit_index, item, TRUE))
			{
				shadowrun_mode_log("bot: player %08lX bought %s", (unsigned long)player_index, shadowrun_buy_items[item].name);
				return;
			}
		}
		return;
	}
	for (item = 0; item < NUMBER_OF_SHADOWRUN_BUY_ITEMS; item++)
	{
		if (shadowrun_buy_items[item].category == _shadowrun_page_weapons && shadowrun_buy_items[item].id == 0x07)
			break;
	}
	if (item < NUMBER_OF_SHADOWRUN_BUY_ITEMS && shadowrun_buy_items[item].price <= game_engine_shadowrun_money(player_index) &&
		shadowrun_buy_item_available(player_index, unit_index, &shadowrun_buy_items[item]) &&
		shadowrun_buy_item(player_index, unit_index, item, TRUE))
	{
		shadowrun_mode_log("bot: player %08lX bought a grenade", (unsigned long)player_index);
	}
}

/* a test's switch (HALO_SHADOWRUN_TEST_PLAN, logged): the first local
player's steps, comma-separated, one each second and the next once it is
done: buy:<item name> (bought through the open menu, as its select button
does), row:<item name> (the cursor put on it: hold:<slot> then buys it with that slot's button), slots
(the slots' items, logged), round (waits for the round to be played), close (the menu shut, as B
or Done shut it: for the rest of the buy phase), select:<slot> (the wheel's choice), cast (the grenade button, a few ticks),
wait:<seconds>, grenades:<count>. Through the same calls as a player's buttons, so a network
client's purchases and casts go to its host as a player's would */
/* its hints (both builds, 30 of them): the globals tag's Shadowrun
element's string list (0x9C, "shadowrunstuff\\deadcam", its index at 0xA8),
one shown while the player waits to spawn, "(A) New Hint (B) Hide Text"
its own last line; NONE without one */
static long shadowrun_hint_list(
	void)
{
	struct tag_block const *block = global_game_globals ?
		(struct tag_block const *)((byte const *)global_game_globals + 0xEC) : NULL;
	byte const *element = block && block->count > 0 && block->address ? TAG_BLOCK_GET_ELEMENT(block, 0, byte) : NULL;
	long index = element ? *(long const *)(element + 0xA8) : NONE;
	struct string_list const *list = index != NONE ? string_list_definition_get(index) : NULL;

	return list && list->strings.count > 0 ? index : NONE;
}

/* A shows the next, B hides it or shows it again (its 0x8E5E0, 0x8E5C0,
from its player control while it has no unit) */
static void shadowrun_hint_input(
	struct shadowrun_buy_menu *menu)
{
	if (!menu->hint_set)
	{
		menu->hint_index = rand();
		menu->hint_set = TRUE;
	}
	if (menu->accept_pressed)
		menu->hint_index++;
	if (menu->back_pressed)
		menu->hint_hidden = !menu->hint_hidden;
}

/* the hint (its 0x8E5F0): centered, four lines down, 50 in from each side */
static void shadowrun_hint_rasterize(
	struct shadowrun_buy_menu *menu,
	long font_index,
	rectangle2d const *window,
	short line_height)
{
	static real_argb_color const hint_blue = { 0.75f, 0.45882353f, 0.7294118f, 1.0f };
	long list = shadowrun_hint_list();
	char const *hint;
	rectangle2d bounds;
	wchar_t wide[512];
	long index;

	if (list == NONE || menu->hint_hidden)
		return;
	if (!menu->hint_set)
	{
		menu->hint_index = rand();
		menu->hint_set = TRUE;
	}
	menu->hint_index = (menu->hint_index & LONG_MAX) % string_list_definition_get(list)->strings.count;
	hint = string_list_get_string(list, (short)menu->hint_index);
	if (!hint)
		return;
	/* (its lines: at its own line breaks, and between words past 44
	characters: placed approximately, its 0x1292B0 wraps them) */
	bounds.y0 = (short)(window->y0 + 4 * line_height);
	/* (port: in a full height view Halo's messages, "Player died", "Rejoin
	in" and "Waiting for", start where it would be (from
	SHADOWRUN_MODE_HUD_MESSAGES_TOP, four lines at most): under them) */
	if (window->y1 - window->y0 > 400)
		bounds.y0 = (short)(window->y0 + SHADOWRUN_MODE_HUD_MESSAGES_TOP + 4 * line_height + 8);
	bounds.x0 = (short)(window->x0 + 50);
	bounds.x1 = (short)(window->x1 - 50);
	draw_string_set_draw_mode(font_index, NONE, 2, 0, &hint_blue);
	while (*hint)
	{
		long length = 0;
		long last_space = NONE;

		while (hint[length] && hint[length] != '\r' && hint[length] != '\n')
		{
			if (hint[length] == ' ')
				last_space = length;
			if (length >= 44 && last_space != NONE)
			{
				length = last_space;
				break;
			}
			length++;
		}
		for (index = 0; index < length && index < (long)NUMBEROF(wide) - 1; index++)
			wide[index] = (wchar_t)(unsigned char)hint[index];
		wide[index] = 0;
		bounds.y1 = (short)(bounds.y0 + line_height);
		rasterizer_draw_unicode_string(&bounds, NULL, NULL, 0, wide);
		bounds.y0 = bounds.y1;
		hint += length;
		while (*hint == ' ' || *hint == '\r' || *hint == '\n')
			hint++;
	}
}

struct shadowrun_buy_menu;
static void shadowrun_slots_update(long player_index, struct shadowrun_buy_menu *menu, boolean const *slot_down);
/* (the test plan's hold:<slot> <ticks>: a slot's button held, the first
local player's) */
static long shadowrun_test_slot_hold[3];
/* (the test plan's melee:<ticks>: the melee button held, the first local
player's, as its controller's would be) */
static long shadowrun_test_melee_hold;

static void shadowrun_test_plan(
	short local_player_index,
	struct shadowrun_buy_menu *menu,
	unsigned long *unit_control_flags)
{
	static char const *step = NULL;
	static long next_time = 0;
	static long cast_ticks = 0;
	static long fire_ticks = 0;
	static long action_ticks = 0;
	static long heads_ticks = 0;
	char const *plan = getenv("HALO_SHADOWRUN_TEST_PLAN");
	long now = game_time_get();
	long player_index, unit_index;
	char text[128];
	size_t length;
	boolean done = TRUE;

	if (!plan || local_player_index != 0)
		return;
	if (cast_ticks > 0)
	{
		cast_ticks--;
		SET_FLAG(*unit_control_flags, _unit_control_throw_grenade_bit, TRUE);
	}
	if (fire_ticks > 0)
	{
		fire_ticks--;
		SET_FLAG(*unit_control_flags, _unit_control_weapon_primary_trigger_bit, TRUE);
	}
	if (heads_ticks > 0)
		shadowrun_abilities_test_heads(--heads_ticks == 0);
	if (action_ticks > 0)
	{
		action_ticks--;
		SET_FLAG(*unit_control_flags, _unit_control_action_bit, TRUE);
		/* (a held X, as player_control makes it: a weapon picked up) */
		SET_FLAG(*unit_control_flags, _unit_control_swap_weapons_bit, TRUE);
	}
	if (!step)
	{
		step = plan;
		next_time = now + TICKS_PER_SECOND;
		shadowrun_mode_log("test: the first local player's plan \"%s\" (HALO_SHADOWRUN_TEST_PLAN)", plan);
	}
	player_index = shadowrun_local_player(local_player_index, &unit_index);
	/* (hud and wait: without a unit too: a player who joined late waits
	for the next round) */
	if (!*step || now < next_time || player_index == NONE ||
		(unit_index == NONE && strncmp(step, "hud", 3) && strncmp(step, "wait:", 5)))
	{
		return;
	}
	length = strcspn(step, ",");
	snprintf(text, sizeof(text), "%.*s", (int)MIN(length, sizeof(text) - 1), step);
	if (!strncmp(text, "buy:", 4) || !strncmp(text, "row:", 4))
	{
		long item;

		done = FALSE;
		if (menu->open)
		{
			for (item = 0; item < NUMBER_OF_SHADOWRUN_BUY_ITEMS; item++)
			{
				if (!strcmp(shadowrun_buy_items[item].name, text + 4) && shadowrun_buy_item_present(item))
					break;
			}
			if (item < NUMBER_OF_SHADOWRUN_BUY_ITEMS)
			{
				menu->gifts = FALSE;
				menu->races = FALSE;
				menu->page = shadowrun_buy_items[item].category;
				menu->cursor = item;
				menu->purchase_time = now - SHADOWRUN_BUY_TICKS;
				/* (row: the cursor put on it, for a button's step to buy) */
				if (text[0] == 'b')
					shadowrun_buy_menu_select(local_player_index, menu, NONE);
			}
			done = TRUE;
		}
	}
	else if (!strncmp(text, "page:", 5))
	{
		/* (a page shown, its first row under the cursor: top, weapon, tech,
		magic by number) */
		done = FALSE;
		if (menu->open && !menu->races)
		{
			menu->gifts = FALSE;
			menu->page = (short)atol(text + 5);
			menu->cursor = menu->page == _shadowrun_page_top ? 0 : shadowrun_buy_page_first(menu->page);
			done = TRUE;
		}
	}
	else if (!strcmp(text, "round"))
		done = !game_engine_shadowrun_menus_held();
	else if (!strcmp(text, "open"))
		shadowrun_buy_menu_open(local_player_index);
	else if (!strncmp(text, "pick:", 5))
	{
		/* (the open page's row under the cursor, then its select button) */
		if (menu->open)
		{
			menu->cursor = atol(text + 5);
			shadowrun_buy_menu_select(local_player_index, menu, NONE);
		}
	}
	else if (!strcmp(text, "close"))
	{
		/* (as a player's B or Done: shut for the rest of the buy phase) */
		shadowrun_buy_menu_shut(local_player_index, menu);
	}
	else if (!strncmp(text, "select:", 7))
	{
		shadowrun_abilities_select(player_index, atol(text + 7));
		if (shadowrun_network_client())
			shadowrun_network_request(player_index, _shadowrun_request_select, atol(text + 7));
	}
	else if (!strcmp(text, "cast"))
		cast_ticks = 4;
	else if (!strcmp(text, "bamf"))
	{
		/* (a magic pickup at the player's feet, for the pickup's test) */
		long definition_index = tag_loaded(0x65716970 /* 'eqip' */, "powerups\\magic bamf");

		if (definition_index != NONE)
		{
			struct object_placement_data data;

			object_placement_data_new(&data, definition_index, NONE);
			data.position = object_get(unit_index)->object.position;
			data.position.z += 0.3f;
			shadowrun_mode_log("test: a magic bamf at the player: %08lX", (unsigned long)object_new(&data));
		}
	}
	else if (!strncmp(text, "fire:", 5))
		fire_ticks = atol(text + 5);
	else if (!strncmp(text, "act:", 4))
		action_ticks = atol(text + 4);
	else if (!strcmp(text, "inv"))
	{
		/* (the player's weapons, rounds, grenades and money, for the QA's
		inventory rows) */
		struct unit_datum *unit = unit_get(unit_index);
		char line[512];
		long weapon, used = 0;

		used += snprintf(line + used, sizeof(line) - used, "test: inv: $%ld, health %.2f;", game_engine_shadowrun_money(player_index),
			unit->object.body_vitality);
		for (weapon = 0; weapon < MAXIMUM_WEAPONS_PER_UNIT && used < (long)sizeof(line) - 64; weapon++)
		{
			long weapon_index = unit->unit.weapon_object_indices[weapon];
			struct weapon_datum *datum = weapon_index != NONE ? weapon_get(weapon_index) : NULL;

			if (datum)
				used += snprintf(line + used, sizeof(line) - used, " %s %d/%d%s;", tag_get_name(datum->definition_index),
					(int)datum->weapon.magazines[0].rounds_loaded, (int)datum->weapon.magazines[0].rounds_total,
					weapon == unit->unit.current_weapon_index ? " (held)" : "");
		}
		for (weapon = 0; weapon < NUMBER_OF_UNIT_GRENADE_TYPES && used < (long)sizeof(line) - 16; weapon++)
			used += snprintf(line + used, sizeof(line) - used, " g%ld=%d", weapon, (int)unit->unit.grenade_counts[weapon]);
		shadowrun_mode_log("%s", line);
	}
	else if (!strncmp(text, "race:", 5))
	{
		/* (the race page's pick, as its select button does) */
		done = FALSE;
		if (menu->open && menu->races)
		{
			menu->cursor = atol(text + 5);
			shadowrun_buy_menu_select(local_player_index, menu, NONE);
			done = TRUE;
		}
	}
	else if (!strcmp(text, "wpage"))
		menu->wheel_page = shadowrun_wheel_next_page(local_player_get_player_index(local_player_index), menu->wheel_page);
	else if (!strncmp(text, "wheel:", 6))
	{
		/* (2005's wheel held open at an item, for its slots) */
		menu->test_wheel = TRUE;
		menu->wheel_held = TRUE;
		shadowrun_buy_menu_close(local_player_index);
		menu->wheel_open = TRUE;
		menu->wheel_slot = atol(text + 6);
	}
	else if (!strcmp(text, "unwheel"))
	{
		/* (scheme 5's is let go: its release uses the item) */
		menu->test_wheel = FALSE;
		if (shadowrun_mode_wheel_scheme() != 5)
			menu->wheel_open = FALSE;
	}
	else if (!strncmp(text, "tp:", 3) || !strcmp(text, "tobody") || !strncmp(text, "toflag:", 7))
	{
		/* (tp:<x> <y> <z> <yaw degrees>: the player's unit put there; tobody:
		a unit and a half from the nearest body, facing it, for
		Resurrection) */
		struct player_datum *player = player_try_and_get(player_index);
		long unit_index = player ? player->unit_index : NONE;
		struct unit_datum *unit = unit_index != NONE ? (struct unit_datum *)object_try_and_get(unit_index) : NULL;
		real_point3d position;
		real yaw = 0.0f;
		boolean found = FALSE;

		if (unit && text[0] == 't' && text[1] == 'p')
		{
			found = sscanf(text + 3, "%f %f %f %f", &position.x, &position.y, &position.z, &yaw) >= 3;
			yaw *= 0.017453292f;
		}
		else if (unit && text[2] == 'f')
		{
			/* (toflag:<team>: onto that team's CTF flag stand, a test of
			CTF in Shadowrun mode) */
			long flag_index = find_netgame_flag(NULL, 0.0f, 0.0f, _netgame_flag_ctf_flag, (short)atol(text + 7));

			if (flag_index != NONE)
			{
				position = TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->netgame_flags, flag_index,
					struct scenario_netgame_flag)->position;
				position.z += 0.1f;
				found = TRUE;
			}
			shadowrun_mode_log("test: toflag: team %ld's flag %s", atol(text + 7), found ? "found" : "not found");
		}
		else if (unit)
		{
			struct object_iterator iterator;
			struct object_datum *object;
			real best = 1.0e9f;

			object_iterator_new(&iterator, FLAG(_object_type_biped), 0);
			while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
			{
				real distance;

				if (!TEST_FLAG(object->object.damage_flags, _object_dead_bit) || iterator.index == unit_index)
					continue;
				distance = distance_squared3d(&object->object.bounding_sphere_center, &unit->object.position);
				if (distance < best)
				{
					real_vector3d away;

					best = distance;
					vector_from_points3d(&object->object.bounding_sphere_center, &unit->object.position, &away);
					away.k = 0.0f;
					if (normalize3d(&away) == 0.0f)
						away.i = 1.0f;
					position = object->object.bounding_sphere_center;
					position.x += away.i * 1.2f;
					position.y += away.j * 1.2f;
					position.z += 0.5f;
					yaw = (real)atan2(-away.j, -away.i);
					found = TRUE;
				}
			}
		}
		if (found)
		{
			real_vector3d forward;

			forward.i = (real)cos(yaw);
			forward.j = (real)sin(yaw);
			forward.k = 0.0f;
			object_set_position(unit_index, &position, &forward, NULL);
			unit->unit.desired_facing_vector = forward;
			unit->unit.desired_aiming_vector = forward;
			unit->unit.aiming_vector = forward;
			if (player->local_player_index != NONE)
			{
				void player_control_set_facing(short local_player_index, real_vector3d const *facing_direction);

				player_control_set_facing(player->local_player_index, &forward);
			}
			shadowrun_mode_log("test: player at %.2f %.2f %.2f facing %.0f", position.x, position.y, position.z,
				yaw * 57.29578f);
		}
		else
			shadowrun_mode_log("test: %s: nowhere to go", text);
	}
	else if (!strcmp(text, "icons"))
		menu->test_icons = !menu->test_icons;
	else if (!strcmp(text, "gather"))
	{
		/* (every other player's unit put half a unit in front of this
		one's: for the dwarf's field) */
		struct player_datum *player = player_try_and_get(player_index);
		struct unit_datum *unit = player && player->unit_index != NONE ?
			(struct unit_datum *)object_try_and_get(player->unit_index) : NULL;
		struct data_iterator iterator;
		struct player_datum *other;

		data_iterator_new(&iterator, player_data);
		while (unit && (other = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			real_point3d position = unit->object.position;

			if (iterator.datum_index == player_index || other->unit_index == NONE)
				continue;
			position.x += unit->object.forward.i * 0.5f;
			position.y += unit->object.forward.j * 0.5f;
			object_set_position(other->unit_index, &position, NULL, NULL);
		}
	}
	else if (!strncmp(text, "objects:", 8) || !strncmp(text, "smash:", 6))
	{
		/* (objects:<name>: the objects whose tag's name has that in it,
		counted and logged; smash:<name>: the first of them destroyed, as
		a hit that ends it would) */
		boolean smash = text[1] == 'm';
		char const *name = text + (smash ? 6 : 8);
		struct object_iterator iterator;
		struct object_datum *object;
		char line[256];
		long used = 0, count = 0;

		line[0] = 0;
		object_iterator_new(&iterator, NONE, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			if (!strstr(tag_get_name(object->definition_index), name))
				continue;
			if (smash)
			{
				shadowrun_mode_log("test: smash: %s %08lX destroyed", tag_get_name(object->definition_index),
					(unsigned long)iterator.index);
				object_destroy(iterator.index);
				break;
			}
			count++;
			if (used < (long)sizeof(line) - 12)
				used += snprintf(line + used, sizeof(line) - used, " %08lX", (unsigned long)iterator.index);
		}
		if (!smash)
			shadowrun_mode_log("test: objects %s: %ld%s", name, count, line);
	}
	else if (!strcmp(text, "hud"))
	{
		/* (the round's HUD as this machine has it: its phase, its clock
		and its team's lives) */
		struct shadowrun_hud_state state;

		if (game_engine_shadowrun_hud_state(player_index, &state))
		{
			extern long distributed_latest_host_time(void);

			shadowrun_mode_log("test: hud: phase %ld, %ld:%02ld left, %ld lives%s (game time %ld, the host's %ld)",
				state.phase, MAX(state.ticks_left, 0) / TICKS_PER_SECOND / 60,
				MAX(state.ticks_left, 0) / TICKS_PER_SECOND % 60, state.lives, state.overtime ? ", overtime" : "",
				game_time_get(), network_game_distributed_client() ? distributed_latest_host_time() : game_time_get());
		}
		else
			shadowrun_mode_log("test: hud: none");
	}
	else if (!strncmp(text, "heads:", 6))
		heads_ticks = atol(text + 6);
	else if (!strcmp(text, "eye"))
	{
		/* (the first-person eye's height over the unit's origin, standing,
		and the unit's size) */
		struct player_datum *player = player_get(player_index);
		real_point3d origin, sight;

		if (player->unit_index != NONE && TEST_FLAG(_object_mask_biped, object_get(player->unit_index)->object.type))
		{
			object_get_origin(player->unit_index, &origin);
			biped_get_sight_position(player->unit_index, _unit_estimate_none, NULL, NULL, NULL, &sight);
			shadowrun_mode_log("test: eye: %.3f over the origin (scale %.2f)", sight.z - origin.z,
				object_get(player->unit_index)->object.scale);
		}
	}
	else if (!strncmp(text, "hs:", 3))
		hs_compile_and_evaluate(text + 3);
	else if (!strncmp(text, "count:", 6))
	{
		/* (count:<encounter or squad>: its living actors logged) */
		long reference;

		if (ai_index_from_string(global_scenario_get(), text + 6, &reference))
			shadowrun_mode_log("test: %s has %d living", text + 6, (int)ai_scripting_living_count(reference));
		else
			shadowrun_mode_log("test: no ai %s", text + 6);
	}
	else if (!strncmp(text, "look:", 5))
	{
		/* (the flying camera that far in front of the player's unit,
		looking back at it: its head, its race's size; negative, that far
		behind it looking ahead) */
		struct player_datum *player = player_try_and_get(player_index);
		struct unit_datum *unit = player && player->unit_index != NONE ?
			(struct unit_datum *)object_try_and_get(player->unit_index) : NULL;

		if (unit)
		{
			real distance = (real)atof(text + 5);
			real_point3d position = unit->object.position;
			real_vector3d forward = unit->object.forward;

			position.x += forward.i * distance;
			position.y += forward.j * distance;
			position.z += 0.55f;
			/* (a negative distance: behind it, looking past it) */
			if (distance >= 0.0f)
			{
				forward.i = -forward.i;
				forward.j = -forward.j;
			}
			else
				position.z += 0.6f;
			forward.k = -0.2f;
			normalize3d(&forward);
			director_set_flying_camera(local_player_index, &position, &forward);
		}
	}
	else if (!strncmp(text, "hurt:", 5))
	{
		/* (the player's unit hurt by that much of its health, as a hit
		would: for the race's heal and rage) */
		struct player_datum *player = player_try_and_get(player_index);
		struct unit_datum *unit = player && player->unit_index != NONE ?
			(struct unit_datum *)object_try_and_get(player->unit_index) : NULL;

		if (unit && atof(text + 5) >= 1.0)
			unit_kill(player->unit_index);
		else if (unit)
		{
			unit->object.shield_vitality = 0.0f;
			unit->object.body_vitality = MAX(unit->object.body_vitality - (real)atof(text + 5), 0.05f);
		}
	}
	else if (!strncmp(text, "slot:", 5))
	{
		/* (a slot's button pressed: 0 LB, 1 RB, 2 LT) */
		boolean down[3] = { FALSE, FALSE, FALSE };
		long slot = PIN(atol(text + 5), 0, 2);

		down[slot] = TRUE;
		menu->slot_held[slot] = FALSE;
		shadowrun_slots_update(player_index, menu, down);
		menu->slot_held[slot] = FALSE;
	}
	else if (!strcmp(text, "slots"))
	{
		/* (the slots' items, logged) */
		long slot;
		char line[128] = "";

		for (slot = 0; slot < 3; slot++)
		{
			long item = menu->slots_set ? menu->slot_items[slot] : slot == 2 ? 0 : NONE;
			size_t used = strlen(line);

			snprintf(line + used, sizeof(line) - used, "%s%s=%s", slot ? " " : "", slot == 0 ? "LB" : slot == 1 ? "RB" : "LT",
				item != NONE ? shadowrun_slot_item_name(item) : "none");
		}
		shadowrun_mode_log("test: slots %s", line);
	}
	else if (!strcmp(text, "drop"))
	{
		/* (the weapon in hand dropped: the next one readied) */
		unit_drop_current_weapon(unit_index, TRUE);
	}
	else if (!strncmp(text, "melee:", 6))
		shadowrun_test_melee_hold = MAX(atol(text + 6), 1);
	else if (!strcmp(text, "owned"))
	{
		/* (the magic and tech the player's unit has, logged) */
		long index;
		char line[256] = "";

		for (index = 0; index < NUMBER_OF_SHADOWRUN_ABILITIES; index++)
		{
			size_t used = strlen(line);

			if (shadowrun_abilities_count(player_index, index) > 0)
				snprintf(line + used, sizeof(line) - used, " %s", shadowrun_abilities_slot_name(index + 1));
		}
		for (index = 0; index < NUMBER_OF_SHADOWRUN_TECH; index++)
		{
			size_t used = strlen(line);

			if (shadowrun_abilities_tech_level(player_index, index) > 0)
				snprintf(line + used, sizeof(line) - used, " %s", shadowrun_abilities_tech_name(index));
		}
		shadowrun_mode_log("test: owned:%s", *line ? line : " nothing");
	}
	else if (!strncmp(text, "hold:", 5))
	{
		long slot = 0, ticks = 20;

		sscanf(text + 5, "%ld %ld", &slot, &ticks);
		shadowrun_test_slot_hold[PIN(slot, 0, 2)] = ticks;
	}
	else if (!strncmp(text, "grid:", 5))
	{
		/* (the grid schemes' cursor put on a cell) */
		sscanf(text + 5, "%ld %ld", &menu->grid_column, &menu->grid_row);
		menu->wheel_slot = shadowrun_grid_item(shadowrun_mode_wheel_scheme(), menu->grid_column, menu->grid_row);
	}
	else if (!strcmp(text, "frag") || !strcmp(text, "fragged"))
	{
		/* (a kill as a weapon's: frag, the nearest other player's unit
		killed by this player's; fragged, this one's by that one's. The
		host's: a client's kill is its host's to make) */
		struct player_datum *self = player_try_and_get(player_index);
		struct data_iterator iterator;
		struct player_datum *other;
		long other_index = NONE;
		real best = 1.0e9f;

		data_iterator_new(&iterator, player_data);
		while (self && self->unit_index != NONE && (other = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			real distance;

			if (iterator.datum_index == player_index || other->unit_index == NONE)
				continue;
			distance = distance_squared3d(&object_get(other->unit_index)->object.position,
				&object_get(self->unit_index)->object.position);
			if (distance < best)
			{
				best = distance;
				other_index = iterator.datum_index;
			}
		}
		if (other_index != NONE && !shadowrun_network_client())
		{
			long killer = text[4] ? other_index : player_index;
			long victim = text[4] ? player_index : other_index;
			struct unit_datum *dead = unit_get(player_get(victim)->unit_index);

			/* (its attacker, as a shot records one: Halo's statistics
			credit the kill to it, game_statistics_record_kill) */
			csmemset(dead->unit.attackers, 0, sizeof(dead->unit.attackers));
			dead->unit.attackers[0].game_time_stamp = (unsigned long)game_time_get();
			dead->unit.attackers[0].damage_inflicted = 1.0f;
			dead->unit.attackers[0].object_index = player_get(killer)->unit_index;
			dead->unit.attackers[0].player_index = killer;
			{
				long attacker;

				for (attacker = 1; attacker < MAXIMUM_ATTACKERS_PER_UNIT; attacker++)
					dead->unit.attackers[attacker].player_index = dead->unit.attackers[attacker].object_index = NONE;
			}
			unit_kill(player_get(victim)->unit_index);
			shadowrun_mode_log("test: %s: player %08lX's unit killed by player %08lX's", text, (unsigned long)victim,
				(unsigned long)killer);
		}
		else
			shadowrun_mode_log("test: %s: no one to kill (or a client's)", text);
	}
	else if (!strncmp(text, "wait:", 5))
		next_time = now + atol(text + 5) * TICKS_PER_SECOND;
	else if (!strncmp(text, "grenades:", 9))
	{
		/* (the player's unit given that many grenades: for the enemies'
		dodges, shadowrun_enemies.c) */
		struct player_datum *player = player_try_and_get(player_index);

		if (player && player->unit_index != NONE && object_try_and_get(player->unit_index))
			unit_get(player->unit_index)->unit.grenade_counts[0] = (char)atol(text + 9);
	}
	if (!done)
		return;
	shadowrun_mode_log("test: plan step \"%s\"", text);
	step += length;
	if (*step == ',')
		step++;
	if (strncmp(text, "wait:", 5))
		next_time = now + TICKS_PER_SECOND;
}

/* 2005's slots each tick (its unit's 0x17DF10 with 0x17AB30, its
assignment 0x948F0): with the wheel open, a slot's button takes the
wheel's item ("Press to Assign", "Press to Replace"); shut, it uses its
item: its magic cast or the grenade thrown, as the grenade button does
with it selected (shadowrun_abilities_player_control). LT starts with
the grenade */
static void shadowrun_slots_set(
	struct shadowrun_buy_menu *menu)
{
	if (!menu->slots_set)
	{
		menu->slot_items[0] = NONE;
		menu->slot_items[1] = NONE;
		menu->slot_items[2] = 0;
		menu->slots_set = TRUE;
	}
}

/* an item bought with a slot's button (shadowrun_buy_menu_bought_on_slot)
put there once the player has it, each tick, the menu open or not; a
purchase its host refused is let go after two seconds */
static void shadowrun_slots_take_bought(
	long player_index,
	struct shadowrun_buy_menu *menu)
{
	long slot = menu->bought_slot - 1;
	long item = menu->bought_slot_item;
	long other;

	if (!VALID_INDEX(slot, 3))
		return;
	shadowrun_slots_set(menu);
	if (!shadowrun_slot_item_owned(player_index, item))
	{
		if (game_time_get() > menu->bought_slot_time + 2 * TICKS_PER_SECOND)
			menu->bought_slot = 0;
		return;
	}
	menu->bought_slot = 0;
	/* (one slot an item: taken from another) */
	for (other = 0; other < 3; other++)
	{
		if (menu->slot_items[other] == item)
			menu->slot_items[other] = NONE;
	}
	menu->slot_items[slot] = item;
	menu->slot_flash_time[slot] = game_time_get();
	shadowrun_mode_log("slots: player %08lX put %s on %s (bought there)", (unsigned long)player_index,
		shadowrun_slot_item_name(item), slot == 0 ? "LB" : slot == 1 ? "RB" : "LT");
}

/* ours: a magic newly had (bought with A, picked up, or given) goes on
LB, else RB, when one is empty and no slot has it yet. FASA's 2005 build
put a magic on a slot only from its wheel or a slot's button in the buy
menu, and players who bought with A found no slot to cast it from */
static void shadowrun_slots_fill(
	long player_index,
	struct shadowrun_buy_menu *menu)
{
	unsigned long owned = 0;
	long place;

	shadowrun_slots_set(menu);
	for (place = 1; place <= (long)NUMBEROF(shadowrun_wheel_slots); place++)
	{
		long item = place < (long)NUMBEROF(shadowrun_wheel_slots) ? shadowrun_wheel_slots[place] : shadowrun_wheel_more[1];
		long slot;

		if (item <= 0 || !shadowrun_slot_item_owned(player_index, item))
			continue;
		owned |= 1UL << item;
		if (menu->magic_owned & (1UL << item))
			continue;
		if (menu->slot_items[0] == item || menu->slot_items[1] == item || menu->slot_items[2] == item)
			continue;
		for (slot = 0; slot < 2; slot++)
		{
			if (menu->slot_items[slot] == NONE)
			{
				menu->slot_items[slot] = item;
				menu->slot_flash_time[slot] = game_time_get();
				shadowrun_mode_log("slots: player %08lX put %s on %s (had anew, the slot empty)", (unsigned long)player_index,
					shadowrun_slot_item_name(item), slot == 0 ? "LB" : "RB");
				break;
			}
		}
	}
	menu->magic_owned = owned;
}

static void shadowrun_slots_update(
	long player_index,
	struct shadowrun_buy_menu *menu,
	boolean const *slot_down)
{
	long slot;

	shadowrun_slots_set(menu);
	for (slot = 0; slot < 3; slot++)
	{
		boolean pressed = slot_down[slot] && !menu->slot_held[slot];
		long item = menu->slot_items[slot];

		menu->slot_held[slot] = slot_down[slot];
		/* (an item no longer owned leaves its slot) */
		if (item > 0 && !shadowrun_slot_item_owned(player_index, item))
			menu->slot_items[slot] = item = NONE;
		if (!pressed)
			continue;
		if (menu->wheel_open)
		{
			long other;

			/* (one slot an item: taken from another) */
			for (other = 0; other < 3; other++)
			{
				if (menu->slot_items[other] == menu->wheel_slot)
					menu->slot_items[other] = NONE;
			}
			menu->slot_items[slot] = menu->wheel_slot;
			menu->slot_flash_time[slot] = game_time_get();
			shadowrun_mode_log("slots: player %08lX put %s on %s", (unsigned long)player_index,
				shadowrun_slot_item_name(menu->wheel_slot), slot == 0 ? "LB" : slot == 1 ? "RB" : "LT");
			continue;
		}
		if (item == NONE)
			continue;
		if (item >= SHADOWRUN_SLOT_TECH)
		{
			/* (Grapple: the light button for a moment, which a network
			client's host sees too; the rest turn on and off) */
			if (item - SHADOWRUN_SLOT_TECH == SHADOWRUN_TECH_GRAPPLE)
				menu->grapple_ticks = 2;
			else
				shadowrun_abilities_use_tech(player_index, item - SHADOWRUN_SLOT_TECH);
			menu->slot_flash_time[slot] = game_time_get();
			continue;
		}
		shadowrun_abilities_select(player_index, item);
		if (shadowrun_network_client())
			shadowrun_network_request(player_index, _shadowrun_request_select, item);
		menu->slot_flash_time[slot] = game_time_get();
		menu->slot_cast_ticks = 2;
	}
}

/* a number key down for the first local player: on the desktop the
platform's keyboard as the game's actions read it (its debug keyboard
has keys only while the console is open: xinput_sdl.c), elsewhere the
game's */
static boolean shadowrun_number_key_down(
	short number)
{
#ifdef HALO_SHADOWRUN_XBOX
	return input_key_is_down((short)(_key_1 + number - 1));
#else
	unsigned long halo_keyboard_number_keys(void);

	return (halo_keyboard_number_keys() & (1UL << (number - 1))) != 0;
#endif
}

/* the first local player's keyboard B, the menu's open and close key: on
the desktop as the number keys are read (shadowrun_number_key_down) */
static boolean shadowrun_b_key_down(
	void)
{
#ifdef HALO_SHADOWRUN_XBOX
	return input_key_is_down(_key_b);
#else
	unsigned long halo_keyboard_game_menu_keys(void);

	return (halo_keyboard_game_menu_keys() & 0x1UL) != 0; /* (HALO_KEYBOARD_GAME_MENU_B) */
#endif
}

/* the first local player's keyboard back keys, Escape and Backspace, as the
port's menus read them: the desktop's (the Xbox's controller B is its back) */
static boolean shadowrun_back_key_down(
	void)
{
#ifdef HALO_SHADOWRUN_XBOX
	return FALSE;
#else
	unsigned long halo_keyboard_game_menu_keys(void);

	return (halo_keyboard_game_menu_keys() & 0x2UL) != 0; /* (HALO_KEYBOARD_GAME_MENU_BACK) */
#endif
}

void shadowrun_buy_menu_player_input(
	short local_player_index,
	real *throttle_forward,
	real *throttle_left,
	unsigned long *unit_control_flags,
	boolean accept,
	boolean back)
{
	struct shadowrun_buy_menu *menu = shadowrun_buy_menu_get(local_player_index);
	struct gamepad_state const *gamepad;
	long unit_index;
	long player_index;
	boolean toggle, wheel;
	boolean keyboard_back;
	boolean new_tick;
	boolean slot_style;
	boolean slot_down[3];
	boolean melee, melee_free, melee_tap;

	/* (in its campaign too, without a game type: the wheel, 2004 0x9B810;
	the menu opens only with its game type, shadowrun_buy_menu_open) */
	if (!menu || !shadowrun_mode_active())
		return;
	/* (Halo's other game types play without the mode's controls; a test's
	plan still runs there: HALO_SHADOWRUN_TEST_PLAN) */
	if (!game_engine_shadowrun_shop() && game_engine_running())
	{
		shadowrun_test_plan(local_player_index, menu, unit_control_flags);
		return;
	}
	player_index = shadowrun_local_player(local_player_index, &unit_index);
	if (player_index == NONE)
		return;
	/* (each tick once: this is called each frame) */
	new_tick = menu->input_time != game_time_get();
	menu->input_time = game_time_get();
	gamepad = input_get_gamepad_state(local_player_index);
	/* (A and B, or the keyboard's jump key and its key for B: the
	player's input's accept and back) */
	slot_style = shadowrun_mode_style(_shadowrun_feature_hud) == _shadowrun_style_2005;
	/* (the keyboard's Escape and Backspace back out of an open menu a page
	at a time, as the port's menus' do. Escape is also the pause key, whose
	START would open or shut the whole menu: while one of them is taken as
	back, and until it is let go, START is not read) */
	{
		boolean back_key = local_player_index == 0 && shadowrun_back_key_down();

		if (!back_key)
			menu->back_key_taken = menu->back_key_ignored = FALSE;
		else if (!menu->back_key_held && !menu->open)
			menu->back_key_ignored = TRUE;
		menu->back_key_held = back_key;
		keyboard_back = back_key && menu->open && !menu->back_key_ignored;
		if (keyboard_back)
			menu->back_key_taken = TRUE;
	}
	/* (its abstract 14: 2004's default controls put it on black, 2005's on
	START (its 0xBBD00, control 14 = button 12), RB being a slot there;
	START opens it only while its game type runs, 0x89970, and pauses
	nothing then: shadowrun_buy_menu_takes_start. So FASA's campaign
	loadout page had no button in the 2005 style: START is Halo's pause in
	a campaign. There BACK, which a campaign leaves unused, opens and shuts
	it; BLACK does in the 2004 style, as in a game) */
	toggle = (gamepad && !slot_style &&
			gamepad->analog_buttons[_gamepad_analog_button_black] > gamepad->analog_button_thresholds[_gamepad_analog_button_black]) ||
		(gamepad && slot_style && game_engine_shadowrun_shop() && gamepad->buttons[_gamepad_binary_button_start] &&
			!menu->back_key_taken) ||
		(gamepad && slot_style && !game_engine_running() && shadowrun_abilities_loadout_count() > 0 &&
			!shadowrun_mode_online_game() && gamepad->buttons[_gamepad_binary_button_back]) ||
		(local_player_index == 0 && shadowrun_b_key_down());
	slot_down[0] = (gamepad && gamepad->analog_buttons[_gamepad_analog_button_white] > gamepad->analog_button_thresholds[_gamepad_analog_button_white]) ||
		(local_player_index == 0 && shadowrun_number_key_down(1));
	slot_down[1] = (gamepad && slot_style &&
			gamepad->analog_buttons[_gamepad_analog_button_black] > gamepad->analog_button_thresholds[_gamepad_analog_button_black]) ||
		(local_player_index == 0 && shadowrun_number_key_down(2));
	slot_down[2] = TEST_FLAG(*unit_control_flags, _unit_control_throw_grenade_bit);
	if (local_player_index == 0)
	{
		long slot;

		for (slot = 0; slot < 3; slot++)
		{
			if (shadowrun_test_slot_hold[slot] > 0)
			{
				slot_down[slot] = TRUE;
				if (new_tick)
					shadowrun_test_slot_hold[slot]--;
			}
		}
	}
	melee = TEST_FLAG(*unit_control_flags, _unit_control_use_equipment_bit);
	if (local_player_index == 0 && shadowrun_test_melee_hold > 0)
	{
		melee = TRUE;
		if (new_tick)
			shadowrun_test_melee_hold--;
	}
	/* (the melee button: FASA's controls made it the wheel's alone, its
	presets 15 and 6 (2004 0x9B810, 2005 0xA7AB0 takes its bit off), so no
	weapon but a melee one could hit. Ours: the wheel's schemes opened by a
	hold (5, 6 and 2004's) open it once it is held a moment, and a tap
	melees; the schemes whose wheel is on other buttons (0, 4) melee with
	it as Halo does; the toggle schemes (1 to 3) keep it the wheel's. With
	shadowrun.gun_melee off (the host's in a network game) it is FASA's:
	the wheel's alone, and only a melee weapon's fire swings, below) */
	{
		short scheme = slot_style ? shadowrun_mode_wheel_scheme() : 6;
		boolean gun_melee = shadowrun_mode_option_boolean("shadowrun.gun_melee");

		melee_free = gun_melee && (scheme == 0 || scheme == 4);
		melee_tap = gun_melee && scheme >= 5;
	}
	if (melee_tap && new_tick)
	{
		if (melee)
			menu->melee_held_ticks++;
		else
		{
			if (menu->melee_held_ticks > 0 && menu->melee_held_ticks < SHADOWRUN_WHEEL_HOLD_TICKS && !menu->wheel_open &&
				!menu->open)
			{
				menu->melee_ticks = 2;
			}
			menu->melee_held_ticks = 0;
		}
	}
	wheel = (melee_tap ? melee && (menu->melee_held_ticks >= SHADOWRUN_WHEEL_HOLD_TICKS || menu->wheel_open) : melee) ||
		menu->test_wheel;
	back = back || keyboard_back;

	/* (a press seen in any frame, acted on at the tick) */
	menu->accept_pressed |= accept && !menu->accept_held;
	menu->back_pressed |= back && !menu->back_held;
	menu->toggle_pressed |= toggle && !menu->toggle_held;
	menu->accept_held = accept;
	menu->back_held = back;
	menu->toggle_held = toggle;
	{
		boolean start = gamepad && gamepad->buttons[_gamepad_binary_button_start] && !menu->back_key_taken;

		menu->start_pressed |= start && !menu->start_held;
		menu->start_held = start;
		if (!start)
			menu->start_shut = FALSE;
	}
	if (!game_engine_shadowrun_menus_held())
		menu->shut_this_phase = FALSE;
	if (new_tick && unit_index == NONE)
	{
		shadowrun_hint_input(menu);
		menu->accept_pressed = menu->back_pressed = menu->toggle_pressed = FALSE;
		/* (a test plan's steps that only look) */
		shadowrun_test_plan(local_player_index, menu, unit_control_flags);
		return;
	}
	if (new_tick)
	{
		wchar_t message[128];

		/* (a game type the map can't hold, said once a player is in it) */
		if (shadowrun_mode_take_map_message(message, NUMBEROF(message)))
			hud_print_message(local_player_index, message);
	}
	if (new_tick)
	{
		/* (abstract 14: open or close) */
		if (menu->toggle_pressed)
		{
			if (menu->open)
				shadowrun_buy_menu_shut(local_player_index, menu);
			else
				shadowrun_buy_menu_open(local_player_index);
		}
		/* (port: START, or the keyboard's pause key, shuts an open menu in
		either style: shadowrun_buy_menu_takes_start) */
		else if (menu->open && menu->start_pressed)
		{
			shadowrun_buy_menu_shut(local_player_index, menu);
			menu->start_shut = TRUE;
		}
		menu->start_pressed = FALSE;
		if (menu->open)
		{
			long select_slot = NONE;

			/* (the 2005 build's: LB, RB or LT in the open menu selects, and
			an item bought with one goes on that slot, its 0xA65F0 and
			0xA7AB0. Its "Press to Assign") */
			if (slot_style)
			{
				long slot;

				for (slot = 0; slot < 3; slot++)
				{
					if (slot_down[slot] && !menu->slot_held[slot] && select_slot == NONE)
						select_slot = slot;
					menu->slot_held[slot] = slot_down[slot];
				}
			}
			if (menu->accept_pressed)
				shadowrun_buy_menu_select(local_player_index, menu, NONE);
			else if (select_slot != NONE)
				shadowrun_buy_menu_select(local_player_index, menu, select_slot);
			else if (menu->back_pressed)
				shadowrun_buy_menu_back(local_player_index, menu);
			if (menu->open)
				shadowrun_buy_menu_move(local_player_index, menu, *throttle_forward, *throttle_left);
			/* (abstract 17, the right trigger: a rack) */
			if (menu->open && TEST_FLAG(*unit_control_flags, _unit_control_weapon_primary_trigger_bit))
				shadowrun_buy_menu_rack(local_player_index, menu);
		}
		else
		{
			short scheme = slot_style ? shadowrun_mode_wheel_scheme() : 6;
			boolean wheel_pressed = wheel && !menu->wheel_held;

			menu->wheel_held = wheel;
			/* (the 2005 schemes: 0 no assignment, the wheel never opens; 1, 2
			and 3 open and shut with a press; 4 opens for a slot held; 5 and 6
			while held, 5 using its item as it is let go) */
			if (slot_style && scheme == 0)
				wheel = FALSE;
			else if (slot_style && scheme >= 1 && scheme <= 3)
			{
				if (wheel_pressed && menu->wheel_open)
				{
					menu->wheel_open = FALSE;
					wheel = FALSE;
				}
				else
					wheel = menu->wheel_open || wheel_pressed;
			}
			else if (slot_style && scheme == 4)
				wheel = menu->radio_slot != 0;
			if (slot_style && (scheme == 1 || scheme == 2) && wheel)
			{
				if (!menu->wheel_open)
				{
					menu->wheel_open = TRUE;
					menu->grid_column = menu->grid_row = 0;
					menu->grid_latch = TRUE;
					menu->wheel_slot = shadowrun_abilities_selected(player_index);
					if (menu->open)
						shadowrun_buy_menu_close(local_player_index);
				}
				shadowrun_grid_move(menu, player_index, scheme, *throttle_forward, *throttle_left);
			}
			/* (preset 15's wheel: melee held, its 0x9B810; the menu shut) */
			else if (wheel && !menu->wheel_open)
			{
				menu->wheel_open = TRUE;
				menu->wheel_slot = shadowrun_abilities_selected(player_index);
				menu->wheel_place = 0;
				menu->wheel_page = 0;
				/* (the buy list shut under it) */
				if (menu->open)
					shadowrun_buy_menu_close(local_player_index);
			}
			else if (wheel && menu->wheel_open)
			{
				long place = shadowrun_wheel_place(*throttle_forward, *throttle_left);

				boolean reload = TEST_FLAG(*unit_control_flags, _unit_control_weapon_reload_bit);

				/* (X turns the page: the magic, the tech) */
				if (reload && !menu->reload_held)
				{
					menu->wheel_page = shadowrun_wheel_next_page(player_index, menu->wheel_page);
					menu->wheel_place = 0;
				}
				menu->reload_held = reload;
				SET_FLAG(*unit_control_flags, _unit_control_weapon_reload_bit, FALSE);
				if (place > 0 && place != menu->wheel_place)
				{
					long slot = shadowrun_wheel_item(menu->wheel_page, place);

					menu->wheel_place = place;
					if (shadowrun_slot_item_owned(player_index, slot))
						menu->wheel_slot = slot;
				}
			}
			else if (!wheel && menu->wheel_open && slot_style)
			{
				/* (2005's: let go, it closes; its slots were assigned while
				it was open. Scheme 5: its item used as it closes) */
				menu->wheel_open = FALSE;
				if (scheme == 5 && menu->wheel_slot >= SHADOWRUN_SLOT_TECH)
				{
					if (menu->wheel_slot - SHADOWRUN_SLOT_TECH == SHADOWRUN_TECH_GRAPPLE)
						menu->grapple_ticks = 2;
					else
						shadowrun_abilities_use_tech(player_index, menu->wheel_slot - SHADOWRUN_SLOT_TECH);
				}
				else if (scheme == 5 && (menu->wheel_slot == 0 ||
					(menu->wheel_slot > 0 && shadowrun_abilities_count(player_index, menu->wheel_slot - 1) > 0)))
				{
					shadowrun_abilities_select(player_index, menu->wheel_slot);
					if (shadowrun_network_client())
						shadowrun_network_request(player_index, _shadowrun_request_select, menu->wheel_slot);
					menu->slot_cast_ticks = 2;
				}
			}
			else if (!wheel && menu->wheel_open && menu->wheel_slot >= SHADOWRUN_SLOT_TECH)
			{
				/* (2004's: a tech let go on is used) */
				menu->wheel_open = FALSE;
				if (menu->wheel_slot - SHADOWRUN_SLOT_TECH == SHADOWRUN_TECH_GRAPPLE)
					menu->grapple_ticks = 2;
				else
					shadowrun_abilities_use_tech(player_index, menu->wheel_slot - SHADOWRUN_SLOT_TECH);
			}
			else if (!wheel && menu->wheel_open)
			{
				menu->wheel_open = FALSE;
				shadowrun_abilities_select(player_index, menu->wheel_slot);
				/* (a network client asks its host too: its selection
				stands meanwhile) */
				if (shadowrun_network_client())
					shadowrun_network_request(player_index, _shadowrun_request_select, menu->wheel_slot);
				shadowrun_mode_log("magic: player %08lX selected %s", (unsigned long)player_index,
					shadowrun_abilities_slot_name(shadowrun_abilities_selected(player_index)));
			}
		}
		if (slot_style)
		{
			shadowrun_slots_take_bought(player_index, menu);
			shadowrun_slots_fill(player_index, menu);
		}
		if (slot_style && !menu->open)
		{
			boolean trigger = TEST_FLAG(*unit_control_flags, _unit_control_weapon_primary_trigger_bit);

			/* (scheme 4, the radio radial: a slot held a half second opens
			the wheel for it, let go puts the item there; a tap uses it) */
			if (shadowrun_mode_wheel_scheme() == 4)
			{
				boolean tapped[3];
				long slot;

				for (slot = 0; slot < 3; slot++)
				{
					tapped[slot] = FALSE;
					if (slot_down[slot])
					{
						menu->slot_hold_ticks[slot]++;
						if (menu->slot_hold_ticks[slot] == 15 && menu->radio_slot == 0)
						{
							menu->radio_slot = slot + 1;
							menu->wheel_open = TRUE;
							menu->wheel_place = 0;
							menu->wheel_page = 0;
							menu->wheel_slot = menu->slot_items[slot] != NONE ? menu->slot_items[slot] : 0;
						}
						continue;
					}
					if (menu->radio_slot == slot + 1)
					{
						long other;

						for (other = 0; other < 3; other++)
						{
							if (menu->slot_items[other] == menu->wheel_slot)
								menu->slot_items[other] = NONE;
						}
						menu->slot_items[slot] = menu->wheel_slot;
						menu->slot_flash_time[slot] = game_time_get();
						menu->wheel_open = FALSE;
						menu->radio_slot = 0;
						shadowrun_mode_log("slots: player %08lX put %s on %s (the radio radial)", (unsigned long)player_index,
							shadowrun_slot_item_name(menu->wheel_slot), slot == 0 ? "LB" : slot == 1 ? "RB" : "LT");
					}
					else if (menu->slot_hold_ticks[slot] > 0 && menu->slot_hold_ticks[slot] < 15)
						tapped[slot] = TRUE;
					menu->slot_hold_ticks[slot] = 0;
				}
				if (menu->wheel_open)
					tapped[0] = tapped[1] = tapped[2] = FALSE;
				shadowrun_slots_update(player_index, menu, tapped);
			}
			else
				shadowrun_slots_update(player_index, menu, slot_down);
			/* (RT with the wheel open: its item now, "Cast Now" / "Throw Now") */
			if (menu->wheel_open && trigger && !menu->trigger_held && menu->wheel_slot >= SHADOWRUN_SLOT_TECH)
			{
				if (menu->wheel_slot - SHADOWRUN_SLOT_TECH == SHADOWRUN_TECH_GRAPPLE)
					menu->grapple_ticks = 2;
				else
					shadowrun_abilities_use_tech(player_index, menu->wheel_slot - SHADOWRUN_SLOT_TECH);
			}
			else if (menu->wheel_open && trigger && !menu->trigger_held &&
				(menu->wheel_slot == 0 || shadowrun_abilities_count(player_index, menu->wheel_slot - 1) > 0))
			{
				shadowrun_abilities_select(player_index, menu->wheel_slot);
				if (shadowrun_network_client())
					shadowrun_network_request(player_index, _shadowrun_request_select, menu->wheel_slot);
				menu->slot_cast_ticks = 2;
			}
			menu->trigger_held = trigger;
		}
		menu->accept_pressed = menu->back_pressed = menu->toggle_pressed = FALSE;
	}
	/* (2005's slots: the grenade button is LT's slot, cast or thrown as
	its item; the white button is LB's, not the light) */
	if (slot_style)
	{
		/* (a network client's cast waits, a second at most, for its host to
		take the slot's selection: the button reaches the host in the
		player's action, which could come before the selection and cast
		what the host had selected, or throw a grenade) */
		boolean cast_waits = menu->slot_cast_ticks > 0 && shadowrun_network_client() &&
			shadowrun_network_request_pending(player_index, _shadowrun_request_select) &&
			menu->slot_cast_wait_ticks < TICKS_PER_SECOND;

		if (new_tick)
			menu->slot_cast_wait_ticks = cast_waits ? menu->slot_cast_wait_ticks + 1 : 0;
		SET_FLAG(*unit_control_flags, _unit_control_throw_grenade_bit, menu->slot_cast_ticks > 0 && !cast_waits);
		SET_FLAG(*unit_control_flags, _unit_control_integrated_light_bit, FALSE);
		/* (a slot's Grapple: the light button, as shadowrun_grapple.c reads it) */
		if (menu->grapple_ticks > 0)
		{
			SET_FLAG(*unit_control_flags, _unit_control_integrated_light_bit, TRUE);
			if (new_tick)
				menu->grapple_ticks--;
		}
		if (menu->wheel_open)
			SET_FLAG(*unit_control_flags, _unit_control_weapon_primary_trigger_bit, FALSE);
		if (new_tick && menu->slot_cast_ticks > 0 && !cast_waits)
			menu->slot_cast_ticks--;
	}

	/* (the melee button: a tap's melee, or held as Halo's; else the
	wheel's) */
	SET_FLAG(*unit_control_flags, _unit_control_use_equipment_bit,
		!menu->open && !menu->wheel_open && ((melee_free && melee) || menu->melee_ticks > 0));
	if (new_tick && menu->melee_ticks > 0)
		menu->melee_ticks--;
	/* (the open menu or wheel takes the stick, and here the buttons it
	reads) */
	if (menu->open || menu->wheel_open)
	{
		*throttle_forward = 0.0f;
		*throttle_left = 0.0f;
	}
	if (menu->open)
	{
		SET_FLAG(*unit_control_flags, _unit_control_jump_bit, FALSE);
		SET_FLAG(*unit_control_flags, _unit_control_action_bit, FALSE);
		SET_FLAG(*unit_control_flags, _unit_control_weapon_primary_trigger_bit, FALSE);
		SET_FLAG(*unit_control_flags, _unit_control_weapon_secondary_trigger_bit, FALSE);
		SET_FLAG(*unit_control_flags, _unit_control_throw_grenade_bit, FALSE);
	}
	shadowrun_test_plan(local_player_index, menu, unit_control_flags);
	/* (both builds' melee weapons, the katana and the razorclaws: their
	flag 16 (the weapon tag's 0x30A bit 0, read by 2004 0xD2FC0 and 2005
	0xDF2A0) makes the fire button a melee, 2004 0x9C055, 2005 0xA879D) */
	if (unit_index != NONE && !menu->open && !menu->wheel_open &&
		TEST_FLAG(*unit_control_flags, _unit_control_weapon_primary_trigger_bit))
	{
		long weapon_index = unit_inventory_get_weapon(unit_index, unit_get(unit_index)->unit.current_weapon_index);

		if (weapon_index != NONE &&
			TEST_FLAG(weapon_definition_get(weapon_get(weapon_index)->definition_index)->weapon.flags, SHADOWRUN_WEAPON_MELEE_BIT))
		{
			SET_FLAG(*unit_control_flags, _unit_control_weapon_primary_trigger_bit, FALSE);
			SET_FLAG(*unit_control_flags, _unit_control_use_equipment_bit, TRUE);
		}
	}
	/* (a test's switch, HALO_SHADOWRUN_TEST_ANTIMAGIC: the first local
	player throws every three seconds once the menu is shut) */
	if (local_player_index == 0 && !menu->open && getenv("HALO_SHADOWRUN_TEST_ANTIMAGIC") &&
		game_time_get() % (3 * TICKS_PER_SECOND) < 5)
	{
		SET_FLAG(*unit_control_flags, _unit_control_throw_grenade_bit, TRUE);
	}
	/* (the grenade button casts with a magic selected: as the player's
	action reaches its unit, on every machine, shadowrun_abilities.c's
	shadowrun_abilities_player_control, so a client's cast reaches its
	host in its action) */
}

/* a line of text at a rectangle (Halo's text, its 0x14C9D0 and 0x11C6F0) */
static void shadowrun_draw_text(
	long font_index,
	short justification,
	real_argb_color const *color,
	short top,
	short left,
	short bottom,
	short right,
	char const *text)
{
	rectangle2d bounds;
	wchar_t wide[128];
	long index;

	bounds.y0 = top;
	bounds.x0 = left;
	bounds.y1 = bottom;
	bounds.x1 = right;
	for (index = 0; text[index] && index < (long)NUMBEROF(wide) - 1; index++)
		wide[index] = (wchar_t)(unsigned char)text[index];
	wide[index] = 0;
	/* port: a dark copy a pixel down and right first, so the text reads
	over a bright sky or sand (FASA's has none) */
	{
		real_argb_color shadow = { color->alpha * 0.6f, 0.0f, 0.0f, 0.0f };
		rectangle2d shadow_bounds = bounds;

		offset_rectangle2d(&shadow_bounds, 1, 1);
		draw_string_set_draw_mode(font_index, NONE, justification, 0, &shadow);
		rasterizer_draw_unicode_string(&shadow_bounds, NULL, NULL, 0, wide);
	}
	draw_string_set_draw_mode(font_index, NONE, justification, 0, color);
	rasterizer_draw_unicode_string(&bounds, NULL, NULL, 0, wide);
}

void draw_quad(rectangle2d *rectangle, pixel32 color);

/* the player's name for the HUD, ASCII ("Name: $money"): its player's,
else the local profile's (a solo game's player may have none here) */
static void shadowrun_player_name(
	long player_index,
	char *name,
	long size)
{
	struct player_datum *player = player_try_and_get(player_index);
	long index = 0;

	if (player)
	{
		for (; index < (long)NUMBEROF(player->name) && player->name[index] && index < size - 1; index++)
			name[index] = player->name[index] < 0x80 ? (char)player->name[index] : '?';
	}
	name[index] = 0;
	if (!index && player && player->local_player_index != NONE)
	{
		long profile_index = player_ui_get_active_player_profile_index(player->local_player_index);
		struct player_profile profile;

		if (profile_index != NONE && player_profile_get(profile_index, &profile))
		{
			for (; profile.player_name[index] && index < (long)NUMBEROF(profile.player_name) && index < size - 1; index++)
				name[index] = profile.player_name[index] < 0x80 ? (char)profile.player_name[index] : '?';
		}
		name[index] = 0;
	}
	if (!index)
		snprintf(name, size, "Player");
}

/* hud_buy's icon (its sequence) for a slot's item: the grenade, then each
magic by its index (that bitmap is in both builds' maps) */
static short const shadowrun_slot_icons[1 + 9] = { 4, 2, 29, 3, 18, 0, 1, 32, 16, 30 };
/* a slot's item's essence cost, by its buy row (0 for the grenade) */
static long const shadowrun_slot_buy_ids[1 + 9] = { 0, 0x09, 0x0E, 0x0A, 0x0F, 0x0C, 0x0B, 0x10, 0x07, 0x0D };

/* a slot's item's hud_buy icon and buy row (its essence cost): the tech's
icons by their look in that bitmap (eye, brain, gecko, hook, glider,
crosshair, runner and shadow, struck horn) */
static short shadowrun_slot_item_icon(
	long item)
{
	switch (item - SHADOWRUN_SLOT_TECH)
	{
	case SHADOWRUN_TECH_ENHANCED_VISION: return 9;
	case SHADOWRUN_TECH_SMARTLINK: return 14;
	case SHADOWRUN_TECH_GECKO: return 7;
	case SHADOWRUN_TECH_GRAPPLE: return 12;
	case SHADOWRUN_TECH_GLIDER: return 8;
	case SHADOWRUN_TECH_ZOOM: return 25;
	case SHADOWRUN_TECH_HOLOGRAM: return 31;
	case SHADOWRUN_TECH_HEARING: return 15;
	}
	return item >= 0 && item < (long)NUMBEROF(shadowrun_slot_icons) ? shadowrun_slot_icons[item] : NONE;
}

static long shadowrun_slot_item_buy_id(
	long item)
{
	switch (item - SHADOWRUN_SLOT_TECH)
	{
	case SHADOWRUN_TECH_ENHANCED_VISION: return 0x12;
	case SHADOWRUN_TECH_SMARTLINK: return 0x19;
	case SHADOWRUN_TECH_GECKO: return 0x14;
	case SHADOWRUN_TECH_GRAPPLE: return 0x23;
	case SHADOWRUN_TECH_GLIDER: return 0x13;
	case SHADOWRUN_TECH_ZOOM: return 0x15;
	case SHADOWRUN_TECH_HOLOGRAM: return 0x16;
	case SHADOWRUN_TECH_HEARING: return 0x17;
	}
	return item >= 0 && item < (long)NUMBEROF(shadowrun_slot_buy_ids) ? shadowrun_slot_buy_ids[item] : 0;
}

/* one of a bitmap tag's sprites at a point of the view, its top left (its
0xD2390 then 0xD3360); FALSE when the tag or sprite is missing */
static boolean shadowrun_draw_sprite(
	long bitmap_index,
	short sequence,
	short x,
	short y,
	real scale,
	pixel32 color)
{
	struct bitmap_data const *bitmap = NULL;
	real_rectangle2d const *clip = NULL;
	point2d point;

	if (bitmap_index == NONE)
		return FALSE;
	hud_retrieve_bitmap_and_bounding_rect(bitmap_index, sequence, 0, &bitmap, &clip);
	if (!bitmap || !clip)
		return FALSE;
	point.x = x;
	point.y = y;
	hud_draw_bitmap_direct(bitmap, 0, &point, clip, scale, 0.0f, color, FALSE);
	return TRUE;
}

/* a sprite centered on a point by its own rectangle's size (its sprite's
pixels, scale 1) */
static boolean shadowrun_draw_sprite_centered(
	long bitmap_index,
	short sequence,
	real x,
	real y,
	pixel32 color)
{
	struct bitmap_data const *bitmap = NULL;
	real_rectangle2d const *clip = NULL;
	point2d point;

	if (bitmap_index == NONE)
		return FALSE;
	hud_retrieve_bitmap_and_bounding_rect(bitmap_index, sequence, 0, &bitmap, &clip);
	if (!bitmap || !clip)
		return FALSE;
	point.x = (short)(x - (clip->x1 - clip->x0) * (real)bitmap->width * 0.5f + 0.5f);
	point.y = (short)(y - (clip->y1 - clip->y0) * (real)bitmap->height * 0.5f + 0.5f);
	hud_draw_bitmap_direct(bitmap, 0, &point, clip, 1.0f, 0.0f, color, FALSE);
	return TRUE;
}

/* a box's outline, for a map without the 2005 build's sr_hud_medium */
static void shadowrun_draw_outline(
	short x0,
	short y0,
	short x1,
	short y1,
	pixel32 color)
{
	rectangle2d edge;

	edge.x0 = x0; edge.x1 = x1; edge.y0 = y0; edge.y1 = (short)(y0 + 2);
	draw_quad(&edge, color);
	edge.y0 = (short)(y1 - 2); edge.y1 = y1;
	draw_quad(&edge, color);
	edge.y0 = y0; edge.x1 = (short)(x0 + 2);
	draw_quad(&edge, color);
	edge.x0 = (short)(x1 - 2); edge.x1 = x1;
	draw_quad(&edge, color);
}

/* a line of 2 by 2 squares, for the wheel's cells */
static void shadowrun_draw_line(
	real x0,
	real y0,
	real x1,
	real y1,
	pixel32 color)
{
	real length = (real)sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
	long steps = (long)(length / 1.5f) + 1;
	long step;

	for (step = 0; step <= steps; step++)
	{
		real t = (real)step / (real)steps;
		rectangle2d dot;

		dot.x0 = (short)(x0 + (x1 - x0) * t);
		dot.y0 = (short)(y0 + (y1 - y0) * t);
		dot.x1 = (short)(dot.x0 + 2);
		dot.y1 = (short)(dot.y0 + 2);
		draw_quad(&dot, color);
	}
}

/* the 2005 build's magic wheel (its 0x96590, its places from 0x297234 in
records of 12 bytes): a ring of five-sided cells around the middle, a
little low, each with its magic's hud_buy icon, faint unless owned, the
one taken outlined in yellow; its name under the ring with its cost as a
bar. Placed from Punny88's frame of it (05); drawn as outlines and
hud_buy's icons, its own art (srud's magic_icons, 0x410) not used yet */
static void shadowrun_pentagon_wheel_rasterize(
	struct shadowrun_buy_menu *menu,
	long player_index,
	long font_index,
	short line_height)
{
	static real_argb_color const hud_blue = { 0.9f, 0.45882353f, 0.7294118f, 1.0f };
	long icons = tag_loaded('bitm', "shadowrunstuff\\hud_buy");
	real const center_x = 320.0f, center_y = 265.0f, ring = 62.0f, cell = 33.0f;
	long slots[9];
	long count = 0, place, index;
	long chosen = NONE;

	/* (its places: the magic, the grenade not on it, in 2004's order; or
	the tech page's) */
	for (place = 1; place < 9; place++)
	{
		long slot = shadowrun_wheel_item(menu->wheel_page, place);

		if (slot > 0 && count < (long)NUMBEROF(slots))
			slots[count++] = slot;
	}
	for (index = 0; index < count; index++)
	{
		long slot = slots[index];
		boolean owned = shadowrun_slot_item_owned(player_index, slot);
		boolean taken = slot == menu->wheel_slot;
		real angle = (real)(6.2831855f * (real)index / (real)count - 0.7853982f);
		real x = center_x + ring * (real)cos(angle);
		real y = center_y + ring * (real)sin(angle);
		pixel32 color = taken ? 0xFFE8F040 : owned ? 0xC0A0A0B0 : 0x60808090;
		long corner;

		/* (the cell: five sides, a point outward) */
		for (corner = 0; corner < 5; corner++)
		{
			real a0 = angle + (real)(6.2831855f * (real)corner / 5.0f);
			real a1 = angle + (real)(6.2831855f * (real)(corner + 1) / 5.0f);

			shadowrun_draw_line(x + cell * (real)cos(a0), y + cell * (real)sin(a0),
				x + cell * (real)cos(a1), y + cell * (real)sin(a1), color);
		}
		shadowrun_draw_sprite_centered(icons, shadowrun_slot_item_icon(slot), x, y,
			taken ? 0xFFB0D8FF : owned ? 0xC0B0D8FF : 0x50B0D8FF);
		if (taken)
			chosen = slot;
	}
	if (chosen != NONE)
	{
		short top = (short)(center_y + ring + cell + 4);
		long cost = labs(shadowrun_abilities_item_essence(player_index, shadowrun_slot_item_buy_id(chosen)));
		rectangle2d bar;

		shadowrun_draw_text(font_index, 2, &hud_blue, top, 200, (short)(top + line_height), 440,
			shadowrun_slot_item_name(chosen));
		bar.y0 = (short)(top + line_height + 2);
		bar.y1 = (short)(bar.y0 + 6);
		bar.x0 = (short)(320 - cost * 6);
		bar.x1 = (short)(320 + cost * 6);
		draw_quad(&bar, 0xC075BAFF);
	}
}

/* the grid schemes' draw (1, the periodic table; 2, twin columns): their
cells about the middle, each its item's icon, the cursor's outlined, its
name below (ours: FASA's 0x96590 and 0x8DD00 lay them out by their
tables; the spacing here) */
static void shadowrun_grid_wheel_rasterize(
	struct shadowrun_buy_menu *menu,
	long player_index,
	short scheme,
	long font_index,
	short line_height)
{
	static real_argb_color const hud_blue = { 0.9f, 0.45882353f, 0.7294118f, 1.0f };
	long icons = tag_loaded('bitm', "shadowrunstuff\\hud_buy");
	long columns = shadowrun_grid_columns(scheme), rows = shadowrun_grid_rows(scheme);
	real const cell = scheme == 1 ? 44.0f : 36.0f;
	real const left = 320.0f - cell * (real)(columns - 1) * 0.5f;
	real const top = 250.0f - cell * (real)(rows - 1) * 0.5f;
	long column, row;
	long chosen = shadowrun_grid_item(scheme, menu->grid_column, menu->grid_row);

	for (row = 0; row < rows; row++)
	{
		for (column = 0; column < columns; column++)
		{
			long item = shadowrun_grid_item(scheme, column, row);
			real x = left + cell * (real)column, y = top + cell * (real)row;
			boolean cursor = column == menu->grid_column && row == menu->grid_row;
			boolean owned;
			real half = cell * 0.45f;

			if (item < 0)
				continue;
			owned = shadowrun_slot_item_owned(player_index, item);
			shadowrun_draw_line(x - half, y - half, x + half, y - half, cursor ? 0xFFFFFF00 : 0x80B0D8FF);
			shadowrun_draw_line(x + half, y - half, x + half, y + half, cursor ? 0xFFFFFF00 : 0x80B0D8FF);
			shadowrun_draw_line(x + half, y + half, x - half, y + half, cursor ? 0xFFFFFF00 : 0x80B0D8FF);
			shadowrun_draw_line(x - half, y + half, x - half, y - half, cursor ? 0xFFFFFF00 : 0x80B0D8FF);
			shadowrun_draw_sprite_centered(icons, shadowrun_slot_item_icon(item), x, y,
				cursor ? 0xFFB0D8FF : owned ? 0xC0B0D8FF : 0x50B0D8FF);
		}
	}
	if (chosen >= 0)
	{
		short text_top = (short)(top + cell * (real)rows);

		shadowrun_draw_text(font_index, 2, &hud_blue, text_top, 160, (short)(text_top + line_height), 480,
			shadowrun_slot_item_name(chosen));
	}
}

/* the HUD's small font and its line's height (its split screen's) */
static long shadowrun_small_font(
	long font_index,
	short *height)
{
	long small_font = hud_get_small_font_index();
	struct font_header *small;

	if (small_font == NONE)
		small_font = font_index;
	small = small_font != NONE ? font_definition_get(small_font) : NULL;
	*height = small ? (short)(small->ascending_height + small->leading_height + small->descending_height) : 12;
	return small_font;
}

/* a sprite with some of its left or right cut off (its texture's rectangle
narrowed, the point moved by what the left loses), in sprite pixels */
static boolean shadowrun_draw_sprite_cut(
	long bitmap_index,
	short sequence,
	short x,
	short y,
	short cut_left,
	short keep_right,
	pixel32 color)
{
	struct bitmap_data const *bitmap = NULL;
	real_rectangle2d const *clip = NULL;
	real_rectangle2d cut;
	point2d point;
	real pixel;

	if (bitmap_index == NONE)
		return FALSE;
	hud_retrieve_bitmap_and_bounding_rect(bitmap_index, sequence, 0, &bitmap, &clip);
	if (!bitmap || !clip || bitmap->width <= 0)
		return FALSE;
	pixel = 1.0f / (real)bitmap->width;
	cut = *clip;
	cut.x0 = clip->x0 + (real)cut_left * pixel;
	if (keep_right > 0)
		cut.x1 = MIN(clip->x1, clip->x0 + (real)keep_right * pixel);
	point.x = (short)(x + cut_left);
	point.y = y;
	hud_draw_bitmap_direct(bitmap, 0, &point, &cut, 1.0f, 0.0f, color, FALSE);
	return TRUE;
}

/* the 2005 build's slot HUD (its 0x98E20, matg's Shadowrun element's
sr_hud_medium at 0x170, hud_buy at 0x160), polished: the same pieces and art,
laid out again.
FASA's own, in 640 by 480 units from Punny88's frame 03:
LB sprite at (56, 40), LT at (56, 86), RB at (421, 40),
RT at (339, 86), the sprites' own lines 77 long; LB's and LT's labels on the
line, RT's name and rounds left of its box in the small font; "Name: $money"
at (227, 46) in the large font; the menu's rows right-aligned at 291, 31
apart; "Hold BACK for score" at (50, 146); the essence column at x 50, the
health column at 576, 19 apart, from 30 above the view's foot.
Polished: the clusters mirror each other, anchored 40 in from each edge
of the canvas (wide screens too); each sprite's line cut to 12 so it runs
from the box to where its label starts; the labels in the small font,
two lines centered on their box (the name, then the count or the cost);
the essence and health columns the same height and square size, their
feet level with the foot of "Start Round" and "Lives"; the score hint at
the bottom middle, or under the menu while it is open (the menu's own
column: shadowrun_buy_menu_rasterize). With outlines where a map has no
sr_hud_medium (the 2004 build's) */
static void shadowrun_slot_hud_rasterize(
	short local_player_index,
	struct shadowrun_buy_menu *menu,
	long player_index,
	long unit_index,
	long font_index,
	rectangle2d const *window,
	short line_height)
{
	static real_argb_color const hud_blue = { 0.9f, 0.45882353f, 0.7294118f, 1.0f };
	static real_argb_color const yellow = { 0.9f, 1.0f, 1.0f, 0.3f };
	static real_argb_color const orange = { 0.9f, 1.0f, 0.5f, 0.0f };
	static char const *const labels[4] = { "LB", "RB", "LT", "RT" };
	long medium = tag_loaded('bitm', "shadowrunstuff\\hud\\sr_hud_medium");
	long icons = tag_loaded('bitm', "shadowrunstuff\\hud_buy");
	pixel32 const box_color = 0xE075BAFF;
	/* (the canvas: the view's safe area is as far in on each side) */
	short const width = (short)(window->x0 + window->x1);
	short const margin = 40;
	short const line = 12;
	/* (its sequences: 1 LB, 3 RB, 0 LT, 2 RT; 4 to 7 the lit labels) */
	static short const sequences[4] = { 1, 3, 0, 2 };
	/* (in each sprite: its box's left and right, its pill's outer edge) */
	static short const box_left[4] = { 51, 84, 50, 75 };
	static short const box_right[4] = { 89, 123, 88, 204 };
	static short const pill_edge[4] = { 6, 167, 15, 240 };
	short xs[4];
	short const ys[4] = { 36, 36, 82, 82 };
	short small_height;
	long small_font = shadowrun_small_font(font_index, &small_height);
	char text[96];
	long slot;
	long wheel_item = menu->wheel_open ? menu->wheel_slot : NONE;

	/* (left: pills 40 in; right: mirrored) */
	xs[0] = (short)(margin - pill_edge[0]);
	xs[2] = (short)(margin - pill_edge[2] + 9);
	xs[1] = (short)(width - margin - pill_edge[1]);
	xs[3] = (short)(width - margin - 9 - pill_edge[3]);
	for (slot = 0; slot < 4; slot++)
	{
		boolean right_side = slot == 1 || slot == 3;
		long item = slot < 3 && menu->slots_set ? menu->slot_items[slot] : slot < 3 && slot == 2 ? 0 : NONE;
		boolean flash = slot < 3 && game_time_get() < menu->slot_flash_time[slot] + 16 && menu->slot_flash_time[slot];
		short box_x0 = (short)(xs[slot] + box_left[slot]);
		short box_x1 = (short)(xs[slot] + box_right[slot]);
		short box_y = (short)(ys[slot] + 6);
		short center = (short)(ys[slot] + 25);
		/* (its label from the line's end: left of the box on the right) */
		short label_x = right_side ? (short)(box_x0 - line - 3) : (short)(box_x1 + line + 3);
		short cut_left = right_side ? (short)(box_left[slot] - line) : 0;
		short keep_right = right_side ? 0 : (short)(box_right[slot] + line);
		short top = (short)(center - small_height);
		short justification = right_side ? 1 : 0;
		short text_x0 = right_side ? (short)(label_x - 200) : label_x;
		short text_x1 = right_side ? label_x : (short)(label_x + 200);

		if (!shadowrun_draw_sprite_cut(medium, sequences[slot], xs[slot], ys[slot], cut_left, keep_right, box_color))
		{
			rectangle2d pill;

			shadowrun_draw_outline(box_x0, box_y, box_x1, (short)(box_y + 39), box_color);
			pill.y0 = (short)(center - small_height / 2 - 3);
			pill.y1 = (short)(center + small_height / 2 + 3);
			pill.x0 = right_side ? (short)(width - margin - 34) : margin;
			pill.x1 = (short)(pill.x0 + 34);
			shadowrun_draw_outline(pill.x0, pill.y0, pill.x1, pill.y1, box_color);
			shadowrun_draw_text(small_font, 2, &hud_blue, (short)(pill.y0 + 3), pill.x0, pill.y1, pill.x1, labels[slot]);
			{
				rectangle2d connector;

				connector.y0 = (short)(center - 1);
				connector.y1 = (short)(center + 1);
				connector.x0 = right_side ? (short)(box_x0 - line) : box_x1;
				connector.x1 = right_side ? box_x0 : (short)(box_x1 + line);
				draw_quad(&connector, box_color);
			}
		}
		if (flash)
			shadowrun_draw_sprite_cut(medium, (short)(sequences[slot] + 4), xs[slot], ys[slot], cut_left, keep_right, 0xFFFFFF40);
		if (slot == 3)
			continue;
		if (item != NONE && shadowrun_slot_item_icon(item) != NONE)
		{
			long cost = item > 0 ? labs(shadowrun_abilities_item_essence(player_index, shadowrun_slot_item_buy_id(item))) : 0;
			long pip;

			/* (a tech turned off: dim) */
			shadowrun_draw_sprite(icons, shadowrun_slot_item_icon(item), (short)(box_x0 + 3), (short)(box_y + 3), 1.0f,
				item >= SHADOWRUN_SLOT_TECH && item - SHADOWRUN_SLOT_TECH != SHADOWRUN_TECH_GRAPPLE &&
				!shadowrun_abilities_tech_on(player_index, item - SHADOWRUN_SLOT_TECH) ? 0x60FFFFFF : 0xFFFFFFFF);
			/* (under its name: the grenades' count, or its cost as a bar) */
			if (item == 0)
			{
				struct unit_datum *unit = unit_get(unit_index);
				long grenade = unit->unit.current_grenade_index >= 0 &&
					unit->unit.current_grenade_index < NUMBER_OF_UNIT_GRENADE_TYPES ? unit->unit.current_grenade_index : 0;

				snprintf(text, sizeof(text), "%ld", (long)unit->unit.grenade_counts[grenade]);
				shadowrun_draw_text(small_font, justification, &hud_blue, center, text_x0,
					(short)(center + small_height), text_x1, text);
			}
			for (pip = 0; pip < cost && pip < 8; pip++)
			{
				rectangle2d bar;

				bar.x0 = right_side ? (short)(label_x - (pip + 1) * 9) : (short)(label_x + pip * 9);
				bar.x1 = (short)(bar.x0 + 7);
				bar.y0 = (short)(center + 3);
				bar.y1 = (short)(bar.y0 + 5);
				draw_quad(&bar, 0xE0FFFF4C);
			}
		}
		if (wheel_item != NONE)
		{
			shadowrun_draw_text(small_font, justification, &yellow, top, text_x0, center, text_x1,
				item == NONE ? "Press to Assign" : "Press to Replace");
		}
		else if (item != NONE)
		{
			shadowrun_draw_text(small_font, justification, &hud_blue, top, text_x0, center, text_x1,
				shadowrun_slot_item_name(item));
		}
	}

	/* "Hold BACK for score" (multiplayer_game_text's 100, Halo's for the
	first 15 seconds, its own while the buy phase holds its menu; the
	keyboard's key named): the bottom middle, under the menu while it is
	open (drawn there) */
	if (game_engine_shadowrun_shop() && !menu->open &&
		(game_time_get() < 15 * TICKS_PER_SECOND || game_engine_shadowrun_menus_held()))
	{
		wchar_t message[64] = L"Hold BACK for score";
		char ascii[64];
		long index;
		short top = (short)(window->y1 - 2 * line_height - small_height - 4);

		input_abstraction_port_back_word(message, NUMBEROF(message));
		for (index = 0; message[index] && index < (long)NUMBEROF(ascii) - 1; index++)
			ascii[index] = message[index] < 0x80 ? (char)message[index] : '?';
		ascii[index] = 0;
		shadowrun_draw_text(small_font, 2, &hud_blue, top, 0, (short)(top + small_height), width, ascii);
	}

	/* the weapon's box: its icon inside (its weapon's HUD interface's
	message icon, hud_msg_icons, its 0x99C3E), its name and rounds left of
	it (its "%s", "%d/%d"), from the line's end */
	{
		struct unit_datum *unit = unit_get(unit_index);
		long weapon_index = unit->unit.current_weapon_index >= 0 ?
			unit->unit.weapon_object_indices[unit->unit.current_weapon_index] : NONE;
		short box_x0 = (short)(xs[3] + box_left[3]);
		short box_x1 = (short)(xs[3] + box_right[3]);
		short center = (short)(ys[3] + 25);
		short right_edge = (short)(box_x0 - line - 3);
		short left = (short)(right_edge - 200);

		if (wheel_item != NONE)
		{
			shadowrun_draw_text(small_font, 1, &orange, (short)(center - small_height), left, center, right_edge,
				wheel_item == 0 ? "Throw Now" : "Cast Now");
		}
		else if (weapon_index != NONE)
		{
			struct weapon_datum *weapon = weapon_get(weapon_index);
			char const *name = tag_get_name(weapon->definition_index);
			char const *last = name ? strrchr(name, '\\') : NULL;
			long item;

			snprintf(text, sizeof(text), "%s", last ? last + 1 : name ? name : "");
			for (item = 0; item < NUMBER_OF_SHADOWRUN_BUY_ITEMS; item++)
			{
				if (shadowrun_buy_items[item].weapon_offset >= 0 && shadowrun_buy_item_present(item) &&
					shadowrun_buy_weapon_definition(unit_index, &shadowrun_buy_items[item]) == weapon->definition_index)
				{
					snprintf(text, sizeof(text), "%s", shadowrun_buy_items[item].name);
					break;
				}
			}
			shadowrun_draw_text(small_font, 1, &hud_blue, (short)(center - small_height), left, center, right_edge, text);
		}
		if (weapon_index != NONE)
		{
			struct weapon_datum *weapon = weapon_get(weapon_index);
			byte const *weapon_definition = (byte const *)tag_get('weap', weapon->definition_index);
			long interface_index = weapon_definition ? *(long const *)(weapon_definition + 0x48C) : NONE;
			byte const *weapon_interface = interface_index != NONE ? (byte const *)tag_get('wphi', interface_index) : NULL;

			/* (its icon about the box's middle: the sprites' own points) */
			if (weapon_interface)
			{
				shadowrun_draw_sprite(tag_loaded('bitm', "ui\\hud\\bitmaps\\combined\\hud_msg_icons"),
					*(short const *)(weapon_interface + 0x13C), (short)((box_x0 + box_x1) / 2 - 48),
					(short)(ys[3] + 12), 1.0f, 0xFFB0D8FF);
			}
			/* port: no rounds for a weapon whose magazine holds none
			(Razorclaws, the katanas: FASA's "0/0") */
			{
				struct weapon_definition const *definition =
					(struct weapon_definition const *)tag_get('weap', weapon->definition_index);

				struct weapon_magazine_definition const *magazine =
					definition && definition->weapon.magazines.count > 0 && definition->weapon.magazines.address ?
					TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0, struct weapon_magazine_definition) : NULL;

				if (magazine && (magazine->rounds_loaded_maximum > 0 || magazine->rounds_total_maximum > 0))
				{
					snprintf(text, sizeof(text), "%d/%d", weapon->weapon.magazines[0].rounds_loaded,
						weapon->weapon.magazines[0].rounds_total);
					shadowrun_draw_text(small_font, 1, &hud_blue, center, left, (short)(center + small_height), right_edge,
						text);
				}
			}
		}
	}

	/* the essence column (its 0x87E00) up the left and the health column
	(its 0x874A0, eight squares lit to the unit's health) up the right: the
	same height and squares, their feet level with "Start Round"'s and
	"Lives"'s; with the wheel open "Cost:" and its item's pips above the
	essence column */
	{
		short const column_height = 150;
		short const square = 12;
		short bottom = (short)(window->y1 - line_height);
		short essence_x = (short)(margin + 4);
		short health_x = (short)(width - margin - 4 - square);
		real essence;
		long maximum;
		long pip;

		if (shadowrun_abilities_essence(player_index, &essence, &maximum) && maximum > 0)
		{
			real step = (real)(column_height - square) / (real)MAX(maximum - 1, 1);

			for (pip = 0; pip < maximum && pip < 20; pip++)
			{
				rectangle2d box;
				real fill = PIN(essence - (real)pip, 0.0f, 1.0f);

				box.x0 = essence_x;
				box.x1 = (short)(essence_x + square);
				box.y1 = (short)(bottom - (short)(pip * step));
				box.y0 = (short)(box.y1 - square);
				draw_quad(&box, 0x60102040);
				if (fill > 0.0f)
				{
					box.y0 = (short)(box.y1 - square * fill);
					draw_quad(&box, 0xE03C96FF);
				}
			}
			if (wheel_item != NONE && wheel_item > 0 && wheel_item < (long)NUMBEROF(shadowrun_slot_buy_ids))
			{
				long cost = labs(shadowrun_abilities_item_essence(player_index, shadowrun_slot_buy_ids[wheel_item]));

				/* (above the column, clear of "Start Round") */
				short cost_bottom = (short)(bottom - column_height - 6);

				shadowrun_draw_text(small_font, 0, &hud_blue, (short)(cost_bottom - small_height), essence_x,
					cost_bottom, (short)(essence_x + 40), "Cost:");
				for (pip = 0; pip < cost && pip < 10; pip++)
				{
					rectangle2d box;

					box.x0 = (short)(essence_x + 36 + pip * 11);
					box.x1 = (short)(box.x0 + 8);
					box.y1 = (short)(cost_bottom - 2);
					box.y0 = (short)(box.y1 - 8);
					draw_quad(&box, 0xE03C96FF);
				}
			}
		}
		{
			struct unit_datum *unit = unit_get(unit_index);
			real health = PIN(unit->object.body_vitality, 0.0f, 1.0f);
			real step = (real)(column_height - square) / 7.0f;

			for (pip = 0; pip < 8; pip++)
			{
				rectangle2d box;
				real fill = PIN(health * 8.0f - (real)pip, 0.0f, 1.0f);

				box.x0 = health_x;
				box.x1 = (short)(health_x + square);
				box.y1 = (short)(bottom - (short)(pip * step));
				box.y0 = (short)(box.y1 - square);
				draw_quad(&box, 0x60103010);
				if (fill > 0.0f)
				{
					box.y0 = (short)(box.y1 - square * fill);
					draw_quad(&box, 0xE032E632);
				}
			}
		}
	}
}


void shadowrun_buy_menu_rasterize(
	short local_player_index)
{
	struct shadowrun_buy_menu *menu = shadowrun_buy_menu_get(local_player_index);
	static real_argb_color const hud_blue = { 0.75f, 0.45882353f, 0.7294118f, 1.0f };
	static real_argb_color const white = { 0.75f, 1.0f, 1.0f, 1.0f };
	static real_argb_color const black = { 0.75f, 0.0f, 0.0f, 0.0f };
	static real_argb_color const green = { 0.75f, 0.0f, 1.0f, 0.0f };
	static real_argb_color const grey = { 0.5f, 0.25f, 0.25f, 0.25f };
	rectangle2d window = render.camera.window_bounds;
	long font_index = hud_get_font_index();
	struct font_header *font;
	long unit_index;
	long player_index;
	short line_height, width, middle;
	short view;
	real essence;
	long essence_maximum;
	char text[128];

	/* (without its game type, in its campaign: the selected magic, the
	essence meter and the wheel, as both its builds draw them there; the
	game type's lines and the menu only with it) */
	if (!menu || font_index == NONE || (!game_engine_shadowrun_shop() && game_engine_running()))
		return;
	player_index = shadowrun_local_player(local_player_index, &unit_index);
	if (player_index == NONE)
		return;
	/* (the menus' own map has a player with no unit: no hint there, under
	the main menu's logo and the screens over it) */
	if (unit_index == NONE && main_menu_is_active())
		return;
	/* (port: nor before the player's first unit, as a map comes up from its
	loading screen: only a player who died, or who waits to spawn in a game
	that is running, is told a hint) */
	if (unit_index == NONE)
	{
		struct player_datum const *player = player_get(player_index);

		if (player->dead_unit_index == NONE && !(game_engine_running() && player->respawn_timer > 0))
			return;
	}
	if (unit_index == NONE)
	{
		rectangle2d view = render.camera.window_bounds;
		struct font_header *hint_font = font_definition_get(font_index);

		offset_rectangle2d(&view, -render.camera.viewport_bounds.x0, -render.camera.viewport_bounds.y0);
		shadowrun_hint_rasterize(menu, font_index, &view,
			(short)(hint_font->ascending_height + hint_font->leading_height + hint_font->descending_height));
		/* (and its game type's lines, the round's time and the team's
		lives: as Halo's game type HUD, its engine's is drawn for a player
		who waits for a unit too, as one who joined late does) */
		if (!game_engine_shadowrun_running())
			return;
	}
	/* (its views: the window's place on the screen picks the layout, 0x90230:
	0 top left, 1 top right, 2 bottom left, 3 bottom right, 4 full height;
	then the window in its view's own coordinates, as 0xDE300 makes it) */
	if (render.camera.window_bounds.y1 - render.camera.window_bounds.y0 > 400)
		view = 4;
	else if (render.camera.window_bounds.x0 < 50)
		view = render.camera.window_bounds.y0 < 50 ? 0 : 2;
	else
		view = render.camera.window_bounds.y0 < 50 ? 1 : 3;
	offset_rectangle2d(&window, -render.camera.viewport_bounds.x0, -render.camera.viewport_bounds.y0);
	{
		static short logged_width = 0;

		if (logged_width != window.x0 + window.x1)
		{
			logged_width = (short)(window.x0 + window.x1);
			shadowrun_mode_log("HUD: its window (%d %d)-(%d %d)", window.x0, window.y0, window.x1, window.y1);
		}
	}
	font = font_definition_get(font_index);
	/* (a line: its font's ascent, descent and leading; in split screen
	without the descent, 0x8E230 and 0x95C60) */
	line_height = (short)(font->ascending_height + font->leading_height +
		(local_player_count() > 1 ? 0 : font->descending_height));
	width = (short)(window.x1 - window.x0);
	/* (its middle is half the window's right, 0x8E6B9) */
	middle = (short)(window.x1 / 2);

	/* its game type's HUD (its engine's 0x95C60): two lines up from the
	bottom, the phase's time centered in the left half, the capture's count
	(or "Last Man Standing") centered in the right, the team's lives to the
	right */
	{
		struct shadowrun_hud_state state;

		if (game_engine_shadowrun_hud_state(player_index, &state))
		{
			static real_argb_color const phase_blue = { 0.75f, 0.45882353f, 0.7294118f, 1.0f };
			static real_argb_color const capture_red = { 0.5f, 1.0f, 0.0f, 0.0f };
			real_argb_color time_color = { 0.75f, 0.0f, 0.5f, 0.0f };
			long seconds = state.ticks_left / TICKS_PER_SECOND;
			long minutes = seconds / 60;
			short top = (short)(window.y1 - 2 * line_height);

			seconds %= 60;
			if (state.phase != 0)
			{
				time_color = phase_blue;
				snprintf(text, sizeof(text), state.phase == 1 ? "Start Round: %ld:%02ld" : "End Round: %ld:%02ld",
					minutes, seconds);
			}
			else
			{
				if (minutes < 1 && seconds < 31)
				{
					time_color.red = 0.5f;
					time_color.green = seconds < 11 ? 0.0f : 0.5f;
				}
				/* (the 2005 build's Assault's HUD, 0xA0D00: its overtime
				counted down as "Sudden Death") */
				if (state.overtime)
					snprintf(text, sizeof(text), "Sudden Death: %ld:%02ld", minutes, seconds);
				else if (minutes > 0 || seconds > 0 || !state.artifact_taken)
					snprintf(text, sizeof(text), "%ld:%02ld", minutes, seconds);
				else
					snprintf(text, sizeof(text), "Sudden Death");
			}
			shadowrun_draw_text(font_index, 2, &time_color, top, window.x0, window.y1, middle, text);
			/* (a zombie, red, centered in the right half: its 0x95F46) */
			if (state.zombie)
			{
				static real_argb_color const zombie_red = { 0.75f, 1.0f, 0.0f, 0.0f };

				shadowrun_draw_text(font_index, 2, &zombie_red, top, middle, window.y1, window.x1, "Z O M B I E");
			}
			if (state.last_survivor || state.capturing)
			{
				if (state.last_survivor)
					snprintf(text, sizeof(text), "Last Man Standing");
				else
					snprintf(text, sizeof(text), "Time to score:%02ld", state.capture_ticks / TICKS_PER_SECOND);
				shadowrun_draw_text(font_index, 2, &capture_red, top, middle, window.y1, window.x1, text);
			}
			snprintf(text, sizeof(text), "Lives:%ld", state.lives);
			shadowrun_draw_text(font_index, 1, &phase_blue, top, middle, window.y1, (short)(window.x1 - 25), text);
		}
	}
	/* (the rest is its unit's) */
	if (unit_index == NONE)
		return;

	/* (2005's HUD: its slots, columns and weapon box, in place of 2004's
selected name and pips) */
	if (shadowrun_mode_style(_shadowrun_feature_hud) == _shadowrun_style_2005)
	{
		shadowrun_slot_hud_rasterize(local_player_index, menu, player_index, unit_index, font_index, &window, line_height);
		goto slot_hud_done;
	}

	/* the selected slot's name, top left (its 0x90230: "Grenade" for 0):
	in from the screen's left edge 50 (a view on the left in split screen)
	or 25, three lines down (one in a lower view), in the view's own
	coordinates. Polished: in a full height view, under Halo's ammo and
	health meters and its "Hold BACK for score" under them (its foot about
	115 down; three lines down sat on the meters), and on a wide screen as
	far in as the window is */
	{
		short left = view == 0 || view == 2 ? 50 : 25;
		short top = (short)((view == 2 || view == 3 ? 1 : 3) * line_height + 5);

		if (view == 4)
		{
			top = 118;
			/* (25 is 23 left of a 4:3 window's 48: kept so from a wide
			window's own left, where Halo's meters move with it) */
			left = (short)(window.x0 - 23);
		}

		shadowrun_draw_text(font_index, 0, &hud_blue, top, left, window.y1, window.x1,
			shadowrun_abilities_slot_name(shadowrun_abilities_selected(player_index)));
	}

	/* the essence meter (its 0x82410, pips 0x82160): 8 by 8, 11 apart,
	right to left from 35 in from the window's right, 60 down (28 in a
	lower view, 75 in a full height one); full, part full or empty, the
	held ones (elementals', tech's) last */
	if (shadowrun_abilities_essence(player_index, &essence, &essence_maximum))
	{
		short x = (short)(window.x1 - 35);
		short top = view == 4 ? 75 : view == 2 || view == 3 ? 28 : 60;
		long pip;

		for (pip = 0; pip < essence_maximum && pip < 32; pip++)
		{
			rectangle2d box;
			real fill = PIN(essence - (real)pip, 0.0f, 1.0f);

			x -= 3;
			box.x0 = x;
			box.x1 = (short)(x + 8);
			box.y0 = top;
			box.y1 = (short)(top + 8);
			/* (its frame, {0.7, 0.83, 1}; inside, dark blue; filled, {0.1, 0.58, 1}) */
			draw_quad(&box, 0xC0B3D4FF);
			box.x0++; box.y0++; box.x1--; box.y1--;
			draw_quad(&box, 0xC000001A);
			if (fill > 0.0f)
			{
				box.x1 = (short)(box.x0 + (box.x1 - box.x0) * fill);
				draw_quad(&box, 0xC01A94FF);
			}
			x -= 8;
		}
	}

slot_hud_done:
	if (menu->test_icons)
	{
		long icons = tag_loaded('bitm', "shadowrunstuff\\hud_buy");
		short sequence;

		for (sequence = 0; sequence < 40; sequence++)
		{
			short x = (short)(20 + (sequence % 10) * 60);
			short y = (short)(60 + (sequence / 10) * 90);

			shadowrun_draw_sprite(icons, sequence, x, y, 1.0f, 0xFFFFFFFF);
			snprintf(text, sizeof(text), "%d", sequence);
			shadowrun_draw_text(font_index, 0, &white, (short)(y + 50), x, (short)(y + 50 + line_height), (short)(x + 60), text);
		}
	}

	/* its elementals' names over them while Summon Elemental is selected
	(its nav points of type 5, 0xC99E7 -> 0xC9090 with the name; placed
	approximately: centered a line above the point) */
	{
		long summon;

		for (summon = 0; summon < 5; summon++)
		{
			real_point3d position;
			real_point3d view_point;
			real_point2d screen;
			wchar_t name[48];
			char ascii[48];
			long index;

			if (!shadowrun_abilities_summon_label(local_player_index, summon, &position, name, NUMBEROF(name)))
				continue;
			matrix4x3_transform_point(&render.frustum.world_to_view, &position, &view_point);
			if (!render_camera_view_to_screen(&render.camera, &render.frustum, &view_point, &screen))
				continue;
			screen.x -= (real)render.camera.viewport_bounds.x0;
			screen.y -= (real)render.camera.viewport_bounds.y0;
			for (index = 0; name[index] && index < (long)NUMBEROF(ascii) - 1; index++)
				ascii[index] = name[index] < 0x80 ? (char)name[index] : '?';
			ascii[index] = 0;
			shadowrun_draw_text(font_index, 2, &hud_blue, (short)(screen.y - 2 * line_height),
				(short)(screen.x - 100), (short)(screen.y - line_height), (short)(screen.x + 100), ascii);
		}
	}

	/* port: the objective markers, our own (config.toml's
	shadowrun.objective_marker, on by default). After HCH's Team HUD 2 for
	the 2004 build, which marks the artifact for both teams: over its
	carrier in red, lying loose in blue, and for the carrier its delivery
	point in yellow; each with its distance in meters (a world unit is ten
	feet). One pinned to the window's edge when it is off it, or to the
	side it is nearer when it is behind the camera */
	{
		int config_boolean(const char *name);
		struct shadowrun_hud_state objective_state;
		struct object_datum *self = object_get(unit_index);
		long objective;

		if (shadowrun_mode_option_boolean("shadowrun.objective_marker") && game_engine_shadowrun_hud_state(player_index, &objective_state))
		{
			for (objective = 0; objective < objective_state.objective_count; objective++)
			{
				static unsigned long const fills[3] = { 0xE0FF3030, 0xE03090FF, 0xE0FFD040 };
				static real_argb_color const colors[3] = {
					{ 0.9f, 1.0f, 0.35f, 0.35f }, { 0.9f, 0.4f, 0.65f, 1.0f }, { 0.9f, 1.0f, 0.85f, 0.3f } };
				long kind = objective_state.objectives[objective].kind;
				real_point3d position = objective_state.objectives[objective].position;
				real_point3d view_point;
				real_point2d screen;
				rectangle2d box;
				short x, y;
				real meters = 3.048f * sqrtf(distance_squared3d(&position, &self->object.bounding_sphere_center));

				matrix4x3_transform_point(&render.frustum.world_to_view, &position, &view_point);
				if (render_camera_view_to_screen(&render.camera, &render.frustum, &view_point, &screen))
				{
					screen.x -= (real)render.camera.viewport_bounds.x0;
					screen.y -= (real)render.camera.viewport_bounds.y0;
				}
				else
				{
					/* (behind the camera: pinned to the side it is nearer, half
					way down, so the way to turn is shown) */
					real_vector3d right, offset;

					cross_product3d(&render.camera.forward, &render.camera.up, &right);
					vector_from_points3d(&render.camera.position, &position, &offset);
					screen.x = dot_product3d(&offset, &right) >= 0.0f ? (real)window.x1 : (real)window.x0;
					screen.y = (real)((window.y0 + window.y1) / 2 - 2 * line_height);
				}
				/* (inside the essence and health columns, its distance clear
				of them) */
				x = (short)PIN(screen.x, (real)(window.x0 + 40), (real)(window.x1 - 40));
				/* (pinned below the weapon and grenade panels, a third down) */
				y = (short)PIN(screen.y, (real)(window.y0 + (window.y1 - window.y0) / 3),
					(real)(window.y1 - 2 * line_height - 4));
				/* (a small diamond: three stacked bars) */
				box.x0 = (short)(x - 2); box.x1 = (short)(x + 3); box.y0 = (short)(y - 6); box.y1 = (short)(y + 7);
				draw_quad(&box, fills[kind]);
				box.x0 = (short)(x - 4); box.x1 = (short)(x + 5); box.y0 = (short)(y - 4); box.y1 = (short)(y + 5);
				draw_quad(&box, fills[kind]);
				box.x0 = (short)(x - 6); box.x1 = (short)(x + 7); box.y0 = (short)(y - 2); box.y1 = (short)(y + 3);
				draw_quad(&box, fills[kind]);
				snprintf(text, sizeof(text), "%dm", (int)(meters + 0.5f));
				shadowrun_draw_text(font_index, 2, &colors[kind], (short)(y + 8), (short)(x - 60), (short)(y + 8 + line_height),
					(short)(x + 60), text);
			}
		}
	}

	/* the magic wheel (its 0x88560, its art not read yet: the eight
	places' names around the middle, the one taken in white) */
	if (menu->wheel_open && shadowrun_mode_style(_shadowrun_feature_wheel) == _shadowrun_style_2005)
	{
		short scheme = shadowrun_mode_style(_shadowrun_feature_hud) == _shadowrun_style_2005 ?
			shadowrun_mode_wheel_scheme() : 6;

		if (scheme == 1 || scheme == 2)
			shadowrun_grid_wheel_rasterize(menu, player_index, scheme, font_index, line_height);
		else
			shadowrun_pentagon_wheel_rasterize(menu, player_index, font_index, line_height);
	}
	else if (menu->wheel_open)
	{
		static short const place_x[9] = { 0, 0, 1, 1, 1, 0, -1, -1, -1 };
		static short const place_y[9] = { 0, -1, -1, 0, 1, 1, 1, 0, -1 };
		short center_y = (short)((window.y0 + window.y1) / 2);
		long place;

		for (place = 1; place < 9; place++)
		{
			long slot = shadowrun_wheel_item(menu->wheel_page, place);
			boolean owned = shadowrun_slot_item_owned(player_index, slot);
			/* (port: the places 175 apart and each name's box 170 wide, so
			no two names meet, "Summon Elemental" the longest; all inside
			the 640 across) */
			short x = (short)(middle + place_x[place] * 175);
			short y = (short)(center_y + place_y[place] * 3 * line_height);

			if (slot < 0)
				continue;

			shadowrun_draw_text(font_index, 2, slot == menu->wheel_slot ? &white : owned ? &hud_blue : &grey,
				y, (short)(x - 85), (short)(y + line_height), (short)(x + 85), shadowrun_slot_item_name(slot));
		}
	}

	if (!menu->open)
		return;

	/* the menu (its 0x8E230) */
	{
		long items[NUMBER_OF_SHADOWRUN_BUY_ITEMS + 16];
		long count = 0;
		long cursor_row = 0;
		long first, last, row;
		real y;
		boolean list_right = FALSE;
		boolean polished = FALSE;
		long small_font = font_index;
		short small_height = line_height;
		short list_x0 = 0;
		struct player_datum *player = player_get(player_index);
		long money = game_engine_shadowrun_money(player_index);

		if (menu->loadouts)
		{
			count = shadowrun_abilities_loadout_count();
			menu->cursor = count > 0 ? menu->cursor % count : 0;
			cursor_row = menu->cursor;
		}
		else if (menu->races)
		{
			count = shadowrun_abilities_race_count(player_index);
			menu->cursor = count > 0 ? menu->cursor % count : 0;
			cursor_row = menu->cursor;
		}
		else if (menu->gifts)
		{
			count = shadowrun_buy_teammates(player_index, 0, NULL);
			if (count == 0)
			{
				shadowrun_buy_menu_back(local_player_index, menu);
				return;
			}
			menu->cursor = menu->cursor % count;
			cursor_row = menu->cursor;
		}
		else
		{
			long item;

			for (item = 0; item < NUMBER_OF_SHADOWRUN_BUY_ITEMS; item++)
			{
				if (shadowrun_buy_items[item].category == menu->page && shadowrun_buy_item_present(item))
				{
					if (item == menu->cursor)
						cursor_row = count;
					items[count++] = item;
				}
			}
		}

		/* (2005's, polished: its own column below the slot clusters, a
		little left of the middle, in the small font: "Name: $money" and the
		page's name, then its rows, even, the one under the cursor on a bar;
		FASA's had the name at (227, 46) over rows right-aligned at 291, 31
		apart, in the large font) */
		if (shadowrun_mode_style(_shadowrun_feature_hud) == _shadowrun_style_2005)
		{
			char name[64];
			char const *page_name = menu->loadouts ? "Loadout" : menu->races ? "Race" : menu->gifts ? "Gift" :
				menu->page == _shadowrun_page_tech ? "Tech" : menu->page == _shadowrun_page_magic ? "Magic" :
				menu->page == _shadowrun_page_weapons ? "Weapon" : "";

			polished = TRUE;
			small_font = shadowrun_small_font(font_index, &small_height);
			list_x0 = (short)((window.x0 + window.x1) / 2 - 170);
			shadowrun_player_name(player_index, name, sizeof(name));
			if (menu->loadouts)
				snprintf(text, sizeof(text), "%s", name);
			else
				snprintf(text, sizeof(text), "%s: $%ld", name, money);
			shadowrun_draw_text(small_font, 0, &hud_blue, 142, (short)(list_x0 + 8), (short)(142 + small_height),
				(short)(list_x0 + 200), text);
			shadowrun_draw_text(small_font, 1, &white, 142, (short)(list_x0 + 150), (short)(142 + small_height),
				(short)(list_x0 + 300), page_name);
			{
				rectangle2d rule;

				rule.x0 = list_x0;
				rule.x1 = (short)(list_x0 + 300);
				rule.y0 = (short)(142 + small_height + 1);
				rule.y1 = (short)(rule.y0 + 1);
				draw_quad(&rule, 0xA075BAFF);
			}
		}
		else
		/* the header: the player's name to the middle, the money past it */
		{
			char name[64];
			long index;

			for (index = 0; index < (long)NUMBEROF(player->name) && player->name[index] && index < 63; index++)
				name[index] = (char)player->name[index];
			name[index] = 0;
			shadowrun_draw_text(font_index, 1, &hud_blue, (short)(2 * line_height), (short)(window.x0 + 20),
				window.y1, (short)(middle - 10), name);
			snprintf(text, sizeof(text), "Avail: %ld", money);
			shadowrun_draw_text(font_index, 0, &hud_blue, (short)(2 * line_height), (short)(middle + 50),
				window.y1, (short)(window.x1 + 20), text);
		}

		/* (the cursor's blink, each 15 ticks) */
		if (game_time_get() > menu->blink_time + SHADOWRUN_BLINK_TICKS)
		{
			menu->blink_time = game_time_get();
			menu->blink = !menu->blink;
		}

		/* five rows around the cursor */
		first = MAX(cursor_row - 2, 0);
		last = MIN(first + SHADOWRUN_MENU_ROWS - 1, count - 1);
		first = MAX(MIN(first, last - (SHADOWRUN_MENU_ROWS - 1)), 0);
		/* (from three and a half lines down the view, 1.5 lines apart: its
		0x8E773, 0x21EAF0) */
		y = (real)(3 * line_height + line_height / 2);
		if (shadowrun_mode_style(_shadowrun_feature_hud) == _shadowrun_style_2005)
		{
			/* (its rows under the name, right-aligned at 291: frame 03) */
			y = (real)(46 + line_height);
			middle = 291;
		}
		if (list_right)
			y = 140.0f;
		if (polished)
			y = (real)(142 + small_height + 6);
		for (row = first; row <= last; row++)
		{
			real_argb_color color = hud_blue;
			char name[96];
			char price[32];
			short top = (short)y;

			if (menu->loadouts)
			{
				snprintf(name, sizeof(name), "%s", shadowrun_abilities_loadout_name(row));
				price[0] = 0;
				if (row == cursor_row)
					color = menu->blink ? white : black;
			}
			else if (menu->races)
			{
				snprintf(name, sizeof(name), "%s", shadowrun_abilities_race_name(row));
				price[0] = 0;
				if (row == cursor_row)
					color = menu->blink ? white : black;
			}
			else if (menu->gifts)
			{
				long teammate;
				struct player_datum *other;
				long index;

				shadowrun_buy_teammates(player_index, row, &teammate);
				other = teammate != NONE ? player_get(teammate) : NULL;
				for (index = 0; other && index < (long)NUMBEROF(other->name) && other->name[index] && index < 63; index++)
					name[index] = (char)other->name[index];
				name[index] = 0;
				snprintf(price, sizeof(price), "%d", SHADOWRUN_GIFT_MONEY);
				if (row == cursor_row)
					color = menu->blink ? white : black;
				else if (money < SHADOWRUN_GIFT_MONEY)
					color = grey;
			}
			else
			{
				struct shadowrun_buy_item const *entry = &shadowrun_buy_items[items[row]];
				long owned = entry->category != _shadowrun_page_top ?
					shadowrun_buy_item_owned(player_index, unit_index, entry) : 0;
				long stars;

				/* (a star for each owned) */
				snprintf(name, sizeof(name), "%s", entry->name);
				for (stars = 0; stars < owned && strlen(name) + 1 < sizeof(name); stars++)
					strcat(name, "*");
				if (owned && entry->category == _shadowrun_page_tech)
					snprintf(price, sizeof(price), "%ld remove", entry->second_price);
				else
					snprintf(price, sizeof(price), "%ld", entry->price);
				if (row == cursor_row)
					color = menu->blink ? white : black;
				else if (money < entry->price)
					color = grey;
				else if (owned)
					color = green;
				if (!shadowrun_buy_item_available(player_index, unit_index, entry))
					color.alpha = 0.5f;
				/* (the top page's have no price) */
				if (entry->category == _shadowrun_page_top || entry->price == 0)
					price[0] = 0;
			}
			if (polished)
			{
				if (row == cursor_row)
				{
					rectangle2d bar;

					bar.x0 = list_x0;
					bar.x1 = (short)(list_x0 + 300);
					bar.y0 = (short)(top - 2);
					bar.y1 = (short)(top + small_height + 1);
					draw_quad(&bar, 0x8075BAFF);
					color = white;
				}
				else if (color.red == black.red && color.green == black.green && color.blue == black.blue)
					color = hud_blue;
				shadowrun_draw_text(small_font, 0, &color, top, (short)(list_x0 + 8), (short)(top + small_height),
					(short)(list_x0 + 200), name);
				if (price[0])
					shadowrun_draw_text(small_font, 1, &color, top, (short)(list_x0 + 150), (short)(top + small_height),
						(short)(list_x0 + 236), price);
			}
			else if (list_right)
			{
				/* (name from 303, price right-aligned at 479) */
				shadowrun_draw_text(font_index, 0, &color, top, (short)(middle + 12), (short)(top + line_height),
					(short)(middle + 200), name);
				if (price[0])
					shadowrun_draw_text(font_index, 1, &color, top, (short)(middle + 120), (short)(top + line_height),
						(short)(middle + 188), price);
			}
			else
			{
				shadowrun_draw_text(font_index, 1, &color, top, (short)(window.x0 + 20), (short)(top + line_height),
					middle, name);
				if (price[0])
				{
					shadowrun_draw_text(font_index, 0, &color, top, (short)(middle + 40), (short)(top + line_height),
						(short)(window.x1 + 20), price);
				}
			}
			/* its essence, a pip each, past the price (its 0x8ECDF: 0x82410 with
			0x87190 or 0x870B0; placed approximately) */
			if (!menu->gifts && !menu->races && !menu->loadouts)
			{
				long essence = labs(shadowrun_abilities_item_essence(player_index, shadowrun_buy_items[items[row]].id));
				long pip;

				/* (short of the health column, x1 - 64) */
				short pip_x = (short)(polished ? list_x0 + 244 : list_right ? middle + 192 : middle + 130);
				short pip_size = (short)(polished ? 7 : list_right ? 8 : 10);
				short pip_step = (short)(pip_size + 2);

				for (pip = 0; pip < essence && pip_x + pip * pip_step + pip_size < window.x1 - 66; pip++)
				{
					rectangle2d box;

					box.x0 = (short)(pip_x + pip * pip_step);
					box.x1 = (short)(box.x0 + pip_size);
					box.y0 = (short)(top + ((polished ? small_height : line_height) - pip_size) / 2);
					box.y1 = (short)(box.y0 + pip_size);
					draw_quad(&box, 0xC0B3D4FF);
					box.x0++; box.y0++; box.x1--; box.y1--;
					draw_quad(&box, 0xC01A94FF);
				}
			}
			y += polished ? (real)(small_height + 5) : 1.5f * (real)line_height;
		}
		/* port: ours: how to buy ammunition (abstract 17, the right
		trigger: shadowrun_buy_rack), under the rows: its price for the
		weapon in hand, dimmed where that weapon takes none */
		if (!menu->loadouts && !menu->races && !menu->gifts)
		{
			long rack_price = shadowrun_buy_rack_price(unit_index, NULL);
			real_argb_color rack_color = rack_price >= 0 && money >= rack_price ? hud_blue : grey;
			char fire[32] = "RT";
			wchar_t key[32];

			/* (the keyboard's fire key while the prompts show keys: the
			icon of fire, 20, input_abstraction.c's) */
			if (input_abstraction_port_icon_key(0, 20, FALSE, key, NUMBEROF(key)))
			{
				long index;

				for (index = 0; key[index + 1] && key[index + 1] != L']' && index < (long)sizeof(fire) - 1; index++)
					fire[index] = key[index + 1] < 0x80 ? (char)key[index + 1] : '?';
				fire[index] = 0;
			}
			if (rack_price >= 0)
				snprintf(text, sizeof(text), "%s: Ammo $%ld", fire, rack_price);
			else
				snprintf(text, sizeof(text), "%s: Ammo", fire);
			if (polished)
			{
				short top = (short)(y + 6);

				shadowrun_draw_text(small_font, 0, &rack_color, top, (short)(list_x0 + 8), (short)(top + small_height),
					(short)(list_x0 + 300), text);
				y += (real)(small_height + 5);
			}
			else
			{
				short top = (short)(y + line_height / 2);

				shadowrun_draw_text(font_index, 1, &rack_color, top, (short)(window.x0 + 20), (short)(top + line_height),
					(short)(middle + 188), text);
			}
		}
		/* (polished: the score hint under its rows) */
		if (polished && game_engine_shadowrun_shop())
		{
			wchar_t message[64] = L"Hold BACK for score";
			char ascii[64];
			long index;
			short top = (short)(y + 6);

			input_abstraction_port_back_word(message, NUMBEROF(message));
			for (index = 0; message[index] && index < (long)NUMBEROF(ascii) - 1; index++)
				ascii[index] = message[index] < 0x80 ? (char)message[index] : '?';
			ascii[index] = 0;
			shadowrun_draw_text(small_font, 0, &hud_blue, top, (short)(list_x0 + 8), (short)(top + small_height),
				(short)(list_x0 + 300), ascii);
		}
	}
}
