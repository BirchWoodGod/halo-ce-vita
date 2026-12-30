/*
POSIX_CRASH.C

Crash reports on Linux and macOS (crash_report.h; Windows has its own,
port/windows/src/win32_crash.c). A crashing signal (SIGSEGV, SIGBUS,
SIGILL, SIGFPE, SIGABRT) writes a report file into crashes/ in the logs
folder (platform_folder) from the signal handler, doing only what is safe there: text made on
the stack with write(2), and dladdr for each frame's module. The game then
ends as the signal would have ended it. The frames are the frame pointer
chain from the crashed context (every build keeps frame pointers), each
record checked readable first: a write(2) of it to a pipe fails with
EFAULT where a read would fault. (On arm64 a crash in a function that
calls nothing loses that function's caller, which only its link register
has.)

The next start sends the reports, on a thread of its own, as
crash_reports.upload says (sdl_platform.c asks the player first when it is
"ask"). The report's log is debug.txt as it was at the crash: the report
keeps its size then (log_size). Reports from before the logs folder, in
crashes/ in the data root, are sent too, with the log beside them.

Built with the host's ABI, as the other posix_*.c. On Android (the native
64-bit build) the handler comes after the Java runtime's: ART's own (its
implicit null checks and stack overflows in Java code) run first, through
Android's signal chain, which takes the game's sigaction for its own; and
once the report is written, the action from before the game's (debuggerd's,
which writes the tombstone and logcat's backtrace) is put back and the fault
happens again. The dedicated server has none of this.
*/

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "build_identity.h"
#include "crash_report.h"
#include "port_config.h"
#include "thread_stop.h" /* a signal stack for each thread: thread_stop_set_started */
#ifdef HALO_GAME_BROWSER
#include "browser_http.h"
#endif

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>
#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <sys/sysctl.h>
#include <sys/ucontext.h>
#else
#include <ucontext.h>
#endif
#if defined(__linux__) || defined(__FreeBSD__)
#include <link.h>
#endif

void platform_log(const char *format, ...) __attribute__((format(printf, 1, 2)));

enum
{
	PATH_SIZE = 1024,
	/* reports kept waiting, at most (as win32_crash.c's) */
	MAXIMUM_PENDING = 8,
	REPORT_NAME_SIZE = 64,
	/* debug.txt read back for a report's log: this much before its size at
	the crash */
	LOG_READ = 2 * CRASH_REPORT_MAXIMUM_LOG,
	ALTERNATE_STACK_SIZE = 64 * 1024,
	/* a handler that hangs (in dladdr, say) is ended by SIGALRM */
	HANDLER_SECONDS = 10,
};

static const int crash_signals[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };
#define NUMBER_OF_CRASH_SIGNALS ((int)(sizeof(crash_signals) / sizeof(crash_signals[0])))
#ifdef __ANDROID__
/* each signal's action before the game's (posix_crash_install) */
static struct sigaction previous_actions[NUMBER_OF_CRASH_SIGNALS];
#endif

/* the folder new reports go in, and the log they keep the size of; and the
folder reports went in before, with its log (posix_crash_install) */
static char crash_folder[PATH_SIZE];
static char crash_log_path[PATH_SIZE];
static char old_crash_folder[PATH_SIZE];
static char old_crash_log_path[PATH_SIZE];
/* the report's first lines (crash_report.h), made at the start */
static char crash_header[1024];
static int probe_pipe[2] = { -1, -1 };
static char alternate_stack[ALTERNATE_STACK_SIZE];
/* each other thread's own signal stack (crash_thread_stack), freed as the
thread ends */
static pthread_key_t thread_stack_key;
static int thread_stack_key_made;

/* ---------- a signal stack for each thread */

#ifndef HALO_TVOS
static void crash_thread_stack_free(void *memory)
{
	stack_t none;

	memset(&none, 0, sizeof(none));
	none.ss_flags = SS_DISABLE;
	sigaltstack(&none, NULL);
	free(memory);
}

