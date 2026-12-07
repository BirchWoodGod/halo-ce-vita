/* forge_halo3.inc: a part of forge.c (included at its end, as the other
forge_*.inc). Halo 3 Forge (multiplayer round 12): on a Halo 3 multiplayer
map (Halo 3 mode, forge_maps' halo3 entries) the palette is the map's own -
its Map Variant palettes' vehicles, weapons, equipment, scenery and
teleporters, by Halo 3's display names (h3_forge.h, kept as the level was
made) -, not every tag of the level (the made level carries the kit's
Halo CE stand-ins and its own instanced geometry as objects), and the budget
is Halo 3's as well: each kind's most a variant holds ("No more Fusion Coils:
the map allows 4") and the money of the map's Sandbox Budget, at each kind's
price. The object count (game.forge_objects) still holds.

Nothing here runs outside Halo 3 mode: forge_halo3_active is FALSE, and
without HALO_HALO2 (a build with no Halo 2/3 mode) all of it is stubs. */

#ifdef HALO_HALO2
#include "halo2/h3_forge.h"
#include "halo2/h3_forge_ui.h"

/* each palette entry's Halo 3 entry (h3_forge_get), while the palette is
Halo 3's */
static struct
{
	boolean built;
	long entry_of_palette[MAXIMUM_FORGE_PALETTE_TAGS];
} forge_halo3;

/* whether this Forge game's palette and budget are Halo 3's: a Forge game
(or a layout played) of a Halo 3 map whose palette the made level kept */
static boolean forge_halo3_active(
	void)
{
	short map_index;

	if (!forge_globals.game_active || h3_forge_count() <= 0)
		return FALSE;
	map_index = forge_map_of_level(forge_globals.game_map);
	return forge_map_is_halo3(map_index) && !_stricmp(h3_forge_map(), forge_map_short(map_index));
}

static short forge_halo3_category(
	short palette)
{
	switch (palette)
	{
	case H3_FORGE_VEHICLES:
		return _forge_category_vehicles;
	case H3_FORGE_WEAPONS:
		return _forge_category_weapons;
	case H3_FORGE_EQUIPMENT:
		return _forge_category_equipment;
	default:
		return _forge_category_scenery;
	}
}

/* the palette made of the map's (forge_palette_build's start); FALSE when
the palette is not Halo 3's (then forge_palette_build builds the usual) */
static boolean forge_halo3_palette_build(
	void)
{
	long index;
	short missing = 0, named = 0;

	forge_halo3.built = FALSE;
	if (!forge_halo3_active())
		return FALSE;
	forge_globals.palette_count = 0;
	for (index = 0; index < h3_forge_count() && forge_globals.palette_count < MAXIMUM_FORGE_PALETTE_TAGS; index++)
	{
		struct h3_forge_entry const *h3 = h3_forge_get(index);
		struct forge_palette_entry *entry;
		long tag_index;
		short other;

		if (!h3 || !h3->made_name[0])
			continue;
		tag_index = tag_loaded(h3->made_group, h3->made_name);
		if (tag_index == NONE)
		{
			missing++;
			platform_log("forge: Halo 3's %s (%s) is not in the level as %s: not offered", h3->display, h3->path,
				h3->made_name);
			continue;
		}
		/* (one made tag twice - two entries the sandbox made one weapon of -:
		the first) */
		for (other = 0; other < forge_globals.palette_count && forge_globals.palette[other].tag_index != tag_index; other++)
			;
		if (other < forge_globals.palette_count)
			continue;
		entry = &forge_globals.palette[forge_globals.palette_count];
		forge_halo3.entry_of_palette[forge_globals.palette_count] = index;
		forge_globals.palette_count++;
		entry->tag_index = tag_index;
		entry->category = forge_halo3_category(h3->palette);
		snprintf(entry->name, sizeof(entry->name), "%s", h3->display);
		/* (round 13: its display name's words in the map's own strings - "Bubble Shield" -, where the
		locale has them; else the string id made words, as before) */
		{
			char words[FORGE_NAME_SIZE];

			if (h3_forge_ui_string(h3->display_id, words, sizeof(words)))
			{
				snprintf(entry->name, sizeof(entry->name), "%s", words);
				named++;
			}
		}
	}
	forge_halo3.built = TRUE;
	platform_log("forge: Halo 3's palette of %s: %d kinds (%d not in the level, %d named from the map's strings); budget %.0f",
		h3_forge_map(), forge_globals.palette_count, missing, named, h3_forge_budget());
	return TRUE;
}

static boolean forge_halo3_built(
	void)
{
	return forge_halo3.built;
}

