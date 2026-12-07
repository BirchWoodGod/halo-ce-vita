/*
H3_CAMPAIGN_VEHICLES.INC

(a part of h3_campaign.c) A Halo 3 mission's squads' vehicles and dropships,
as its scripts use them (round 3).

What is read (MCC's layout, Assembly's Halo3MCC scnr plugin names the
fields; offsets only):
- the vehicle palette (0xF0, 0x10 a reference);
- each squad's fire teams (0x30, 0x60 each: its vehicle 0x12, its placement
  script's name 0x18) and their starting locations (0x54, 0x88 each: name
  0x4, position 0x8, facing 0x18, its vehicle 0x30, its placement script's
  name 0x4C) - a starting location that rides a vehicle;
- the scripting data's point sets (0x41C: its first element, point sets 0,
  0x34 each - a name, points 0x20 of 0x3C each: a name, position 0x20).

What is done:
- a squad the scripts place that rides vehicles gets them: a vehicle this
  engine makes (h3_vehicles.c: the Warthog, Ghost, Wraith, Chopper, ...) is
  made where its starting location is, empty - the player can take it; a
  dropship (the Phantom, the Pelican: h3_level.c makes each a scenery kind
  of no placements, "h3\dropships\<palette index>") is made there and flown;
- the starting location's placement script (its command script) runs as a
  thread of the squad's vehicle: cs_fly_to / cs_fly_by / cs_go_to (a point
  of a point set) fly the dropship there at cs_vehicle_speed, the thread
  waiting until it is there; vehicle_load_magic and ai_vehicle_enter(_immediate)
  put a squad aboard (its actors taken out of the level), vehicle_unload sets
  them down on the ground under the dropship (the squad placed again there);
  ai_erase ai_current_squad takes the dropship away; cs_run_command_script
  runs a command script on a squad's vehicle;
- ai_vehicle_get_from_starting_location (sq/location) and ai_vehicle_get
  answer the squad's vehicle (a handle: H3SV_HANDLE + its index), which a
  global keeps (set v (ai_vehicle_get_from_starting_location ...));
- ai_living_count of a squad that is all vehicles: its vehicles made and
  there (not known, as before, when none could be made);
- object_create of a named vehicle (a Hornet, a Mongoose the scripts give)
  makes it where it is placed, object_destroy takes it away;
- the harness: a script waiting on the player in a vehicle puts him in the
  driver's seat of the nearest vehicle made here.

Not here: the crews (this engine's AI does not drive Halo 3's vehicles: a
Wraith or a Ghost is made empty), the dropships' guns, the Scarab (a giant,
gint), boarding. HALO_H3_SQUAD_VEHICLES=0: none of it (as before);
HALO_H3_DROPSHIPS=0 (h3_level.c): no dropship kinds made.
*/

#ifdef H3SV_PART_TYPES
void player_control_aim_test_command(char const *arguments);

enum
{
	H3SV_MAXIMUM_VEHICLES = 96,
	H3SV_MAXIMUM_LOCATIONS = 1024,
	H3SV_MAXIMUM_PALETTE = 64,
	H3SV_MAXIMUM_SETS = 1024,
	H3SV_MAXIMUM_POINTS = 8192,
	H3SV_HANDLE = 4096,
	H3SV_DROPSHIP_SPEED = 6,        /* world units a second at cs_vehicle_speed 1 */
	H3SV_GIANT_SPEED = 2,           /* (a giant's walk) */
	H3SV_GIANT_FIRST = 1000,        /* (a giant's "palette": its character palette index past this) */
	H3SV_MAXIMUM_GIANTS = 8,
};

/* a starting location that rides a vehicle */
struct h3sv_location
{
	short squad, location, palette;
	short script;                   /* its placement (command) script, NONE none */
	float position[3], facing;
	char name[32];
};

/* a vehicle made for a squad (or a named object) */
struct h3sv_vehicle
{
	boolean live;
	boolean dropship;
	long object;
	long definition;
	short squad, location, palette, named;
	float position[3], facing;
	boolean flying;
	float target[3];
	float speed;
	long fly_since;
	long leaving_since;             /* (a dropship taken away: it climbs away first, NONE not) */
	boolean flown;                  /* (a Banshee, a Hornet its command script flies: held and moved as a dropship, not let fall) */
	long gun_next;                  /* (round 4: a Phantom's chin gun - its next shot's tick, its burst's shots left) */
	boolean vignette;               /* (round 4: flown to a vignette's anchor - custom_animation_relative -, not by a command script's point) */
	long made_tick;                 /* (round 4: its crew - its squad's actors made with it - seated in its first few seconds) */
	boolean crewed;
	short gun_burst;
};

static struct
{
	boolean on;
	char palette[H3SV_MAXIMUM_PALETTE][128];
	long palette_count;
	struct h3sv_location *locations;
	long location_count;
	struct { char name[32]; long first, count; } *sets;
	long set_count;
	struct { char name[32]; float position[3]; } *points;
	long point_count;
	struct h3sv_vehicle vehicles[H3SV_MAXIMUM_VEHICLES];
	long vehicle_count;
	long made, flights, loads, unloads, dropped, entered, not_made;
	boolean names_logged;
	/* (the giants: their character palette indices and names) */
	struct { short character; char name[32]; } giants[H3SV_MAXIMUM_GIANTS];
	long giant_count;
	long boarded_since;             /* (the player near a giant's back since, NONE not) */
	boolean giant_destroyed;        /* (object_model_target_destroyed: its engine destroyed - by the player's shots, giants_update) */
	/* (round 4: the player's projectiles seen last tick - each's datum and
	place and whether it is explosive -, the damage they did by a giant) */
	struct { long object; float position[3]; boolean explosive; } shots[64];
	long shot_count;
	float giant_damage;
	/* (round 4: the Phantoms' guns' bolt - a projectile tag of the level's, NONE
	none - looked for once a level) */
	long crews_seated, vignettes;
	boolean bolt_looked;
	long bolt;
	long bolts_fired;
} h3sv;

#else


static void vehicles_clear(void)
{
	free(h3sv.locations);
	free(h3sv.sets);
	free(h3sv.points);
	memset(&h3sv, 0, sizeof(h3sv));
}

/* a vehicle palette entry's last part ("warthog") */
static char const *vehicle_short_name(short palette)
{
	char const *slash;
	long k;

	for (k = 0; palette >= H3SV_GIANT_FIRST && k < h3sv.giant_count; k++)
	{
		if (h3sv.giants[k].character == palette - H3SV_GIANT_FIRST)
			return h3sv.giants[k].name;
	}
	if (palette < 0 || palette >= h3sv.palette_count)
		return "";
	slash = strrchr(h3sv.palette[palette], '\\');
	return slash ? slash + 1 : h3sv.palette[palette];
}

static boolean vehicle_is_dropship(short palette)
{
	char const *name = vehicle_short_name(palette);

	/* (a giant: a scenery kind, moved as a dropship is) */
	if (palette >= H3SV_GIANT_FIRST)
		return TRUE;
	return !strcmp(name, "phantom") || !strcmp(name, "pelican");
}

static long script_named(char const *name)
{
	long i;

	if (!name || !name[0])
		return NONE;
	for (i = 0; i < h3s.script_count; i++)
	{
		if (!strcmp(h3s.scripts[i].name, name))
			return i;
	}
	return NONE;
}

