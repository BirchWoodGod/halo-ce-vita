/*
RASTERIZER_XBOX_HARDWARE_BITMAPS.C

symbols in this file:
00157A80 0020:
	_IDirect3DDevice8_CreateTexture@32 (0000)
00157AA0 0030:
	_IDirect3DDevice8_CreateVolumeTexture@36 (0000)
00157AD0 0020:
	_IDirect3DDevice8_CreateCubeTexture@28 (0000)
00157AF0 0190:
	_rasterizer_bitmap_new (0000)
00157C80 0010:
	_IDirect3DBaseTexture8_Release@4 (0000)
00157C90 0010:
	_D3DTexture_UnlockRect@8 (0000)
00157CA0 0020:
	_IDirect3DTexture8_LockRect@20 (0000)
00157CC0 0010:
	_IDirect3DTexture8_UnlockRect@8 (0000)
00157CD0 0010:
	_D3DVolumeTexture_UnlockBox@8 (0000)
00157CE0 0020:
	_IDirect3DVolumeTexture8_LockBox@20 (0000)
00157D00 0010:
	_IDirect3DVolumeTexture8_UnlockBox@8 (0000)
00157D10 0010:
	_D3DCubeTexture_UnlockRect@12 (0000)
00157D20 0020:
	_IDirect3DCubeTexture8_LockRect@24 (0000)
00157D40 0010:
	_IDirect3DCubeTexture8_UnlockRect@12 (0000)
00157D50 01c0:
	_rasterizer_bitmap_2d_changed (0000)
00157F10 0210:
	_rasterizer_bitmap_3d_changed (0000)
00158120 0210:
	_rasterizer_bitmap_cm_changed (0000)
00158330 0030:
	_rasterizer_bitmap_delete (0000)
00158360 00b0:
	_rasterizer_bitmap_changed (0000)
00290958 0048:
	_rasterizer_bitmap_format_table (0000)
002909A0 000c:
	_face_mapping_table (0000)
002909AC 0032:
	??_C@_0DC@CBFADDNN@?$CD?$CD?$CD?5ERROR?5failed?5to?5create?5bitma@ (0000)
002909E0 00db:
	??_C@_0NL@DPJLAHAC@IDirect3DDevice8_CreateTexture?$CIg@ (0000)
00290AC0 00f6:
	??_C@_0PG@MPKBLAC@IDirect3DDevice8_CreateVolumeTex@ (0000)
00290BB8 00d3:
	??_C@_0ND@BNAAHDML@IDirect3DDevice8_CreateCubeTextu@ (0000)
00290C90 0042:
	??_C@_0EC@OHIAJMON@TEST_FLAG?$CIbitmap?9?$DOflags?0?5_bitmap@ (0000)
00290CD8 0042:
	??_C@_0EC@HHGHOJEI@c?3?2halo?2SOURCE?2rasterizer?2xbox?2r@ (0000)
00290D1C 0032:
	??_C@_0DC@IBMOBLMK@?$CD?$CD?$CD?5ERROR?5failed?5to?5change?5bitma@ (0000)
00290D50 004c:
	??_C@_0EM@EMDOPEPF@?$CD?$CD?$CD?5ERROR?5uncompressed?5bitmap?5fo@ (0000)
00290D9C 0021:
	??_C@_0CB@OPBPBKN@?$CD?$CD?$CD?5ERROR?5failed?5to?5lock?5surface@ (0000)
00290DC0 0083:
	??_C@_0ID@FMIMKLDC@IDirect3DTexture8_LockRect?$CI?$CIIDir@ (0000)
00290E48 008d:
	??_C@_0IN@DNCNKHPL@IDirect3DVolumeTexture8_LockBox?$CI@ (0000)
00290ED8 00ab:
	??_C@_0KL@IPKDNHEL@IDirect3DCubeTexture8_LockRect?$CI?$CI@ (0000)
*/

/* ---------- headers */

#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "bitmaps/bitmaps.h"
#include "bitmaps/bitmap_group.h"
#include "cache/texture_cache.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_swizzle.h"
#include "rasterizer/render_device_d3d8.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "rasterizer/xbox/rasterizer_xbox.h"

/* ---------- constants */

enum
{
	_bitmap_type_2d = 0,
	_bitmap_type_3d,
	_bitmap_type_cube_map,
	_bitmap_has_power_of_two_dimensions_bit = 0,
	_bitmap_compressed_bit = 1,
};

/* ---------- macros */

/* ---------- structures */

/* ---------- prototypes */

static void rasterizer_bitmap_2d_changed(
	struct bitmap_data *bitmap);
static void rasterizer_bitmap_3d_changed(
	struct bitmap_data *bitmap);
static void rasterizer_bitmap_cm_changed(
	struct bitmap_data *bitmap);

/* ---------- globals */

