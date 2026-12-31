/*
SC_SECRET.C

Where the Steam refresh token is kept (sc_internal.h): the system's own
secret store where there is one (macOS: the login Keychain; Windows: the
token sealed with DPAPI to the player's Windows account; Linux and BSD:
libsecret, the desktop's keyring, loaded at run time when installed;
Android: the program's own, a key in the Android Keystore sealing it,
steam_content_host's secret_*), else only the sign-in file (readable by the
player alone; a console: SC_SECRET_FILE_ONLY). The token is never logged.

SPDX-FileCopyrightText: Milenko x Horrible Dev
SPDX-License-Identifier: MIT
*/
#if !defined(HALO_MCC) || HALO_MCC /* Halo MCC maps (halo_port_features.h): a console builds this to nothing */

#include "sc_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (the test tool's build, steam_content_live.c, names its own: never the
game's entry) */
#ifdef SC_SECRET_SERVICE
#define SERVICE SC_SECRET_SERVICE
#else
#define SERVICE "Chupathingy Steam link"
#endif

/* (each system's own store below, under these names; the program's own,
steam_content_host's secret_*, goes ahead of it where the program gives one) */
#define sc_secret_store_name system_secret_store_name
#define sc_secret_put system_secret_put
#define sc_secret_get system_secret_get
#define sc_secret_delete system_secret_delete
const char *system_secret_store_name(void);
int system_secret_put(const char *account, const char *token);
int system_secret_get(const char *account, char *token, size_t size);
void system_secret_delete(const char *account);

#if defined(__APPLE__)

#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>

static CFMutableDictionaryRef query(const char *account)
{
	CFMutableDictionaryRef dictionary = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
		&kCFTypeDictionaryValueCallBacks);
	CFStringRef service = CFStringCreateWithCString(NULL, SERVICE, kCFStringEncodingUTF8);
	CFStringRef name = CFStringCreateWithCString(NULL, account, kCFStringEncodingUTF8);

	CFDictionarySetValue(dictionary, kSecClass, kSecClassGenericPassword);
	CFDictionarySetValue(dictionary, kSecAttrService, service);
	CFDictionarySetValue(dictionary, kSecAttrAccount, name);
	CFRelease(service);
	CFRelease(name);
	return dictionary;
}

const char *sc_secret_store_name(void)
{
	return "the macOS Keychain";
}

int sc_secret_put(const char *account, const char *token)
{
	CFMutableDictionaryRef item = query(account);
	CFDataRef data = CFDataCreate(NULL, (const UInt8 *)token, (CFIndex)strlen(token));
	OSStatus status;

	SecItemDelete(item);
	CFDictionarySetValue(item, kSecValueData, data);
	CFDictionarySetValue(item, kSecAttrAccessible, kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly);
	status = SecItemAdd(item, NULL);
	CFRelease(data);
	CFRelease(item);
	if (status != errSecSuccess)
		sc_log("Steam: the Keychain refused the sign-in (%d)", (int)status);
	return status == errSecSuccess;
}

int sc_secret_get(const char *account, char *token, size_t size)
{
	CFMutableDictionaryRef item = query(account);
	CFTypeRef result = NULL;
	OSStatus status;
	int ok = 0;

	CFDictionarySetValue(item, kSecReturnData, kCFBooleanTrue);
	CFDictionarySetValue(item, kSecMatchLimit, kSecMatchLimitOne);
	status = SecItemCopyMatching(item, &result);
	CFRelease(item);
	if (status == errSecSuccess && result && CFGetTypeID(result) == CFDataGetTypeID())
	{
		CFIndex length = CFDataGetLength((CFDataRef)result);

		if (length > 0 && (size_t)length < size)
		{
			memcpy(token, CFDataGetBytePtr((CFDataRef)result), (size_t)length);
			token[length] = 0;
			ok = 1;
		}
	}
	if (result)
		CFRelease(result);
	return ok;
}

void sc_secret_delete(const char *account)
{
	CFMutableDictionaryRef item = query(account);

	SecItemDelete(item);
	CFRelease(item);
}

#elif defined(_WIN32)

#include <windows.h>
#include <wincrypt.h>

/* (the sealed token, as hex, in a file beside the sign-in file: only this
Windows account on this computer can open it) */
static int sealed_path(char *path, size_t size)
{
	return sc_host.data_folder[0] && snprintf(path, size, "%s/steam_sign_in.sealed", sc_host.data_folder) < (int)size;
}

const char *sc_secret_store_name(void)
{
	return "a file sealed to your Windows account";
}