static void vehicles_gather(struct h3_cache *cache, unsigned long scenario)
{
	long count, i;
	unsigned long elements;

	vehicles_clear();
	h3sv.on = !h3s_odst && !(getenv("HALO_H3_SQUAD_VEHICLES") && !atoi(getenv("HALO_H3_SQUAD_VEHICLES")));
	if (!h3sv.on)
		return;
	/* the vehicle palette */
	if (h3_cache_block(cache, scenario + 0xF0, 0x10, &count, &elements))
	{
		for (i = 0; i < count && i < H3SV_MAXIMUM_PALETTE; i++)
		{
			long tag = h3_cache_reference(cache, elements + 0x10 * (unsigned long)i);
			char const *name = tag != NONE ? h3_cache_tag_name(cache, tag) : NULL;

			snprintf(h3sv.palette[i], sizeof(h3sv.palette[i]), "%s", name ? name : "");
		}
		h3sv.palette_count = i;
	}
	/* the giants: the character palette's characters whose unit is a gint */
	if (h3_cache_block(cache, scenario + 0x3A8, 0x10, &count, &elements))
	{
		for (i = 0; i < count && i < 256 && h3sv.giant_count < H3SV_MAXIMUM_GIANTS; i++)
		{
			long character = h3_cache_reference(cache, elements + 0x10 * (unsigned long)i), unit;
			struct h3_cache_tag c, t;
			char const *name, *slash;

			if (character == NONE || !h3_cache_tag_get(cache, character, &c) || (unit = h3_cache_reference(cache, c.address + 0x14)) == NONE ||
				!h3_cache_tag_get(cache, unit, &t) || t.group_tag != 'gint')
			{
				continue;
			}
			name = h3_cache_tag_name(cache, unit);
			slash = name ? strrchr(name, '\\') : NULL;
			h3sv.giants[h3sv.giant_count].character = (short)i;
			snprintf(h3sv.giants[h3sv.giant_count].name, sizeof(h3sv.giants[h3sv.giant_count].name), "%s", slash ? slash + 1 : name ? name : "giant");
			h3sv.giant_count++;
		}
	}
	h3sv.boarded_since = NONE;
	/* the squads' starting locations that ride vehicles: one vehicle a
	location that names its own, else one a fire team (at its first) */
	h3sv.locations = calloc(H3SV_MAXIMUM_LOCATIONS, sizeof(*h3sv.locations));
	if (h3sv.locations && h3_cache_block(cache, scenario + H3S_SCNR_SQUADS, H3S_SQUAD_SIZE, &count, &elements))
	{
		for (i = 0; i < count && i < h3s.squad_count; i++)
		{
			long cell_count, k, location_base = 0;
			unsigned long cells;

			if (!h3_cache_block(cache, elements + H3S_SQUAD_SIZE * (unsigned long)i + 0x30, 0x60, &cell_count, &cells))
				continue;
			for (k = 0; k < cell_count; k++)
			{
				unsigned long cell = cells + 0x60 * (unsigned long)k, locations;
				short cell_vehicle = h3_cache_read16(cache, cell + 0x12), cell_character = h3_cache_read16(cache, cell + 8);
				long g;
				long location_count, n;
				boolean own = FALSE;
				char cell_script[33];

				memset(cell_script, 0, sizeof(cell_script));
				h3_cache_read(cache, cell + 0x18, 32, cell_script);
				if (!h3_cache_block(cache, cell + 0x54, 0x88, &location_count, &locations))
					location_count = 0;
				for (n = 0; n < location_count; n++)
					own |= h3_cache_read16(cache, locations + 0x88 * (unsigned long)n + 0x30) != NONE;
				/* (a giant's fire team: the giant at its first location, its squad all vehicles') */
				for (g = 0; g < h3sv.giant_count && h3sv.giants[g].character != cell_character; g++)
					;
				if (g < h3sv.giant_count && location_count > 0 && h3sv.location_count < H3SV_MAXIMUM_LOCATIONS)
				{
					unsigned char const *l = h3_cache_at(cache, locations, 0x88);
					struct h3sv_location *o = &h3sv.locations[h3sv.location_count];

					if (l)
					{
						char script[33];

						memset(o, 0, sizeof(*o));
						o->squad = (short)i;
						o->location = (short)location_base;
						o->palette = (short)(H3SV_GIANT_FIRST + cell_character);
						o->position[0] = getf(l + 8), o->position[1] = getf(l + 12), o->position[2] = getf(l + 16);
						o->facing = getf(l + 0x18);
						memset(script, 0, sizeof(script));
						memcpy(script, l + 0x4C, 32);
						o->script = script_named(script[0] ? script : cell_script);
						h3sv.location_count++;
						h3s.squads[i].vehicles = TRUE;
					}
					location_base += location_count;
					continue;
				}
				for (n = 0; n < location_count && h3sv.location_count < H3SV_MAXIMUM_LOCATIONS; n++)
				{
					unsigned char const *l = h3_cache_at(cache, locations + 0x88 * (unsigned long)n, 0x88);
					short palette;
					struct h3sv_location *o;
					char script[33];
					char const *name;

					if (!l)
						continue;
					palette = (short)get16(l + 0x30);
					if (palette == NONE && (own || n > 0))
						continue;
					if (palette == NONE)
						palette = cell_vehicle;
					if (palette < 0 || palette >= h3sv.palette_count)
						continue;
					o = &h3sv.locations[h3sv.location_count++];
					o->squad = (short)i;
					o->location = (short)(location_base + n);
					o->palette = palette;
					o->position[0] = getf(l + 8), o->position[1] = getf(l + 12), o->position[2] = getf(l + 16);
					o->facing = getf(l + 0x18);
					memset(script, 0, sizeof(script));
					memcpy(script, l + 0x4C, 32);
					o->script = script_named(script[0] ? script : cell_script);
					name = h3_cache_string(cache, get32(l + 4));
					snprintf(o->name, sizeof(o->name), "%s", name ? name : "");
				}
				location_base += location_count;
			}
		}
	}
	/* the point sets */
	{
		long data_count;
		unsigned long data;

		h3sv.sets = calloc(H3SV_MAXIMUM_SETS, sizeof(*h3sv.sets));
		h3sv.points = calloc(H3SV_MAXIMUM_POINTS, sizeof(*h3sv.points));
		if (h3sv.sets && h3sv.points && h3_cache_block(cache, scenario + 0x41C, 0x84, &data_count, &data) && data_count > 0 &&
			h3_cache_block(cache, data, 0x34, &count, &elements))
		{
			for (i = 0; i < count && h3sv.set_count < H3SV_MAXIMUM_SETS; i++)
			{
				unsigned long set = elements + 0x34 * (unsigned long)i, points;
				long point_count, n;

				h3_cache_read(cache, set, 31, h3sv.sets[h3sv.set_count].name);
				h3sv.sets[h3sv.set_count].first = h3sv.point_count;
				if (h3_cache_block(cache, set + 0x20, 0x3C, &point_count, &points))
				{
					for (n = 0; n < point_count && h3sv.point_count < H3SV_MAXIMUM_POINTS; n++)
					{
						unsigned char const *p = h3_cache_at(cache, points + 0x3C * (unsigned long)n, 0x3C);

						if (!p)
							continue;
						memcpy(h3sv.points[h3sv.point_count].name, p, 31);
						h3sv.points[h3sv.point_count].position[0] = getf(p + 0x20);
						h3sv.points[h3sv.point_count].position[1] = getf(p + 0x24);
						h3sv.points[h3sv.point_count].position[2] = getf(p + 0x28);
						h3sv.point_count++;
					}
				}
				h3sv.sets[h3sv.set_count].count = h3sv.point_count - h3sv.sets[h3sv.set_count].first;
				h3sv.set_count++;
			}
		}
	}
	{
		long dropships = 0, scripted = 0;

		for (i = 0; i < h3sv.location_count; i++)
		{
			dropships += vehicle_is_dropship(h3sv.locations[i].palette);
			scripted += h3sv.locations[i].script != NONE;
		}
		platform_log("h3 campaign: vehicles: %ld kinds in the palette, %ld squads' starting locations ride one (%ld dropships, %ld with a command script), "
			"%ld point sets (%ld points)", h3sv.palette_count, h3sv.location_count, dropships, scripted, h3sv.set_count, h3sv.point_count);
	}
}

