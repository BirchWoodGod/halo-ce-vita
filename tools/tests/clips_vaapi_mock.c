/*
CLIPS_VAAPI_MOCK.C

A stand-in for libva.so.2 and libva-drm.so.2, for tools/test_clips_vaapi.py:
one display that says it has a driver, and as much of a driver as FFmpeg's
h264_vaapi needs to open and encode (surfaces in memory, any buffer kept,
coded buffers that hold a few made-up bytes), the way a GPU's driver would
answer. Built as a shared library and loaded by port/linux/src/va_loader's
loader in its place.

	MOCK_VA_ENCODER=1    the driver lists H.264 High with VAEntrypointEncSlice
	MOCK_VA_ENCODER=lp   ... with VAEntrypointEncSliceLP alone
	(unset)              decoding only (VAEntrypointVLD), as nouveau's
	MOCK_VA_NO_DISPLAY=1 vaGetDisplayDRM has no display for the device

It has no vaMapBuffer2 (libva before 2.21), so FFmpeg's maps go through the
loader's fallback to vaMapBuffer.
*/

#include <va/va.h>
#include <va/va_drm.h>
#include <va/va_enc_h264.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MOCK_SURFACES 256
#define MOCK_BUFFERS 4096

struct mock_surface
{
	int used;
	unsigned int width, height;
	unsigned char *pixels;
};

struct mock_buffer
{
	int used;
	VABufferType type;
	unsigned int size;
	unsigned char *data;
	/* (a derived image's: the surface's pixels, not its own) */
	int borrowed;
};

static struct mock_surface surfaces[MOCK_SURFACES];
static struct mock_buffer buffers[MOCK_BUFFERS];
static int display_token;
static unsigned long pictures_encoded;
/* the first luma byte of the last surface written through a derived image
(the test's pictures are one shade: it shows they reached the GPU's frame) */
static int last_luma = -1;

static const char *mode(void)
{
	const char *value = getenv("MOCK_VA_ENCODER");

	return value ? value : "";
}

VADisplay vaGetDisplayDRM(int fd)
{
	(void)fd;
	return getenv("MOCK_VA_NO_DISPLAY") ? NULL : (VADisplay)&display_token;
}

VAStatus vaInitialize(VADisplay dpy, int *major_version, int *minor_version)
{
	(void)dpy;
	*major_version = 1;
	*minor_version = 22;
	return VA_STATUS_SUCCESS;
}

VAStatus vaTerminate(VADisplay dpy)
{
	(void)dpy;
	return VA_STATUS_SUCCESS;
}

/* (the test's: what the stand-in saw) */
unsigned long mock_va_pictures(void)
{
	return pictures_encoded;
}

int mock_va_last_luma(void)
{
	return last_luma;
}

VAMessageCallback vaSetErrorCallback(VADisplay dpy, VAMessageCallback callback, void *user_context)
{
	(void)dpy, (void)callback, (void)user_context;
	return NULL;
}

VAMessageCallback vaSetInfoCallback(VADisplay dpy, VAMessageCallback callback, void *user_context)
{
	(void)dpy, (void)callback, (void)user_context;
	return NULL;
}

const char *vaErrorStr(VAStatus error_status)
{
	return error_status == VA_STATUS_SUCCESS ? "success" : "mock error";
}

const char *vaProfileStr(VAProfile profile)
{
	(void)profile;
	return "mock profile";
}

const char *vaEntrypointStr(VAEntrypoint entrypoint)
{
	(void)entrypoint;
	return "mock entrypoint";
}

const char *vaQueryVendorString(VADisplay dpy)
{
	(void)dpy;
	return "Mock VAAPI driver for tests";
}

int vaMaxNumProfiles(VADisplay dpy)
{
	(void)dpy;
	return 4;
}

int vaMaxNumEntrypoints(VADisplay dpy)
{
	(void)dpy;
	return 4;
}

int vaMaxNumImageFormats(VADisplay dpy)
{
	(void)dpy;
	return 1;
}

static VAImageFormat nv12_format(void)
{
	VAImageFormat format;

	memset(&format, 0, sizeof(format));
	format.fourcc = VA_FOURCC_NV12;
	format.byte_order = VA_LSB_FIRST;
	format.bits_per_pixel = 12;
	return format;
}

VAStatus vaQueryImageFormats(VADisplay dpy, VAImageFormat *format_list, int *num_formats)
{
	(void)dpy;
	format_list[0] = nv12_format();
	*num_formats = 1;
	return VA_STATUS_SUCCESS;
}

