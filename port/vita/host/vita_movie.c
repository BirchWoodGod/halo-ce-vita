/*
VITA_MOVIE.C

The game's Bink movies (the intro before the first mission, the credits,
the attract videos) played by the Vita's own video player (SceAvPlayer)
from H.264 copies made once from the disc's .bik files (the Bink codec is
proprietary; ffmpeg converts it). The video frames come out in NV12 (a Y
plane, then interleaved chroma, both 16-aligned) and are converted for the
game's X8R8G8B8 movie texture; the sound goes to a BGM port from a thread
of its own. One movie at a time, as the game plays them.

Any size the decoder gives (up to 960x544, the Vita's own screen) is taken:
the frame's rows are found apart by the width padded to 16, or - for a width
that is not a multiple of 64, where the hardware decoder may pad further
(an 848x480 copy showed black on the Vita while 640 and 960 wide ones
played) - by what the picture says (vita_movie_detect_pitch), and the rows
the decoder adds to fill its last 16-pixel macroblock (640x360 decodes to
640x368) are cut by the picture size the file gives. bink_playback.c scales
the picture to fit the screen at its display shape.
*/

#include <psp2/audioout.h>
#include <psp2/avplayer.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/sysmodule.h>

#include <malloc.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif

#include "vita_host.h"

#define ALIGN(value, alignment) (((value) + (alignment) - 1) & ~((alignment) - 1))

static struct
{
	SceAvPlayerHandle player;
	int open;
	volatile int audio_running;
	SceUID audio_thread;
	int audio_port;
	unsigned int audio_grain;
	/* the latest video frame, and whether it was taken by the game */
	SceAvPlayerFrameInfo frame;
	int frame_valid;
	int frame_pending;
	/* the picture's size, as the game is told it (the decoded frame less
	the decoder's padding rows) */
	unsigned long width, height;
	/* the display shape (vita_movie_display_aspect) */
	float aspect;
	/* the bytes between two of the frame's luma rows, and whether that was
	settled (vita_movie_copy) */
	unsigned long pitch;
	int pitch_settled;
	unsigned int pitch_frames;
	/* frames copied */
	unsigned int copies;
	/* held (paused) from its first frame until the game draws it, and
	its sound kept quiet until then (vita_movie_open, vita_movie_copy) */
	int held;
	volatile int shown;
	unsigned long long opened_us;
	/* a frame came from the player since the open (vita_movie_poll) */
	int pictured;
} movie;

/* a movie with no picture this long after its open is stopped (skipped) */
#define MOVIE_NO_PICTURE_US 4000000ull

/* the decoder's frame memory (movie_allocate_frame): how much of it can be
read from a frame's address on */
#define MAXIMUM_FRAME_BLOCKS 32
static struct
{
	unsigned long base, size;
} frame_blocks[MAXIMUM_FRAME_BLOCKS];

static unsigned long frame_room(const void *address)
{
	unsigned long index;

	for (index = 0; index < MAXIMUM_FRAME_BLOCKS; index++)
		if (frame_blocks[index].size && (unsigned long)address >= frame_blocks[index].base &&
			(unsigned long)address < frame_blocks[index].base + frame_blocks[index].size)
			return frame_blocks[index].base + frame_blocks[index].size - (unsigned long)address;
	return 0;
}

/* ---------- the player's memory */

/* the player's own allocations (its state, the demuxer's buffers): the C
heap's, else - the C heap full or too broken up, as on beta.2's main menu
after a long session (Oct 8: newlib's 48 MB had ~6 MB left by the menus,
and sceAvPlayerInit, which says nothing but NULL, failed for each attract
movie) - whole pages of a memory block of their own, at most
MAXIMUM_OWN_BLOCKS of them at a time; the counts for the log */
#define MAXIMUM_OWN_BLOCKS 64
#define MAXIMUM_OWN_BLOCK_SIZE (32u << 20)
static struct
{
	void *base;
	SceUID block;
	unsigned long size;
} own_blocks[MAXIMUM_OWN_BLOCKS];
static pthread_mutex_t own_blocks_lock = PTHREAD_MUTEX_INITIALIZER;
static struct
{
	unsigned int own_blocks, own_kilobytes, refused;
	unsigned long largest_refused;
	/* (Warthog) for the log's "movie: memory" line at a movie's close: the
	C heap in use before the open and once the movie plays (the player's
	own allocations are most of the difference); what the player holds now
	and held at most in blocks of its own and in contiguous memory for the
	decoder's frames */
	long heap_before, heap_playing;
	unsigned long own_bytes, own_peak, frame_bytes, frame_peak, frame_count;
} movie_memory;

