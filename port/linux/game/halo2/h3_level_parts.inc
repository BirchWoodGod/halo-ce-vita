void __stdcall Sleep(unsigned long milliseconds);
H3_ALIGN static void parts_worker_join(void);
H3_ALIGN static void part_ranges_free(struct direct_range *ranges, long count);

H3_ALIGN static void part_free(struct h3_part *p)
{
	part_ranges_free(p->ranges, p->range_count);
	free(p->records);
	free(p->instances);
	free(p->vertex_entries);
	free(p->index_entries);
	free(p->placed.items);
	memset(p, 0, sizeof(*p));
}

H3_ALIGN static void parts_clear(void)
{
	long i;

	parts_worker_join();
	free(parts.placeholders);
	for (i = 0; i < PARTS_MAXIMUM; i++)
		part_free(&parts.part[i]);
	memset(&parts, 0, sizeof(parts));
	parts.installed = NONE;
}

/* whether a level is made in parts: a mission (not a multiplayer level, not
ODST's yet) of more than one structure BSP, on the desktop */
H3_ALIGN static boolean parts_wanted(boolean multiplayer, long bsp_count)
{
	char const *setting = getenv("HALO_H3_BSP_SWITCH");

#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
	(void)setting;
	(void)multiplayer;
	(void)bsp_count;
	return FALSE;
#else
	/* (a level made again on another BSP - a part that could not be made, the
	way before parts -: one BSP, as before) */
	return !multiplayer && !h3_odst && bsp_count > 1 && bsp_count <= PARTS_MAXIMUM && !(setting && !atoi(setting)) && !level_segment.pending;
#endif
}

/* (h3_campaign.c) whether this level is made in parts, and a part's state */
boolean h3_level_parts_on(void)
{
	return parts.on;
}

/* the part the made level's tag data holds now (its instance entries and
buffers) kept for its next time in: as written, before the buffers' registry */
H3_ALIGN static boolean part_keep_entries(struct h3_part *p, unsigned char const *table_instances, unsigned char const *vertex_table,
	unsigned char const *index_table)
{
	p->instances = malloc((size_t)parts.tag_room * XBOX_TAG_INSTANCE_SIZE);
	p->vertex_entries = malloc((size_t)parts.table_room * 12 + 12);
	p->index_entries = malloc((size_t)parts.table_room * 12 + 12);
	if (!p->instances || !p->vertex_entries || !p->index_entries)
		return FALSE;
	memcpy(p->instances, table_instances + (size_t)parts.tag_base * XBOX_TAG_INSTANCE_SIZE, (size_t)parts.tag_room * XBOX_TAG_INSTANCE_SIZE);
	memcpy(p->vertex_entries, vertex_table + 12UL * (unsigned long)parts.table_base, 12UL * (unsigned long)parts.table_room);
	memcpy(p->index_entries, index_table + 12UL * (unsigned long)parts.table_base, 12UL * (unsigned long)parts.table_room);
	return TRUE;
}

/* the water and the frame pass's level as the make left them: the part's */
H3_ALIGN static void part_keep_state(struct h3_part *p, struct h3_frame_level const *frame)
{
	p->frame = *frame;
	memcpy(p->waters, h3_waters, sizeof(p->waters));
	p->water_count = h3_water_count;
}

/* (HALO_H3_PARTS_DEBUG: the first placement's tag entry's name word, for a watchpoint) */
unsigned long *volatile parts_debug_entry;

/* ---------- the engine's structure BSP switch (scenario.c, h3_campaign.c) */

void halo_tags_header_register_buffers(long first, long count);
void texture_cache_flush(void);

/* (h3_campaign.c) whether an object's kind is a part's tag - a structure
BSP's instanced geometry or prop -, deleted as its part goes out */
boolean h3_level_part_object(long definition_index)
{
	long index = (long)(definition_index & 0xFFFF);

	return parts.on && definition_index != NONE && index >= parts.tag_base && index < parts.tag_base + parts.tag_room;
}

/* (h3_campaign.c, the part's objects deleted) the part going out: the
texture cache let go of its bitmaps - they lie in its image */
void h3_level_part_left(long deleted)
{
	if (!parts.on || parts.installed == NONE)
		return;
	texture_cache_flush();
	parts.objects_pending = FALSE;
	parts.left_since = TRUE;
	platform_log("h3 parts: structure BSP %ld left: %ld of its objects deleted, the texture cache flushed", parts.installed, deleted);
	parts.installed = NONE;
}

/* the mask of the BSPs a point of the level may be in: the made BSP's and
those a zone set loads with it (level_clusters_read's) */
H3_ALIGN static void level_clusters_mask_update(long bsp)
{
	unsigned long mask = 0;
	long i;

	if (bsp < 0 || bsp >= 32)
		return;
	for (i = 0; i < level_zone_mask_count; i++)
		if (level_zone_masks[i] & (1UL << bsp))
			mask |= level_zone_masks[i];
	level_clusters.mask = mask ? mask : 0xFFFFFFFFUL;
}

int h3_level_part_request(long bsp);

