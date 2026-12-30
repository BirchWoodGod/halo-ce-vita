/*
SHIELD_ARCS.INL

Enhanced's arcs over a player whose shield is down (shield_look.c): one
sheet of 30 additive frames the game draws itself, at the first need on a
map, and sprites on the body's nodes. Neither making the sheet nor picking
a node uses the game's random numbers, so nothing the game plays changes.

Based on work by chester (OpenCE #939), relicensed under the 12-05 grant.
The sheet's group, sequence and frames are in the game's memory, as a
map's tags are, so the sprites are drawn by the map's own rules
(build_sprite_from_bitmap_group).
*/

enum
{
	SHIELD_ARC_FRAMES = 30,
	SHIELD_ARC_SIZE = 512,
	SHIELD_ARC_WIDTH = 100,
	SHIELD_ARC_HEIGHT = 77
};

/* the sheet's group, its one sequence and its frames, in one block of the
game's memory (a tag block's address is an Xbox address) */
struct shield_arc_sheet
{
	struct bitmap_group group;
	struct bitmap_group_sequence sequence;
	struct bitmap_group_sprite frames[SHIELD_ARC_FRAMES];
};

static struct shield_arc_sheet *shield_arcs;
static struct bitmap_data *shield_arcs_bitmap;
static boolean shield_arcs_attempted;

static void shield_arcs_dispose(void)
{
	if (shield_arcs_bitmap)
		bitmap_delete(shield_arcs_bitmap);
	shield_arcs_bitmap = NULL;
	if (shield_arcs)
		debug_free(shield_arcs, __FILE__, __LINE__);
	shield_arcs = NULL;
	shield_arcs_attempted = FALSE;
}

static uint32_t shield_arc_random(uint32_t value)
{
	value ^= value >> 16;
	value *= 0x7feb352du;
	value ^= value >> 15;
	value *= 0x846ca68bu;
	return value ^ (value >> 16);
}

/* Adjacent frames share the large bends. Small kinks change faster. */
static real shield_arc_noise(unsigned seed, int frame, int interval)
{
	int key = frame / interval;
	real fraction = (real)(frame % interval) / interval;
	real a = (real)(shield_arc_random(seed + key) & 255);
	real b = (real)(shield_arc_random(seed + (key + 1) % (SHIELD_ARC_FRAMES / interval)) & 255);

	return (a + (b - a) * fraction) / 127.5f - 1.f;
}

/* The inner filament and its wider glow add at forks. Accumulate light in
the empty cell first, so two orange strands can meet in a white flash. */
static void shield_arc_spark(pixel32 *pixels, real x, real y, real brightness)
{
	int i, j;

	for (j = (int)y - 3; j <= (int)y + 4; j++)
	{
		for (i = (int)x - 3; i <= (int)x + 4; i++)
		{
			real dx = x - i, dy = y - j;
			real distance_squared = dx * dx + dy * dy;
			real light;

			if (distance_squared >= 12.f || i < 1 || i >= SHIELD_ARC_WIDTH - 1 ||
				j < 1 || j >= SHIELD_ARC_HEIGHT - 1)
				continue;
			light = (1.f - distance_squared / 12.f) *
				(1.f / (1.f + 10.f * distance_squared) + .28f / (1.f + .15f * distance_squared));
			pixels[j * SHIELD_ARC_SIZE + i] += (unsigned)(brightness * light * 120.f);
		}
	}
}

