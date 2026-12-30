/*
POSIX_BROWSER.C

The game list server's requests (browser_http.h), for browser.c
(configure.py --game-browser): HTTP/1.0 over a TCP connection, with TLS
(Mbed TLS, as posix_update.c) for https:// addresses. HTTP/1.0 keeps the
response simple: the server sends the body as it is and closes the
connection when it is done.

The server's certificate must chain to one of the system's certificate
authorities and name the host, as for the updater.

Built with the host's ABI, as the other posix_*.c. The Windows build
compiles it too (tools/windows_build.py), on Winsock, with Windows' own
certificate authorities, so that the game list behaves the same on every
platform.
*/

#ifdef HALO_GAME_BROWSER

#include "browser_http.h"
#include "http_url_rules.h"
#include "network_gate.h"

#include "mbedtls/error.h"
#include "mbedtls/net_sockets.h"
#include "mbedtls/psa_util.h"
#include "mbedtls/platform.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "psa/crypto.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#include <wincrypt.h>
#define strncasecmp _strnicmp
#define close_socket closesocket
#else
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include <strings.h>
#include "posix.h"
#define close_socket close
#endif
#include <stdint.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef __ANDROID__
/* the platform layer's log (platform.h; Android's host library has none) */
void platform_log(const char *format, ...);
#endif

#define BROWSER_USER_AGENT "chupathingyce-browser"
/* a read's longest wait, and a connection's (as connect() would wait for a
host that doesn't answer for minutes) */
#define TIMEOUT_MILLISECONDS 10000
#define CONNECT_TIMEOUT_MILLISECONDS 10000
/* a request's whole answer, from its handshake on (a server that sends a
byte every few seconds never holds a thread longer); a download's head,
and its whole body */
#define REQUEST_DEADLINE_MILLISECONDS 30000LL
/* a host name's lookup (getaddrinfo has no timeout of its own: a resolver
that never answers would hold the thread, and the Mbed TLS lock with it) */
#define RESOLVE_TIMEOUT_MILLISECONDS 10000
#define DOWNLOAD_DEADLINE_MILLISECONDS (2LL * 3600 * 1000)

#ifndef _WIN32
/* where systems keep their certificate authorities */
static const char *const certificate_bundles[] =
{
	"/etc/ssl/certs/ca-certificates.crt", /* Debian, Ubuntu, Arch, Gentoo */
	"/etc/pki/tls/certs/ca-bundle.crt", /* Fedora, RHEL */
	"/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem",
	"/etc/ssl/ca-bundle.pem", /* openSUSE */
	"/etc/ssl/cert.pem", /* Alpine, Arch, Void, macOS */
};
#endif

static mbedtls_x509_crt certificates;
static int certificates_loaded;
static int crypto_ready;

static void load_certificates(void)
{
	const char *environment = getenv("SSL_CERT_FILE");
	size_t index;

#if defined(__GLIBC__) && defined(MBEDTLS_PLATFORM_HAVE_DEV_RANDOM)
#if !__GLIBC_PREREQ(2, 25)
	/* (glibc before 2.25 on a kernel without getrandom, the Steam Link's 2.19
	on Linux 3.8: its /dev/random holds so little that this waited half a
	minute for it before the first connection; /dev/urandom is what
	getrandom would have drawn from) */
	mbedtls_platform_dev_random = "/dev/urandom";
#endif
#endif
	crypto_ready = psa_crypto_init() == PSA_SUCCESS;
	mbedtls_x509_crt_init(&certificates);
	if (environment && *environment && mbedtls_x509_crt_parse_file(&certificates, environment) >= 0)
	{
		certificates_loaded = 1;
		return;
	}
#ifdef _WIN32
	/* Windows' certificate authorities: its store's (a certificate it
	cannot read skipped) */
	{
		HCERTSTORE store = CertOpenSystemStoreW(0, L"ROOT");
		PCCERT_CONTEXT certificate = NULL;

		if (store)
		{
			while ((certificate = CertEnumCertificatesInStore(store, certificate)) != NULL)
			{
				if (certificate->dwCertEncodingType & X509_ASN_ENCODING &&
					mbedtls_x509_crt_parse_der(&certificates, certificate->pbCertEncoded,
						certificate->cbCertEncoded) == 0)
				{
					certificates_loaded = 1;
				}
			}
			CertCloseStore(store, 0);
		}
	}
	(void)index;
#else
#ifdef __ANDROID__
	/* Android's: a folder of them (the app runs the requests in its host,
	port/android) */
	if (mbedtls_x509_crt_parse_path(&certificates, "/system/etc/security/cacerts") >= 0)
	{
		certificates_loaded = 1;
		return;
	}
#endif
	for (index = 0; index < sizeof(certificate_bundles) / sizeof(certificate_bundles[0]); index++)
	{
		/* (a bundle with a few certificates it cannot read still counts) */
		if (mbedtls_x509_crt_parse_file(&certificates, certificate_bundles[index]) >= 0)
		{
			certificates_loaded = 1;
			return;
		}
	}
#endif
}

/* the certificate authorities and the crypto, set up once */
#ifdef _WIN32
static INIT_ONCE certificates_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK load_certificates_once(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
	WSADATA data;

	(void)once;
	(void)parameter;
	(void)context;
	/* (Winsock, for this file's sockets: counted, so the game's is kept) */
	WSAStartup(MAKEWORD(2, 2), &data);
	load_certificates();
	return TRUE;
}

static void set_up(void)
{
	InitOnceExecuteOnce(&certificates_once, load_certificates_once, NULL, NULL);
}
#else
static pthread_once_t certificates_once = PTHREAD_ONCE_INIT;

