/*
GUIDE_LAYOUT_TEST.C

The Steam sign-in window's pieces (port/common/ui/host/guide_layout.c):
the QR window (its QR, the link line under it, the two buttons and SIGN
IN WITH PASSWORD below them) and the password form (one field or two)
never overlap and stay in the window, in the Guide's panel and smaller;
and only Steam's own sign-in link is taken as the button's link, shown
without its "https://" (tools/test_guide_layout.py runs it).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/guide_layout.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { failures++; \
	fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)

static int overlap(struct guide_rect a, struct guide_rect b)
{
	return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
}

static int inside(struct guide_rect inner, struct guide_rect outer)
{
	return inner.x >= outer.x - 0.01f && inner.y >= outer.y - 0.01f &&
		inner.x + inner.width <= outer.x + outer.width + 0.01f &&
		inner.y + inner.height <= outer.y + outer.height + 0.01f;
}

static void check_apart(struct guide_rect const *pieces, int count, struct guide_rect window, const char *what)
{
	int a, b;

	for (a = 0; a < count; a++)
	{
		if (!inside(pieces[a], window))
		{
			failures++;
			fprintf(stderr, "%s: piece %d out of its window\n", what, a);
		}
		for (b = a + 1; b < count; b++)
		{
			if (overlap(pieces[a], pieces[b]))
			{
				failures++;
				fprintf(stderr, "%s: pieces %d and %d overlap\n", what, a, b);
			}
		}
	}
}

static void check_modal(struct guide_rect area)
{
	struct guide_modal_layout layout;

	guide_layout_modal(area, 1, &layout);
	{
		struct guide_rect pieces[] = { layout.title, layout.qr, layout.line, layout.link, layout.status, layout.left,
			layout.right, layout.below };

		check_apart(pieces, (int)(sizeof(pieces) / sizeof(pieces[0])), layout.window, "QR window");
	}
	CHECK(inside(layout.window, area));
	CHECK(layout.qr.width >= 64 && layout.qr.width == layout.qr.height);
	CHECK(layout.link.height > 0 && layout.link.y > layout.line.y && layout.status.y > layout.link.y);
	/* (SIGN IN WITH PASSWORD as wide as the two above it, under them) */
	CHECK(layout.below.y > layout.left.y && layout.below.x == layout.left.x);
	CHECK(layout.below.x + layout.below.width > layout.right.x + layout.right.width - 0.01f);
	CHECK(layout.left.width >= 100 && layout.right.width == layout.left.width);
	/* (a question: no QR, no link, no button below) */
	guide_layout_modal(area, 0, &layout);
	CHECK(layout.qr.width == 0 && layout.link.height == 0 && layout.below.height == 0);
	CHECK(inside(layout.window, area));
}

static void check_form(struct guide_rect area, int fields)
{
	struct guide_form_layout layout;
	struct guide_rect pieces[2 * GUIDE_FORM_MAXIMUM_FIELDS + 5];
	int count = 0, index;

	guide_layout_form(area, fields, &layout);
	CHECK(layout.field_count == fields);
	CHECK(inside(layout.window, area));
	pieces[count++] = layout.title;
	for (index = 0; index < fields; index++)
	{
		pieces[count++] = layout.labels[index];
		pieces[count++] = layout.boxes[index];
		CHECK(layout.boxes[index].width >= 200 && layout.boxes[index].height >= 20);
	}
	pieces[count++] = layout.line;
	pieces[count++] = layout.status;
	pieces[count++] = layout.left;
	pieces[count++] = layout.right;
	check_apart(pieces, count, layout.window, fields == 2 ? "password form" : "code form");
}

static void check_links(void)
{
	char shown[64];

	CHECK(guide_layout_steam_link("https://s.team/q/1/1234567890123456789", shown, sizeof(shown)));
	CHECK(!strcmp(shown, "s.team/q/1/1234567890123456789"));
	CHECK(guide_layout_steam_link("https://s.team/q/1/1234567890123456789", NULL, 0));
	CHECK(guide_layout_steam_link("https://s.team/q/12/9", shown, sizeof(shown)) && !strcmp(shown, "s.team/q/12/9"));
	/* (anything else is never opened) */
	CHECK(!guide_layout_steam_link("http://s.team/q/1/1234567890123456789", shown, sizeof(shown)) && !shown[0]);
	CHECK(!guide_layout_steam_link("https://s.team.example/q/1/12", shown, sizeof(shown)));
	CHECK(!guide_layout_steam_link("https://example.com/q/1/12", shown, sizeof(shown)));
	CHECK(!guide_layout_steam_link("https://s.team/q/1/12/3", shown, sizeof(shown)));
	CHECK(!guide_layout_steam_link("https://s.team/q/1/", shown, sizeof(shown)));
	CHECK(!guide_layout_steam_link("https://s.team/q/1", shown, sizeof(shown)));
	CHECK(!guide_layout_steam_link("https://s.team/q/1/12?x=1", shown, sizeof(shown)));
	CHECK(!guide_layout_steam_link("https://s.team/q/1/12 ", shown, sizeof(shown)));
	CHECK(!guide_layout_steam_link("https://s.team/q/a/12", shown, sizeof(shown)));
	CHECK(!guide_layout_steam_link("https://s.team/q/1/123456789012345678901", shown, sizeof(shown)));
	CHECK(!guide_layout_steam_link("", shown, sizeof(shown)));
	CHECK(!guide_layout_steam_link(NULL, shown, sizeof(shown)));
	/* (no room for the short text: not one to show) */
	CHECK(!guide_layout_steam_link("https://s.team/q/1/1234567890123456789", shown, 8));
}

int main(void)
{
	/* (the Guide's panel in the menus' 640x480, and smaller) */
	struct guide_rect areas[] = { { 16, 38, 608, 398 }, { 16, 38, 608, 340 }, { 0, 0, 360, 300 } };
	size_t index;

	for (index = 0; index < sizeof(areas) / sizeof(areas[0]); index++)
	{
		check_modal(areas[index]);
		check_form(areas[index], 1);
		check_form(areas[index], 2);
	}
	check_links();
	if (failures)
	{
		fprintf(stderr, "%d failed\n", failures);
		return 1;
	}
	printf("guide layout: ok\n");
	return 0;
}
