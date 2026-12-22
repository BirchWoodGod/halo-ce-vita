/*
H3_LOADING_UI.INC (h3_menu.c)

Halo 3's loading screen for a Halo 3 level (h3_level.h), in place of Halo CE's
while the level is made and loaded: black, the level's own picture
(maps\images\m_NAME.blf for a multiplayer map, c_NNN.blf for a mission), its
name and description from maps\info\NAME.mapinfo, and the load's progress as
the lobby writes it ("Loading... 40%"), in Halo 3's fonts. Everything drawn is
read from the player's own files when the load begins and let go when the
level is in; with none of it there the screen is black with the progress line.

HALO_H3_LOADING=0: Halo CE's loading screen, as before.
*/

enum
{
	/* (the picture's width on the 1152 x 640 frame; its top, the words' left) */
	H3LU_PICTURE_WIDTH = 600,
	H3LU_PICTURE_TOP = 150,
	/* (the screen fades in over this, from the black the lobby left) */
	H3LU_FADE_MS = 400,
};

static struct
{
	boolean active;
	char name[64];
	struct h3m_picture picture;
	struct bitmap_data *white;
	wchar_t title[48], description[128];
	unsigned long began;
	float progress;
} h3lu;

static void h3lu_texture_free(struct bitmap_data **bitmap)
{
	if (*bitmap)
	{
		if ((*bitmap)->hardware_format)
			rasterizer_bitmap_delete(*bitmap);
		free(*bitmap);
		*bitmap = NULL;
	}
}

static void h3lu_let_go(void)
{
	h3lu_texture_free(&h3lu.picture.bitmap);
	h3lu_texture_free(&h3lu.white);
	memset(&h3lu.picture, 0, sizeof(h3lu.picture));
}

/* the level's picture's name: m_NAME for a multiplayer map, c_NNN (its number) for a mission */
static void h3lu_picture_name(char const *level, char *out, size_t size)
{
	size_t k;

	for (k = 0; level[k] >= '0' && level[k] <= '9'; k++)
		;
	if (k > 0 && level[k] == '_')
		snprintf(out, size, "c_%.*s", (int)k, level);
	else
		snprintf(out, size, "m_%s", level);
}

boolean h3_loading_level_begin(char const *name)
{
	char picture[64];
	char const *setting = getenv("HALO_H3_LOADING");

	if (h3lu.active)
		return TRUE;
	if ((setting && !atoi(setting)) || !name || !name[0] || !strcasecmp(name, "mainmenu") || !strcasecmp(name, "shared") ||
		!strcasecmp(name, "campaign"))
	{
		return FALSE;
	}
	memset(&h3lu, 0, sizeof(h3lu));
	snprintf(h3lu.name, sizeof(h3lu.name), "%s", name);
	h3lu_picture_name(name, picture, sizeof(picture));
	picture_load(&h3lu.picture, picture);
	{
		unsigned char pixels[4 * 4 * 4];

		memset(pixels, 255, sizeof(pixels));
		h3lu.white = texture_new(4, 4, pixels);
	}
	mapinfo_read(name, h3lu.title, (long)NUMBEROF(h3lu.title), h3lu.description, (long)NUMBEROF(h3lu.description));
	h3lu.active = TRUE;
	h3lu.began = system_milliseconds();
	platform_log("h3 loading: %s: the screen up (picture %s%s)", name, picture, h3lu.picture.bitmap ? "" : ": not read");
	return TRUE;
}

boolean h3_loading_active(void)
{
	return h3lu.active;
}