VAStatus vaQueryConfigProfiles(VADisplay dpy, VAProfile *profile_list, int *num_profiles)
{
	(void)dpy;
	profile_list[0] = VAProfileH264Main;
	profile_list[1] = VAProfileH264High;
	profile_list[2] = VAProfileH264ConstrainedBaseline;
	*num_profiles = 3;
	return VA_STATUS_SUCCESS;
}

VAStatus vaQueryConfigEntrypoints(VADisplay dpy, VAProfile profile, VAEntrypoint *entrypoint_list,
	int *num_entrypoints)
{
	int count = 0;

	(void)dpy, (void)profile;
	entrypoint_list[count++] = VAEntrypointVLD;
	if (!strcmp(mode(), "1"))
		entrypoint_list[count++] = VAEntrypointEncSlice;
	else if (!strcmp(mode(), "lp"))
		entrypoint_list[count++] = VAEntrypointEncSliceLP;
	*num_entrypoints = count;
	return VA_STATUS_SUCCESS;
}

VAStatus vaGetConfigAttributes(VADisplay dpy, VAProfile profile, VAEntrypoint entrypoint, VAConfigAttrib *attrib_list,
	int num_attribs)
{
	int index;

	(void)dpy, (void)profile, (void)entrypoint;
	for (index = 0; index < num_attribs; index++)
	{
		switch (attrib_list[index].type)
		{
		case VAConfigAttribRTFormat:
			attrib_list[index].value = VA_RT_FORMAT_YUV420;
			break;
		case VAConfigAttribRateControl:
			attrib_list[index].value = VA_RC_CQP | VA_RC_CBR | VA_RC_VBR;
			break;
		case VAConfigAttribEncPackedHeaders:
			attrib_list[index].value = VA_ENC_PACKED_HEADER_SEQUENCE | VA_ENC_PACKED_HEADER_PICTURE |
				VA_ENC_PACKED_HEADER_SLICE | VA_ENC_PACKED_HEADER_MISC;
			break;
		case VAConfigAttribEncMaxRefFrames:
			attrib_list[index].value = 1 | (1 << 16);
			break;
		default:
			attrib_list[index].value = VA_ATTRIB_NOT_SUPPORTED;
			break;
		}
	}
	return VA_STATUS_SUCCESS;
}

VAStatus vaCreateConfig(VADisplay dpy, VAProfile profile, VAEntrypoint entrypoint, VAConfigAttrib *attrib_list,
	int num_attribs, VAConfigID *config_id)
{
	(void)dpy, (void)profile, (void)attrib_list, (void)num_attribs;
	if (entrypoint != VAEntrypointEncSlice && entrypoint != VAEntrypointEncSliceLP && entrypoint != VAEntrypointVLD)
		return VA_STATUS_ERROR_UNSUPPORTED_ENTRYPOINT;
	*config_id = 1;
	return VA_STATUS_SUCCESS;
}

VAStatus vaDestroyConfig(VADisplay dpy, VAConfigID config_id)
{
	(void)dpy, (void)config_id;
	return VA_STATUS_SUCCESS;
}

VAStatus vaQuerySurfaceAttributes(VADisplay dpy, VAConfigID config, VASurfaceAttrib *attrib_list,
	unsigned int *num_attribs)
{
	static const struct
	{
		VASurfaceAttribType type;
		int value;
	} listed[] = {
		{ VASurfaceAttribPixelFormat, VA_FOURCC_NV12 },
		{ VASurfaceAttribMinWidth, 16 },
		{ VASurfaceAttribMinHeight, 16 },
		{ VASurfaceAttribMaxWidth, 4096 },
		{ VASurfaceAttribMaxHeight, 4096 },
	};
	unsigned int index, count = sizeof(listed) / sizeof(listed[0]);

	(void)dpy, (void)config;
	if (attrib_list)
	{
		if (*num_attribs < count)
			return VA_STATUS_ERROR_MAX_NUM_EXCEEDED;
		for (index = 0; index < count; index++)
		{
			memset(&attrib_list[index], 0, sizeof(attrib_list[index]));
			attrib_list[index].type = listed[index].type;
			attrib_list[index].flags = VA_SURFACE_ATTRIB_GETTABLE;
			attrib_list[index].value.type = VAGenericValueTypeInteger;
			attrib_list[index].value.value.i = listed[index].value;
		}
	}
	*num_attribs = count;
	return VA_STATUS_SUCCESS;
}

