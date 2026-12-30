/*
H3_PLAYERS.INC

A Halo 3 multiplayer level's players drawn as the map's own multiplayer
Spartan and Elite (a part of h2_level.c, compiled after h3_characters.c,
whose species code it uses, and driven by h3_sandbox.c; built alone it is
empty).

The level's player is the kit's multiplayer cyborg (h3_level.c: its bones,
its collision model, Halo 3's graph and damage rules on it). Its model was
the kit's too. Here the map's mp_masterchief and mp_elite render models are
read (h3_spartan.c, from the level's own map), the Spartan's rebound to the
cyborg's skeleton, the Elite's on his own, every armour permutation with
them:

- region 0, "body": what has no choice;
- a region for each of the model's regions that has armour, its first
  permutation the model's own ("base"), the others the armour's, by name -
  never chosen at random (the model writer's flag), so a new unit wears the
  base set until its player's appearance is put on it (h3_appearance.c).

The Spartan's nodes and markers are the kit cyborg model's, so the graph,
the seats, the hands and the game's state are as before; his model is given
to the kit's cyborg_mp biped. The Elite is a second biped
(h3\characters\mp_elite), a copy of the kit's that a player spawns as when
its appearance says so, with what the map's own mp_elite has: his skeleton
and markers, his collision model and his animation graph (his model's: the
one with a player's overlays, not the campaign Elites'). On a Spartan's bones
and graph his legs, back and arms stand wrong.
HALO_H3_ELITE_OWN_GRAPH=0: that, as before. The materials are the sandbox's, each with its render method's record
(h3_obj8.inc), so the change colour materials take the unit's colours.

HALO_H3_PLAYER_MODELS=0: none of it (the kit's cyborg, as before).
*/

#ifdef H2_LEVEL_INTERNAL

#include "units/biped_definitions.h"

#define H3P_ELITE_BIPED "h3\\characters\\mp_elite"
#define H3P_ELITE_MODEL "objects\\characters\\elite\\mp_elite\\mp_elite"

enum
{
	H3P_MODELS = 2,     /* h3_spartan.h's H3_MODEL_SPARTAN, H3_MODEL_ELITE */

	/* the Elite's tags, from the players' first */
	H3P_TAG_BIPED = 0,
	H3P_TAG_COLLISION,
	H3P_TAG_GRAPH,
	H3P_TAGS,
};

static struct
{
	long kit_biped, kit_collision;
	struct h3_cache *cache;
	boolean made[H3P_MODELS];
	struct h2w_model models[H3P_MODELS];
	/* the Elite's own model, collision model and graph (its graph NULL: the
	Spartan's, on the kit cyborg's bones) */
	struct h3c_species elite;
} h3p;

H2_ALIGN static boolean h3p_on(void)
{
#if !defined(HALO_GXM_NULL)
	char const *setting = getenv("HALO_H3_PLAYER_MODELS");

	return !setting || atoi(setting) != 0;
#else
	return FALSE;
#endif
}

/* the tags made beside the kit's (the Elite's biped, collision model and graph) */
H2_ALIGN static long h3p_tag_count(void)
{
	return !h3p.made[H3_MODEL_ELITE] ? 0 : h3p.elite.graph ? H3P_TAGS : 1;
}

H2_ALIGN static void h3p_tag_name(long index, unsigned long *group, char *text, long size)
{
	*group = index == H3P_TAG_COLLISION ? 'coll' : index == H3P_TAG_GRAPH ? 'antr' : 'bipd';
	snprintf(text, (size_t)size, "%s", H3P_ELITE_BIPED);
}

H2_ALIGN static void h3p_free(void)
{
	h2_graph_free(h3p.elite.graph);
	memset(&h3p, 0, sizeof(h3p));
	h3p.kit_biped = h3p.kit_collision = NONE;
}

