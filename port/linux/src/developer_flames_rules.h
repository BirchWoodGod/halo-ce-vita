/*
DEVELOPER_FLAMES_RULES.H

The rules of the flames on verified players' helmets (port/linux/game/
developer_flames.c, display.developer_flames): who has one and its color,
when it is drawn, how many there may be, and the colored copies of the
map's own flame sprite. Header only (static inline functions, no game or
SDL dependency), so a test can build and run it anywhere.

Who: a player whose card this copy checked (docs/delta/peer.md, "Verified
names") from a bound proof (one a host can't replay from another game),
from a certificate of its own network, shown by their verified name
(not masked as a look-alike), whose certificate carries an account mark
(docs/delta/link.md, "Device identity": account marks): tester (a blue
flame), developer (red) or owner (black), with the viewer's
display.developer_flames and display.profile_names on, in a game on Delta.
A certificate with more than one mark shows the highest: owner, then
developer, then tester. Looks only: nothing here is sent anywhere or read by
the simulation.
*/

#ifndef DEVELOPER_FLAMES_RULES_H
#define DEVELOPER_FLAMES_RULES_H

/* the marks (identity.h's IDENTITY_MARK_*, the registry's
device_account_marks) */
#define DEVELOPER_FLAMES_MARK 0x01000000UL
#define DEVELOPER_FLAMES_MARK_TESTER 0x02000000UL
#define DEVELOPER_FLAMES_MARK_OWNER 0x04000000UL

/* whose flame it is, lowest first: each has its own color */
enum
{
	DEVELOPER_FLAMES_NONE,
	/* blue */
	DEVELOPER_FLAMES_TESTER,
	/* red */
	DEVELOPER_FLAMES_DEVELOPER,
	/* black */
	DEVELOPER_FLAMES_OWNER,
	NUMBER_OF_DEVELOPER_FLAMES_ROLES
};

/* how a flame's sprites are drawn: added to what's behind them (the blue
and red), the black one over it (alpha blended, premultiplied: a dark flame
with a faint ember edge), or, when its sprite has no alpha to carry that
(the stock maps' DXT1), taken away from what's behind and its ember edge
added after, a second run of the same sprites. Adding alone can't darken,
so the black flame is never only added */
enum
{
	DEVELOPER_FLAMES_ADD,
	DEVELOPER_FLAMES_OVER,
	DEVELOPER_FLAMES_SUBTRACT,
	/* (the black flame's ember edge, added after it is taken away) */
	DEVELOPER_FLAMES_EMBER,
};

enum
{
	/* the most flame sprites alive on one helmet, and in all */
	DEVELOPER_FLAMES_PER_HELMET = 12,
	DEVELOPER_FLAMES_MOST = 96,
	/* the most helmets with a flame at once */
	DEVELOPER_FLAMES_WEARERS = 8,
};

/* the role a certificate's capabilities give: its highest mark (unknown
marks and the capabilities' own bits are ignored) */
static inline int developer_flames_role_of(unsigned long capabilities)
{
	if (capabilities & DEVELOPER_FLAMES_MARK_OWNER)
		return DEVELOPER_FLAMES_OWNER;
	if (capabilities & DEVELOPER_FLAMES_MARK)
		return DEVELOPER_FLAMES_DEVELOPER;
	if (capabilities & DEVELOPER_FLAMES_MARK_TESTER)
		return DEVELOPER_FLAMES_TESTER;
	return DEVELOPER_FLAMES_NONE;
}

/* a player's card as this copy has it */
struct developer_flames_card
{
	/* the viewer's display.developer_flames and display.profile_names, and
	the game on Delta */
	int option_on, names_on, on_delta;
	/* a card this copy checked (delta_peer_game_player_identity), of
	another network than this build's own, its player shown by their
	verified name, and masked as a look-alike */
	int checked, other_network, name_shown, looks_like;
	/* the proof was bound to the host its player connected to
	(DELTA_WIRE_IDENTITY_BOUND): an unbound card could be another game's,
	replayed by the host */
	int bound;
	unsigned long capabilities;
};

/* whose flame a player's helmet has (DEVELOPER_FLAMES_NONE: none) */
static inline int developer_flames_card_role(const struct developer_flames_card *card)
{
	if (!card->option_on || !card->names_on || !card->on_delta || !card->checked || !card->bound ||
		card->other_network || !card->name_shown || card->looks_like)
	{
		return DEVELOPER_FLAMES_NONE;
	}
	return developer_flames_role_of(card->capabilities);
}

