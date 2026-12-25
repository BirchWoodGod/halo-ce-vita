/*
VITA_HALO2.C

What the game's Halo 2 and Halo 3 modes (HALO_HALO2, configure.py
--vita-halo2) ask for that the Vita's build has no unit for: the desktop's
launcher, Steam and MCC readers, Halo PC's map readers and Opus (none of
them on the Vita: each answers "none"), the desktop renderer's debug
labels, the keyboard's prompts, the Halo 3 units' desktop-only parts, and
two functions the modes' Vita code took from Halo CE Vita's renderer.
*/

#ifdef HALO_HALO2

#include "cseries.h"
#include "rasterizer/rasterizer.h"
#include "halo_port_features.h"

#include <stddef.h>
#include <stdint.h>

/* ---------- the desktop's launcher: one title a run on the Vita */

int launcher_restart_to_setup(void)
{
	return 0;
}

int launcher_switch_title(const char *mode, const char *link, const char *address)
{
	(void)mode;
	(void)link;
	(void)address;
	return 0;
}

int launcher_title_switched(void)
{
	return 0;
}

void launcher_title_return(void)
{
}

/* ---------- Steam's MCC install: none */

int steam_workshop_mcc_install(int which, char *path, unsigned long size)
{
	(void)which;
	if (size)
		path[0] = 0;
	return 0;
}

int steam_workshop_mcc_folder(const char *relative, char *path, unsigned long size)
{
	(void)relative;
	if (size)
		path[0] = 0;
	return 0;
}

/* ---------- the keyboard: none */

int halo_keyboard_action_bound(int action)
{
	(void)action;
	return 0;
}

int halo_keyboard_prompts_player(int local_player_index)
{
	(void)local_player_index;
	return 0;
}

/* ---------- the desktop renderer's draw labels (d3d8_gl.c) */

void xgpu_draw_label(char const *pass, void const *shader)
{
	(void)pass;
	(void)shader;
}

void xgpu_draw_label_model(long model_index, void const *lighting, unsigned long flags, int first_person)
{
	(void)model_index;
	(void)lighting;
	(void)flags;
	(void)first_person;
}

/* ---------- Halo CE Vita's renderer, as the modes' Vita code knew it */

/* several quads of one texture (the HUD's stroke text): Halo CE Vita drew
them in one draw; here each is the game's own quad */
void rasterizer_psuedo_dynamic_screen_quads_draw(
	struct rasterizer_dynamic_screen_geometry_parameters *parameters,
	struct dynamic_screen_vertex *vertices,
	long count)
{
	long index;

	for (index = 0; index < count; index++)
		rasterizer_psuedo_dynamic_screen_quad_draw(parameters, vertices + index * 4);
}

/* the texture decoder's backlog while a level's loading picture is up: this
renderer's is not counted yet (nothing waits for it) */
void vita_texture_settle_counts(unsigned long counts[6])
{
	int index;

	for (index = 0; index < 6; index++)
		counts[index] = 0;
}

void vita_texture_settling(int on)
{
	(void)on;
}

/* ---------- test input (the desktop's harness) */

void test_input_hold_pad(float lx, float ly, float rx, float ry, int trigger, int reads)
{
	(void)lx;
	(void)ly;
	(void)rx;
	(void)ry;
	(void)trigger;
	(void)reads;
}

/* ---------- Jolt's clock (no Jolt on the Vita) */

unsigned long long vita_host_time_us(void);

unsigned int physics_jolt_clock_us(void)
{
	return (unsigned int)vita_host_time_us();
}

/* ---------- the bots, where the build has none */

#if !HALO_MPBOTS
int mpbots_machine_is_bot(long machine_index)
{
	(void)machine_index;
	return 0;
}
#endif

/* ---------- Halo PC's and MCC's Halo 1 maps (the modes' kit of Halo 1
effects is made from the Xbox's bloodgulch.map on the Vita) */

struct ce_map_tags;
int ce_map_tags_read(char const *path, char const *map_name, struct ce_map_tags *tags)
{
	(void)path;
	(void)map_name;
	(void)tags;
	return 0;
}

void ce_map_tags_free(struct ce_map_tags *tags)
{
	(void)tags;
}

int ce_vorbis_decode(const unsigned char *data, int size, int *channels, int *sample_rate, short **samples)
{
	(void)data;
	(void)size;
	(void)channels;
	(void)sample_rate;
	(void)samples;
	return 0;
}

#if !defined(HALO_MCC) || !HALO_MCC
struct mcc_cache_source;
struct mcc_cache_report;

char const *mcc_cache_other_game(void const *header, size_t header_bytes)
{
	(void)header;
	(void)header_bytes;
	return NULL;
}

/* (any status but 0, MCC_CACHE_OK) */
int mcc_cache_load(struct mcc_cache_source const *source, void *tag_data, size_t capacity, struct mcc_cache_report *report)
{
	(void)source;
	(void)tag_data;
	(void)capacity;
	(void)report;
	return 1;
}

char const *mcc_cache_status_string(int status)
{
	(void)status;
	return "no MCC maps in this build";
}
#endif

struct tag_schema_layout;
boolean tag_validate_other_tags_layout(
	struct tag_schema_layout const *layout,
	void *tag_header,
	long tag_data_size,
	long file_length,
	char const *map_name)
{
	(void)layout;
	(void)tag_header;
	(void)tag_data_size;
	(void)file_length;
	(void)map_name;
	return FALSE;
}

/* ---------- Opus (MCC's voices): none */

int opus_decoder_get_size(int channels)
{
	(void)channels;
	return 0x7FFFFFFF;
}

int opus_decoder_init(void *decoder, int rate, int channels)
{
	(void)decoder;
	(void)rate;
	(void)channels;
	return -1;
}

int opus_decode(void *decoder, const unsigned char *data, int length, short *pcm, int frame_size, int decode_fec)
{
	(void)decoder;
	(void)data;
	(void)length;
	(void)pcm;
	(void)frame_size;
	(void)decode_fec;
	return -1;
}

/* ---------- the Halo 3 units' parts that are the desktop's alone
(h3_gameplay.c, h3_spec_vehicles.c, h3_hud.c: built to nothing on the Vita) */

struct damage_data;

void h3_gameplay_camo_ding(long unit_index, int kind)
{
	(void)unit_index;
	(void)kind;
}

short h3_gameplay_reload_ticks(long weapon_index, short magazine_index, short ticks)
{
	(void)weapon_index;
	(void)magazine_index;
	return ticks;
}

void h3_gameplay_reload_update(long weapon_index, short magazine_index)
{
	(void)weapon_index;
	(void)magazine_index;
}

boolean h3_spec_turret_rider_hit(struct damage_data *damage, long vehicle_index)
{
	(void)damage;
	(void)vehicle_index;
	return FALSE;
}

#ifdef HALO_VITA_NO_H3_HUD
/* (h3_hud.c is the game's own on the Vita unless the build says otherwise) */
boolean h3_hud1_weapon_has_scope(long weapon_index)
{
	(void)weapon_index;
	return FALSE;
}
#endif

#endif