int sc_secret_put(const char *account, const char *token)
{
	DATA_BLOB in, out;
	char path[STEAM_CONTENT_PATH_SIZE + 32];
	FILE *file;
	DWORD index;
	int ok;

	(void)account;
	in.pbData = (BYTE *)token;
	in.cbData = (DWORD)strlen(token);
	if (!sealed_path(path, sizeof(path)) || !CryptProtectData(&in, L"Chupathingy Steam link", NULL, NULL, NULL,
		CRYPTPROTECT_UI_FORBIDDEN, &out))
	{
		return 0;
	}
	file = fopen(path, "wb");
	ok = file != NULL;
	for (index = 0; ok && index < out.cbData; index++)
		ok = fprintf(file, "%02x", out.pbData[index]) == 2;
	if (file)
		ok &= fclose(file) == 0;
	LocalFree(out.pbData);
	return ok;
}

int sc_secret_get(const char *account, char *token, size_t size)
{
	char path[STEAM_CONTENT_PATH_SIZE + 32];
	unsigned char sealed[8192];
	DATA_BLOB in, out;
	DWORD count = 0;
	FILE *file;
	unsigned value;
	int ok = 0;

	(void)account;
	if (!sealed_path(path, sizeof(path)) || !(file = fopen(path, "rb")))
		return 0;
	while (count < sizeof(sealed) && fscanf(file, "%2x", &value) == 1)
		sealed[count++] = (unsigned char)value;
	fclose(file);
	in.pbData = sealed;
	in.cbData = count;
	if (count && CryptUnprotectData(&in, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out))
	{
		if (out.cbData < size)
		{
			memcpy(token, out.pbData, out.cbData);
			token[out.cbData] = 0;
			ok = 1;
		}
		SecureZeroMemory(out.pbData, out.cbData);
		LocalFree(out.pbData);
	}
	return ok;
}

void sc_secret_delete(const char *account)
{
	char path[STEAM_CONTENT_PATH_SIZE + 32];

	(void)account;
	if (sealed_path(path, sizeof(path)))
		remove(path);
}

#elif !defined(__ANDROID__) && !defined(SC_SECRET_FILE_ONLY)

#include <dlfcn.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

/* libsecret's public ABI (libsecret-1.so.0), declared here so that nothing
is needed to build: the store is used only where the desktop has it */
struct secret_schema_attribute
{
	const char *name;
	int type;
};

struct secret_schema
{
	const char *name;
	int flags;
	struct secret_schema_attribute attributes[32];
	int reserved;
	void *reserved1, *reserved2, *reserved3, *reserved4, *reserved5, *reserved6, *reserved7;
};

static const struct secret_schema schema = { "org.chupathingy.SteamLink", 0, { { "account", 0 }, { NULL, 0 } }, 0,
	NULL, NULL, NULL, NULL, NULL, NULL, NULL };

static struct
{
	int looked;
	int (*store)(const struct secret_schema *, const char *, const char *, const char *, void *, void **, ...);
	char *(*lookup)(const struct secret_schema *, void *, void **, ...);
	int (*clear)(const struct secret_schema *, void *, void **, ...);
	void (*free_password)(char *);
	void (*free_error)(void *);
} secret;

static int secret_ready(void)
{
	if (!secret.looked)
	{
		void *library = dlopen("libsecret-1.so.0", RTLD_NOW | RTLD_LOCAL);
		void *glib = dlopen("libglib-2.0.so.0", RTLD_NOW | RTLD_LOCAL);

		secret.looked = 1;
		if (library && glib)
		{
			*(void **)&secret.store = dlsym(library, "secret_password_store_sync");
			*(void **)&secret.lookup = dlsym(library, "secret_password_lookup_sync");
			*(void **)&secret.clear = dlsym(library, "secret_password_clear_sync");
			*(void **)&secret.free_password = dlsym(library, "secret_password_free");
			*(void **)&secret.free_error = dlsym(glib, "g_error_free");
		}
		if (!secret.store || !secret.lookup || !secret.clear || !secret.free_password || !secret.free_error)
			secret.store = NULL;
	}
	return secret.store != NULL;
}

/* libsecret is called in a child process. On some desktops a lookup ends in
glib aborting (a keyring service that answers in a way glib treats as fatal,
or two copies of glib in one process), which would take the whole game down
at the main menu (#2469). A child that dies, or waits too long on a keyring
that asks to be unlocked, only means "not in the store": the parent never
calls into glib. */
#define SECRET_WAIT_MS 30000

enum
{
	_secret_get,
	_secret_put,
	_secret_delete
};

static int secret_child(int operation, const char *account, const char *token, int output)
{
	static const int crash_signals[] = { SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT, SIGTRAP, SIGALRM };
	void *error = NULL;
	size_t index;
	int ok = 0;

	/* (the game's crash handler stays out of the child: a crash here is not the game's) */
	for (index = 0; index < sizeof(crash_signals) / sizeof(crash_signals[0]); index++)
		signal(crash_signals[index], SIG_DFL);
	if (operation == _secret_get)
	{
		char *found = secret.lookup(&schema, NULL, &error, "account", account, NULL);

		if (found)
		{
			size_t length = strlen(found);

			ok = !error && write(output, found, length) == (ssize_t)length;
			secret.free_password(found);
		}
	}
	else if (operation == _secret_put)
	{
		ok = secret.store(&schema, "default", "Chupathingy Steam link", token, NULL, &error, "account", account,
			NULL) && !error;
	}
	else
	{
		secret.clear(&schema, NULL, &error, "account", account, NULL);
		ok = !error;
	}
	return ok;
}

