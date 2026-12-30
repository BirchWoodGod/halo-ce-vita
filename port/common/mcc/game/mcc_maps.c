/*
MCC_MAPS.C

The independent MCC menu catalog. Only version 13 Halo 1 MCC caches from
d:\mcc_maps are admitted. The on-disk filename is the level identity; the
cache's internal scenario name may differ. No Xbox or Custom Edition map
list, loader, resource directory or display index is used here.
*/
#ifndef HALO_MCC
#include "../../../linux/include/halo_port_features.h"
#endif
#if !defined(HALO_MCC) || HALO_MCC /* Halo MCC maps (halo_port_features.h, above): a console builds this to nothing */

#include "cseries.h"
#include "errors.h"
#include "../../../linux/game/mcc_cache_format.h"
#include "../../../linux/game/mcc_maps.h"
#include "../../../linux/game/mcc_menu_preview.h"
#include "../../../linux/game/mcc_cache.h"
#include "../../../linux/game/mcc_identity.h"
#include "../../../linux/game/mcc_package.h"
#include "../../../linux/game/mcc_workshop.h"
#include "../../../linux/src/steam_workshop.h"
#include "../../../linux/src/port_config.h"
#include "../../../linux/src/workshop_decisions.h"
#include "../../../linux/src/mcc_manifest.h"
#include "../../../linux/src/mcc_menu_metadata.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xtl.h>

/* main_set_map_name retains 63 characters including the namespace. */
#define MCC_MAP_FILENAME_MAXIMUM (63 - (sizeof(MCC_MAPS_LEVEL_PREFIX) - 1))
#define MCC_MAP_DESCRIPTION_MAXIMUM 127

struct mcc_menu_map
{
	char file_name[MCC_MAP_FILENAME_MAXIMUM + 1];
	char level_name[64];
	char item_id[MCC_WORKSHOP_ID_SIZE];
	wchar_t name[64];
	wchar_t description[MCC_MAP_DESCRIPTION_MAXIMUM + 1];
	boolean campaign, titled;
	short mission_order, next_state;
	char next_mission[64];
	char campaign_title[64];
	char package_title[64];
};

static struct
{
	boolean scanned;
	boolean workshop_enabled, campaigns_enabled;
	short count;
	struct mcc_menu_map maps[MCC_MAPS_MAXIMUM];
} mcc_menu_catalog;

typedef char mcc_display_indices_are_separate[
	MCC_MAPS_FIRST_DISPLAY_INDEX + MCC_MAPS_MAXIMUM <= 0x3000 ? 1 : -1];

static void mcc_map_description_read(struct mcc_menu_map *map)
{
	char path[128];
	unsigned char bytes[1024];
	FILE *file;
	size_t length = 0, position;
	short used = 0;

	snprintf(path, sizeof(path), "%s%s.txt", MCC_MAPS_DIRECTORY, map->file_name);
	file = fopen(path, "rb");
	if (file)
	{
		length = fread(bytes, 1, sizeof(bytes), file);
		fclose(file);
	}
	position = length >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF ? 3 : 0;
	for (; position < length && used < MCC_MAP_DESCRIPTION_MAXIMUM; position++)
	{
		unsigned char value = bytes[position];

		if (value == '\n')
		{
			if (used + 2 > MCC_MAP_DESCRIPTION_MAXIMUM)
				break;
			map->description[used++] = '\r';
			map->description[used++] = '\n';
		}
		else if (value == '\t')
			map->description[used++] = ' ';
		else if (value >= 32 && value < 127)
			map->description[used++] = value;
		else if (value >= 0xC0)
			map->description[used++] = '?';
	}
	while (used && (map->description[used - 1] == ' ' || map->description[used - 1] == '\r' ||
		map->description[used - 1] == '\n'))
		used--;
	map->description[used] = 0;
	if (!used)
	{
		wchar_t const *fallback = map->campaign ? L"An MCC campaign map" : L"An MCC map";

		for (used = 0; fallback[used]; used++)
			map->description[used] = fallback[used];
		map->description[used] = 0;
	}
}

/* (mcc_cache_source's reader, over a file) */
static int mcc_maps_file_read(void *context, uint32_t offset, uint32_t bytes, void *out)
{
	FILE *stream = context;

	return stream && offset <= 0x7FFFFFFFu && !fseek(stream, (long)offset, SEEK_SET) &&
		fread(out, 1, bytes, stream) == bytes;
}