/* the Elite's own skeleton and markers, as the map's model has them, and what
his model names: FALSE if they cannot be read. A model of more nodes than are
skinned here has its fingers let go: held closed on a weapon, h3_spartan.c */
H2_ALIGN static boolean h3p_elite_skeleton(struct h3_cache *cache, struct h3_spartan_skeleton *skeleton, struct h2w_model *m)
{
	static char const *const hands[][2] = { { "right hand elite", "right hand" }, { "left hand elite", "left hand" },
		{ "left hand", "left hand cyborg" }, { "left hand", "left hand marine" } };
	char const *setting = getenv("HALO_H3_ELITE_OWN_GRAPH");
	struct h3c_species *elite = &h3p.elite;
	struct h3_cache_tag hlmt, mode;
	unsigned long nodes = 0;
	long node_count = 0, n, k;
	short node_map[H3_SPARTAN_MAXIMUM_NODES];

	if (setting && !atoi(setting))
		return FALSE;
	memset(elite, 0, sizeof(*elite));
	snprintf(elite->name, sizeof(elite->name), "the players' Elite");
	elite->first_biped = NONE;
	elite->inheriting = TRUE;
	elite->hlmt = h3_cache_find_tag(cache, 'hlmt', H3P_ELITE_MODEL);
	if (elite->hlmt == NONE || !h3_cache_tag_get(cache, elite->hlmt, &hlmt) || !hlmt.address)
		return FALSE;
	elite->mode = h3_cache_reference(cache, hlmt.address + H3C_HLMT_MODE);
	elite->coll = h3_cache_reference(cache, hlmt.address + H3C_HLMT_COLL);
	elite->jmad = h3_cache_reference(cache, hlmt.address + H3C_HLMT_JMAD);
	if (elite->mode == NONE || elite->jmad == NONE || !h3_cache_tag_get(cache, elite->mode, &mode) || mode.group_tag != 'mode' ||
		!h3_cache_block(cache, mode.address + H3W_MODE_NODES, H3W_MODE_NODE_SIZE, &node_count, &nodes) || node_count < 1 ||
		node_count > H3_SPARTAN_MAXIMUM_NODES)
	{
		return FALSE;
	}
	h3w_model_nodes_add(m, cache, elite->mode, mode.address, nodes, node_count, NULL, H2W_MAXIMUM_NODES, node_map);
	/* (this engine's names for the hands, where the model has none so named) */
	for (k = 0; k < (long)(sizeof(hands) / sizeof(hands[0])); k++)
	{
		long found = NONE;

		for (n = 0; n < m->marker_count; n++)
		{
			if (!strcmp(m->markers[n].name, hands[k][1]))
				break;
			if (found == NONE && !strcmp(m->markers[n].name, hands[k][0]))
				found = n;
		}
		if (n == m->marker_count && found != NONE && m->marker_count < H2W_MAXIMUM_MARKERS)
		{
			m->markers[m->marker_count] = m->markers[found];
			snprintf(m->markers[m->marker_count++].name, sizeof(m->markers[0].name), "%s", hands[k][1]);
		}
	}
	/* (found on region 0, "body", whose one permutation every Elite wears) */
	for (n = 0; n < m->marker_count; n++)
		m->markers[n].permutation_plus1 = 1;
	memset(skeleton, 0, sizeof(*skeleton));
	skeleton->node_count = (short)m->node_count;
	for (n = 0; n < m->node_count; n++)
	{
		snprintf(skeleton->names[n], sizeof(skeleton->names[n]), "%s", m->nodes[n].name);
		skeleton->parents[n] = m->nodes[n].parent;
		skeleton->inverse[n][0] = m->nodes[n].scale;
		memcpy(&skeleton->inverse[n][1], m->nodes[n].inverse, sizeof(m->nodes[n].inverse));
	}
	return m->node_count > 1;
}

