/*
GAMETYPE_FOLDER.H

The player's game type files: <save root>/gametypes/<name>.toml, in the
dedicated server's format (server/docs/playlists.md, Game type files), so
that one can be copied to a server's admin/gametypes and back. The files'
text only: the game reads and writes them with the server's parser
(port/common/server/host/server_config.c) and plays them as the server does
(port/common/server/host/server_gametype_variant.c, port/common/content/game/gametype_files.c).

Each function takes the folder; the game passes
platform_folder(_port_folder_gametypes). No SDL or game dependency.
*/

#ifndef __HALO_GAMETYPE_FOLDER_H
#define __HALO_GAMETYPE_FOLDER_H

enum
{
	/* a file's name without .toml, with its end: 1 to 31 of a-z, 0-9, _
	and -, the first a letter or digit (the server's game type names) */
	GAMETYPE_FOLDER_NAME_SIZE = 32,
	/* a file's text, at most (the server's SERVER_GAMETYPE_TEXT_SIZE) */
	GAMETYPE_FOLDER_TEXT_SIZE = 4096,
	/* a Halo PC, Custom Edition or Mac game type's folder's name, at most
	(with its end), and its blam.lst, at most (Halo PC's are 8192 bytes,
	the record at the start) */
	GAMETYPE_FOLDER_BLAM_NAME_SIZE = 128,
	GAMETYPE_FOLDER_BLAM_SIZE = 8192,
};

/* whether name is a game type file's name */
int gametype_folder_name_valid(const char *name);

/* the names of the folder's game type files (those with a valid name),
sorted, at most maximum: their count */
int gametype_folder_list(const char *folder, char names[][GAMETYPE_FOLDER_NAME_SIZE], int maximum);

/* a file's text into text (size bytes, ended): its length, or -1 if there
is no such file or it is larger than size - 1 bytes */
int gametype_folder_read(const char *folder, const char *name, char *text, int size);

/* a file written whole (a new file beside it, renamed over it), the folder
made if it is not there: 1, else 0 (nothing changed) */
int gametype_folder_write(const char *folder, const char *name, const char *text);

/* a file deleted: 1, else 0 (there was none) */
int gametype_folder_remove(const char *folder, const char *name);

/* Halo PC's, Custom Edition's and the Mac's game type files: each a
folder of its own that holds a blam.lst, as those games keep them, put in
the folder as it is. Their folders' names, sorted, at most maximum: their
count */
int gametype_folder_list_blam(const char *folder, char names[][GAMETYPE_FOLDER_BLAM_NAME_SIZE], int maximum);

/* such a folder's blam.lst (name: the folder's) into bytes, at most size:
its length, or -1 if there is none or it is larger. Only read */
int gametype_folder_read_blam(const char *folder, const char *name, unsigned char *bytes, int size);

/* the blam.lst files made game type files already, a line each (a folder's
name and its file's hash, as the caller makes it) in the folder's
blam_imported.txt: so one is made a file once, and a game type deleted or
changed in the game stays so. Whether line is there; and line added: 1,
else 0 */
int gametype_folder_blam_done(const char *folder, const char *line);
int gametype_folder_blam_mark(const char *folder, const char *line);

#endif
