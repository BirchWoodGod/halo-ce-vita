/*
H3_REPORT.H

Halo 3's carnage report at the end of a multiplayer game on a Halo 3 level,
in this engine's plain table's place: Halo 3's own screen
(ui\halox\carnage_report\carnage_report, of its mainmenu.map), its pages,
their headings, the winner and what the buttons do. What it shows is
h3_report.c's; how it is read and drawn h3_report_ui.inc's (h3_forge_ui.c).
*/

#ifndef H3_REPORT_H
#define H3_REPORT_H

enum
{
	H3_REPORT_COLUMNS = 4,
	/* (Halo 3's list's) */
	H3_REPORT_ROWS = 16,
};

struct h3_report_ui_row
{
	wchar_t name[48];
	/* "" none */
	char values[H3_REPORT_COLUMNS][24];
	unsigned long color;    /* 0xRRGGBB */
	boolean team_row, local, quit;
};

struct h3_report_ui_view
{
	/* the page's string id's name ("page_carnage") and its words where the map's are not read */
	char const *page, *page_words;
	/* each column's heading likewise, NULL a column this page has not */
	char const *headings[H3_REPORT_COLUMNS], *heading_words[H3_REPORT_COLUMNS];
	short row_count;
	struct h3_report_ui_row rows[H3_REPORT_ROWS];
	/* the first page: the winner beside the rows, "" a tie */
	boolean summary;
	boolean teams;
	char winner[64];
	/* what the buttons do, "" that one nothing */
	char accept[32], back[32];
	boolean more_above, more_below;
};

/* ---------- h3_report_ui.inc */

boolean h3_report_ui_available(void);
boolean h3_report_ui_draw(struct h3_report_ui_view const *view);

/* ---------- h3_report.c */

/* (game_engine.c) whether the report stands in the plain table's place */
boolean h3_report_wanted(void);
int h3_report_draw(void);

#endif