/* (scenario.c, the new structure BSP loaded - its part's image read to the
BSP's base address -, before the objects are connected to it) the part put
in: its tags' instances, its models' buffers, the scenario's sky and grass,
its water and atmospheres; its objects made at the next tick
(h3_level_parts_update) */
void h3_level_structure_bsp_entered(short index)
{
	unsigned char *tags = (unsigned char *)H2_XP(parts.tags_link);
	struct h3_part *p;
	long bsp, k;

	/* (the objects of a part not put in are not made: a network joiner that lost its host went to the main
	menu's map with the level's part still marked to be made, and made it into that map - "i don't think ... is a
	tag index") */
	parts.objects_pending = FALSE;
	if (!parts.on || !h3_level_direct_loaded() || index < 0 || index >= parts.bsp_count)
		return;
	bsp = parts.bsp_of_ce[index];
	p = &parts.part[bsp];
	/* (the water's splash sprites: their bitmaps' datums are not the made
	ones in a mission made in parts - 010 halted at once, 'expected bitm,
	got jpt!' -: left out, the ripples kept) */
	h3_water_splash_sprites_enable(FALSE);
	/* (a revert to a checkpoint in another BSP: the part in was not left
	through the switch - the texture cache let go of its bitmaps here,
	while its image is still where they lie) */
	if (parts.installed != NONE && parts.installed != bsp)
		texture_cache_flush();
	if (p->state != PART_READY || !p->instances)
	{
		unsigned long long began = vita_host_time_us();
		int state;

		/* (a checkpoint's revert to a BSP whose part was let go: made again
		on the worker, waited for - the game stops for it) */
		while ((state = h3_level_part_request(bsp)) != PART_READY && state != PART_FAILED && vita_host_time_us() - began < 60000000ULL)
			Sleep(5);
		platform_log("h3 parts: structure BSP %ld loaded with its part not made: waited %.0f ms for it (%s)", bsp,
			(vita_host_time_us() - began) / 1e3, state == PART_READY ? "ready" : "NOT made");
		if (state != PART_READY || !p->instances)
			return;
	}
	/* (into the tables the tag header names now: the loader moves the
	instances' table - to the heap, with tags it adds after the room -
	as the map loads) */
	{
		unsigned char *instances = (unsigned char *)H2_XP(read32(tags));
		unsigned char *vertex_table = (unsigned char *)H2_XP(read32(tags + 20)), *index_table = (unsigned char *)H2_XP(read32(tags + 28));

		if (!instances || (long)read32(tags + 12) < parts.tag_base + parts.tag_room || !vertex_table || !index_table ||
			(long)read32(tags + 16) < parts.table_base + parts.table_room || (long)read32(tags + 24) < parts.table_base + parts.table_room)
		{
			platform_log("h3 parts: structure BSP %ld not put in: the tag header's tables (%08lx, %ld tags) have no room for it", bsp,
				read32(tags), (long)read32(tags + 12));
			/* (another map's tables - Halo's ui.map, loaded under Halo 3's front end after a join refused in
			its lobby, before mainmenu's part's objects were made -: nothing of the part made in it, whose
			kinds are not this map's tags) */
			parts.objects_pending = FALSE;
			parts.installed = NONE;
			return;
		}
		memcpy(instances + (size_t)parts.tag_base * XBOX_TAG_INSTANCE_SIZE, p->instances, (size_t)parts.tag_room * XBOX_TAG_INSTANCE_SIZE);
		memcpy(vertex_table + 12UL * (unsigned long)parts.table_base, p->vertex_entries, 12UL * (unsigned long)parts.table_room);
		memcpy(index_table + 12UL * (unsigned long)parts.table_base, p->index_entries, 12UL * (unsigned long)parts.table_room);
	}
	halo_tags_header_register_buffers(parts.table_base, parts.table_room);
	/* (the scenario's skies: one, the part's; its grass's palette) */
	{
		unsigned char *scenario = tags + parts.scenario_root;
		unsigned char *skies = tags + parts.skies;

		write32(scenario + 0x30, p->sky_index != NONE ? 1 : 0);
		write32(scenario + 0x30 + 4, parts.tags_link + parts.skies);
		write32(skies, p->sky_index != NONE ? 'sky ' : 0xFFFFFFFFUL);
		write32(skies + 4, 0);
		write32(skies + 8, 0);
		write32(skies + 12, p->sky_index != NONE ? tag_id(p->sky_index) : 0xFFFFFFFFUL);
		write32(scenario + 0x3C0, (unsigned long)p->dobc_count);
		write32(scenario + 0x3C0 + 4, parts.tags_link + parts.dobc_palette);
		for (k = 0; k < p->dobc_count && k < 4; k++)
		{
			unsigned char *o = tags + parts.dobc_palette + 0x30 * k;

			memset(o, 0, 0x30);
			write32(o, 'dobc');
			write32(o + 12, tag_id(p->dobc_first + k));
		}
	}
	/* (its water, its atmospheres and the exposure its light was made at) */
	memcpy(h3_waters_live, p->waters, sizeof(h3_waters_live));
	h3_water_count_live = p->water_count;
	*h3_frame_level() = p->frame;
	level_clusters.made = NONE;
	for (k = 0; k < level_clusters.count; k++)
		if (level_clusters.bsps[k].order == bsp)
			level_clusters.made = k;
	level_clusters_mask_update(bsp);
	parts.installed = bsp;
	/* (a structure BSP loaded with none left before it, in play: a revert to
	a checkpoint saved in it - its objects are the saved game's, not made
	again) */
	parts.objects_pending = parts.left_since || !parts.objects_made;
	/* (what caches tag data per map - the rasterizer's resolved bitmaps,
	the animations', collisions', paths' and objects' caches - keyed by the
	map's generation: a part's tags lie where the part's before lay, under
	the same datums - render_epoch.c) */
	{
		extern unsigned long halo_map_generation;

		halo_map_generation++;
	}
	parts.put_ins++;
	platform_log("h3 parts: structure BSP %ld put in: %ld tags, %ld placements", bsp, p->tag_count, p->placed.count);
	if (getenv("HALO_H3_PARTS_DEBUG"))
	{
		long d;

		for (d = 0; d < 8; d++)
		{
			unsigned char const *e = (unsigned char *)H2_XP(read32(tags)) + (size_t)(parts.tag_base + 2 + d) * XBOX_TAG_INSTANCE_SIZE;

			platform_log("h3 parts: debug: installed tag %ld: %08lx at %08lx", parts.tag_base + 2 + d, read32(e), read32(e + 20));
		}
	}
	if (getenv("HALO_H3_PARTS_DEBUG"))
	{
		void const *tag_instances_now = (void const *)global_tag_instances;

		platform_log("h3 parts: debug: the header at %08lx: instances %08lx, tag count %ld; global_tag_instances %p; parts' table at %08lx",
			parts.tags_link, read32(tags), (long)read32(tags + 12), tag_instances_now, parts.tags_link + parts.instances);
	}
	if (getenv("HALO_H3_PARTS_DEBUG") && p->placed.count)
	{
		long t = p->placed.items[0].tag_index;
		unsigned char const *e = (unsigned char *)H2_XP(read32(tags)) + (size_t)t * XBOX_TAG_INSTANCE_SIZE;
		unsigned char const *o = read32(e + 20) ? (unsigned char const *)H2_XP(read32(e + 20)) : NULL;

		platform_log("h3 parts: debug: placement 0's tag %ld: group %08lx datum %08lx name '%s' at %08lx, its type %d",
			t, read32(e), read32(e + 12), read32(e + 16) ? (char const *)H2_XP(read32(e + 16)) : "", read32(e + 20), o ? (int)read16(o) : -1);
		parts_debug_entry = (unsigned long *)(e + 20);
	}
}