/* (thread_stop.h's hook: the first thing each of the game's threads does)
room for the handler after a stack overflow on this thread. A signal stack
belongs to the thread that set it: with only the first thread's, a worker
that ran out of stack had nowhere to run the handler and left no report */
static void crash_thread_stack(void)
{
	stack_t stack;
	void *memory;

	if (!thread_stack_key_made || pthread_getspecific(thread_stack_key))
		return;
	memory = malloc(ALTERNATE_STACK_SIZE);
	if (!memory)
		return;
	memset(&stack, 0, sizeof(stack));
	stack.ss_sp = memory;
	stack.ss_size = ALTERNATE_STACK_SIZE;
	if (sigaltstack(&stack, NULL) || pthread_setspecific(thread_stack_key, memory))
	{
		crash_thread_stack_free(memory);
		return;
	}
}
#endif

/* ---------- the report, in the signal handler */

struct handler_text
{
	char data[8192];
	size_t length;
};

static void handler_append(struct handler_text *text, const char *data)
{
	size_t length = strlen(data);

	if (text->length + length >= sizeof(text->data))
		length = sizeof(text->data) - 1 - text->length;
	memcpy(text->data + text->length, data, length);
	text->length += length;
}

/* whether size bytes at address can be read: a pipe takes them, or fails
with EFAULT (and gives them back) */
static int readable(const void *address, size_t size)
{
	char drained[64];
	ssize_t written = write(probe_pipe[1], address, size);

	if (written > 0)
	{
		while (read(probe_pipe[0], drained, sizeof(drained)) > 0)
			;
	}
	return written == (ssize_t)size;
}

static const char *signal_name(int signal_number)
{
	switch (signal_number)
	{
	case SIGSEGV:
		return "SIGSEGV";
	case SIGBUS:
		return "SIGBUS";
	case SIGILL:
		return "SIGILL";
	case SIGFPE:
		return "SIGFPE";
	case SIGABRT:
		return "SIGABRT";
	default:
		return "SIGNAL";
	}
}

/* a frame's line: its module's file name and the offset in it */
static void frame_line(struct handler_text *text, uintptr_t address)
{
	Dl_info information;
	char line[160];

	if (dladdr((void *)address, &information) && information.dli_fname && information.dli_fbase)
	{
		const char *file = strrchr(information.dli_fname, '/');

		snprintf(line, sizeof(line), "frame %.64s+0x%llx\n", file ? file + 1 : information.dli_fname,
			(unsigned long long)(address - (uintptr_t)information.dli_fbase));
	}
	else
	{
		snprintf(line, sizeof(line), "frame ?+0x%llx\n", (unsigned long long)address);
	}
	handler_append(text, line);
}

/* the crashed context's program counter and frame pointer */
static void context_registers(void *context, uintptr_t *pc, uintptr_t *frame)
{
	ucontext_t *ucontext = context;

#if defined(__APPLE__) && defined(__aarch64__)
	*pc = (uintptr_t)ucontext->uc_mcontext->__ss.__pc;
	*frame = (uintptr_t)ucontext->uc_mcontext->__ss.__fp;
#elif defined(__APPLE__) && defined(__x86_64__)
	*pc = (uintptr_t)ucontext->uc_mcontext->__ss.__rip;
	*frame = (uintptr_t)ucontext->uc_mcontext->__ss.__rbp;
#elif defined(__linux__) && defined(__aarch64__)
	*pc = (uintptr_t)ucontext->uc_mcontext.pc;
	*frame = (uintptr_t)ucontext->uc_mcontext.regs[29];
#elif defined(__linux__) && defined(__x86_64__)
	*pc = (uintptr_t)ucontext->uc_mcontext.gregs[REG_RIP];
	*frame = (uintptr_t)ucontext->uc_mcontext.gregs[REG_RBP];
#elif defined(HALO_UNIX_CONTEXT_PC)
	/* (the other Unix hosts': port/unix/include/halo_unix_host.h) */
	*pc = (uintptr_t)HALO_UNIX_CONTEXT_PC(ucontext);
	*frame = (uintptr_t)HALO_UNIX_CONTEXT_FRAME(ucontext);
#elif defined(__linux__) && defined(__i386__)
	*pc = (uintptr_t)ucontext->uc_mcontext.gregs[REG_EIP];
	*frame = (uintptr_t)ucontext->uc_mcontext.gregs[REG_EBP];
#elif defined(__linux__) && defined(__arm__)
	*pc = (uintptr_t)ucontext->uc_mcontext.arm_pc;
	*frame = (uintptr_t)ucontext->uc_mcontext.arm_fp;
#else
	(void)ucontext;
	*pc = 0;
	*frame = 0;
#endif
}