/* a wearer as the viewer sees them this frame */
struct developer_flames_wearer
{
	/* the unit has a head marker, is alive, drawn (not an invisible seat's)
	and not camouflaged; it is this view's own player in first person */
	int has_head, alive, drawn, camouflaged, own_first_person;
	/* from the camera, in world units */
	float distance;
};

/* (full to here, gone at the far distance: world units) */
#define DEVELOPER_FLAMES_NEAR 20.0f
#define DEVELOPER_FLAMES_FAR 32.0f

/* how much of a wearer's flame shows in this view, 0 to 1: none for a dead
player's body, an invisible or camouflaged one (a flame never gives one
away), the viewer's own head in first person, or far away */
static inline float developer_flames_wearer_fade(const struct developer_flames_wearer *wearer)
{
	if (!wearer->has_head || !wearer->alive || !wearer->drawn || wearer->camouflaged || wearer->own_first_person)
		return 0.0f;
	if (!(wearer->distance >= 0.0f) || wearer->distance >= DEVELOPER_FLAMES_FAR)
		return 0.0f;
	if (wearer->distance <= DEVELOPER_FLAMES_NEAR)
		return 1.0f;
	return (DEVELOPER_FLAMES_FAR - wearer->distance) / (DEVELOPER_FLAMES_FAR - DEVELOPER_FLAMES_NEAR);
}

/* whether one more flame sprite may start: under the helmet's and the
whole budget, and the game's particles under three quarters of their limit
(pool_limit 0 or less: no limit), so a flame never crowds out the map's own
effects */
static inline int developer_flames_may_spawn(int helmet_live, int all_live, long pool_live, long pool_limit)
{
	if (helmet_live >= DEVELOPER_FLAMES_PER_HELMET || all_live >= DEVELOPER_FLAMES_MOST)
		return 0;
	return pool_limit <= 0 || pool_live * 4 < pool_limit * 3;
}

/* the map's bitmap formats (bitmap_group.c's _bitmap_format_ numbers) */
enum
{
	DEVELOPER_FLAMES_R5G6B5 = 6,
	DEVELOPER_FLAMES_A1R5G5B5 = 8,
	DEVELOPER_FLAMES_A4R4G4B4 = 9,
	DEVELOPER_FLAMES_X8R8G8B8 = 10,
	DEVELOPER_FLAMES_A8R8G8B8 = 11,
	DEVELOPER_FLAMES_DXT1 = 14,
	DEVELOPER_FLAMES_DXT3 = 15,
	DEVELOPER_FLAMES_DXT5 = 16,
};

/* whether this file can recolor a format's pixels (else the shader tints
the map's own: a luminance or palette format) */
static inline int developer_flames_recolorable(int format)
{
	switch (format)
	{
	case DEVELOPER_FLAMES_R5G6B5:
	case DEVELOPER_FLAMES_A1R5G5B5:
	case DEVELOPER_FLAMES_A4R4G4B4:
	case DEVELOPER_FLAMES_X8R8G8B8:
	case DEVELOPER_FLAMES_A8R8G8B8:
	case DEVELOPER_FLAMES_DXT1:
	case DEVELOPER_FLAMES_DXT3:
	case DEVELOPER_FLAMES_DXT5:
		return 1;
	default:
		return 0;
	}
}

/* whether a format has an alpha channel this file can set texel by texel
(a 1-bit alpha is too coarse for the black flame's edge) */
static inline int developer_flames_has_alpha(int format)
{
	return format == DEVELOPER_FLAMES_A8R8G8B8 || format == DEVELOPER_FLAMES_A4R4G4B4 ||
		format == DEVELOPER_FLAMES_DXT3 || format == DEVELOPER_FLAMES_DXT5;
}

/* how a role's flame is drawn: the black one over what's behind it when
its sprite's copies are recolored and every bitmap can carry its edge in
alpha (all_alpha), else taken away; the others added */
static inline int developer_flames_draw_mode(int role, int all_alpha)
{
	if (role != DEVELOPER_FLAMES_OWNER)
		return DEVELOPER_FLAMES_ADD;
	return all_alpha ? DEVELOPER_FLAMES_OVER : DEVELOPER_FLAMES_SUBTRACT;
}

/* (a color's luminance, 0 to 255) */
static inline unsigned int developer_flames_luminance(unsigned int r, unsigned int g, unsigned int b)
{
	return (77 * (r & 255) + 150 * (g & 255) + 29 * (b & 255)) >> 8;
}