/* the kit cyborg model's nodes and markers: the skeleton the models are
rebound to, and the made model's own */
H2_ALIGN static boolean h3p_kit_skeleton(unsigned char *kit, struct h3_spartan_skeleton *skeleton, struct h2w_model *m)
{
	long count = 0, model, node_count, marker_count, n, k;
	unsigned char *kit_instances = scene_pack_instances(kit, &count);
	unsigned long pack_link, nodes, markers;
	unsigned char const *root;

	if (!kit_instances)
		return FALSE;
	model = scene_pack_find(kit, 'mode', "characters\\cyborg\\cyborg");
	if (model == NONE)
		return FALSE;
	pack_link = read32(kit) - (unsigned long)(kit_instances - kit);
	root = kit + (read32(kit_instances + XBOX_TAG_INSTANCE_SIZE * model + 20) - pack_link);
	node_count = (long)read32(root + offsetof(struct model, nodes));
	nodes = read32(root + offsetof(struct model, nodes) + 4) - pack_link;
	marker_count = (long)read32(root + offsetof(struct model, markers));
	markers = read32(root + offsetof(struct model, markers) + 4) - pack_link;
	if (node_count < 1 || node_count > H3_SPARTAN_MAXIMUM_NODES || node_count > H2W_MAXIMUM_NODES)
		return FALSE;
	memset(skeleton, 0, sizeof(*skeleton));
	skeleton->node_count = (short)node_count;
	for (n = 0; n < node_count; n++)
	{
		unsigned char const *node = kit + nodes + sizeof(struct model_node) * (unsigned long)n;
		struct h2w_node *o = &m->nodes[n];

		memcpy(skeleton->names[n], node, 31);
		skeleton->parents[n] = (short)read16(node + offsetof(struct model_node, parent_node_index));
		memcpy(skeleton->inverse[n], node + offsetof(struct model_node, runtime_default_inverse_matrix), 13 * sizeof(float));
		memset(o, 0, sizeof(*o));
		memcpy(o->name, node, 31);
		o->parent = skeleton->parents[n];
		for (k = 0; k < 3; k++)
			o->translation[k] = readf(node + offsetof(struct model_node, default_translation) + 4 * k);
		/* (h2w_model_write conjugates it back) */
		for (k = 0; k < 3; k++)
			o->rotation[k] = -readf(node + offsetof(struct model_node, default_rotation) + 4 * k);
		o->rotation[3] = readf(node + offsetof(struct model_node, default_rotation) + 12);
		o->scale = 1.0f;
		memcpy(o->inverse, node + offsetof(struct model_node, runtime_default_inverse_matrix) + 4, 12 * sizeof(float));
	}
	m->node_count = node_count;
	for (n = 0; n < marker_count; n++)
	{
		unsigned char const *marker = kit + markers + sizeof(struct model_marker) * (unsigned long)n;
		long instance_count = (long)read32(marker + offsetof(struct model_marker, instances));
		unsigned long instances = read32(marker + offsetof(struct model_marker, instances) + 4) - pack_link;

		for (k = 0; k < instance_count && m->marker_count < H2W_MAXIMUM_MARKERS; k++)
		{
			unsigned char const *in = kit + instances + sizeof(struct model_marker_instance) * (unsigned long)k;
			struct h2w_marker *o = &m->markers[m->marker_count];
			int c;

			if (in[2] >= node_count)
				continue;
			memset(o, 0, sizeof(*o));
			memcpy(o->name, marker, 31);
			o->node = in[2];
			for (c = 0; c < 3; c++)
				o->translation[c] = readf(in + offsetof(struct model_marker_instance, translation) + 4 * c);
			for (c = 0; c < 3; c++)
				o->rotation[c] = -readf(in + offsetof(struct model_marker_instance, rotation) + 4 * c);
			o->rotation[3] = readf(in + offsetof(struct model_marker_instance, rotation) + 12);
			/* (the kit model's one region's permutation: region 0 here, "body", has that one alone) */
			o->permutation_plus1 = (unsigned char)(in[1] == 0xFF ? 0 : 1);
			m->marker_count++;
		}
	}
	return TRUE;
}