static short const face_mapping_table[NUMBER_OF_FACES_PER_CUBE] =
{
	_rd_cube_face_positive_x,
	_rd_cube_face_positive_y,
	_rd_cube_face_negative_x,
	_rd_cube_face_negative_y,
	_rd_cube_face_positive_z,
	_rd_cube_face_negative_z,
};

/* ---------- private code */

/* A bitmap's texture is its hardware format, the Direct3D 8 texture the
files not yet moved bind (rasterizer_xbox.c): the transitional backend's
handle is the value the hardware format holds (render_device_d3d8.h) */
static rd_texture bitmap_texture(
	struct bitmap_data const *bitmap)
{
	rd_texture texture;

#ifdef HALO_64BIT
	texture.id = bitmap->hardware_format;
#else
	texture.id = (uint32_t)(uintptr_t)bitmap->hardware_format;
#endif
	return texture;
}

static void bitmap_set_texture(
	struct bitmap_data *bitmap,
	rd_texture texture)
{
#ifdef HALO_64BIT
	bitmap->hardware_format = texture.id;
#else
	bitmap->hardware_format = (void *)(uintptr_t)texture.id;
#endif
}

/* ---------- public code */

boolean rasterizer_bitmap_new(
	struct bitmap_data *bitmap)
{
	struct rd_texture_source source;
	boolean success = TRUE;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_bitmaps.c",
		51,
		bitmap);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_bitmaps.c",
		52,
		TEST_FLAG(bitmap->flags, _bitmap_has_power_of_two_dimensions_bit));

	bitmap->mipmap_count =
		rasterizer_xbox_bitmap_get_max_mipmap_count(bitmap);
	if (global_d3d_device)
	{
		/* a texture the backend keeps the texels of (no texels here):
		rasterizer_bitmap_changed writes them in, swizzled, or DXT blocks as
		they are */
		memset(&source, 0, sizeof(source));
		source.size = RD_SIZE(struct rd_texture_source);
		source.format = bitmap->format;
		source.layout = TEST_FLAG(bitmap->flags, _bitmap_compressed_bit) ? 0 : _rd_texture_swizzled_bit;
		source.width = bitmap->width;
		source.height = bitmap->height;
		source.depth = 1;
		source.levels = bitmap->mipmap_count + 1;
		switch (bitmap->type)
		{
		case _bitmap_type_2d:
			source.kind = _rd_texture_2d;
			bitmap_set_texture(bitmap, rd_texture_register(&source));
			break;

		case _bitmap_type_3d:
			source.kind = _rd_texture_volume;
			source.depth = bitmap->depth;
			bitmap_set_texture(bitmap, rd_texture_register(&source));
			break;

		case _bitmap_type_cube_map:
			source.kind = _rd_texture_cube;
			bitmap_set_texture(bitmap, rd_texture_register(&source));
			break;

		default:
			match_vassert(
				"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_bitmaps.c",
				91,
				FALSE,
				"### ERROR unsupported bitmap type");
#ifdef HALO_64BIT
			bitmap->hardware_format = XBOX_NULL;
#endif
			break;
		}

		if (!bitmap->hardware_format)
			success = FALSE;
		if (!success)
			bitmap->hardware_format = XBOX_NULL;
	}
	else
	{
		bitmap->hardware_format = XBOX_NULL;
	}

	if (!success)
	{
		error(
			_error_silent,
			"### ERROR failed to create bitmap hardware format");
	}
	return success;
}

