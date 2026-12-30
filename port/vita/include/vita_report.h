/*
VITA_REPORT.H

Save report: one folder on the card, report-<date>-<time> in the data
folder, with what a bug report needs, for the player to copy off and send
(Halo CE Vita 1.1.3's Save report, its settings' action). The Guide's SAVE
REPORT row and the settings' SAVE REPORT row start it (host/vita_report.c);
the files are copied by host/vita_report_files.c, which is plain C and has
a test of its own (tests/vita_report_test.c).

What a report holds:

	report.txt     the version, the build, the game played, the free
	               memory and space, and each file's size or why it is
	               not there
	halo.log       this run's log, and halo-prev.log, the run before's
	stderr.txt, events.txt
	debug.txt      the game's own log (logs/debug.txt)
	config.toml    the settings that are set: the lines of config.toml
	               that are not comments
	env.txt        the test switches, if the card has the file
	psp2core-...   the newest crash dump of ux0:data, whole, if it is not
	               larger than VITA_REPORT_DUMP_MOST and the card has room

The dump is the program's memory as the system wrote it, and nothing is
taken out of it as it is out of the text files. A report that has one says
so where it says it is saved (vita_report_saved_line), and in report.txt,
so that the player knows before sharing the folder.

Never in it: the saves, the profiles, the maps, the Delta identity, the
updater's files. The text files are copied line by line with what could
let someone else in taken out (vita_report_clean_line): the value after a
word such as token, password, secret or invite, and every public network
address. A log's end is kept, VITA_REPORT_TEXT_MOST at most, as that is
where a fault is.
*/

#ifndef VITA_REPORT_H
#define VITA_REPORT_H

enum
{
	/* a log's end that is copied, at most */
	VITA_REPORT_TEXT_MOST = 2 * 1024 * 1024,
	/* a crash dump is copied whole or not at all */
	VITA_REPORT_DUMP_MOST = 48 * 1024 * 1024,
	/* the card's free space a report leaves, at least */
	VITA_REPORT_SPACE_KEPT = 16 * 1024 * 1024,
	VITA_REPORT_LINE_SIZE = 1024,
};

/* a copy's results below zero */
enum
{
	VITA_REPORT_ABSENT = -1,
	VITA_REPORT_TOO_LARGE = -2,
	VITA_REPORT_NOT_WRITTEN = -3,
};

/* a line, or a part of one (size bytes at most with its NUL), with the
values of secrets and the public IPv4 addresses taken out, written to out
(2 * VITA_REPORT_LINE_SIZE bytes are enough for any part). *inside: zero
at a line's start; kept by the caller from one part of a line to the
next, so that a secret's value is left out to the line's end */
void vita_report_clean_line(const char *line, char *out, int out_size, int *inside);

/* a text file's end (most bytes at most, from the start of a line), cleaned
line by line, written to `to`; settings: only the lines that set something
(config.toml's sections and values, no comments). The bytes written, or a
result below zero */
long vita_report_copy_text(const char *from, const char *to, long most, int settings);

/* a file copied whole if it is not larger than most bytes. The bytes
written, or a result below zero */
long vita_report_copy_whole(const char *from, const char *to, long most);

/* the newest crash dump of a folder (psp2core-*.psp2dmp, by its time, then
its name): its name written, and its size; 0 with none */
int vita_report_newest_dump(const char *folder, char *name, int name_size, long long *bytes);

/* what the Guide says of a saved report (out, size bytes): the folder
`name` in the data folder `data`, and, with a crash dump in it, a line
break and a second sentence saying so. Each sentence fits a toast's one
line (VITA_REPORT_SAID_MOST letters) with the folders' names as they are */
enum
{
	VITA_REPORT_SAID_MOST = 80,
};
#define VITA_REPORT_DUMP_SAID "It includes the newest crash dump, a raw memory image that is not scrubbed."
void vita_report_saved_line(char *out, int size, const char *name, const char *data, int dump);

/* the Vita's side (host/vita_report.c), the game's hooks for a console
port's report (HALO_CONSOLE_PORT_REPORT): begun on a thread of its own (0:
it couldn't be); 0 none, 1 being written, 2 written (line: where it is,
and after a line break that a crash dump is in it), 3 failed (line: why);
and its answer done with */
int console_port_report_start(void);
int console_port_report_state(char *line, int size);
void console_port_report_forget(void);

#endif
