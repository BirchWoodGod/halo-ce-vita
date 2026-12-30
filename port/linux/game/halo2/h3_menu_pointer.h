/*
H3_MENU_POINTER.H

(Halo 3 mode) The mouse in Halo 3's menus: the stand-in front end
(h3_menu_basic.c), the Xbox 360's front end (h3_menu.c) and the pause
(h3_pause.c). Each notes what can be pointed at as it draws it - a target:
a row of a list, an answer, a tab, a prompt -, in the units it draws in;
ui_widget.c hands the pointer to the menu on the screen, which looks it up in
the last frame's targets. A hover moves the focus, a left click presses A on
what is under it (on a setting's arrows, left or right), a right click B,
the wheel up and down - presses the menu then reads as its pad's, as Halo 2's
menus take the mouse (h2_menu.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef H3_MENU_POINTER_H
#define H3_MENU_POINTER_H

#include "halo_ui_pointer.h"

enum
{
	H3_POINTER_TARGETS = 96,
	/* (a press not read by then is dropped: a screen that has no use for it) */
	H3_POINTER_PRESS_MS = 300,
	/* (drawn this recently: the menu is up) */
	H3_POINTER_DRAWN_MS = 250,
	H3_POINTER_INPUTS = 16,
};

struct h3_pointer_target
{
	short kind;
	long value;
	float x0, y0, x1, y1;
	/* a setting's arrows: a click from arrow_left on steps it, back left of arrow_middle (0: none) */
	float arrow_left, arrow_middle;
};

struct h3_pointer
{
	struct h3_pointer_target targets[H3_POINTER_TARGETS];
	long count;
	unsigned long drawn;
	/* (the pointer's 640 x 480 into the units drawn in: x * scale_x + shift_x, y * scale_y) */
	float shift_x, scale_x, scale_y;
	short presses[H3_POINTER_INPUTS];
	unsigned long pressed_at;
};

/* a frame's targets begin; the pointer's 640 x 480 (the middle 640 of a wide screen) is a view `width` by `height`
drawn in (the menus' own 640 x 480: 640, 480) */
static inline void h3_pointer_begin(struct h3_pointer *p, float width, float height)
{
	float screen = (float)halo_screen_width();

	if (screen < 640.0f)
		screen = 640.0f;
	p->count = 0;
	p->drawn = system_milliseconds() | 1;
	p->scale_x = width / screen;
	p->shift_x = 0.5f * (screen - 640.0f) * p->scale_x;
	p->scale_y = height / 480.0f;
	/* (the menus' own 640 x 480: the pointer's as it is) */
	if (width <= 640.5f && height <= 480.5f)
		p->scale_x = 1.0f, p->shift_x = 0.0f, p->scale_y = 1.0f;
}

static inline void h3_pointer_add(struct h3_pointer *p, short kind, long value, float x0, float y0, float x1, float y1)
{
	struct h3_pointer_target *t;

	if (p->count >= H3_POINTER_TARGETS)
		return;
	t = &p->targets[p->count++];
	t->kind = kind;
	t->value = value;
	t->x0 = x0 < x1 ? x0 : x1, t->x1 = x0 < x1 ? x1 : x0;
	t->y0 = y0 < y1 ? y0 : y1, t->y1 = y0 < y1 ? y1 : y0;
	t->arrow_left = t->arrow_middle = 0.0f;
}

/* the target just added has arrows */
static inline void h3_pointer_arrows(struct h3_pointer *p, float left, float middle)
{
	if (p->count > 0)
	{
		p->targets[p->count - 1].arrow_left = left;
		p->targets[p->count - 1].arrow_middle = middle;
	}
}

static inline boolean h3_pointer_shown(struct h3_pointer const *p)
{
	return p->drawn && (long)(system_milliseconds() - p->drawn) < H3_POINTER_DRAWN_MS;
}

/* the pointer's point in the units drawn in */
static inline void h3_pointer_point(struct h3_pointer const *p, short x, short y, float *ux, float *uy)
{
	*ux = (float)x * p->scale_x + p->shift_x;
	*uy = (float)y * p->scale_y;
}

/* the target at a point of the pointer's (the last drawn first: what is over the rest), NULL for none */
static inline struct h3_pointer_target const *h3_pointer_at(struct h3_pointer const *p, short x, short y, float *ux)
{
	float px, py;
	long k;

	h3_pointer_point(p, x, y, &px, &py);
	if (ux)
		*ux = px;
	for (k = p->count - 1; k >= 0; k--)
	{
		struct h3_pointer_target const *t = &p->targets[k];

		if (px >= t->x0 && px < t->x1 && py >= t->y0 && py < t->y1)
			return t;
	}
	return NULL;
}

/* (tests: HALO_H3_POINTER_DUMP=1 - a click's point and the frame's targets, in the units drawn in) */
static inline void h3_pointer_dump(struct h3_pointer const *p, char const *menu, short x, short y)
{
	void platform_log(char const *format, ...);
	float px, py;
	long k;

	if (!getenv("HALO_H3_POINTER_DUMP"))
		return;
	h3_pointer_point(p, x, y, &px, &py);
	platform_log("h3 pointer: %s: click %d,%d is %.0f,%.0f; %ld targets", menu, (int)x, (int)y, px, py, p->count);
	for (k = 0; k < p->count; k++)
		platform_log("h3 pointer: %s: target %ld kind %d value %ld: %.0f,%.0f to %.0f,%.0f", menu, k, (int)p->targets[k].kind,
			p->targets[k].value, p->targets[k].x0, p->targets[k].y0, p->targets[k].x1, p->targets[k].y1);
}

/* a click at ux on a target: -1 on its left arrow's side, 1 on its right one's, 0 elsewhere (no arrows: 0) */
static inline int h3_pointer_arrow_step(struct h3_pointer_target const *t, float ux)
{
	if (t->arrow_left <= 0.0f || ux < t->arrow_left)
		return 0;
	return ux < t->arrow_middle ? -1 : 1;
}

static inline void h3_pointer_press(struct h3_pointer *p, short input)
{
	if (input < 0 || input >= H3_POINTER_INPUTS)
		return;
	p->presses[input]++;
	p->pressed_at = system_milliseconds();
}

/* one of the mouse's presses of an input, taken: TRUE once for each, while fresh */
static inline boolean h3_pointer_take_press(struct h3_pointer *p, short input)
{
	boolean fresh;

	if (input < 0 || input >= H3_POINTER_INPUTS || p->presses[input] <= 0)
		return FALSE;
	fresh = (long)(system_milliseconds() - p->pressed_at) < H3_POINTER_PRESS_MS;
	p->presses[input] = fresh ? (short)(p->presses[input] - 1) : 0;
	return fresh;
}

/* the pointer handed over taken whole: none of it is left for the menus under */
static inline void h3_pointer_used(struct halo_ui_pointer *pointer)
{
	pointer->moved = 0;
	pointer->left_clicks = 0;
	pointer->right_clicks = 0;
	pointer->wheel_steps = 0;
}

#endif