static void write_report(int signal_number, void *context)
{
	struct handler_text text;
	struct stat log;
	uintptr_t pc, frame;
	char line[PATH_SIZE + 64];
	int count = 1, file;

	text.length = 0;
	handler_append(&text, crash_header);
	snprintf(line, sizeof(line), "exception %s\n", signal_name(signal_number));
	handler_append(&text, line);
	if (!stat(crash_log_path, &log))
	{
		snprintf(line, sizeof(line), "log_size %lld\n", (long long)log.st_size);
		handler_append(&text, line);
	}
	context_registers(context, &pc, &frame);
	frame_line(&text, pc);
	/* the frame records: the next one, and the return address */
	while (count < CRASH_REPORT_FRAMES && frame && !(frame & (sizeof(uintptr_t) - 1)) &&
		readable((const void *)frame, 2 * sizeof(uintptr_t)))
	{
		const uintptr_t *record = (const uintptr_t *)frame;

		if (!record[1])
			break;
		frame_line(&text, record[1]);
		count++;
		if (record[0] <= frame)
			break;
		frame = record[0];
	}
	snprintf(line, sizeof(line), "%s/%lld-%d.txt", crash_folder, (long long)time(NULL), (int)getpid());
	file = open(line, O_WRONLY | O_CREAT | O_EXCL, 0600);
	if (file >= 0)
	{
		ssize_t written = write(file, text.data, text.length);

		(void)written;
		close(file);
		snprintf(line, sizeof(line), PLATFORM_LOG_PREFIX "crash report: %s, %d calls\n",
			signal_name(signal_number), count);
		written = write(STDERR_FILENO, line, strlen(line));
	}
}

static void crash_handler(int signal_number, siginfo_t *information, void *context)
{
	static volatile sig_atomic_t entered;
	struct sigaction action;
#ifdef __ANDROID__
	int index;
#endif

	memset(&action, 0, sizeof(action));
	action.sa_handler = SIG_DFL;
	sigemptyset(&action.sa_mask);
#ifdef __ANDROID__
	/* (the action from before the game's: debuggerd's, which reports the
	crash to the system as any app's) */
	for (index = 0; index < NUMBER_OF_CRASH_SIGNALS; index++)
	{
		if (crash_signals[index] == signal_number)
			action = previous_actions[index];
	}
#endif
	sigaction(signal_number, &action, NULL);
	/* (a crash in the report: the signal's own end) */
	if (!entered)
	{
		entered = 1;
		alarm(HANDLER_SECONDS);
		write_report(signal_number, context);
	}
#ifdef __ANDROID__
	/* (a fault the processor made: it happens again as the handler returns,
	so that debuggerd's report has its address and code; a signal sent, an
	abort, sent again) */
	if (information && information->si_code > 0 && signal_number != SIGABRT)
		return;
#endif
	/* the signal again, to its default action (macOS gives a signal sent
	with kill a fault's si_code: none can be told apart); a fault would
	also happen again as the handler returns */
	(void)information;
	raise(signal_number);
}