static int secret_call(int operation, const char *account, const char *token, char *found, size_t size)
{
	static int reported;
	char reply[2048];
	size_t length = 0;
	int pipes[2], status = 0, waited = 0, timed_out = 0;
	pid_t child;

	if (!secret_ready() || pipe(pipes) != 0)
		return 0;
	child = fork();
	if (child < 0)
	{
		close(pipes[0]);
		close(pipes[1]);
		return 0;
	}
	if (child == 0)
	{
		close(pipes[0]);
		_exit(secret_child(operation, account, token, pipes[1]) ? 0 : 1);
	}
	close(pipes[1]);
	for (;;)
	{
		struct pollfd wait = { pipes[0], POLLIN, 0 };
		int ready = poll(&wait, 1, 100);
		ssize_t count;

		if (ready < 0 && errno == EINTR)
			continue;
		if (ready == 0)
		{
			waited += 100;
			if (waited < SECRET_WAIT_MS)
				continue;
			timed_out = 1;
			kill(child, SIGKILL);
			break;
		}
		if (ready < 0)
			break;
		count = read(pipes[0], reply + length, sizeof(reply) - 1 - length);
		if (count < 0 && errno == EINTR)
			continue;
		if (count <= 0)
			break;
		length += (size_t)count;
		if (length >= sizeof(reply) - 1)
		{
			kill(child, SIGKILL);
			break;
		}
	}
	close(pipes[0]);
	while (waitpid(child, &status, 0) < 0 && errno == EINTR)
	{
	}
	if (!timed_out && WIFEXITED(status) && WEXITSTATUS(status) == 0)
	{
		if (operation != _secret_get)
		{
			memset(reply, 0, sizeof(reply));
			return 1;
		}
		if (length > 0 && length < size && length < sizeof(reply) - 1)
		{
			memcpy(found, reply, length);
			found[length] = 0;
			memset(reply, 0, sizeof(reply));
			return 1;
		}
	}
	memset(reply, 0, sizeof(reply));
	if (!reported && (timed_out || WIFSIGNALED(status)))
	{
		/* (once a run) */
		reported = 1;
		if (timed_out)
			sc_log("Steam: the desktop's keyring didn't answer in %d s", SECRET_WAIT_MS / 1000);
		else
			sc_log("Steam: the desktop's keyring stopped (signal %d)", WTERMSIG(status));
	}
	return 0;
}

const char *sc_secret_store_name(void)
{
	return secret_ready() ? "your desktop's keyring" : NULL;
}

int sc_secret_put(const char *account, const char *token)
{
	return secret_call(_secret_put, account, token, NULL, 0);
}

int sc_secret_get(const char *account, char *token, size_t size)
{
	return secret_call(_secret_get, account, NULL, token, size);
}

void sc_secret_delete(const char *account)
{
	secret_call(_secret_delete, account, NULL, NULL, 0);
}

#else

/* (Android: none of the system's own; the app gives its own, steam_content_host's) */
const char *sc_secret_store_name(void)
{
	return NULL;
}

int sc_secret_put(const char *account, const char *token)
{
	(void)account;
	(void)token;
	return 0;
}

int sc_secret_get(const char *account, char *token, size_t size)
{
	(void)account;
	(void)token;
	(void)size;
	return 0;
}

void sc_secret_delete(const char *account)
{
	(void)account;
}

#endif

#undef sc_secret_store_name
#undef sc_secret_put
#undef sc_secret_get
#undef sc_secret_delete

/* ---------- the program's own store first (Android: a key in the Android
Keystore seals the token, through Java), else the system's */

static int program_store(void)
{
	return sc_host.secret_store_name && sc_host.secret_put && sc_host.secret_get && sc_host.secret_delete;
}

const char *sc_secret_store_name(void)
{
	return program_store() ? sc_host.secret_store_name : system_secret_store_name();
}

int sc_secret_put(const char *account, const char *token)
{
	return program_store() ? sc_host.secret_put(account, token) != 0 : system_secret_put(account, token);
}

int sc_secret_get(const char *account, char *token, size_t size)
{
	if (!program_store())
		return system_secret_get(account, token, size);
	if (!size || size > 65536)
		return 0;
	token[0] = 0;
	return sc_host.secret_get(account, token, (int)size) && token[0];
}

void sc_secret_delete(const char *account)
{
	if (program_store())
		sc_host.secret_delete(account);
	else
		system_secret_delete(account);
}
#endif /* HALO_MCC */