static void movie_memory_add(unsigned long *bytes, unsigned long *peak, unsigned long size)
{
	unsigned long now = __atomic_add_fetch(bytes, size, __ATOMIC_RELAXED);

	/* (a peak missed between two threads is a log figure a little low) */
	if (now > *peak)
		*peak = now;
}

static void *movie_allocate(void *argument, uint32_t alignment, uint32_t size)
{
	void *pointer;
	unsigned int index;

	(void)argument;
	if (alignment < 16)
		alignment = 16;
	pointer = memalign(alignment, size);
	if (pointer || !size)
		return pointer;
	pthread_mutex_lock(&own_blocks_lock);
	/* (a block's pages are 4 KB aligned) */
	for (index = 0; index < MAXIMUM_OWN_BLOCKS && alignment <= 0x1000 && size <= MAXIMUM_OWN_BLOCK_SIZE; index++)
	{
		SceUID block;
		void *base = NULL;

		if (own_blocks[index].base)
			continue;
		block = sceKernelAllocMemBlock("movie player", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, ALIGN(size, 0x1000), NULL);
		if (block >= 0 && sceKernelGetMemBlockBase(block, &base) >= 0 && base)
		{
			own_blocks[index].base = base;
			own_blocks[index].block = block;
			own_blocks[index].size = ALIGN(size, 0x1000);
			movie_memory_add(&movie_memory.own_bytes, &movie_memory.own_peak, ALIGN(size, 0x1000));
			movie_memory.own_blocks++;
			movie_memory.own_kilobytes += ALIGN(size, 0x1000) / 1024;
			pointer = base;
		}
		else if (block >= 0)
			sceKernelFreeMemBlock(block);
		break;
	}
	if (!pointer)
	{
		movie_memory.refused++;
		if (size > movie_memory.largest_refused)
			movie_memory.largest_refused = size;
	}
	pthread_mutex_unlock(&own_blocks_lock);
	return pointer;
}

static void movie_free(void *argument, void *pointer)
{
	unsigned int index;

	(void)argument;
	if (!pointer)
		return;
	pthread_mutex_lock(&own_blocks_lock);
	for (index = 0; index < MAXIMUM_OWN_BLOCKS; index++)
	{
		if (own_blocks[index].base == pointer)
		{
			sceKernelFreeMemBlock(own_blocks[index].block);
			__atomic_sub_fetch(&movie_memory.own_bytes, own_blocks[index].size, __ATOMIC_RELAXED);
			own_blocks[index].base = NULL;
			pthread_mutex_unlock(&own_blocks_lock);
			return;
		}
	}
	pthread_mutex_unlock(&own_blocks_lock);
	free(pointer);
}

/* the decoder's frames: physically contiguous memory (the hardware decoder
writes it; the CPU reads it for the conversion). The Vita refuses an
explicit alignment for the contiguous main-memory type (INVALID_ARGUMENT,
which Vita3K accepts): that type is asked for in whole megabytes, which it
aligns itself, and video memory with a 256 KB alignment is the fallback, as
the Vita's other video players allocate it */
static void *movie_allocate_frame(void *argument, uint32_t alignment, uint32_t size)
{
	SceKernelAllocMemBlockOpt options;
	SceUID block;
	void *base = NULL;
	unsigned long allocated = ALIGN(size, 0x100000);
	char message[128];

	(void)argument;
	if (alignment <= 0x100000)
		block = sceKernelAllocMemBlock("movie frame", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW, allocated, NULL);
	else
		block = -1;
	if (block < 0)
	{
		SceUID first = block;

		if (alignment < 0x40000)
			alignment = 0x40000;
		memset(&options, 0, sizeof(options));
		options.size = sizeof(options);
		options.attr = SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_ALIGNMENT;
		options.alignment = alignment;
		allocated = ALIGN(size, alignment);
		block = sceKernelAllocMemBlock("movie frame", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, allocated, &options);
		snprintf(message, sizeof(message), "movie: a %u byte frame in video memory (contiguous main memory: 0x%08x): 0x%08x",
			(unsigned)size, (unsigned)first, (unsigned)block);
		vita_host_log(message);
	}
	if (block < 0)
		return NULL;
	sceKernelGetMemBlockBase(block, &base);
	movie_memory_add(&movie_memory.frame_bytes, &movie_memory.frame_peak, allocated);
	movie_memory.frame_count++;
	{
		unsigned long index;

		for (index = 0; index < MAXIMUM_FRAME_BLOCKS; index++)
			if (!frame_blocks[index].size)
			{
				frame_blocks[index].base = (unsigned long)base;
				frame_blocks[index].size = allocated;
				break;
			}
	}
	return base;
}