/* registers a map: NULL when it is listed (or already was), else why it can't be: a word or two for the
Workshop page, and the log's detail */
static char const *mcc_map_register(char const *name, char const **detail)
{
	/* (the detail naming another game, kept for the caller) */
	static char other_game_detail[64];
	char const *other_game = NULL;
	enum mcc_cache_status status;
	char path[128], candidate[128], canonical[64];
	char const *display;
	unsigned char header[MCC_CACHE_HEADER_BYTES];
	struct mcc_cache_identity identity;
	char cache_name[sizeof(identity.name) + 1];
	struct mcc_menu_map *map;
	struct mcc_workshop_item item;
	FILE *file;
	long file_size;
	size_t name_length = strlen(name), index;
	boolean start_word = TRUE;

	if (!name_length || name_length > MCC_MAP_FILENAME_MAXIMUM)
	{
		*detail = "its file name is too long for a level name";
		return "Name too long";
	}
	snprintf(candidate, sizeof(candidate), "%s%s", MCC_MAPS_LEVEL_PREFIX, name);
	if (!mcc_package_name(candidate, canonical))
	{
		*detail = "its file name has characters a level name can't";
		return "Name not usable";
	}
	name = canonical + sizeof(MCC_MAPS_LEVEL_PREFIX) - 1;
	for (index = 0; index < (size_t)mcc_menu_catalog.count; index++)
	{
		if (!csstrcasecmp(mcc_menu_catalog.maps[index].file_name, name))
			return NULL;
	}
	if (mcc_menu_catalog.count == MCC_MAPS_MAXIMUM)
	{
		*detail = "the MCC catalog is full";
		return "Too many maps";
	}
	snprintf(path, sizeof(path), "%s%s.map", MCC_MAPS_DIRECTORY, name);
	file = fopen(path, "rb");
	if (!file)
	{
		*detail = "its .map file can't be opened";
		return "Map unreadable";
	}
	if (fseek(file, 0, SEEK_END) || (file_size = ftell(file)) < 0 || fseek(file, 0, SEEK_SET) ||
		fread(header, 1, sizeof(header), file) != sizeof(header))
	{
		fclose(file);
		*detail = "its .map file is shorter than a cache header";
		return "Map damaged";
	}
	status = mcc_cache_identify(header, sizeof(header), (uint64_t)file_size, &identity);
	if (status == MCC_CACHE_BAD_HEADER || status == MCC_CACHE_OTHER_GAME)
	{
		/* (another Halo game's map, MCC's Halo 2 or Halo 3: said by name,
		from as much of its header as tells, mcc_cache_other_game_read) */
		struct mcc_cache_source whole;

		whole.context = file;
		whole.read = mcc_maps_file_read;
		whole.size = (uint64_t)file_size;
		other_game = mcc_cache_other_game_read(&whole);
	}
	fclose(file);
	if (other_game)
	{
		snprintf(other_game_detail, sizeof(other_game_detail), "its .map file is a %s map, not Halo 1's", other_game);
		*detail = other_game_detail;
		return "Not a Halo 1 map";
	}
	switch (status)
	{
	case MCC_CACHE_OK:
		break;
	case MCC_CACHE_BAD_HEADER:
	case MCC_CACHE_WRONG_VERSION:
	case MCC_CACHE_OTHER_GAME:
		*detail = "its .map file is not a Halo 1 MCC cache (version 13)";
		return "Not an MCC map";
	case MCC_CACHE_BAD_FILE_SIZE:
		*detail = "its .map file is shorter than its header says";
		return "Map incomplete";
	default:
		*detail = "its .map file's header is damaged";
		return "Map damaged";
	}
	map = &mcc_menu_catalog.maps[mcc_menu_catalog.count++];
	memset(map, 0, sizeof(*map));
	memcpy(map->file_name, name, name_length + 1);
	snprintf(map->level_name, sizeof(map->level_name), "%s%s", MCC_MAPS_LEVEL_PREFIX, name);
	if (mcc_workshop_local_item(map->level_name, &item))
		strcpy(map->item_id, item.id);
	map->campaign = identity.scenario_type == 0;
	display = strrchr(name, '\\');
	display = display ? display + 1 : name;
	/* (a file that is just a number, as a Workshop item may name its map,
	20.map: the cache's own name for the level, when it has a printable one
	that is more than a number) */
	if (!display[strspn(display, "0123456789")])
	{
		size_t length = 0;

		while (length < sizeof(identity.name) && identity.name[length] >= 32 && identity.name[length] < 127)
		{
			cache_name[length] = identity.name[length];
			length++;
		}
		cache_name[length] = 0;
		if ((length == sizeof(identity.name) || !identity.name[length]) && cache_name[strspn(cache_name, "0123456789 ")])
			display = cache_name;
	}
	for (index = 0; display[index]; index++)
	{
		unsigned char character = (unsigned char)display[index];

		if (character == '_')
			character = ' ';
		else if (start_word && character >= 'a' && character <= 'z')
			character -= 'a' - 'A';
		map->name[index] = character >= 32 && character < 127 ? character : '?';
		start_word = character == ' ';
	}
	mcc_map_description_read(map);
	return NULL;
}