/* (h3_campaign.c, each tick) the part's placements to make once it is in:
their count (0: none waiting); then each one's kind (a tag datum), place,
angles and whether a device */
long h3_level_part_placements_pending(void)
{
	if (!parts.on || !parts.objects_pending || parts.installed == NONE)
		return 0;
	parts.objects_pending = FALSE;
	parts.left_since = FALSE;
	/* (the first part's objects made: the level is in play - a switch after
	this one does not wait for its bitmaps, h3_level_native_bitmaps_warm) */
	parts.objects_made++;
	return parts.part[parts.installed].placed.count;
}

boolean h3_level_part_placement(long i, long *definition, float position[3], float angles[3], boolean *device)
{
	struct h3_part const *p;

	if (!parts.on || parts.installed == NONE)
		return FALSE;
	p = &parts.part[parts.installed];
	if (i < 0 || i >= p->placed.count)
		return FALSE;
	*definition = (long)tag_id(p->placed.items[i].tag_index);
	memcpy(position, p->placed.items[i].position, 12);
	memcpy(angles, p->placed.items[i].angles, 12);
	*device = p->placed.items[i].group != 'scen';
	return TRUE;
}

long h3_level_parts_installed(void)
{
	return parts.on ? parts.installed : NONE;
}

/* (level_make, in parts) the part's tags' instances in the table (tags':
their group, parents, datum, name - their names in the part's own region,
pt) - their data's addresses are written as it is (part_tags_write_a, _b) */
H3_ALIGN static boolean part_names_write(struct region *tags, struct region *pt, unsigned long instances, struct tag_layout const *layout,
	struct build *build, long sbsp_index, long lightmap_index, long shader_first, short const *soso_shader, long soso_count,
	long bitmap_first, long collision_first, long sky_index, long dobc_first, long end)
{
	long i;

	(void)soso_count;
	for (i = parts.tag_base; i < end && !pt->b.failed && !tags->b.failed; i++)
	{
		char text[300];
		unsigned long group, name_offset, parent, grandparent;
		unsigned char *instance;
		long size;

		if (i == sbsp_index)
			group = 'sbsp', snprintf(text, sizeof(text), "h3\\%s_bsp", h3_cache_name(build->cache));
		else if (i == lightmap_index)
			group = 'bitm', snprintf(text, sizeof(text), "h3\\%s_lightmaps", h3_cache_name(build->cache));
		else if (i < layout->soso_first)
			group = build->shaders[i - shader_first].group, snprintf(text, sizeof(text), "%s", build->shaders[i - shader_first].path);
		else if (i < bitmap_first)
			group = 'soso', snprintf(text, sizeof(text), "%s model", build->shaders[soso_shader[i - layout->soso_first]].path);
		else if (i < collision_first)
			group = 'bitm', snprintf(text, sizeof(text), "%s", build->bitmaps[i - bitmap_first].path);
		else if (i < layout->model_first)
			group = 'coll', snprintf(text, sizeof(text), "h3\\instances\\collision %ld", i - collision_first);
		else if (i < layout->object_first)
			group = 'mode', snprintf(text, sizeof(text), "h3\\instances\\model %ld", i - layout->model_first);
		else if (i == sky_index)
			group = 'sky ', snprintf(text, sizeof(text), "h3\\%s_sky", h3_cache_name(build->cache));
		else if (build->grass_object_count && i >= dobc_first && i < dobc_first + build->grass_set_count)
			group = 'dobc', snprintf(text, sizeof(text), "h3\\decorators\\%s", build->grass_sets[i - dobc_first].name);
		else if (!slot_dropship_name(build, i - layout->object_first, &group, text, sizeof(text)))
			group = slot_group(i - layout->object_first), snprintf(text, sizeof(text), "h3\\instances\\object %ld", i - layout->object_first);
		size = (long)strlen(text) + 1;
		name_offset = region_alloc(pt, (unsigned long)size);
		if (pt->b.failed)
			break;
		memcpy(region_at(pt, name_offset), text, size);
		h3_sandbox_tag_parents(group, &parent, &grandparent);
		instance = region_at(tags, instances + XBOX_TAG_INSTANCE_SIZE * i);
		write32(instance, group);
		write32(instance + 4, parent);
		write32(instance + 8, grandparent);
		write32(instance + 12, tag_id(i));
		write32(instance + 16, pt->link + name_offset);
		write32(instance + 20, 0);
		if (reference_names && i < reference_name_count)
			reference_names[i] = pt->link + name_offset;
	}
	return !pt->b.failed && !tags->b.failed;
}

