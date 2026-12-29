/*
CE_MOVED_MAPS.INC

Included at the end of ce_bsp.c; called through the macros of ce_map_checks.h
on lines ce_bsp.c and ce_map_checks.c already had.

HALO_CONSOLE_CE_MOVED_TAG_CACHE: a console that moves a Custom Edition map's
tags into the Xbox tag cache as it reads them (ce_map_checks.h): the map's
check has the port move the tags and each structure BSP, where they are, once
they are hashed.

HALO_CE_MCC_MAPS: an MCC Halo CE map (cache version 13) keeps a structure
BSP's uncompressed vertices out of the BSP, in a block of the file of their
own: the BSP's header gives the block's bytes and its place in the file where
an Xbox one counts its vertex buffers and Custom Edition's has zeroes, and
each material's vertex buffers give their offsets in the block (its
uncompressed vertex data is empty). The block is bounds-checked with the map,
read as the BSP loads (ce_bsp_vertex_block_begin, cache_files.c) and let go
once the vertices are compressed (ce_bsp_loaded). It is not among what the
map's check hashes: a block changed since is compressed as it is read, within
the bounds checked here.
*/

#ifdef HALO_CONSOLE_CE_MOVED_TAG_CACHE

extern int platform_ce_alias;

/* a map's tags, read to the tag cache and hashed (ce_map_checks.c): moved
there. FALSE: refused */
boolean ce_map_tags_moved(
	void *tags,
	unsigned long size)
{
	if (!platform_ce_alias || !platform_ce_tags_read(tags, size))
		return ce_refuse("its tags could not be moved to the tag cache");
	return TRUE;
}

/* structure BSP index of a map, read to where it loads and hashed
(ce_map_checks.c): moved there, and an MCC map's block of vertices within the
file. FALSE: refused */
boolean ce_map_bsp_moved(
	struct ce_image const *bsp,
	unsigned long file_size,
	long index)
{
	if (!platform_ce_bsp_read(bsp->data, bsp->size, bsp->base))
		return ce_refuse("structure BSP %ld could not be moved to the tag cache", index);
#ifdef HALO_CE_MCC_MAPS
	{
		unsigned long words[3];

		memcpy(words, bsp->data, sizeof(words));
		if (words[1] && !ce_range_within(words[2], words[1], file_size))
		{
			return ce_refuse("structure BSP %ld's vertices (%lu bytes at %lu) are not in the file", index, words[1],
				words[2]);
		}
	}
#else
	(void)file_size;
#endif
	return TRUE;
}

#endif

#ifdef HALO_CE_MCC_MAPS

void *xbox_heap_try_allocate(size_t size);
void xbox_heap_free(void *pointer);

/* the loading BSP's block of vertices, and the material whose vertices are
being found in it */
static byte *ce_bsp_vertex_block;
static unsigned long ce_bsp_vertex_block_size;
static struct structure_material const *ce_bsp_mcc_material;

/* the vertices of a material of an MCC map's BSP being checked (ce_bsp_check),
in its block of block_size bytes: *data_size what its counts need. FALSE:
refused */
boolean ce_bsp_mcc_material_check(
	unsigned long block_size,
	void const *material_pointer,
	unsigned long *data_size)
{
	struct structure_material const *material = material_pointer;
	unsigned long bytes = (unsigned long)material->vertices.count * ENVIRONMENT_VERTEX_UNCOMPRESSED_SIZE;
	unsigned long lightmap_bytes = (unsigned long)material->lightmap_vertices.count * LIGHTMAP_VERTEX_UNCOMPRESSED_SIZE;

	if (!ce_range_within((unsigned long)material->vertices.offset, bytes, block_size) || (lightmap_bytes &&
		!ce_range_within((unsigned long)material->lightmap_vertices.offset, lightmap_bytes, block_size)))
	{
		return ce_refuse("a structure BSP's material's vertices (at %lu and %lu) are not in its %lu bytes of vertices",
			(unsigned long)material->vertices.offset, (unsigned long)material->lightmap_vertices.offset, block_size);
	}
	*data_size = bytes + lightmap_bytes;
	return TRUE;
}

/* a material of the loading BSP (ce_bsp_loaded): whether its vertices are in
the BSP's block (an MCC map's) */
boolean ce_bsp_mcc_material_loaded(
	void const *material)
{
	ce_bsp_mcc_material = ce_bsp_vertex_block ? material : NULL;
	return ce_bsp_mcc_material != NULL;
}

/* that material's vertices in the block (in place of ce_loaded_bsp_pointer:
the address is not read), or NULL if they are not all in it */
void *ce_bsp_mcc_vertices(
	unsigned long address,
	unsigned long size)
{
	struct structure_material const *material = ce_bsp_mcc_material;
	unsigned long lightmap_bytes = (unsigned long)material->lightmap_vertices.count * LIGHTMAP_VERTEX_UNCOMPRESSED_SIZE;

	(void)address;
	if (size < lightmap_bytes || !ce_range_within((unsigned long)material->vertices.offset, size - lightmap_bytes,
		ce_bsp_vertex_block_size) || (lightmap_bytes && !ce_range_within(
		(unsigned long)material->lightmap_vertices.offset, lightmap_bytes, ce_bsp_vertex_block_size)))
	{
		ce_bsp_mcc_material = NULL;
		return NULL;
	}
	return ce_bsp_vertex_block + material->vertices.offset;
}

/* its lightmap vertices: where its vertex buffer says in the block, or (a
Custom Edition map's) after its other vertices */
byte *ce_bsp_mcc_lightmap_vertices(
	byte *after)
{
	return ce_bsp_mcc_material ? ce_bsp_vertex_block + ce_bsp_mcc_material->lightmap_vertices.offset : after;
}

/* the block let go */
void ce_bsp_vertex_block_end(
	void)
{
	if (ce_bsp_vertex_block)
		xbox_heap_free(ce_bsp_vertex_block);
	ce_bsp_vertex_block = NULL;
	ce_bsp_vertex_block_size = 0;
	ce_bsp_mcc_material = NULL;
}

/* a BSP just read, at its header (cache_files.c): if it is an MCC map's,
memory for its block of vertices (*block, *size bytes, which the caller reads
from *offset of the file), and its header made Custom Edition's (no vertex
buffers to register); *block NULL if it has none. FALSE: no memory (asked of
the heap without the halt a console's full heap is: xbox_heap.c) */
boolean ce_bsp_vertex_block_begin(
	void *header,
	unsigned long *offset,
	unsigned long *size,
	void **block)
{
	unsigned long words[3];

	ce_bsp_vertex_block_end();
	memcpy(words, header, sizeof(words));
	*block = NULL;
	*size = words[1];
	*offset = words[2];
	if (!words[1])
		return TRUE;
	ce_bsp_vertex_block = xbox_heap_try_allocate(words[1]);
	if (!ce_bsp_vertex_block)
		return FALSE;
	ce_bsp_vertex_block_size = words[1];
	words[1] = words[2] = 0;
	memcpy(header, words, sizeof(words));
	*block = ce_bsp_vertex_block;
	return TRUE;
}

#endif
