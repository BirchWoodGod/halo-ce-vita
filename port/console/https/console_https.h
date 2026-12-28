/*
CONSOLE_HTTPS.H

HTTPS for the consoles (original Xbox, Xbox 360, Wii U): Mbed TLS
(port/third_party/mbedtls, built with console_mbedtls_config.h) over the
console's own sockets, which each port gives through struct
console_https_port. The Switch is a desktop build and keeps
port/linux/src/posix_browser.c.

Only the hosts this file names are asked, and each one's certificate is
checked by its key or its chain, which never needs the console's clock
(consoles often have none set). The certificate's own dates are checked
too, but only when the port gives a clock (unix_seconds) and that clock is
not earlier than the day this file was built: a console whose clock is
unset (it reads 1970, 2000 or so) or plainly behind is not refused for it.
The dates are those of the server's own certificate; a chain's roots and
intermediates are judged by the pins, not by their dates:
- stats.chupathingy.org by its public key: the certificate's key must be
  one of the pinned keys (built in, console_https_trust.c, or from the
  newest signed pin document, console_pins.h), and the certificate must
  name the host. A key it does not pin makes it ask for the pin document
  and try again; failing that, a chain to Let's Encrypt's ISRG roots is
  taken as a backstop.
- raw.githubusercontent.com (the signed legacy table's copy) by its chain:
  it must lead to one of a few pinned roots and name the host.
docs/console-https.md says how the keys are rotated.

A request is HTTP/1.0 (no chunked answers), never redirected, at most the
caller's buffer in size and within its time. Everything the TLS session
needs is allocated from an arena on the calling thread's stack, so the
game's heap is never touched; a thread that calls in needs
CONSOLE_HTTPS_STACK_SIZE bytes of stack beyond its own use. One request runs
at a time (the port's lock); others wait.

The requests block: call them from a thread of their own, never the game's.
The client builds on the host too, against a local TLS server.
*/

#ifndef __CONSOLE_HTTPS_H
#define __CONSOLE_HTTPS_H