/* (cache_files.c) the tag data the map's tag check takes: a mission made in
parts has the first part's image right after its tags, in place - its tags
are checked with the level's own (a part made in play is not checked: its
tags are made as these are) */
long h3_level_parts_check_size(long tag_data_size)
{
	struct h3_part const *first;

	if (!parts.on || parts.bsp_of_ce[0] == NONE || !h3_level_direct_loaded())
		return tag_data_size;
	first = &parts.part[parts.bsp_of_ce[0]];
	if (!first->size || parts.image_link != parts.tags_link + (unsigned long)tag_data_size)
		return tag_data_size;
	return tag_data_size + (long)first->size;
}

/* ---------- parts made in play: on a worker of their own, one at a time,
published on the game thread (h3_campaign.c asks for them as the zone sets
come and the player nears another structure BSP) */

H3_ALIGN static boolean level_make(char const *maps_directory, char const *name, unsigned char *tags_base, unsigned long room,
	unsigned char *header, struct h3_level_build_result *result);

static struct
{
	pthread_mutex_t lock;
	pthread_t thread;
	boolean running;                /* the worker (joined before the level goes: parts_worker_join) */
	long queue[PARTS_MAXIMUM];
	long queued;
	long bsp;                       /* the one being made, NONE */
	volatile int cancel;            /* (h3_level_parts_stop: no attempt more) */
} parts_worker = { PTHREAD_MUTEX_INITIALIZER };

/* (make_part's) a range of the part being made */
H3_ALIGN static boolean part_range_add(unsigned long offset, unsigned long size, short kind, unsigned char *memory,
	unsigned long pack_offset)
{
	struct direct_range *r;

	if (!size)
	{
		if (kind == _direct_range_memory)
			free(memory);
		return TRUE;
	}
	/* (a large range of the heap's: to the spill - direct_range_add's) */
	if (kind == _direct_range_memory && memory)
	{
		long page = spill_write(memory, size);

		if (page >= 0)
		{
			free(memory);
			memory = NULL;
			kind = _direct_range_spilled;
			pack_offset = (unsigned long)page;
		}
	}
	if (make_part.range_count >= make_part.range_capacity)
	{
		long capacity = make_part.range_capacity ? 2 * make_part.range_capacity : 256;
		struct direct_range *grown = realloc(make_part.ranges, (size_t)capacity * sizeof(*grown));

		if (!grown)
			return FALSE;
		make_part.ranges = grown;
		make_part.range_capacity = capacity;
	}
	r = &make_part.ranges[make_part.range_count++];
	r->offset = offset;
	r->size = size;
	r->kind = kind;
	r->memory = memory;
	r->pack_offset = pack_offset;
	return TRUE;
}

H3_ALIGN static void part_ranges_free(struct direct_range *ranges, long count)
{
	long i;

	for (i = 0; ranges && i < count; i++)
	{
		if (ranges[i].kind == _direct_range_memory)
			free(ranges[i].memory);
		else if (ranges[i].kind == _direct_range_spilled)
			spill_release(ranges[i].pack_offset, ranges[i].size);
	}
	free(ranges);
}

