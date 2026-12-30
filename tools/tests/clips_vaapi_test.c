/*
CLIPS_VAAPI_TEST.C

Runs port/linux/src/capture_clips_vaapi.c and the libva loader
(port/linux/src/va_loader/va_loader.c) over the build's FFmpeg, against
tools/tests/clips_vaapi_mock.c's stand-in for libva (MOCK_LIBVA, its path:
unset or missing, no libva), for tools/test_clips_vaapi.py.

	clips_vaapi_test find <device>
		clips_vaapi_find on that one device: "result=<0 found, 1 no libva,
		2 no encoder> name=<its path when found>"
	clips_vaapi_test pick <device>
		as find, then clips_vaapi_pick: "picked=<h264_vaapi|mpeg4|none>"
		and "line=<the log's line>"
	clips_vaapi_test encode <device> <pictures> <file.mp4>
		as capture_clips.c's encoder: h264_vaapi opened at 1280x720 and 60
		a second on the device, that many NV12 pictures sent, the packets
		taken, and written to an MP4 as a clip is: "opened=1",
		"packets=<n> keys=<n> extradata=<bytes>", "mock: <n> pictures
		encoded, luma <the first luma byte the stand-in last saw>",
		"written=1"
*/

#include "capture_clips_vaapi.h"

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (the loader's library, VA_LOADER_LIBVA: the stand-in's, or none) */
const char *mock_libva_path(void)
{
	const char *path = getenv("MOCK_LIBVA");

	return path && path[0] ? path : "/nonexistent/libva.so.2";
}

static int find(const char *device)
{
	const char *paths[] = { device, NULL };
	char name[64];
	int result;
	AVBufferRef *found = clips_vaapi_find(paths, name, sizeof(name), &result);

	printf("result=%d name=%s\n", result, name);
	av_buffer_unref(&found);
	return 0;
}

static int pick(const char *device)
{
	const char *paths[] = { device, NULL };
	char name[64], line[160];
	int result;
	AVBufferRef *found = clips_vaapi_find(paths, name, sizeof(name), &result);
	const char *picked = clips_vaapi_pick(found, result, name, line, sizeof(line));

	printf("picked=%s\nline=%s\n", picked ? picked : "none", line);
	av_buffer_unref(&found);
	return 0;
}

static int encode(const char *device, int pictures, const char *file)
{
	const char *paths[] = { device, NULL };
	char name[64];
	int result, index, packets = 0, keys = 0, written = 0;
	AVBufferRef *found = clips_vaapi_find(paths, name, sizeof(name), &result);
	const AVCodec *codec = avcodec_find_encoder_by_name("h264_vaapi");
	AVCodecContext *context;
	AVFrame *picture;
	AVPacket *packet;
	AVPacket **kept;
	AVFormatContext *output = NULL;

	if (!found || !codec)
	{
		printf("found=%d codec=%d\n", found != NULL, codec != NULL);
		return 1;
	}
	/* (capture_clips.c's video_open) */
	context = avcodec_alloc_context3(codec);
	context->width = 1280;
	context->height = 720;
	context->pix_fmt = AV_PIX_FMT_NV12;
	context->time_base = (AVRational){ 1, 60 };
	context->framerate = (AVRational){ 60, 1 };
	context->gop_size = 120;
	context->max_b_frames = 0;
	context->bit_rate = 8000000;
	context->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
	context->colorspace = AVCOL_SPC_BT709;
	context->color_primaries = AVCOL_PRI_BT709;
	context->color_trc = AVCOL_TRC_BT709;
	context->color_range = AVCOL_RANGE_MPEG;
	if (!clips_vaapi_prepare(context, found) || avcodec_open2(context, codec, NULL) < 0)
	{
		printf("opened=0\n");
		return 1;
	}
	printf("opened=1\n");
	/* (capture_clips.c's picture: NV12 in memory, one shade) */
	picture = av_frame_alloc();
	picture->format = AV_PIX_FMT_NV12;
	picture->width = context->width;
	picture->height = context->height;
	if (av_frame_get_buffer(picture, 0) < 0)
		return 1;
	memset(picture->data[0], 0x51, (size_t)picture->linesize[0] * (size_t)picture->height);
	memset(picture->data[1], 0x80, (size_t)picture->linesize[1] * (size_t)(picture->height / 2));
	kept = calloc((size_t)pictures + 64, sizeof(*kept));
	packet = av_packet_alloc();
	for (index = 0; index <= pictures; index++)
	{
		int sent;

		if (index < pictures)
		{
			picture->pts = index;
			sent = clips_vaapi_send(context, picture);
		}
		else
		{
			sent = avcodec_send_frame(context, NULL);
		}
		if (sent < 0)
		{
			printf("sent=%d at %d\n", sent, index);
			return 1;
		}
		while (avcodec_receive_packet(context, packet) == 0)
		{
			keys += (packet->flags & AV_PKT_FLAG_KEY) != 0;
			if (packets < pictures + 64)
				kept[packets] = av_packet_clone(packet);
			packets++;
			av_packet_unref(packet);
		}
	}
	printf("packets=%d keys=%d extradata=%d\n", packets, keys, context->extradata_size);
	{
		/* (the stand-in, already loaded by the loader) */
		void *mock = dlopen(mock_libva_path(), RTLD_NOW | RTLD_NOLOAD);
		unsigned long (*encoded)(void) = mock ? (unsigned long (*)(void))dlsym(mock, "mock_va_pictures") : NULL;
		int (*luma)(void) = mock ? (int (*)(void))dlsym(mock, "mock_va_last_luma") : NULL;

		if (encoded && luma)
			printf("mock: %lu pictures encoded, luma %d\n", encoded(), luma());
	}
	/* (capture_clips.c's save_main) */
	if (avformat_alloc_output_context2(&output, NULL, "mp4", file) >= 0 && output)
	{
		AVStream *stream = avformat_new_stream(output, NULL);

		if (stream && avcodec_parameters_from_context(stream->codecpar, context) >= 0 &&
			avio_open(&output->pb, file, AVIO_FLAG_WRITE) >= 0)
		{
			stream->time_base = context->time_base;
			written = avformat_write_header(output, NULL) >= 0;
			for (index = 0; written && index < packets && index < pictures + 64; index++)
			{
				kept[index]->stream_index = 0;
				av_packet_rescale_ts(kept[index], context->time_base, stream->time_base);
				written = av_interleaved_write_frame(output, kept[index]) >= 0;
			}
			written = written && av_write_trailer(output) >= 0;
			avio_closep(&output->pb);
		}
		avformat_free_context(output);
	}
	printf("written=%d\n", written);
	for (index = 0; index < packets && index < pictures + 64; index++)
		av_packet_free(&kept[index]);
	free(kept);
	av_packet_free(&packet);
	av_frame_free(&picture);
	avcodec_free_context(&context);
	av_buffer_unref(&found);
	return written ? 0 : 1;
}

int main(int argc, char **argv)
{
	if (argc == 3 && !strcmp(argv[1], "find"))
		return find(argv[2]);
	if (argc == 3 && !strcmp(argv[1], "pick"))
		return pick(argv[2]);
	if (argc == 5 && !strcmp(argv[1], "encode"))
		return encode(argv[2], atoi(argv[3]), argv[4]);
	fprintf(stderr, "usage: clips_vaapi_test find <device> | encode <device> <pictures> <file.mp4>\n");
	return 2;
}