static void set_up(void)
{
	pthread_once(&certificates_once, load_certificates);
}
#endif

static void set_error(char *error, int error_size, const char *what, int code)
{
	char reason[128];

	if (code)
	{
		mbedtls_strerror(code, reason, sizeof(reason));
		snprintf(error, (size_t)error_size, "%s (%s)", what, reason);
	}
	else
	{
		snprintf(error, (size_t)error_size, "%s", what);
	}
}

/* http[s]://host[:port][/path] */
static int parse_url(const char *url, int *secure, char *host, size_t host_size, char *port, size_t port_size,
	char *path, size_t path_size)
{
	const char *cursor;
	const char *slash;
	const char *colon;
	size_t length;

	if (!strncasecmp(url, "https://", 8))
	{
		*secure = 1;
		cursor = url + 8;
	}
	else if (!strncasecmp(url, "http://", 7))
	{
		*secure = 0;
		cursor = url + 7;
	}
	else
	{
		return 0;
	}
	slash = strchr(cursor, '/');
	length = slash ? (size_t)(slash - cursor) : strlen(cursor);
	colon = memchr(cursor, ':', length);
	if (colon)
	{
		if ((size_t)(colon - cursor) >= host_size || (size_t)(length - (colon + 1 - cursor)) >= port_size)
			return 0;
		memcpy(host, cursor, (size_t)(colon - cursor));
		host[colon - cursor] = 0;
		memcpy(port, colon + 1, length - (size_t)(colon + 1 - cursor));
		port[length - (size_t)(colon + 1 - cursor)] = 0;
	}
	else
	{
		if (length >= host_size)
			return 0;
		memcpy(host, cursor, length);
		host[length] = 0;
		snprintf(port, port_size, "%s", *secure ? "443" : "80");
	}
	snprintf(path, path_size, "%s", slash ? slash : "/");
	return host[0] != 0;
}

struct connection
{
	int secure;
	/* (when its reads give up: monotonic_milliseconds, 0 for never) */
	long long deadline;
	mbedtls_net_context net;
	mbedtls_ssl_context ssl;
	mbedtls_ssl_config config;
};

/* ---------- internet play's switch (network_gate.h) */

/* (the calling thread's depth of network_player_asks_begin: the player's
own requests, made with internet play off) */
#ifdef _MSC_VER
static __declspec(thread) int player_asks;
#else
static __thread int player_asks;
#endif

void network_player_asks_begin(void)
{
	player_asks++;
}

void network_player_asks_end(void)
{
	if (player_asks > 0)
		player_asks--;
}

int network_request_allowed(const char *url)
{
	return player_asks > 0 || http_url_on_this_computer(url) || network_online_allowed();
}

/* a request refused by the switch: said in the log once a run (its why is
the caller's error), so that a test can see nothing went out */
static int refused(const char *url, char *error, int error_size)
{
	static int said;

	if (network_request_allowed(url))
		return 0;
	if (!said)
	{
		said = 1;
#ifndef __ANDROID__
		platform_log("network: internet play is off (network.online): no request to another computer is made");
#endif
	}
	set_error(error, error_size, NETWORK_GATE_REFUSED, 0);
	return 1;
}

static long long monotonic_milliseconds(void)
{
#ifdef _WIN32
	return (long long)GetTickCount64();
#else
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
#endif
}

/* a connection's reads (TLS's and plain), each no longer than timeout nor
past the connection's deadline */
static int receive_until_deadline(void *context, unsigned char *buffer, size_t size, uint32_t timeout)
{
	struct connection *connection = (struct connection *)context;

	if (connection->deadline)
	{
		long long left = connection->deadline - monotonic_milliseconds();

		if (left <= 0)
			return MBEDTLS_ERR_SSL_TIMEOUT;
		if (!timeout || (long long)timeout > left)
			timeout = (uint32_t)left;
	}
	return mbedtls_net_recv_timeout(&connection->net, buffer, size, timeout);
}

static int send_on(void *context, const unsigned char *buffer, size_t size)
{
	return mbedtls_net_send(&((struct connection *)context)->net, buffer, size);
}

static void connection_free(struct connection *connection)
{
	if (connection->secure)
	{
		mbedtls_ssl_close_notify(&connection->ssl);
	}
	mbedtls_ssl_free(&connection->ssl);
	mbedtls_ssl_config_free(&connection->config);
	mbedtls_net_free(&connection->net);
}

#ifdef _WIN32
typedef SOCKET socket_type;
#else
typedef int socket_type;
#endif