static void shield_arc_channel(pixel32 *pixels, unsigned seed, int frame,
	real x0, real y0, real x1, real y1, real bend, real strength)
{
	enum { SEGMENTS = 32 };
	real x[SEGMENTS + 1], y[SEGMENTS + 1];
	int step, i, j;

	x[0] = x0;
	y[0] = y0;
	x[SEGMENTS] = x1;
	y[SEGMENTS] = y1;
	for (step = SEGMENTS / 2; step; step /= 2)
	{
		int interval = step >= 8 ? 5 : 3;

		for (i = step; i < SEGMENTS; i += 2 * step)
		{
			unsigned key = seed + i * 64;

			x[i] = (x[i - step] + x[i + step]) * .5f + bend * shield_arc_noise(key, frame, interval);
			y[i] = (y[i - step] + y[i + step]) * .5f + bend * shield_arc_noise(key + 16, frame, interval);
		}
		bend *= .60f;
	}
	for (i = 0; i < SEGMENTS; i++)
	{
		real dx = x[i + 1] - x[i], dy = y[i + 1] - y[i];
		real length = MAX(ABS(dx), ABS(dy)) + .4f * MIN(ABS(dx), ABS(dy));
		int count = 1 + (int)length;
		real taper = MIN(1.f, (SEGMENTS - i) * .16f);
		real light = strength * taper * (.9f + .72f * shield_arc_noise(seed + 64 * i + 32, frame, 2));

		/* Keep the light per unit length steady as the sample count changes. */
		for (j = 0; j < count; j++)
			shield_arc_spark(pixels, x[i] + dx * j / count, y[i] + dy * j / count, light * length / count);
	}
}

static void shield_arc_frame(pixel32 *pixels, int frame)
{
	real pulse = 1.f + .32f * shield_arc_noise(400, frame, 5);
	real left_x = 20.f + 3.f * shield_arc_noise(44, frame, 5);
	real right_x = 85.f + 4.f * shield_arc_noise(69, frame, 5);
	real left_y = 37.f + 13.f * shield_arc_noise(91, frame, 3);
	real right_y = 31.f + 12.f * shield_arc_noise(131, frame, 5);
	real split = 15.f * shield_arc_noise(327, frame, 5);
	real bridge = .61f + 1.1f * shield_arc_noise(440, frame, 5);
	real left_tip = 40.f + 22.f * shield_arc_noise(261, frame, 5);
	real right_tip = 53.f + 26.f * shield_arc_noise(295, frame, 6);
	int i, j;

	shield_arc_channel(pixels, 4096, frame, left_x, left_y, 51.f + 13.f * shield_arc_noise(201, frame, 5),
		61.f, 13.f, pulse);
	shield_arc_channel(pixels, 8192, frame, right_x, right_y, 55.f - split,
		48.f + split, 10.f, pulse * .92f);
	shield_arc_channel(pixels, 12288, frame, left_x + 11.f, left_y + split, left_tip,
		14.f, 11.f, pulse * .77f);
	shield_arc_channel(pixels, 16384, frame, right_x - 8.f, right_y - split, right_tip,
		12.f, 12.f, pulse);
	if (bridge > 0.f)
		shield_arc_channel(pixels, 20480, frame, left_x, left_y, right_x, right_y + split, 18.f, pulse * bridge);

	for (j = 0; j < SHIELD_ARC_HEIGHT; j++)
	{
		for (i = 0; i < SHIELD_ARC_WIDTH; i++)
		{
			pixel32 *pixel = pixels + j * SHIELD_ARC_SIZE + i;

			if (*pixel)
			{
				unsigned red = MIN(255u, *pixel + 5u);
				unsigned core = red > 105 ? red - 105 : 0;
				unsigned flash = *pixel > 250 ? (*pixel - 250) / 5 : 0;
				unsigned green = MIN(255u, red / 2 + core * 7 / 10 + flash);
				unsigned blue = MIN(255u, red / 8 + core * 5 / 4 + flash);

				*pixel = 0xff000000u | (red << 16) | (green << 8) | blue;
			}
		}
	}
}

