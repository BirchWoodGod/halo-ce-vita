/*
POSIX.H

Boundary between the XDK-facing platform layer and glibc.

Everything except posix_*.c is compiled with the game's MSVC-compatible ABI
(-malign-double, 16-bit wchar_t, XDK headers), under which glibc structures
with 64-bit members, such as struct stat and struct dirent, have the wrong
layout. The posix_*.c files are compiled with the host ABI instead and expose
these helpers, whose parameters are all 32-bit scalars or pointers to structs
made only of 32-bit members so both sides agree on the layout.
*/

#ifndef __HALO_LINUX_POSIX_H
#define __HALO_LINUX_POSIX_H

/* 32-bit on both sides of the boundary. The Android port compiles these
files into its 64-bit host, where long is 64-bit, and calls them from its
ILP32 guest (port/android/README.md). */
#ifdef __LP64__
typedef int posix_long;
typedef unsigned int posix_ulong;
#else
typedef long posix_long;
typedef unsigned long posix_ulong;
#endif

enum
{
	_posix_file_is_directory = 1 << 0,
	_posix_file_is_read_only = 1 << 1,
};

struct posix_file_information
{
	posix_ulong flags;
	posix_ulong size_low;
	posix_ulong size_high;
	/* seconds and nanoseconds since the Unix epoch */
	posix_ulong modification_seconds;
	posix_ulong modification_nanoseconds;
	posix_ulong access_seconds;
	posix_ulong access_nanoseconds;
	posix_ulong creation_seconds;
	posix_ulong creation_nanoseconds;
};

/* stat()/fstat(); return 0 on success or -1 with errno set */
int posix_stat(const char *path, struct posix_file_information *information);
int posix_fstat(int descriptor, struct posix_file_information *information);

/* set access and modification times; a zero seconds value leaves it alone */
int posix_set_file_times(const char *path,
	posix_ulong access_seconds, posix_ulong access_nanoseconds,
	posix_ulong modification_seconds, posix_ulong modification_nanoseconds);

/* 64-bit file positioning on a descriptor */
/* names the code at an address (a symbol, or module+offset) without
allocating, for crash backtraces */
void posix_describe_address(void *address, char *buffer, posix_ulong size);
/* a code address's module and its offset in it; 0 if no module has it */
int posix_code_address_offset(void const *address, char *module, unsigned long module_size,
	unsigned long long *offset);

int posix_seek(int descriptor, posix_long offset_low, posix_long offset_high, int whence,
	posix_ulong *position_low, posix_ulong *position_high);
int posix_truncate(int descriptor, posix_ulong size_low, posix_ulong size_high);

/* the calling thread's processor time in microseconds (wrapping), apart
from the time the machine gave anything else: 1, or 0 where the system has
no clock for it fine enough to time a few milliseconds */
int posix_thread_processor_microseconds(posix_ulong *microseconds);

/* free and total bytes on the file system holding path */
int posix_disk_space(const char *path,
	posix_ulong *free_low, posix_ulong *free_high,
	posix_ulong *total_low, posix_ulong *total_high);

/* permissions and directories */
int posix_set_read_only(const char *path, int read_only);
int posix_make_directory(const char *path);
/* whether path itself is a symbolic link (or, on Windows, a junction or
another reparse point), not following it; 0 if it is not or isn't there */
int posix_is_link(const char *path);
/* (POSIX only: a folder's entry by name, from the folder's descriptor, as
openat's; spv3_installer.c) */
int posix_make_directory_at(int directory, const char *name);
int posix_is_link_at(int directory, const char *name);
/* renames the directory (or link) from to to, which must not exist: one
move, never a copy; 0 on success */
int posix_rename_directory(const char *from, const char *to);
/* a link (from) moved one folder down (to, which must not exist; levels
1), or back up one (levels -1): a link to a relative target made again at
to with its target one folder further up ("../<target>") or down, one to an
absolute target renamed; either way kept only when to reaches what from
reached, else nothing changed. 1 when it moved. 0 for a link that reaches
nothing (never moved: moved, it would lead nowhere for good), and on
Windows, where links and junctions stay where they are */
int posix_move_link(const char *from, const char *to, int levels);
/* a link to a folder made at path, to target (relative to path's folder,
with / between its parts); 0 on success. On Windows a directory symbolic
link, which needs Developer Mode or the right to make links */
int posix_make_directory_link(const char *target, const char *path);
/* a link taken away, not what it reaches; 0 on success */
int posix_remove_link(const char *path);
/* the file's data written through to the disk (fsync; F_FULLFSYNC on
macOS, FlushFileBuffers on Windows); 0 on success */
int posix_sync(int descriptor);
/* an open stdio file (a FILE *) made its owner's alone to read and write
(mode 0600); 0 on success. Nothing on Windows, where a file's access is its
folder's */
int posix_stream_owner_only(void *stream);
/* renames the file from to to in one step, replacing a file there (rename;
MoveFileExA with MOVEFILE_REPLACE_EXISTING on Windows, whose rename never
replaces one); 0 on success */
int posix_replace_file(const char *from, const char *to);
/* the temporary file beside path that a write replacing it goes to before
posix_replace_file puts it in place: path.<this process's id>.new, so two
copies of the game writing one file never write the same temporary; 0
when it doesn't fit in size */
int posix_temporary_path(const char *path, char *temporary, posix_ulong size);