/* a connect() given up after CONNECT_TIMEOUT_MILLISECONDS, and the socket's
sends after TIMEOUT_MILLISECONDS each: 1 when connected */
static int connect_within(socket_type descriptor, const struct sockaddr *address, int length)
{
	int connected, error = 0;
#ifdef _WIN32
	u_long blocking = 1;
	DWORD send_timeout = TIMEOUT_MILLISECONDS;
	int size = (int)sizeof(error);

	ioctlsocket(descriptor, FIONBIO, &blocking);
	connected = connect(descriptor, address, length) == 0;
	if (!connected && WSAGetLastError() == WSAEWOULDBLOCK)
	{
		fd_set writable, failed;
		struct timeval wait;

		FD_ZERO(&writable);
		FD_ZERO(&failed);
		FD_SET(descriptor, &writable);
		FD_SET(descriptor, &failed);
		wait.tv_sec = CONNECT_TIMEOUT_MILLISECONDS / 1000;
		wait.tv_usec = (CONNECT_TIMEOUT_MILLISECONDS % 1000) * 1000;
		connected = select(0, NULL, &writable, &failed, &wait) > 0 && FD_ISSET(descriptor, &writable) &&
			getsockopt(descriptor, SOL_SOCKET, SO_ERROR, (char *)&error, &size) == 0 && !error;
	}
	blocking = 0;
	ioctlsocket(descriptor, FIONBIO, &blocking);
	setsockopt(descriptor, SOL_SOCKET, SO_SNDTIMEO, (const char *)&send_timeout, (int)sizeof(send_timeout));
#else
	int flags = fcntl(descriptor, F_GETFL, 0);
	socklen_t size = (socklen_t)sizeof(error);
	struct timeval send_timeout;

	fcntl(descriptor, F_SETFL, flags | O_NONBLOCK);
	connected = connect(descriptor, address, (socklen_t)length) == 0;
	if (!connected && errno == EINPROGRESS)
	{
		struct pollfd wait;
		int ready;

		wait.fd = descriptor;
		wait.events = POLLOUT;
		wait.revents = 0;
		do
			ready = poll(&wait, 1, CONNECT_TIMEOUT_MILLISECONDS);
		while (ready < 0 && errno == EINTR);
		connected = ready == 1 && getsockopt(descriptor, SOL_SOCKET, SO_ERROR, &error, &size) == 0 && !error;
	}
	fcntl(descriptor, F_SETFL, flags);
	send_timeout.tv_sec = TIMEOUT_MILLISECONDS / 1000;
	send_timeout.tv_usec = (TIMEOUT_MILLISECONDS % 1000) * 1000;
	setsockopt(descriptor, SOL_SOCKET, SO_SNDTIMEO, &send_timeout, sizeof(send_timeout));
#endif
	return connected;
}

/* ---------- host name lookups, given up after RESOLVE_TIMEOUT_MILLISECONDS

getaddrinfo runs on a thread of its own, waited for until the timeout. A
lookup given up on is left to finish there (it frees itself), so a resolver
that hangs costs a sleeping thread, never the caller's. */

/* resolve_within's answer when the time was up */
#define RESOLVE_TIMED_OUT (-0x7fff0001)

struct lookup
{
	char host[256], port[16];
	struct addrinfo *addresses;
	int result, done;
	/* (the caller and the thread: freed by the last done with it) */
	int references;
};

#ifdef _WIN32
static SRWLOCK lookup_lock = SRWLOCK_INIT;
static CONDITION_VARIABLE lookup_done = CONDITION_VARIABLE_INIT;
#else
static pthread_mutex_t lookup_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t lookup_done = PTHREAD_COND_INITIALIZER;
#endif

static void lookup_enter(void)
{
#ifdef _WIN32
	AcquireSRWLockExclusive(&lookup_lock);
#else
	pthread_mutex_lock(&lookup_lock);
#endif
}

static void lookup_leave(void)
{
#ifdef _WIN32
	ReleaseSRWLockExclusive(&lookup_lock);
#else
	pthread_mutex_unlock(&lookup_lock);
#endif
}

/* (lookup_lock held) one of its two holders done with it */
static void lookup_release(struct lookup *lookup)
{
	if (--lookup->references)
		return;
	if (lookup->addresses)
		freeaddrinfo(lookup->addresses);
	free(lookup);
}

static void lookup_run(struct lookup *lookup)
{
	struct addrinfo hints, *addresses = NULL;
	int result;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_protocol = IPPROTO_TCP;
	result = getaddrinfo(lookup->host, lookup->port, &hints, &addresses);
	lookup_enter();
	lookup->result = result;
	lookup->addresses = result == 0 ? addresses : NULL;
	lookup->done = 1;
#ifdef _WIN32
	WakeAllConditionVariable(&lookup_done);
#else
	pthread_cond_broadcast(&lookup_done);
#endif
	lookup_release(lookup);
	lookup_leave();
}

#ifdef _WIN32
static DWORD WINAPI lookup_thread(LPVOID argument)
{
	lookup_run((struct lookup *)argument);
	return 0;
}
#else
static void *lookup_thread(void *argument)
{
	lookup_run((struct lookup *)argument);
	return NULL;
}
#endif

/* host's IPv4 addresses (getaddrinfo's, freed with freeaddrinfo) into
*addresses: 0, else getaddrinfo's error or RESOLVE_TIMED_OUT */
static int resolve_within(const char *host, const char *port, struct addrinfo **addresses)
{
	struct lookup *lookup = (struct lookup *)calloc(1, sizeof(*lookup));
	long long deadline = monotonic_milliseconds() + RESOLVE_TIMEOUT_MILLISECONDS;
	int started, result;

	*addresses = NULL;
	if (!lookup)
		return EAI_MEMORY;
	snprintf(lookup->host, sizeof(lookup->host), "%s", host);
	snprintf(lookup->port, sizeof(lookup->port), "%s", port);
	lookup->references = 2;
#ifdef _WIN32
	{
		HANDLE thread = CreateThread(NULL, 0, lookup_thread, lookup, 0, NULL);

		started = thread != NULL;
		if (thread)
			CloseHandle(thread);
	}
#else
	{
		pthread_attr_t attributes;
		pthread_t thread;

		pthread_attr_init(&attributes);
		pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
		started = pthread_create(&thread, &attributes, lookup_thread, lookup) == 0;
		pthread_attr_destroy(&attributes);
	}
#endif
	/* (no thread to be had: looked up here, as before) */
	if (!started)
		lookup_run(lookup);
	lookup_enter();
	while (!lookup->done)
	{
		long long left = deadline - monotonic_milliseconds();

		if (left <= 0)
			break;
#ifdef _WIN32
		SleepConditionVariableSRW(&lookup_done, &lookup_lock, (DWORD)left, 0);
#else
		{
			struct timespec until;

			clock_gettime(CLOCK_REALTIME, &until);
			until.tv_sec += (time_t)(left / 1000);
			until.tv_nsec += (long)(left % 1000) * 1000000L;
			if (until.tv_nsec >= 1000000000L)
			{
				until.tv_sec++;
				until.tv_nsec -= 1000000000L;
			}
			pthread_cond_timedwait(&lookup_done, &lookup_lock, &until);
		}
#endif
	}
	if (lookup->done)
	{
		result = lookup->result;
		*addresses = lookup->addresses;
		lookup->addresses = NULL;
	}
	else
		result = RESOLVE_TIMED_OUT;
	lookup_release(lookup);
	lookup_leave();
	return result;
}