static void movie_free_frame(void *argument, void *pointer)
{
	SceUID block;

	(void)argument;
	{
		unsigned long index;

		for (index = 0; index < MAXIMUM_FRAME_BLOCKS; index++)
			if (frame_blocks[index].base == (unsigned long)pointer && frame_blocks[index].size)
			{
				__atomic_sub_fetch(&movie_memory.frame_bytes, frame_blocks[index].size, __ATOMIC_RELAXED);
				frame_blocks[index].size = 0;
			}
	}
	block = sceKernelFindMemBlockByAddr(pointer, 0);
	if (block >= 0)
		sceKernelFreeMemBlock(block);
}

/* ---------- sound */

static int audio_thread(SceSize arguments_size, void *arguments)
{
	(void)arguments_size;
	(void)arguments;
	while (movie.audio_running)
	{
		SceAvPlayerFrameInfo frame;

		if (movie.player && sceAvPlayerGetAudioData(movie.player, &frame) && frame.pData)
		{
			unsigned int channels = frame.details.audio.channelCount ? frame.details.audio.channelCount : 2;
			unsigned int grain = frame.details.audio.size / (2 * channels);

			if (movie.audio_port < 0 || grain != movie.audio_grain)
			{
				if (movie.audio_port >= 0)
					sceAudioOutReleasePort(movie.audio_port);
				movie.audio_grain = grain;
				movie.audio_port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, (int)grain,
					(int)frame.details.audio.sampleRate, channels == 1 ? SCE_AUDIO_OUT_MODE_MONO : SCE_AUDIO_OUT_MODE_STEREO);
				if (movie.audio_port < 0)
				{
					char message[96];

					snprintf(message, sizeof(message), "movie: no audio port (%u samples at %u Hz): 0x%08x", grain,
						(unsigned)frame.details.audio.sampleRate, (unsigned)movie.audio_port);
					vita_host_log(message);
				}
			}
			/* (before the first picture is drawn, the sound the player
			gave while it started is let go, not played: picture and sound
			start together, vita_movie_copy) */
			if (movie.audio_port >= 0 && movie.shown)
				sceAudioOutOutput(movie.audio_port, frame.pData);
		}
		else
			sceKernelDelayThread(1000);
	}
	return sceKernelExitDeleteThread(0);
}

/* ---------- the movies' files

An MP4 is looked for in the data folder's movies/, then in Halo CE Vita's
(ux0:data/haloce-vita/movies/, read where it is, as its maps are: a player
who made the copies for that app has nothing to do again). */
#define HCV_MOVIES_FOLDER "ux0:data/haloce-vita/movies"

static int movie_folder(unsigned int index, char *folder, size_t size)
{
	if (index == 0)
		snprintf(folder, size, "%s/movies", vita_host_data_directory());
	else if (index == 1)
		snprintf(folder, size, "%s", HCV_MOVIES_FOLDER);
	else
		return 0;
	return 1;
}

int vita_movie_find(const char *name, int length, char *path, unsigned long size)
{
	char folder[160];
	unsigned int index;

	for (index = 0; movie_folder(index, folder, sizeof(folder)); index++)
	{
		SceIoStat stat;

		snprintf(path, size, "%s/%.*s.mp4", folder, length, name);
		if (sceIoGetstat(path, &stat) >= 0)
			return 1;
	}
	/* (not found: the first folder's path, for the log) */
	movie_folder(0, folder, sizeof(folder));
	snprintf(path, size, "%s/%.*s.mp4", folder, length, name);
	return 0;
}

/* The game looks for d:\\bink\\<movie>.bik before it opens a movie, and
the Vita plays the MP4 in its place (bink_vita.c): an empty .bik stands in
for each MP4 found, so a movie copied in plays. A stand-in whose MP4 went
(the movies folder deleted or renamed: the movies are optional) goes too,
so the game skips that movie as one it does not have rather than trying to
open it. Without any MP4 nothing is made. */
#define MOVIE_STAND_IN "mp4 stand-in"

static void movie_stand_ins_remove_stale(const char *bink)
{
	SceUID directory = sceIoDopen(bink);
	SceIoDirent entry;
	/* (the names first, then the removals: not while the folder is read) */
	char stale[16][64];
	int stale_count = 0, index;

	if (directory < 0)
		return;
	memset(&entry, 0, sizeof(entry));
	while (sceIoDread(directory, &entry) > 0)
	{
		size_t length = strlen(entry.d_name);

		if (length > 4 && length < sizeof(stale[0]) && strcasecmp(entry.d_name + length - 4, ".bik") == 0 &&
			entry.d_stat.st_size == sizeof(MOVIE_STAND_IN) - 1 && stale_count < 16)
		{
			char path[256];

			if (!vita_movie_find(entry.d_name, (int)(length - 4), path, sizeof(path)))
				snprintf(stale[stale_count++], sizeof(stale[0]), "%s", entry.d_name);
		}
		memset(&entry, 0, sizeof(entry));
	}
	sceIoDclose(directory);
	for (index = 0; index < stale_count; index++)
	{
		char path[256], message[192];

		snprintf(path, sizeof(path), "%s/%.63s", bink, stale[index]);
		sceIoRemove(path);
		snprintf(message, sizeof(message), "movie: %.63s has no MP4 now; its stand-in removed (the movie is skipped)",
			stale[index]);
		vita_host_log(message);
	}
}

