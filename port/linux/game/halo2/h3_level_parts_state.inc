/* h3_level_parts.inc: a Halo 3 mission made in parts, included
by h3_level.c after the water's section.

A mission's structure BSPs change in play - its zone sets load the next ones
as the player walks on. Before, the level was made for one structure BSP and,
as the player walked into another, the whole level was made again on that one
(some 5-9 s, every object, squad and actor made again from the scenario).
Now a campaign level is made in parts, the way the engine switches Halo 2's
and Halo CE's structure BSPs (scenario_switch_structure_bsp):

- the level's own tags - the kit, the scenario, the Halo 3 weapons, vehicles
  and characters of the whole mission (h3_sandbox.c: every squad's, not the
  first BSP's alone), the Spartan's graph - are made once, first in the tag
  table and in the tag data;
- each structure BSP is a part: its structure BSP and, after it in the same
  image, its own tags - the sbsp, its lightmap's bitmap, its shaders and
  bitmaps, its instanced geometry's collision models, models and objects, its
  sky and grass - their indices in the room the table keeps for a part
  (parts.tag_base, parts.tag_room), their models' buffers in the room the
  vertex and index tables keep (parts.table_base, parts.table_room);
- the scenario lists every structure BSP of the map; a part's image is the
  range of the virtual file its entry names, read by the engine's own BSP load
  to the BSP's base address (cache_files.c), and put in as it loads
  (h3_level_structure_bsp_entered: its tags' instances and buffers, the
  scenario's sky and grass, its water and atmospheres); its objects are made
  at the next tick and deleted as it is left (h3_level_structure_bsp_leaving),
  with the texture cache flushed first: its bitmaps lie in the image;
- nothing else is touched: the objects, the squads and actors, the scripts
  and the player go on as the engine's BSP switch keeps them.
HALO_H3_BSP_SWITCH=0: one structure BSP, made again on the next (as before). */

/* (objects_write's modes: all of it, as one level's; the level's vertex and
index buffer tables alone, with the parts' room; a part's objects, its
placements kept - part_placements -, not the scenario's) */
enum
{
	OBJECTS_ALL,
	OBJECTS_TABLES,
	OBJECTS_PART
};

struct part_placement
{
	long tag_index;
	unsigned long group;            /* 'scen', 'lifi', 'mach' */
	float position[3];
	float angles[3];
};

struct part_placements
{
	struct part_placement *items;
	long count, capacity;
};

/* (part_tags_write_a, _b) what a part's tags are written with */
struct tag_layout;
struct part_writer
{
	struct build *build;
	struct tag_layout *layout;
	struct region *ti;              /* the tag table's region (its instances, the scenario) */
	struct region *pt;              /* the part's tags' region */
	boolean parts;                  /* the level is made in parts */
	unsigned long instances, header, scenario_root;
	long sky_index, dobc_first;
	long soso_count, shader_first, bitmap_first, lightmap_index;
	short const *soso_shader;
	unsigned long lightmap_file_offset;
	struct part_placements *placed;
};

/* (the frame pass's level the make writes: the live one, or a part's being made) */
static struct h3_frame_level *make_frame;

/* (the game's water, as the part in has it: h3_level_water; the make writes h3_waters) */
static struct h3_level_water h3_waters_live[H3_MAXIMUM_WATERS];
static long h3_water_count_live;

/* (each zone set's BSPs: level_clusters_read) */
static unsigned long level_zone_masks[64];
static long level_zone_mask_count;

enum
{
	PART_NONE = 0,
	PART_MAKING,
	PART_READY,
	PART_FAILED,
	PART_MADE,                      /* made on the worker, not yet published (part_publish) */
	PARTS_MAXIMUM = 32
	/* (the parts' images and ranges: each its own window of the virtual
	file, past the level's own ranges - parts.window_first) */
};