/* a TCP connection over IPv4 alone: the game list matches a player's
address as their game's host saw it, which internet play (IPv4) has */
static int connect_ipv4(mbedtls_net_context *net, const char *host, const char *port)
{
	struct addrinfo *addresses, *address;
	int resolved;
#ifdef _WIN32
	SOCKET descriptor = INVALID_SOCKET;
#define NO_SOCKET INVALID_SOCKET
#else
	int descriptor = -1;
#define NO_SOCKET (-1)
#endif

	resolved = resolve_within(host, port, &addresses);
	if (resolved == RESOLVE_TIMED_OUT)
		return RESOLVE_TIMED_OUT;
	if (resolved != 0)
		return MBEDTLS_ERR_NET_UNKNOWN_HOST;
	for (address = addresses; address && descriptor == NO_SOCKET; address = address->ai_next)
	{
		descriptor = socket(address->ai_family, address->ai_socktype, address->ai_protocol);
		if (descriptor == NO_SOCKET)
			continue;
		if (!connect_within(descriptor, address->ai_addr, (int)address->ai_addrlen))
		{
			close_socket(descriptor);
			descriptor = NO_SOCKET;
		}
	}
	freeaddrinfo(addresses);
	if (descriptor == NO_SOCKET)
		return MBEDTLS_ERR_NET_CONNECT_FAILED;
#ifndef _WIN32
	fcntl(descriptor, F_SETFD, FD_CLOEXEC);
#endif
	net->fd = (int)descriptor;
	return 0;
}

static int connection_open(struct connection *connection, const char *host, const char *port, char *error,
	int error_size)
{
	int result;

	if ((result = connect_ipv4(&connection->net, host, port)) != 0)
	{
		set_error(error, error_size, result == RESOLVE_TIMED_OUT ? "could not connect (looking up the host name took "
			"too long)" : "could not connect", result == RESOLVE_TIMED_OUT ? 0 : result);
		return 0;
	}
	if (!connection->secure)
	{
		return 1;
	}
	if ((result = mbedtls_ssl_config_defaults(&connection->config, MBEDTLS_SSL_IS_CLIENT,
		MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT)) != 0)
	{
		set_error(error, error_size, "could not set up TLS", result);
		return 0;
	}
	/* (the certificate and the host name checked, always) */
	mbedtls_ssl_conf_authmode(&connection->config, MBEDTLS_SSL_VERIFY_REQUIRED);
	mbedtls_ssl_conf_ca_chain(&connection->config, &certificates, NULL);
	mbedtls_ssl_conf_rng(&connection->config, mbedtls_psa_get_random, MBEDTLS_PSA_RANDOM_STATE);
	mbedtls_ssl_conf_read_timeout(&connection->config, TIMEOUT_MILLISECONDS);
	if ((result = mbedtls_ssl_setup(&connection->ssl, &connection->config)) != 0 ||
		(result = mbedtls_ssl_set_hostname(&connection->ssl, host)) != 0)
	{
		set_error(error, error_size, "could not set up TLS", result);
		return 0;
	}
	mbedtls_ssl_set_bio(&connection->ssl, connection, send_on, NULL, receive_until_deadline);
	while ((result = mbedtls_ssl_handshake(&connection->ssl)) != 0)
	{
		if (result != MBEDTLS_ERR_SSL_WANT_READ && result != MBEDTLS_ERR_SSL_WANT_WRITE)
		{
			unsigned int flags = mbedtls_ssl_get_verify_result(&connection->ssl);

			if (flags && flags != (unsigned int)-1)
			{
				char reason[256];

				mbedtls_x509_crt_verify_info(reason, sizeof(reason), "", flags);
				reason[strcspn(reason, "\n")] = 0;
				snprintf(error, (size_t)error_size, "the server's certificate was refused (%s)", reason);
			}
			else
			{
				set_error(error, error_size, "the TLS handshake failed", result);
			}
			return 0;
		}
	}
	return 1;
}

static int connection_write(struct connection *connection, const char *data, size_t size)
{
	while (size)
	{
		int written = connection->secure
			? mbedtls_ssl_write(&connection->ssl, (const unsigned char *)data, size)
			: mbedtls_net_send(&connection->net, (const unsigned char *)data, size);

		if (written == MBEDTLS_ERR_SSL_WANT_READ || written == MBEDTLS_ERR_SSL_WANT_WRITE)
			continue;
		if (written <= 0)
			return 0;
		data += written;
		size -= (size_t)written;
	}
	return 1;
}

/* some bytes, 0 at the end, negative on an error */
static int connection_read(struct connection *connection, unsigned char *buffer, size_t size)
{
	for (;;)
	{
		int count = connection->secure
			? mbedtls_ssl_read(&connection->ssl, buffer, size)
			: receive_until_deadline(connection, buffer, size, TIMEOUT_MILLISECONDS);

		if (count == MBEDTLS_ERR_SSL_WANT_READ || count == MBEDTLS_ERR_SSL_WANT_WRITE)
			continue;
		/* (a server that closes without telling TLS: the end all the same) */
		if (count == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || count == MBEDTLS_ERR_NET_CONN_RESET)
			return 0;
		return count;
	}
}