static int mcc_map_order(void const *left, void const *right)
{
	struct mcc_menu_map const *a = left, *b = right;
	char package_a[64], package_b[64];
	if ((a->mission_order || b->mission_order) &&
		mcc_workshop_package_folder(a->level_name, package_a) &&
		mcc_workshop_package_folder(b->level_name, package_b) && !csstrcasecmp(package_a, package_b))
	{
		int order_a = a->mission_order ? a->mission_order : MCC_MANIFEST_MAXIMUM_MISSIONS + 1;
		int order_b = b->mission_order ? b->mission_order : MCC_MANIFEST_MAXIMUM_MISSIONS + 1;
		if (order_a != order_b) return order_a - order_b;
	}
	return csstrcasecmp(((struct mcc_menu_map const *)left)->file_name,
		((struct mcc_menu_map const *)right)->file_name);
}

static boolean mcc_map_package_is_item(char const *package);

/* a campaign level's missions in their package's order: game.mcc_campaigns,
or (WORKSHOP_CAMPAIGN_ORDER_ALWAYS, workshop_decisions.h) a Workshop item's
own levels, whatever the setting says */
boolean mcc_maps_campaign_order(char const *level_name)
{
	char package[64];

	if (config_boolean("game.mcc_campaigns"))
		return TRUE;
	return WORKSHOP_CAMPAIGN_ORDER_ALWAYS && level_name && mcc_workshop_package_folder(level_name, package) &&
		mcc_map_package_is_item(package);
}

static void mcc_maps_campaign_metadata(void)
{
	static struct mcc_manifest manifest;
	char previous[64] = "", package[64], reason[128];
	int result = 0;
	short index;
	/* The first sort groups package paths. Read each manifest once, keeping
     * its missing binary entries so progression cannot jump a missing level. */
	for (index = 0; index < mcc_menu_catalog.count; index++)
	{
		struct mcc_menu_map *map = &mcc_menu_catalog.maps[index];
		int mission;
		if (!map->campaign || !mcc_workshop_package_folder(map->level_name, package) ||
			!mcc_maps_campaign_order(map->level_name)) continue;
		if (csstrcasecmp(previous, package))
		{
			strcpy(previous, package);
			result = mcc_manifest_for_level(map->level_name, &manifest, reason);
			if (result < 0) error(_error_silent, "mcc campaign %s: %s", package, reason);
		}
		if (result != 1) continue;
		for (mission = 0; mission < manifest.count; mission++)
		{
			char const *title;
			size_t n;
			if (csstrcasecmp(strrchr(map->level_name, '\\') + 1, manifest.missions[mission].name)) continue;
			map->mission_order = (short)(mission + 1);
			strcpy(map->campaign_title, manifest.title);
			title = manifest.missions[mission].title;
			if (title[0])
			{
				for (n = 0; title[n] && n < 63; n++) map->name[n] = (unsigned char)title[n] >= 32 && (unsigned char)title[n] < 127 ? title[n] : '?';
				map->name[n] = 0;
				map->titled = TRUE;
			}
			map->next_state = 2;
			if (mission + 1 < manifest.count)
			{
				int written = snprintf(map->next_mission, sizeof(map->next_mission), "%s%s\\%s",
					MCC_MAPS_LEVEL_PREFIX, package, manifest.missions[mission + 1].name);
				map->next_state = written > 0 && written < (int)sizeof(map->next_mission) ? 1 : -1;
			}
			break;
		}
	}
	qsort(mcc_menu_catalog.maps, (size_t)mcc_menu_catalog.count, sizeof(mcc_menu_catalog.maps[0]), mcc_map_order);
}

