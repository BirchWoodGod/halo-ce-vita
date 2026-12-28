/*
VITA_UPDATE_HTTP.C

Plain HTTP for the updater's tests, and the reading of an answer's headers
(vita_update_http.h).
*/

#include "vita_update_http.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HEADERS_MAXIMUM 4096
#define CONNECT_TIMEOUT 8000
#define IDLE_TIMEOUT 15000
#define REDIRECTS 4

static int header_is(const char *line, unsigned long length, const char *name, const char **value)
{
	unsigned long index, name_length = (unsigned long)strlen(name);

	if (length <= name_length || line[name_length] != ':')
		return 0;
	for (index = 0; index < name_length; index++)
	{
		char c = line[index];

		if (c >= 'A' && c <= 'Z')
			c = (char)(c - 'A' + 'a');
		if (c != name[index])
			return 0;
	}
	index = name_length + 1;
	while (index < length && (line[index] == ' ' || line[index] == '\t'))
		index++;
	*value = line + index;
	return 1;
}

static void value_copy(char *out, int size, const char *value, const char *end)
{
	int length = (int)(end - value);

	while (length > 0 && (value[length - 1] == ' ' || value[length - 1] == '\r'))
		length--;
	if (length >= size)
		length = 0;
	memcpy(out, value, (size_t)length);
	out[length] = 0;
}

int vita_update_http_headers(const char *text, unsigned long size, struct vita_update_headers *headers,
	struct vita_update_reply *reply)
{
	const char *line = text, *end = text + size, *value;
	char number[32];
	int digit;

	memset(headers, 0, sizeof(*headers));
	headers->length = -1;
	headers->range_start = -1;
	reply->status = 0;
	reply->etag[0] = 0;
	reply->retry_after = 0;
	reply->limit_reset = 0;
	reply->limit_remaining = -1;
	if (size < 12 || memcmp(text, "HTTP/1.", 7) || text[8] != ' ')
		return 0;
	for (digit = 9; digit < 12; digit++)
	{
		if (text[digit] < '0' || text[digit] > '9')
			return 0;
		headers->status = headers->status * 10 + (text[digit] - '0');
	}
	reply->status = headers->status;
	while (line < end)
	{
		const char *next = memchr(line, '\n', (size_t)(end - line));
		unsigned long length = (unsigned long)((next ? next : end) - line);

		if (header_is(line, length, "etag", &value))
			value_copy(reply->etag, sizeof(reply->etag), value, line + length);
		else if (header_is(line, length, "location", &value))
			value_copy(headers->location, sizeof(headers->location), value, line + length);
		else if (header_is(line, length, "content-length", &value))
		{
			value_copy(number, sizeof(number), value, line + length);
			headers->length = strtoll(number, NULL, 10);
		}
		else if (header_is(line, length, "retry-after", &value))
		{
			value_copy(number, sizeof(number), value, line + length);
			reply->retry_after = strtol(number, NULL, 10);
		}
		else if (header_is(line, length, "x-ratelimit-reset", &value))
		{
			value_copy(number, sizeof(number), value, line + length);
			reply->limit_reset = strtoll(number, NULL, 10);
		}
		else if (header_is(line, length, "x-ratelimit-remaining", &value))
		{
			value_copy(number, sizeof(number), value, line + length);
			reply->limit_remaining = strtol(number, NULL, 10);
		}
		else if (header_is(line, length, "transfer-encoding", &value))
		{
			value_copy(number, sizeof(number), value, line + length);
			headers->chunked = strstr(number, "chunked") != NULL;
		}
		else if (header_is(line, length, "content-range", &value))
		{
			/* bytes <first>-<last>/<size> */
			value_copy(number, sizeof(number), value, line + length);
			if (!strncmp(number, "bytes ", 6) && number[6] >= '0' && number[6] <= '9')
				headers->range_start = strtoll(number + 6, NULL, 10);
		}
		if (!next)
			break;
		line = next + 1;
	}
	return 1;
}

int vita_update_http_request_headers(const struct vita_update_request *request, char *text, int size)
{
	int length = 0;

	text[0] = 0;
	if (request->etag && request->etag[0])
	{
		if (strchr(request->etag, '\r') || strchr(request->etag, '\n'))
			return 0;
		length += snprintf(text + length, (size_t)(size - length), "If-None-Match: %s\r\n", request->etag);
	}
	if (length < size && request->offset)
		length += snprintf(text + length, (size_t)(size - length), "Range: bytes=%llu-\r\n", request->offset);
	return length < size;
}

/* http://host[:port]/path into its parts */
static int url_parts(const char *url, char *host, int host_size, int *port, const char **path)
{
	const char *start, *end, *colon;
	int length;

	if (strncmp(url, "http://", 7))
		return 0;
	start = url + 7;
	end = strchr(start, '/');
	if (!end)
		return 0;
	colon = memchr(start, ':', (size_t)(end - start));
	length = (int)((colon ? colon : end) - start);
	if (length <= 0 || length >= host_size)
		return 0;
	memcpy(host, start, (size_t)length);
	host[length] = 0;
	*port = colon ? atoi(colon + 1) : 80;
	*path = end;
	return *port > 0 && *port < 65536 && !strchr(end, ' ') && !strchr(end, '\r') && !strchr(end, '\n');
}