/* a point of a point set by its text ("garage_ph1/p0"): its index, NONE */
static long point_named(char const *text)
{
	char set[48];
	char const *slash;
	long i, k;

	if (!text || !(slash = strchr(text, '/')) || slash - text >= (long)sizeof(set))
		return NONE;
	memcpy(set, text, (size_t)(slash - text));
	set[slash - text] = 0;
	for (i = 0; i < h3sv.set_count; i++)
	{
		if (strcmp(h3sv.sets[i].name, set))
			continue;
		for (k = 0; k < h3sv.sets[i].count; k++)
		{
			if (!strcmp(h3sv.points[h3sv.sets[i].first + k].name, slash + 1))
				return h3sv.sets[i].first + k;
		}
	}
	return NONE;
}

/* this engine's object definition for a palette entry: the dropship's
scenery kind, else the vehicle made of it (by its name's last part) */
static long vehicle_definition(short palette)
{
	char name[64];
	char const *want = vehicle_short_name(palette);
	struct tag_iterator iterator;
	long tag, found = NONE;

	if (!want[0])
		return NONE;
	if (vehicle_is_dropship(palette))
	{
		static unsigned long const groups[3] = { 'scen', 'mach', 'lifi' };
		int g;

		snprintf(name, sizeof(name), "h3\\dropships\\%d", (int)palette);
		for (g = 0; g < 3 && found == NONE; g++)
			found = tag_loaded((long)groups[g], name);
		return found;
	}
	tag_iterator_new(&iterator, 'vehi');
	while ((tag = tag_iterator_next(&iterator)) != NONE)
	{
		char const *tag_name = tag_get_name(tag);
		char const *last = tag_name ? strrchr(tag_name, '\\') : NULL;

		last = last ? last + 1 : tag_name;
		if (!last)
			continue;
		if (!strcmp(last, want))
			return tag;
		if (found == NONE && strstr(tag_name, want))
			found = tag;
	}
	if (!h3sv.names_logged)
	{
		char list[512];
		size_t at = 0;

		h3sv.names_logged = TRUE;
		list[0] = 0;
		tag_iterator_new(&iterator, 'vehi');
		while ((tag = tag_iterator_next(&iterator)) != NONE && at + 2 < sizeof(list))
			at += (size_t)snprintf(list + at, sizeof(list) - at, "%s%s", at ? ", " : "", tag_get_name(tag));
		platform_log("h3 campaign: vehicles: the level's vehicle tags: %s", list[0] ? list : "none");
	}
	return found;
}

static long vehicle_object_make(struct h3sv_vehicle *v)
{
	struct object_placement_data placement;

	if (v->definition == NONE)
		return NONE;
	object_placement_data_new(&placement, v->definition, NONE);
	placement.position.x = v->position[0];
	placement.position.y = v->position[1];
	placement.position.z = v->position[2] + (v->dropship ? 0.0f : 0.25f);
	placement.forward.i = (float)cos(v->facing);
	placement.forward.j = (float)sin(v->facing);
	placement.forward.k = 0.0f;
	placement.up.i = 0.0f, placement.up.j = 0.0f, placement.up.k = 1.0f;
	return object_new(&placement);
}

static boolean vehicle_there(struct h3sv_vehicle const *v)
{
	struct object_datum *object;

	return v->live && v->object != NONE && (object = object_try_and_get(v->object)) != NULL && object->definition_index == v->definition;
}

/* a vehicle made: its index, NONE */
static long vehicle_make(short squad, short location, short palette, short named, float const *position, float facing, char const *who)
{
	struct h3sv_vehicle *v;
	long i, definition = vehicle_definition(palette);

	if (definition == NONE)
	{
		h3sv.not_made++;
		run_event("vehicle", "%s: no %s made in this level (%s): none", who, vehicle_short_name(palette), h3sv.palette[palette]);
		return NONE;
	}
	for (i = 0; i < h3sv.vehicle_count && h3sv.vehicles[i].live; i++)
		;
	if (i >= H3SV_MAXIMUM_VEHICLES)
		return NONE;
	if (i == h3sv.vehicle_count)
		h3sv.vehicle_count++;
	v = &h3sv.vehicles[i];
	memset(v, 0, sizeof(*v));
	v->live = TRUE;
	v->squad = squad;
	v->location = location;
	v->palette = palette;
	v->named = named;
	v->dropship = vehicle_is_dropship(palette);
	v->definition = definition;
	memcpy(v->position, position, sizeof(v->position));
	v->facing = facing;
	v->speed = 1.0f;
	v->leaving_since = NONE;
	v->made_tick = h3s.clock;
	v->object = vehicle_object_make(v);
	if (v->object == NONE)
	{
		v->live = FALSE;
		return NONE;
	}
	h3sv.made++;
	h3s.progress++;
	run_event("vehicle", "%s: a %s made at %.1f %.1f %.1f%s", who, vehicle_short_name(palette), position[0], position[1], position[2],
		v->dropship ? " (a dropship: flown by the scripts)" : " (empty: the player can take it)");
	return i;
}

static void vehicle_remove(long i, char const *who)
{
	struct h3sv_vehicle *v = &h3sv.vehicles[i];

	if (!v->live)
		return;
	/* (a dropship there: it climbs away over its nose for 8 s, then goes -
	vehicles_update) */
	if (v->dropship && v->leaving_since == NONE && vehicle_there(v) && !(getenv("HALO_H3_DROPSHIP_LEAVE") && !atoi(getenv("HALO_H3_DROPSHIP_LEAVE"))))
	{
		v->leaving_since = h3s.clock;
		v->target[0] = v->position[0] + 80.0f * (float)cos(v->facing);
		v->target[1] = v->position[1] + 80.0f * (float)sin(v->facing);
		v->target[2] = v->position[2] + 40.0f;
		v->flying = TRUE;
		v->speed = 2.0f;
		v->squad = NONE;
		run_event("vehicle", "%s: the %s leaves", who, vehicle_short_name(v->palette));
		return;
	}
	if (vehicle_there(v))
	{
		/* (the player in it: out first) */
		long player = local_player_get_player_index(0);
		long unit = player != NONE ? player_get(player)->unit_index : NONE;
		struct object_datum *o = unit != NONE ? object_try_and_get(unit) : NULL;

		if (o && o->object.parent_object_index == v->object)
			unit_scripting_exit_vehicle(unit);
		object_delete(v->object);
	}
	v->live = FALSE;
	run_event("vehicle", "%s: the %s taken away", who, vehicle_short_name(v->palette));
}

/* a squad placed: its vehicles made, their command scripts started */
static void vehicles_place(long squad, char const *who)
{
	long i, k;

	if (!h3sv.on)
		return;
	for (i = 0; i < h3sv.location_count; i++)
	{
		struct h3sv_location const *l = &h3sv.locations[i];
		long made;
		boolean have = FALSE;

		if (l->squad != squad)
			continue;
		for (k = 0; k < h3sv.vehicle_count && !have; k++)
			have = h3sv.vehicles[k].live && h3sv.vehicles[k].squad == squad && h3sv.vehicles[k].location == l->location;
		if (have)
			continue;
		made = vehicle_make((short)squad, l->location, l->palette, NONE, l->position, l->facing, who);
		/* (an aircraft a command script flies - 070's Banshees over the bowls -:
		flown as a dropship, its crew not here to fly it) */
		if (made != NONE && l->script != NONE && (!strcmp(vehicle_short_name(l->palette), "banshee") ||
			!strcmp(vehicle_short_name(l->palette), "hornet")))
		{
			h3sv.vehicles[made].flown = TRUE;
		}
		if (made != NONE && l->script != NONE && l->script < h3s.script_count)
		{
			struct h3s_script *s = &h3s.scripts[l->script];

			s->cs_vehicle = made;
			s->cs_squad = (short)squad;
			s->running = FALSE;
			script_start(l->script);
			run_event("vehicle", "%s's command script %s runs", h3s.squads[squad].name, s->name);
		}
	}
}

