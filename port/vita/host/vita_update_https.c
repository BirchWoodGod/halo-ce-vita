/*
VITA_UPDATE_HTTPS.C

The updater's requests over HTTPS (vita_update_core.h's fetch): the consoles'
client (the game's port/console/https/console_https.c: Mbed TLS, the
certificate checked by its chain to the pinned roots) asked for GitHub's API
and its release files, redirects followed between GitHub's own hosts.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vita_host.h"
#include "vita_update_core.h"
#include "vita_update_http.h"

#ifdef VITA_GAME_LIST

#include "console_https.h"

#define HTTPS_TIMEOUT 20000
#define REDIRECTS 4

struct https_answer
{
	const struct vita_update_request *request;
	struct vita_update_reply *reply;
	struct vita_update_headers headers;
	int pass;
};

static void answer_headers(const char *text, unsigned long size, void *context)
{
	struct https_answer *answer = context;

	vita_update_http_headers(text, size, &answer->headers, answer->reply);
	/* (a body is passed on from a 200 to a request for the whole, and from
	a 206 that starts where the request asked) */
	answer->pass = answer->request->body && ((answer->headers.status == 200 && !answer->request->offset) ||
		(answer->headers.status == 206 && answer->request->offset &&
		answer->headers.range_start == (long long)answer->request->offset));
}

static int answer_body(const char *data, unsigned long size, void *context)
{
	struct https_answer *answer = context;

	/* (a body not asked for, the whole file when a part was: none of it is
	read) */
	if (!answer->pass)
		return 0;
	return answer->request->body(answer->request->context, (const unsigned char *)data, size);
}

/* https://host/path into its parts */
static int url_parts(const char *url, char *host, int host_size, const char **path)
{
	const char *start, *end;
	int length;

	if (strncmp(url, "https://", 8))
		return 0;
	start = url + 8;
	end = strchr(start, '/');
	length = end ? (int)(end - start) : 0;
	if (length <= 0 || length >= host_size || memchr(start, ':', (size_t)length))
		return 0;
	memcpy(host, start, (size_t)length);
	host[length] = 0;
	*path = end;
	return !strchr(end, ' ') && !strchr(end, '\r') && !strchr(end, '\n');
}

int vita_update_https_fetch(const struct vita_update_request *request, struct vita_update_reply *reply)
{
	struct https_answer answer;
	char url[VITA_UPDATE_URL_SIZE], host[128], extra[400], line[200];
	const char *path;
	int hop, status, result;

	if (strlen(request->url) >= sizeof(url) || !vita_update_http_request_headers(request, extra, sizeof(extra)))
		return 0;
	strcat(extra, "Accept: application/vnd.github+json, */*\r\n");
	strcpy(url, request->url);
	for (hop = 0; hop <= REDIRECTS; hop++)
	{
		if (!url_parts(url, host, sizeof(host), &path))
			return 0;
		memset(&answer, 0, sizeof(answer));
		answer.request = request;
		answer.reply = reply;
		status = 0;
		result = console_https_get_stream_headers(host, path, extra, &status, answer_headers, NULL, answer_body, &answer,
			HTTPS_TIMEOUT);
		if (result == CONSOLE_HTTPS_ERROR_STOPPED && !answer.pass && answer.headers.status == 200)
			return 1;
		if (result != CONSOLE_HTTPS_OK)
		{
			snprintf(line, sizeof(line), "update: no answer from %s (%s)", host, console_https_error_string(result));
			vita_host_log(line);
			return 0;
		}
		if (status != 301 && status != 302 && status != 303 && status != 307 && status != 308)
			return answer.headers.status != 206 || answer.pass;
		if (strlen(answer.headers.location) >= sizeof(url) || strncmp(answer.headers.location, "https://", 8))
			return 0;
		strcpy(url, answer.headers.location);
	}
	return 0;
}

#else

int vita_update_https_fetch(const struct vita_update_request *request, struct vita_update_reply *reply)
{
	(void)request;
	(void)reply;
	vita_host_log("update: this build has no HTTPS");
	return 0;
}

#endif