void vita_movie_stand_ins(void)
{
	char bink[160], folder[160], message[256];
	unsigned int index;

	snprintf(bink, sizeof(bink), "%s/bink", vita_host_data_directory());
	movie_stand_ins_remove_stale(bink);
	for (index = 0; movie_folder(index, folder, sizeof(folder)); index++)
	{
		SceUID directory = sceIoDopen(folder);
		SceIoDirent entry;
		unsigned int movies = 0;

		if (directory < 0)
			continue;
		memset(&entry, 0, sizeof(entry));
		while (sceIoDread(directory, &entry) > 0)
		{
			size_t length = strlen(entry.d_name);
			char path[320];
			SceIoStat stat;

			if (length > 4 && strcasecmp(entry.d_name + length - 4, ".mp4") == 0 && length < 100)
			{
				if (!movies++)
					sceIoMkdir(bink, 0777);
				snprintf(path, sizeof(path), "%s/%.*s.bik", bink, (int)(length - 4), entry.d_name);
				if (sceIoGetstat(path, &stat) < 0)
				{
					SceUID file = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT, 0666);

					if (file >= 0)
					{
						sceIoWrite(file, MOVIE_STAND_IN, sizeof(MOVIE_STAND_IN) - 1);
						sceIoClose(file);
					}
				}
			}
			memset(&entry, 0, sizeof(entry));
		}
		sceIoDclose(directory);
		snprintf(message, sizeof(message), "movie: %u in %s", movies, folder);
		vita_host_log(message);
	}
}

/* ---------- the movie */

/* why the last open failed: 0 it did not, 1 no file (for good), 2 the
player failed (for now: vita_movie_open_failed_for_now) */
static int open_failure;

int vita_movie_open_failed_for_now(void)
{
	return open_failure == 2;
}