#ifdef __cplusplus
extern "C" {
#endif

#define CONSOLE_HTTPS_SITE "stats.chupathingy.org"
#define CONSOLE_HTTPS_GITHUB "raw.githubusercontent.com"
/* the Xbox Homebrew Store's API (a console's map browser: its lists and
their BLAKE2b hashes), checked by its chain to Let's Encrypt's ISRG roots */
#define CONSOLE_HTTPS_MAP_STORE "api.xboxhomebrew.store"
/* GitHub's releases, for a console port that updates itself from them: the
API's release list, the release's download address and the hosts that
address redirects to, each checked by its chain to the pinned roots. What is
downloaded is checked again by the port (a signed list of hashes) */
#define CONSOLE_HTTPS_GITHUB_API "api.github.com"
#define CONSOLE_HTTPS_GITHUB_SITE "github.com"
#define CONSOLE_HTTPS_GITHUB_FILES "release-assets.githubusercontent.com"
#define CONSOLE_HTTPS_GITHUB_OBJECTS "objects.githubusercontent.com"
#define CONSOLE_HTTPS_PORT_NUMBER 443
/* the pin document (console_pins.h): over plain HTTP from the console
list's host, else over HTTPS from GitHub's raw files */
#define CONSOLE_HTTPS_PINS_PLAIN_HOST "warthog.milenko.org"
#define CONSOLE_HTTPS_PINS_PLAIN_PATH "/v1/console/pins"
#define CONSOLE_HTTPS_PINS_GITHUB_PATH "/ChupathingyCE/chupathingyce/console-pins/console-pins.json"

/* the TLS session's arena, on the requesting thread's stack (the most a
handshake with a 4096-bit RSA chain and a 16 KB record buffer has been seen
to use, with room to spare), and
the stack a requesting thread needs for it and Mbed TLS's own frames */
#ifndef CONSOLE_HTTPS_ARENA_SIZE
#define CONSOLE_HTTPS_ARENA_SIZE (80 * 1024)
#endif
#define CONSOLE_HTTPS_STACK_SIZE (CONSOLE_HTTPS_ARENA_SIZE + 32 * 1024)
/* console_https_get_stream's buffer, on the stack too (beyond
CONSOLE_HTTPS_STACK_SIZE): the answer's headers must fit in it */
#define CONSOLE_HTTPS_STREAM_BUFFER_SIZE (8 * 1024)

/* a port's receive and send: no byte in the time given */
#define CONSOLE_HTTPS_IO_TIMEOUT (-2)

typedef void *console_https_socket;

struct console_https_port
{
	/* a TCP connection to host's IPv4 address, port, within timeout_ms: 1
	and the socket, else 0 */
	int (*connect)(const char *host, unsigned short port, unsigned long timeout_ms, console_https_socket *socket);
	/* at most size bytes, within timeout_ms: how many were sent (at least
	1), CONSOLE_HTTPS_IO_TIMEOUT, or -1 */
	int (*send)(console_https_socket socket, const unsigned char *data, int size, unsigned long timeout_ms);
	/* at most size bytes, within timeout_ms: how many came (at least 1),
	0 when the server closed, CONSOLE_HTTPS_IO_TIMEOUT, or -1 */
	int (*receive)(console_https_socket socket, unsigned char *buffer, int size, unsigned long timeout_ms);
	void (*close)(console_https_socket socket);
	/* size bytes from the console's hardware random source: 1, or 0 if it
	has none to give (the request then fails) */
	int (*random)(unsigned char *buffer, int size);
	/* a millisecond counter (any start, wrapping) */
	unsigned long (*milliseconds)(void);
	/* one request at a time across the program's threads: NULL for none,
	when only one thread ever asks */
	void (*lock)(void);
	void (*unlock)(void);
	/* one line for the log (never an address, key or body is given); NULL
	for none */
	void (*log)(const char *text);
	/* "Warthog/1" */
	const char *user_agent;
	/* one plain HTTP GET of path from host (port 80): the whole response
	into response, at most size bytes (*received of them), within
	timeout_ms; 1 if one came. Only the pin document is asked for this way
	(it is signed). NULL: the pin document from GitHub alone */
	int (*plain_get)(const char *host, const char *path, char *response, unsigned long size,
		unsigned long *received, unsigned long timeout_ms);
	/* the newest pin document's file, beside config.toml; NULL: kept in
	memory alone */
	const char *pins_path;
	/* the console's clock: seconds since 1970-01-01 UTC. NULL: the console
	has no clock it can read, and certificates' dates are not checked */
	long long (*unix_seconds)(void);
	/* on the requesting thread: 1 once the handshake is done and the
	request is about to be sent, and 0 when that request ends. A port that
	runs a background request below its game's priority, so the handshake
	doesn't hitch the frames, can raise it for the send and the reply,
	which a server times out on (warthog-xbox #140). NULL: nothing */
	void (*sending)(int started);
};

enum
{
	CONSOLE_HTTPS_OK = 0,
	CONSOLE_HTTPS_ERROR_UNAVAILABLE,
	CONSOLE_HTTPS_ERROR_HOST,
	CONSOLE_HTTPS_ERROR_REQUEST,
	CONSOLE_HTTPS_ERROR_CONNECT,
	CONSOLE_HTTPS_ERROR_RANDOM,
	CONSOLE_HTTPS_ERROR_MEMORY,
	CONSOLE_HTTPS_ERROR_HANDSHAKE,
	CONSOLE_HTTPS_ERROR_NAME,
	CONSOLE_HTTPS_ERROR_KEY,
	CONSOLE_HTTPS_ERROR_SEND,
	CONSOLE_HTTPS_ERROR_RECEIVE,
	CONSOLE_HTTPS_ERROR_TIMEOUT,
	CONSOLE_HTTPS_ERROR_TOO_LARGE,
	CONSOLE_HTTPS_ERROR_RESPONSE,
	/* (a stream's body callback said stop) */
	CONSOLE_HTTPS_ERROR_STOPPED,
	NUMBER_OF_CONSOLE_HTTPS_ERRORS
};

/* the port's hooks, kept (port must outlive every request); before it,
every request fails with CONSOLE_HTTPS_ERROR_UNAVAILABLE */
void console_https_initialize(const struct console_https_port *port);
int console_https_available(void);
const char *console_https_error_string(int error);
/* the start of the day this file was built, seconds since 1970 (UTC;
CONSOLE_HTTPS_BUILD_SECONDS when the build gives it): a console clock
earlier than this is taken as unset, and certificates' dates are skipped */
long long console_https_build_seconds(void);

/* GET (body NULL) or POST body (content_type, "application/json" if NULL)
https://host/path: the whole response, headers and all, into response (at
most size bytes; *received of them), within timeout_ms. host is
CONSOLE_HTTPS_SITE or CONSOLE_HTTPS_GITHUB, else CONSOLE_HTTPS_ERROR_HOST */
int console_https_request(const char *host, const char *path, const char *body, const char *content_type,
	char *response, unsigned long size, unsigned long *received, unsigned long timeout_ms);

/* the same, the answer's status and body (NUL terminated) in reply: the
whole answer, headers and all, must fit in reply_size - 1 bytes, else
CONSOLE_HTTPS_ERROR_TOO_LARGE */
int console_https_call(const char *host, const char *path, const char *body, int *status, char *reply,
	int reply_size, unsigned long timeout_ms);

/* the console link's https_request (port/console/link/console_link.h): a
JSON call to CONSOLE_HTTPS_SITE within 15 seconds; 1 if an answer came */
int console_https_site_request(const char *path, const char *body, int *status, char *reply, int reply_size);

/* a streamed GET of https://host/path, for answers too large for a buffer
(a map browser's lists and pictures): headers (NULL, or lines each ending
in \r\n) added to the request; the answer's status into *status; for a 2xx
answer, size_proc told the body's length (0 when the answer does not say;
NULL for none), then the body passed to body_proc as it comes (0 from it
stops the transfer: CONSOLE_HTTPS_ERROR_STOPPED). timeout_ms is the
handshake's, then the most to wait for each piece. It holds the one-request
lock while it runs, so the other requests wait for it: keep it to answers of
a few hundred KB, and fetch large files some other way (by a hash got over
HTTPS). The calling thread needs CONSOLE_HTTPS_STACK_SIZE +
CONSOLE_HTTPS_STREAM_BUFFER_SIZE of stack. The host is one of the hosts above */
typedef void (*console_https_size_proc)(unsigned long size, void *context);
typedef int (*console_https_body_proc)(const char *data, unsigned long size, void *context);
int console_https_get_stream(const char *host, const char *path, const char *headers, int *status,
	console_https_size_proc size_proc, console_https_body_proc body_proc, void *context, unsigned long timeout_ms);
/* the same, with the answer's status line and headers (size bytes, to the
empty line) handed to header_proc first, whatever the status: an ETag, a
redirect's Location, a 206's Content-Range. An answer that is not 2xx ends
there, as above */
typedef void (*console_https_header_proc)(const char *headers, unsigned long size, void *context);
int console_https_get_stream_headers(const char *host, const char *path, const char *headers, int *status,
	console_https_header_proc header_proc, console_https_size_proc size_proc, console_https_body_proc body_proc,
	void *context, unsigned long timeout_ms);
/* an HTTP/1.x response, size bytes (no terminator needed): its status, and
its body (pointing into data) as Content-Length says, else to the end; 1, or
0 if it is not whole */
int console_https_parse_response(const char *data, unsigned long size, int *status, const char **body,
	unsigned long *body_size);

#ifdef CONSOLE_HTTPS_TESTS
/* (the host test's: its own hosts' pins and roots in place of the real
ones, and the most of the arena the last request used) */
struct console_https_trust;
void console_https_trust_for_tests(const struct console_https_trust *trust, int count);
unsigned long console_https_arena_peak(void);
#endif

#ifdef __cplusplus
}
#endif

#endif