static boolean shield_arcs_prepare(void)
{
	struct bitmap_data *bitmap;
	pixel32 *pixels;
	short frame;

	if (shield_arcs_attempted)
		return shield_arcs != NULL;
	shield_arcs_attempted = TRUE;
	bitmap = bitmap_2d_new(SHIELD_ARC_SIZE, SHIELD_ARC_SIZE, 0, _shield_bitmap_format_a8r8g8b8);
	if (!bitmap || !bitmap->base_address || !rasterizer_bitmap_new(bitmap) || !bitmap->hardware_format)
	{
		if (bitmap)
			bitmap_delete(bitmap);
		error(_error_silent, "shield look: no room for the arcs' sheet; Enhanced draws no arcs on this map");
		return FALSE;
	}
	shield_arcs = debug_malloc(sizeof(*shield_arcs), FALSE, __FILE__, __LINE__);
	if (!shield_arcs)
	{
		bitmap_delete(bitmap);
		return FALSE;
	}
	memset(shield_arcs, 0, sizeof(*shield_arcs));
	pixels = xbox_pointer(bitmap->base_address);
	memset(pixels, 0, SHIELD_ARC_SIZE * SHIELD_ARC_SIZE * sizeof(*pixels));
	for (frame = 0; frame < SHIELD_ARC_FRAMES; frame++)
	{
		struct bitmap_group_sprite *sprite = &shield_arcs->frames[frame];
		int x = frame % 5 * SHIELD_ARC_WIDTH;
		int y = frame / 5 * SHIELD_ARC_HEIGHT;

		shield_arc_frame(pixels + y * SHIELD_ARC_SIZE + x, frame);
		sprite->bitmap_index = 0;
		sprite->bounds.x0 = (real)x / SHIELD_ARC_SIZE;
		sprite->bounds.x1 = (real)(x + SHIELD_ARC_WIDTH) / SHIELD_ARC_SIZE;
		sprite->bounds.y0 = (real)y / SHIELD_ARC_SIZE;
		sprite->bounds.y1 = (real)(y + SHIELD_ARC_HEIGHT) / SHIELD_ARC_SIZE;
		sprite->registration_point.x = .5f * SHIELD_ARC_WIDTH / SHIELD_ARC_SIZE;
		sprite->registration_point.y = .5f * SHIELD_ARC_HEIGHT / SHIELD_ARC_SIZE;
	}
	rasterizer_bitmap_changed(bitmap);
	shield_arcs->sequence.first_bitmap_index = 0;
	shield_arcs->sequence.bitmap_count = 1;
	shield_arcs->sequence.sprites.count = SHIELD_ARC_FRAMES;
	shield_arcs->sequence.sprites.address = xbox_address(shield_arcs->frames);
	shield_arcs->group.sequences.count = 1;
	shield_arcs->group.sequences.address = xbox_address(&shield_arcs->sequence);
	shield_arcs->group.bitmaps.count = 1;
	shield_arcs->group.bitmaps.address = xbox_address(bitmap);
	shield_arcs_bitmap = bitmap;
	return TRUE;
}

static void shield_arcs_draw(long object_index, long model_index, real_matrix4x3 const *nodes,
	short node_count, real now)
{
	struct model const *model = model_definition_get(model_index);
	struct build_sprite_data sprites;
	short slot, count = 6;
	boolean started = FALSE;
	real offset = .025f;

	if (model->nodes.count < 2 || model->nodes.count > node_count || model->nodes.count > MAXIMUM_NODES_PER_MODEL)
		return;
	for (slot = 0; slot < count; slot++)
	{
		real phase = now + slot * .173f;
		uint32_t cycle = (uint32_t)phase;
		uint32_t seed = shield_arc_random((uint32_t)object_index ^ (cycle * 31 + slot * 997));
		real life = .5f + (seed & 255) * (.5f / 255.f);
		real age = phase - (real)cycle;
		real_point3d position;
		real_vector3d direction;
		real fade, radius;
		short node;

		if (age >= life)
			continue;
		node = (short)(1 + ((seed >> 8) % (uint32_t)(model->nodes.count - 1)));
		position = nodes[node].position;
		vector_from_points3d(&position, &render.camera.position, &direction);
		if (normalize3d(&direction) <= 0.f)
			continue;
		/* (begun only for a live arc) */
		if (!started)
		{
			if (!shield_arcs_prepare())
				return;
			build_sprites_begin(&sprites, count, NONE, &global_shader_effect_additive, 0);
			started = TRUE;
		}
		point_from_line3d(&position, &direction, offset, &position);
		radius = .05f * (1.f + ((seed >> 16) & 255) / 255.f);
		fade = MIN(1.f, MIN(age / .05f, (life - age) / .15f));
		build_sprite_from_bitmap_group(&shield_arcs->group, &sprites, _build_sprite_normal, 0,
			(short)(age * SHIELD_ARC_FRAMES), &position, &direction, 0.f,
			2.f * radius / SHIELD_ARC_WIDTH, global_real_argb_white, fade, 0);
	}
	if (started)
		build_sprites_end(&sprites);
}