static void vehicles_remove_squad(long squad, char const *who)
{
	long i;

	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		if (h3sv.vehicles[i].live && h3sv.vehicles[i].squad == squad)
			vehicle_remove(i, who);
	}
}

/* a squad's vehicles there now */
static long vehicles_living(long squad)
{
	long i, n = 0;

	for (i = 0; i < h3sv.vehicle_count; i++)
		n += h3sv.vehicles[i].live && h3sv.vehicles[i].squad == squad && vehicle_there(&h3sv.vehicles[i]);
	return n;
}

/* whether a squad that is all vehicles has had them made (its count is known) */
static boolean vehicles_squad_known(long squad)
{
	long i;

	if (!h3sv.on || !h3s.squads[squad].wanted)
		return FALSE;
	for (i = 0; i < h3sv.location_count; i++)
	{
		if (h3sv.locations[i].squad == squad)
			return vehicle_definition(h3sv.locations[i].palette) != NONE;
	}
	return FALSE;
}

/* ai_vehicle_get_from_starting_location / ai_vehicle_get of an AI value: the
handle of the vehicle of that starting location (else the squad's first) */
static boolean vehicle_of_ai(unsigned long ai, float *value)
{
	long i, squad_vehicle = NONE;
	long squad = NONE, location = NONE;

	switch (ai >> 29)
	{
	case 1: squad = (long)(ai & 0xFFFF); break;
	case 4: squad = (long)((ai >> 16) & 0x1FFF), location = (long)(ai & 0xFFFF); break;
	default: return FALSE;
	}
	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		struct h3sv_vehicle const *v = &h3sv.vehicles[i];

		if (!v->live || v->squad != squad)
			continue;
		if (location == NONE || v->location == location)
		{
			*value = (float)(H3SV_HANDLE + i);
			return TRUE;
		}
		if (squad_vehicle == NONE)
			squad_vehicle = i;
	}
	if (squad_vehicle != NONE)
	{
		*value = (float)(H3SV_HANDLE + squad_vehicle);
		return TRUE;
	}
	return FALSE;
}

/* a vehicle expression's index (a handle the value holds), else the thread's own */
static long vehicle_of_expression(unsigned long datum, struct h3s_script const *thread)
{
	float value;
	long i;

	if (evaluate(datum, &value, 0) && value >= (float)H3SV_HANDLE && value < (float)(H3SV_HANDLE + H3SV_MAXIMUM_VEHICLES))
	{
		i = (long)value - H3SV_HANDLE;
		if (h3sv.vehicles[i].live)
			return i;
	}
	if (thread && thread->cs_vehicle != NONE && thread->cs_vehicle < h3sv.vehicle_count && h3sv.vehicles[thread->cs_vehicle].live)
		return thread->cs_vehicle;
	return NONE;
}

/* the squads an AI expression names - a value, (ai_actors ai), (ai_get_object ai) - each */
static unsigned long ai_value_of(unsigned char const *e)
{
	unsigned char const *name;

	if (!e)
		return 0;
	if ((get16(e + 6) & 0xFF) == H3S_EXPRESSION_VALUE)
		return get16(e + 4) == H3S_TYPE_REAL || get16(e + 4) == H3S_TYPE_SHORT || get16(e + 4) == H3S_TYPE_LONG ||
			get16(e + 4) == H3S_TYPE_BOOLEAN ? 0 : get32(e + 0x10);
	if ((get16(e + 6) & 0xFF) == H3S_EXPRESSION_GLOBAL)
	{
		unsigned long index = get32(e + 0x10);

		return index < (unsigned long)h3s.global_count ? h3s.globals[index].ai_value : 0;
	}
	/* ((list_get (ai_actors x) n): x's - 100's beach marines into the Pelican) */
	if (expression_is_group(e) && (name = expression_at(get32(e + 0x10))) != NULL && !strcmp(expression_text(name), "list_get"))
		return ai_value_of(expression_at(expression_next(name)));
	/* ((object_get_ai x): x's - an AI's, or a vehicle made here's squad) */
	if (expression_is_group(e) && (name = expression_at(get32(e + 0x10))) != NULL && !strcmp(expression_text(name), "object_get_ai"))
	{
		unsigned long inner = expression_next(name), ai = ai_value_of(expression_at(inner));
		long vehicle;

		if (!ai && (vehicle = vehicle_of_expression(inner, NULL)) != NONE && h3sv.vehicles[vehicle].squad != NONE)
			ai = (1UL << 29) | (unsigned long)h3sv.vehicles[vehicle].squad;
		return ai;
	}
	if (expression_is_group(e) && (name = expression_at(get32(e + 0x10))) != NULL &&
		(!strcmp(expression_text(name), "ai_actors") || !strcmp(expression_text(name), "ai_get_object") || !strcmp(expression_text(name), "ai_get_unit")))
	{
		unsigned char const *ai = expression_at(expression_next(name));

		return ai && (get16(ai + 6) & 0xFF) == H3S_EXPRESSION_VALUE ? get32(ai + 0x10) : 0;
	}
	return 0;
}

/* (round 4: a crew's seating - its actors within this many units of the
vehicle alone, 0 any) */
static float vehicle_seat_within;

/* (a vehicle this engine makes) a squad's living actors seated in it: in
the seat named where it is free, else any free one; their count */
static long vehicle_seat_squad(long vehicle, struct h3s_squad const *s, char const *seat)
{
	struct h3sv_vehicle const *v = &h3sv.vehicles[vehicle];
	struct data_iterator iterator;
	struct actor_datum *actor;
	struct unit_definition *definition;
	long seated = 0, members = 0;
	float nearest = 1e9f;

	if (!vehicle_there(v) || !s->placed || s->encounter == NONE)
		return 0;
	definition = unit_definition_get(object_get(v->object)->definition_index);
	data_iterator_new(&iterator, actor_data);
	while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long unit = actor->meta.unit_index;
		short k, chosen = NONE;

		if ((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) == s->encounter && getenv("HALO_H3_SEAT_LOG") && (unit == NONE || !object_try_and_get(unit) ||
			object_get(unit)->object.parent_object_index != NONE))
			platform_log("h3 seats: %s: an actor of unit %lx %s", s->name, unit, unit == NONE || !object_try_and_get(unit) ? "(none)" :
				object_get(unit)->object.parent_object_index == v->object ? "in this vehicle" : "in another object");
		if ((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != s->encounter || unit == NONE || !object_try_and_get(unit) ||
			object_get(unit)->object.parent_object_index != NONE)
		{
			continue;
		}
		members++;
		if (vehicle_seat_within > 0.0f)
		{
			real_point3d p;
			float dx, dy, dz;

			object_get_origin(unit, &p);
			dx = p.x - v->position[0], dy = p.y - v->position[1], dz = p.z - v->position[2];
			if (dx * dx + dy * dy + dz * dz < nearest)
				nearest = dx * dx + dy * dy + dz * dz;
			if (dx * dx + dy * dy + dz * dz > vehicle_seat_within * vehicle_seat_within)
				continue;
		}
		for (k = 0; k < definition->unit.seats.count && chosen == NONE; k++)
		{
			if (seat && seat[0] && !_stricmp(TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, k, struct unit_seat)->label, seat) &&
				!unit_seat_filled(v->object, k))
				chosen = k;
		}
		for (k = 0; k < definition->unit.seats.count && chosen == NONE; k++)
		{
			if (!unit_seat_filled(v->object, k))
				chosen = k;
		}
		if (chosen == NONE)
			break;
		unit_scripting_enter_vehicle(unit, v->object, TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, chosen, struct unit_seat)->label);
		seated += object_get(unit)->object.parent_object_index == v->object;
		if (getenv("HALO_H3_SEAT_LOG"))
			platform_log("h3 seats: %s actor unit %lx into seat %s of %s: %s", s->name, unit,
				TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, chosen, struct unit_seat)->label, vehicle_short_name(v->palette),
				object_get(unit)->object.parent_object_index == v->object ? "seated" : "refused");
	}
	if (getenv("HALO_H3_SEAT_LOG") && !seated)
		platform_log("h3 seats: %s into %s: none seated (squad placed %d encounter %d, %ld actors on foot, the nearest %.1f away)", s->name,
			vehicle_short_name(v->palette), (int)s->placed, (int)s->encounter, members, (double)sqrtf(nearest));
	return seated;
}

