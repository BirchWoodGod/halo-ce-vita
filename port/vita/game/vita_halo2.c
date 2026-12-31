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
#include "h2_level.h"
#include "h3_level.h"

#include <stddef.h>
#include <stdint.h>

/* ---------- this build's versions of a compiled level's makers, for the
look ahead after an update (host/vita_made_levels.c): Halo 3's BSP, bitmaps,
light and tags, then Halo 2's make and its folder's format */

void vita_made_level_versions(unsigned long *versions)
{
	versions[0] = H3_LEVEL_BSP_VERSION;
	versions[1] = H3_LEVEL_BITMAPS_VERSION;
	versions[2] = H3_LEVEL_LIGHT_VERSION;
	versions[3] = H3_LEVEL_MAKE_VERSION;
	versions[4] = H2_MAKE_VERSION;
	versions[5] = H2_VITA_MAPS_FORMAT;
}

/* ---------- the desktop's launcher: one title a run on the Vita. (Its
launcher_restart_to_setup is the Vita's own, host/vita_setup.c: the program
started again on CHOOSE A GAME.) */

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

/* ---------- the desktop renderer's questions (d3d8_gl.c)

(the modern lighting's renderer: the Vita's is its own, not bgfx) */
int halo_ml_renderer_bgfx(void)
{
	return 0;
}

/* (the draw labels) */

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

/* (vita_host.h's; this file keeps to the engine's headers) */
struct vita_test_pad_hold
{
	float sticks[4];
	int buttons;
	int reads;
};
extern struct vita_test_pad_hold vita_test_pad_hold;

void test_input_hold_pad(float lx, float ly, float rx, float ry, int trigger, int reads)
{
	/* (the first player's pad, read by vita_input.c: the probes' "gp hold" and "@aim pad" press on the Vita too) */
	vita_test_pad_hold.sticks[0] = lx;
	vita_test_pad_hold.sticks[1] = ly;
	vita_test_pad_hold.sticks[2] = rx;
	vita_test_pad_hold.sticks[3] = ry;
	vita_test_pad_hold.buttons = trigger;
	vita_test_pad_hold.reads = reads;
}

/* (the Halo 3 probe's "gp shot": the desktop renderer's; a Vita test takes its shots through env.txt's HALO_SHOT_AT) */
void halo_test_screenshot(void)
{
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

int mpbots_player_is_bot(long player_index)
{
	(void)player_index;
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

/* (h3_grenades.c's live grenades in a checkpoint's spare room: none kept, a restored game has none in the air) */
void *mcc_checkpoint_script_storage(void *image, unsigned long used, unsigned long capacity, unsigned long bytes)
{
	(void)image;
	(void)used;
	(void)capacity;
	(void)bytes;
	return NULL;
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

/* ---------- the Halo 3 units' parts that are the desktop's alone */

/* (h3_menu.c's: the desktop renderer's blur behind Halo 3's pause screen's panels; none here, the panels are drawn
without it) */
void (*halo_screen_blur_pass)(float x0, float y0, float x1, float y1, int passes);

#ifdef HALO_VITA_NO_H3_HUD
/* (h3_hud.c is the game's own on the Vita unless the build says otherwise) */
boolean h3_hud1_weapon_has_scope(long weapon_index)
{
	(void)weapon_index;
	return FALSE;
}

/* (the scoreboard panel draws at the HUD's fade as it is) */
float h3_hud_fade_set(float fade)
{
	return fade;
}
#endif

#endif
