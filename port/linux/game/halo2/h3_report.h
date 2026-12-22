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
	/* (the most medals a row of the medal page shows) */
	H3_REPORT_MEDALS = 16,
	/* (Halo 3's TOP MEDALS list's rows) */
	H3_REPORT_TOP_MEDALS = 3,
};

struct h3_report_ui_row
{
	wchar_t name[48];
	/* "" none */
	char values[H3_REPORT_COLUMNS][24];
	unsigned long color;    /* 0xRRGGBB */
	boolean team_row, local, quit;
	/* (the medal page) the medals earned, most first: each its place in the map's list
	(h3_medals.h) and how many; the total */
	short medal_count;
	short medals[H3_REPORT_MEDALS];
	unsigned short medal_numbers[H3_REPORT_MEDALS];
	long medal_total;
};

struct h3_report_ui_view
{
	/* the page's string id's name ("page_carnage") and its words where the map's are not read */
	char const *page, *page_words;
	/* each column's heading likewise, NULL a column this page has not */
	char const *headings[H3_REPORT_COLUMNS], *heading_words[H3_REPORT_COLUMNS];
	short row_count;
	struct h3_report_ui_row rows[H3_REPORT_ROWS];
	/* the medal page: the rows' medals across the columns' width */
	boolean medals;
	/* the first page: the winner beside the rows, "" a tie */
	boolean summary;
	boolean teams;
	char winner[64];
	/* (the first page) Halo 3's TOP MEDALS under the winner: the game's medals earned most, each
with the player who earned most of it, and how many that player earned */
	short top_medal_count;
	struct
	{
		short medal;
		unsigned short number;
		char player[48];
	} top_medals[H3_REPORT_TOP_MEDALS];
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