/* directory enumeration; the handle is opaque */
void *posix_directory_open(const char *path);
/* copies the next entry name (excluding . and ..); returns 0 at the end */
int posix_directory_next(void *directory, char *name, posix_ulong name_size);
void posix_directory_close(void *directory);

/* case-insensitive lookup of one path component inside directory;
copies the on-disk spelling into result and returns nonzero if found */
int posix_find_entry_case_insensitive(const char *directory, const char *name,
	char *result, posix_ulong result_size);

/* MCC-owned bounded package reads (posix_mcc_preview.c). Returns bytes read,
 * or zero; metadata paths cannot escape root or traverse links. */
int posix_mcc_preview_read(const char *root, const char *relative, void *buffer, posix_ulong capacity);

/* ---------- sockets

Winsock and BSD share the sockaddr_in layout, so addresses pass through as
opaque pointers. Every call returns -1 on failure with the equivalent
Winsock error code available from posix_socket_last_error(). */

int posix_socket_last_error(void);
int posix_socket(int family, int type, int protocol);
int posix_socket_close(int socket);
/* (tests: HALO_TEST_PORT_BASE) the game's ports 5150 to 5189 moved to base
on; 0, as asked (posix_net.c) */
void posix_socket_set_port_base(int base);
int posix_socket_bind(int socket, const void *address, int address_length);
int posix_socket_connect(int socket, const void *address, int address_length);
int posix_socket_listen(int socket, int backlog);
int posix_socket_accept(int socket, void *address, int *address_length);
int posix_socket_send(int socket, const void *buffer, int length, int flags);
int posix_socket_sendto(int socket, const void *buffer, int length, int flags,
	const void *address, int address_length);
int posix_socket_recv(int socket, void *buffer, int length, int flags);
int posix_socket_recvfrom(int socket, void *buffer, int length, int flags,
	void *address, int *address_length);
int posix_socket_shutdown(int socket, int how);
/* the bytes sent and received on every socket since the process started */
void posix_socket_traffic(unsigned long long *sent, unsigned long long *received);
int posix_socket_set_nonblocking(int socket, int nonblocking);
int posix_socket_bytes_available(int socket, posix_ulong *count);
/* a stream socket sends each write at once (no Nagle delay): the game's
connections carry small messages every tick, which would otherwise wait on
the other end's delayed acknowledgement */
int posix_socket_set_nodelay(int socket);
/* Winsock option levels and names are translated for SOL_SOCKET options */
int posix_socket_setsockopt(int socket, int level, int name, const void *value, int length);
int posix_socket_getsockopt(int socket, int level, int name, void *value, int *length);
int posix_socket_getsockname(int socket, void *address, int *address_length);
int posix_socket_getpeername(int socket, void *address, int *address_length);
/* select over explicit descriptor lists (any descriptor numbers: poll on
Linux); each list is rewritten in place to hold only the ready descriptors,
in the order given, and its count updated */
int posix_socket_select(int *read, int *read_count, int *write, int *write_count,
	int *error, int *error_count, posix_long timeout_seconds, posix_long timeout_microseconds, int infinite);
/* this machine's IPv4 address on its local network (network byte order):
the one its default route leaves from (on Android, first that of an
interface with broadcasts: Wi-Fi, not mobile data), else the first of an
interface that is up and not loopback; or 0 */
posix_ulong posix_local_ipv4_address(void);
/* fills buffer with cryptographically random bytes; aborts the process if
the system has none to give */
void posix_random_bytes(void *buffer, posix_ulong size);
/* the IPv4 address (network byte order) of host, a name or a dotted quad,
or 0 if it cannot be resolved; may block while a name is looked up */
posix_ulong posix_resolve_ipv4(const char *host);

