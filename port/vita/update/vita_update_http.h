/*
VITA_UPDATE_HTTP.H

The updater's requests (vita_update_core.h's fetch) as plain HTTP over a
port's sockets (vita_update_http.c): the tests' local feed is asked this way,
on the Vita and on a PC. A release's build asks over HTTPS instead
(host/vita_update.c), and reads an answer's headers with
vita_update_http_headers too.
*/

#ifndef VITA_UPDATE_HTTP_H
#define VITA_UPDATE_HTTP_H

#include "vita_update_core.h"

struct vita_update_sockets
{
	/* a TCP connection to host (a name or an IPv4 address), NULL if none */
	void *(*connect)(const char *host, int port, unsigned long timeout_ms);
	/* all size bytes sent: 1 */
	int (*send)(void *socket, const void *data, int size);
	/* how many bytes came (at least 1), 0 when the server closed, -1 for
	an error or none in timeout_ms */
	int (*receive)(void *socket, void *buffer, int size, unsigned long timeout_ms);
	void (*close)(void *socket);
	const char *user_agent;
};

/* what an answer's headers say */
struct vita_update_headers
{
	int status;
	/* Content-Length, -1 without one */
	long long length;
	int chunked;
	/* the first byte of a 206's Content-Range, -1 without one */
	long long range_start;
	char location[VITA_UPDATE_URL_SIZE];
};

/* an answer's status line and headers (size bytes, to the empty line) read
into headers and reply; 0 if they are not an answer's */
int vita_update_http_headers(const char *text, unsigned long size, struct vita_update_headers *headers,
	struct vita_update_reply *reply);

/* the headers a request adds (If-None-Match, Range) into text, each line
ended with \r\n; 0 if they do not fit */
int vita_update_http_request_headers(const struct vita_update_request *request, char *text, int size);

/* one request of an http:// address, redirects followed (to http://
addresses, four at most): 1 when a whole answer came. For a request with an
offset the body is passed on only from a 206 that starts there */
int vita_update_http_fetch(const struct vita_update_sockets *sockets, const struct vita_update_request *request,
	struct vita_update_reply *reply);

#endif
