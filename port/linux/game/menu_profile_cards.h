#define SELECTION_BLUE 0xFF2896FFUL

enum
{
	PREVIEW_TOP = 86,
	PREVIEW_BOTTOM = 480 - PREVIEW_TOP,
	FILMSTRIP_ROWS = 5
};

enum { PLAYER_SELECTION_ROWS = 11 };

struct player_selection_view
{
	boolean profiles;
	short count, selected;
	wchar_t const *names[PLAYER_SELECTION_ROWS];
	short colors[PLAYER_SELECTION_ROWS];
	wchar_t const *controls, *difficulty, *level;
};

short menu_player_selection_rows(void);
void menu_player_selection_bounds(short row, rectangle2d *bounds);
void menu_player_selection_draw(struct player_selection_view const *view, point2d offset);

short menu_player_selection_rows(void)
{
	return menu_map_selection_rows() == FILMSTRIP_ROWS ? FILMSTRIP_ROWS : PLAYER_SELECTION_ROWS;
}

void menu_player_selection_bounds(short row, rectangle2d *bounds)
{
	short rows = menu_player_selection_rows();
	boolean strip = rows == FILMSTRIP_ROWS;
	short height = strip ? 56 : 26;
	short travel = PREVIEW_BOTTOM - PREVIEW_TOP - height;
	short top = PREVIEW_TOP + (row * travel + (rows - 1) / 2) / (rows - 1);

	set_rectangle2d(bounds, 20, top, strip ? 389 : 400, top + height);
}

/* the figure occupies the first 143 by 294 texels of each frame,
including the last frame's silhouette for a new profile */
static void player_picture(short color, rectangle2d box, boolean portrait)
{
	struct bitmap_data *bitmap = menu_panel_bitmap(
		"ui\\shell\\main_menu\\settings_select\\player_setup\\player_profile_edit\\color_edit\\player_color_marine_large",
		color == NONE ? COLOR_COUNT : color);
	rectangle2d source;

	if (!bitmap)
		return;
	set_rectangle2d(&source, 0, 0, 143, 294);
	if (portrait)
	{
		/* (the question mark is centred on the chest, 85 texels down) */
		source.y0 = color == NONE ? 44 : 0;
		source.y1 = source.y0 + 82;
		box.x0 += 5;
		box.x1 = box.x0 + 91;
		box.y0 += 2;
		box.y1 -= 2;
	}
	ui_widget_port_draw_portrait(bitmap, &box, &source);
}

static void player_details(struct player_selection_view const *view, rectangle2d panel)
{
	short row = view->selected;
	short color = view->colors[row];
	short x = (panel.x0 + panel.x1) / 2, y = panel.y0;
	short width = view->profiles ? 66 : 132;
	rectangle2d box;

	set_rectangle2d(&box, panel.x0 + 8, y + 8, panel.x1 - 8, y + 36);
	menu_panel_text(&box, color == NONE ? L"Create New" : view->names[row], TRUE, TRUE, 1.0f, SELECTION_BLUE);
	set_rectangle2d(&box, x - width / 2, y + 34, x + width / 2, y + (view->profiles ? 166 : 303));
	player_picture(color, box, FALSE);
	if (view->profiles)
	{
		wchar_t const *labels[] = { L"Controls:", L"Difficulty:", L"Current Level:" };
		wchar_t const *values[] = { view->controls, view->difficulty, view->level };
		short i;

		set_rectangle2d(&box, panel.x0 + 8, y + 168, panel.x1 - 8, panel.y1 - 4);
		if (color == NONE)
		{
			box.y0 += 16;
			selection_lines(box, L"Create a new player profile.", FALSE, 2, 1.0f, 19);
			return;
		}
		for (i = 0; i < NUMBEROF(labels); i++)
		{
			if (!values[i])
				continue;
			box.y0 = selection_lines(box, labels[i], TRUE, 1, 0.84f, 18);
			box.y0 = selection_lines(box, values[i], FALSE, 2, 1.0f, 17) + 7;
		}
	}
}

void menu_player_selection_draw(struct player_selection_view const *view, point2d offset)
{
	boolean strip = menu_player_selection_rows() == FILMSTRIP_ROWS;
	real scale = strip ? 0.86f : 0.95f;
	rectangle2d panel;
	short row;

	set_rectangle2d(&panel, 400, PREVIEW_TOP, 620, PREVIEW_BOTTOM);
	offset_rectangle2d(&panel, offset.x, offset.y);
	menu_panel_draw(&panel);
	for (row = 0; row < view->count; row++)
	{
		boolean selected = row == view->selected;
		rectangle2d box, text;

		menu_player_selection_bounds(row, &box);
		offset_rectangle2d(&box, offset.x, offset.y);
		text = box;
		if (strip || selected)
		{
			box.x1 = panel.x0 - 11;
			menu_panel_draw(&box);
			if (selected)
				menu_panel_join(&panel, box);
		}
		if (strip)
		{
			player_picture(view->colors[row], box, TRUE);
			text.x0 += 96;
		}
		menu_panel_name(&text, view->names[row], MENU_PANEL_CENTER, scale,
			strip ? 0xFF58B8FF : SELECTION_BLUE, TRUE, selected);
	}
	if (view->selected >= 0 && view->selected < view->count)
		player_details(view, panel);
}