H3_ALIGN static int direct_range_compare(void const *a, void const *b);

/* (the game thread) a part made on the worker published: its native
records after the level's, its ranges in the virtual file, its entry in the
scenario's structure BSPs - ready to switch to */
H3_ALIGN static boolean part_publish(struct h3_part *p)
{
	unsigned char *tags = (unsigned char *)H2_XP(parts.tags_link);
	long base, i, ce;

	ce = p->bsp >= 0 && p->bsp < PARTS_MAXIMUM ? parts.ce_of_bsp[p->bsp] : NONE;
	if (ce == NONE)
		return FALSE;
	pthread_mutex_lock(&direct.lock);
	pthread_mutex_lock(&native_workers.lock);
	base = native.count;
	p->publish_later = FALSE;
	/* (the records' room is kept at the level's make: the workers read them
	without a lock, the array never moves - parts_records_reserve. Past it,
	the room of a part let go: the records of every part made in play were
	added after the last, and a mission whose parts were made again and again -
	Crow's Nest with MCC files after some 40 makes - had none left: the part
	failed and the level was made again at every BSP the player entered) */
	if (p->record_count && native.count + p->record_count > native.capacity)
	{
		long k;

		for (k = 0; k < parts.record_span_count && parts.record_spans[k].count < p->record_count; k++)
			;
		if (k == parts.record_span_count)
		{
			pthread_mutex_unlock(&native_workers.lock);
			pthread_mutex_unlock(&direct.lock);
			snprintf(p->why, sizeof(p->why), "no room for its %ld native bitmaps' records", p->record_count);
			return FALSE;
		}
		/* (only while no read of a record is queued or running: one begun for the part let go would keep its
		bytes under the index now another's) */
		if (native_workers.head || native_workers.running)
		{
			pthread_mutex_unlock(&native_workers.lock);
			pthread_mutex_unlock(&direct.lock);
			p->publish_later = TRUE;
			return FALSE;
		}
		base = parts.record_spans[k].base;
		parts.record_spans[k].base += p->record_count;
		parts.record_spans[k].count -= p->record_count;
		if (!parts.record_spans[k].count)
			parts.record_spans[k] = parts.record_spans[--parts.record_span_count];
		for (i = base; i < base + p->record_count; i++)
		{
			if (!native_kept_has(i))
				continue;
			free(native_kept.entries[i].bytes);
			native_kept.bytes -= native_kept.entries[i].size;
			native_kept.entries[i].bytes = NULL;
			native_kept.entries[i].size = 0;
			native_kept.kept_count--;
		}
		platform_log("h3 parts: structure BSP %ld's %ld native bitmaps' records put in a let-go part's room (from %ld)", p->bsp,
			p->record_count, base);
	}
	if (direct.range_count + p->range_count > direct.range_capacity)
	{
		long capacity = direct.range_count + p->range_count + 256;
		struct direct_range *grown = realloc(direct.ranges, (size_t)capacity * sizeof(*grown));

		if (!grown)
		{
			pthread_mutex_unlock(&native_workers.lock);
			pthread_mutex_unlock(&direct.lock);
			snprintf(p->why, sizeof(p->why), "out of memory");
			return FALSE;
		}
		direct.ranges = grown;
		direct.range_capacity = capacity;
	}
	if (p->record_count)
		memcpy(native.records + base, p->records, (size_t)p->record_count * sizeof(*p->records));
	if (base == native.count)
		native.count += p->record_count;
	p->record_base = base;
	p->record_span = p->record_count;
	for (i = 0; i < p->range_count; i++)
	{
		struct direct_range r = p->ranges[i];

		if (r.kind == _direct_range_native_bitmap)
			r.pack_offset += (unsigned long)base;
		if (r.kind == _direct_range_memory)
			direct.kept_bytes += r.size;
		if (r.kind == _direct_range_spilled)
			direct.spilled_bytes += r.size;
		if (r.offset + r.size > direct.end)
			direct.end = r.offset + r.size;
		direct.ranges[direct.range_count++] = r;
	}
	qsort(direct.ranges, (size_t)direct.range_count, sizeof(*direct.ranges), direct_range_compare);
	pthread_mutex_unlock(&native_workers.lock);
	pthread_mutex_unlock(&direct.lock);
	free(p->ranges);
	p->ranges = NULL;
	p->range_count = 0;
	free(p->records);
	p->records = NULL;
	p->record_count = 0;
	/* (its entry in the scenario's structure BSPs: where its image is) */
	write32(tags + parts.bsps + 32 * ce, p->file_offset);
	write32(tags + parts.bsps + 32 * ce + 4, p->size);
	write32(tags + parts.bsps + 32 * ce + 8, parts.image_link);
	p->state = PART_READY;
	platform_log("h3 parts: structure BSP %ld published: %ld tags, %lu KB image, %ld native bitmaps; made in %.0f ms on the worker",
		p->bsp, p->tag_count, p->size / 1024, p->record_span, p->made_us / 1e3);
	{
		char when[64];

		snprintf(when, sizeof(when), "structure BSP %ld's part published", p->bsp);
		h3_memory_report(when);
	}
	return TRUE;
}