void h3_loading_draw(float progress)
{
	float width = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	float height = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	float fade, white[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, black[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
	float ink[4] = { 1.0f, 0.80f, 0.86f, 0.94f }, dim[4] = { 0.85f, 0.62f, 0.70f, 0.80f };
	float const nowhere[2] = { 0.0f, 0.0f };
	unsigned long since;
	short bounds[4];
	wchar_t line[64];
	char ascii[32];
	float picture_bottom = (float)H3LU_PICTURE_TOP;

	if (!h3lu.active || width < 16.0f || height < 16.0f)
		return;
	if (progress > h3lu.progress)
		h3lu.progress = progress > 1.0f ? 1.0f : progress;
	since = system_milliseconds() - h3lu.began;
	fade = since >= H3LU_FADE_MS ? 1.0f : (float)since / (float)H3LU_FADE_MS;
	/* (the frame on the view, as the menus place it) */
	h3m_scale = width / (float)H3M_FRAME_WIDTH < height / (float)H3M_FRAME_HEIGHT ? width / (float)H3M_FRAME_WIDTH : height / (float)H3M_FRAME_HEIGHT;
	h3m_scale_y = h3m_scale;
	h3m_left = 0.5f * (width - h3m_scale * (float)H3M_FRAME_WIDTH);
	h3m_top = 0.5f * (height - h3m_scale * (float)H3M_FRAME_HEIGHT);
	h3m_view_width = width;
	h3m_view_height = height;
	extra_reset();
	/* the ground: black over the whole view */
	if (h3lu.white)
		quad_draw(h3lu.white, 0.0f, 0.0f, width, height, 0.0f, 0.0f, 1.0f, 1.0f, argb_of(black), 0);
	white[0] = ink[0] = dim[0] = fade;
	/* the level's name over its picture */
	if (h3lu.title[0])
	{
		bounds[0] = (short)(H3LU_PICTURE_TOP - 52), bounds[1] = (short)((H3M_FRAME_WIDTH - H3LU_PICTURE_WIDTH) / 2);
		bounds[2] = (short)(H3LU_PICTURE_TOP - 6), bounds[3] = (short)((H3M_FRAME_WIDTH + H3LU_PICTURE_WIDTH) / 2);
		text_draw(h3lu.title, bounds, nowhere, white, FLAG(3) | FLAG(6) | FLAG(18), 2);
	}
	/* the picture, as wide as the column, its own shape */
	if (h3lu.picture.bitmap && h3lu.picture.width > 0)
	{
		float x0 = (float)(H3M_FRAME_WIDTH - H3LU_PICTURE_WIDTH) / 2.0f, high = (float)H3LU_PICTURE_WIDTH * (float)h3lu.picture.height /
			(float)h3lu.picture.width;

		quad_draw(h3lu.picture.bitmap, h3m_left + h3m_scale * x0, h3m_top + h3m_scale_y * (float)H3LU_PICTURE_TOP,
			h3m_left + h3m_scale * (x0 + (float)H3LU_PICTURE_WIDTH), h3m_top + h3m_scale_y * ((float)H3LU_PICTURE_TOP + high), 0.0f, 0.0f,
			(float)h3lu.picture.width / (float)h3lu.picture.texture_width, (float)h3lu.picture.height / (float)h3lu.picture.texture_height,
			argb_of(white), 0);
		picture_bottom += high;
	}
	/* its description under it */
	if (h3lu.description[0])
	{
		bounds[0] = (short)(picture_bottom + 10.0f), bounds[1] = (short)((H3M_FRAME_WIDTH - H3LU_PICTURE_WIDTH) / 2);
		bounds[2] = (short)(picture_bottom + 100.0f), bounds[3] = (short)((H3M_FRAME_WIDTH + H3LU_PICTURE_WIDTH) / 2);
		text_draw(h3lu.description, bounds, nowhere, ink, FLAG(3), 1);
	}
	/* the progress, as the lobby's status line has it */
	snprintf(ascii, sizeof(ascii), "Loading... %d%%", (int)(h3lu.progress * 100.0f + 0.5f) > 100 ? 100 : (int)(h3lu.progress * 100.0f));
	wide_from_ascii(line, (long)NUMBEROF(line), ascii);
	bounds[0] = (short)(H3M_FRAME_HEIGHT - 90), bounds[1] = (short)((H3M_FRAME_WIDTH - H3LU_PICTURE_WIDTH) / 2);
	bounds[2] = (short)(H3M_FRAME_HEIGHT - 60), bounds[3] = (short)((H3M_FRAME_WIDTH + H3LU_PICTURE_WIDTH) / 2);
	text_draw(line, bounds, nowhere, dim, FLAG(3) | FLAG(18), 1);
	extra_reset();
}

void h3_loading_end(void)
{
	if (!h3lu.active)
		return;
	h3lu.active = FALSE;
	h3lu_let_go();
	platform_log("h3 loading: %s: up %lu ms, let go", h3lu.name, system_milliseconds() - h3lu.began);
}

void h3_loading_level_gone(char const *name)
{
	if (h3lu.active && name && !strcasecmp(name, h3lu.name))
		h3_loading_end();
}