VAStatus vaCreateSurfaces(VADisplay dpy, unsigned int format, unsigned int width, unsigned int height,
	VASurfaceID *surface_list, unsigned int num_surfaces, VASurfaceAttrib *attrib_list, unsigned int num_attribs)
{
	unsigned int made = 0, index;

	(void)dpy, (void)attrib_list, (void)num_attribs;
	if (format != VA_RT_FORMAT_YUV420)
		return VA_STATUS_ERROR_UNSUPPORTED_RT_FORMAT;
	for (index = 1; index < MOCK_SURFACES && made < num_surfaces; index++)
	{
		if (surfaces[index].used)
			continue;
		surfaces[index].pixels = calloc((size_t)width * height * 3 / 2, 1);
		if (!surfaces[index].pixels)
			return VA_STATUS_ERROR_ALLOCATION_FAILED;
		surfaces[index].used = 1;
		surfaces[index].width = width;
		surfaces[index].height = height;
		surface_list[made++] = index;
	}
	return made == num_surfaces ? VA_STATUS_SUCCESS : VA_STATUS_ERROR_ALLOCATION_FAILED;
}

VAStatus vaDestroySurfaces(VADisplay dpy, VASurfaceID *surface_list, int num_surfaces)
{
	int index;

	(void)dpy;
	for (index = 0; index < num_surfaces; index++)
	{
		if (surface_list[index] < MOCK_SURFACES)
		{
			free(surfaces[surface_list[index]].pixels);
			memset(&surfaces[surface_list[index]], 0, sizeof(surfaces[0]));
		}
	}
	return VA_STATUS_SUCCESS;
}

VAStatus vaCreateContext(VADisplay dpy, VAConfigID config_id, int picture_width, int picture_height, int flag,
	VASurfaceID *render_targets, int num_render_targets, VAContextID *context)
{
	(void)dpy, (void)config_id, (void)flag, (void)render_targets, (void)num_render_targets;
	printf("mock: context %dx%d\n", picture_width, picture_height);
	*context = 1;
	return VA_STATUS_SUCCESS;
}

VAStatus vaDestroyContext(VADisplay dpy, VAContextID context)
{
	(void)dpy, (void)context;
	return VA_STATUS_SUCCESS;
}

static VABufferID buffer_new(VABufferType type, unsigned int size, unsigned char *borrowed)
{
	VABufferID index;

	for (index = 1; index < MOCK_BUFFERS; index++)
	{
		if (buffers[index].used)
			continue;
		buffers[index].data = borrowed ? borrowed : calloc(size ? size : 1, 1);
		if (!buffers[index].data)
			return VA_INVALID_ID;
		buffers[index].used = 1;
		buffers[index].type = type;
		buffers[index].size = size;
		buffers[index].borrowed = borrowed != NULL;
		return index;
	}
	return VA_INVALID_ID;
}

VAStatus vaCreateBuffer(VADisplay dpy, VAContextID context, VABufferType type, unsigned int size,
	unsigned int num_elements, void *data, VABufferID *buf_id)
{
	unsigned int total = size * num_elements;

	(void)dpy, (void)context;
	/* (a coded buffer: its segment, then its bytes) */
	if (type == VAEncCodedBufferType)
		total += sizeof(VACodedBufferSegment);
	*buf_id = buffer_new(type, total, NULL);
	if (*buf_id == VA_INVALID_ID)
		return VA_STATUS_ERROR_ALLOCATION_FAILED;
	if (data)
		memcpy(buffers[*buf_id].data, data, total);
	return VA_STATUS_SUCCESS;
}

VAStatus vaDestroyBuffer(VADisplay dpy, VABufferID buffer_id)
{
	(void)dpy;
	if (buffer_id >= MOCK_BUFFERS || !buffers[buffer_id].used)
		return VA_STATUS_ERROR_INVALID_BUFFER;
	if (!buffers[buffer_id].borrowed)
		free(buffers[buffer_id].data);
	memset(&buffers[buffer_id], 0, sizeof(buffers[0]));
	return VA_STATUS_SUCCESS;
}

VAStatus vaMapBuffer(VADisplay dpy, VABufferID buf_id, void **pbuf)
{
	struct mock_buffer *buffer;

	(void)dpy;
	if (buf_id >= MOCK_BUFFERS || !buffers[buf_id].used)
		return VA_STATUS_ERROR_INVALID_BUFFER;
	buffer = &buffers[buf_id];
	if (buffer->type == VAEncCodedBufferType)
	{
		/* (a picture's: an Annex B slice of a few bytes) */
		static const unsigned char slice[] = { 0, 0, 0, 1, 0x65, 0x88, 0x84, 0x00, 0x33, 0xff };
		VACodedBufferSegment *segment = (VACodedBufferSegment *)buffer->data;
		unsigned char *bytes = buffer->data + sizeof(*segment);

		memset(segment, 0, sizeof(*segment));
		memcpy(bytes, slice, sizeof(slice));
		segment->size = sizeof(slice);
		segment->buf = bytes;
		segment->next = NULL;
	}
	*pbuf = buffer->data;
	return VA_STATUS_SUCCESS;
}