/* (level_make's, the first part's) the native records' room for the parts
made in play: reserved once, so the array never moves under the workers */
H3_ALIGN static void parts_records_reserve(void)
{
	long capacity = native.count + 16384;

	if (parts.on && native.capacity < capacity)
	{
		struct native_bitmap *grown = realloc(native.records, (size_t)capacity * sizeof(*grown));

		if (grown)
		{
			native.records = grown;
			native.capacity = capacity;
		}
	}
}

H3_ALIGN static void *parts_worker_thread(void *context)
{
	(void)context;
	for (;;)
	{
		long bsp;
		struct h3_part *p;
		struct h3_level_build_result result;
		boolean ok;

		pthread_mutex_lock(&parts_worker.lock);
		if (!parts_worker.queued)
		{
			parts_worker.running = FALSE;
			parts_worker.bsp = NONE;
			pthread_mutex_unlock(&parts_worker.lock);
			return NULL;
		}
		bsp = parts_worker.queue[0];
		memmove(parts_worker.queue, parts_worker.queue + 1, (size_t)(parts_worker.queued - 1) * sizeof(long));
		parts_worker.queued--;
		parts_worker.bsp = bsp;
		pthread_mutex_unlock(&parts_worker.lock);
		p = &parts.part[bsp];
		platform_log("h3 parts: structure BSP %ld: its part made on the worker", bsp);
		/* (as the level's own make, level_make_fitted: a part over the room -
		Tsavo Highway's BSP 2, 57 MB - made again with its instances' light
		averaged, then fewer object kinds, then the BSP's budgets scaled) */
		{
			int attempt;
			long slots = 300;

			fit_vertex_budget = fit_surface_budget = fit_slot_budget = 0;
			fit_shared_vertex_light = FALSE;
			for (attempt = 0; attempt < 10 && !parts_worker.cancel; attempt++)
			{
				memset(&make_part, 0, sizeof(make_part));
				make_part.bsp = bsp;
				make_part.part = p;
				make_part.active = TRUE;
				memset(&result, 0, sizeof(result));
				ok = level_make(direct.maps_directory, direct.name, NULL, parts.room, NULL, &result);
				make_part.active = FALSE;
				if (ok || !result.too_big)
					break;
				part_ranges_free(make_part.ranges, make_part.range_count);
				free(make_part.records);
				make_part.ranges = NULL;
				make_part.records = NULL;
				make_part.range_count = make_part.record_count = 0;
				fit_shared_vertex_light = TRUE;
				if (attempt <= 3)
					fit_slot_budget = slots = slots * 2 / 3;
				if (attempt >= 2 && result.bsp_bytes > 0 && result.surfaces > 0 && result.vertices > 0)
				{
					double scale = 0.85 * (double)parts.room / (double)result.bsp_bytes;

					fit_vertex_budget = (long)(result.vertices * scale);
					fit_surface_budget = (long)(result.surfaces * scale);
				}
				platform_log("h3 parts: structure BSP %ld's part %lu KB over the room's %lu KB: made again (attempt %d: light averaged, %ld object kinds, budgets %ld surfaces)",
					bsp, (unsigned long)result.bsp_bytes / 1024, parts.room / 1024, attempt + 2, fit_slot_budget, fit_surface_budget);
			}
			fit_vertex_budget = fit_surface_budget = fit_slot_budget = 0;
			fit_shared_vertex_light = FALSE;
		}
		/* (a test's: HALO_H3_PART_FAIL=n - that BSP's part refused, the fallback tried) */
		if (ok && getenv("HALO_H3_PART_FAIL") && atol(getenv("HALO_H3_PART_FAIL")) == bsp)
		{
			ok = FALSE;
			snprintf(result.why, sizeof(result.why), "refused for a test (HALO_H3_PART_FAIL)");
		}
		p->ranges = make_part.ranges;
		p->range_count = make_part.range_count;
		p->records = make_part.records;
		p->record_count = make_part.record_count;
		if (!ok)
		{
			snprintf(p->why, sizeof(p->why), "%s", result.why[0] ? result.why : "not made");
			part_ranges_free(p->ranges, p->range_count);
			p->ranges = NULL;
			p->range_count = 0;
			free(p->records);
			p->records = NULL;
			p->record_count = 0;
		}
		platform_log("h3 parts: structure BSP %ld %s on the worker in %.0f ms%s%s", bsp, ok ? "made" : "NOT made",
			(double)result.microseconds / 1e3, ok ? "" : ": ", ok ? "" : p->why);
		__atomic_store_n(&p->state, ok ? PART_MADE : PART_FAILED, __ATOMIC_RELEASE);
	}
}

/* (h3_level_part_request_urgent) the next request goes to the queue's front */
static boolean parts_worker_urgent;