/* (a ramp of four stops, each a luminance, then red, green and blue: the
color at a luminance) */
static inline void developer_flames_ramp(const unsigned int stops[4][4], unsigned int luminance, unsigned int *out_r,
	unsigned int *out_g, unsigned int *out_b)
{
	int stop = 0;
	unsigned int span, into;

	while (stop < 2 && luminance > stops[stop + 1][0])
		stop++;
	span = stops[stop + 1][0] - stops[stop][0];
	into = luminance - stops[stop][0];
	*out_r = (stops[stop][1] * (span - into) + stops[stop + 1][1] * into) / span;
	*out_g = (stops[stop][2] * (span - into) + stops[stop + 1][2] * into) / span;
	*out_b = (stops[stop][3] * (span - into) + stops[stop + 1][3] * into) / span;
}

/* (a value held to 0 to 255) */
static inline unsigned int developer_flames_byte(long value)
{
	return value < 0 ? 0 : value > 255 ? 255 : (unsigned int)value;
}

/* the black flame's alpha at a luminance of the map's sprite: none where
the sprite is black, all of it from the middle in */
static inline unsigned int developer_flames_coverage(unsigned int luminance)
{
	return developer_flames_byte(2 * (long)luminance);
}

/* a texel's color for a role, from the map's sprite's color:
- tester: its luminance from black, to deep blue, to a violet blue, to
  white at the core (white reads against blue maps too: it's added);
- developer: black, to deep red, to a bright red, to a pale core;
- owner, drawn over (premultiplied by developer_flames_coverage's alpha): a
  faint ember at the edge, near black from the middle in;
- owner, taken away: how much of what's behind goes, all of it from a
  third of the way in;
- owner, its ember edge: a dim orange where the sprite is faint, nothing at
  the core (added over the dark) */
static inline void developer_flames_color(int role, int mode, unsigned int r, unsigned int g, unsigned int b,
	unsigned int *out_r, unsigned int *out_g, unsigned int *out_b)
{
	static const unsigned int blue[4][4] =
	{
		{ 0, 0, 0, 0 },
		{ 96, 4, 24, 150 },
		{ 176, 90, 190, 255 },
		{ 255, 255, 255, 255 },
	};
	static const unsigned int red[4][4] =
	{
		{ 0, 0, 0, 0 },
		{ 96, 160, 6, 4 },
		{ 176, 255, 40, 20 },
		{ 255, 255, 200, 180 },
	};
	static const unsigned int ember[4][4] =
	{
		{ 0, 255, 96, 24 },
		{ 48, 200, 60, 14 },
		{ 110, 40, 10, 6 },
		{ 255, 6, 5, 7 },
	};
	static const unsigned int rim[4][4] =
	{
		{ 0, 0, 0, 0 },
		{ 20, 44, 12, 2 },
		{ 56, 8, 2, 0 },
		{ 255, 0, 0, 0 },
	};
	unsigned int luminance = developer_flames_luminance(r, g, b);

	if (role == DEVELOPER_FLAMES_OWNER && mode == DEVELOPER_FLAMES_OVER)
	{
		unsigned int alpha = developer_flames_coverage(luminance);

		developer_flames_ramp(ember, luminance, out_r, out_g, out_b);
		*out_r = *out_r * alpha / 255;
		*out_g = *out_g * alpha / 255;
		*out_b = *out_b * alpha / 255;
	}
	else if (role == DEVELOPER_FLAMES_OWNER && mode == DEVELOPER_FLAMES_EMBER)
	{
		developer_flames_ramp(rim, luminance, out_r, out_g, out_b);
	}
	else if (role == DEVELOPER_FLAMES_OWNER)
	{
		*out_r = *out_g = *out_b = developer_flames_byte(3 * (long)luminance);
	}
	else
	{
		developer_flames_ramp(role == DEVELOPER_FLAMES_DEVELOPER ? red : blue, luminance, out_r, out_g, out_b);
	}
}

/* the tint of a flame whose sprite has no color of its own (a luminance
format: the shader multiplies it), red, green, blue; the black one is taken
away */
static inline void developer_flames_tint(int role, float *r, float *g, float *b)
{
	switch (role)
	{
	case DEVELOPER_FLAMES_DEVELOPER:
		*r = 1.0f;
		*g = 0.45f;
		*b = 0.3f;
		break;
	case DEVELOPER_FLAMES_OWNER:
		*r = *g = *b = 1.0f;
		break;
	default:
		*r = 0.5f;
		*g = 0.8f;
		*b = 1.0f;
		break;
	}
}

/* (a 5:6:5 color as 8-bit red, green and blue) */
static inline void developer_flames_565_rgb(unsigned int color, unsigned int rgb[3])
{
	unsigned int r = (color >> 11) & 31, g = (color >> 5) & 63, b = color & 31;

	rgb[0] = (r << 3) | (r >> 2);
	rgb[1] = (g << 2) | (g >> 4);
	rgb[2] = (b << 3) | (b >> 2);
}