int vita_movie_open(const char *path, unsigned long *width, unsigned long *height)
{
	SceAvPlayerInitData initialize;
	unsigned int wait;
	char message[256];

	if (movie.open)
		vita_movie_close();
	memset(&movie, 0, sizeof(movie));
	movie.audio_port = -1;
	open_failure = 1;
	{
		/* (the player's module, once) */
		static int loaded;

		if (!loaded)
		{
			sceSysmoduleLoadModule(SCE_SYSMODULE_AVPLAYER);
			loaded = 1;
		}
	}
	{
		/* (no movie file: the game skips the movie, as for a missing .bik) */
		FILE *file = fopen(path, "rb");

		if (!file)
		{
			snprintf(message, sizeof(message), "movie: %s not found (the movies are optional: see port/vita/README)", path);
			vita_host_log(message);
			return -1;
		}
		fclose(file);
	}
	movie_memory.heap_before = movie_memory.heap_playing = (long)mallinfo().uordblks;
	memset(&initialize, 0, sizeof(initialize));
	initialize.memoryReplacement.allocate = movie_allocate;
	initialize.memoryReplacement.deallocate = movie_free;
	initialize.memoryReplacement.allocateTexture = movie_allocate_frame;
	initialize.memoryReplacement.deallocateTexture = movie_free_frame;
	initialize.basePriority = 0xA0;
	initialize.numOutputVideoFrameBuffers = 2;
	initialize.autoStart = 1;
	{
		unsigned int refused = movie_memory.refused;

		movie.player = sceAvPlayerInit(&initialize);
		/* (the handle is an address; a failure is NULL - the player says no
		more - or a 0x80xxxxxx code. Nothing of it is kept: the game skips
		the movie, and the attract mode tries again later,
		vita_movie_open_failed_for_now) */
		if (!movie.player || ((unsigned)movie.player >> 24) == 0x80)
		{
			struct mallinfo heap = mallinfo();
			extern unsigned int _newlib_heap_size_user;

			snprintf(message, sizeof(message), "movie: the video player did not start (sceAvPlayerInit: %s%08x) for %s; "
				"C heap %d KB free, %u allocations refused now (largest %lu bytes), %u blocks of its own so far (%u KB)",
				movie.player ? "0x" : "no handle, 0x", (unsigned)movie.player, path,
				(int)(_newlib_heap_size_user / 1024) - heap.uordblks / 1024, movie_memory.refused - refused,
				movie_memory.largest_refused, movie_memory.own_blocks, movie_memory.own_kilobytes);
			vita_host_log(message);
			movie.player = 0;
			open_failure = 2;
			return -1;
		}
	}
	if (sceAvPlayerAddSource(movie.player, path) < 0)
	{
		snprintf(message, sizeof(message), "movie: cannot open %s", path);
		vita_host_log(message);
		sceAvPlayerClose(movie.player);
		movie.player = 0;
		return -1;
	}
	open_failure = 0;
	movie.open = 1;
	/* (debug) HALO_MOVIE_AUDIO=0: no sound thread */
	if (!getenv("HALO_MOVIE_AUDIO") || atoi(getenv("HALO_MOVIE_AUDIO")) != 0)
	{
		movie.audio_running = 1;
		movie.audio_thread = sceKernelCreateThread("movie audio", audio_thread, 0x40, 0x10000, 0, 0, NULL);
		if (movie.audio_thread >= 0)
			sceKernelStartThread(movie.audio_thread, 0, NULL);
	}
	/* the first frame gives the size (the game sizes its texture by it) */
	for (wait = 0; wait < 2000 && !movie.frame_valid; wait++)
	{
		if (sceAvPlayerGetVideoData(movie.player, &movie.frame) && movie.frame.pData)
		{
			movie.frame_valid = 1;
			movie.frame_pending = 1;
			movie.pictured = 1;
		}
		else
			sceKernelDelayThread(1000);
	}
	/* Held at its first frame until the game draws it (vita_movie_copy).
	The player runs on its own clock and its sound thread plays at once,
	while the picture waits for the game's next frame: the first frames of
	the game's start can take seconds (1.1.1-insider.21's first frame after
	the intro opened took 6 s on the owner's Vita, the saved game files'
	mutex held while the game's 27 game types were written), and the
	intro's sound ran on over a black screen until the picture caught up
	(xal, insider.21). Without a first frame (a player that gave none in
	2 s) it plays at once, as before */
	movie.opened_us = vita_host_time_us();
	movie_memory.heap_playing = (long)mallinfo().uordblks;
	if (movie.frame_valid && sceAvPlayerPause(movie.player) >= 0)
		movie.held = 1;
	else
		movie.shown = 1;
	movie.width = movie.frame_valid ? movie.frame.details.video.width : 640;
	movie.height = movie.frame_valid ? movie.frame.details.video.height : 480;
	movie.pitch = ALIGN(movie.width, 16);
	/* (a width that is a multiple of 64 is known to come as assumed: 640
	and 960 wide movies played on the Vita) */
	movie.pitch_settled = !movie.frame_valid || movie.width % 64 == 0;
	{
		/* the decoder's padding rows off (640x360 decodes to 640x368) */
		unsigned long picture_width, picture_height;

		if (vita_movie_file_picture_size(path, &picture_width, &picture_height))
			vita_movie_visible_size(movie.width, movie.height, picture_width, picture_height, &movie.width, &movie.height);
	}
	*width = movie.width;
	*height = movie.height;
	{
		/* the shape it is shown at (issue #6: movies converted 16:9 for
		another port, 640x480 pixels flagged 16:9, played 4:3): the file's
		display size, else (no track header) the player's own idea of it
		when that differs from the pixels', else the pixels'.
		HALO_MOVIE_ASPECT=<w:h or a number> forces one, e.g. 16:9 for a
		squeezed copy without the flag; "pixels" keeps the size's */
		const char *source = "its size";
		const char *setting = getenv("HALO_MOVIE_ASPECT");
		float pixels = (float)movie.width / (float)movie.height;

		movie.aspect = vita_movie_file_aspect(path, movie.width, movie.height, &source);
		movie.aspect = vita_movie_choose_aspect(movie.aspect, &source, movie.width, movie.height,
			movie.frame_valid ? movie.frame.details.video.aspectRatio : 0.0f);
		if (setting && *setting)
		{
			float forced = 0.0f;
			const char *colon = strchr(setting, ':');

			if (!strcmp(setting, "pixels"))
				forced = pixels;
			else if (colon && atof(colon + 1) > 0.0)
				forced = (float)(atof(setting) / atof(colon + 1));
			else
				forced = (float)atof(setting);
			if (forced >= 0.5f && forced <= 4.0f)
			{
				movie.aspect = forced;
				source = "HALO_MOVIE_ASPECT";
			}
		}
		char decoded[48] = "";

		if (movie.frame_valid && (movie.width != movie.frame.details.video.width || movie.height != movie.frame.details.video.height))
			snprintf(decoded, sizeof(decoded), ", decoded as %ux%u", (unsigned)movie.frame.details.video.width,
				(unsigned)movie.frame.details.video.height);
		snprintf(message, sizeof(message), "movie: playing %s (%lux%lu%s%s), shown at %.3f:1 (from %s)", path, movie.width,
			movie.height, decoded, movie.frame_valid ? "" : ", no frame yet", (double)movie.aspect, source);
	}
	vita_host_log(message);
	return 0;
}

