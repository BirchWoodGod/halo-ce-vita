/*
VIRTUAL_KEYBOARD.H

header included in hcex build.
*/

#ifndef __VIRTUAL_KEYBOARD_H
#define __VIRTUAL_KEYBOARD_H
#pragma once

/* ---------- headers */

#include "cseries/cseries.h"

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

/* ---------- prototypes/EXAMPLE.C */

boolean virtual_keyboard_initialize(
	void);
void virtual_keyboard_dispose(
	void);
boolean virtual_keyboard_launch(
	wchar_t *text_buffer,
	word buffer_size,
	short caption_index);
#if defined(HALO_CONSOLE_MAP_BROWSER) || defined(HALO_MAP_LIST)
boolean virtual_keyboard_launch_plain(
	wchar_t *text_buffer,
	word buffer_size,
	wchar_t const *caption);
#endif
boolean virtual_keyboard_active(
	void);
void virtual_keyboard_close(
	void);
boolean virtual_keyboard_last_exit_saved_text(
	void);
void virtual_keyboard_process(
	void);
void virtual_keyboard_render(
	void);

/* applies a click or tap to the keyboard; a key takes the focus and is
pressed as A presses the focused key; BACK cancels as B does; ENTER goes to
Done and presses it as Start does, not as A does (a touch has no focused key
to confirm with); keys that span several cells take the focus at their first;
hit (may be NULL) receives which rectangle matched as its index in
virtual_keyboard_target_rectangles (the keys, then BACK, then ENTER), or
NONE; the debug log relies on this order; returns TRUE if the click was on a
key or the BACK or ENTER legend, which then acted */
boolean virtual_keyboard_click(
	short x,
	short y,
	long *hit);

/* lists the rectangles that virtual_keyboard_click hit-tests, for the debug
view of the touch targets (debug.touch_targets); rectangles are the keys',
then BACK and ENTER legends', in that order */
long virtual_keyboard_target_rectangles(
	rectangle2d *rectangles,
	long maximum);

#ifdef HALO_CONSOLE_SYSTEM_KEYBOARD
/* port: the system's keyboard (halo_console_features.h), defined by the
port. open: shown over the game with a caption, the text it starts with and
at most maximum characters (masked: a password's, its characters hidden);
TRUE if it opened. poll, once a frame while it is open: 0 while it is up, 1
once entered (text holds what was, size characters with its terminator at
most), -1 once cancelled, or if it was not open. close: put away unanswered */
long console_system_keyboard_open(
	wchar_t const *caption,
	wchar_t const *text,
	long maximum,
	long masked);
long console_system_keyboard_poll(
	wchar_t *text,
	long size);
void console_system_keyboard_close(
	void);

/* the same for a line of ASCII (the menus' text fields): what is entered
comes back as its printable ASCII alone (virtual_keyboard.c) */
boolean system_keyboard_open_ascii(
	wchar_t const *caption,
	char const *text,
	long maximum,
	boolean masked);
long system_keyboard_poll_ascii(
	char *text,
	long size);
#endif

/* ---------- globals */

/* ---------- public code */

#endif // __VIRTUAL_KEYBOARD_H