/* ---------- the start */

static void trim_reports(void);

/* the system's name and version, for the report: "macOS 26.0", "Linux
6.8.0 (Ubuntu 24.04 LTS)" */
static void system_version(char *text, size_t size)
{
	struct utsname name;
#ifdef __ANDROID__
	/* ("Android 15 (API 35), Google Pixel 9"): the phone's model, not
	whose it is */
	char android_version[PROP_VALUE_MAX] = "", sdk[PROP_VALUE_MAX] = "", maker[PROP_VALUE_MAX] = "",
		model[PROP_VALUE_MAX] = "";

	__system_property_get("ro.build.version.release", android_version);
	__system_property_get("ro.build.version.sdk", sdk);
	__system_property_get("ro.product.manufacturer", maker);
	__system_property_get("ro.product.model", model);
	if (android_version[0])
	{
		snprintf(text, size, "Android %s (API %s), %s %s", android_version, sdk, maker, model);
		return;
	}
#endif
#ifdef __APPLE__
	char version[64];
	size_t length = sizeof(version);

	if (!sysctlbyname("kern.osproductversion", version, &length, NULL, 0))
	{
		snprintf(text, size, "macOS %.*s", (int)length, version);
		return;
	}
#else
	char line[256], pretty[128] = "";
	FILE *release = fopen("/etc/os-release", "r");

	if (release)
	{
		while (fgets(line, sizeof(line), release))
		{
			if (!strncmp(line, "PRETTY_NAME=", 12))
			{
				char *value = line + 12 + (line[12] == '"');

				value[strcspn(value, "\"\n")] = 0;
				snprintf(pretty, sizeof(pretty), " (%.100s)", value);
			}
		}
		fclose(release);
	}
#endif
	if (uname(&name))
	{
		snprintf(text, size, "unknown");
		return;
	}
#ifdef __APPLE__
	snprintf(text, size, "%s %s", name.sysname, name.release);
#else
	snprintf(text, size, "%s %s%s", name.sysname, name.release, pretty);
#endif
}

/* the program's build ID (crash_report.h), as its symbols name it: Linux's
and FreeBSD's GNU build ID note (the linker's --build-id), hex, as
"readelf -n" prints it; macOS's LC_UUID, as "dwarfdump --uuid" prints it.
Empty without one */
#if defined(__linux__) || defined(__FreeBSD__)
static int build_id_note(struct dl_phdr_info *info, size_t size, void *data)
{
	char *text = data;
	uintptr_t here = (uintptr_t)&build_id_note;
	int index;

	(void)size;
	/* (the object this code is in: the program, the first one, on Linux and
	FreeBSD; the app's libmain.so on Android, where the first is Android's
	own linker and the report named its build) */
	for (index = 0; index < info->dlpi_phnum; index++)
	{
		uintptr_t start = (uintptr_t)(info->dlpi_addr + info->dlpi_phdr[index].p_vaddr);

		if (info->dlpi_phdr[index].p_type == PT_LOAD && here >= start &&
			here - start < info->dlpi_phdr[index].p_memsz)
		{
			break;
		}
	}
	if (index == info->dlpi_phnum)
		return 0;
	for (index = 0; index < info->dlpi_phnum; index++)
	{
		const unsigned char *note, *end;

		if (info->dlpi_phdr[index].p_type != PT_NOTE)
			continue;
		note = (const unsigned char *)(info->dlpi_addr + info->dlpi_phdr[index].p_vaddr);
		end = note + info->dlpi_phdr[index].p_memsz;
		while (note + 12 <= end)
		{
			uint32_t name_size, descriptor_size, type;
			const unsigned char *descriptor;

			memcpy(&name_size, note, 4);
			memcpy(&descriptor_size, note + 4, 4);
			memcpy(&type, note + 8, 4);
			descriptor = note + 12 + ((name_size + 3) & ~3u);
			if (descriptor > end || descriptor_size > (size_t)(end - descriptor))
				break;
			/* (NT_GNU_BUILD_ID) */
			if (type == 3 && name_size == 4 && !memcmp(note + 12, "GNU", 4) && descriptor_size <= 64)
			{
				uint32_t byte;

				for (byte = 0; byte < descriptor_size; byte++)
					snprintf(text + byte * 2, 3, "%02x", descriptor[byte]);
				return 1;
			}
			note = descriptor + ((descriptor_size + 3) & ~3u);
		}
	}
	return 1;
}
#endif