struct h3_part
{
	int state;
	long bsp;                       /* the map's nth structure BSP */
	unsigned long file_offset, size;    /* its image in the virtual file */
	long tag_count;                 /* its tags, from parts.tag_base */
	unsigned char *instances;       /* their instance entries, XBOX_TAG_INSTANCE_SIZE each (parts.tag_room of them) */
	unsigned char *vertex_entries, *index_entries;  /* (12 each, parts.table_room of them) as written: not registered */
	struct part_placements placed;
	long sky_index;                 /* (absolute tag indices; NONE) */
	long dobc_first, dobc_count;
	struct h3_frame_level frame;
	struct h3_level_water waters[H3_MAXIMUM_WATERS];
	long water_count;
	unsigned long long made_us;
	int window_plus1;               /* (h3-camp10: its window slot + 1 of the virtual file, 0 none - parts_window_of) */
	boolean window_refused;         /* (failed only for want of a free window: asked for again once one is free) */
	char why[H3_LEVEL_WHY_SIZE];
	/* (a part made in play: its virtual file's ranges and native bitmaps'
	records until published - part_publish) */
	struct direct_range *ranges;
	long range_count;
	struct native_bitmap *records;
	long record_count;
	/* (published: where its records are in the level's, given back to parts.record_spans when it is let go) */
	long record_base, record_span;
	boolean publish_later;          /* (its records' room is a let-go part's, not free yet: published on a later ask) */
};

static struct
{
	boolean on;                     /* this level is made in parts */
	long bsp_count;                 /* the map's structure BSPs */
	long ce_of_bsp[PARTS_MAXIMUM];  /* the scenario's structure BSP index of the map's nth (0: the first made) */
	long bsp_of_ce[PARTS_MAXIMUM];
	long tag_base, tag_room;
	long kit_count;                 /* (the level's first tags: the kit's) */
	unsigned long global_size;      /* the level's own tag data (a part's image after it) */
	unsigned char *placeholders;    /* (the room's instance entries before a part's: tag_room of them) */
	unsigned long window_first;     /* (the virtual file's offset of the parts' first window) */
	unsigned long window_size;      /* (each window's bytes) */
	long window_slots;              /* (h3-camp10: the windows, shared by the parts made at a time; 0: one a BSP, as before) */
	unsigned long window_used;      /* (the slots in use, a bit each) */
	unsigned long tags_link;        /* the tag data's address */
	unsigned long instances;        /* the instance table (offset in the tag data) */
	unsigned long empty_name;       /* (a placeholder's name: "") */
	unsigned long vertex_table, index_table;    /* (offsets in the tag data) */
	long table_base, table_room;
	unsigned long image_link;       /* a part's image's address (the BSP's base address) */
	unsigned long room;             /* the most bytes an image may have there */
	unsigned long scenario_root, skies, dobc_palette, bsps;    /* (offsets in the tag data) */
	long installed;                 /* the map's BSP whose part is in, NONE */
	boolean objects_pending;
	boolean left_since;             /* (a part left since the last put in: a switch, not a revert) */
	long objects_made;
	long put_ins;                   /* (parts put in since the level's make: its first part's is not one) */
	struct h3_part part[PARTS_MAXIMUM];
	/* (the native records of parts let go: room for the next parts' - the records' array never grows in play) */
	struct { long base, count; } record_spans[64];
	long record_span_count;
} parts = { FALSE, 0 };


/* (level_make on the parts' worker) the part being made: its BSP, its
virtual file's ranges and native records as they are made */
struct direct_range;
struct native_bitmap;
static struct
{
	boolean active;
	long bsp;
	struct h3_part *part;
	struct direct_range *ranges;
	long range_count, range_capacity;
	struct native_bitmap *records;
	long record_count, record_capacity;
} make_part;

/* (debug: a part's state overwritten - found where) */
#define PARTS_CHECK(where) do { if (make_part.active && (make_part.part->state < 0 || make_part.part->state > 4)) \
	platform_log("h3 parts: CHECK %s: the part's state %d", where, make_part.part->state); \
	if (make_part.active && getenv("HALO_H3_PARTS_DEBUG")) platform_log("h3 parts: debug: BSP %ld's make: %s done", make_part.bsp, where); } while (0)

/* (h3-camp10) the window of the virtual file a part's image is in: its slot when the windows are shared, else its own index */
static long parts_window_of(long bsp)
{
	if (!parts.window_slots)
		return bsp;
	if (bsp < 0 || bsp >= PARTS_MAXIMUM || parts.part[bsp].window_plus1 <= 0)
		return 0;
	return parts.part[bsp].window_plus1 - 1;
}
