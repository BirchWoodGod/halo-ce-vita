/*
STUBBS_TAGS_FUZZ.C

libFuzzer's entry for Stubbs the Zombie's tags (tools/test_host_fuzz.py
builds it, target stubbs_tags): Stubbs mode rewrites a Stubbs map's tags in
Halo's layouts (port/common/modes/stubbs/game/stubbs_mode.c, stubbs_mode_convert_tags)
before the tag validator has looked at them, so it must keep to the tag data
it is given whatever the tags say. The input is the tag data, its tag
header first, linked at Stubbs's tag cache (0x8038B000), in an allocation of
exactly its size.

The game unit is compiled as the 64-bit build compiles it (its long 32 bits:
tools/lp64_rewrite.py), so what it calls here takes int where the source
says long.
*/

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

void stubbs_mode_convert_tags(void *tag_cache, unsigned int tag_data_size);

/* ---------- what stubbs_mode.c calls */

const char *map_pack_menus(void) { return "stubbs"; }
/* (the unit definitions the engine and possession note as the tags are
rewritten: nothing to note here) */
void stubbs_engine_note_unit_definition(void) {}
void stubbs_possession_note_unit_definition(void) {}
void stubbs_player_note_unit_definition(void) {}
void stubbs_engine_tags_new_map(void) {}
void stubbs_possession_tags_new_map(void) {}
void stubbs_player_tags_new_map(void) {}
/* (its hooks in the map code, map_kind.c: never registered here) */
void map_kind_mode_register(const void *mode) { (void)mode; }
unsigned char shadowrun_mode_active(void) { return 0; }
unsigned long shadowrun_mode_tag_cache_offset(void) { return 0; }
int _stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
void *csmemcpy(void *d, const void *s, unsigned int n) { return memcpy(d, s, n); }
void *csmemmove(void *d, const void *s, unsigned int n) { return memmove(d, s, n); }
void *csmemset(void *d, int c, unsigned int n) { return memset(d, c, n); }
/* (a negative size is a sum that wrapped: the game's allocator would take it
as some 4 GB) */
void *system_calloc(int count, int size)
{
	if (count < 0 || size < 0)
		abort();
	return calloc((size_t)count, (size_t)size);
}
void system_free(void *p) { free(p); }
void error(short priority, const char *format, ...) { (void)priority; (void)format; }
void platform_log(const char *format, ...) { (void)format; }
/* (the Asia release's check reads the data folder's ui.map: none here) */
FILE *halo_linux_fopen(const char *path, const char *mode) { (void)path; (void)mode; return NULL; }
int halo_linux_vsnprintf(char *buffer, size_t count, const char *format, va_list arguments)
{
	return vsnprintf(buffer, count, format, arguments);
}
void xbox_address_out_of_range(const void *pointer) { (void)pointer; abort(); }
/* (sound_classes.c's: a name for every class, some of them empty) */
const char *sound_class_names[64] = {
	"projectile_impact", "", "projectile_detonation", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "",
	"", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "",
	"", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", ""
};
unsigned int D3D__RenderState[256];

/* (the Xbox's render-state inlines its headers declare: never called) */
#define NEVER(name) void name(void) { abort(); }
NEVER(D3DDevice_SetRenderState_BackFillMode) NEVER(D3DDevice_SetRenderState_CullMode)
NEVER(D3DDevice_SetRenderState_Deferred) NEVER(D3DDevice_SetRenderState_DoNotCullUncompressed)
NEVER(D3DDevice_SetRenderState_Dxt1NoiseEnable) NEVER(D3DDevice_SetRenderState_EdgeAntiAlias)
NEVER(D3DDevice_SetRenderState_FillMode) NEVER(D3DDevice_SetRenderState_FogColor)
NEVER(D3DDevice_SetRenderState_FrontFace) NEVER(D3DDevice_SetRenderState_LineWidth)
NEVER(D3DDevice_SetRenderState_LogicOp) NEVER(D3DDevice_SetRenderState_MultiSampleAntiAlias)
NEVER(D3DDevice_SetRenderState_MultiSampleMask) NEVER(D3DDevice_SetRenderState_MultiSampleType)
NEVER(D3DDevice_SetRenderState_NormalizeNormals) NEVER(D3DDevice_SetRenderState_OcclusionCullEnable)
NEVER(D3DDevice_SetRenderState_PSTextureModes) NEVER(D3DDevice_SetRenderState_RopZCmpAlwaysRead)
NEVER(D3DDevice_SetRenderState_RopZRead) NEVER(D3DDevice_SetRenderState_ShadowFunc)
NEVER(D3DDevice_SetRenderState_Simple) NEVER(D3DDevice_SetRenderState_StencilCullEnable)
NEVER(D3DDevice_SetRenderState_StencilEnable) NEVER(D3DDevice_SetRenderState_StencilFail)
NEVER(D3DDevice_SetRenderState_TextureFactor) NEVER(D3DDevice_SetRenderState_TwoSidedLighting)
NEVER(D3DDevice_SetRenderState_VertexBlend) NEVER(D3DDevice_SetRenderState_YuvEnable)
NEVER(D3DDevice_SetRenderState_ZBias) NEVER(D3DDevice_SetRenderState_ZEnable)