/* (the level's pixel pack, h3_weapons.c) a player model's read: its key, the
pack's mode, and what reads it whole if its pieces must be made after all */
struct h3p_memo
{
	int mode;
	unsigned char read_key[16];
	struct h3_cache *cache;
	struct h3_spartan_skeleton const *skeleton;
	char const *look;
	struct h3_spartan *whole;   /* (read once, when first needed) */
};

/* the parts of sp of one slot and choice added to m as region and permutation; FALSE: none, or it could not be */
H2_ALIGN static boolean h3p_add(struct h2w_model *m, struct h3_spartan const *sp, short const *shaders, short slot, short choice,
	long region, long permutation, struct h3p_memo *memo)
{
	struct h2w_section s;
	short node_map[H3_SPARTAN_MAXIMUM_NODES];
	long vertices = 0, indices = 0, parts = 0, p, k, before = m->made.part_count;
	unsigned char piece_key[16];
	struct h3_spartan const *meshes = sp;

	for (p = 0; p < sp->part_count; p++)
	{
		if (sp->parts[p].slot != slot || sp->parts[p].choice != choice)
			continue;
		vertices += sp->parts[p].vertex_count;
		indices += sp->parts[p].triangle_count * 3;
		parts++;
	}
	if (!parts || vertices > 0xFFFF)
		return FALSE;
	for (k = 0; k < H3_SPARTAN_MAXIMUM_NODES; k++)
		node_map[k] = (short)(k < m->node_count ? k : 0);
	if (memo->mode)
		h3w_piece_key(piece_key, memo->read_key, "player", node_map, H3_SPARTAN_MAXIMUM_NODES, shaders, sp->material_count, NULL, slot, choice);
	/* (read without its meshes: the pack's piece, else the model read whole) */
	if (sp->geometry_deferred)
	{
		if (h3w_piece_take(m, piece_key, shaders, sp->material_count))
		{
			for (k = before; k < m->made.part_count; k++)
			{
				m->made.parts[k].region = (unsigned char)region;
				m->made.parts[k].permutation = (unsigned char)permutation;
			}
			return m->made.part_count > before;
		}
		h3w_memo.pieces_made++;
		if (!memo->whole)
		{
			char why[H3_SPARTAN_WHY_SIZE];

			why[0] = 0;
			memo->whole = h3_spartan_read_from(memo->cache, memo->skeleton, memo->look, why, sizeof(why));
			if (!memo->whole || memo->whole->part_count != sp->part_count)
			{
				platform_log("h3 players: not read whole after the level's pixel pack: %s", why);
				return FALSE;
			}
		}
		meshes = memo->whole;
	}
	memset(&s, 0, sizeof(s));
	s.positions = malloc(((unsigned long)vertices + 1) * 3 * sizeof(float));
	s.coordinates = malloc(((unsigned long)vertices + 1) * 2 * sizeof(float));
	s.packed = malloc(((unsigned long)vertices + 1) * 3 * sizeof(unsigned long));
	s.nodes = malloc(((unsigned long)vertices + 1) * 4);
	s.weights = malloc(((unsigned long)vertices + 1) * 4);
	s.indices = malloc(((unsigned long)indices + 1) * sizeof(unsigned short));
	s.parts = calloc((unsigned long)parts + 1, sizeof(*s.parts));
	if (!s.positions || !s.coordinates || !s.packed || !s.nodes || !s.weights || !s.indices || !s.parts)
	{
		h2w_section_free(&s);
		return FALSE;
	}
	for (p = 0; p < meshes->part_count; p++)
	{
		struct h3_spartan_part const *part = &meshes->parts[p];
		long v;

		if (part->slot != slot || part->choice != choice)
			continue;
		s.parts[s.part_count].material = part->material;
		s.parts[s.part_count].first = s.index_count;
		s.parts[s.part_count].count = part->triangle_count * 3;
		s.part_count++;
		for (v = 0; v < part->vertex_count; v++)
		{
			struct h3_spartan_vertex const *in = &part->vertices[v];
			long o = s.vertex_count + v;
			int w0 = (int)(in->weight * 255.0f + 0.5f);

			w0 = w0 < 0 ? 0 : w0 > 255 ? 255 : w0;
			if (in->nodes[0] == in->nodes[1])
				w0 = 255;
			else if (w0 < 1)
				w0 = 1;
			memcpy(s.positions + 3 * o, in->position, sizeof(in->position));
			memcpy(s.coordinates + 2 * o, in->uv, sizeof(in->uv));
			s.packed[3 * o] = pack_vector(in->normal);
			s.packed[3 * o + 1] = pack_vector(in->binormal);
			s.packed[3 * o + 2] = pack_vector(in->tangent);
			s.nodes[4 * o] = in->nodes[0];
			s.nodes[4 * o + 1] = in->nodes[1];
			s.nodes[4 * o + 2] = s.nodes[4 * o + 3] = 0;
			s.weights[4 * o] = (unsigned char)w0;
			s.weights[4 * o + 1] = (unsigned char)(255 - w0);
			s.weights[4 * o + 2] = s.weights[4 * o + 3] = 0;
		}
		for (k = 0; k < part->triangle_count * 3; k++)
			s.indices[s.index_count + k] = (unsigned short)(part->triangles[k] + s.vertex_count);
		s.index_count += part->triangle_count * 3;
		s.vertex_count += part->vertex_count;
	}
	h3w_piece_add(m, &s, shaders, sp->material_count, node_map, H3_SPARTAN_MAXIMUM_NODES, memo->mode == 2 ? piece_key : NULL, memo->look);
	h2w_section_free(&s);
	for (k = before; k < m->made.part_count; k++)
	{
		m->made.parts[k].region = (unsigned char)region;
		m->made.parts[k].permutation = (unsigned char)permutation;
	}
	return m->made.part_count > before;
}