static void rasterizer_bitmap_2d_changed(
	struct bitmap_data *bitmap)
{
	struct rd_texture_mapping mapping;
	short width;
	short height;
	short mipmap_index;
	void *source;
	void *destination;
	boolean success = TRUE;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_bitmaps.c",
		0x8D,
		bitmap);

	if (global_d3d_device &&
		bitmap->base_address &&
		bitmap->hardware_format)
	{
		for (mipmap_index = 0;
			success && mipmap_index <= bitmap->mipmap_count;
			mipmap_index++)
		{
			if (rd_texture_map(
					bitmap_texture(bitmap),
					_rd_texture_2d,
					0,
					mipmap_index,
					&mapping) && success)
			{
				success = TRUE;
			}
			else
			{
				success = FALSE;
				rasterizer_error(
					0,
					"IDirect3DTexture8_LockRect((IDirect3DTexture8*)bitmap->hardware_format, mipmap_index, &d3d_locked_rect, NULL, D3DLOCK_NOOVERWRITE)");
			}

			if (success && mapping.texels)
			{
				source = bitmap_mipmap_address(bitmap, mipmap_index);
				destination = mapping.texels;
				width = bitmap_mipmap_get_width(bitmap, mipmap_index);
				height = bitmap_mipmap_get_height(bitmap, mipmap_index);
				if (TEST_FLAG(bitmap->flags, _bitmap_compressed_bit))
				{
					csmemcpy(
						destination,
						source,
						bitmap_mipmap_get_pixel_data_size(
							bitmap,
							mipmap_index));
				}
				else
				{
					switch (bitmap_format_get_bits_per_pixel(
						bitmap->format) / 8)
					{
					case 4:
						rasterizer_xbox_bitmap_swizzle2d_long(
							destination,
							source,
							width,
							height);
						break;

					case 2:
						rasterizer_xbox_bitmap_swizzle2d_word(
							destination,
							source,
							width,
							height);
						break;

					case 1:
						rasterizer_xbox_bitmap_swizzle2d_byte(
							destination,
							source,
							width,
							height);
						break;

					default:
						match_vassert(
							"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_bitmaps.c",
							0xB1,
							FALSE,
							"### ERROR uncompressed bitmap format does not have 1,2 or 4 bytes per pixel");
						break;
					}
				}

				if (rd_texture_unmap(
						bitmap_texture(bitmap),
						_rd_texture_2d,
						0,
						mipmap_index) && success)
				{
					success = TRUE;
				}
				else
				{
					success = FALSE;
					rasterizer_error(
						0,
						"IDirect3DTexture8_UnlockRect((IDirect3DTexture8*)bitmap->hardware_format, mipmap_index)");
				}
			}
			else
			{
				error(
					_error_silent,
					"### ERROR failed to lock surface");
				success = FALSE;
			}
		}

		if (!success)
		{
			error(
				_error_silent,
				"### ERROR failed to change bitmap hardware format");
		}
	}

	return;
}

static void rasterizer_bitmap_3d_changed(
	struct bitmap_data *bitmap)
{
	struct rd_texture_mapping mapping;
	short width;
	short height;
	short depth;
	short mipmap_index;
	short slice_index;
	long slice_size;
	byte *source;
	byte *destination;
	boolean success = TRUE;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_bitmaps.c",
		0xCB,
		bitmap);

	if (global_d3d_device &&
		bitmap->base_address &&
		bitmap->hardware_format)
	{
		for (mipmap_index = 0;
			success && mipmap_index <= bitmap->mipmap_count;
			mipmap_index++)
		{
			if (rd_texture_map(
					bitmap_texture(bitmap),
					_rd_texture_volume,
					0,
					mipmap_index,
					&mapping) && success)
			{
				success = TRUE;
			}
			else
			{
				success = FALSE;
				rasterizer_error(
					0,
					"IDirect3DVolumeTexture8_LockBox((IDirect3DVolumeTexture8*)bitmap->hardware_format, mipmap_index, &d3d_locked_box, NULL, D3DLOCK_NOOVERWRITE)");
			}

			if (success && mapping.texels)
			{
				source = bitmap_mipmap_address(bitmap, mipmap_index);
				destination = mapping.texels;
				width = bitmap_mipmap_get_width(bitmap, mipmap_index);
				height = bitmap_mipmap_get_height(bitmap, mipmap_index);
				depth = bitmap_mipmap_get_depth(bitmap, mipmap_index);
				if (TEST_FLAG(bitmap->flags, _bitmap_compressed_bit))
				{
					if (depth > 0)
					{
						for (slice_index = 0;
							slice_index < depth;
							slice_index++)
						{
							slice_size =
								bitmap_mipmap_get_pixel_data_size(
									bitmap,
									mipmap_index) / depth;
							csmemcpy(
								destination,
								source,
								slice_size);
							source += slice_size;
							destination += mapping.slice_bytes;
						}
					}
				}
				else
				{
					switch (bitmap_format_get_bits_per_pixel(
						bitmap->format) / 8)
					{
					case 4:
						rasterizer_xbox_bitmap_swizzle3d_long(
							destination,
							source,
							width,
							height,
							depth);
						break;

					case 2:
						rasterizer_xbox_bitmap_swizzle3d_word(
							destination,
							source,
							width,
							height,
							depth);
						break;

					case 1:
						rasterizer_xbox_bitmap_swizzle3d_byte(
							destination,
							source,
							width,
							height,
							depth);
						break;

					default:
						match_vassert(
							"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_bitmaps.c",
							0xF9,
							FALSE,
							"### ERROR uncompressed bitmap format does not have 1,2 or 4 bytes per pixel");
						break;
					}
				}

				if (rd_texture_unmap(
						bitmap_texture(bitmap),
						_rd_texture_volume,
						0,
						mipmap_index) && success)
				{
					success = TRUE;
				}
				else
				{
					success = FALSE;
					rasterizer_error(
						0,
						"IDirect3DVolumeTexture8_UnlockBox((IDirect3DVolumeTexture8*)bitmap->hardware_format, mipmap_index)");
				}
			}
			else
			{
				error(
					_error_silent,
					"### ERROR failed to lock surface");
				success = FALSE;
			}
		}

		if (!success)
		{
			error(
				_error_silent,
				"### ERROR failed to change bitmap hardware format");
		}
	}

	return;
}