/* ---------- UPnP (internet play, p2p.c; posix_upnp.c, with
port/third_party/miniupnpc) */

/* asks the local network's router (its UPnP Internet Gateway Device) to
forward a UDP port of the router's, preferred_port first, to port of this
machine (network byte order); blocks for a few seconds. 1 on success, with
the router's internet address and the port it forwards (network byte
order); else 0 and why in error. Asking again for the port it forwards
renews the forwarding. */
int posix_upnp_forward_udp(unsigned short port, unsigned short preferred_port, posix_ulong *external_address,
	unsigned short *external_port, char *error, int error_size);
/* stops the router forwarding that port (network byte order) of its, which
posix_upnp_forward_udp set up; blocks */
void posix_upnp_stop_forwarding_udp(unsigned short external_port);

/* ---------- the process and the desktop (internet play, p2p.c) */

/* copies the command line argument at index (0 is the program) into buffer;
returns 0 if there is none (always, on Android) */
int posix_command_line_argument(int index, char *buffer, posix_ulong size);
posix_ulong posix_process_id(void);
/* whether a Shift key is held now, asked of the system (no window needed):
1 or 0, or -1 where the system can't tell (the launcher then asks SDL once
its window has the keyboard) */
int posix_shift_key_held(void);
/* registers this executable as the desktop's handler of links with this
scheme (scheme://...: halo, link_register.h, on Windows, Linux and
FreeBSD), never in place of another program's: 1 when it is (or already
was) this game's, -1 when another program's handler was left as it is, 0
where there is no such thing (Android, whose app declares its links in its
manifest) or it failed. May wait for a program */
int posix_register_url_scheme(const char *scheme, const char *description);
/* registers how Discord starts this executable for a Join of the Discord
application (digits): discord-<application>, as discord_register.h says
for each system. Returns a DISCORD_REGISTER_* (DISCORD_REGISTER_NONE where
there is no such thing: Android, iOS). May wait for a program */
int posix_register_discord_launch(const char *application);
/* a random secret of this user's, the same for all their processes, from a
file that only they can read (made the first time); 1 on success, 0 where
there is none (always, on Android) */
int posix_user_secret(unsigned char *secret, int size);

/* a connection to the Discord desktop client's local socket or pipe, or -1
if none is running (always, on Android) */
int posix_discord_connect(void);
/* writes what it can of buffer without waiting; returns the bytes written
(0 if none could be now), or -1 if the connection failed */
int posix_discord_write(int handle, const void *buffer, int length);
/* reads what has arrived, without waiting: the bytes read, 0 if nothing has,
or -1 if the connection closed */
int posix_discord_read(int handle, void *buffer, int length);
void posix_discord_close(int handle);

/* ---------- a program run as a child and read while it runs (the Vita
levels' maker, port/linux/game/halo2/h3_vita_maps.c; posix_process.c, and
port/windows/src/win32_process.c on Windows). None of it on Android, iOS or
a console */

/* this program's own file, as the system names it; 1 if it is known */
int posix_process_executable(char *path, posix_ulong size);
/* milliseconds on a clock that only goes forward (wrapping), for how long
something took */
posix_ulong posix_process_milliseconds(void);
/* starts the program arguments[0] with those arguments (NULL-ended) and this
process's environment changed by each of environment's ("NAME=VALUE" set,
"NAME" alone taken out; NULL-ended, or NULL for no change). It has no window
and its output and errors both come through posix_process_read. It does not
outlive this process, however this process ends. Returns it, or NULL with
why in error */
void *posix_process_start(const char *const *arguments, const char *const *environment, char *error,
	posix_ulong error_size);
/* what it has written that was not read yet, waiting up to wait_milliseconds
for some: the bytes copied, or 0 */
int posix_process_read(void *process, char *buffer, int size, int wait_milliseconds);
/* without waiting: 0 while it runs; 1 once it has ended, with its exit
status, or -1 there when it did not end by itself (it crashed, or was
ended) */
int posix_process_ended(void *process, int *status);
/* ended now if it still runs, and let go */
void posix_process_stop(void *process);

#endif