/* (h3_sandbox.c, after the weapons and vehicles) a multiplayer map's
Spartan and Elite read into the build */
H2_ALIGN static void h3p_gather(struct build *build, struct h3_cache *cache, unsigned char *kit)
{
	static char const *const looks[H3P_MODELS] = { "model=spartan,armoury=1", "model=elite,armoury=1" };
	static char const *const names[H3P_MODELS] = { "Spartan", "Elite" };
#if defined(HALO_VITA)
	/* (the Vita: both models and every armour permutation where the tag cache is 48 MB or more - a device build's.
	Guardian's tags and structure BSP are 40604 KB with the Spartan's base set alone, 42848 KB with the Elite (his
	graph 1717 KB, his collision model and model), 41440 KB with the Spartan's armour, 44096 KB with both. A smaller
	tag cache - a Halo 2 device build's 32 MB - the Spartan's base set alone. HALO_H3_PLAYER_ELITE,
	HALO_H3_PLAYER_ARMOURY: 0 not made, 1 made, whatever the tag cache) */
	static char const *const looks_base[H3P_MODELS] = { "model=spartan", "model=elite" };
	char const *armoury_setting = getenv("HALO_H3_PLAYER_ARMOURY"), *elite_setting = getenv("HALO_H3_PLAYER_ELITE");
	boolean const room = TAG_CACHE_LARGEST_SIZE >= 0x3000000UL;
	boolean const armoury = armoury_setting ? atoi(armoury_setting) != 0 : room;
	boolean const elite = elite_setting ? atoi(elite_setting) != 0 : room;
#endif
	short model;

	h3p_free();
	if (!h3p_on() || !cache || !kit)
		return;
	h3p.cache = cache;
	h3p.kit_collision = scene_pack_find(kit, 'coll', "characters\\cyborg\\cyborg");
	h3p.kit_biped = scene_pack_find(kit, 'bipd', "characters\\cyborg_mp\\cyborg_mp");
	if (h3p.kit_biped == NONE)
		return;
	for (model = 0; model < H3P_MODELS; model++)
	{
		struct h2w_model *m = &h3p.models[model];
		struct h3_spartan_skeleton *skeleton = calloc(1, sizeof(*skeleton));
		struct h3_model_catalog *catalog = calloc(1, sizeof(*catalog));
		struct h3_spartan *sp = NULL;
		short *shaders = NULL;
		char why[H3_SPARTAN_WHY_SIZE];
		short slot, choice, region_of_slot = 0;
		long i, added = 0, known = NONE;
		boolean ok = FALSE, own = FALSE;
		struct h3p_memo memo;

		(void)known;
		why[0] = 0;
		memset(&memo, 0, sizeof(memo));
		memo.mode = h3_level_piece_memo_mode();
		memo.cache = cache;
		h2w_model_begin(m);
#if defined(HALO_VITA)
		if (model == H3_MODEL_ELITE && !elite)
			goto next;
#endif
		/* (the Elite on his own bones, his graph made on them; where it cannot be, on the kit's as the Spartan) */
		if (skeleton && model == H3_MODEL_ELITE)
		{
			own = h3p_elite_skeleton(cache, skeleton, m) && h3c_graph_make(cache, &h3p.elite, m);
			if (!own)
				h2w_model_begin(m);
		}
		if (!skeleton || !catalog || (!own && !h3p_kit_skeleton(kit, skeleton, m)))
		{
			platform_log("h3 players: the kit's cyborg model is not as expected: the kit's cyborg stays");
			goto next;
		}
		/* (a map without the model - a mission's: nothing said) */
		if (!h3_model_catalog_read_from(cache, model, catalog))
		{
			if (getenv("HALO_ODST_PLAYER_LOG"))
				platform_log("h3 players: the %s: no catalog (mode %ld)", names[model], h3_cache_find_tag(cache, 'mode', "objects\\characters\\odst\\odst"));
			goto next;
		}
		/* (Halo 3: ODST's files: the Rookie - odst_recon's model's first variant - from the squad's shared model,
		h3_spartan.c. HALO_ODST_PLAYER_MODEL=0: none, as before) */
		if (model == H3_MODEL_SPARTAN && h3c_odst() && !(getenv("HALO_ODST_PLAYER_MODEL") && !atoi(getenv("HALO_ODST_PLAYER_MODEL"))))
		{
			struct h3_cache_tag ht;
			long hlmt = h3_cache_find_tag(cache, 0x686C6D74UL, "objects\\characters\\odst_recon\\odst_recon");
			long variant_count = 0;
			unsigned long variants = 0;
			static char odst_look[600];

			if (hlmt != NONE && h3_cache_tag_get(cache, hlmt, &ht) &&
				h3_cache_block(cache, ht.address + H3C_HLMT_VARIANTS, 0x48, &variant_count, &variants) && variant_count > 0)
			{
				char variant[48], parts[520];

				snprintf(variant, sizeof(variant), "%s", h3_cache_string(cache, h3_cache_read32(cache, variants)));
				h3c_look(cache, ht.address, variant, parts, sizeof(parts));
				snprintf(odst_look, sizeof(odst_look), "model=spartan,%s", parts);
				platform_log("h3 players: the Rookie: odst_recon's variant %s: %s", variant, parts);
				sp = h3_spartan_read_from(cache, skeleton, odst_look, why, sizeof(why));
			}
		}
		if (!sp)
		{
#if defined(HALO_VITA)
			memo.look = armoury ? looks[model] : looks_base[model];
#else
			memo.look = looks[model];
#endif
			memo.skeleton = skeleton;
			if (memo.mode)
			{
				h3w_read_key(memo.read_key, "player", cache, NONE, memo.look, skeleton);
				sp = h3w_memo_model_read(cache, NONE, memo.look, skeleton, memo.read_key, &known, why, sizeof(why));
			}
			else
				sp = h3_spartan_read_from(cache, skeleton, memo.look, why, sizeof(why));
		}
		if (!sp)
		{
			platform_log("h3 players: the %s not read (%s)", names[model], why[0] ? why : "?");
			goto next;
		}
		shaders = malloc(((unsigned long)sp->material_count + 1) * sizeof(short));
		if (!shaders || h2w_model_region(m, "body") == NONE)
			goto next;
		for (i = 0; i < sp->material_count; i++)
			shaders[i] = h3w_shader(build, sp, (short)i);
		for (slot = 0; slot < sp->slot_count; slot++)
		{
			long region = 0;

			if (slot > 0)
			{
				/* (the slot's region: the catalog's next with choices, the reader's order) */
				while (region_of_slot < catalog->region_count && !catalog->regions[region_of_slot].permutation_count)
					region_of_slot++;
				if (region_of_slot >= catalog->region_count)
					break;
				region = h2w_model_region(m, catalog->regions[region_of_slot].name);
				if (region == NONE)
					break;
			}
			for (choice = 0; choice < sp->slot_choices[slot]; choice++)
			{
				long permutation = 0;

				if (slot > 0 && choice > 0)
				{
					if (choice - 1 >= catalog->regions[region_of_slot].permutation_count)
						break;
					permutation = h2w_model_permutation(m, region, catalog->regions[region_of_slot].permutations[choice - 1]);
					if (permutation == NONE)
					{
						platform_log("h3 players: the %s's %s: no room for %s", names[model], catalog->regions[region_of_slot].name,
							catalog->regions[region_of_slot].permutations[choice - 1]);
						continue;
					}
				}
				if (h3p_add(m, sp, shaders, slot, choice, region, permutation, &memo))
					added++;
			}
			if (slot > 0)
			{
				char list[512];
				long length = 0, p;

				list[0] = 0;
				for (p = 0; p < m->made.regions->permutation_count[region] && length < (long)sizeof(list) - 40; p++)
					length += snprintf(list + length, sizeof(list) - (size_t)length, " %s", m->made.regions->permutation_names[region][p]);
				platform_log("h3 players: the %s's %s:%s", names[model], catalog->regions[region_of_slot].name, list);
				region_of_slot++;
			}
		}
		if (!added || !h2w_model_finish(build, m))
		{
			platform_log("h3 players: the %s's model could not be made", names[model]);
			goto next;
		}
		ok = TRUE;
		platform_log("h3 players: the %s: %ld triangles, %d materials, %ld regions, on %s %ld nodes and %ld markers "
			"(model %ld)", names[model], sp->triangles, (int)sp->material_count, build->models[m->model].regions ?
			build->models[m->model].regions->count : 1, own ? "its own" : "the kit cyborg's", m->node_count, m->marker_count, m->model);

next:
		h3p.made[model] = ok;
		free(shaders);
		if (sp)
			h3_spartan_free(sp);
		if (memo.whole)
			h3_spartan_free(memo.whole);
		free(catalog);
		free(skeleton);
	}
}