static void mcc_maps_menu_metadata(void)
{
	static struct mcc_menu_metadata metadata[2];
	char previous[64] = "", package[64], root[1024];
	boolean loaded[2] = { FALSE, FALSE };
	short index;
	for (index = 0; index < mcc_menu_catalog.count; index++)
	{
		struct mcc_menu_map *map = &mcc_menu_catalog.maps[index];
		struct steam_workshop_map_text const *text;
		int family = map->campaign ? 1 : 0;
		size_t n;
		if (map->campaign && !mcc_maps_campaign_order(map->level_name)) continue;
		if (!mcc_workshop_package_folder(map->level_name, package)) continue;
		if (csstrcasecmp(previous, package))
		{
			strcpy(previous, package);
			loaded[0] = loaded[1] = FALSE;
			memset(metadata, 0, sizeof(metadata));
		}
		if (!loaded[family])
		{
			loaded[family] = TRUE;
			if (mcc_manifest_package_root(map->level_name, root))
				mcc_menu_metadata_load(root, family, &metadata[family]);
		}
		strcpy(map->package_title, metadata[family].title);
		text = mcc_menu_metadata_find(&metadata[family], strrchr(map->level_name, '\\') + 1);
		if (!text || !text->title[0]) continue;
		for (n = 0; text->title[n] && n < 63; n++)
			map->name[n] = (unsigned char)text->title[n] >= 32 && (unsigned char)text->title[n] < 127 ? text->title[n] : '?';
		map->name[n] = 0;
		map->titled = TRUE;
	}
}

static boolean mcc_map_package_is_item(char const *package)
{
	size_t length;

	for (length = 0; package[length]; length++)
	{
		if (package[length] < '0' || package[length] > '9')
			return FALSE;
	}
	return length > 0;
}

/* the item's title on the map cards, under "Steam Workshop": the cards'
description lines don't wrap, so it is broken between words into lines of
at most MCC_MAP_CARD_LINE characters (a longer word split), at most
MCC_MAP_CARD_LINES of them, the last ending "..." if more is left. Into
description from used; the new end */
#define MCC_MAP_CARD_LINE 17
#define MCC_MAP_CARD_LINES 3

static short mcc_map_card_lines(char const *title, wchar_t *description, short used)
{
	short lines = 0, length = (short)strlen(title), start = 0;

	while (start < length && lines < MCC_MAP_CARD_LINES)
	{
		short end = (short)MIN(start + MCC_MAP_CARD_LINE, length), index;

		/* (between words: the last space that fits, else the whole line) */
		if (end < length && title[end] != ' ')
		{
			short space = end;

			while (space > start && title[space] != ' ')
				space--;
			if (space > start)
				end = space;
		}
		if (lines)
		{
			if (used + 2 >= MCC_MAP_DESCRIPTION_MAXIMUM)
				break;
			description[used++] = '\r';
			description[used++] = '\n';
		}
		lines++;
		/* (the last line, more left: its end makes room for "...") */
		if (lines == MCC_MAP_CARD_LINES && end < length)
		{
			while (end > start && end - start > MCC_MAP_CARD_LINE - 3)
			{
				short space = (short)(end - 1);

				while (space > start && title[space] != ' ')
					space--;
				end = space > start ? space : (short)(start + MCC_MAP_CARD_LINE - 3);
			}
		}
		for (index = start; index < end && used < MCC_MAP_DESCRIPTION_MAXIMUM; index++)
			description[used++] = (unsigned char)title[index] >= 32 && (unsigned char)title[index] < 127 ? title[index] : '?';
		if (lines == MCC_MAP_CARD_LINES && end < length)
		{
			for (index = 0; index < 3 && used < MCC_MAP_DESCRIPTION_MAXIMUM; index++)
				description[used++] = '.';
		}
		start = end;
		while (start < length && title[start] == ' ')
			start++;
	}
	return used;
}