/* squads aboard a vehicle: their actors out of the level until unloaded */
static void vehicle_load(long vehicle, unsigned long ai, char const *seat, char const *who)
{
	long squad, n = 0;

	if (vehicle == NONE || !ai)
		return;
	for (squad = 0; squad < h3s.squad_count; squad++)
	{
		struct h3s_squad *s = &h3s.squads[squad];

		if (!ai_value_names(ai, squad) || s->vehicles)
			continue;
		/* (a vehicle this engine makes - a Ghost, a Warthog -: its actors
		seated in it as this engine seats a unit, each that can be; one that
		cannot stays on foot. Not hidden: no unload would bring them back) */
		if (!h3sv.vehicles[vehicle].dropship)
		{
			long seated = vehicle_seat_squad(vehicle, s, seat);

			run_event("vehicle", "%s: %s into the %s (%s): %ld seated", who, s->name, vehicle_short_name(h3sv.vehicles[vehicle].palette),
				seat ? seat : "", seated);
			continue;
		}
		/* (aboard already in another seat - 100's beach marines, one actor a
		seat -: any of the vehicle's unloads sets it down) */
		if (s->riding == vehicle + 1 && strcmp(s->riding_seat, seat ? seat : ""))
			s->riding_seat[0] = 0;
		else
			snprintf(s->riding_seat, sizeof(s->riding_seat), "%s", seat ? seat : "");
		s->riding = (short)(vehicle + 1);
		if (s->placed && s->encounter != NONE)
		{
			ai_scripting_erase((long)s->encounter);
			s->placed = FALSE;
		}
		/* (placed when unloaded) */
		s->wanted = TRUE;
		n++;
	}
	if (n)
	{
		h3sv.loads++;
		h3s.progress++;
		run_event("vehicle", "%s: %ld squads aboard the %s (%s)", who, n, vehicle_short_name(h3sv.vehicles[vehicle].palette), seat ? seat : "");
	}
}

/* the ground under a point (its height; FALSE none) */
static boolean ground_under(real_point3d const *point, real_point3d *ground)
{
	struct collision_result collision;
	real_point3d start = *point;
	real_vector3d down = { 0.0f, 0.0f, -120.0f };

	start.z -= 0.5f;
	if (!collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit), &start, &down, NONE, &collision))
		return FALSE;
	*ground = collision.point;
	ground->z += 0.2f;
	return TRUE;
}

