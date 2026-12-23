/*
BGFX_BACKEND_ORDER.H

The bgfx backends a start tries, in order, for display.renderer
(d3d8_bgfx.inl's bg_initialize, which starts each in turn until one draws).
Plain C with nothing of bgfx's, so tools/test_bgfx_backend_order.py can
check it.

On Windows the order is Direct3D 12, Vulkan, Direct3D 11 (0.9.3: Direct3D
11 draws the world black on some GPUs, game issue #2205, so it comes last).
The renderer the setting names goes first and the others follow in that
order, so a Vulkan that does not start goes to Direct3D 12, not to Direct3D
11. On Linux it's Vulkan alone. bgfx's own OpenGL comes after them where the
build has it; "bgfx-gl" asks for it alone. After the last one the game draws
with its OpenGL path (not one of these).
*/

#ifndef BGFX_BACKEND_ORDER_H
#define BGFX_BACKEND_ORDER_H

#include <string.h>

/* the backends a start can try: each has a start note of its own,
bgfx-<word>.starting in the save root (d3d8_bgfx.inl's bg_start_note_path),
and its word in the record of those that did not get going. Not Metal:
macOS has no other bgfx backend to go to */
enum
{
	_bg_backend_vulkan,
	_bg_backend_d3d11,
	_bg_backend_d3d12,
	_bg_backend_gl,
	NUMBER_OF_BG_BACKENDS
};

/* the Windows order, after the one display.renderer names */
static const int bg_windows_backend_order[] = { _bg_backend_d3d12, _bg_backend_vulkan, _bg_backend_d3d11 };

/* fills chain with the backends to try for renderer (display.renderer's
value), on Windows or not, with or without bgfx's OpenGL; returns how many.
A value with no backend of its own ("bgfx", or one this build doesn't have)
starts with Vulkan, the "bgfx" backend everywhere but Windows' default */
static int bg_backend_chain(const char *renderer, int windows, int has_gl, int chain[NUMBER_OF_BG_BACKENDS])
{
	int count = 0;

	if (strcmp(renderer, "bgfx-gl") != 0)
	{
		if (windows)
		{
			int first = !strcmp(renderer, "d3d12") ? _bg_backend_d3d12 :
				!strcmp(renderer, "d3d11") ? _bg_backend_d3d11 : _bg_backend_vulkan;
			size_t index;

			chain[count++] = first;
			for (index = 0; index < sizeof(bg_windows_backend_order) / sizeof(bg_windows_backend_order[0]); index++)
			{
				if (bg_windows_backend_order[index] != first)
					chain[count++] = bg_windows_backend_order[index];
			}
		}
		else
			chain[count++] = _bg_backend_vulkan;
	}
	if (has_gl)
		chain[count++] = _bg_backend_gl;
	/* (bgfx-gl in a build without bgfx's OpenGL: Vulkan, as before) */
	if (!count)
		chain[count++] = _bg_backend_vulkan;
	return count;
}

/* a backend's place in the record of starts that did not get going
(d3d8_bgfx.inl's bgfx-failed.txt). A note found once (game issue #2989: one
start closed early, by a crash or a kill or a player who quit before the
first map drew steadily) sends that start on to the next backend and the
next start tries it again; a note found again before it got going leaves it
out until it is tried again (Try again, or a pick on the RENDERER row), as
a start that loops or hangs would otherwise do so every other start (#2206) */
enum
{
	_bg_record_none,
	_bg_record_once,
	_bg_record_left_out
};

/* a backend's place in the record after its last start's note was found */
static int bg_record_after_note(int state)
{
	return state == _bg_record_none ? _bg_record_once : _bg_record_left_out;
}

/* a line of the record: "<word>" left out, "once <word>" found once. The
backend's index goes to *backend; _bg_record_none for any other line */
static int bg_record_line(const char *line, const char *const words[NUMBER_OF_BG_BACKENDS], int *backend)
{
	int state = _bg_record_left_out, index;

	if (strncmp(line, "once ", 5) == 0)
	{
		state = _bg_record_once;
		line += 5;
	}
	for (index = 0; index < NUMBER_OF_BG_BACKENDS; index++)
	{
		if (strcmp(line, words[index]) == 0)
		{
			*backend = index;
			return state;
		}
	}
	return _bg_record_none;
}

#endif