/* The Workshop title and description of a level in an item's package folder: TRUE if the catalog has it. */
static boolean mcc_map_workshop_title(struct mcc_menu_map *map)
{
	char const *base = strrchr(map->file_name, '\\');
	char package[64];
	size_t length = base ? (size_t)(base - map->file_name) : 0, index, used;
	short item;

	if (!base || length >= sizeof(package))
		return FALSE;
	memcpy(package, map->file_name, length);
	package[length] = 0;
	if (!mcc_map_package_is_item(package))
		return FALSE;
	for (item = 0; item < steam_workshop_count(); item++)
	{
		struct steam_workshop_map const *entry = steam_workshop_map(item);
		char const *title, *item_title;

		if (strcmp(entry->item_id, package) || csstrcasecmp(entry->name, base + 1))
			continue;
		title = entry->title;
		item_title = entry->item_title;
		for (index = 0; title[index] && index < 63; index++)
			map->name[index] = (unsigned char)title[index] >= 32 && (unsigned char)title[index] < 127 ? title[index] : '?';
		map->name[index] = 0;
		{
			static char const heading[] = "Steam Workshop\r\n";

			for (used = 0; heading[used]; used++)
				map->description[used] = heading[used];
			used = (size_t)mcc_map_card_lines(item_title, map->description, (short)used);
			map->description[used] = 0;
		}
		map->titled = TRUE;
		return TRUE;
	}
	return FALSE;
}

/* One package level, plus its fixed Workshop maps directory. The nested disk
 * layout never becomes part of a saved or network level identity. */
static void mcc_maps_scan_directory(char const *package, boolean nested)
{
    WIN32_FIND_DATAA data;
    HANDLE find;
    char pattern[128];
    snprintf(pattern,sizeof(pattern),"%s%s%s%s*.*",MCC_MAPS_DIRECTORY,package,
        package[0] ? "\\" : "",nested ? "maps\\" : "");
    find=FindFirstFileA(pattern,&data);
    if (find==INVALID_HANDLE_VALUE) return;
    do {
        char name[sizeof(data.cFileName)+1], relative[128], candidate[128], canonical[64];
        char *extension;
        size_t length;
        memcpy(name,data.cFileName,sizeof(data.cFileName));
        name[sizeof(data.cFileName)]=0;
        length=strlen(name);
        if (!length || strpbrk(name,"/\\") || length>58) continue;
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (package[0]) {
                if (!nested && !csstrcasecmp(name,"maps")) mcc_maps_scan_directory(package,TRUE);
                continue;
            }
            if (!csstrcasecmp(name,"_shared")) continue;
            snprintf(candidate,sizeof(candidate),"%s%s\\x",MCC_MAPS_LEVEL_PREFIX,name);
            if (mcc_package_name(candidate,canonical)) mcc_maps_scan_directory(name,FALSE);
            continue;
        }
        extension=strrchr(name,'.');
        if (!extension || csstrcasecmp(extension+1,"map")) continue;
        *extension=0;
        if (!csstrcasecmp(name,"sounds") || !csstrcasecmp(name,"bitmaps") || !csstrcasecmp(name,"loc")) continue;
        snprintf(relative,sizeof(relative),"%s%s%s",package,package[0] ? "\\" : "",name);
        {
            char const *detail=NULL,*reason=mcc_map_register(relative,&detail);
            if (reason) error(_error_silent,"mcc maps: %s\\%s can't be listed: %s",mcc_maps_folder(),relative,detail);
        }
    } while (FindNextFileA(find,&data));
    CloseHandle(find);
}