/* (h3_campaign.c) a part asked for - made on the worker if it is not -,
and its state: 0 none, 1 being made, 2 ready, 3 failed */
int h3_level_part_request(long bsp)
{
	struct h3_part *p;
	int state;

	if (!parts.on || bsp < 0 || bsp >= PARTS_MAXIMUM || parts.ce_of_bsp[bsp] == NONE)
	{
		static long logged;

		if (logged++ < 20)
			platform_log("h3 parts: structure BSP %ld asked for: none (parts %d, scenario index %ld)", bsp, (int)parts.on,
				bsp >= 0 && bsp < PARTS_MAXIMUM ? parts.ce_of_bsp[bsp] : -2L);
		return PART_FAILED;
	}
	p = &parts.part[bsp];
	state = __atomic_load_n(&p->state, __ATOMIC_ACQUIRE);
	/* (a part refused only because every window of the virtual file was in use is asked for again once one is free:
	the zone set's own parts are never let go, so the refusal stood for as long as the zone set did) */
	if (state == PART_FAILED && p->window_refused && parts.window_slots &&
		(parts.window_used & ((1UL << parts.window_slots) - 1)) != ((1UL << parts.window_slots) - 1))
	{
		p->window_refused = FALSE;
		p->state = state = PART_NONE;
	}
	if (state == PART_MADE)
	{
		if (!part_publish(p) && !p->publish_later)
		{
			platform_log("h3 parts: structure BSP %ld not published: %s", bsp, p->why);
			p->state = PART_FAILED;
		}
		return p->state;
	}
	if (state != PART_NONE)
		return state;
	/* (h3-camp10: a free window of the virtual file for it; none free: not made - the level made again, as when it did not
	fit) */
	if (parts.window_slots)
	{
		long w;

		for (w = 0; w < parts.window_slots && (parts.window_used & (1UL << w)); w++)
			;
		if (w == parts.window_slots)
		{
			snprintf(p->why, sizeof(p->why), "no window of the virtual file free (%ld in use)", parts.window_slots);
			platform_log("h3 parts: structure BSP %ld asked for: %s", bsp, p->why);
			p->window_refused = TRUE;
			p->state = PART_FAILED;
			return p->state;
		}
		parts.window_used |= 1UL << w;
		p->window_plus1 = (int)w + 1;
	}
	/* (its make begins from the game's atmospheres: what it does not set
	is the level's) */
	p->frame = *h3_frame_level();
	p->state = PART_MAKING;
	pthread_mutex_lock(&parts_worker.lock);
	parts_worker.queue[parts_worker.queued++] = bsp;
	/* (asked for by name - a cinematic's scene, the player at it -: before
	the zone set's others still queued) */
	if (parts_worker_urgent && parts_worker.queued > 1)
	{
		memmove(parts_worker.queue + 1, parts_worker.queue, (size_t)(parts_worker.queued - 1) * sizeof(long));
		parts_worker.queue[0] = bsp;
	}
	if (!parts_worker.running)
	{
		pthread_attr_t attributes;

		/* (the make's stack: its own thread's at the level's load, 16 MB) */
		pthread_attr_init(&attributes);
		pthread_attr_setstacksize(&attributes, 16 * 1024 * 1024);
		parts_worker.running = TRUE;
		if (pthread_create(&parts_worker.thread, &attributes, parts_worker_thread, NULL) != 0)
		{
			parts_worker.running = FALSE;
			parts_worker.queued = 0;
			p->state = PART_FAILED;
			snprintf(p->why, sizeof(p->why), "no worker");
		}
		else
			pthread_detach(parts_worker.thread);
		pthread_attr_destroy(&attributes);
	}
	pthread_mutex_unlock(&parts_worker.lock);
	platform_log("h3 parts: structure BSP %ld asked for: made on the worker", bsp);
	return p->state;
}

/* (h3_level_direct_unload_named, level_make) the worker's part finished
before the level goes */
H3_ALIGN static void parts_worker_join(void)
{
	for (;;)
	{
		boolean running;

		pthread_mutex_lock(&parts_worker.lock);
		parts_worker.queued = 0;
		running = parts_worker.running;
		pthread_mutex_unlock(&parts_worker.lock);
		if (!running)
			return;
		Sleep(5);
	}
}

/* (h3_campaign.c) the scenario's structure BSP index of the map's nth */
long h3_level_part_scenario_index(long bsp)
{
	return parts.on && bsp >= 0 && bsp < PARTS_MAXIMUM ? parts.ce_of_bsp[bsp] : NONE;
}

