/*
GUIDE_LAYOUT.C

Where the Guide's panes put their pieces (guide_layout.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../../../linux/src/guide_layout.h"

#include <string.h>

#define ELLIPSIS "..."

/* ---------- Steam's markup */

static int lower(int c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static int starts_with(const char *text, const char *word)
{
	for (; *word; text++, word++)
	{
		if (lower((unsigned char)*text) != *word)
			return 0;
	}
	return 1;
}

/* a BBCode tag at text ("[b]", "[/url]", "[url=...]"): its length, 0 if
not one; *skip_to the closing tag whose contents go with it ([img]) */
static int bbcode_tag(const char *text, const char **skip_to)
{
	static const char *const names[] =
	{
		"b", "i", "u", "s", "h1", "h2", "h3", "url", "img", "list", "olist", "*", "quote", "code", "spoiler",
		"strike", "hr", "noparse", "table", "tr", "td", "th", "previewyoutube", "color", "size",
	};
	const char *at = text + 1;
	int index, closing = 0;

	*skip_to = NULL;
	if (*at == '/')
	{
		closing = 1;
		at++;
	}
	for (index = 0; index < (int)(sizeof(names) / sizeof(names[0])); index++)
	{
		size_t length = strlen(names[index]);
		const char *end;

		if (!starts_with(at, names[index]) || (at[length] != ']' && at[length] != '=' && at[length] != ' '))
			continue;
		end = strchr(at + length, ']');
		if (!end || end - text > 512)
			return 0;
		/* (a picture or a video: nothing to read, its address dropped too, up
		to its own closing tag; none: the tag alone) */
		if (!closing && (!strcmp(names[index], "img") || !strcmp(names[index], "previewyoutube")))
		{
			const char *close;

			for (close = end; *close; close++)
			{
				if (close[0] == '[' && close[1] == '/' && starts_with(close + 2, names[index]) &&
					close[2 + length] == ']')
				{
					*skip_to = close + 3 + length;
					break;
				}
			}
		}
		return (int)(end - text) + 1;
	}
	return 0;
}

/* text's first length bytes, less a last UTF-8 character cut short */
static int complete_characters(const char *text, int length)
{
	int start = length, need;
	unsigned char lead;

	while (start > 0 && length - start < 4 && ((unsigned char)text[start - 1] & 0xC0) == 0x80)
		start--;
	if (start == 0)
		return length;
	lead = (unsigned char)text[start - 1];
	if (lead < 0xC0)
		return length;
	need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2;
	return length - (start - 1) < need ? start - 1 : length;
}

int guide_layout_plain(const char *text, char *out, int size)
{
	int length = 0, line_start = 1, spaces = 0, newlines = 0;

	if (size <= 0)
		return 0;
	while (text && *text && length < size - 1)
	{
		unsigned char c = (unsigned char)*text;
		const char *skip_to;
		int tag;

		if (c == '\r')
		{
			text++;
			continue;
		}
		if (c == '[' && (tag = bbcode_tag(text, &skip_to)) > 0)
		{
			/* ([*] and [hr] start a line, as the list item or the rule do) */
			if (starts_with(text, "[*]") || starts_with(text, "[hr"))
				newlines = newlines ? newlines : 1;
			text = skip_to ? skip_to : text + tag;
			continue;
		}
		/* (markdown's [words](link): the words) */
		if (c == '[')
		{
			const char *close = strchr(text, ']');

			if (close && close[1] == '(' && strchr(close, ')') && close - text < 256)
			{
				const char *word;

				for (word = text + 1; word < close && length < size - 1; word++)
				{
					if (newlines || spaces)
					{
						if (length && length < size - 1)
							out[length++] = newlines ? '\n' : ' ';
						newlines = spaces = 0;
						/* (the separator took the last room) */
						if (length >= size - 1)
							break;
					}
					out[length++] = *word;
				}
				text = strchr(close, ')') + 1;
				line_start = 0;
				continue;
			}
		}
		if ((c == '*' && text[1] == '*') || (c == '_' && text[1] == '_') || (c == '~' && text[1] == '~'))
		{
			text += 2;
			continue;
		}
		if (c == '`')
		{
			text++;
			continue;
		}
		if (line_start && (c == '#' || ((c == '-' || c == '*' || c == '>') && text[1] == ' ')))
		{
			while (*text == '#' || *text == '-' || *text == '*' || *text == '>')
				text++;
			continue;
		}
		if (c == '\n')
		{
			newlines++;
			spaces = 0;
			line_start = 1;
			text++;
			continue;
		}
		if (c == ' ' || c == '\t')
		{
			spaces = 1;
			text++;
			continue;
		}
		/* (a no-break or ideographic space: a space; a zero-width one, a
		joiner or a byte order mark: nothing. A description ending in them
		ended in a line that looked blank) */
		if (!strncmp(text, "\xC2\xA0", 2) || !strncmp(text, "\xE3\x80\x80", 3))
		{
			spaces = 1;
			text += c == 0xC2 ? 2 : 3;
			continue;
		}
		if (!strncmp(text, "\xE2\x80\x8B", 3) || !strncmp(text, "\xE2\x80\x8C", 3) ||
			!strncmp(text, "\xE2\x80\x8D", 3) || !strncmp(text, "\xE2\x81\xA0", 3) || !strncmp(text, "\xEF\xBB\xBF", 3))
		{
			text += 3;
			continue;
		}
		/* (what came between: one line break, or one space; none at the start) */
		if (length && (newlines || spaces) && length < size - 2)
			out[length++] = newlines ? '\n' : ' ';
		newlines = spaces = 0;
		line_start = 0;
		out[length++] = (char)c;
		text++;
	}
	length = complete_characters(out, length);
	out[length] = 0;
	return length;
}

/* ---------- text in its room */

/* a UTF-8 character's start at or before at (never inside one) */
static int character_start(const char *text, int at)
{
	while (at > 0 && ((unsigned char)text[at] & 0xC0) == 0x80)
		at--;
	return at;
}

int guide_layout_fit(const char *text, float width, float size, guide_layout_measure measure, void *context,
	int from_start, char *out, int out_size)
{
	char line[GUIDE_LAYOUT_LINE_SIZE + 4];
	int length = (int)strlen(text), keep;

	if (out_size <= 0)
		return 0;
	if (measure(context, size, text) <= width && length < out_size)
	{
		memcpy(out, text, (size_t)length + 1);
		return 0;
	}
	keep = length < GUIDE_LAYOUT_LINE_SIZE - 1 ? length : GUIDE_LAYOUT_LINE_SIZE - 1;
	if (keep > out_size - 4)
		keep = out_size - 4;
	for (; keep > 0; keep--)
	{
		if (from_start)
		{
			int start = length - keep;

			while (start < length && ((unsigned char)text[start] & 0xC0) == 0x80)
				start++;
			memcpy(line, ELLIPSIS, 3);
			memcpy(line + 3, text + start, (size_t)(length - start) + 1);
		}
		else
		{
			int end = character_start(text, keep);

			/* (no space left before the dots) */
			while (end > 0 && text[end - 1] == ' ')
				end--;
			memcpy(line, text, (size_t)end);
			memcpy(line + end, ELLIPSIS, 4);
		}
		if (measure(context, size, line) <= width)
			break;
	}
	if (keep <= 0)
		memcpy(line, ELLIPSIS, 4);
	if ((int)strlen(line) >= out_size)
		line[out_size - 1] = 0;
	memcpy(out, line, strlen(line) + 1);
	return 1;
}

int guide_layout_wrap(const char *text, float width, float size, guide_layout_measure measure, void *context,
	int maximum, char lines[][GUIDE_LAYOUT_LINE_SIZE], int *cut)
{
	int count = 0;

	if (cut)
		*cut = 0;
	while (text && *text && count < maximum)
	{
		char line[GUIDE_LAYOUT_LINE_SIZE];
		int length = 0, fits = 0;

		while (*text == ' ')
			text++;
		/* (only spaces and line breaks left: no empty lines at the end to
		scroll to) */
		if (!text[strspn(text, " \n")])
			break;
		/* (a line break here: an empty line, as a blank line between
		paragraphs; never the break itself drawn) */
		if (*text == '\n')
		{
			text++;
			lines[count][0] = 0;
			/* (the last line, with more after it: its dots) */
			if (count == maximum - 1 && *text)
			{
				memcpy(lines[count], ELLIPSIS, 4);
				if (cut)
					*cut = 1;
			}
			count++;
			continue;
		}
		/* (as many words as fit) */
		while (text[length] && text[length] != '\n' && length < GUIDE_LAYOUT_LINE_SIZE - 1)
		{
			int end = length;

			while (text[end] && text[end] != ' ' && text[end] != '\n' && end < GUIDE_LAYOUT_LINE_SIZE - 1)
				end++;
			/* (a word cut by the line's size: never inside a character) */
			if (end == GUIDE_LAYOUT_LINE_SIZE - 1 && text[end] && text[end] != ' ' && text[end] != '\n')
				end = character_start(text, end);
			if (end <= length)
				break;
			memcpy(line, text, (size_t)end);
			line[end] = 0;
			if (measure(context, size, line) > width)
				break;
			fits = end;
			length = end;
			while (text[length] == ' ')
				length++;
		}
		/* (a word longer than the line: as much of it as fits) */
		if (!fits)
		{
			int end = 0;

			while (text[end] && text[end] != ' ' && text[end] != '\n' && end < GUIDE_LAYOUT_LINE_SIZE - 1)
			{
				int next = end + 1;

				while (((unsigned char)text[next] & 0xC0) == 0x80)
					next++;
				/* (the line's buffer full: what fits so far) */
				if (next > GUIDE_LAYOUT_LINE_SIZE - 1)
					break;
				memcpy(line, text, (size_t)next);
				line[next] = 0;
				if (end && measure(context, size, line) > width)
					break;
				end = next;
			}
			/* (not even one character fits: one anyway, whole) */
			if (!end)
			{
				end = 1;
				while (end < GUIDE_LAYOUT_LINE_SIZE - 1 && ((unsigned char)text[end] & 0xC0) == 0x80)
					end++;
			}
			fits = end;
		}
		memcpy(line, text, (size_t)fits);
		line[fits] = 0;
		while (fits > 0 && line[fits - 1] == ' ')
			line[--fits] = 0;
		text += fits;
		while (*text == ' ')
			text++;
		if (*text == '\n')
			text++;
		/* (the last line, with more after it: ends in "...") */
		if (count == maximum - 1 && *text)
		{
			char joined[GUIDE_LAYOUT_LINE_SIZE + 4];

			memcpy(joined, line, (size_t)fits + 1);
			memcpy(joined + fits, ELLIPSIS, 4);
			guide_layout_fit(joined, width, size, measure, context, 0, line, sizeof(line));
			/* (the dots on even when the line fit with them) */
			if (strstr(line, ELLIPSIS) == NULL)
			{
				size_t used = strlen(line);

				if (used + 3 < sizeof(line))
					memcpy(line + used, ELLIPSIS, 4);
			}
			if (cut)
				*cut = 1;
		}
		memcpy(lines[count], line, strlen(line) + 1);
		count++;
	}
	return count;
}

/* ---------- the panes */

static struct guide_rect rect(float x, float y, float width, float height)
{
	struct guide_rect result;

	result.x = x;
	result.y = y;
	result.width = width > 0 ? width : 0;
	result.height = height > 0 ? height : 0;
	return result;
}

void guide_layout_page(struct guide_rect pane, int note, int buttons, float line_height,
	struct guide_page_layout *out)
{
	float x = pane.x + GUIDE_PAGE_PADDING, width = pane.width - 2 * GUIDE_PAGE_PADDING;
	float top = pane.y + GUIDE_PAGE_PADDING, bottom = pane.y + pane.height - GUIDE_PAGE_PADDING;
	float picture_height, room, picture_cap;
	int index;

	memset(out, 0, sizeof(*out));
	buttons = buttons < 0 ? 0 : buttons > GUIDE_PAGE_MAXIMUM_BUTTONS ? GUIDE_PAGE_MAXIMUM_BUTTONS : buttons;
	if (line_height <= 0)
		line_height = GUIDE_PAGE_LINE_HEIGHT;
	out->title = rect(x, top, width, GUIDE_PAGE_TITLE_HEIGHT);
	top += GUIDE_PAGE_TITLE_HEIGHT + 4;
	out->status = rect(x, top, width, GUIDE_PAGE_LINE_HEIGHT);
	top += GUIDE_PAGE_LINE_HEIGHT + GUIDE_PAGE_GAP;
	/* (a pane too short for it all: the note goes first, then the second
	button; the main one stays) */
	while (note || buttons > 1)
	{
		float needed = buttons * (GUIDE_PAGE_BUTTON_HEIGHT + GUIDE_PAGE_BUTTON_GAP) +
			(note ? GUIDE_PAGE_NOTE_HEIGHT + GUIDE_PAGE_GAP : 0);

		if (needed <= bottom - top)
			break;
		if (note)
			note = 0;
		else
			buttons--;
	}
	/* (the buttons from the bottom up, the main one on top) */
	out->button_count = buttons;
	for (index = buttons - 1; index >= 0; index--)
	{
		bottom -= GUIDE_PAGE_BUTTON_HEIGHT;
		out->buttons[index] = rect(x, bottom, width, GUIDE_PAGE_BUTTON_HEIGHT);
		bottom -= GUIDE_PAGE_BUTTON_GAP;
	}
	if (buttons)
		bottom -= GUIDE_PAGE_GAP - GUIDE_PAGE_BUTTON_GAP;
	if (note)
	{
		bottom -= GUIDE_PAGE_NOTE_HEIGHT;
		out->note = rect(x, bottom, width, GUIDE_PAGE_NOTE_HEIGHT);
		bottom -= GUIDE_PAGE_GAP;
	}
	/* (the picture 16:9, no taller than a third of the pane, and two lines
	of the description kept below it when they fit) */
	room = bottom - top;
	picture_cap = pane.height * 0.34f;
	picture_height = width * 9.0f / 16.0f;
	if (picture_height > picture_cap)
		picture_height = picture_cap;
	if (picture_height > room - GUIDE_PAGE_GAP - 2 * line_height)
		picture_height = room - GUIDE_PAGE_GAP - 2 * line_height;
	if (picture_height < 24)
		picture_height = 0;
	{
		float picture_width = picture_height * 16.0f / 9.0f;

		if (picture_width > width)
			picture_width = width;
		out->picture = rect(x + (width - picture_width) * 0.5f, top, picture_width, picture_height);
	}
	if (picture_height > 0)
		top += picture_height + GUIDE_PAGE_GAP;
	room = bottom - top;
	out->description_lines = room > 0 ? (int)(room / line_height) : 0;
	out->description = rect(x, top, width, out->description_lines * line_height);
}

void guide_layout_modal(struct guide_rect area, int qr, struct guide_modal_layout *out)
{
	const float padding = 16, gap = 8, title = 16, line = 12, button = 26;
	float side = 0, width, height, y, x;

	memset(out, 0, sizeof(*out));
	/* (the QR as large as the panel allows, up to 168: the phone's camera
	reads it from across a room) */
	if (qr)
	{
		side = area.height - (2 * padding + title + gap + line + 4 + line + 4 + line + gap + button + gap + button +
			2 * gap);
		side = side > 168 ? 168 : side;
		side = side < 64 ? 64 : side;
	}
	width = side + 2 * padding;
	width = width < 280 ? 280 : width;
	width = width > area.width - 24 ? area.width - 24 : width;
	height = padding + title + gap + (qr ? side + gap : 0) + line + 4 + line + 2 * gap + button + padding;
	/* (a question's second line; the QR's link and the button below) */
	height += qr ? line + 4 + gap + button : line;
	x = area.x + (area.width - width) * 0.5f;
	y = area.y + (area.height - height) * 0.5f;
	out->window = rect(x, y, width, height);
	y += padding;
	out->title = rect(x + padding, y, width - 2 * padding, title);
	y += title + gap;
	if (qr)
	{
		out->qr = rect(x + (width - side) * 0.5f, y, side, side);
		y += side + gap;
	}
	/* (a question's line may take two) */
	out->line = rect(x + padding, y, width - 2 * padding, qr ? line : 2 * line);
	y += out->line.height + 4;
	if (qr)
	{
		out->link = rect(x + padding, y, width - 2 * padding, line);
		y += line + 4;
	}
	out->status = rect(x + padding, y, width - 2 * padding, line);
	y += line + 2 * gap;
	if (qr)
	{
		float each = (width - 2 * padding - gap) * 0.5f;

		each = each > 120 ? 120 : each;
		out->button = rect(x + (width - 120) * 0.5f, y, 120, button);
		out->left = rect(x + width * 0.5f - gap * 0.5f - each, y, each, button);
		out->right = rect(x + width * 0.5f + gap * 0.5f, y, each, button);
		out->below = rect(out->left.x, y + button + gap, 2 * each + gap, button);
		return;
	}
	/* (a question: its yes and CANCEL, as wide as each other) */
	{
		float each = (width - 2 * padding - gap) * 0.5f;

		each = each > 120 ? 120 : each;
		/* (CANCEL on the left, where the focus starts; the yes on the right) */
		out->cancel = rect(x + width * 0.5f - gap * 0.5f - each, y, each, button);
		out->button = rect(x + width * 0.5f + gap * 0.5f, y, each, button);
	}
}

int guide_layout_marquee(const char *text, float width, float size, guide_layout_measure measure, void *context,
	unsigned long elapsed, char *out, int out_size)
{
	int length = (int)strlen(text), last = 0, start, step, steps, end;
	unsigned long travel, cycle;

	if (out_size <= 0)
		return 0;
	if (measure(context, size, text) <= width || length >= GUIDE_LAYOUT_LINE_SIZE)
	{
		/* (it fits; or too long to read this way: the usual cut) */
		if (measure(context, size, text) <= width && length < out_size)
		{
			memcpy(out, text, (size_t)length + 1);
			return 0;
		}
		guide_layout_fit(text, width, size, measure, context, 0, out, out_size);
		return 0;
	}
	/* (the first start from which the rest fits: its end showing) */
	for (last = 0; last < length; last++)
	{
		if (((unsigned char)text[last] & 0xC0) != 0x80 && measure(context, size, text + last) <= width)
			break;
	}
	/* (the characters to move past) */
	for (steps = 0, start = 0; start < last; start++)
	{
		if (((unsigned char)text[start] & 0xC0) != 0x80)
			steps++;
	}
	travel = (unsigned long)steps * GUIDE_MARQUEE_STEP;
	cycle = GUIDE_MARQUEE_HOLD + travel + GUIDE_MARQUEE_HOLD;
	elapsed %= cycle;
	step = elapsed < GUIDE_MARQUEE_HOLD ? 0 : elapsed >= GUIDE_MARQUEE_HOLD + travel ? steps :
		(int)((elapsed - GUIDE_MARQUEE_HOLD) / GUIDE_MARQUEE_STEP);
	for (start = 0; step > 0 && start < length; start++)
	{
		if (((unsigned char)text[start + 1] & 0xC0) != 0x80)
			step--;
	}
	/* (from there, as much as fits, cut between characters) */
	end = length;
	while (end > start)
	{
		char line[GUIDE_LAYOUT_LINE_SIZE];

		memcpy(line, text + start, (size_t)(end - start));
		line[end - start] = 0;
		if (measure(context, size, line) <= width)
			break;
		end = character_start(text, end - 1);
	}
	if (end - start >= out_size)
		end = start + character_start(text + start, out_size - 1);
	memcpy(out, text + start, (size_t)(end - start));
	out[end - start] = 0;
	return 1;
}

int guide_layout_scroll_clamp(int scroll, int count, int shown)
{
	int most = count - shown;

	if (most < 0)
		most = 0;
	return scroll < 0 ? 0 : scroll > most ? most : scroll;
}

int guide_layout_scroll_thumb(struct guide_rect track, int count, int shown, int scroll, float min_height,
	struct guide_rect *thumb)
{
	float height;

	if (count <= shown || shown <= 0 || track.height <= 0)
	{
		*thumb = track;
		thumb->height = 0;
		return 0;
	}
	scroll = guide_layout_scroll_clamp(scroll, count, shown);
	height = track.height * (float)shown / (float)count;
	if (height < min_height)
		height = min_height;
	if (height > track.height)
		height = track.height;
	*thumb = track;
	thumb->height = height;
	thumb->y = track.y + (track.height - height) * (float)scroll / (float)(count - shown);
	return 1;
}

/* whether a point is in a rect widened by reach each side */
static int scroll_bar_hit(struct guide_rect rect, float reach, float x, float y)
{
	return x >= rect.x - reach && x < rect.x + rect.width + reach && y >= rect.y && y < rect.y + rect.height;
}

int guide_layout_scroll_bar_pointer(struct guide_scroll_bar *bar, int scroll, float x, float y, int down,
	int pressed, float press_x, float press_y, int *taken)
{
	float room;
	int most, wanted = -1;

	*taken = 0;
	if (bar->thumb.height <= 0 || bar->count <= bar->shown || bar->shown <= 0)
	{
		bar->hover = bar->dragging = 0;
		return -1;
	}
	most = bar->count - bar->shown;
	if (pressed && scroll_bar_hit(bar->track, GUIDE_SCROLL_BAR_REACH, press_x, press_y))
	{
		*taken = 1;
		if (press_y >= bar->thumb.y && press_y < bar->thumb.y + bar->thumb.height)
		{
			bar->dragging = 1;
			bar->grab = press_y - bar->thumb.y;
		}
		else
			wanted = guide_layout_scroll_clamp(scroll + (press_y < bar->thumb.y ? -bar->shown : bar->shown),
				bar->count, bar->shown);
	}
	else if (bar->dragging && !down)
		bar->dragging = 0;
	else if (bar->dragging)
	{
		room = bar->track.height - bar->thumb.height;
		wanted = room > 0 ? (int)((y - bar->grab - bar->track.y) / room * (float)most + 0.5f) : 0;
		wanted = guide_layout_scroll_clamp(wanted, bar->count, bar->shown);
	}
	bar->hover = bar->dragging || scroll_bar_hit(bar->thumb, GUIDE_SCROLL_BAR_REACH, x, y);
	return wanted >= 0 && wanted != scroll ? wanted : -1;
}

/* ---------- a page of lines */

int guide_lines_focusable(const int *kinds, int count, int line)
{
	return line >= 0 && line < count && kinds[line] == GUIDE_LINE_ACTION;
}

int guide_lines_move(const int *kinds, int count, int at, int step)
{
	int direction = step < 0 ? -1 : 1, left = step < 0 ? -step : step;

	if (guide_lines_snap(kinds, count, at, direction) < 0)
		return -1;
	if (!guide_lines_focusable(kinds, count, at))
		return guide_lines_snap(kinds, count, at, direction);
	for (; left > 0; left--)
	{
		int next = at + direction;

		while (next >= 0 && next < count && !guide_lines_focusable(kinds, count, next))
			next += direction;
		if (next < 0 || next >= count)
			break;
		at = next;
	}
	return at;
}

int guide_lines_snap(const int *kinds, int count, int at, int direction)
{
	int line;

	if (direction == 0)
		direction = 1;
	if (guide_lines_focusable(kinds, count, at))
		return at;
	if (at < 0)
		at = 0;
	if (at >= count)
		at = count - 1;
	for (line = at; line >= 0 && line < count; line += direction)
	{
		if (guide_lines_focusable(kinds, count, line))
			return line;
	}
	for (line = at; line >= 0 && line < count; line -= direction)
	{
		if (guide_lines_focusable(kinds, count, line))
			return line;
	}
	return -1;
}

int guide_lines_shown(const int *kinds, const float *heights, int count, int first, float room)
{
	/* (a little slack for float sums) */
	const float slack = 0.5f;
	float used = 0.0f;
	int line;

	if (first < 0)
		first = 0;
	for (line = first; line < count; line++)
	{
		if (used + heights[line] > room + slack)
			break;
		/* (a caption with nothing of its block under it would dangle) */
		if (kinds[line] == GUIDE_LINE_CAPTION && line + 1 < count && used + heights[line] + heights[line + 1] > room + slack)
			break;
		used += heights[line];
	}
	if (line == first && first < count)
		line++;
	return line - first;
}

int guide_lines_scroll(const int *kinds, const float *heights, int count, int chosen, int first, float room)
{
	const float slack = 0.5f;
	int last_start = count, line;
	float used = 0.0f;

	if (count <= 0)
		return 0;
	/* (the last start that still fills the room: the end never floats up) */
	while (last_start > 0 && used + heights[last_start - 1] <= room + slack)
		used += heights[--last_start];
	if (last_start >= count)
		last_start = count - 1;
	if (first < 0)
		first = 0;
	if (chosen >= 0 && chosen < count)
	{
		if (chosen < first)
			first = chosen;
		/* (its block's caption, words and lines over it with it, when it
		is the block's first action and they fit with it) */
		if (first == chosen)
		{
			line = chosen;
			used = heights[chosen];
			while (line > 0 && kinds[line - 1] != GUIDE_LINE_ACTION &&
				used + heights[line - 1] <= room + slack)
			{
				used += heights[--line];
			}
			first = line;
		}
		/* (down as little as it takes to show it) */
		for (;;)
		{
			used = 0.0f;
			for (line = first; line <= chosen; line++)
				used += heights[line];
			if (used <= room + slack || first >= chosen)
				break;
			first++;
		}
	}
	return first > last_start ? last_start : first;
}

/* ---------- the sections down the left */

void guide_layout_sidebar(struct guide_rect area, int count, float item_height, struct guide_sidebar_layout *out)
{
	float gap = GUIDE_SIDEBAR_GAP, room, y;
	int index;

	memset(out, 0, sizeof(*out));
	if (count > GUIDE_SIDEBAR_MOST)
		count = GUIDE_SIDEBAR_MOST;
	if (count < 0)
		count = 0;
	out->count = count;
	/* (the sections squeezed, their gaps first, when they'd pass area's foot) */
	room = area.height;
	if (count > 0 && count * item_height + (count - 1) * gap > room)
	{
		gap = count > 1 ? (room - count * item_height) / (count - 1) : 0;
		if (gap < 0)
		{
			gap = 0;
			item_height = room / count;
		}
	}
	y = area.y;
	for (index = 0; index < count; index++)
	{
		out->items[index].x = area.x;
		out->items[index].y = y;
		out->items[index].width = area.width;
		out->items[index].height = item_height;
		y += item_height + gap;
	}
}

void guide_layout_columns(struct guide_rect body, float gap, float list_share, float minimum_detail,
	struct guide_rect *list, struct guide_rect *detail)
{
	float room = body.width - gap, list_width = room * list_share;

	if (room < 0)
		room = 0;
	if (room - list_width < minimum_detail)
		list_width = room - minimum_detail;
	if (list_width < room * 0.5f)
		list_width = room * 0.5f;
	*list = body;
	list->width = list_width;
	*detail = body;
	detail->x = body.x + list_width + gap;
	detail->width = room - list_width;
}

int guide_sections_go(const int *shown, int count, int current, int wanted)
{
	int step = wanted < current ? -1 : 1, tries;

	if (count <= 0)
		return -1;
	wanted = ((wanted % count) + count) % count;
	for (tries = 0; tries < count; tries++)
	{
		if (shown[wanted])
			return wanted;
		wanted = (wanted + step + count) % count;
	}
	return -1;
}

void guide_layout_form(struct guide_rect area, int fields, struct guide_form_layout *out)
{
	const float padding = 16, gap = 8, title = 16, line = 12, label = 12, box = 22, button = 26;
	float width, height, x, y, each;
	int index;

	memset(out, 0, sizeof(*out));
	fields = fields < 1 ? 1 : fields > GUIDE_FORM_MAXIMUM_FIELDS ? GUIDE_FORM_MAXIMUM_FIELDS : fields;
	out->field_count = fields;
	width = 300;
	width = width > area.width - 24 ? area.width - 24 : width;
	height = padding + title + gap + fields * (label + 2 + box + gap) + line + 4 + line + 2 * gap + button + padding;
	x = area.x + (area.width - width) * 0.5f;
	y = area.y + (area.height - height) * 0.5f;
	out->window = rect(x, y, width, height);
	y += padding;
	out->title = rect(x + padding, y, width - 2 * padding, title);
	y += title + gap;
	for (index = 0; index < fields; index++)
	{
		out->labels[index] = rect(x + padding, y, width - 2 * padding, label);
		y += label + 2;
		out->boxes[index] = rect(x + padding, y, width - 2 * padding, box);
		y += box + gap;
	}
	out->line = rect(x + padding, y, width - 2 * padding, line);
	y += line + 4;
	out->status = rect(x + padding, y, width - 2 * padding, line);
	y += line + 2 * gap;
	each = (width - 2 * padding - gap) * 0.5f;
	each = each > 120 ? 120 : each;
	out->left = rect(x + width * 0.5f - gap * 0.5f - each, y, each, button);
	out->right = rect(x + width * 0.5f + gap * 0.5f, y, each, button);
}

int guide_layout_steam_link(const char *text, char *shown, int size)
{
	static const char scheme[] = "https://", start[] = "https://s.team/q/";
	const char *at;
	int parts = 0, digits = 0, length;

	if (shown && size > 0)
		shown[0] = 0;
	if (!text || strncmp(text, start, sizeof(start) - 1))
		return 0;
	/* (<version>/<id>: two runs of digits and nothing else, so that only
	Steam's own sign-in link is ever opened) */
	for (at = text + sizeof(start) - 1; ; at++)
	{
		if (*at >= '0' && *at <= '9')
		{
			if (++digits > 20)
				return 0;
			continue;
		}
		if (!digits || (*at != '/' && *at))
			return 0;
		parts++;
		digits = 0;
		if (!*at)
			break;
	}
	if (parts != 2)
		return 0;
	length = (int)strlen(text + sizeof(scheme) - 1);
	if (!shown || size <= length)
		return shown == NULL;
	memcpy(shown, text + sizeof(scheme) - 1, (size_t)length + 1);
	return 1;
}
