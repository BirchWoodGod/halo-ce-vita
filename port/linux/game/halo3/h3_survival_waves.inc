/*
H3_SURVIVAL_WAVES.INC (halo2/h3_survival.c)

port: a Firefight wave's squad type, from MCC's ODST files.

A game variant names, for each round's initial, main and boss waves and for the bonus round, up to
five squad types (h3_survival_variant.inc). The type is an index into the survival globals' list
(smdt firefight\survival_mode_globals: the block at 0x48, 0x14 an element: the type's name, a string
id, then a reference to a 'wave' tag, firefight\wave_templates\<name>). A wave tag's first field is a
block of its squad templates (0x28 each: the 'sqtm' reference, then at 0x1C four bytes, not known:
08 01 00 03 for a type of one template; a type of several gives each its own, the Hunters' 02 02).
The 32 types of MCC's files, by their names: brutes, brutes_grunts, brute_jetpacks, brute_stealth,
brute_chieftains, grunts, grunt_ultras, grunts_jackals, grunts_hunters, grunts_brutes_hunters,
jackals, jackal_snipers, jackals_hunters, jackals_buggers, hunters, buggers, elites, elites_grunts,
grunts_elites_hunters, then the Flood's, sentinels and the heretics'.

The scripts ask the wave's type (survival_mode_get_wave_squad) and give it to ai_place_wave. Which of
a wave's types a wave plays is not known: a wave kind's list in order (the round's first main wave
its first type, the next its second) - a STAND-IN. A wave kind of the variant with kind 0 plays its
types in that order too; MCC may pick at random for its other kind (2).

Each of an ODST level's squads names a squad template (the squad's 0x50), so ai_place_wave places
the wave's group's squads whose template the type lists (h3_campaign.c survival_wave_typed).
*/

enum
{
	H3VW_TYPES = 32,
	H3VW_TEMPLATES = 8
};

static struct
{
	boolean read;
	long count;
	struct
	{
		char name[32];
		long template_count;
		char templates[H3VW_TEMPLATES][48];
		long template_tags[H3VW_TEMPLATES];
		unsigned long words[H3VW_TEMPLATES];
	} types[H3VW_TYPES];
} h3vw;

/* the level's squad types (h3_survival_metagame_read, as the HUD reads the map) */
static void h3vw_read(struct h3_cache *cache)
{
	long tag = h3_cache_find_tag(cache, 'smdt', NULL), count = 0, k;
	struct h3_cache_tag t;
	unsigned long elements = 0;

	memset(&h3vw, 0, sizeof(h3vw));
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !t.address || !h3_cache_block(cache, t.address + 0x48, 0x14, &count, &elements) ||
		count < 1)
	{
		platform_log("h3 survival: no wave squad types in the map's survival globals (tag %ld): the waves' squads by their kind alone", tag);
		return;
	}
	h3vw.count = count < H3VW_TYPES ? count : H3VW_TYPES;
	for (k = 0; k < h3vw.count; k++)
	{
		unsigned long element = elements + 0x14 * (unsigned long)k, templates = 0;
		char const *name = h3_cache_string(cache, h3_cache_read32(cache, element));
		long wave = h3_cache_reference(cache, element + 4), n = 0, j;
		struct h3_cache_tag w;

		snprintf(h3vw.types[k].name, sizeof(h3vw.types[k].name), "%s", name && name[0] ? name : "?");
		if (wave == NONE || !h3_cache_tag_get(cache, wave, &w) || !w.address || !h3_cache_block(cache, w.address, 0x28, &n, &templates))
			continue;
		for (j = 0; j < n && j < H3VW_TEMPLATES; j++)
		{
			long template_tag = h3_cache_reference(cache, templates + 0x28 * (unsigned long)j);
			char const *template_name = template_tag != NONE ? h3_cache_tag_name(cache, template_tag) : NULL;
			char const *leaf = template_name ? strrchr(template_name, '\\') : NULL;

			snprintf(h3vw.types[k].templates[j], sizeof(h3vw.types[k].templates[j]), "%s", leaf ? leaf + 1 : template_name ? template_name : "?");
			h3vw.types[k].template_tags[j] = template_tag;
			h3vw.types[k].words[j] = h3_cache_read32(cache, templates + 0x28 * (unsigned long)j + 0x1C);
		}
		h3vw.types[k].template_count = j;
	}
	h3vw.read = TRUE;
	platform_log("h3 survival: %ld wave squad types in the map's survival globals (%s .. %s)", h3vw.count, h3vw.types[0].name,
		h3vw.types[h3vw.count - 1].name);
	if (log_on())
	{
		for (k = 0; k < h3vw.count; k++)
		{
			char list[H3VW_TEMPLATES * 60];
			long length = 0, j;

			list[0] = 0;
			for (j = 0; j < h3vw.types[k].template_count; j++)
				length += snprintf(list + length, sizeof(list) - (size_t)length, "%s%s %08lx", j ? ", " : "", h3vw.types[k].templates[j],
					h3vw.types[k].words[j]);
			platform_log("h3 survival: wave squad type %ld %s: %ld templates (%s)", k, h3vw.types[k].name, h3vw.types[k].template_count, list);
		}
	}
}