VAStatus vaUnmapBuffer(VADisplay dpy, VABufferID buf_id)
{
	(void)dpy;
	return buf_id < MOCK_BUFFERS && buffers[buf_id].used ? VA_STATUS_SUCCESS : VA_STATUS_ERROR_INVALID_BUFFER;
}

VAStatus vaBeginPicture(VADisplay dpy, VAContextID context, VASurfaceID render_target)
{
	(void)dpy, (void)context;
	return render_target < MOCK_SURFACES && surfaces[render_target].used ? VA_STATUS_SUCCESS :
		VA_STATUS_ERROR_INVALID_SURFACE;
}

VAStatus vaRenderPicture(VADisplay dpy, VAContextID context, VABufferID *buffer_list, int num_buffers)
{
	int index;

	(void)dpy, (void)context;
	for (index = 0; index < num_buffers; index++)
	{
		if (buffer_list[index] >= MOCK_BUFFERS || !buffers[buffer_list[index]].used)
			return VA_STATUS_ERROR_INVALID_BUFFER;
	}
	return VA_STATUS_SUCCESS;
}

VAStatus vaEndPicture(VADisplay dpy, VAContextID context)
{
	(void)dpy, (void)context;
	pictures_encoded++;
	return VA_STATUS_SUCCESS;
}

VAStatus vaSyncSurface(VADisplay dpy, VASurfaceID render_target)
{
	(void)dpy, (void)render_target;
	return VA_STATUS_SUCCESS;
}

static VAImage image_of(VASurfaceID surface, VABufferID buffer)
{
	VAImage image;

	memset(&image, 0, sizeof(image));
	image.image_id = buffer;
	image.format = nv12_format();
	image.buf = buffer;
	image.width = (uint16_t)surfaces[surface].width;
	image.height = (uint16_t)surfaces[surface].height;
	image.data_size = surfaces[surface].width * surfaces[surface].height * 3 / 2;
	image.num_planes = 2;
	image.pitches[0] = image.pitches[1] = surfaces[surface].width;
	image.offsets[1] = surfaces[surface].width * surfaces[surface].height;
	return image;
}

/* (a surface's own memory, as Intel's and AMD's drivers map theirs) */
VAStatus vaDeriveImage(VADisplay dpy, VASurfaceID surface, VAImage *image)
{
	VABufferID buffer;

	(void)dpy;
	if (surface >= MOCK_SURFACES || !surfaces[surface].used)
		return VA_STATUS_ERROR_INVALID_SURFACE;
	buffer = buffer_new(VAImageBufferType, surfaces[surface].width * surfaces[surface].height * 3 / 2,
		surfaces[surface].pixels);
	if (buffer == VA_INVALID_ID)
		return VA_STATUS_ERROR_ALLOCATION_FAILED;
	*image = image_of(surface, buffer);
	return VA_STATUS_SUCCESS;
}

VAStatus vaCreateImage(VADisplay dpy, VAImageFormat *format, int width, int height, VAImage *image)
{
	(void)dpy, (void)format, (void)width, (void)height, (void)image;
	return VA_STATUS_ERROR_UNIMPLEMENTED;
}

VAStatus vaDestroyImage(VADisplay dpy, VAImageID image)
{
	if (image < MOCK_BUFFERS && buffers[image].used && buffers[image].borrowed)
		last_luma = buffers[image].data[0];
	return vaDestroyBuffer(dpy, image);
}

VAStatus vaPutImage(VADisplay dpy, VASurfaceID surface, VAImageID image, int src_x, int src_y, unsigned int src_width,
	unsigned int src_height, int dest_x, int dest_y, unsigned int dest_width, unsigned int dest_height)
{
	(void)dpy, (void)surface, (void)image, (void)src_x, (void)src_y, (void)src_width, (void)src_height, (void)dest_x,
		(void)dest_y, (void)dest_width, (void)dest_height;
	return VA_STATUS_ERROR_UNIMPLEMENTED;
}

VAStatus vaGetImage(VADisplay dpy, VASurfaceID surface, int x, int y, unsigned int width, unsigned int height,
	VAImageID image)
{
	(void)dpy, (void)surface, (void)x, (void)y, (void)width, (void)height, (void)image;
	return VA_STATUS_ERROR_UNIMPLEMENTED;
}