static void build_id(char *text, size_t size)
{
	text[0] = 0;
#if defined(__APPLE__)
	{
		const struct mach_header_64 *header = (const struct mach_header_64 *)_dyld_get_image_header(0);
		const unsigned char *command;
		uint32_t index;

		if (!header || header->magic != MH_MAGIC_64)
			return;
		command = (const unsigned char *)(header + 1);
		for (index = 0; index < header->ncmds; index++)
		{
			const struct load_command *load = (const struct load_command *)command;

			if (load->cmd == LC_UUID)
			{
				const unsigned char *uuid = ((const struct uuid_command *)command)->uuid;

				snprintf(text, size, "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X",
					uuid[0], uuid[1], uuid[2], uuid[3], uuid[4], uuid[5], uuid[6], uuid[7], uuid[8], uuid[9],
					uuid[10], uuid[11], uuid[12], uuid[13], uuid[14], uuid[15]);
				return;
			}
			command += load->cmdsize;
		}
	}
#elif defined(__linux__) || defined(__FreeBSD__)
	{
		char found[129] = { 0 };

		dl_iterate_phdr(build_id_note, found);
		snprintf(text, size, "%s", found);
	}
#else
	(void)size;
#endif
}

int posix_crash_install(const char *folder, const char *log_path, const char *old_folder, const char *old_log_path)
{
	struct sigaction action;
	stack_t stack;
	char os[256];
	size_t index;

	if (probe_pipe[0] >= 0)
		return 1;
	snprintf(crash_folder, sizeof(crash_folder), "%s", folder);
	snprintf(crash_log_path, sizeof(crash_log_path), "%s", log_path);
	/* (never the same folder twice: its reports would be sent twice) */
	if (old_folder && *old_folder && strcmp(old_folder, folder))
	{
		snprintf(old_crash_folder, sizeof(old_crash_folder), "%s", old_folder);
		snprintf(old_crash_log_path, sizeof(old_crash_log_path), "%s", old_log_path ? old_log_path : "");
	}
	if (mkdir(crash_folder, 0700) && errno != EEXIST)
		return 0;
	system_version(os, sizeof(os));
	snprintf(crash_header, sizeof(crash_header), "version %s\nchannel %s\ncommit %s\nplatform %s\narchitecture %s\n"
		"os %s\n", build_identity_version(), build_identity_channel(), build_identity_commit(),
		build_identity_platform(), build_identity_architecture(), os);
	/* (which symbols are this build's: crash_report.h) */
	{
		char id[136];

		build_id(id, sizeof(id));
		if (id[0])
		{
			size_t used = strlen(crash_header);

			snprintf(crash_header + used, sizeof(crash_header) - used, "build_id %s\n", id);
		}
	}
	if (pipe(probe_pipe))
		return 0;
	for (index = 0; index < 2; index++)
	{
		fcntl(probe_pipe[index], F_SETFL, fcntl(probe_pipe[index], F_GETFL) | O_NONBLOCK);
		fcntl(probe_pipe[index], F_SETFD, FD_CLOEXEC);
	}
	/* (room for the handler after a stack overflow, on this thread; tvOS
	has no alternate signal stack, and handles it on the thread's own) */
#ifndef HALO_TVOS
	stack.ss_sp = alternate_stack;
	stack.ss_size = sizeof(alternate_stack);
	stack.ss_flags = 0;
	sigaltstack(&stack, NULL);
	/* (and for each thread started from now on, one of its own) */
	if (!thread_stack_key_made && !pthread_key_create(&thread_stack_key, crash_thread_stack_free))
		thread_stack_key_made = 1;
	thread_stop_set_started(crash_thread_stack);
#else
	(void)stack;
#endif
	/* (dladdr's first call can take locks a crash may hold: made now) */
	{
		Dl_info information;

		dladdr((void *)posix_crash_install, &information);
	}
	memset(&action, 0, sizeof(action));
	action.sa_sigaction = crash_handler;
	action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
	sigemptyset(&action.sa_mask);
	for (index = 0; index < sizeof(crash_signals) / sizeof(crash_signals[0]); index++)
	{
#ifdef __ANDROID__
		sigaction(crash_signals[index], &action, &previous_actions[index]);
#else
		sigaction(crash_signals[index], &action, NULL);
#endif
	}
	trim_reports();
	return 1;
}