/* the Elite's own collision model and graph written, his biped (at root)
given them and the nodes the engine keeps by index */
H2_ALIGN static void h3p_elite_write(struct region *r, unsigned long instances, long tag, unsigned long root)
{
	struct h2w_model const *m = &h3p.models[H3_MODEL_ELITE];
	struct h2_biped_host host;
	struct biped_definition *d;
	unsigned long made;
	short n;

	if (h3p.kit_collision == NONE)
	{
		unsigned long id = read32(region_at(r, root + offsetof(struct biped_definition, object.collision_model) + 12));

		h3p.kit_collision = id != 0xFFFFFFFFUL ? (long)(id & 0xFFFF) : NONE;
	}
	if (h3c_collision_write(r, instances, tag + H3P_TAG_COLLISION, h3p.cache, &h3p.elite, m, h3p.kit_collision))
		region_reference(r, root + offsetof(struct biped_definition, object.collision_model), 'coll', tag_id(tag + H3P_TAG_COLLISION));
	else if (h3p.kit_collision != NONE && !r->b.failed)
	{
		/* (its nodes are the cyborg's: a shot would find the wrong bone) */
		platform_log("h3 players: the Elite's collision model could not be made: the kit cyborg's");
		made = h2w_tag_copy(r, h2w_root(r, instances, h3p.kit_collision), sizeof(struct collision_model), 'coll');
		if (!r->b.failed)
			h3c_set_root(r, instances, tag + H3P_TAG_COLLISION, made);
	}
	memset(&host, 0, sizeof(host));
	host.context = r;
	host.alloc = h3c_host_alloc;
	host.at = h3c_host_at;
	host.block = h3c_host_block;
	host.data = h3c_host_data;
	host.failed = h3c_host_failed;
	host.link = r->link;
	made = r->b.failed ? 0 : h2_graph_write(h3p.elite.graph, &host);
	if (!made || r->b.failed)
		return;
	h3c_set_root(r, instances, tag + H3P_TAG_GRAPH, made);
	region_reference(r, root + offsetof(struct biped_definition, object.animation_graph), 'antr', tag_id(tag + H3P_TAG_GRAPH));
	d = (struct biped_definition *)region_at(r, root);
	n = h2w_model_node(m, "pelvis");
	d->biped.runtime_pelvis_node_index = n != NONE ? n : 0;
	n = h2w_model_node(m, "head");
	d->biped.runtime_head_node_index = n != NONE ? n : 0;
}