/* (h3_campaign.c, as the zone set changes) the parts no zone set near the
player needs let go - their ranges out of the virtual file, their memory
freed -, made again if asked for later: a mission's 13 structure BSPs' parts
held at once are some 400 MB. Not the part in, nor the first part (its
image is the level's own range), nor one being made */
void h3_level_parts_trim(unsigned long keep_mask)
{
	long bsp, freed = 0, k, n;
	unsigned long bytes = 0;

	if (!parts.on)
		return;
	/* (the worker's queued makes no BSP of the zone set needs, not begun yet, dropped: they were made one after
	another before the zone set's own - The Covenant's (120) BSP 5 waited 9 s behind BSP 10 of the zone set before) */
	pthread_mutex_lock(&parts_worker.lock);
	for (k = n = 0; k < parts_worker.queued; k++)
	{
		struct h3_part *p;

		bsp = parts_worker.queue[k];
		p = &parts.part[bsp];
		if ((keep_mask & (1UL << bsp)) || bsp == parts.installed || __atomic_load_n(&p->state, __ATOMIC_ACQUIRE) != PART_MAKING)
		{
			parts_worker.queue[n++] = bsp;
			continue;
		}
		if (parts.window_slots && p->window_plus1 > 0)
			parts.window_used &= ~(1UL << (p->window_plus1 - 1));
		p->window_plus1 = 0;
		p->state = PART_NONE;
		platform_log("h3 parts: structure BSP %ld's make dropped before it began: no BSP of the zone set's", bsp);
	}
	parts_worker.queued = n;
	pthread_mutex_unlock(&parts_worker.lock);
	for (bsp = 0; bsp < PARTS_MAXIMUM; bsp++)
	{
		struct h3_part *p = &parts.part[bsp];
		long i, n;
		int state = __atomic_load_n(&p->state, __ATOMIC_ACQUIRE);

		if ((keep_mask & (1UL << bsp)) || bsp == parts.installed || bsp == parts.bsp_of_ce[0] ||
			(state != PART_READY && state != PART_MADE && state != PART_FAILED))
			continue;
		if (state == PART_READY)
		{
			unsigned long first = parts.window_first + parts.window_size * (unsigned long)parts_window_of(bsp), end = first + parts.window_size;

			/* (its ranges: those in its window) */
			pthread_mutex_lock(&direct.lock);
			for (i = n = 0; i < direct.range_count; i++)
			{
				struct direct_range *r = &direct.ranges[i];

				if (r->offset >= first && r->offset < end)
				{
					if (r->kind == _direct_range_memory)
					{
						free(r->memory);
						direct.kept_bytes -= r->size;
						bytes += r->size;
					}
					else if (r->kind == _direct_range_spilled)
					{
						spill_release(r->pack_offset, r->size);
						direct.spilled_bytes -= r->size;
						bytes += r->size;
					}
					continue;
				}
				direct.ranges[n++] = *r;
			}
			direct.range_count = n;
			pthread_mutex_unlock(&direct.lock);
		}
		else
		{
			part_ranges_free(p->ranges, p->range_count);
			p->ranges = NULL;
			p->range_count = 0;
			free(p->records);
			p->records = NULL;
			p->record_count = 0;
		}
		free(p->instances);
		free(p->vertex_entries);
		free(p->index_entries);
		free(p->placed.items);
		/* (its window given back) */
		if (parts.window_slots && p->window_plus1 > 0)
			parts.window_used &= ~(1UL << (p->window_plus1 - 1));
		/* (and its native records' room, for a later part's) */
		if (state == PART_READY && p->record_span > 0 && parts.record_span_count < (long)NUMBEROF(parts.record_spans))
		{
			parts.record_spans[parts.record_span_count].base = p->record_base;
			parts.record_spans[parts.record_span_count].count = p->record_span;
			parts.record_span_count++;
		}
		memset(p, 0, sizeof(*p));
		freed++;
	}
	if (freed)
	{
		platform_log("h3 parts: %ld parts let go (%lu KB of their memory), the zone set's kept (%lx)", freed, bytes / 1024, keep_mask);
		h3_memory_report("parts let go");
	}
}

/* (h3_campaign.c) a part asked for that something waits on now: made before
the zone set's others */
int h3_level_part_request_urgent(long bsp)
{
	int state;

	parts_worker_urgent = TRUE;
	state = h3_level_part_request(bsp);
	parts_worker_urgent = FALSE;
	/* (asked for before and still queued behind others: to the queue's front, the next the worker makes) */
	if (state == PART_MAKING)
	{
		long k;

		pthread_mutex_lock(&parts_worker.lock);
		for (k = 1; k < parts_worker.queued && parts_worker.queue[k] != bsp; k++)
			;
		if (k < parts_worker.queued)
		{
			memmove(parts_worker.queue + 1, parts_worker.queue, (size_t)k * sizeof(long));
			parts_worker.queue[0] = bsp;
			platform_log("h3 parts: structure BSP %ld's make moved to the worker's front (waited on)", bsp);
		}
		pthread_mutex_unlock(&parts_worker.lock);
	}
	return state;
}

/* (h3_campaign.c, before the level is made again: the worker's part let go
unfinished - no attempt more - and its end waited for: two makes at once
share the make's state) */
void h3_level_parts_stop(void)
{
	parts_worker.cancel = 1;
	parts_worker_join();
	parts_worker.cancel = 0;
}

/* (scenario.c's loaded hook, through h3_level_native_bitmaps_warm: a structure BSP of a mission made in parts loaded,
before the objects are connected to it) the items with no floor of it under them left out of the map, and those left
out that have one put back (h3_campaign.c) */
short global_structure_bsp_index_get(void);

void h3_level_parts_loaded(void)
{
	short index = global_structure_bsp_index_get();

	if (!parts.on || !h3_level_direct_loaded() || index < 0 || index >= parts.bsp_count)
		return;
	h3_campaign_park_objects(parts.bsp_of_ce[index]);
}