/* ---------- the reports waiting */

/* a report waiting: its file's name, and its folder (0: the logs folder's,
1: the one before it) */
struct pending_report
{
	char name[REPORT_NAME_SIZE];
	int old;
};

static const char *report_folder(int old)
{
	return old ? old_crash_folder : crash_folder;
}

/* the reports in the folders: their names, at most count of them; how many
there are */
static int pending_reports(struct pending_report *reports, int count)
{
	int pending = 0, old;

	for (old = 0; old < 2; old++)
	{
		DIR *folder;
		struct dirent *entry;

		if (!report_folder(old)[0] || !(folder = opendir(report_folder(old))))
			continue;
		while ((entry = readdir(folder)) != NULL)
		{
			size_t length = strlen(entry->d_name);

			if (length <= 4 || length >= REPORT_NAME_SIZE || strcmp(entry->d_name + length - 4, ".txt") ||
				entry->d_name[0] < '0' || entry->d_name[0] > '9')
			{
				continue;
			}
			if (reports && pending < count)
			{
				memcpy(reports[pending].name, entry->d_name, length + 1);
				reports[pending].old = old;
			}
			pending++;
		}
		closedir(folder);
	}
	return pending;
}

static void delete_report(const struct pending_report *report)
{
	char path[PATH_SIZE + REPORT_NAME_SIZE];

	snprintf(path, sizeof(path), "%s/%s", report_folder(report->old), report->name);
	unlink(path);
}

/* at most MAXIMUM_PENDING reports kept: the oldest go (the handler cannot
count them) */
static void trim_reports(void)
{
	struct pending_report reports[MAXIMUM_PENDING * 2];
	int count = pending_reports(reports, MAXIMUM_PENDING * 2), index, other;

	if (count > MAXIMUM_PENDING * 2)
		count = MAXIMUM_PENDING * 2;
	/* (oldest first: the names start with the time) */
	for (index = 0; index < count; index++)
	{
		for (other = index + 1; other < count; other++)
		{
			if (atoll(reports[other].name) < atoll(reports[index].name))
			{
				struct pending_report swap = reports[index];

				reports[index] = reports[other];
				reports[other] = swap;
			}
		}
	}
	for (index = 0; index < count - MAXIMUM_PENDING; index++)
		delete_report(&reports[index]);
}

int posix_crash_pending(void)
{
	return probe_pipe[0] >= 0 ? pending_reports(NULL, 0) : 0;
}

void posix_crash_discard(void)
{
	struct pending_report reports[MAXIMUM_PENDING * 2];
	int count = pending_reports(reports, MAXIMUM_PENDING * 2), index;

	if (count > MAXIMUM_PENDING * 2)
		count = MAXIMUM_PENDING * 2;
	for (index = 0; index < count; index++)
		delete_report(&reports[index]);
}