/* (a 16-bit 5:6:5 color for a role) */
static inline unsigned int developer_flames_565(int role, int mode, unsigned int color)
{
	unsigned int rgb[3], out_r, out_g, out_b;

	developer_flames_565_rgb(color, rgb);
	developer_flames_color(role, mode, rgb[0], rgb[1], rgb[2], &out_r, &out_g, &out_b);
	return ((out_r >> 3) << 11) | ((out_g >> 2) << 5) | (out_b >> 3);
}

/* (each texel's luminance in a four-color DXT color block, row by row) */
static inline void developer_flames_block_luminance(const unsigned char *block, unsigned int luminance[16])
{
	unsigned int c0[3], c1[3], palette[4];
	int texel;

	developer_flames_565_rgb((unsigned int)block[0] | ((unsigned int)block[1] << 8), c0);
	developer_flames_565_rgb((unsigned int)block[2] | ((unsigned int)block[3] << 8), c1);
	palette[0] = developer_flames_luminance(c0[0], c0[1], c0[2]);
	palette[1] = developer_flames_luminance(c1[0], c1[1], c1[2]);
	palette[2] = developer_flames_luminance((2 * c0[0] + c1[0]) / 3, (2 * c0[1] + c1[1]) / 3, (2 * c0[2] + c1[2]) / 3);
	palette[3] = developer_flames_luminance((c0[0] + 2 * c1[0]) / 3, (c0[1] + 2 * c1[1]) / 3, (c0[2] + 2 * c1[2]) / 3);
	for (texel = 0; texel < 16; texel++)
		luminance[texel] = palette[(block[4 + texel / 4] >> (2 * (texel % 4))) & 3];
}

/* (a DXT5 alpha block holding these 16 alphas: its two ends the most and
least, each texel the nearest of the eight steps from one to the other) */
static inline void developer_flames_alpha_block(unsigned char *block, const unsigned int alpha[16])
{
	unsigned int most = 0, least = 255;
	unsigned long long bits = 0;
	int texel;

	for (texel = 0; texel < 16; texel++)
	{
		most = alpha[texel] > most ? alpha[texel] : most;
		least = alpha[texel] < least ? alpha[texel] : least;
	}
	block[0] = (unsigned char)most;
	block[1] = (unsigned char)least;
	if (most > least)
	{
		for (texel = 0; texel < 16; texel++)
		{
			/* (step 0 the most, 7 the least: codes 0 and 1 are the two ends,
			2 to 7 the steps between) */
			unsigned int step = ((most - alpha[texel]) * 7 + (most - least) / 2) / (most - least);
			unsigned int code = step == 0 ? 0 : step == 7 ? 1 : step + 1;

			bits |= (unsigned long long)code << (3 * texel);
		}
	}
	for (texel = 0; texel < 6; texel++)
		block[2 + texel] = (unsigned char)(bits >> (8 * texel));
}

/* (a DXT color block, its two 5:6:5 colors and their indices, for a role;
four_color: the block is read as four colors whatever its order (DXT3's
and DXT5's), else DXT1's rule: color 0 above color 1 is four colors, else
three and transparent black, which the order must keep) */
static inline void developer_flames_recolor_block(int role, int mode, unsigned char *block, int four_color)
{
	unsigned int c0 = (unsigned int)block[0] | ((unsigned int)block[1] << 8);
	unsigned int c1 = (unsigned int)block[2] | ((unsigned int)block[3] << 8);
	unsigned int n0 = developer_flames_565(role, mode, c0), n1 = developer_flames_565(role, mode, c1);
	int was_four = four_color || c0 > c1;
	int index;

	if (!four_color && (was_four ? n0 < n1 : n0 > n1))
	{
		/* (the order flipped: the colors swapped back, and each texel's
		index to match: 0 and 1 always, 2 and 3 in a four-color block) */
		unsigned int swap = n0;

		n0 = n1;
		n1 = swap;
		for (index = 4; index < 8; index++)
		{
			unsigned int bits = block[index], out = 0;
			int texel;

			for (texel = 0; texel < 4; texel++)
			{
				unsigned int code = (bits >> (2 * texel)) & 3;

				if (code < 2 || was_four)
					code ^= 1;
				out |= code << (2 * texel);
			}
			block[index] = (unsigned char)out;
		}
	}
	if (!four_color && was_four && n0 == n1)
	{
		/* (one color: four-color order can't hold, every texel color 0) */
		for (index = 4; index < 8; index++)
			block[index] = 0;
	}
	block[0] = (unsigned char)(n0 & 255);
	block[1] = (unsigned char)(n0 >> 8);
	block[2] = (unsigned char)(n1 & 255);
	block[3] = (unsigned char)(n1 >> 8);
}