static void mcc_maps_scan(void)
{
    short i;
    boolean workshop = config_boolean("game.workshop_maps");
    boolean campaigns = config_boolean("game.mcc_campaigns");
    if (mcc_menu_catalog.scanned && mcc_menu_catalog.workshop_enabled == workshop &&
        mcc_menu_catalog.campaigns_enabled == campaigns) return;
    if (mcc_menu_catalog.scanned) mcc_maps_rescan();
    mcc_menu_catalog.workshop_enabled = workshop;
    mcc_menu_catalog.campaigns_enabled = campaigns;
    mcc_menu_catalog.scanned=TRUE;
    mcc_menu_catalog.count=0;
    mcc_maps_scan_directory("",FALSE);
    /* The subscribed Steam Workshop items: each map is the level mcc_maps\<item id>\<map name>. */
    for (i=0;i<steam_workshop_count();i++) {
        struct steam_workshop_map const *item=steam_workshop_map(i);
        char relative[128];
        char const *reason,*detail=NULL;
        snprintf(relative,sizeof(relative),"%s\\%s",item->item_id,item->name);
        reason=mcc_map_register(relative,&detail);
        /* (logged, and said on the item's Workshop page: guide_workshop.c) */
        if (reason) steam_workshop_unlisted(item->item_id,item->name,reason,detail);
    }
    /* (the Workshop maps that can't be listed, the scan's and these: in the log, each once a scan) */
    {
        int which,unlisted=steam_workshop_item_unlisted(NULL,0,NULL,NULL,NULL,NULL);
        for (which=0;which<unlisted;which++) {
            char id[STEAM_WORKSHOP_ID_SIZE],map[64],reason[STEAM_WORKSHOP_REASON_SIZE],detail[STEAM_WORKSHOP_DETAIL_SIZE];
            steam_workshop_item_unlisted(NULL,which,id,map,reason,detail);
            if (map[0]) error(_error_silent,"mcc maps: Workshop item %s, map %s can't be listed: %s (%s)",id,map,detail,reason);
            else error(_error_silent,"mcc maps: Workshop item %s: %s (%s)",id,detail,reason);
        }
    }
    qsort(mcc_menu_catalog.maps,(size_t)mcc_menu_catalog.count,sizeof(mcc_menu_catalog.maps[0]),mcc_map_order);
    /* Read supplied titles independently of Steam (also for Android imports).
     * Identities stay in level_name, never in the level's display label. */
    for (i=0;i<mcc_menu_catalog.count;i++) {
        struct mcc_menu_map *map=&mcc_menu_catalog.maps[i];
        char const *base=strrchr(map->file_name,'\\');
        if (base && mcc_map_workshop_title(map)) continue;
        if (base) {
            char package[64];
            size_t n,k,length=(size_t)(base-map->file_name);
            memcpy(package,map->file_name,length);package[length]=0;
            if (mcc_map_package_is_item(package)) continue;
            /* Preserve the established human-named package disambiguator. */
            for (n=0;map->name[n];n++) {}
            map->name[n++]=' ';map->name[n++]='[';
            for (k=0;k<length;k++) map->name[n++]=(unsigned char)package[k];
            map->name[n++]=']';map->name[n]=0;
        }
    }
    mcc_maps_campaign_metadata();
    mcc_maps_menu_metadata();
    error(_error_silent,"mcc maps: %d maps found in mcc_maps and its packages",mcc_menu_catalog.count);
}

int mcc_maps_next_mission(char const *level_name, char next[64])
{
	short index, target;
	struct mcc_menu_map const *map;
	next[0] = 0;
	if (!mcc_maps_campaign_order(level_name)) return 0;
	index = mcc_maps_find(level_name);
	if (index == NONE) return 0;
	map = &mcc_menu_catalog.maps[index];
	if (!map->campaign || !map->mission_order) return 0;
	if (map->next_state != 1) return map->next_state;
	strcpy(next, map->next_mission);
	target = mcc_maps_find(next);
	return target != NONE && mcc_menu_catalog.maps[target].campaign ? 1 : -1;
}

/* port: the folder MCC maps are read from: maps_mcc, or GulchCE's mcc_maps
when only it is there */
char const *mcc_maps_directory(void)
{
    WIN32_FIND_DATAA data;
    HANDLE find=FindFirstFileA("d:\\maps_mcc",&data);

    if (find!=INVALID_HANDLE_VALUE) {CloseHandle(find);return MCC_MAPS_FOLDER;}
    find=FindFirstFileA("d:\\mcc_maps",&data);
    if (find!=INVALID_HANDLE_VALUE) {CloseHandle(find);return MCC_MAPS_FALLBACK_FOLDER;}
    return MCC_MAPS_FOLDER;
}

/* (its name: maps_mcc or mcc_maps) */
char const *mcc_maps_folder(void)
{
    return mcc_maps_directory()==MCC_MAPS_FALLBACK_FOLDER ? "mcc_maps" : "maps_mcc";
}

static unsigned long mcc_maps_rescans;

void mcc_maps_rescan(void)
{
	mcc_maps_rescans++;
	mcc_menu_preview_clear();
	mcc_cache_precache_clear();
	steam_workshop_scan();
	mcc_menu_catalog.scanned = FALSE;
}

