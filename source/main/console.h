/*
CONSOLE.H

header included in hcex build.
*/

#ifndef __CONSOLE_H
#define __CONSOLE_H
#pragma once

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

/* ---------- prototypes/CONSOLE.C */

void console_initialize(void);
void console_initialize_for_new_map(void);
void console_open(void);
void console_close(void);
#ifndef HALO_XBOX_CONSOLE
/* port: the controllers while the console is open (console.c), each frame
before the game and the menus read them */
void console_input_update(void);
#endif
boolean console_is_active(void);
void console_printf(boolean clear, const char *format, ...);
/* port: the telnet console's line run as the setting command, when it is
one (port_config.c's config_console_command): TRUE if it was */
boolean console_setting_line(char const *line);
void console_warning(const char *format, ...);
void console_startup(void);
/* port: a file of console commands run as init.txt's are (console.c) */
void console_execute_initial_commands(char const *path);
void console_dispose(void);
boolean console_update(void);

/* ---------- globals */

extern boolean console_dump_to_file;

/* ---------- public code */

#endif // __CONSOLE_H