float vita_movie_display_aspect(void)
{
	return movie.open ? movie.aspect : 0.0f;
}

/* 1: a frame is waiting to be copied; 0: not yet time; -1: the movie ended */
int vita_movie_poll(void)
{
	if (!movie.open)
		return -1;
	if (movie.frame_pending)
		return 1;
	if (sceAvPlayerGetVideoData(movie.player, &movie.frame) && movie.frame.pData)
	{
		movie.frame_valid = 1;
		movie.frame_pending = 1;
		movie.pictured = 1;
		return 1;
	}
	/* (port) no picture at all yet, seconds after the open: the player
	plays its sound over a black screen (a file converted in a form it does
	not show - three players after updating, Nov 2026); ended here, the
	game skips it as a missing one, and the log says why */
	if (!movie.pictured && vita_host_time_us() - movie.opened_us > MOVIE_NO_PICTURE_US)
	{
		vita_host_log("movie: no picture 4 s after the open (the file's video is in a form the Vita's player does not "
			"show: convert the movies again, see port/vita/README): stopped, skipped");
		return -1;
	}
	return sceAvPlayerIsActive(movie.player) ? 0 : -1;
}

static int dump_pending;
static int row_buffered = 1;

static unsigned char clamp_byte(int value)
{
	return value < 0 ? 0 : value > 255 ? 255 : (unsigned char)value;
}