static void vehicle_unload(long vehicle, char const *seat, char const *who)
{
	struct h3sv_vehicle *v;
	real_point3d here, ground;
	long squad, n = 0;

	if (vehicle == NONE || !(v = &h3sv.vehicles[vehicle])->live)
	{
		if (getenv("HALO_H3_SEAT_LOG"))
			run_event("vehicle", "%s: an unload (%s) of no vehicle made here (%ld)", who, seat ? seat : "", vehicle);
		return;
	}
	if (vehicle_there(v))
		object_get_origin(v->object, &here);
	else
		here.x = v->position[0], here.y = v->position[1], here.z = v->position[2];
	if (!ground_under(&here, &ground))
	{
		ground = here;
		ground.z -= 2.0f;
	}
	for (squad = 0; squad < h3s.squad_count; squad++)
	{
		struct h3s_squad *s = &h3s.squads[squad];
		char const *rode = s->riding_seat;

		if (s->riding != vehicle + 1)
			continue;
		if (seat && seat[0] && rode[0] && !strstr(rode, seat) && !strstr(seat, rode))
			continue;
		s->riding = 0;
		s->riding_seat[0] = 0;
		if (s->encounter == NONE && s->spare)
			spare_encounter(squad, who);
		if (s->encounter == NONE)
			continue;
		encounter_prepare(s->encounter);
		if (!s->placed)
		{
			ai_scripting_place((long)s->encounter);
			s->placed = TRUE;
			s->created = TRUE;
			s->placed_clock = h3s.clock;
			s->spawned = ai_scripting_living_count((long)s->encounter);
		}
		/* (its actors on the ground under the dropship, in a ring) */
		{
			struct data_iterator iterator;
			struct actor_datum *actor;
			long k = 0;

			data_iterator_new(&iterator, actor_data);
			while ((actor = (struct actor_datum *)data_iterator_next(&iterator)) != NULL)
			{
				real_point3d at;
				float angle = 0.9f * (float)k + 0.6f * (float)n;

				if ((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(actor->meta.encounter_index) != s->encounter || actor->meta.unit_index == NONE || !object_try_and_get(actor->meta.unit_index))
					continue;
				at.x = ground.x + (1.2f + 0.4f * (float)(k / 6)) * (float)cos(angle);
				at.y = ground.y + (1.2f + 0.4f * (float)(k / 6)) * (float)sin(angle);
				at.z = ground.z + 0.1f;
				object_set_position(actor->meta.unit_index, &at, NULL, NULL);
				k++;
				h3sv.dropped++;
			}
		}
		if (s->objective != s->first_objective)
			squad_migrate(squad, s->objective, "unloaded");
		n++;
	}
	if (n)
	{
		h3sv.unloads++;
		h3s.progress++;
		run_event("vehicle", "%s: the %s unloads %ld squads (%s) at %.1f %.1f %.1f", who, vehicle_short_name(v->palette), n, seat ? seat : "",
			ground.x, ground.y, ground.z);
	}
	else if (getenv("HALO_H3_SEAT_LOG"))
	{
		long riding = 0;

		for (squad = 0; squad < h3s.squad_count; squad++)
			riding += h3s.squads[squad].riding == vehicle + 1;
		run_event("vehicle", "%s: the %s unloads none (%s): %ld squads aboard", who, vehicle_short_name(v->palette), seat ? seat : "", riding);
	}
}

/* (ai_vehicle_exit) the squads an AI value names that ride a vehicle: unloaded from it */
static void vehicles_exit(unsigned long ai, char const *who)
{
	long squad;

	for (squad = 0; squad < h3s.squad_count; squad++)
	{
		struct h3s_squad *s = &h3s.squads[squad];
		long vehicle = s->riding - 1;
		char seat[24];

		if (!s->riding || !ai_value_names(ai, squad) || vehicle < 0 || vehicle >= h3sv.vehicle_count)
			continue;
		/* (that squad alone: its own seat) */
		snprintf(seat, sizeof(seat), "%s", s->riding_seat[0] ? s->riding_seat : "");
		{
			short others[H3S_MAXIMUM_SQUADS / 8];
			long k, n = 0;

			/* (the vehicle's other riders kept aboard: their riding put aside a moment) */
			for (k = 0; k < h3s.squad_count && n < (long)(sizeof(others) / sizeof(others[0])); k++)
			{
				if (k != squad && h3s.squads[k].riding == s->riding)
				{
					others[n++] = (short)k;
					h3s.squads[k].riding = -h3s.squads[k].riding;
				}
			}
			vehicle_unload(vehicle, "", who);
			for (k = 0; k < n; k++)
				h3s.squads[others[k]].riding = -h3s.squads[others[k]].riding;
		}
	}
}

/* a thread's fly step: its dropship toward the point; TRUE when there (or
when the thread has no dropship to fly: the step passes) */
static boolean vehicle_fly(struct h3s_script *thread, long point, float tolerance, long tick)
{
	struct h3sv_vehicle *v;
	float d[3], distance;

	if (thread->cs_vehicle == NONE || thread->cs_vehicle >= h3sv.vehicle_count || point < 0 || point >= h3sv.point_count)
		return TRUE;
	v = &h3sv.vehicles[thread->cs_vehicle];
	/* (one sent off - it climbs away - is not flown by its script again) */
	if (!v->live || (!v->dropship && !v->flown) || v->leaving_since != NONE)
		return TRUE;
	if (!v->flying || memcmp(v->target, h3sv.points[point].position, sizeof(v->target)))
	{
		memcpy(v->target, h3sv.points[point].position, sizeof(v->target));
		v->flying = TRUE;
		v->fly_since = tick;
		h3sv.flights++;
		if (h3sv.flights <= 400)
			run_event("vehicle", "%s: the %s flies to %s (%.1f %.1f %.1f) from %.1f %.1f %.1f", thread->name, vehicle_short_name(v->palette),
				h3sv.points[point].name, v->target[0], v->target[1], v->target[2], v->position[0], v->position[1], v->position[2]);
	}
	d[0] = v->target[0] - v->position[0], d[1] = v->target[1] - v->position[1], d[2] = v->target[2] - v->position[2];
	distance = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
	if (tolerance < 0.5f)
		tolerance = 0.5f;
	/* (stuck - 40 s on one leg -: there) */
	if (distance <= tolerance || tick - v->fly_since > 40 * 30)
	{
		if (distance > tolerance)
			memcpy(v->position, v->target, sizeof(v->position));
		v->flying = FALSE;
		return TRUE;
	}
	return FALSE;
}

/* (round 4) a vignette a vehicle plays - custom_animation_relative: 070's
landing Pelicans, their landing animation's root moving them from where
they are to the anchor (a cutscene flag) -: a dropship or a flown aircraft
flown there in a line at its speed (the animation's own path is not read),
the scripts' unit_is_playing_custom_animation true on its way.
HALO_H3_VIGNETTES=0: none (they stay where they are, as before) */
static void vehicle_vignette(unsigned long datum, long flag, struct h3s_script const *thread)
{
	long vehicle = vehicle_of_expression(datum, thread);
	struct h3sv_vehicle *v;

	if (vehicle == NONE || flag < 0 || flag >= h3s.flag_count)
		return;
	v = &h3sv.vehicles[vehicle];
	if (!v->live || (!v->dropship && !v->flown) || v->leaving_since != NONE)
		return;
	v->target[0] = h3s.flags[flag][0], v->target[1] = h3s.flags[flag][1], v->target[2] = h3s.flags[flag][2];
	/* (an exit, a take-off - 070's cs_lz_pelican_0_exits plays
	070vd_pelican_exit on the same anchor -: away from the anchor, up and
	ahead along its facing, not back to it) */
	{
		unsigned char const *object = expression_at(datum);
		unsigned char const *graph = object ? expression_at(expression_next(object)) : NULL;
		unsigned char const *animation = graph ? expression_at(expression_next(graph)) : NULL;
		char const *name = animation ? expression_text(animation) : "";

		if (strstr(name, "exit") || strstr(name, "leave") || strstr(name, "takeoff") || strstr(name, "depart") || strstr(name, "_out"))
		{
			v->target[0] = v->position[0] + 150.0f * (float)cos(v->facing);
			v->target[1] = v->position[1] + 150.0f * (float)sin(v->facing);
			v->target[2] = v->position[2] + 40.0f;
		}
	}
	/* (its speed: there in about 15 s - 070's landing waits 19 s at most for
	it -, at least its own) */
	{
		float dx = v->target[0] - v->position[0], dy = v->target[1] - v->position[1], dz = v->target[2] - v->position[2];
		float wanted = sqrtf(dx * dx + dy * dy + dz * dz) / (15.0f * (float)H3SV_DROPSHIP_SPEED);

		v->speed = wanted > 1.0f ? wanted : 1.0f;
	}
	v->flying = TRUE;
	v->vignette = TRUE;
	v->fly_since = h3s.clock;
	h3sv.vignettes++;
	run_event("vehicle", "%s: the %s plays its vignette: flown to flag %ld (%.1f %.1f %.1f) from %.1f %.1f %.1f", thread->name,
		vehicle_short_name(v->palette), flag, v->target[0], v->target[1], v->target[2], v->position[0], v->position[1],
		v->position[2]);
}

/* each tick: the dropships flown, a vehicle the level lost made again */
/* (round 4) a Phantom's chin gun: at the player when he is within 60 units
of it, in its sight (no structure between) - bursts of three plasma bolts,
a second between bursts, a little error - the level's plasma bolt (the
sandbox's plasma cannon's or plasma rifle's, else the kit's), fired by the
Covenant's team. Halo 3's Phantom turret (a vehicle of its own, crewed) is
not made here: its fire is. HALO_H3_DROPSHIP_GUNS=0: they hold fire */
static void dropship_gun(struct h3sv_vehicle *v)
{
	static char const *const bolts[] =
	{
		"h2\\weapons\\plasma_cannon bullet", "h2\\weapons\\plasma_rifle bullet", "h2\\weapons\\plasma_pistol bullet",
		"weapons\\plasma rifle\\bolt", "vehicles\\banshee\\banshee bolt", "vehicles\\ghost\\ghost bolt", NULL
	};
	long player = local_player_get_player_index(0), unit, k;
	struct object_datum *target;
	real_point3d here, at, gun;
	real_vector3d to;
	float distance, facing_x, facing_y;
	struct collision_result collision;
	struct object_placement_data data;

	if (h3s.clock < v->gun_next || (getenv("HALO_H3_DROPSHIP_GUNS") && !atoi(getenv("HALO_H3_DROPSHIP_GUNS"))))
		return;
	if (!h3sv.bolt_looked)
	{
		h3sv.bolt_looked = TRUE;
		h3sv.bolt = NONE;
		for (k = 0; bolts[k] && h3sv.bolt == NONE; k++)
			h3sv.bolt = tag_loaded('proj', bolts[k]);
		platform_log("h3 campaign: the Phantoms' guns fire %s", h3sv.bolt != NONE ? tag_get_name(h3sv.bolt) : "nothing (no bolt in the level)");
	}
	if (h3sv.bolt == NONE || player == NONE || (unit = player_get(player)->unit_index) == NONE || !(target = object_try_and_get(unit)) ||
		TEST_FLAG(target->object.damage_flags, _object_dead_bit))
		return;
	object_get_origin(v->object, &here);
	object_get_origin(unit, &at);
	at.z += 0.5f;
	/* (the chin: ahead of its middle and under it) */
	facing_x = (float)cos(v->facing), facing_y = (float)sin(v->facing);
	gun.x = here.x + facing_x * 4.0f, gun.y = here.y + facing_y * 4.0f, gun.z = here.z - 1.5f;
	to.i = at.x - gun.x, to.j = at.y - gun.y, to.k = at.z - gun.z;
	distance = (float)sqrt(to.i * to.i + to.j * to.j + to.k * to.k);
	if (distance > 60.0f || distance < 3.0f)
	{
		v->gun_next = h3s.clock + 15;
		return;
	}
	if (collision_test_line(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &gun, &at, v->object,
		&collision))
	{
		v->gun_next = h3s.clock + 15;
		return;
	}
	to.i /= distance, to.j /= distance, to.k /= distance;
	/* (its error: up to two degrees) */
	to.i += ((float)(rand() % 1000) / 1000.0f - 0.5f) * 0.07f;
	to.j += ((float)(rand() % 1000) / 1000.0f - 0.5f) * 0.07f;
	to.k += ((float)(rand() % 1000) / 1000.0f - 0.5f) * 0.07f;
	distance = (float)sqrt(to.i * to.i + to.j * to.j + to.k * to.k);
	to.i /= distance, to.j /= distance, to.k /= distance;
	object_placement_data_new(&data, h3sv.bolt, NONE);
	data.owner_team_index = 3;      /* (this engine's Covenant) */
	data.position = gun;
	data.forward = to;
	/* (its up square to its forward: objects.c asserts the two are axes) */
	{
		float lift = to.k, length;

		data.up.i = -to.i * lift, data.up.j = -to.j * lift, data.up.k = 1.0f - to.k * lift;
		length = (float)sqrt(data.up.i * data.up.i + data.up.j * data.up.j + data.up.k * data.up.k);
		if (length < 0.05f)
		{
			data.up.i = 1.0f - to.i * to.i, data.up.j = -to.j * to.i, data.up.k = -to.k * to.i;
			length = (float)sqrt(data.up.i * data.up.i + data.up.j * data.up.j + data.up.k * data.up.k);
		}
		data.up.i /= length, data.up.j /= length, data.up.k /= length;
	}
	{
		struct projectile_definition const *definition = (struct projectile_definition const *)tag_get('proj', h3sv.bolt);
		float speed = definition->projectile.initial_velocity > 0.0f ? definition->projectile.initial_velocity : 1.0f;

		data.translational_velocity.i = to.i * speed;
		data.translational_velocity.j = to.j * speed;
		data.translational_velocity.k = to.k * speed;
	}
	if (object_new(&data) != NONE)
		h3sv.bolts_fired++;
	if (v->gun_burst <= 1)
	{
		v->gun_burst = 3;
		v->gun_next = h3s.clock + 30;
	}
	else
	{
		v->gun_burst--;
		v->gun_next = h3s.clock + 4;
	}
}

static void vehicles_update(void)
{
	long i;

	if (!h3sv.on)
		return;
	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		struct h3sv_vehicle *v = &h3sv.vehicles[i];

		if (!v->live)
			continue;
		if (!vehicle_there(v) && v->leaving_since != NONE)
		{
			v->live = FALSE;
			continue;
		}
		if (!vehicle_there(v))
		{
			/* (a structure BSP's level made again: the kind is this level's tag) */
			v->definition = vehicle_definition(v->palette);
			v->object = vehicle_object_make(v);
			if (v->object == NONE)
				continue;
		}
		if (v->leaving_since != NONE && h3s.clock - v->leaving_since > 8 * 30)
		{
			object_delete(v->object);
			v->live = FALSE;
			continue;
		}
		/* (round 4: its crew - the squad's actors h3_characters.c made at
		its starting location - seated: the driver's seat first (a label
		ending _d), the rest as they come. HALO_H3_CREWS=0: none) */
		if (!v->dropship && !v->flown && !v->crewed && v->squad != NONE && v->squad < h3s.squad_count && h3s.squads[v->squad].placed &&
			h3s.clock - v->made_tick < 120 * 30 && h3s.clock - v->made_tick >= 2 && (h3s.clock - v->made_tick) % 15 == 2 &&
			!(getenv("HALO_H3_CREWS") && !atoi(getenv("HALO_H3_CREWS"))))
		{
			struct unit_definition *definition = unit_definition_get(object_get(v->object)->definition_index);
			char const *driver = NULL;
			short k;

			for (k = 0; k < definition->unit.seats.count && !driver; k++)
			{
				char const *label = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, k, struct unit_seat)->label;
				size_t length = strlen(label);

				if (length > 2 && !_stricmp(label + length - 2, "_d"))
					driver = label;
			}
			long seated;

			vehicle_seat_within = 5.0f;
			seated = vehicle_seat_squad(i, &h3s.squads[v->squad], driver);
			vehicle_seat_within = 0.0f;
			if (seated > 0)
			{
				v->crewed = TRUE;
				h3sv.crews_seated++;
				run_event("vehicle", "%s's crew in its %s", h3s.squads[v->squad].name, vehicle_short_name(v->palette));
			}
		}
		if (!v->dropship && !v->flown)
		{
			real_point3d p;

			object_get_origin(v->object, &p);
			v->position[0] = p.x, v->position[1] = p.y, v->position[2] = p.z;
			continue;
		}
		if (v->flying)
		{
			float d[3], distance, step = (float)(v->palette >= H3SV_GIANT_FIRST ? H3SV_GIANT_SPEED : H3SV_DROPSHIP_SPEED) *
				(v->speed > 0.05f ? v->speed : 0.05f) / 30.0f;
			real_point3d p;
			real_vector3d forward, up = { 0.0f, 0.0f, 1.0f };
			int k;

			d[0] = v->target[0] - v->position[0], d[1] = v->target[1] - v->position[1], d[2] = v->target[2] - v->position[2];
			distance = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
			if (distance > 0.001f)
			{
				float wanted = atan2f(d[1], d[0]), turn;

				if (step > distance)
					step = distance;
				for (k = 0; k < 3; k++)
					v->position[k] += d[k] / distance * step;
				/* (it turns toward where it flies, 60 degrees a second at most, when it moves across) */
				if (d[0] * d[0] + d[1] * d[1] > 0.25f)
				{
					turn = wanted - v->facing;
					while (turn > 3.14159265f)
						turn -= 6.2831853f;
					while (turn < -3.14159265f)
						turn += 6.2831853f;
					if (turn > 0.035f)
						turn = 0.035f;
					if (turn < -0.035f)
						turn = -0.035f;
					v->facing += turn;
				}
			}
			p.x = v->position[0], p.y = v->position[1], p.z = v->position[2];
			forward.i = (float)cos(v->facing), forward.j = (float)sin(v->facing), forward.k = 0.0f;
			object_set_position(v->object, &p, &forward, &up);
			/* (a vignette's flight ends there - no thread waits on it -, or
			after 40 s) */
			if (v->vignette && (distance <= 0.5f || h3s.clock - v->fly_since > 40 * 30))
				v->flying = v->vignette = FALSE;
		}
		/* (a Phantom's gun, while it is not sent off) */
		if (v->dropship && v->leaving_since == NONE && strstr(vehicle_short_name(v->palette), "phantom"))
			dropship_gun(v);
		/* (an aircraft held where it is between its legs, not let fall) */
		if (v->flown && TEST_FLAG(object_get(v->object)->object.damage_flags, _object_dead_bit))
			v->flown = v->flying = FALSE;
		if (v->flown)
		{
			struct object_datum *o = object_get(v->object);

			if (!v->flying)
			{
				real_point3d p;
				real_vector3d forward, up = { 0.0f, 0.0f, 1.0f };

				p.x = v->position[0], p.y = v->position[1], p.z = v->position[2];
				forward.i = (float)cos(v->facing), forward.j = (float)sin(v->facing), forward.k = 0.0f;
				object_set_position(v->object, &p, &forward, &up);
			}
			o->object.translational_velocity.i = o->object.translational_velocity.j = o->object.translational_velocity.k = 0.0f;
		}
	}
}