int posix_browser_request(const char *url, const char *form, const char *content_type, char *response,
	int response_size, char *error, int error_size)
{
	return posix_browser_send(url, form, form ? strlen(form) : 0, content_type, NULL, response, response_size, error,
		error_size);
}

static int request_as(const char *url, const char *body_data, size_t body_length, const char *content_type,
	const char *user_agent, const char *headers, char *response, int response_size, char *error, int error_size);

/* (one user of Mbed TLS at a time across the program's threads: as it is
built here it has no locks of its own, and its PSA random generator, key
slots and setup are shared; the game list's thread, the crash reporter's,
Delta Stats' uploads, a dedicated server's Delta Control link, the player
key's first making and the self-updater's downloads (posix_update.c) all
use it) */
#ifdef _WIN32
static SRWLOCK tls_lock = SRWLOCK_INIT;
#else
static pthread_mutex_t tls_lock = PTHREAD_MUTEX_INITIALIZER;
#endif

void posix_browser_lock(void)
{
#ifdef _WIN32
	AcquireSRWLockExclusive(&tls_lock);
#else
	pthread_mutex_lock(&tls_lock);
#endif
}

void posix_browser_unlock(void)
{
#ifdef _WIN32
	ReleaseSRWLockExclusive(&tls_lock);
#else
	pthread_mutex_unlock(&tls_lock);
#endif
}

void *posix_browser_certificates(void)
{
	/* (loaded once; the caller holds posix_browser_lock while Mbed TLS uses them) */
	set_up();
	return certificates_loaded ? &certificates : NULL;
}

static int locked_request(const char *url, const char *body_data, size_t body_length, const char *content_type,
	const char *user_agent, const char *headers, char *response, int response_size, char *error, int error_size)
{
	int status;

	posix_browser_lock();
	status = request_as(url, body_data, body_length, content_type, user_agent, headers, response, response_size, error,
		error_size);
	posix_browser_unlock();
	return status;
}

int posix_browser_request_as(const char *url, const char *form, const char *content_type, const char *user_agent,
	char *response, int response_size, char *error, int error_size)
{
	return locked_request(url, form, form ? strlen(form) : 0, content_type, user_agent, NULL, response, response_size,
		error, error_size);
}

int posix_browser_send(const char *url, const char *body_data, size_t body_length, const char *content_type,
	const char *headers, char *response, int response_size, char *error, int error_size)
{
	return locked_request(url, body_data, body_length, content_type, BROWSER_USER_AGENT, headers, response,
		response_size, error, error_size);
}

static int request_as(const char *url, const char *body_data, size_t body_length, const char *content_type,
	const char *user_agent, const char *headers, char *response, int response_size, char *error, int error_size)
{
	char host[256], port[16], path[512];
	char request[4096];
	char *long_request = NULL;
	char *buffer;
	size_t capacity = 65536, used = 0;
	struct connection connection;
	int secure;
	int status = 0;
	int length;
	char *body = NULL;

	error[0] = 0;
	if (response_size > 0)
		response[0] = 0;
	if (!parse_url(url, &secure, host, sizeof(host), port, sizeof(port), path, sizeof(path)))
	{
		set_error(error, error_size, "not an http:// or https:// address", 0);
		return 0;
	}
	if (refused(url, error, error_size))
		return 0;
	if (secure)
	{
		set_up();
		if (!crypto_ready || !certificates_loaded)
		{
			set_error(error, error_size, "no certificate authorities (set SSL_CERT_FILE)", 0);
			return 0;
		}
	}
	if (body_data)
	{
		/* (a long body, as a carnage report: a request of its own size; the
		body may be binary, a gzip member) */
		size_t size = body_length + (headers ? strlen(headers) : 0) + strlen(user_agent) + 1024;
		int head;

		long_request = malloc(size);
		if (!long_request)
		{
			set_error(error, error_size, "out of memory", 0);
			return 0;
		}
		head = snprintf(long_request, size,
			"POST %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: %s\r\n"
			"Content-Type: %s\r\nContent-Length: %zu\r\n%s\r\n",
			path, host, user_agent, content_type ? content_type : "application/x-www-form-urlencoded", body_length,
			headers ? headers : "");
		if (head <= 0 || (size_t)head + body_length >= size)
		{
			free(long_request);
			set_error(error, error_size, "the request is too long", 0);
			return 0;
		}
		memcpy(long_request + head, body_data, body_length);
		length = head + (int)body_length;
	}
	else
	{
		length = snprintf(request, sizeof(request),
			"GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: %s\r\n%s\r\n", path, host, user_agent,
			headers ? headers : "");
	}
	if (!long_request && (length <= 0 || (size_t)length >= sizeof(request)))
	{
		set_error(error, error_size, "the request is too long", 0);
		return 0;
	}
	/* (room for the whole answer the caller has room for, and its head: a
	page of Steam's Workshop is about 500 KB) */
	if (response_size > 0 && (size_t)response_size + 16384 > capacity)
		capacity = (size_t)response_size + 16384;
	memset(&connection, 0, sizeof(connection));
	connection.secure = secure;
	connection.deadline = monotonic_milliseconds() + REQUEST_DEADLINE_MILLISECONDS;
	mbedtls_net_init(&connection.net);
	mbedtls_ssl_init(&connection.ssl);
	mbedtls_ssl_config_init(&connection.config);
	buffer = malloc(capacity + 1);
	if (!buffer)
	{
		set_error(error, error_size, "out of memory", 0);
		connection_free(&connection);
		free(long_request);
		return 0;
	}
	if (connection_open(&connection, host, port, error, error_size))
	{
		if (!connection_write(&connection, long_request ? long_request : request, (size_t)length))
		{
			set_error(error, error_size, "could not send the request", 0);
		}
		else
		{
			int count;

			/* (the answer's own time, from the request sent: a long body
			uploaded first doesn't use it up) */
			connection.deadline = monotonic_milliseconds() + REQUEST_DEADLINE_MILLISECONDS;
			while (used < capacity && (count = connection_read(&connection, (unsigned char *)buffer + used,
				capacity - used)) > 0)
			{
				used += (size_t)count;
			}
			buffer[used] = 0;
			if (sscanf(buffer, "HTTP/%*d.%*d %d", &status) != 1)
			{
				status = 0;
				set_error(error, error_size, "not an HTTP response", 0);
			}
			else if ((body = strstr(buffer, "\r\n\r\n")) != NULL && response_size > 0)
			{
				snprintf(response, (size_t)response_size, "%s", body + 4);
			}
			/* (busy: how long it asks to be left, in the error's words, for
			retry_backoff_after) */
			if ((status == 429 || status >= 500) && body)
			{
				const char *line;

				for (line = strstr(buffer, "\r\n"); line && line < body; line = strstr(line + 2, "\r\n"))
				{
					if (!strncasecmp(line + 2, "Retry-After:", 12))
					{
						long seconds = strtol(line + 14, NULL, 10);

						if (seconds > 0 && error && error_size > 0)
							snprintf(error, (size_t)error_size, "HTTP %d, Retry-After: %ld", status, seconds);
						break;
					}
				}
			}
		}
	}
	connection_free(&connection);
	free(buffer);
	free(long_request);
	return status;
}


