/*
H3_FOOTPRINT.INC (included by h3_level.c before kept_sample)

A map read for one texel of a made map (bitmap_product_write: a render
method's maps made one) over the part of it that texel covers. A product is
at most 1024 texels a side, and a detail repeated more times than that holds
fell several of its texels to one of the product's: read at one point each,
the product was noise. Hugetowers' shield dome (cov_shield_dome_inner1, a
halogram: its overlay m35_cov_dome_grid_detail 256 texels a side, 30 times
over its mask) made a 1024 product of 7.5 grid texels a texel, drawn over the
sky as white and blue grain.

Now such a map is read as its footprint's mean: an n by m grid of taps over
the texels one product texel covers (up to 16 a side, each tap a texel), the
light averaged, as a GPU's mipmaps read a texture so far away. A map read at
a texel a product texel or finer is read at one point, as before (most
products; a decal sheet at 1.2 texels a texel, a glass or grate detail at 8,
come out smoother, not grainy).

h3_footprint_sample: texels RGBA bytes, w by h; u, v where (0..1 a repeat,
wrapped); du, dv the footprint's size in repeats (0: a point). Its colors as
light (the stored value squared), alpha as stored.
*/

enum
{
	H3_FOOTPRINT_TAPS = 16,  /* (a side's taps at most) */
};

/* the taps a side of a footprint takes: one where it covers a texel or less */
static long h3_footprint_taps(float size, long texels)
{
	float covered = size * (float)texels;
	long taps;

	if (!(covered > 1.0f))
		return 1;
	taps = (long)ceilf(covered);
	return taps > H3_FOOTPRINT_TAPS ? H3_FOOTPRINT_TAPS : taps;
}

static void h3_footprint_sample(unsigned char const *texels, long w, long h, float u, float v, float du, float dv, float out[4])
{
	long taps_u = h3_footprint_taps(du, w), taps_v = h3_footprint_taps(dv, h), i, j;
	float sum[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	int k;

	if (w < 1 || h < 1)
	{
		out[0] = out[1] = out[2] = out[3] = 0.0f;
		return;
	}
	for (j = 0; j < taps_v; j++)
	{
		for (i = 0; i < taps_u; i++)
		{
			/* (the taps spread evenly over the footprint, centered on u, v) */
			float tu = taps_u > 1 ? u + du * ((i + 0.5f) / taps_u - 0.5f) : u;
			float tv = taps_v > 1 ? v + dv * ((j + 0.5f) / taps_v - 0.5f) : v;
			unsigned char const *t;
			long x, y;

			tu -= floorf(tu);
			tv -= floorf(tv);
			x = (long)(tu * w) % w;
			y = (long)(tv * h) % h;
			t = texels + 4 * (y * w + x);
			for (k = 0; k < 3; k++)
				sum[k] += t[k] / 255.0f * (t[k] / 255.0f);
			sum[3] += t[3] / 255.0f;
		}
	}
	for (k = 0; k < 4; k++)
		out[k] = sum[k] / (float)(taps_u * taps_v);
}