/* the body after the headers: have bytes of it are in buffer already.
1 when it came whole */
static int body_read(const struct vita_update_sockets *sockets, void *socket, const struct vita_update_request *request,
	const struct vita_update_headers *headers, int pass, char *buffer, int buffer_size, int have)
{
	long long left = headers->chunked ? 0 : headers->length;
	/* (chunked: 0 a size line, 1 a chunk's bytes, 2 the line end after
	them, 3 the trailer) */
	int state = 0, at_line = 0;
	char size_line[20];

	for (;;)
	{
		int at = 0;

		while (at < have)
		{
			int take = have - at;

			if (!headers->chunked)
			{
				if (left >= 0 && take > left)
					take = (int)left;
				if (take && pass && !request->body(request->context, (const unsigned char *)buffer + at, (unsigned long)take))
					return 0;
				if (left >= 0)
					left -= take;
				at = have;
			}
			else if (state == 1)
			{
				if (take > left)
					take = (int)left;
				if (pass && !request->body(request->context, (const unsigned char *)buffer + at, (unsigned long)take))
					return 0;
				left -= take;
				at += take;
				if (!left)
					state = 2;
			}
			else
			{
				char c = buffer[at++];

				if (c != '\n')
				{
					if (state == 0 && c != '\r' && at_line < (int)sizeof(size_line) - 1)
						size_line[at_line++] = c;
					continue;
				}
				if (state == 0)
				{
					size_line[at_line] = 0;
					at_line = 0;
					left = strtoll(size_line, NULL, 16);
					if (left < 0)
						return 0;
					state = left ? 1 : 3;
				}
				else if (state == 2)
					state = 0;
				else
					return 1;
			}
		}
		if (!headers->chunked && left == 0)
			return 1;
		have = sockets->receive(socket, buffer, buffer_size, IDLE_TIMEOUT);
		if (have == 0)
			/* (closed: the whole body only when no length was given) */
			return !headers->chunked && left < 0;
		if (have < 0)
			return 0;
	}
}

static int fetch_once(const struct vita_update_sockets *sockets, const char *url, const struct vita_update_request *request,
	struct vita_update_reply *reply, struct vita_update_headers *headers)
{
	static char buffer[HEADERS_MAXIMUM];
	char host[128], extra[400];
	const char *path;
	void *socket;
	int port, length, have = 0, end = 0, pass, result;

	if (!url_parts(url, host, sizeof(host), &port, &path) ||
		!vita_update_http_request_headers(request, extra, sizeof(extra)))
	{
		return 0;
	}
	length = snprintf(buffer, sizeof(buffer),
		"GET %s HTTP/1.1\r\nHost: %s:%d\r\nUser-Agent: %s\r\nAccept: application/vnd.github+json, */*\r\n"
		"Accept-Encoding: identity\r\n%sConnection: close\r\n\r\n",
		path, host, port, sockets->user_agent ? sockets->user_agent : "Warthog-Vita", extra);
	if (length <= 0 || length >= (int)sizeof(buffer))
		return 0;
	socket = sockets->connect(host, port, CONNECT_TIMEOUT);
	if (!socket)
		return 0;
	if (!sockets->send(socket, buffer, length))
	{
		sockets->close(socket);
		return 0;
	}
	while (!end)
	{
		int count, index;

		if (have >= (int)sizeof(buffer))
			break;
		count = sockets->receive(socket, buffer + have, (int)sizeof(buffer) - have, IDLE_TIMEOUT);
		if (count <= 0)
			break;
		have += count;
		for (index = 3; index < have; index++)
		{
			if (!memcmp(buffer + index - 3, "\r\n\r\n", 4))
			{
				end = index + 1;
				break;
			}
		}
	}
	if (!end || !vita_update_http_headers(buffer, (unsigned long)end, headers, reply))
	{
		sockets->close(socket);
		return 0;
	}
	/* (a body is passed on from a 200 to a request for the whole, and from a
	206 that starts where the request asked) */
	pass = request->body && ((headers->status == 200 && !request->offset) ||
		(headers->status == 206 && request->offset && headers->range_start == (long long)request->offset));
	if (headers->status == 206 && !pass)
	{
		sockets->close(socket);
		return 0;
	}
	if (headers->status == 304 || headers->status == 204 || (headers->status >= 300 && headers->status < 400))
		result = 1;
	else
	{
		memmove(buffer, buffer + end, (size_t)(have - end));
		result = body_read(sockets, socket, request, headers, pass, buffer, sizeof(buffer), have - end);
	}
	sockets->close(socket);
	return result;
}

int vita_update_http_fetch(const struct vita_update_sockets *sockets, const struct vita_update_request *request,
	struct vita_update_reply *reply)
{
	struct vita_update_headers headers;
	char url[VITA_UPDATE_URL_SIZE];
	int hop;

	if (strlen(request->url) >= sizeof(url))
		return 0;
	strcpy(url, request->url);
	for (hop = 0; hop <= REDIRECTS; hop++)
	{
		if (!fetch_once(sockets, url, request, reply, &headers))
			return 0;
		if (headers.status != 301 && headers.status != 302 && headers.status != 303 && headers.status != 307 &&
			headers.status != 308)
		{
			return 1;
		}
		if (strncmp(headers.location, "http://", 7))
			return 0;
		strcpy(url, headers.location);
	}
	return 0;
}