static void rasterizer_bitmap_cm_changed(
	struct bitmap_data *bitmap)
{
	struct rd_texture_mapping mapping;
	short face_index;
	short width;
	short height;
	short mipmap_index;
	void *source;
	void *destination;
	boolean success = TRUE;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_bitmaps.c",
		0x114,
		bitmap);

	if (global_d3d_device &&
		bitmap->base_address &&
		bitmap->hardware_format)
	{
		for (mipmap_index = 0;
			success && mipmap_index <= bitmap->mipmap_count;
			mipmap_index++)
		{
			for (face_index = 0;
				success && face_index < NUMBER_OF_FACES_PER_CUBE;
				face_index++)
			{
				if (rd_texture_map(
						bitmap_texture(bitmap),
						_rd_texture_cube,
						face_mapping_table[face_index],
						mipmap_index,
						&mapping) && success)
				{
					success = TRUE;
				}
				else
				{
					success = FALSE;
					rasterizer_error(
						0,
						"IDirect3DCubeTexture8_LockRect((IDirect3DCubeTexture8*)bitmap->hardware_format, face_mapping_table[face_index], mipmap_index, &d3d_locked_rect, NULL, D3DLOCK_NOOVERWRITE)");
				}

				if (success && mapping.texels)
				{
					source = bitmap_cube_map_address(
						bitmap,
						0,
						0,
						face_index,
						mipmap_index);
					destination = mapping.texels;
					width = bitmap_mipmap_get_width(bitmap, mipmap_index);
					height = bitmap_mipmap_get_height(bitmap, mipmap_index);
					if (TEST_FLAG(bitmap->flags, _bitmap_compressed_bit))
					{
						csmemcpy(
							destination,
							source,
							bitmap_mipmap_get_pixel_data_size(
								bitmap,
								mipmap_index) /
								NUMBER_OF_FACES_PER_CUBE);
					}
					else
					{
						switch (bitmap_format_get_bits_per_pixel(
							bitmap->format) / 8)
						{
						case 4:
							rasterizer_xbox_bitmap_swizzle2d_long(
								destination,
								source,
								width,
								height);
							break;

						case 2:
							rasterizer_xbox_bitmap_swizzle2d_word(
								destination,
								source,
								width,
								height);
							break;

						case 1:
							rasterizer_xbox_bitmap_swizzle2d_byte(
								destination,
								source,
								width,
								height);
							break;

						default:
							match_vassert(
								"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_bitmaps.c",
								0x13F,
								FALSE,
								"### ERROR uncompressed bitmap format does not have 1,2 or 4 bytes per pixel");
							break;
						}
					}

					if (rd_texture_unmap(
							bitmap_texture(bitmap),
							_rd_texture_cube,
							face_mapping_table[face_index],
							mipmap_index) && success)
					{
						success = TRUE;
					}
					else
					{
						success = FALSE;
						rasterizer_error(
							0,
							"IDirect3DCubeTexture8_UnlockRect((IDirect3DCubeTexture8*)bitmap->hardware_format, face_mapping_table[face_index], mipmap_index)");
					}
				}
				else
				{
					error(
						_error_silent,
						"### ERROR failed to lock surface");
					success = FALSE;
				}
			}
		}

		if (!success)
		{
			error(
				_error_silent,
				"### ERROR failed to change bitmap hardware format");
		}
	}

	return;
}

/* ---------- public code */

void rasterizer_bitmap_delete(
	struct bitmap_data *bitmap)
{
	texture_cache_bitmap_delete(bitmap);
	if (bitmap && bitmap->hardware_format)
	{
		rd_texture_free(bitmap_texture(bitmap));
		bitmap->hardware_format = XBOX_NULL;
	}

	return;
}

void rasterizer_bitmap_changed(
	struct bitmap_data *bitmap)
{
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_bitmaps.c",
		0x70,
		bitmap);

	rasterizer_globals.current_lock_operation = _rasterizer_lock_texture_changed;
	switch (bitmap->type)
	{
	case _bitmap_type_2d:
		rasterizer_bitmap_2d_changed(bitmap);
		break;

	case _bitmap_type_3d:
		rasterizer_bitmap_3d_changed(bitmap);
		break;

	case _bitmap_type_cube_map:
		rasterizer_bitmap_cm_changed(bitmap);
		break;

	default:
		match_vassert(
			"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_hardware_bitmaps.c",
			0x80,
			FALSE,
			"### ERROR unsupported bitmap type");
		break;
	}
	rasterizer_globals.current_lock_operation = _rasterizer_lock_none;

	return;
}