unsigned long mcc_maps_rescan_count(void)
{
	return mcc_maps_rescans;
}

short mcc_maps_count(boolean multiplayer_only)
{
	short index, count = 0;

	mcc_maps_scan();
	for (index = 0; index < mcc_menu_catalog.count; index++)
	{
		if (!multiplayer_only || !mcc_menu_catalog.maps[index].campaign)
			count++;
	}
	return count;
}

/* the Workshop item the Guide's PLAY handed to the menus (pc_menu_workshop_play):
its maps lead the type lists, and its campaign list opens on its first */
static struct
{
	char prefix[80];
	boolean focus;
} mcc_maps_first;

void mcc_maps_set_first_item(char const *item_id)
{
	if (item_id && *item_id)
		snprintf(mcc_maps_first.prefix, sizeof(mcc_maps_first.prefix), MCC_MAPS_LEVEL_PREFIX "%s\\", item_id);
	else
		mcc_maps_first.prefix[0] = 0;
	mcc_maps_first.focus = mcc_maps_first.prefix[0] != 0;
}

char const *mcc_maps_first_item(void)
{
	return mcc_maps_first.prefix;
}

boolean mcc_maps_level_first(char const *level_name)
{
	return mcc_maps_first.prefix[0] && level_name &&
		!_strnicmp(level_name, mcc_maps_first.prefix, strlen(mcc_maps_first.prefix));
}

boolean mcc_maps_take_first_focus(void)
{
	boolean focus = mcc_maps_first.focus;

	mcc_maps_first.focus = FALSE;
	return focus && mcc_maps_type_count(TRUE) && mcc_maps_level_first(mcc_maps_level_name(mcc_maps_type_index(0, TRUE)));
}

short mcc_maps_type_count(boolean campaign)
{
	short index, count = 0;

	mcc_maps_scan();
	for (index = 0; index < mcc_menu_catalog.count; index++)
	{
		if (mcc_menu_catalog.maps[index].campaign == campaign)
			count++;
	}
	return count;
}

short mcc_maps_type_index(short row, boolean campaign)
{
	short index, pass;

	mcc_maps_scan();
	if (row < 0)
		return NONE;
	/* (the item PLAY handed over first, then the rest in their order) */
	for (pass = mcc_maps_first.prefix[0] ? 0 : 1; pass < 2; pass++)
	{
		for (index = 0; index < mcc_menu_catalog.count; index++)
		{
			struct mcc_menu_map const *map = &mcc_menu_catalog.maps[index];

			if (map->campaign == campaign && (mcc_maps_first.prefix[0] == 0 || mcc_maps_level_first(map->level_name) == !pass) &&
				row-- == 0)
			{
				return index;
			}
		}
	}
	return NONE;
}

short mcc_maps_find(char const *level_name)
{
	short index;
    char canonical[64];

	if (!mcc_package_name(mcc_identity_local_name(level_name), canonical))
		return NONE;
	mcc_maps_scan();
	for (index = 0; index < mcc_menu_catalog.count; index++)
	{
		if (!csstrcasecmp(canonical, mcc_menu_catalog.maps[index].level_name))
			return index;
	}
	return NONE;
}

char const *mcc_maps_level_name(short index)
{
	mcc_maps_scan();
	return index >= 0 && index < mcc_menu_catalog.count ? mcc_menu_catalog.maps[index].level_name : NULL;
}

wchar_t const *mcc_maps_name(short index)
{
	mcc_maps_scan();
	return index >= 0 && index < mcc_menu_catalog.count ? mcc_menu_catalog.maps[index].name : L"";
}

wchar_t const *mcc_maps_description(short index)
{
	mcc_maps_scan();
	return index >= 0 && index < mcc_menu_catalog.count ? mcc_menu_catalog.maps[index].description : L"";
}

boolean mcc_maps_campaign(short index)
{
	mcc_maps_scan();
	return index >= 0 && index < mcc_menu_catalog.count && mcc_menu_catalog.maps[index].campaign;
}

boolean mcc_maps_level_campaign(char const *level_name)
{
	return mcc_maps_campaign(mcc_maps_find(level_name));
}

boolean mcc_maps_workshop_title(char const *item_id, char *title, unsigned size)
{
	return steam_workshop_item_title(item_id, title, size) && title[0];
}
#endif /* HALO_MCC */