/* ---------- downloads (map_download.c): a response's body read as it comes */

/* the calling thread, as a number (pointer-sized: atomic without help
on every target, 32-bit ones too) */
static uintptr_t thread_token(void)
{
#ifdef _WIN32
	return (uintptr_t)GetCurrentThreadId();
#else
	return (uintptr_t)pthread_self();
#endif
}

enum
{
	MAXIMUM_REDIRECTS = 5,
	/* a response's status line and headers, at most */
	MAXIMUM_HEAD = 16384,
};

static struct
{
	int open;
	struct connection connection;
	/* the body's first bytes, read with the head */
	unsigned char head[MAXIMUM_HEAD];
	size_t pending, pending_used;
	/* the thread that holds it open (thread_token; 0: none), to refuse that
	thread's second open (it would wait on itself forever). Read before the
	lock is taken, so only through owner_get and owner_put: a thread can
	only ever find its own token there while it holds the download itself,
	as it alone stores that token and puts 0 back before it lets go */
	uintptr_t owner;
} download;

static uintptr_t owner_get(void)
{
	return __atomic_load_n(&download.owner, __ATOMIC_RELAXED);
}

static void owner_put(uintptr_t token)
{
	__atomic_store_n(&download.owner, token, __ATOMIC_RELAXED);
}

/* a header's value (name ends in ':'), trimmed, into value; 0 if the head
has none */
static int header_value(const char *head, const char *name, char *value, size_t size)
{
	size_t length = strlen(name);
	const char *line = strstr(head, "\r\n");

	while (line && line[2] && !(line[2] == '\r' && line[3] == '\n'))
	{
		line += 2;
		if (!strncasecmp(line, name, length))
		{
			const char *start = line + length;
			size_t count;

			while (*start == ' ' || *start == '\t')
				start++;
			count = strcspn(start, "\r\n");
			while (count && (start[count - 1] == ' ' || start[count - 1] == '\t'))
				count--;
			if (count >= size)
				return 0;
			memcpy(value, start, count);
			value[count] = 0;
			return 1;
		}
		line = strstr(line, "\r\n");
	}
	return 0;
}

static void download_unlock(void)
{
	posix_browser_unlock();
}

/* one GET of url on download.connection, its head read: the status, else
0 with why in error */
static int download_request(const char *url, const char *user_agent, char *location, size_t location_size,
	long long *length, char *error, int error_size)
{
	char host[256], port[16], path[1024], request[2048];
	char value[64];
	size_t used = 0;
	char *end = NULL;
	int secure, status = 0;
	int count;

	location[0] = 0;
	*length = -1;
	memset(&download.connection, 0, sizeof(download.connection));
	mbedtls_net_init(&download.connection.net);
	mbedtls_ssl_init(&download.connection.ssl);
	mbedtls_ssl_config_init(&download.connection.config);
	if (!parse_url(url, &secure, host, sizeof(host), port, sizeof(port), path, sizeof(path)))
	{
		set_error(error, error_size, "not an http:// or https:// address", 0);
		return 0;
	}
	/* (each redirect's address asked again) */
	if (refused(url, error, error_size))
		return 0;
	if (secure)
	{
		set_up();
		if (!crypto_ready || !certificates_loaded)
		{
			set_error(error, error_size, "no certificate authorities (set SSL_CERT_FILE)", 0);
			return 0;
		}
	}
	count = snprintf(request, sizeof(request), "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: %s\r\nAccept: */*\r\n\r\n",
		path, host, user_agent);
	if (count <= 0 || (size_t)count >= sizeof(request))
	{
		set_error(error, error_size, "the request is too long", 0);
		return 0;
	}
	download.connection.secure = secure;
	download.connection.deadline = monotonic_milliseconds() + REQUEST_DEADLINE_MILLISECONDS;
	if (!connection_open(&download.connection, host, port, error, error_size))
		return 0;
	if (!connection_write(&download.connection, request, (size_t)count))
	{
		set_error(error, error_size, "could not send the request", 0);
		return 0;
	}
	download.connection.deadline = monotonic_milliseconds() + REQUEST_DEADLINE_MILLISECONDS;
	/* the head, and whatever of the body came with it */
	while (!end && used < sizeof(download.head) - 1)
	{
		count = connection_read(&download.connection, download.head + used, sizeof(download.head) - 1 - used);
		if (count <= 0)
			break;
		used += (size_t)count;
		download.head[used] = 0;
		end = strstr((char *)download.head, "\r\n\r\n");
	}
	if (!end || sscanf((char *)download.head, "HTTP/%*d.%*d %d", &status) != 1)
	{
		set_error(error, error_size, "not an HTTP response", 0);
		return 0;
	}
	end[2] = 0;
	if (header_value((char *)download.head, "Content-Length:", value, sizeof(value)))
		*length = strtoll(value, NULL, 10);
	if (status >= 300 && status < 400 && !header_value((char *)download.head, "Location:", location, location_size))
		location[0] = 0;
	/* (the body's first bytes, moved to the buffer's start) */
	download.pending = used - (size_t)(end + 4 - (char *)download.head);
	memmove(download.head, end + 4, download.pending);
	download.pending_used = 0;
	return status;
}