/* the waiting frame into rows of X8R8G8B8 (BT.601, limited range) */
void vita_movie_copy(void *destination, long pitch, unsigned long width, unsigned long height)
{
	const unsigned char *luma, *chroma, *block_chroma;
	unsigned long stride, aligned_height, frame_width, room, block, x, y;
	/* (the cached copy of 16 rows, vita_movie_copy) */
	static unsigned char *cached;
	static unsigned long cached_size;

	unsigned long long copy_from = vita_host_time_us();

	if (!movie.open || !movie.frame_valid)
		return;
	movie.frame_pending = 0;
	if (movie.held)
	{
		/* the first picture drawn: the player and its sound go on from it */
		char message[96];

		movie.held = 0;
		sceAvPlayerResume(movie.player);
		movie.shown = 1;
		snprintf(message, sizeof(message), "movie: started with its first picture, held %llu ms for the game's frame",
			(copy_from - movie.opened_us) / 1000ull);
		vita_host_log(message);
	}
	{
		/* (debug) HALO_MOVIE_DUMP=n: the n-th frame's raw NV12 (all of the
		decoder's memory from the frame on, up to 4 MB) and the converted
		rows to the game folder's movie_*.raw */
		static int dump_at = -2, copies;

		if (dump_at == -2)
		{
			const char *setting = getenv("HALO_MOVIE_DUMP");
			dump_at = setting ? atoi(setting) : -1;
		}
		if (dump_at >= 0 && copies++ == dump_at)
		{
			char dump_path[160];
			FILE *file;

			snprintf(dump_path, sizeof(dump_path), "%s/movie_nv12.raw", vita_host_data_directory());
			file = fopen(dump_path, "wb");

			if (file)
			{
				unsigned long bytes = frame_room(movie.frame.pData);

				if (!bytes)
					bytes = movie.pitch * ALIGN(movie.frame.details.video.height, 16) * 3 / 2;
				fwrite(movie.frame.pData, 1, bytes < 0x400000 ? bytes : 0x400000, file);
				fclose(file);
			}
			dump_pending = 1;
		}
	}
	{
		/* (debug) HALO_MOVIE_ROWS=0: convert straight into the destination */
		static int setting_read;

		if (!setting_read)
		{
			const char *setting = getenv("HALO_MOVIE_ROWS");
			row_buffered = !setting || atoi(setting) != 0;
			setting_read = 1;
		}
	}
	frame_width = movie.frame.details.video.width;
	aligned_height = ALIGN(movie.frame.details.video.height, 16);
	room = frame_room(movie.frame.pData);
	if (!movie.pitch_settled)
	{
		/* (see the top: a width not a multiple of 64 has its row pitch
		found from the picture, once there is one to tell by) */
		int decided;
		unsigned long assumed = ALIGN(frame_width, 16);
		unsigned long found = vita_movie_detect_pitch(movie.frame.pData, room ? room : assumed * aligned_height * 3 / 2,
			frame_width, movie.frame.details.video.height, &decided);
		char message[160];

		if (decided || ++movie.pitch_frames >= 300)
		{
			movie.pitch = found;
			movie.pitch_settled = 1;
			snprintf(message, sizeof(message), "movie: the decoder's rows are %lu bytes apart (%s; %lu bytes of frame memory)",
				found, !decided ? "assumed: no picture to tell by" : found == assumed ? "as assumed" : "found from the picture",
				room);
			vita_host_log(message);
		}
	}
	stride = movie.pitch;
	/* (never past the decoder's memory) */
	if (room && stride * aligned_height * 3 / 2 > room)
		stride = ALIGN(frame_width, 16);
	if (width > frame_width)
		width = frame_width;
	if (width > 2048)
		width = 2048;
	if (height > movie.frame.details.video.height)
		height = movie.frame.details.video.height;
	{
		/* (the log) the first and the 90th frame's luma: a decoder giving
		empty frames shows as one value */
		if (movie.copies == 0 || movie.copies == 89)
		{
			const unsigned char *frame = movie.frame.pData;
			unsigned int low = 255, high = 0, sum = 0, count = 0;
			char message[128];

			for (y = 0; y < height; y += height / 8 ? height / 8 : 1)
				for (x = 0; x < width; x += 16)
				{
					unsigned int value = frame[y * stride + x];

					low = value < low ? value : low;
					high = value > high ? value : high;
					sum += value;
					count++;
				}
			snprintf(message, sizeof(message), "movie: frame %u luma %u..%u (mean %u), %lux%lu from %ux%u rows %lu apart",
				movie.copies + 1, low, high, count ? sum / count : 0, width, height, (unsigned)frame_width,
				(unsigned)movie.frame.details.video.height, stride);
			vita_host_log(message);
		}
		movie.copies++;
	}
	/* the decoder's frame is uncached memory: read in bulk into a cached
	copy (byte loads from it cost ~50 ms a frame), 16 rows at a time so the
	copy stays in the cache while it is converted (a whole 848x480 frame
	is more than the 512 KB L2) */
	if (16 * stride > cached_size)
	{
		free(cached);
		cached = memalign(64, 16 * stride * 3 / 2);
		cached_size = cached ? 16 * stride : 0;
	}
	chroma = (const unsigned char *)movie.frame.pData + stride * aligned_height;
	for (block = 0; block < height; block += 16)
	{
		unsigned long rows = height - block < 16 ? height - block : 16;

		if (cached)
		{
			memcpy(cached, (const unsigned char *)movie.frame.pData + block * stride, rows * stride);
			memcpy(cached + 16 * stride, chroma + (block / 2) * stride, ((rows + 1) / 2) * stride);
			luma = cached;
			block_chroma = cached + 16 * stride;
		}
		else
		{
			luma = (const unsigned char *)movie.frame.pData + block * stride;
			block_chroma = chroma + (block / 2) * stride;
		}
		for (y = block; y < block + rows; y++)
		{
			const unsigned char *luma_row = luma + (y - block) * stride;
			const unsigned char *chroma_row = block_chroma + ((y - block) / 2) * stride;
			/* (built in a cached row, then copied: the destination is the
			game's write-combined frame buffer) */
			static uint32_t row_buffer[2048];
			uint32_t *row = row_buffered ? row_buffer : (uint32_t *)((unsigned char *)destination + y * pitch);

			x = 0;
#ifdef __ARM_NEON
			/* 16 pixels at a time (the scalar loop below, in 6-bit fixed point
			with saturation): ~4x faster, the conversion was ~20 ms a frame and
			held the movies to 26 fps */
			for (; x + 16 <= width; x += 16)
			{
				uint8x8x2_t uv = vld2_u8(chroma_row + x);
				uint8x8x2_t luma_pair = vld2_u8(luma_row + x);
				int16x8_t u = vreinterpretq_s16_u16(vsubl_u8(uv.val[0], vdup_n_u8(128)));
				int16x8_t v = vreinterpretq_s16_u16(vsubl_u8(uv.val[1], vdup_n_u8(128)));
				int16x8_t red_part = vmulq_n_s16(v, 102);
				int16x8_t green_part = vmlaq_n_s16(vmulq_n_s16(u, -25), v, -52);
				int16x8_t blue_part = vmulq_n_s16(u, 129);
				uint8x8_t red[2], green[2], blue[2];
				uint8x16x4_t pixels;
				uint8x8x2_t zipped;
				int half;

				for (half = 0; half < 2; half++)
				{
					int16x8_t lum = vmulq_n_s16(vreinterpretq_s16_u16(vsubl_u8(luma_pair.val[half], vdup_n_u8(16))), 74);

					red[half] = vqrshrun_n_s16(vqaddq_s16(lum, red_part), 6);
					green[half] = vqrshrun_n_s16(vqaddq_s16(lum, green_part), 6);
					blue[half] = vqrshrun_n_s16(vqaddq_s16(lum, blue_part), 6);
				}
				/* (even and odd pixels back in order; bytes B G R A) */
				zipped = vzip_u8(blue[0], blue[1]);
				pixels.val[0] = vcombine_u8(zipped.val[0], zipped.val[1]);
				zipped = vzip_u8(green[0], green[1]);
				pixels.val[1] = vcombine_u8(zipped.val[0], zipped.val[1]);
				zipped = vzip_u8(red[0], red[1]);
				pixels.val[2] = vcombine_u8(zipped.val[0], zipped.val[1]);
				pixels.val[3] = vdupq_n_u8(0xff);
				vst4q_u8((uint8_t *)(row + x), pixels);
			}
#endif
			for (; x < width; x += 2)
			{
				/* (NV12: U then V per 2x2 block) */
				int u = chroma_row[x] - 128, v = chroma_row[x + 1] - 128;
				int red = 409 * v + 128, green = -100 * u - 208 * v + 128, blue = 516 * u + 128;
				int y0 = 298 * (luma_row[x] - 16), y1 = 298 * (luma_row[x + 1] - 16);

				row[x] = 0xff000000u | (uint32_t)clamp_byte((y0 + red) >> 8) << 16 |
					(uint32_t)clamp_byte((y0 + green) >> 8) << 8 | clamp_byte((y0 + blue) >> 8);
				row[x + 1] = 0xff000000u | (uint32_t)clamp_byte((y1 + red) >> 8) << 16 |
					(uint32_t)clamp_byte((y1 + green) >> 8) << 8 | clamp_byte((y1 + blue) >> 8);
			}
			if (row_buffered)
				memcpy((unsigned char *)destination + y * pitch, row, width * 4);
		}
	}
	{
		static unsigned int timed;
		static unsigned long long total;

		total += vita_host_time_us() - copy_from;
		if (++timed % 120 == 0)
		{
			/* the first ten reports only: the menu's attract movie loops
			for as long as the game sits there */
			if (timed <= 1200)
			{
				char message[96];

				snprintf(message, sizeof(message), "movie: %u frames copied, %.2f ms each", timed, (double)total / 120000.0);
				vita_host_log(message);
			}
			total = 0;
		}
	}
	if (dump_pending)
	{
		char dump_path[160];
		FILE *file;

		snprintf(dump_path, sizeof(dump_path), "%s/movie_rgb.raw", vita_host_data_directory());
		file = fopen(dump_path, "wb");
		dump_pending = 0;
		if (file)
		{
			char message[96];

			for (y = 0; y < height; y++)
				fwrite((unsigned char *)destination + y * pitch, 4, width, file);
			fclose(file);
			snprintf(message, sizeof(message), "movie: dumped a frame (%lux%lu, pitch %ld, frame %ux%u)", width, height, pitch,
				(unsigned)movie.frame.details.video.width, (unsigned)movie.frame.details.video.height);
			vita_host_log(message);
		}
	}
}