/* a tag's Halo 3 entry while the palette is Halo 3's, else NULL */
static struct h3_forge_entry const *forge_halo3_entry_of_tag(
	long tag_index)
{
	short index;

	if (!forge_halo3.built || !forge_halo3_active() || tag_index == NONE)
		return NULL;
	for (index = 0; index < forge_globals.palette_count; index++)
	{
		if (forge_globals.palette[index].tag_index == tag_index)
			return h3_forge_get(forge_halo3.entry_of_palette[index]);
	}
	return NULL;
}

/* what the layout's objects cost (a kind not in the map's palettes, one of
the map's own objects taken into the layout, costs nothing), and how many
of a tag it holds */
static float forge_halo3_spent(
	long tag_index,
	short *of_tag)
{
	float spent = 0.0f;
	short index;

	if (of_tag)
		*of_tag = 0;
	for (index = 0; index < forge_globals.placed_count && index < FORGE_MAXIMUM_OBJECTS; index++)
	{
		struct forge_placed const *placed = &forge_globals.placed[index];
		struct h3_forge_entry const *h3;

		if (placed->ai || placed->tag_index == NONE)
			continue;
		if (of_tag && placed->tag_index == tag_index)
			(*of_tag)++;
		h3 = forge_halo3_entry_of_tag(placed->tag_index);
		if (h3 && h3->price > 0.0f)
			spent += h3->price;
	}
	return spent;
}

/* whether one more of the tag fits Halo 3's budget (forge_place's check,
before the object count's); FALSE with the notice said */
static boolean forge_halo3_room(
	long tag_index,
	boolean quiet)
{
	struct h3_forge_entry const *h3 = forge_halo3_entry_of_tag(tag_index);
	short of_tag;
	float spent;

	if (!h3)
		return TRUE;
	spent = forge_halo3_spent(tag_index, &of_tag);
	if (h3->maximum > 0 && of_tag >= h3->maximum)
	{
		if (!quiet)
			forge_notice("No more %s: the map allows %ld.", h3->display, h3->maximum);
		return FALSE;
	}
	if (h3_forge_budget() > 0.0f && h3->price > 0.0f && spent + h3->price > h3_forge_budget() + 0.001f)
	{
		if (!quiet)
			forge_notice("Over budget: %s costs $%.0f, $%.0f of $%.0f left.", h3->display, h3->price,
				h3_forge_budget() - spent, h3_forge_budget());
		return FALSE;
	}
	return TRUE;
}

/* the HUD's budget words ("$140 / $1000"), FALSE when not Halo 3's */
static boolean forge_halo3_budget_words(
	char *words,
	int size)
{
	if (!forge_halo3.built || !forge_halo3_active() || h3_forge_budget() <= 0.0f)
		return FALSE;
	snprintf(words, (size_t)size, "$%.0f / $%.0f", forge_halo3_spent(NONE, NULL), h3_forge_budget());
	return TRUE;
}

/* a kind's line for the Forge menu's box (its price and most), FALSE when
none */
static boolean forge_halo3_item_words(
	long tag_index,
	char *words,
	int size)
{
	struct h3_forge_entry const *h3 = forge_halo3_entry_of_tag(tag_index);
	short of_tag;

	if (!h3)
		return FALSE;
	forge_halo3_spent(tag_index, &of_tag);
	if (h3->maximum > 0)
		snprintf(words, (size_t)size, "$%.0f each, %d of %ld placed", h3->price, of_tag, h3->maximum);
	else
		snprintf(words, (size_t)size, "$%.0f each, %d placed", h3->price, of_tag);
	return TRUE;
}

/* (forge_draw, the monitor flying on a Halo 3 map) Halo 3 Forge's own HUD,
the map's ui\chud\sandbox (h3_hud.c); FALSE when not drawn */
static boolean forge_halo3_hud_draw(
	short local_player_index)
{
	int h3_hud_sandbox_draw(short local_player_index, unsigned short sandbox_state, float spent, float budget);
	boolean halo3_mode_active(void);
	unsigned short state;

	if (!halo3_mode_active() || !forge_halo3_active() || !forge_halo3.built)
		return FALSE;
	/* (its reticle: holding one, on one, else the default) */
	state = forge_globals.hud_label_held ? 0x0004 : forge_globals.hud_label[0] ? 0x0002 : 0x0001;
	return h3_hud_sandbox_draw(local_player_index, state, forge_halo3_spent(NONE, NULL), h3_forge_budget()) != 0;
}

#else

static boolean forge_halo3_hud_draw(short local_player_index) { (void)local_player_index; return FALSE; }
static boolean forge_halo3_palette_build(void) { return FALSE; }
static boolean forge_halo3_built(void) { return FALSE; }
static boolean forge_halo3_room(long tag_index, boolean quiet) { (void)tag_index; (void)quiet; return TRUE; }
static boolean forge_halo3_budget_words(char *words, int size) { (void)words; (void)size; return FALSE; }
static boolean forge_halo3_item_words(long tag_index, char *words, int size) { (void)tag_index; (void)words; (void)size; return FALSE; }

#endif