/* the squad type the wave now begun plays: the variant's for its round and kind (NONE: no variant, or none named) */
static short h3vw_wave_type(void)
{
	struct h3_survival_wave_definition const *definition;
	long at;

	if (!h3vv.read || h3v.round < 0)
		return NONE;
	if (h3v.bonus)
		definition = &h3vv.bonus_wave, at = 0;
	else if (h3v.wave <= 0)
		definition = &h3vv.waves[h3v.round > 2 ? 2 : h3v.round][0], at = 0;
	else if (h3v.wave >= h3v.waves_per_round - 1)
		definition = &h3vv.waves[h3v.round > 2 ? 2 : h3v.round][2], at = 0;
	else
		definition = &h3vv.waves[h3v.round > 2 ? 2 : h3v.round][1], at = h3v.wave - 1;
	if (definition->count < 1)
		return NONE;
	/* (STAND-IN: the kind's list in order) */
	return (short)definition->squads[(at % (definition->count < 5 ? definition->count : 5))];
}

/* (the wave now begun) whether it comes by dropship: its definition's kind's high bit, HALO_H3_SURVIVAL_DROPSHIPS=1 alone */
static boolean h3vw_wave_dropship(void)
{
	static int on = -1;
	struct h3_survival_wave_definition const *definition;

	if (on < 0)
		on = getenv("HALO_H3_SURVIVAL_DROPSHIPS") && atoi(getenv("HALO_H3_SURVIVAL_DROPSHIPS"));
	if (!on || !h3vv.read || h3v.round < 0)
		return FALSE;
	if (h3v.bonus)
		definition = &h3vv.bonus_wave;
	else
		definition = &h3vv.waves[h3v.round > 2 ? 2 : h3v.round][h3v.wave <= 0 ? 0 : h3v.wave >= h3v.waves_per_round - 1 ? 2 : 1];
	return (definition->kind & 2) != 0;
}

/* (the wave now begun) its squad type in the log */
static void h3vw_wave_log(short type)
{
	if (type == NONE)
		return;
	platform_log("h3 survival: the wave's squad type %d: %s (%s%s%s)", (int)type,
		h3vw.read && type < h3vw.count ? h3vw.types[type].name : "not in the map's list",
		h3vw.read && type < h3vw.count ? h3vw.types[type].templates[0] : "",
		h3vw.read && type < h3vw.count && h3vw.types[type].template_count > 1 ? ", " : "",
		h3vw.read && type < h3vw.count && h3vw.types[type].template_count > 1 ? h3vw.types[type].templates[1] : "");
}

/* whether a wave squad type lists a squad template (its tag); FALSE: the type is not in the map's list, or has no templates */
boolean h3_survival_type_lists_template(short type, long template_tag)
{
	long j;

	/* (no game variant: the scripts' type is the 0 survival_mode_get_wave_squad answers then, not a choice) */
	if (!h3vv.read || !h3vw.read || type < 0 || type >= h3vw.count || template_tag == NONE)
		return FALSE;
	for (j = 0; j < h3vw.types[type].template_count; j++)
	{
		if (h3vw.types[type].template_tags[j] == template_tag)
			return TRUE;
	}
	return FALSE;
}

/* a wave squad type's templates (0: not in the map's list), and template j's tag and the most and fewest squads of it a wave
places: the first two of its four bytes, read so - a STAND-IN reading, not verified: in every two-template type of MCC's files
the first bytes add up to 8 (5 + 3, 6 + 2, 4 + 4) and the second is never above the first */
long h3_survival_type_templates(short type)
{
	return h3vv.read && h3vw.read && type >= 0 && type < h3vw.count ? h3vw.types[type].template_count : 0;
}

long h3_survival_type_template(short type, long j, short *most, short *fewest)
{
	if (j < 0 || j >= h3_survival_type_templates(type))
		return NONE;
	*most = (short)((h3vw.types[type].words[j] >> 24) & 0xFF);
	*fewest = (short)((h3vw.types[type].words[j] >> 16) & 0xFF);
	return h3vw.types[type].template_tags[j];
}

/* a wave squad type's name (NULL: not in the map's list) */
char const *h3_survival_type_name(short type)
{
	return h3vw.read && type >= 0 && type < h3vw.count ? h3vw.types[type].name : NULL;
}
