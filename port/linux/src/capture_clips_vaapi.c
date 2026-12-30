/*
CAPTURE_CLIPS_VAAPI.C

Clips' H.264 on Linux (capture_clips_vaapi.h, for capture_clips.c): FFmpeg's
h264_vaapi, the GPU's own encoder (Intel's and AMD's drivers have one),
through VAAPI. libva is not linked: the system's is loaded the first time
it is needed (va_loader/va_loader.c), so the game starts without it.

The clips' device is the first render node, /dev/dri/renderD128 on, whose
driver lists an H.264 encoder (on a laptop with an NVIDIA card and an Intel
one, the Intel's), looked for once. Without libva, or without such a
driver (NVIDIA's own and nouveau have none), clips are FFmpeg's software
MPEG-4 Part 2, as before VAAPI; only without that too are they not on this
system (clips_vaapi_pick, capture_clips.c).

Each picture, converted to NV12 by capture_clips.c, is copied to a frame on
the GPU (av_hwframe_transfer_data: libva maps the surface) and encoded
there; nothing else changes from the other systems' encoders.
*/

#ifdef HALO_CLIPS_VAAPI

#include "capture_clips_vaapi.h"

#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_vaapi.h>

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* (va_loader.c's: whether the system's libva was found) */
int va_loader_loaded(void);

/* the render nodes looked at (as FFmpeg's own search: eight) */
#define RENDER_NODES 8

/* whether the device's driver lists an H.264 encoder: any of the profiles
h264_vaapi takes, with either encoding entry point (the low-power one is
the only one on some of Intel's) */
static int device_encodes(AVBufferRef *device)
{
	static const VAProfile wanted[] = { VAProfileH264High, VAProfileH264Main, VAProfileH264ConstrainedBaseline };
	AVVAAPIDeviceContext *vaapi = ((AVHWDeviceContext *)device->data)->hwctx;
	int profile_count = vaMaxNumProfiles(vaapi->display);
	int entrypoint_count = vaMaxNumEntrypoints(vaapi->display);
	VAProfile *profiles = profile_count > 0 ? calloc((size_t)profile_count, sizeof(*profiles)) : NULL;
	VAEntrypoint *entrypoints = entrypoint_count > 0 ? calloc((size_t)entrypoint_count, sizeof(*entrypoints)) : NULL;
	int listed = 0, found = 0, index, profile;

	if (profiles && entrypoints &&
		vaQueryConfigProfiles(vaapi->display, profiles, &listed) == VA_STATUS_SUCCESS)
	{
		for (profile = 0; profile < (int)(sizeof(wanted) / sizeof(wanted[0])) && !found; profile++)
		{
			int has = 0, count = 0;

			for (index = 0; index < listed && index < profile_count; index++)
				has |= profiles[index] == wanted[profile];
			if (!has || vaQueryConfigEntrypoints(vaapi->display, wanted[profile], entrypoints, &count) !=
				VA_STATUS_SUCCESS)
			{
				continue;
			}
			for (index = 0; index < count && index < entrypoint_count; index++)
				found |= entrypoints[index] == VAEntrypointEncSlice || entrypoints[index] == VAEntrypointEncSliceLP;
		}
	}
	free(profiles);
	free(entrypoints);
	return found;
}

AVBufferRef *clips_vaapi_find(const char *const *paths, char *name, int name_size, int *result)
{
	char node[32];
	int index;

	if (name_size > 0)
		name[0] = 0;
	*result = _clips_vaapi_no_libva;
	if (!va_loader_loaded())
		return NULL;
	*result = _clips_vaapi_no_encoder;
	for (index = 0; paths ? paths[index] != NULL : index < RENDER_NODES; index++)
	{
		const char *path = paths ? paths[index] : node;
		AVBufferRef *device = NULL;

		if (!paths)
			snprintf(node, sizeof(node), "/dev/dri/renderD%d", 128 + index);
		if (access(path, R_OK | W_OK) != 0)
			continue;
		if (av_hwdevice_ctx_create(&device, AV_HWDEVICE_TYPE_VAAPI, path, NULL, 0) < 0)
			continue;
		if (device_encodes(device))
		{
			if (name_size > 0)
				snprintf(name, (size_t)name_size, "%s", path);
			*result = _clips_vaapi_found;
			return device;
		}
		av_buffer_unref(&device);
	}
	return NULL;
}

static pthread_once_t clips_vaapi_once = PTHREAD_ONCE_INIT;
static AVBufferRef *clips_vaapi_found_device;
static char clips_vaapi_name[64];
static int clips_vaapi_why;

static void find_once(void)
{
	clips_vaapi_found_device = clips_vaapi_find(NULL, clips_vaapi_name, sizeof(clips_vaapi_name), &clips_vaapi_why);
}

AVBufferRef *clips_vaapi_device(void)
{
	pthread_once(&clips_vaapi_once, find_once);
	return clips_vaapi_found_device;
}

const char *clips_vaapi_device_name(void)
{
	pthread_once(&clips_vaapi_once, find_once);
	return clips_vaapi_name;
}

int clips_vaapi_result(void)
{
	pthread_once(&clips_vaapi_once, find_once);
	return clips_vaapi_why;
}

const char *clips_vaapi_pick(AVBufferRef *device, int result, const char *name, char *line, int line_size)
{
	if (device && result == _clips_vaapi_found && avcodec_find_encoder_by_name("h264_vaapi"))
	{
		snprintf(line, (size_t)line_size, "clips: H.264 (VAAPI, %s), up to 1920x1080 at 60 a second", name);
		return "h264_vaapi";
	}
	if (avcodec_find_encoder_by_name("mpeg4"))
	{
		snprintf(line, (size_t)line_size, "clips: MPEG-4 (software; %s)",
			result == _clips_vaapi_no_libva ? "no libva" : "no VAAPI H.264 encoder");
		return "mpeg4";
	}
	snprintf(line, (size_t)line_size, "clips: no VAAPI H.264 encoder and no software one: not on this system");
	return NULL;
}

int clips_vaapi_prepare(AVCodecContext *context, AVBufferRef *device)
{
	AVBufferRef *frames;
	AVHWFramesContext *pool;

	if (!device || !(frames = av_hwframe_ctx_alloc(device)))
		return 0;
	pool = (AVHWFramesContext *)frames->data;
	pool->format = AV_PIX_FMT_VAAPI;
	pool->sw_format = AV_PIX_FMT_NV12;
	pool->width = context->width;
	pool->height = context->height;
	/* (0: surfaces made as they are needed, as many as the encoder keeps) */
	pool->initial_pool_size = 0;
	if (av_hwframe_ctx_init(frames) < 0)
	{
		av_buffer_unref(&frames);
		return 0;
	}
	context->pix_fmt = AV_PIX_FMT_VAAPI;
	context->sw_pix_fmt = AV_PIX_FMT_NV12;
	av_buffer_unref(&context->hw_frames_ctx);
	context->hw_frames_ctx = frames;
	return 1;
}

int clips_vaapi_send(AVCodecContext *context, const AVFrame *picture)
{
	AVFrame *frame = av_frame_alloc();
	int result = AVERROR(ENOMEM);

	if (!frame)
		return result;
	result = av_hwframe_get_buffer(context->hw_frames_ctx, frame, 0);
	if (result >= 0)
		result = av_hwframe_transfer_data(frame, picture, 0);
	if (result >= 0)
		result = av_frame_copy_props(frame, picture);
	if (result >= 0)
		result = avcodec_send_frame(context, frame);
	av_frame_free(&frame);
	return result;
}

#endif