int posix_browser_download_open(const char *url, const char *user_agent, int *status, int *length, char *error,
	int error_size)
{
	char current[2048], location[2048];
	int redirect;

	*status = 0;
	*length = -1;
	error[0] = 0;
	if (owner_get() == thread_token())
	{
		set_error(error, error_size, "this thread has a download open already", 0);
		return 0;
	}
	/* (held until it is closed: one Mbed TLS user at a time, as the
	requests are; another thread's download is waited for, as a request
	waits for it) */
	posix_browser_lock();
	if (download.open)
	{
		posix_browser_unlock();
		set_error(error, error_size, "a download is open already", 0);
		return 0;
	}
	snprintf(current, sizeof(current), "%s", url);
	for (redirect = 0; redirect <= MAXIMUM_REDIRECTS; redirect++)
	{
		long long size = -1;

		*status = download_request(current, user_agent, location, sizeof(location), &size, error, error_size);
		if (*status == 200)
		{
			*length = size >= 0 && size <= 0x7fffffff ? (int)size : -1;
			/* (the body: a long one, a map, but never forever) */
			download.connection.deadline = monotonic_milliseconds() + DOWNLOAD_DEADLINE_MILLISECONDS;
			download.open = 1;
			owner_put(thread_token());
			return 1;
		}
		connection_free(&download.connection);
		if (*status >= 300 && *status < 400 && location[0])
		{
			/* (never from https:// to plain http://) */
			if (!http_url_redirect_allowed(current, location))
			{
				set_error(error, error_size, "refused a redirect away from https://", 0);
				break;
			}
			/* (an address on the same host, or another's) */
			if (location[0] == '/')
			{
				char host[256], port[16], path[1024];
				int secure;

				if (!parse_url(current, &secure, host, sizeof(host), port, sizeof(port), path, sizeof(path)))
					break;
				snprintf(current, sizeof(current), "%s://%s:%s%s", secure ? "https" : "http", host, port, location);
			}
			else
				snprintf(current, sizeof(current), "%s", location);
			continue;
		}
		if (*status)
			snprintf(error, (size_t)error_size, "the server answered %d", *status);
		break;
	}
	if (redirect > MAXIMUM_REDIRECTS)
		set_error(error, error_size, "too many redirects", 0);
	download_unlock();
	return 0;
}

int posix_browser_download_read(int handle, void *buffer, int size)
{
	if (handle != 1 || !download.open || size <= 0)
		return -1;
	if (download.pending_used < download.pending)
	{
		size_t count = download.pending - download.pending_used;

		if (count > (size_t)size)
			count = (size_t)size;
		memcpy(buffer, download.head + download.pending_used, count);
		download.pending_used += count;
		return (int)count;
	}
	return connection_read(&download.connection, (unsigned char *)buffer, (size_t)size);
}

void posix_browser_download_close(int handle)
{
	if (handle != 1 || !download.open)
		return;
	connection_free(&download.connection);
	download.open = 0;
	owner_put(0);
	download_unlock();
}

void posix_browser_download_deadline(int handle, int milliseconds)
{
	if (handle != 1 || !download.open || milliseconds <= 0)
		return;
	download.connection.deadline = monotonic_milliseconds() + milliseconds;
}


#ifdef _WIN32

/* a UTF-8 path as Windows' */
static int wide_path(const char *path, wchar_t *wide, int size)
{
	return MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, size) > 0;
}