/* a whole small file, NUL terminated, or NULL; free() it */
static char *read_report(const struct pending_report *report)
{
	char path[PATH_SIZE + REPORT_NAME_SIZE];
	char *data;
	ssize_t length;
	int file;

	snprintf(path, sizeof(path), "%s/%s", report_folder(report->old), report->name);
	file = open(path, O_RDONLY);
	if (file < 0)
		return NULL;
	data = malloc(CRASH_REPORT_MAXIMUM_FILE + 1);
	length = data ? read(file, data, CRASH_REPORT_MAXIMUM_FILE) : -1;
	close(file);
	if (length < 0)
	{
		free(data);
		return NULL;
	}
	data[length] = 0;
	return data;
}

/* debug.txt's last bytes before its size at the crash, or NULL (a log that
has been replaced since: shorter) */
static char *read_log(const char *log_path, long long log_size, size_t *size)
{
	long long start = log_size > LOG_READ ? log_size - LOG_READ : 0;
	struct stat information;
	char *data;
	ssize_t length;
	int file = log_size > 0 && *log_path ? open(log_path, O_RDONLY) : -1;

	if (file < 0)
		return NULL;
	if (fstat(file, &information) || information.st_size < log_size ||
		!(data = malloc((size_t)(log_size - start) + 1)))
	{
		close(file);
		return NULL;
	}
	length = pread(file, data, (size_t)(log_size - start), (off_t)start);
	close(file);
	if (length <= 0)
	{
		free(data);
		return NULL;
	}
	data[length] = 0;
	*size = (size_t)length;
	return data;
}

/* sends one report; 1 when it is done with (sent, or refused for good) */
static int send_report(const struct pending_report *pending)
{
#ifdef HALO_GAME_BROWSER
	const char *base = config_string("network.browser_url");
	size_t base_length = strlen(base), log_length = 0, length = 0;
	const char *name = pending->name;
	char *report = read_report(pending), *log = NULL, *body, *log_size;
	char url[1024], answer[256], error[256];
	int status;

	if (!report)
		return 1;
	/* (with or without the final slash, as browser.c's server_url) */
	while (base_length && base[base_length - 1] == '/')
		base_length--;
	if (!base_length)
	{
		free(report);
		return 0;
	}
	snprintf(url, sizeof(url), "%.*s" CRASH_REPORT_PATH, (int)base_length, base);
	if ((log_size = strstr(report, "\nlog_size ")) != NULL)
		log = read_log(pending->old ? old_crash_log_path : crash_log_path, atoll(log_size + 10), &log_length);
	body = crash_report_body(report, log, log_length, NULL, 0, &length);
	free(report);
	free(log);
	if (!body)
		return 0;
	status = posix_browser_request_as(url, body, "application/json", build_identity_user_agent(), answer,
		sizeof(answer), error, sizeof(error));
	free(body);
	answer[strcspn(answer, "\r\n")] = 0;
	if (status == 200)
	{
		platform_log("crash report: sent %s: %s", name, answer);
		return 1;
	}
	platform_log("crash report: the site answered %d to %s: %s", status, name, status ? answer : error);
	/* (no answer, a server error or too many reports: again later; any other
	refusal would be the same the next time) */
	return status >= 400 && status < 500 && status != 408 && status != 429;
#else
	(void)pending;
	return 0;
#endif
}

static void *send_thread(void *argument)
{
	struct pending_report reports[MAXIMUM_PENDING * 2];
	int count = pending_reports(reports, MAXIMUM_PENDING * 2), index;

	(void)argument;
	if (count > MAXIMUM_PENDING * 2)
		count = MAXIMUM_PENDING * 2;
	for (index = 0; index < count; index++)
	{
		if (send_report(&reports[index]))
			delete_report(&reports[index]);
	}
	return NULL;
}

void posix_crash_send(void)
{
	pthread_t thread;

	if (!pthread_create(&thread, NULL, send_thread, NULL))
		pthread_detach(thread);
}
