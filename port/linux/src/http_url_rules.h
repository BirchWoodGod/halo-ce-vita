/*
HTTP_URL_RULES.H

Which addresses the game's HTTP requests (posix_browser.c and its users)
may send a secret to: a token or key goes only to an https:// server, or
to a plain http:// one on this computer (127.0.0.1, localhost or [::1],
for tests), the host compared exactly, so that no other host whose name
merely starts the same way gets it. And which redirects a download follows:
one that started on https:// stays on https://. And which are on this
computer (allowed with internet play off).

Header only, so that every build that has the requests has it.
*/

#ifndef HTTP_URL_RULES_H
#define HTTP_URL_RULES_H

#include <string.h>

/* whether text starts with prefix, ASCII letters in any case */
static inline int http_url_starts_with(const char *text, const char *prefix)
{
	for (; *prefix; text++, prefix++)
	{
		char a = *text, b = *prefix;

		if (a >= 'A' && a <= 'Z')
			a = (char)(a - 'A' + 'a');
		if (b >= 'A' && b <= 'Z')
			b = (char)(b - 'A' + 'a');
		if (a != b)
			return 0;
	}
	return 1;
}

/* whether url is https:// (with a host), or http:// to this computer: the
host exactly 127.0.0.1, localhost or [::1], then nothing, a path, or a
port of digits and then nothing or a path */
static inline int http_url_safe_for_secret(const char *url)
{
	static const char *const local_hosts[] = { "http://127.0.0.1", "http://localhost", "http://[::1]" };
	size_t index;

	if (!url)
		return 0;
	if (http_url_starts_with(url, "https://"))
		return url[8] && url[8] != '/' && url[8] != ':';
	for (index = 0; index < sizeof(local_hosts) / sizeof(local_hosts[0]); index++)
	{
		size_t length = strlen(local_hosts[index]);
		const char *rest = url + length;

		if (!http_url_starts_with(url, local_hosts[index]))
			continue;
		if (*rest == ':')
		{
			const char *digits = ++rest;

			while (*rest >= '0' && *rest <= '9')
				rest++;
			if (rest == digits || rest - digits > 5)
				return 0;
		}
		return !*rest || *rest == '/';
	}
	return 0;
}

/* whether url's host is this computer: http:// or https://, then exactly
127.0.0.1, localhost or [::1], then nothing, a port or a path (what a
test's own server is reached at, which internet play off still allows) */
static inline int http_url_on_this_computer(const char *url)
{
	static const char *const local_hosts[] = { "127.0.0.1", "localhost", "[::1]" };
	size_t index;

	if (!url)
		return 0;
	if (http_url_starts_with(url, "https://"))
		url += 8;
	else if (http_url_starts_with(url, "http://"))
		url += 7;
	else
		return 0;
	for (index = 0; index < sizeof(local_hosts) / sizeof(local_hosts[0]); index++)
	{
		size_t length = strlen(local_hosts[index]);

		if (http_url_starts_with(url, local_hosts[index]) &&
			(!url[length] || url[length] == ':' || url[length] == '/'))
		{
			return 1;
		}
	}
	return 0;
}

/* whether a download at from may follow a redirect to location: a path on
the same server (it keeps from's scheme), or an absolute address, which
must be https:// when from is */
static inline int http_url_redirect_allowed(const char *from, const char *location)
{
	if (!from || !location || !location[0])
		return 0;
	if (location[0] == '/')
		return 1;
	if (http_url_starts_with(from, "https://"))
		return http_url_starts_with(location, "https://");
	return http_url_starts_with(location, "https://") || http_url_starts_with(location, "http://");
}

#endif