/* (object_model_target_destroyed of a giant: the player on its back - within
12 units of it across - 5 s: its engine destroyed, as the player does it
from inside; the giant stays) */
static void giants_update(void)
{
	real_point3d here;
	long i, k, player = local_player_get_player_index(0);
	boolean near = FALSE;
	float wanted = getenv("HALO_H3_GIANT_ENGINE") ? (float)atof(getenv("HALO_H3_GIANT_ENGINE")) : 40.0f;

	if (!h3sv.giant_count || h3sv.giant_destroyed || !player_position(&here))
		return;
	for (i = 0; i < h3sv.vehicle_count && !near; i++)
	{
		struct h3sv_vehicle const *v = &h3sv.vehicles[i];
		float dx = here.x - v->position[0], dy = here.y - v->position[1];

		near = v->live && v->palette >= H3SV_GIANT_FIRST && dx * dx + dy * dy < 12.0f * 12.0f;
	}
	/* (round 4: its engine destroyed by damage - the player's projectiles
	that end (hit, detonate) within 8 units of a giant's middle, raised 4
	units to its deck, or 12 across of it: a round 1, an explosive one 8;
	its engine is gone at HALO_H3_GIANT_ENGINE, 40. Halo 3 has the player
	board it and shoot its core: the same in the end) */
	{
		struct object_iterator iterator;
		struct object_datum *object;
		long count = 0;
		long seen[64];
		float positions[64][3];
		boolean explosive[64];

		object_iterator_new(&iterator, _object_mask_projectile, 0);
		while ((object = object_iterator_next(&iterator)) != NULL && count < 64)
		{
			if (player == NONE || object->object.owner_player_index != player)
				continue;
			seen[count] = iterator.index;
			positions[count][0] = object->object.position.x;
			positions[count][1] = object->object.position.y;
			positions[count][2] = object->object.position.z;
			{
				struct projectile_definition const *definition = (struct projectile_definition const *)tag_get('proj', object->definition_index);

				explosive[count] = definition->projectile.danger_radius > 0.5f;
			}
			count++;
		}
		/* (those of last tick gone now: where they ended) */
		for (k = 0; k < h3sv.shot_count; k++)
		{
			long n;
			boolean alive = FALSE;

			for (n = 0; n < count && !alive; n++)
				alive = seen[n] == h3sv.shots[k].object;
			if (alive)
				continue;
			for (i = 0; i < h3sv.vehicle_count; i++)
			{
				struct h3sv_vehicle const *v = &h3sv.vehicles[i];
				float dx = h3sv.shots[k].position[0] - v->position[0], dy = h3sv.shots[k].position[1] - v->position[1],
					dz = h3sv.shots[k].position[2] - (v->position[2] + 4.0f);

				if (v->live && v->palette >= H3SV_GIANT_FIRST && dx * dx + dy * dy < 12.0f * 12.0f && dz * dz < 8.0f * 8.0f)
				{
					h3sv.giant_damage += h3sv.shots[k].explosive ? 8.0f : 1.0f;
					break;
				}
			}
		}
		h3sv.shot_count = count;
		for (k = 0; k < count; k++)
		{
			h3sv.shots[k].object = seen[k];
			memcpy(h3sv.shots[k].position, positions[k], sizeof(positions[k]));
			h3sv.shots[k].explosive = explosive[k];
		}
	}
	if (h3sv.giant_damage >= wanted)
	{
		h3sv.giant_destroyed = TRUE;
		h3s.progress++;
		run_event("vehicle", "the giant's engine destroyed (%.0f of the player's damage on it)", (double)h3sv.giant_damage);
		return;
	}
	/* (the harness, which does not shoot: the player on its back 20 s
	does it - HALO_H3_RUN's assist, logged as one) */
	if (!near || !h3r.mode)
		h3sv.boarded_since = NONE;
	else if (h3sv.boarded_since == NONE)
		h3sv.boarded_since = h3s.clock;
	else if (h3s.clock - h3sv.boarded_since >= 600)
	{
		h3sv.giant_destroyed = TRUE;
		h3s.progress++;
		run_event("vehicle", "the giant's engine destroyed by the harness (the player on its back 20 s, %.0f damage of his)",
			(double)h3sv.giant_damage);
	}
}