/* (h3_characters.c's write) the models' nodes and markers, the Elite's biped,
collision model and graph (tag: the level's index of the first); the
Spartan's model the kit biped's */
H2_ALIGN static void h3p_write(struct region *r, unsigned long instances, long tag, long model_first)
{
	short model;

	if (h3p.kit_biped == NONE || !h2w_root(r, instances, h3p.kit_biped))
		return;
	for (model = 0; model < H3P_MODELS && !r->b.failed; model++)
	{
		struct h2w_model const *m = &h3p.models[model];
		unsigned long root;

		if (!h3p.made[model])
			continue;
		h2w_model_write(r, h2w_root(r, instances, model_first + m->model), m);
		if (model == H3_MODEL_SPARTAN)
			root = h2w_root(r, instances, h3p.kit_biped);
		else
		{
			root = h2w_tag_copy(r, h2w_root(r, instances, h3p.kit_biped), sizeof(struct biped_definition), 'bipd');
			if (r->b.failed)
				break;
			write32(region_at(r, instances + XBOX_TAG_INSTANCE_SIZE * tag + 20), r->link + root);
		}
		region_reference(r, root + offsetof(struct biped_definition, object.model), 'mode', tag_id(model_first + m->model));
		if (model == H3_MODEL_ELITE && h3p.elite.graph)
			h3p_elite_write(r, instances, tag, root);
	}
	platform_log("h3 players: written: the Spartan %s, the Elite %s%s", h3p.made[H3_MODEL_SPARTAN] ? "the kit's cyborg_mp's model" : "not made",
		h3p.made[H3_MODEL_ELITE] ? "a biped of its own" : "not made", h3p.elite.graph ? ", with its own graph" : "");
}

/* (h3_level.c, after the kit biped is given Halo 3's graph and rules) the
Elite's biped given the same graph, where he has none of his own */
H2_ALIGN static void h3p_graph(struct region *r, unsigned long instances, long tag)
{
	unsigned long kit_root, root;
	unsigned long id;

	if (!h3p.made[H3_MODEL_ELITE] || h3p.elite.graph || h3p.kit_biped == NONE || !(kit_root = h2w_root(r, instances, h3p.kit_biped)) ||
		!(root = h2w_root(r, instances, tag)))
	{
		return;
	}
	id = read32(region_at(r, kit_root + offsetof(struct biped_definition, object.animation_graph) + 12));
	region_reference(r, root + offsetof(struct biped_definition, object.animation_graph), 'antr', id);
}

#else

/* (built alone: nothing - h2_level.c compiles it) */
typedef int h3_players_compiled_in_h2_level;

#endif