/* the game list's player key (browser.c): read from path, or made there
(random) the first time. The save folder (in the user's application data)
is the user's alone; the file must be a plain file, not a link */
int posix_browser_private_key(const char *path, unsigned char *key, int size)
{
	wchar_t wide[1024];
	int attempt;

	if (!wide_path(path, wide, 1024))
		return 0;
	for (attempt = 0; attempt < 3; attempt++)
	{
		DWORD done = 0;
		HANDLE file = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
			FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
		int ok;

		if (file != INVALID_HANDLE_VALUE)
		{
			BY_HANDLE_FILE_INFORMATION information;

			ok = GetFileInformationByHandle(file, &information) &&
				!(information.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) &&
				ReadFile(file, key, (DWORD)size, &done, NULL) && done == (DWORD)size;
			CloseHandle(file);
			return ok;
		}
		if (GetLastError() != ERROR_FILE_NOT_FOUND)
			return 0;
		file = CreateFileW(wide, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
		/* (another copy of the game made it first: read that one) */
		if (file == INVALID_HANDLE_VALUE)
			continue;
		ok = BCRYPT_SUCCESS(BCryptGenRandom(NULL, key, (ULONG)size, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) &&
			WriteFile(file, key, (DWORD)size, &done, NULL) && done == (DWORD)size && FlushFileBuffers(file);
		CloseHandle(file);
		if (!ok)
			DeleteFileW(wide);
		return ok;
	}
	return 0;
}

/* the device key (browser.c's device identity): the same, its own file */
int posix_browser_device_key(const char *path, unsigned char *key, int size)
{
	return posix_browser_private_key(path, key, size);
}

/* the key bans' addresses are kept with (network_distributed.c): the same */
int posix_browser_ban_key(const char *path, unsigned char *key, int size)
{
	return posix_browser_private_key(path, key, size);
}

/* a player key put in place of the one at path (a restored key): written
to a new file beside it, then moved over it */
int posix_browser_replace_key(const char *path, const unsigned char *key, int size)
{
	char temporary[1100];
	wchar_t wide[1024], wide_temporary[1100];
	DWORD done = 0;
	HANDLE file;
	int ok;

	snprintf(temporary, sizeof(temporary), "%s.new", path);
	if (!wide_path(path, wide, 1024) || !wide_path(temporary, wide_temporary, 1100))
		return 0;
	DeleteFileW(wide_temporary);
	file = CreateFileW(wide_temporary, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return 0;
	ok = WriteFile(file, key, (DWORD)size, &done, NULL) && done == (DWORD)size && FlushFileBuffers(file);
	CloseHandle(file);
	if (!ok || !MoveFileExW(wide_temporary, wide, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
	{
		DeleteFileW(wide_temporary);
		return 0;
	}
	return 1;
}

#else

/* the game list's player key (browser.c): read from path, or made there
(random, readable by this user alone) the first time. As
posix_user_secret: only a file of the user's no one else can read, and not
a link. On Android the save folder is in the app's own storage, which other
apps cannot read whatever its files' modes say: the launcher makes the save
folder's files readable to adb (share_entry), and the storage's file system
may show other owners and modes than those the file was made with. There a
plain file is enough; it was refused from the second run on, so Link
Profile and the game list's reports never had a key */
#ifdef __ANDROID__
#define PRIVATE_KEY_PRIVATE(status) 1
#else
#define PRIVATE_KEY_PRIVATE(status) ((status).st_uid == getuid() && !((status).st_mode & 077))
#endif

/* (what: "the player key", "the device key"; identity: a key whose loss
loses the player's identity, which is never to be deleted for a new one) */
static int private_key(const char *path, unsigned char *key, int size, const char *what, int identity)
{
	int attempt;

	for (attempt = 0; attempt < 3; attempt++)
	{
		struct stat status;
		int descriptor = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
		int ok;

		if (descriptor >= 0)
		{
			ok = fstat(descriptor, &status) == 0 && S_ISREG(status.st_mode);
#ifndef __ANDROID__
			/* (the user's own key file that others can read, as a copy or an
			unpacked backup leaves it: made private again, never refused. A
			refused key made players delete it for a new one, losing the
			identity their profile and stats are tied to. Another user's file
			is still refused.) */
			if (ok && status.st_uid == getuid() && (status.st_mode & 077))
			{
				if (fchmod(descriptor, status.st_mode & 0700) == 0)
				{
					platform_log("Game list: %s (%s) was readable by others; made private again", what, path);
					status.st_mode &= ~(mode_t)077;
				}
			}
#endif
			ok = ok && PRIVATE_KEY_PRIVATE(status) && read(descriptor, key, (size_t)size) == size;
#ifndef __ANDROID__
			if (!ok && identity)
				platform_log("Game list: %s (%s) can't be used (not a plain file of yours, or too short); "
					"it is left as it is: don't delete it, it is your identity", what, path);
			else if (!ok)
				platform_log("Game list: %s (%s) can't be used (not a plain file of yours, or too short); "
					"delete it and the game makes a new one", what, path);
#endif
			close(descriptor);
			return ok;
		}
		if (errno != ENOENT)
			return 0;
		descriptor = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
		/* (another copy of the game made it first: read that one) */
		if (descriptor < 0)
			continue;
		/* (the system's random bytes, as Windows' BCryptGenRandom above: not
		Mbed TLS's generator, which is taken under posix_browser_lock, and a
		download holds that lock until it closes. A host's first ban made
		this key on the game thread, and the game stood still for everyone
		until the download ended, #4392) */
		posix_random_bytes(key, (posix_ulong)size);
		ok = write(descriptor, key, (size_t)size) == size && fsync(descriptor) == 0;
		close(descriptor);
		if (!ok)
			unlink(path);
		return ok;
	}
	return 0;
}

int posix_browser_private_key(const char *path, unsigned char *key, int size)
{
	return private_key(path, key, size, "the player key", 1);
}

int posix_browser_device_key(const char *path, unsigned char *key, int size)
{
	return private_key(path, key, size, "the device key", 0);
}

int posix_browser_ban_key(const char *path, unsigned char *key, int size)
{
	return private_key(path, key, size, "the bans' address key", 0);
}

/* a player key put in place of the one at path (a restored key): written
to a new file beside it (readable by this user alone), then renamed over it */
int posix_browser_replace_key(const char *path, const unsigned char *key, int size)
{
	char temporary[1100];
	int descriptor;
	int ok;

	snprintf(temporary, sizeof(temporary), "%s.new", path);
	unlink(temporary);
	descriptor = open(temporary, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
	if (descriptor < 0)
		return 0;
	ok = write(descriptor, key, (size_t)size) == size && fsync(descriptor) == 0;
	close(descriptor);
	if (!ok || rename(temporary, path) != 0)
	{
		unlink(temporary);
		return 0;
	}
	return 1;
}

#endif /* _WIN32 */

#endif