/* (tests: HALO_H3_TEST_DROPSHIP_LOOK=1 - every 2 s the player turned to
face the nearest dropship made, within 400 units: the shots see it fly) */
static void vehicles_look_test(void)
{
	static int on = -1;
	long i, best = NONE;
	float best_distance = 400.0f * 400.0f;
	real_point3d here;
	char command[96];

	if (on < 0)
		on = getenv("HALO_H3_TEST_DROPSHIP_LOOK") && atoi(getenv("HALO_H3_TEST_DROPSHIP_LOOK"));
	if (!on || (h3s.clock % 60) != 30 || !player_position(&here))
		return;
	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		struct h3sv_vehicle const *v = &h3sv.vehicles[i];
		float d[3], distance;

		if (!v->live || !v->dropship)
			continue;
		d[0] = v->position[0] - here.x, d[1] = v->position[1] - here.y, d[2] = v->position[2] - here.z;
		distance = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
		if (distance < best_distance)
			best_distance = distance, best = i;
	}
	if (best == NONE)
		return;
	snprintf(command, sizeof(command), "point %.2f %.2f %.2f", h3sv.vehicles[best].position[0], h3sv.vehicles[best].position[1],
		h3sv.vehicles[best].position[2]);
	player_control_aim_test_command(command);
	if ((h3s.clock % 300) == 30)
		run_event("vehicle", "test: the player faces the %s at %.1f %.1f %.1f (%.0f units)%s", vehicle_short_name(h3sv.vehicles[best].palette),
			h3sv.vehicles[best].position[0], h3sv.vehicles[best].position[1], h3sv.vehicles[best].position[2], sqrtf(best_distance),
			h3sv.vehicles[best].flying ? ", flying" : "");
}

/* (object_create / object_destroy of a named object that is a vehicle) */
static void vehicle_named(long name, boolean create, char const *who)
{
	struct h3s_object const *o;
	long i;

	if (!h3sv.on || name < 0 || name >= h3s.object_count || (o = &h3s.objects[name])->type != 1 || !o->has_position ||
		o->palette < 0 || o->palette >= h3sv.palette_count)
	{
		return;
	}
	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		if (h3sv.vehicles[i].live && h3sv.vehicles[i].named == name)
		{
			if (!create)
				vehicle_remove(i, who);
			return;
		}
	}
	if (create)
		vehicle_make(NONE, NONE, o->palette, (short)name, o->position, o->facing, who);
}

/* (the harness) the nearest vehicle made here the player can drive: its object, NONE */
static long vehicle_nearest_drivable(real_point3d const *here, float within)
{
	long i, best = NONE;
	float best_distance = within * within;

	for (i = 0; i < h3sv.vehicle_count; i++)
	{
		struct h3sv_vehicle const *v = &h3sv.vehicles[i];
		real_point3d p;
		float d;

		if (!v->live || v->dropship || !vehicle_there(v) || TEST_FLAG(object_get(v->object)->object.damage_flags, _object_dead_bit))
			continue;
		object_get_origin(v->object, &p);
		d = distance_squared3d(&p, here);
		if (d < best_distance)
			best_distance = d, best = v->object;
	}
	return best;
}

/* (the harness) the player into a vehicle's driver's seat (else its first) */
static boolean player_enter_vehicle(long unit, long vehicle)
{
	struct unit_datum *u = unit_get(vehicle);
	struct unit_definition *definition = unit_definition_get(u->definition_index);
	short seat, chosen = NONE;

	for (seat = 0; seat < definition->unit.seats.count && chosen == NONE; seat++)
	{
		if (unit_seat_is_driver(vehicle, seat) && !unit_seat_filled(vehicle, seat))
			chosen = seat;
	}
	for (seat = 0; seat < definition->unit.seats.count && chosen == NONE; seat++)
	{
		if (!unit_seat_filled(vehicle, seat))
			chosen = seat;
	}
	if (chosen == NONE)
		return FALSE;
	unit_scripting_enter_vehicle(unit, vehicle, TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, chosen, struct unit_seat)->label);
	return object_get(unit)->object.parent_object_index == vehicle;
}

#endif