/* a bitmap's pixels (every mip level: each texel and block on its own, so
swizzling doesn't matter) put on a role's colors in place: 1, or 0 for a
format with no color of its own (a luminance or palette format, which
developer_flames_tint colors) or a size that isn't whole texels. Alpha is
kept, but for the black flame drawn over (DEVELOPER_FLAMES_OVER), whose
alpha is developer_flames_coverage's of the map's own luminance */
static inline int developer_flames_recolor(int role, int mode, int format, unsigned char *pixels, long size)
{
	long offset;
	unsigned int r, g, b;
	int over = mode == DEVELOPER_FLAMES_OVER;

	if (!pixels || size <= 0)
		return 0;
	switch (format)
	{
	case DEVELOPER_FLAMES_X8R8G8B8:
	case DEVELOPER_FLAMES_A8R8G8B8:
		if (size % 4)
			return 0;
		for (offset = 0; offset < size; offset += 4)
		{
			if (over && format == DEVELOPER_FLAMES_A8R8G8B8)
			{
				pixels[offset + 3] = (unsigned char)developer_flames_coverage(
					developer_flames_luminance(pixels[offset + 2], pixels[offset + 1], pixels[offset]));
			}
			developer_flames_color(role, mode, pixels[offset + 2], pixels[offset + 1], pixels[offset], &r, &g, &b);
			pixels[offset] = (unsigned char)b;
			pixels[offset + 1] = (unsigned char)g;
			pixels[offset + 2] = (unsigned char)r;
		}
		return 1;
	case DEVELOPER_FLAMES_R5G6B5:
	case DEVELOPER_FLAMES_A1R5G5B5:
	case DEVELOPER_FLAMES_A4R4G4B4:
		if (size % 2)
			return 0;
		for (offset = 0; offset < size; offset += 2)
		{
			unsigned int texel = (unsigned int)pixels[offset] | ((unsigned int)pixels[offset + 1] << 8);

			if (format == DEVELOPER_FLAMES_R5G6B5)
			{
				texel = developer_flames_565(role, mode, texel);
			}
			else if (format == DEVELOPER_FLAMES_A1R5G5B5)
			{
				unsigned int cr = (texel >> 10) & 31, cg = (texel >> 5) & 31, cb = texel & 31;

				developer_flames_color(role, mode, (cr << 3) | (cr >> 2), (cg << 3) | (cg >> 2), (cb << 3) | (cb >> 2),
					&r, &g, &b);
				texel = (texel & 0x8000) | ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3);
			}
			else
			{
				unsigned int cr = (texel >> 8) & 15, cg = (texel >> 4) & 15, cb = texel & 15;
				unsigned int alpha = texel & 0xF000;

				if (over)
					alpha = (developer_flames_coverage(developer_flames_luminance(cr * 17, cg * 17, cb * 17)) >> 4) << 12;
				developer_flames_color(role, mode, cr * 17, cg * 17, cb * 17, &r, &g, &b);
				texel = alpha | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4);
			}
			pixels[offset] = (unsigned char)(texel & 255);
			pixels[offset + 1] = (unsigned char)(texel >> 8);
		}
		return 1;
	case DEVELOPER_FLAMES_DXT1:
		if (size % 8)
			return 0;
		for (offset = 0; offset < size; offset += 8)
			developer_flames_recolor_block(role, mode, pixels + offset, 0);
		return 1;
	case DEVELOPER_FLAMES_DXT3:
	case DEVELOPER_FLAMES_DXT5:
		if (size % 16)
			return 0;
		for (offset = 0; offset < size; offset += 16)
		{
			if (over)
			{
				/* (the alpha from the color block as the map had it) */
				unsigned int luminance[16], alpha[16];
				int texel;

				developer_flames_block_luminance(pixels + offset + 8, luminance);
				for (texel = 0; texel < 16; texel++)
					alpha[texel] = developer_flames_coverage(luminance[texel]);
				if (format == DEVELOPER_FLAMES_DXT3)
				{
					for (texel = 0; texel < 16; texel += 2)
						pixels[offset + texel / 2] = (unsigned char)((alpha[texel] >> 4) | ((alpha[texel + 1] >> 4) << 4));
				}
				else
				{
					developer_flames_alpha_block(pixels + offset, alpha);
				}
			}
			developer_flames_recolor_block(role, mode, pixels + offset + 8, 1);
		}
		return 1;
	default:
		return 0;
	}
}

#endif