/* the tags' address (Stubbs's tag cache) as a pointer into tags, NULL past them */
static unsigned char *tags_at(unsigned char *tags, size_t size, uint32_t address, size_t length)
{
	uint32_t offset = address - 0x8038B000U;

	if (address < 0x8038B000U || offset > size || length > size - offset)
		return NULL;
	return tags + offset;
}

/* a tag's data at address: in the tags and clear of their header (0x24
bytes) and of the index (index bytes at index_offset), as the conversion
reads it; NULL otherwise */
static unsigned char *tag_data_at(unsigned char *tags, size_t size, uint32_t address, size_t length,
	size_t index_offset, size_t index)
{
	unsigned char *data = tags_at(tags, size, address, length);
	size_t offset = (size_t)(address - 0x8038B000U);

	if (!data || offset < 0x24 || (offset < index_offset + index && offset + length > index_offset))
		return NULL;
	return data;
}

/* an animation that shares another's frame data and has a data size left
must have its owner's data: one with a size and no data refuses the whole
map (tag_validate.c), where the game plays no data. Here nothing is read
from a file, so no share finds data and every such size must be 0. (Tags
that overlap the header or the index are not converted: the conversion
would be rewriting the index it reads) */
static void check_shared_animations(unsigned char *tags, size_t size)
{
	uint32_t instances, count, index;
	size_t index_offset;

	memcpy(&instances, tags, 4);
	memcpy(&count, tags + 0x0C, 4);
	if (count > 0xFFFF || !tags_at(tags, size, instances, (size_t)count * 0x20))
		return;
	index_offset = (size_t)(instances - 0x8038B000U);
	for (index = 0; index < count; index++)
	{
		unsigned char *instance = tags_at(tags, size, instances, (size_t)count * 0x20) + index * 0x20;
		unsigned char *graph, *animations;
		uint32_t group, address, animation_count, animations_address, animation_index;

		memcpy(&group, instance, 4);
		memcpy(&address, instance + 0x14, 4);
		if (group != 0x616E7472U ||
			!(graph = tag_data_at(tags, size, address, 0x80, index_offset, (size_t)count * 0x20)))
		{
			continue;
		}
		memcpy(&animation_count, graph + 0x74, 4);
		memcpy(&animations_address, graph + 0x78, 4);
		if (!animation_count || animation_count > 0x1000 ||
			!(animations = tag_data_at(tags, size, animations_address, (size_t)animation_count * 0xB4,
				index_offset, (size_t)count * 0x20)))
		{
			continue;
		}
		for (animation_index = 0; animation_index < animation_count; animation_index++)
		{
			unsigned char *animation = animations + animation_index * 0xB4;
			int16_t shared_index;
			int32_t data_size;
			uint32_t data_address;

			memcpy(&shared_index, animation + 0x68, 2);
			memcpy(&data_size, animation + 0xA0, 4);
			memcpy(&data_address, animation + 0xAC, 4);
			if (shared_index != -1 && data_size > 0 && !data_address)
				abort();
		}
	}
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	unsigned char *tags;

	if (size < 0x28 || size > 0x100000)
		return 0;
	tags = malloc(size);
	if (!tags)
		return 0;
	memcpy(tags, data, size);
	stubbs_mode_convert_tags(tags, (unsigned int)size);
	check_shared_animations(tags, size);
	free(tags);
	return 0;
}