/* the process ending (vita_main.c vita_process_exit): a movie's sound
thread stopped and waited for (bounded), the player itself left for the
system to end with the process (closing it is a teardown of its own
threads). 1 stopped, 0 still running after 200 ms, -1 no movie playing */
int vita_movie_stop_for_exit(void)
{
	SceUInt timeout = 200000;

	if (!movie.open || movie.audio_thread < 0 || !movie.audio_running)
		return -1;
	movie.audio_running = 0;
	return sceKernelWaitThreadEnd(movie.audio_thread, NULL, &timeout) >= 0;
}

void vita_movie_close(void)
{
	if (!movie.open)
		return;
	movie.audio_running = 0;
	sceKernelDelayThread(20000);
	if (movie.player)
	{
		sceAvPlayerStop(movie.player);
		sceAvPlayerClose(movie.player);
	}
	if (movie.audio_port >= 0)
		sceAudioOutReleasePort(movie.audio_port);
	memset(&movie, 0, sizeof(movie));
	movie.audio_port = -1;
	{
		/* what the player took while this movie played, and what it still
		holds now that it is closed (0 when it gave everything back) */
		char message[384];

		snprintf(message, sizeof(message), "movie: memory: the C heap's use went from %ld KB to %ld KB with the movie playing "
			"and is %ld KB after its close; the player held at most %lu KB in blocks of its own and %lu KB of contiguous "
			"memory in %lu decoder frames, and holds %lu KB and %lu KB now", movie_memory.heap_before / 1024,
			movie_memory.heap_playing / 1024, (long)mallinfo().uordblks / 1024, movie_memory.own_peak / 1024,
			movie_memory.frame_peak / 1024, movie_memory.frame_count, movie_memory.own_bytes / 1024,
			movie_memory.frame_bytes / 1024);
		vita_host_log(message);
		movie_memory.own_peak = movie_memory.own_bytes;
		movie_memory.frame_peak = movie_memory.frame_bytes;
		movie_memory.frame_count = 0;
	}
	vita_host_log("movie: closed");
}
