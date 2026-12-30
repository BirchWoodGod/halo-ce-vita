/*
CONTROL_TEST.C

Tests of the dedicated server's command lines (port/common/server/host/command_line.c)
and its control API's requests, credentials, limits and log
(server/platform/control_protocol.c), and its web admin page's sessions,
checks, headers and files (server/platform/control_web.c, with the page's
files as tools/embed_webui.py embeds them), Delta Control's roles, accounts
and link (control_roles.c, control_accounts.c, control_link_protocol.c),
and the server's playlists, game types and settings as text
(port/common/server/host/server_config.c): well-formed input, malformed,
oversized and cut-short input, and a few thousand random requests (built
with AddressSanitizer and UndefinedBehaviorSanitizer where the compiler has
them). Built and run by tools/test_server_control.py; exits nonzero on a
failure.
*/

#include "../../port/linux/host/command_line.h"
#include "../../port/linux/host/server_config.h"
#include "../../port/linux/src/server_names.h"
#include "../platform/control_protocol.h"
#include "../platform/control_web.h"
#include "../platform/control_roles.h"
#include "../platform/control_accounts.h"
#include "../platform/control_link_protocol.h"

#include "monocypher.h"
#include "monocypher-ed25519.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
static int checks;

#define CHECK(condition) \
	do \
	{ \
		checks++; \
		if (!(condition)) \
		{ \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

/* a small xorshift, so a failure's input can be found again */
static unsigned long long random_state = 0x9e3779b97f4a7c15ULL;

static unsigned int random_next(void)
{
	random_state ^= random_state << 13;
	random_state ^= random_state >> 7;
	random_state ^= random_state << 17;
	return (unsigned int)(random_state >> 11);
}

/* ---------- command lines */

static void test_command_line(void)
{
	struct command_line line;
	char error[96];
	char long_line[400];
	long value;

	CHECK(command_line_parse("sv_kick 3", &line, error, sizeof(error)));
	CHECK(line.count == 2 && !strcmp(line.words[0], "sv_kick") && !strcmp(line.words[1], "3"));
	CHECK(command_line_parse("  sv_ban\t\"Master Chief\"  2h ", &line, error, sizeof(error)));
	CHECK(line.count == 3 && !strcmp(line.words[1], "Master Chief") && !strcmp(line.words[2], "2h"));
	CHECK(command_line_parse("sv_name \"a \\\"q\\\" \\\\b\"", &line, error, sizeof(error)));
	CHECK(line.count == 2 && !strcmp(line.words[1], "a \"q\" \\b"));
	CHECK(command_line_parse("", &line, error, sizeof(error)) && line.count == 0);
	CHECK(command_line_parse("   ", &line, error, sizeof(error)) && line.count == 0);
	CHECK(command_line_parse("# a comment", &line, error, sizeof(error)) && line.count == 0);
	CHECK(command_line_parse(NULL, &line, error, sizeof(error)) && line.count == 0);
	CHECK(command_line_parse("\"\"", &line, error, sizeof(error)) && line.count == 1 && !line.words[0][0]);
	/* refused */
	CHECK(!command_line_parse("sv_kick \"open", &line, error, sizeof(error)) && line.count == 0 && error[0]);
	CHECK(!command_line_parse("sv_kick a\"b", &line, error, sizeof(error)));
	CHECK(!command_line_parse("sv_kick \"a\"b", &line, error, sizeof(error)));
	CHECK(!command_line_parse("sv_kick \x01", &line, error, sizeof(error)));
	CHECK(!command_line_parse("sv_kick \xc3\xa9", &line, error, sizeof(error)));
	CHECK(!command_line_parse("sv_kick x\ny", &line, error, sizeof(error)));
	CHECK(!command_line_parse("a b c d e f g h i", &line, error, sizeof(error)));
	CHECK(command_line_parse("a b c d e f g h", &line, error, sizeof(error)) && line.count == 8);
	memset(long_line, 'x', sizeof(long_line));
	long_line[COMMAND_LINE_MAXIMUM_LENGTH] = 0;
	CHECK(!command_line_parse(long_line, &line, error, sizeof(error)));
	long_line[COMMAND_LINE_MAXIMUM_LENGTH - 1] = 0;
	/* (one word longer than a word may be) */
	CHECK(!command_line_parse(long_line, &line, error, sizeof(error)));
	long_line[COMMAND_LINE_WORD_SIZE - 1] = 0;
	CHECK(command_line_parse(long_line, &line, error, sizeof(error)) && line.count == 1);
	long_line[COMMAND_LINE_WORD_SIZE - 1] = 'x';
	long_line[COMMAND_LINE_WORD_SIZE] = 0;
	CHECK(!command_line_parse(long_line, &line, error, sizeof(error)));
	/* a reason: one word in quotes, or the rest of the line */
	CHECK(command_line_parse("sv_warn 1 \"Please keep it friendly. This is a test warning from the server.\"", &line,
		error, sizeof(error)));
	CHECK(line.count == 3 && !strcmp(line.words[2], "Please keep it friendly. This is a test warning from the server."));
	CHECK(command_line_parse("sv_warn 1 Please keep it friendly. This is a test warning from the server.  ", &line,
		error, sizeof(error)));
	CHECK(line.count == 3 && !strcmp(line.words[2], "Please keep it friendly. This is a test warning from the server."));
	CHECK(command_line_parse("sv_kick \"Master Chief\" stop saying \"gg ez\"", &line, error, sizeof(error)));
	CHECK(line.count == 3 && !strcmp(line.words[1], "Master Chief") && !strcmp(line.words[2], "stop saying \"gg ez\""));
	CHECK(command_line_parse("sv_ban 2 1d12h camping the base, again and again", &line, error, sizeof(error)));
	CHECK(line.count == 4 && !strcmp(line.words[2], "1d12h") && !strcmp(line.words[3], "camping the base, again and again"));
	CHECK(command_line_parse("sv_ban 2 2h", &line, error, sizeof(error)) && line.count == 3);
	CHECK(command_line_parse("sv_kick 2", &line, error, sizeof(error)) && line.count == 2);
	CHECK(!command_line_parse("sv_warn 1 \"in quotes\" and not", &line, error, sizeof(error)) && error[0]);
	CHECK(!command_line_parse("sv_warn 1 \"open", &line, error, sizeof(error)));
	/* (127 characters, quoted or not; 128 too many) */
	memcpy(long_line, "sv_warn 1 ", 10);
	memset(long_line + 10, 'r', COMMAND_LINE_REASON_SIZE - 1);
	long_line[10 + COMMAND_LINE_REASON_SIZE - 1] = 0;
	CHECK(command_line_parse(long_line, &line, error, sizeof(error)) && line.count == 3 &&
		(int)strlen(line.words[2]) == COMMAND_LINE_REASON_SIZE - 1);
	long_line[10 + COMMAND_LINE_REASON_SIZE - 1] = 'r';
	long_line[10 + COMMAND_LINE_REASON_SIZE] = 0;
	CHECK(!command_line_parse(long_line, &line, error, sizeof(error)));
	long_line[10] = '"';
	long_line[10 + COMMAND_LINE_REASON_SIZE] = '"';
	long_line[10 + COMMAND_LINE_REASON_SIZE + 1] = 0;
	CHECK(command_line_parse(long_line, &line, error, sizeof(error)) && line.count == 3 &&
		(int)strlen(line.words[2]) == COMMAND_LINE_REASON_SIZE - 1);
	long_line[10 + COMMAND_LINE_REASON_SIZE] = 'r';
	long_line[10 + COMMAND_LINE_REASON_SIZE + 1] = '"';
	long_line[10 + COMMAND_LINE_REASON_SIZE + 2] = 0;
	CHECK(!command_line_parse(long_line, &line, error, sizeof(error)));
	/* (other commands' words are no longer than before) */
	memcpy(long_line, "sv_map ", 7);
	memset(long_line + 7, 'm', COMMAND_LINE_WORD_SIZE);
	long_line[7 + COMMAND_LINE_WORD_SIZE] = 0;
	CHECK(!command_line_parse(long_line, &line, error, sizeof(error)));
	/* (a tiny error buffer is not overrun) */
	CHECK(!command_line_parse("\"", &line, error, 1) && error[0] == 0);

	CHECK(command_line_integer("12", 1, 128, &value) && value == 12);
	CHECK(command_line_integer("-5", -10, 10, &value) && value == -5);
	CHECK(!command_line_integer("0", 1, 128, &value));
	CHECK(!command_line_integer("129", 1, 128, &value));
	CHECK(!command_line_integer("12a", 1, 128, &value));
	CHECK(!command_line_integer("", 1, 128, &value));
	CHECK(!command_line_integer("-", -1, 1, &value));
	CHECK(!command_line_integer("+3", 1, 128, &value));
	CHECK(!command_line_integer("9999999999999999999", 1, 128, &value));

	CHECK(command_line_duration("30", &value) && value == 30 * 60);
	CHECK(command_line_duration("90s", &value) && value == 90);
	CHECK(command_line_duration("2h", &value) && value == 7200);
	CHECK(command_line_duration("1d12h", &value) && value == 36 * 3600);
	CHECK(command_line_duration("1w", &value) && value == 7 * 86400);
	CHECK(command_line_duration("forever", &value) && value == 0);
	CHECK(command_line_duration("3H", &value) && value == 3 * 3600);
	CHECK(!command_line_duration("", &value));
	CHECK(!command_line_duration("0", &value));
	CHECK(!command_line_duration("0m", &value));
	CHECK(!command_line_duration("h", &value));
	CHECK(!command_line_duration("1d12", &value));
	CHECK(!command_line_duration("2y", &value));
	CHECK(!command_line_duration("-2h", &value));
	CHECK(!command_line_duration("999999999w", &value));
	CHECK(!command_line_duration("600w", &value));
	CHECK(command_line_duration("520w", &value));
	CHECK(!command_line_duration("520w520w", &value));
	{
		char text[32];

		command_line_duration_text(0, text, sizeof(text));
		CHECK(!strcmp(text, "forever"));
		command_line_duration_text(2 * 86400 + 3 * 3600 + 5, text, sizeof(text));
		CHECK(!strcmp(text, "2d 3h"));
		command_line_duration_text(45 * 60, text, sizeof(text));
		CHECK(!strcmp(text, "45m"));
		command_line_duration_text(2 * 86400 + 3 * 3600, text, 3);
		CHECK(strlen(text) <= 2);
	}

	CHECK(command_line_name_match("Milenko", "milenko") == 2);
	CHECK(command_line_name_match("Milenko", "MIL") == 1);
	CHECK(command_line_name_match("Milenko", "Milenkos") == 0);
	CHECK(command_line_name_match("Milenko", "") == 0);
	CHECK(command_line_name_match("Milenko", "x") == 0);

	CHECK(command_line_map_name_valid("bloodgulch"));
	CHECK(command_line_map_name_valid("timberland@ce"));
	CHECK(command_line_map_name_valid("phoenix3_15@md"));
	CHECK(command_line_map_name_valid("a-b.c"));
	/* (an MCC map's level name: mcc_maps\<map> or mcc_maps\<package>\<map>) */
	CHECK(command_line_map_name_valid("mcc_maps\\1234567\\gephyrophobia"));
	CHECK(command_line_map_name_valid("MCC_maps\\my pack\\b30_evolved"));
	CHECK(command_line_map_name_valid("mcc_maps\\gephyrophobia"));
	CHECK(!command_line_map_name_valid("mcc_maps\\"));
	CHECK(!command_line_map_name_valid("mcc_maps\\a\\b\\c"));
	CHECK(!command_line_map_name_valid("mcc_maps\\..\\x"));
	CHECK(!command_line_map_name_valid("mcc_maps\\a\\\\b"));
	CHECK(!command_line_map_name_valid("mcc_maps\\a/b"));
	CHECK(!command_line_map_name_valid(""));
	CHECK(!command_line_map_name_valid("@ce"));
	CHECK(!command_line_map_name_valid("../ui"));
	CHECK(!command_line_map_name_valid("..@ce"));
	CHECK(!command_line_map_name_valid("levels\\test\\x"));
	CHECK(!command_line_map_name_valid("a/b"));
	CHECK(command_line_map_name_valid("wizard@cex"));
	CHECK(command_line_map_name_valid("a@xx"));
	CHECK(!command_line_map_name_valid("a@de"));
	CHECK(!command_line_map_name_valid("a@toolongid"));
	CHECK(!command_line_map_name_valid("a@"));
	CHECK(!command_line_map_name_valid("@cex"));
	CHECK(!command_line_map_name_valid("a@c-x"));
	CHECK(!command_line_map_name_valid("a@b@cex"));
	/* (every name Halo PC takes: control_test's are HaloNet's) */
	CHECK(command_line_map_name_valid("a b"));
	CHECK(command_line_map_name_valid("bigassv2,104@ce"));
	CHECK(command_line_map_name_valid("skedar v2@ce"));
	CHECK(command_line_map_name_valid("[h3]_sandtrap@ce"));
	CHECK(command_line_map_name_valid("h3 foundry@ce"));
	CHECK(command_line_map_name_valid("a'b&c!#$%^~{}=+;@ce"));
	CHECK(!command_line_map_name_valid(" a@ce"));
	CHECK(!command_line_map_name_valid("a @ce"));
	CHECK(!command_line_map_name_valid("a:b@ce"));
	CHECK(!command_line_map_name_valid("a\"b@ce"));
	CHECK(!command_line_map_name_valid("a|b"));
	CHECK(!command_line_map_name_valid("a*b"));
	CHECK(!command_line_map_name_valid("a\tb"));
	CHECK(!command_line_map_name_valid(".."));
	CHECK(!command_line_map_name_valid("con@ce"));
	CHECK(!command_line_map_name_valid("com1"));
	CHECK(command_line_map_name_valid("console@ce"));

	CHECK(command_line_server_name_valid("[D] Slayer"));
	CHECK(command_line_server_name_valid("123456789012345"));
	CHECK(!command_line_server_name_valid("1234567890123456"));
	CHECK(!command_line_server_name_valid(""));
	CHECK(!command_line_server_name_valid("   "));
	CHECK(!command_line_server_name_valid("a\tb"));

	{
		char buffer[16];
		struct command_output output;

		command_output_begin(&output, buffer, sizeof(buffer));
		command_output_printf(&output, "%s", "0123456789");
		CHECK(!output.truncated && output.length == 10);
		command_output_printf(&output, "%s", "abcdefghij");
		CHECK(output.truncated && output.length == 15 && strlen(buffer) == 15);
		command_output_begin(&output, buffer, sizeof(buffer));
		command_output_json_string(&output, "a\"\\\n\x80");
		CHECK(!strncmp(buffer, "\"a\\\"\\\\\\u000a", 12));
		CHECK(output.truncated);
	}
}

/* every command line random bytes make is parsed or refused, never overrun */
static void fuzz_command_line(int rounds)
{
	int round;

	for (round = 0; round < rounds; round++)
	{
		char text[300];
		struct command_line line;
		char error[64];
		int length = (int)(random_next() % (sizeof(text) - 1));
		int index;
		long value;

		for (index = 0; index < length; index++)
		{
			unsigned int pick = random_next() % 8;

			text[index] = pick == 0 ? '"' : pick == 1 ? ' ' : pick == 2 ? '\\' : (char)(random_next() % 256);
			if (!text[index])
				text[index] = 'z';
		}
		text[length] = 0;
		if (command_line_parse(text, &line, error, sizeof(error)))
		{
			CHECK(line.count >= 0 && line.count <= COMMAND_LINE_MAXIMUM_WORDS);
			for (index = 0; index < line.count; index++)
				CHECK(strlen(line.words[index]) < COMMAND_LINE_WORD_SIZE);
		}
		command_line_duration(text, &value);
		command_line_integer(text, -100, 100, &value);
		command_line_map_name_valid(text);
	}
}

/* ---------- requests */

static int parse(const char *text, struct control_request *request, int *status)
{
	const char *reason;

	return control_parse_request(text, strlen(text), request, status, &reason);
}

static void test_requests(void)
{
	struct control_request request;
	int status;
	char big[CONTROL_MAXIMUM_HEAD + 64];
	const char *reason;
	char command[CONTROL_MAXIMUM_COMMAND];
	uint64_t since;

	CHECK(parse("GET /v1/status HTTP/1.1\r\nHost: x\r\nAuthorization: Bearer abc_123\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_DONE);
	CHECK(request.method == CONTROL_METHOD_GET && !strcmp(request.path, "/v1/status") && !request.query[0]);
	CHECK(request.authorization == CONTROL_AUTHORIZATION_BEARER && !strcmp(request.token, "abc_123"));
	CHECK(parse("GET /v1/log?since=42 HTTP/1.0\r\n\r\n", &request, &status) == CONTROL_PARSE_DONE);
	CHECK(!strcmp(request.path, "/v1/log") && !strcmp(request.query, "since=42"));
	CHECK(parse("GET /v1/status HTTP/1.1\r\nhost: x\r\nauthorization: bearer t0k3n==\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_DONE && request.authorization == CONTROL_AUTHORIZATION_BEARER);
	CHECK(parse("POST /v1/command HTTP/1.1\r\nHost: x\r\nContent-Type: application/json; charset=UTF-8\r\n"
		"Content-Length: 24\r\n\r\n{\"command\": \"sv_status\"}", &request, &status) == CONTROL_PARSE_DONE);
	CHECK(request.method == CONTROL_METHOD_POST && request.json_body && request.content_length == 24 &&
		!memcmp(request.body, "{\"command\"", 10));
	/* cut short: more needed */
	CHECK(parse("GET /v1/status HTTP/1.1\r\nHost: x\r\n", &request, &status) == CONTROL_PARSE_INCOMPLETE);
	CHECK(parse("GET /v1/sta", &request, &status) == CONTROL_PARSE_INCOMPLETE);
	CHECK(parse("", &request, &status) == CONTROL_PARSE_INCOMPLETE);
	CHECK(parse("POST /v1/command HTTP/1.1\r\nHost: x\r\nContent-Length: 25\r\n\r\n{\"comm", &request, &status) ==
		CONTROL_PARSE_INCOMPLETE);
	/* refused */
	CHECK(parse("GET /v1/status HTTP/1.1\r\n\r\n", &request, &status) == CONTROL_PARSE_ERROR && status == 400);
	CHECK(parse("GET /v1/status HTTP/1.1\nHost: x\n\n", &request, &status) == CONTROL_PARSE_ERROR && status == 400);
	CHECK(parse("GET /v1/status HTTP/1.1\r\nHost: x\rY: z\r\n\r\n", &request, &status) == CONTROL_PARSE_ERROR);
	CHECK(parse("DELETE /v1/status HTTP/1.1\r\nHost: x\r\n\r\n", &request, &status) == CONTROL_PARSE_ERROR &&
		status == 405);
	CHECK(parse("get /v1/status HTTP/1.1\r\nHost: x\r\n\r\n", &request, &status) == CONTROL_PARSE_ERROR);
	CHECK(parse("GET  /v1/status HTTP/1.1\r\nHost: x\r\n\r\n", &request, &status) == CONTROL_PARSE_ERROR);
	CHECK(parse("GET v1/status HTTP/1.1\r\nHost: x\r\n\r\n", &request, &status) == CONTROL_PARSE_ERROR);
	CHECK(parse("GET /v1/%73tatus HTTP/1.1\r\nHost: x\r\n\r\n", &request, &status) == CONTROL_PARSE_ERROR);
	CHECK(parse("GET /v1/status#x HTTP/1.1\r\nHost: x\r\n\r\n", &request, &status) == CONTROL_PARSE_ERROR);
	CHECK(parse("GET /v1/status HTTP/2.0\r\nHost: x\r\n\r\n", &request, &status) == CONTROL_PARSE_ERROR &&
		status == 505);
	CHECK(parse("GET /v1/status HTTP/1.1 \r\nHost: x\r\n\r\n", &request, &status) == CONTROL_PARSE_ERROR);
	CHECK(parse("GET /v1/status\r\nHost: x\r\n\r\n", &request, &status) == CONTROL_PARSE_ERROR);
	CHECK(parse("GET /v1/status HTTP/1.1\r\nHost : x\r\n\r\n", &request, &status) == CONTROL_PARSE_ERROR);
	CHECK(parse("GET /v1/status HTTP/1.1\r\nHost: x\r\n folded\r\n\r\n", &request, &status) == CONTROL_PARSE_ERROR);
	CHECK(parse("GET /v1/status HTTP/1.1\r\nHost: x\r\nHost: y\r\n\r\n", &request, &status) == CONTROL_PARSE_ERROR);
	CHECK(parse("GET /v1/status HTTP/1.1\r\nHost: x\r\nX: \x80\r\n\r\n", &request, &status) == CONTROL_PARSE_ERROR);
	{
		/* (a NUL in the head) */
		static const char nul[] = "GET /v1/status HTTP/1.1\r\nHost: x\0\r\n\r\n";

		CHECK(control_parse_request(nul, sizeof(nul) - 1, &request, &status, &reason) == CONTROL_PARSE_ERROR);
	}
	CHECK(parse("GET /v1/status HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_ERROR && status == 501);
	CHECK(parse("POST /v1/command HTTP/1.1\r\nHost: x\r\nExpect: 100-continue\r\nContent-Length: 2\r\n\r\n{}",
		&request, &status) == CONTROL_PARSE_ERROR && status == 417);
	CHECK(parse("POST /v1/command HTTP/1.1\r\nHost: x\r\n\r\n", &request, &status) == CONTROL_PARSE_ERROR &&
		status == 411);
	CHECK(parse("POST /v1/command HTTP/1.1\r\nHost: x\r\nContent-Length: 16385\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_ERROR && status == 413);
	CHECK(parse("POST /v1/command HTTP/1.1\r\nHost: x\r\nContent-Length: 99999999999\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_ERROR && status == 413);
	CHECK(parse("POST /v1/command HTTP/1.1\r\nHost: x\r\nContent-Length: -1\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_ERROR && status == 400);
	CHECK(parse("POST /v1/command HTTP/1.1\r\nHost: x\r\nContent-Length: 1\r\nContent-Length: 1\r\n\r\nx", &request,
		&status) == CONTROL_PARSE_ERROR);
	CHECK(parse("POST /v1/command HTTP/1.1\r\nHost: x\r\nContent-Length: 1\r\n\r\nxy", &request, &status) ==
		CONTROL_PARSE_ERROR);
	CHECK(parse("GET /v1/status HTTP/1.1\r\nHost: x\r\nContent-Length: 1\r\n\r\nx", &request, &status) ==
		CONTROL_PARSE_ERROR);
	CHECK(parse("GET /v1/status HTTP/1.1\r\nHost: x\r\n\r\nGET /v1/status HTTP/1.1\r\n", &request, &status) ==
		CONTROL_PARSE_ERROR);
	/* authorization of other kinds, and tokens too long */
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nAuthorization: Basic YTpi\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_DONE && request.authorization == CONTROL_AUTHORIZATION_OTHER);
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nAuthorization: Bearer  two\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_DONE && request.authorization == CONTROL_AUTHORIZATION_OTHER);
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nAuthorization: Bearer a=b\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_DONE && request.authorization == CONTROL_AUTHORIZATION_OTHER);
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nAuthorization: Bearer\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_DONE && request.authorization == CONTROL_AUTHORIZATION_OTHER);
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nAuthorization: Bearer a\r\nAuthorization: Bearer b\r\n\r\n",
		&request, &status) == CONTROL_PARSE_ERROR);
	{
		char text[512];

		snprintf(text, sizeof(text), "GET / HTTP/1.1\r\nHost: x\r\nAuthorization: Bearer %0200d\r\n\r\n", 7);
		CHECK(parse(text, &request, &status) == CONTROL_PARSE_DONE &&
			request.authorization == CONTROL_AUTHORIZATION_OTHER && !request.token[0]);
	}
	/* too large: the head, the target, the headers */
	memset(big, 'a', sizeof(big));
	memcpy(big, "GET /", 5);
	big[sizeof(big) - 1] = 0;
	CHECK(parse(big, &request, &status) == CONTROL_PARSE_ERROR && status == 431);
	{
		char text[1024];

		snprintf(text, sizeof(text), "GET /%0300d HTTP/1.1\r\nHost: x\r\n\r\n", 1);
		CHECK(parse(text, &request, &status) == CONTROL_PARSE_ERROR && status == 414);
	}
	{
		char text[4096] = "GET / HTTP/1.1\r\nHost: x\r\n";
		int index;

		for (index = 0; index < CONTROL_MAXIMUM_HEADERS; index++)
			strcat(text, "X-A: b\r\n");
		strcat(text, "\r\n");
		CHECK(parse(text, &request, &status) == CONTROL_PARSE_ERROR && status == 431);
	}
	/* content types */
	CHECK(parse("POST /v1/command HTTP/1.1\r\nHost: x\r\nContent-Type: text/plain\r\nContent-Length: 0\r\n\r\n",
		&request, &status) == CONTROL_PARSE_DONE && !request.json_body);
	CHECK(parse("POST /v1/command HTTP/1.1\r\nHost: x\r\nContent-Type: application/jsonx\r\nContent-Length: 0\r\n"
		"\r\n", &request, &status) == CONTROL_PARSE_DONE && !request.json_body);
	CHECK(parse("POST /v1/command HTTP/1.1\r\nHost: x\r\nContent-Type: application/json;charset=latin1\r\n"
		"Content-Length: 0\r\n\r\n", &request, &status) == CONTROL_PARSE_DONE && !request.json_body);

	/* bodies */
	CHECK(control_parse_command_body("{\"command\": \"sv_kick 3\"}", 24, command, sizeof(command), &reason));
	CHECK(!strcmp(command, "sv_kick 3"));
	{
		static const char body[] = " {\n\"command\":\"sv_name \\\"x\\\" \\u0041\\/\"} \n";

		CHECK(control_parse_command_body(body, sizeof(body) - 1, command, sizeof(command), &reason) &&
			!strcmp(command, "sv_name \"x\" A/"));
	}
#define BODY_REFUSED(text) CHECK(!control_parse_command_body(text, strlen(text), command, sizeof(command), &reason))
	BODY_REFUSED("");
	BODY_REFUSED("{}");
	BODY_REFUSED("[]");
	BODY_REFUSED("{\"command\": 3}");
	BODY_REFUSED("{\"command\": \"a\", \"x\": \"b\"}");
	BODY_REFUSED("{\"x\": \"b\"}");
	BODY_REFUSED("{\"command\": \"a\"");
	BODY_REFUSED("{\"command\": \"a}");
	BODY_REFUSED("{\"command\": \"a\"} x");
	BODY_REFUSED("{\"command\": \"a\\nb\"}");
	BODY_REFUSED("{\"command\": \"a\\u0000b\"}");
	BODY_REFUSED("{\"command\": \"a\\u00e9\"}");
	BODY_REFUSED("{\"command\": \"\xc3\xa9\"}");
	BODY_REFUSED("{\"command\": \"a\x01\"}");
	BODY_REFUSED("{\"command\": \"a\\u12\"}");
	BODY_REFUSED("{\"command\": \"a\\q\"}");
	BODY_REFUSED("{\"command\" \"a\"}");
	BODY_REFUSED("{\"command\": \"a\"}{}");
	{
		char text[600] = "{\"command\": \"";

		memset(text + 13, 'x', 300);
		strcpy(text + 313, "\"}");
		BODY_REFUSED(text);
	}
	{
		/* (a NUL inside the body) */
		static const char nul[] = "{\"command\": \"a\0b\"}";

		CHECK(!control_parse_command_body(nul, sizeof(nul) - 1, command, sizeof(command), &reason));
	}

	CHECK(control_parse_log_query("", &since) && since == 0);
	CHECK(control_parse_log_query("since=17", &since) && since == 17);
	CHECK(!control_parse_log_query("since=", &since));
	CHECK(!control_parse_log_query("since=-1", &since));
	CHECK(!control_parse_log_query("since=1&x=2", &since));
	CHECK(!control_parse_log_query("until=1", &since));
	CHECK(!control_parse_log_query("since=9999999999999999999999", &since));

	{
		char out[64];

		CHECK(control_json_string("a\"b\\c\nd\x01\x7f\xff", out, sizeof(out)) > 0);
		CHECK(!strcmp(out, "\"a\\\"b\\\\c\\nd\\u0001\\u007f?\""));
		CHECK(control_json_string("abcdef", out, 7) < 0);
		CHECK(control_json_string("abcde", out, 8) == 7);
	}
}

/* random requests: parsed, waited on or refused, never overrun; then a
real request with random bytes changed, and cut at every length */
static void fuzz_requests(int rounds)
{
	static const char *const pieces[] = {
		"GET ", "POST ", "/v1/status", "/v1/command", "?since=", " HTTP/1.1", " HTTP/1.0", "\r\n", "\r\n\r\n",
		"Host: x", "Content-Length: ", "12", "Authorization: Bearer ", "chce_00", "Content-Type: application/json",
		"Transfer-Encoding: chunked", ": ", " ", "\t", "\n", "\r", "{\"command\": \"sv_status\"}", "\"", "\\u0041",
		"\x00", "\xff", "%", "#", "/v1/login", "/v1/session", "/v1/logout", "/", "/index.html", "/../", "Cookie: ",
		"chce_session=", "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef", "; ", "X-CSRF-Token: ",
		"Origin: http://x", "Origin: null", "Sec-Fetch-Site: cross-site", "X-Forwarded-Proto: https",
		"X-Forwarded-Host: y", "Forwarded: for=1;proto=https", "X-Background: 1", "{\"token\": \"chce_\"}",
	};
	static const char good[] = "POST /v1/command HTTP/1.1\r\nHost: x\r\nAuthorization: Bearer chce_ab\r\n"
		"Content-Type: application/json\r\nContent-Length: 24\r\n\r\n{\"command\": \"sv_kick 3\"}";
	int round;

	for (round = 0; round < rounds; round++)
	{
		size_t size = 1 + random_next() % (CONTROL_MAXIMUM_HEAD + CONTROL_MAXIMUM_BODY + 64);
		/* (heap, sized exactly: AddressSanitizer catches a read past it) */
		char *data = malloc(size);
		size_t length = 0;
		struct control_request request;
		int status;
		const char *reason;
		int result;
		char command[CONTROL_MAXIMUM_COMMAND];

		while (length < size)
		{
			if (random_next() % 4)
			{
				const char *piece = pieces[random_next() % (sizeof(pieces) / sizeof(pieces[0]))];
				size_t piece_length = piece[0] ? strlen(piece) : 1;

				if (piece_length > size - length)
					piece_length = size - length;
				memcpy(data + length, piece, piece_length);
				length += piece_length;
			}
			else
				data[length++] = (char)(random_next() % 256);
			if (!(random_next() % 64))
				break;
		}
		result = control_parse_request(data, length, &request, &status, &reason);
		CHECK(result == CONTROL_PARSE_INCOMPLETE || result == CONTROL_PARSE_DONE || result == CONTROL_PARSE_ERROR);
		if (result == CONTROL_PARSE_ERROR)
			CHECK(status >= 400 && status < 600 && reason && reason[0]);
		if (result == CONTROL_PARSE_DONE)
		{
			CHECK(request.path[0] == '/' && strlen(request.path) < CONTROL_MAXIMUM_TARGET);
			CHECK(strlen(request.token) < CONTROL_MAXIMUM_TOKEN);
			CHECK(!request.session[0] || control_session_text_valid(request.session));
			CHECK(!request.csrf[0] || control_session_text_valid(request.csrf));
			CHECK(strlen(request.host) < sizeof(request.host) && strlen(request.origin) < sizeof(request.origin));
			CHECK(strlen(request.forwarded_host) < sizeof(request.forwarded_host));
			/* (a file is one of the page's, by its whole path, or none) */
			{
				const struct control_web_asset *asset = control_web_find_asset(request.path);

				CHECK(!asset || !strcmp(asset->path, request.path) || !strcmp(request.path, "/"));
				CHECK(!asset || (!strstr(request.path, "..") && !strstr(request.path, "//")));
			}
			if (request.body)
			{
				char token[CONTROL_MAXIMUM_TOKEN];

				control_parse_login_body(request.body, request.content_length, token, sizeof(token), &reason);
				CHECK(request.body + request.content_length == data + length);
				if (control_parse_command_body(request.body, request.content_length, command, sizeof(command),
					&reason))
				{
					size_t index;

					for (index = 0; command[index]; index++)
						CHECK((command[index] >= 0x20 && command[index] < 0x7f) || command[index] == '\t');
				}
			}
		}
		free(data);

		/* a good request with a few bytes changed, cut short */
		{
			size_t good_length = sizeof(good) - 1;
			size_t cut = random_next() % (good_length + 1);
			char *copy = malloc(cut ? cut : 1);
			int changes = (int)(random_next() % 4);

			memcpy(copy, good, cut);
			while (cut && changes--)
				copy[random_next() % cut] = (char)(random_next() % 256);
			result = control_parse_request(copy, cut, &request, &status, &reason);
			/* (its body parses or not, and breaks nothing) */
			if (cut == good_length && changes < 0 && result == CONTROL_PARSE_DONE)
				control_parse_command_body(request.body, request.content_length, command, sizeof(command), &reason);
			free(copy);
		}
		/* random command bodies */
		{
			size_t body_length = random_next() % 400;
			char *body = malloc(body_length ? body_length : 1);
			size_t index;

			for (index = 0; index < body_length; index++)
				body[index] = (random_next() % 3) ? "{}\":\\ u0aZcommand"[random_next() % 17] : (char)random_next();
			control_parse_command_body(body, body_length, command, sizeof(command), &reason);
			free(body);
		}
	}
	/* the good request whole, at every length: never done early */
	{
		size_t cut;
		size_t good_length = sizeof(good) - 1;

		for (cut = 0; cut < good_length; cut++)
		{
			char *copy = malloc(cut ? cut : 1);
			struct control_request request;
			int status;
			const char *reason;

			memcpy(copy, good, cut);
			CHECK(control_parse_request(copy, cut, &request, &status, &reason) == CONTROL_PARSE_INCOMPLETE);
			free(copy);
		}
	}
}

/* ---------- credentials and limits */

static void test_credentials(void)
{
	uint8_t bytes[CONTROL_TOKEN_BYTES];
	uint8_t id[CONTROL_ID_LENGTH / 2] = { 0x1a, 0x2b, 0x3c, 0x4d };
	uint8_t salt[CONTROL_SALT_BYTES];
	char token[CONTROL_TOKEN_LENGTH + 1];
	char other[CONTROL_TOKEN_LENGTH + 1];
	char line[CONTROL_CREDENTIAL_LINE];
	struct control_credential credential, parsed;
	int index;

	for (index = 0; index < CONTROL_TOKEN_BYTES; index++)
		bytes[index] = (uint8_t)(index * 7 + 1);
	for (index = 0; index < CONTROL_SALT_BYTES; index++)
		salt[index] = (uint8_t)(255 - index);
	control_token_text(bytes, token);
	CHECK(strlen(token) == CONTROL_TOKEN_LENGTH && !strncmp(token, "chce_", 5));
	CHECK(control_token_valid(token));
	bytes[0] ^= 1;
	control_token_text(bytes, other);
	CHECK(control_token_valid(other) && strcmp(token, other));
	CHECK(!control_token_valid("chce_"));
	CHECK(!control_token_valid(""));
	{
		char upper[CONTROL_TOKEN_LENGTH + 1];

		strcpy(upper, token);
		upper[10] = upper[10] >= 'a' ? (char)(upper[10] - 32) : 'A';
		CHECK(!control_token_valid(upper));
		strcpy(upper, token);
		upper[0] = 'x';
		CHECK(!control_token_valid(upper));
	}

	/* (a small cost: the test's, not the server's) */
	CHECK(control_credential_make(token, "admin", id, salt, 64, 1, &credential));
	CHECK(!strcmp(credential.id, "1a2b3c4d"));
	CHECK(control_credential_check(&credential, token) == 1);
	CHECK(control_credential_check(&credential, other) == 0);
	CHECK(control_credential_check(&credential, "") == 0);
	control_credential_line(&credential, line);
	CHECK(!strncmp(line, "v1 argon2id admin 1a2b3c4d 64 1 ", 32));
	CHECK(control_credential_parse(line, &parsed));
	CHECK(!memcmp(&parsed, &credential, sizeof(parsed)));
	CHECK(control_credential_check(&parsed, token) == 1);
	{
		char text[CONTROL_CREDENTIAL_LINE + 8];

		snprintf(text, sizeof(text), "%s\n", line);
		CHECK(control_credential_parse(text, &parsed));
		snprintf(text, sizeof(text), "%s x", line);
		CHECK(!control_credential_parse(text, &parsed));
		snprintf(text, sizeof(text), "%s", line);
		text[strlen(text) - 1] = 0;
		CHECK(!control_credential_parse(text, &parsed));
		CHECK(!control_credential_parse("v1 argon2id admin 1a2b3c4d 64 1", &parsed));
		CHECK(!control_credential_parse("v2 argon2id admin 1a2b3c4d 64 1 00 00", &parsed));
		CHECK(!control_credential_parse("", &parsed));
		/* (costs out of bounds: a tampered file cannot make every check take
		gigabytes) */
		snprintf(text, sizeof(text), "%s", line);
		memcpy(text + 27, "0", 1);
		CHECK(!control_credential_parse(text, &parsed));
		snprintf(text, sizeof(text), "v1 argon2id admin 1a2b3c4d 999999999 1 %s", line + 32);
		CHECK(!control_credential_parse(text, &parsed));
		snprintf(text, sizeof(text), "v1 argon2id admin 1a2b3c4d 64 0 %s", line + 32);
		CHECK(!control_credential_parse(text, &parsed));
		snprintf(text, sizeof(text), "v1 argon2id ad\"min 1a2b3c4d 64 1 %s", line + 32);
		CHECK(!control_credential_parse(text, &parsed));
		snprintf(text, sizeof(text), "v1  argon2id admin 1a2b3c4d 64 1 %s", line + 32);
		CHECK(!control_credential_parse(text, &parsed));
	}
	/* random lines: refused or parsed, never overrun */
	for (index = 0; index < 2000; index++)
	{
		char text[300];
		int length = (int)(random_next() % 299);
		int position;

		snprintf(text, sizeof(text), "%s", line);
		for (position = 0; position < 1 + (int)(random_next() % 3); position++)
			text[random_next() % (unsigned int)strlen(line)] = (char)(random_next() % 256);
		if (random_next() % 2)
			text[length < (int)strlen(text) ? length : (int)strlen(text)] = 0;
		control_credential_parse(text, &parsed);
	}
}

static void test_limiter(void)
{
	struct control_limiter limiter;
	uint8_t one[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 192, 0, 2, 1 };
	uint8_t two[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 192, 0, 2, 2 };
	int64_t retry;
	int index;
	int taken = 0;

	control_limiter_initialize(&limiter);
	CHECK(control_limiter_allowed(&limiter, one, 1000, &retry));
	for (index = 0; index < CONTROL_LIMITER_FAILURES - 1; index++)
		control_limiter_failed(&limiter, one, 1000);
	CHECK(control_limiter_allowed(&limiter, one, 1000, &retry));
	control_limiter_failed(&limiter, one, 1001);
	CHECK(!control_limiter_allowed(&limiter, one, 1001, &retry) && retry == CONTROL_LIMITER_BLOCK_SECONDS);
	/* (another address is not) */
	CHECK(control_limiter_allowed(&limiter, two, 1001, &retry));
	/* (a right token does not lift a block early) */
	control_limiter_succeeded(&limiter, one);
	CHECK(!control_limiter_allowed(&limiter, one, 1100, &retry));
	CHECK(control_limiter_allowed(&limiter, one, 1001 + CONTROL_LIMITER_BLOCK_SECONDS, &retry));
	/* failures spread out past the window do not block */
	for (index = 0; index < 20; index++)
		control_limiter_failed(&limiter, two, 5000 + index * (CONTROL_LIMITER_WINDOW_SECONDS / 2));
	CHECK(control_limiter_allowed(&limiter, two, 5000 + 20 * (CONTROL_LIMITER_WINDOW_SECONDS / 2), &retry));
	/* the checks for everyone: a burst, then so many a minute */
	for (index = 0; index < 100; index++)
		taken += control_limiter_take_check(&limiter, 9000);
	CHECK(taken == CONTROL_LIMITER_CHECK_BURST);
	CHECK(!control_limiter_take_check(&limiter, 9000));
	CHECK(control_limiter_take_check(&limiter, 9002));
	taken = 0;
	for (index = 0; index < 100; index++)
		taken += control_limiter_take_check(&limiter, 9062);
	CHECK(taken == CONTROL_LIMITER_CHECK_BURST);
	/* the reserve: an address with wrong tries lately leaves the last few
	checks to the others */
	control_limiter_initialize(&limiter);
	control_limiter_failed(&limiter, one, 20000);
	taken = 0;
	for (index = 0; index < 100; index++)
		taken += control_limiter_take_check_from(&limiter, one, 20000);
	CHECK(taken == CONTROL_LIMITER_CHECK_BURST - CONTROL_LIMITER_CHECK_RESERVE);
	taken = 0;
	for (index = 0; index < 100; index++)
		taken += control_limiter_take_check_from(&limiter, two, 20000);
	CHECK(taken == CONTROL_LIMITER_CHECK_RESERVE);
	/* (once its window is over, it is clean again) */
	CHECK(control_limiter_take_check_from(&limiter, one, 20000 + CONTROL_LIMITER_WINDOW_SECONDS));
	/* many addresses: the table is not overrun, and the blocked stay so */
	control_limiter_initialize(&limiter);
	for (index = 0; index < CONTROL_LIMITER_FAILURES; index++)
		control_limiter_failed(&limiter, one, 100);
	for (index = 0; index < 1000; index++)
	{
		uint8_t address[16] = { 0x20, 0x01, 0x0d, 0xb8 };

		address[14] = (uint8_t)(index >> 8);
		address[15] = (uint8_t)index;
		control_limiter_failed(&limiter, address, 150);
	}
	CHECK(!control_limiter_allowed(&limiter, one, 200, &retry));
}

/* ---------- the log */

static void test_log(void)
{
	char out[256];

	control_log_scrub("joined from 8.8.8.8:2302 and 10.0.0.2\r\n", out, sizeof(out));
	CHECK(!strcmp(out, "joined from addr#hidden:2302 and 10.0.0.2"));
	control_log_scrub("127.0.0.1 192.168.1.5 100.64.0.1 172.16.0.1 172.32.0.1", out, sizeof(out));
	CHECK(!strcmp(out, "127.0.0.1 192.168.1.5 100.64.0.1 172.16.0.1 addr#hidden"));
	control_log_scrub("10.04.26 12:34:56  version 01.10.12.2276 v1.2.3.4 1.2.3.4.5", out, sizeof(out));
	CHECK(!strcmp(out, "10.04.26 12:34:56  version 01.10.12.2276 v1.2.3.4 1.2.3.4.5"));
	control_log_scrub("peer [2001:db8::1]:2302 and [::1]:5 and fe80::1 and 2001:db8:0:0:0:0:0:2", out, sizeof(out));
	CHECK(!strcmp(out, "peer [addr#hidden]:2302 and [::1]:5 and fe80::1 and addr#hidden"));
	/* (IPv4-mapped IPv6: hidden whole, unless the IPv4 address is local) */
	control_log_scrub("from [::ffff:8.8.4.4]:2302 ::FFFF:203.0.113.9 ::ffff:192.168.1.5 ::ffff:127.0.0.1", out,
		sizeof(out));
	CHECK(!strcmp(out, "from [addr#hidden]:2302 addr#hidden ::ffff:192.168.1.5 ::ffff:127.0.0.1"));
	control_log_scrub("::8.8.8.8 and 64:ff9b::8.8.8.8 and 2001:db8::1.2", out, sizeof(out));
	CHECK(!strcmp(out, "addr#hidden and addr#hidden and addr#hidden.2"));
	control_log_scrub("fe80::10.0.0.1 12:34:56.789", out, sizeof(out));
	CHECK(!strcmp(out, "fe80::10.0.0.1 12:34:56.789"));
	control_log_scrub("addr#3f2a9c joined; a\x01" "b\xc3\xa9", out, sizeof(out));
	CHECK(!strcmp(out, "addr#3f2a9c joined; a?b??"));
	control_log_scrub("1.2.3.4", out, 5);
	CHECK(strlen(out) == 4);
	control_log_scrub("x", out, 1);
	CHECK(out[0] == 0);
	/* random lines: never overrun, never an address left */
	{
		int round;

		for (round = 0; round < 3000; round++)
		{
			char line[200];
			int length = (int)(random_next() % 199);
			int index;

			for (index = 0; index < length; index++)
				line[index] = "0123456789.:abcdef[] x"[random_next() % 22];
			line[length] = 0;
			control_log_scrub(line, out, 1 + random_next() % sizeof(out));
			CHECK(strlen(out) < sizeof(out));
		}
	}
}

/* ---------- the web page */

static void test_web_requests(void)
{
	struct control_request request;
	int status;
	char token[CONTROL_MAXIMUM_TOKEN];
	const char *reason;
	static const char id[] = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

	/* the session cookie, among others; the CSRF header; the browser's */
	CHECK(parse("GET /v1/status HTTP/1.1\r\nHost: 127.0.0.1:8080\r\nCookie: a=1; chce_session="
		"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef; b=2\r\nX-CSRF-Token: "
		"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\r\nOrigin: http://127.0.0.1:8080\r\n"
		"Sec-Fetch-Site: same-origin\r\nX-Background: 1\r\n\r\n", &request, &status) == CONTROL_PARSE_DONE);
	CHECK(!strcmp(request.session, id) && !strcmp(request.csrf, id));
	CHECK(!strcmp(request.host, "127.0.0.1:8080") && request.has_origin &&
		!strcmp(request.origin, "http://127.0.0.1:8080"));
	CHECK(!request.cross_site && !request.proxied && !request.https && request.background);
	CHECK(request.authorization == CONTROL_AUTHORIZATION_NONE);
	/* a cookie in a header of its own, as a proxy may split them */
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nCookie: a=1\r\nCookie: chce_session="
		"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_DONE && !strcmp(request.session, id));
	/* none if it is there twice (another site's page may plant one), not
	the form, or another cookie's name */
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nCookie: chce_session="
		"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef; chce_session="
		"1123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_DONE && !request.session[0]);
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nCookie: chce_session=0123\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_DONE && !request.session[0]);
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nCookie: chce_session="
		"0123456789ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_DONE && !request.session[0]);
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nCookie: CHCE_SESSION="
		"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef; xchce_session="
		"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_DONE && !request.session[0]);
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nX-CSRF-Token: nope\r\n\r\n", &request, &status) == CONTROL_PARSE_DONE &&
		!request.csrf[0]);
	/* twice is refused */
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nX-CSRF-Token: a\r\nX-CSRF-Token: b\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_ERROR && status == 400);
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nOrigin: http://x\r\norigin: http://x\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_ERROR && status == 400);
	/* a reverse proxy's: HTTPS, its host */
	CHECK(parse("GET / HTTP/1.1\r\nHost: 127.0.0.1:8080\r\nX-Forwarded-Proto: https\r\nX-Forwarded-Host: "
		"admin.example.org, other\r\n\r\n", &request, &status) == CONTROL_PARSE_DONE);
	CHECK(request.proxied && request.https && !strcmp(request.forwarded_host, "admin.example.org"));
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nForwarded: for=192.0.2.1;proto=https;host=a\r\n\r\n", &request,
		&status) == CONTROL_PARSE_DONE && request.proxied && request.https);
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nForwarded: for=192.0.2.1;proto=http, proto=https\r\n\r\n", &request,
		&status) == CONTROL_PARSE_DONE && request.proxied && !request.https);
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nX-Forwarded-For: 192.0.2.1\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_DONE && request.proxied && !request.https);
	CHECK(!strcmp(request.forwarded_for, "192.0.2.1"));
	/* (X-Forwarded-For's last address, the nearest proxy's: an earlier one
	the client may have written itself) */
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nX-Forwarded-For: 10.0.0.1, 203.0.113.7 \r\n\r\n", &request,
		&status) == CONTROL_PARSE_DONE && !strcmp(request.forwarded_for, "203.0.113.7"));
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nX-Forwarded-For: 1.1.1.1\r\nX-Forwarded-For: 2001:db8::5\r\n\r\n",
		&request, &status) == CONTROL_PARSE_DONE && !strcmp(request.forwarded_for, "2001:db8::5"));
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nX-Forwarded-For: 1.1.1.1, unknown\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_DONE && !request.forwarded_for[0]);
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nX-Forwarded-For: 1.1.1.1,\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_DONE && !request.forwarded_for[0]);
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nSec-Fetch-Site: cross-site\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_DONE && request.cross_site);
	CHECK(parse("GET / HTTP/1.1\r\nHost: x\r\nSec-Fetch-Site: none\r\n\r\n", &request, &status) ==
		CONTROL_PARSE_DONE && !request.cross_site);

	/* a login's body */
	CHECK(control_parse_login_body("{\"token\": \"chce_ab\"}", 20, token, sizeof(token), &reason) &&
		!strcmp(token, "chce_ab"));
	CHECK(!control_parse_login_body("{\"command\": \"x\"}", 16, token, sizeof(token), &reason) && !token[0]);
	CHECK(!control_parse_login_body("{\"token\": \"a\", \"b\": 1}", 22, token, sizeof(token), &reason));
	CHECK(!control_parse_login_body("{}", 2, token, sizeof(token), &reason) && !strcmp(reason, "no token"));
	CHECK(!control_parse_login_body("{\"token\": \"\\u0000\"}", 19, token, sizeof(token), &reason));
	CHECK(control_credential_name_valid("admin") && control_credential_name_valid("ops-2.eu"));
	CHECK(!control_credential_name_valid("") && !control_credential_name_valid("a b") &&
		!control_credential_name_valid("a\"b") && !control_credential_name_valid("0123456789012345678901234567890x"));
}

/* whether bytes hold needle */
static int contains(const void *bytes, size_t size, const void *needle, size_t length)
{
	size_t index;

	for (index = 0; index + length <= size; index++)
	{
		if (!memcmp((const char *)bytes + index, needle, length))
			return 1;
	}
	return 0;
}

static void make_secret(uint8_t bytes[CONTROL_WEB_SECRET_BYTES], int seed)
{
	int index;

	for (index = 0; index < CONTROL_WEB_SECRET_BYTES; index++)
		bytes[index] = (uint8_t)(seed * 31 + index * 7);
}

static void test_sessions(void)
{
	static struct control_web_sessions sessions;
	uint8_t key[32] = { 1, 2, 3 };
	uint8_t id[CONTROL_WEB_SECRET_BYTES], csrf[CONTROL_WEB_SECRET_BYTES];
	char text[CONTROL_WEB_SECRET_LENGTH + 1];
	char other[CONTROL_WEB_SECRET_LENGTH + 1];
	char first[CONTROL_WEB_SECRET_LENGTH + 1];
	int index, session;
	struct control_request request;
	const char *reason;

	control_web_sessions_initialize(&sessions, key);
	make_secret(id, 1);
	make_secret(csrf, 2);
	session = control_web_session_create(&sessions, id, csrf, "admin", "e76c2bf3", 1000, text);
	CHECK(session >= 0 && control_session_text_valid(text));
	CHECK(control_session_text_valid(sessions.entries[session].csrf) && strcmp(sessions.entries[session].csrf, text));
	/* (only its hash is kept) */
	CHECK(!contains(&sessions.entries[session], sizeof(sessions.entries[session]), text, CONTROL_WEB_SECRET_LENGTH));
	CHECK(control_web_session_find(&sessions, text, 1001, 0) == session);
	/* another id, a malformed one, an empty one: none */
	snprintf(other, sizeof(other), "%s", text);
	other[0] = other[0] == 'a' ? 'b' : 'a';
	CHECK(control_web_session_find(&sessions, other, 1001, 0) < 0);
	CHECK(control_web_session_find(&sessions, "", 1001, 0) < 0);
	CHECK(control_web_session_find(&sessions, "zz", 1001, 0) < 0);
	/* idle: used just before the limit lives on; polling alone does not
	keep it */
	CHECK(control_web_session_find(&sessions, text, 1001 + CONTROL_WEB_IDLE_SECONDS - 1, 0) == session);
	CHECK(control_web_session_find(&sessions, text, 1001 + 2 * CONTROL_WEB_IDLE_SECONDS - 10, 1) == session);
	CHECK(control_web_session_find(&sessions, text, 1001 + 2 * CONTROL_WEB_IDLE_SECONDS, 1) < 0);
	/* (and once ended, it is forgotten) */
	CHECK(!sessions.entries[session].used);
	CHECK(control_web_session_find(&sessions, text, 1002 + 2 * CONTROL_WEB_IDLE_SECONDS, 0) < 0);
	/* its whole life, however busy */
	session = control_web_session_create(&sessions, id, csrf, "admin", "e76c2bf3", 5000, text);
	for (index = 1; index * 600 < CONTROL_WEB_LIFETIME_SECONDS; index++)
		CHECK(control_web_session_find(&sessions, text, 5000 + index * 600, 0) == session);
	CHECK(control_web_session_find(&sessions, text, 5000 + CONTROL_WEB_LIFETIME_SECONDS, 0) < 0);
	/* logout */
	session = control_web_session_create(&sessions, id, csrf, "admin", "e76c2bf3", 100000, text);
	control_web_session_end(&sessions, session);
	CHECK(control_web_session_find(&sessions, text, 100001, 0) < 0);
	control_web_session_end(&sessions, -1);
	control_web_session_end(&sessions, CONTROL_WEB_SESSIONS);
	/* a credential's sessions all end with it, no one else's */
	control_web_sessions_initialize(&sessions, key);
	make_secret(id, 10);
	control_web_session_create(&sessions, id, csrf, "a", "aaaaaaaa", 100, text);
	make_secret(id, 11);
	control_web_session_create(&sessions, id, csrf, "a", "aaaaaaaa", 100, other);
	make_secret(id, 12);
	control_web_session_create(&sessions, id, csrf, "b", "bbbbbbbb", 100, first);
	CHECK(control_web_sessions_end_credential(&sessions, "aaaaaaaa") == 2);
	CHECK(control_web_session_find(&sessions, text, 101, 0) < 0 && control_web_session_find(&sessions, other, 101, 0) < 0);
	CHECK(control_web_session_find(&sessions, first, 101, 0) >= 0);
	/* full: the least recently used goes */
	control_web_sessions_initialize(&sessions, key);
	for (index = 0; index < CONTROL_WEB_SESSIONS; index++)
	{
		make_secret(id, 100 + index);
		control_web_session_create(&sessions, id, csrf, "a", "aaaaaaaa", 200 + index, index ? text : first);
	}
	CHECK(control_web_session_find(&sessions, first, 300, 0) >= 0);
	make_secret(id, 999);
	control_web_session_create(&sessions, id, csrf, "a", "aaaaaaaa", 301, other);
	CHECK(control_web_session_find(&sessions, first, 302, 0) >= 0);
	CHECK(control_web_session_find(&sessions, other, 302, 0) >= 0);

	/* a change: its CSRF token, its origin, not another site's */
	control_web_sessions_initialize(&sessions, key);
	make_secret(id, 5);
	session = control_web_session_create(&sessions, id, csrf, "admin", "e76c2bf3", 10, text);
	CHECK(parse("POST /v1/command HTTP/1.1\r\nHost: 127.0.0.1:8080\r\nContent-Length: 0\r\n\r\n", &request, &index) ==
		CONTROL_PARSE_DONE);
	CHECK(control_web_check_change(&sessions.entries[session], &request, &reason) == 403 && reason[0]);
	snprintf(request.csrf, sizeof(request.csrf), "%s", sessions.entries[session].csrf);
	CHECK(control_web_check_change(&sessions.entries[session], &request, &reason) == 0);
	request.csrf[5] = request.csrf[5] == 'a' ? 'b' : 'a';
	CHECK(control_web_check_change(&sessions.entries[session], &request, &reason) == 403);
	snprintf(request.csrf, sizeof(request.csrf), "%s", text);
	CHECK(control_web_check_change(&sessions.entries[session], &request, &reason) == 403);
	snprintf(request.csrf, sizeof(request.csrf), "%s", sessions.entries[session].csrf);
	request.has_origin = 1;
	snprintf(request.origin, sizeof(request.origin), "http://127.0.0.1:8080");
	CHECK(control_web_check_change(&sessions.entries[session], &request, &reason) == 0);
	snprintf(request.origin, sizeof(request.origin), "https://127.0.0.1:8080");
	CHECK(control_web_check_change(&sessions.entries[session], &request, &reason) == 0);
	snprintf(request.origin, sizeof(request.origin), "http://evil.example");
	CHECK(control_web_check_change(&sessions.entries[session], &request, &reason) == 403);
	snprintf(request.origin, sizeof(request.origin), "null");
	CHECK(control_web_check_change(&sessions.entries[session], &request, &reason) == 403);
	snprintf(request.origin, sizeof(request.origin), "http://127.0.0.1:8080.evil.example");
	CHECK(control_web_check_change(&sessions.entries[session], &request, &reason) == 403);
	snprintf(request.origin, sizeof(request.origin), "https://admin.example.org");
	snprintf(request.forwarded_host, sizeof(request.forwarded_host), "admin.example.org");
	CHECK(control_web_check_change(&sessions.entries[session], &request, &reason) == 0);
	request.cross_site = 1;
	CHECK(control_web_check_change(&sessions.entries[session], &request, &reason) == 403);
	/* a login: no session, the same origin checks */
	request.cross_site = 0;
	CHECK(control_web_check_change(NULL, &request, &reason) == 0);
	snprintf(request.origin, sizeof(request.origin), "http://evil.example");
	CHECK(control_web_check_change(NULL, &request, &reason) == 403);
	request.host[0] = 0;
	request.forwarded_host[0] = 0;
	snprintf(request.origin, sizeof(request.origin), "http://");
	CHECK(control_web_check_change(NULL, &request, &reason) == 403);
}

static void test_web_headers(void)
{
	char cookie[256];
	const char *headers = control_web_security_headers();
	static const char id[] = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

	control_web_session_cookie(cookie, sizeof(cookie), id, 0);
	CHECK(!strncmp(cookie, "Set-Cookie: chce_session=0123456789abcdef", 41));
	CHECK(strstr(cookie, "; HttpOnly") && strstr(cookie, "; SameSite=Strict") && strstr(cookie, "; Path=/"));
	CHECK(!strstr(cookie, "Secure") && strstr(cookie, "Max-Age=604800"));
	CHECK(!strcmp(cookie + strlen(cookie) - 2, "\r\n"));
	control_web_session_cookie(cookie, sizeof(cookie), id, 1);
	CHECK(strstr(cookie, "; Secure\r\n"));
	control_web_session_cookie(cookie, sizeof(cookie), NULL, 0);
	CHECK(strstr(cookie, "chce_session=;") && strstr(cookie, "Max-Age=0") && strstr(cookie, "HttpOnly"));
	CHECK(strstr(headers, "Content-Security-Policy: default-src 'self'; script-src 'self'; style-src 'self';"));
	CHECK(strstr(headers, "frame-ancestors 'none'") && !strstr(headers, "unsafe"));
	CHECK(strstr(headers, "X-Frame-Options: DENY\r\n") && strstr(headers, "Referrer-Policy: no-referrer\r\n"));
	CHECK(strstr(headers, "Cache-Control: no-store\r\n") && strstr(headers, "X-Content-Type-Options: nosniff\r\n"));
}

/* the names an operator listed (HALO_DEDICATED_CONTROL_HOSTS) */
static void test_hosts(void)
{
	const char *list = "panel.example.org, 203.0.113.9:8443 ,[2001:db8::1]";

	CHECK(control_host_allowed("panel.example.org", list, 0));
	CHECK(control_host_allowed("PANEL.example.org:443", list, 0));
	CHECK(control_host_allowed("203.0.113.9:8443", list, 0));
	CHECK(!control_host_allowed("203.0.113.9", list, 0));
	CHECK(!control_host_allowed("203.0.113.9:8080", list, 0));
	CHECK(control_host_allowed("[2001:db8::1]:8080", list, 0));
	/* (another site's name, pointed at this machine: DNS rebinding) */
	CHECK(!control_host_allowed("attacker.example:8080", list, 1));
	CHECK(!control_host_allowed("panel.example.org.attacker.example", list, 1));
	CHECK(!control_host_allowed("panel.example.org:", list, 0));
	CHECK(!control_host_allowed("panel.example.org:80a", list, 0));
	CHECK(!control_host_allowed("example.org", list, 0));
	CHECK(!control_host_allowed("", list, 1));
	/* (this machine's own names: an SSH tunnel's) */
	CHECK(control_host_allowed("localhost:8080", list, 1));
	CHECK(control_host_allowed("127.0.0.1:8080", list, 1));
	CHECK(control_host_allowed("[::1]:8080", list, 1));
	CHECK(!control_host_allowed("localhost:8080", list, 0));
	CHECK(!control_host_allowed("localhost.attacker.example", list, 1));
	CHECK(!control_host_allowed("panel.example.org", "", 0));
	CHECK(!control_host_allowed("panel.example.org", NULL, 0));
}

static void test_web_files(void)
{
	static const char *const outside[] = {
		"", "/v1/status", "/index.htm", "/INDEX.HTML", "/index.html/", "//index.html", "/./index.html",
		"/../index.html", "/x/../index.html", "/index.html/..", "/..", "/.", "/app.js.map", "/app", "/server_control.c",
		"/control_credentials.txt", "/bans.txt", "/etc/passwd", "/../../../../etc/passwd", "index.html", "\\index.html",
		"/index.html\\", "/index.html%00",
	};
	const struct control_web_asset *page = control_web_find_asset("/");
	int index;
	int found_js = 0, found_css = 0;

	CHECK(page && !strcmp(page->path, "/index.html") && !strncmp(page->type, "text/html", 9));
	CHECK(control_web_find_asset("/index.html") == page);
	for (index = 0; index < (int)(sizeof(outside) / sizeof(outside[0])); index++)
		CHECK(!control_web_find_asset(outside[index]));
	for (index = 0; index < control_web_asset_count; index++)
	{
		const struct control_web_asset *asset = &control_web_assets[index];

		CHECK(control_web_find_asset(asset->path) == asset && asset->size > 0 && asset->data);
		CHECK(asset->path[0] == '/' && !strchr(asset->path + 1, '/') && !strstr(asset->path, ".."));
		found_js += !strcmp(asset->path, "/app.js") && !strncmp(asset->type, "text/javascript", 15);
		found_css += !strcmp(asset->path, "/app.css") && !strncmp(asset->type, "text/css", 8);
	}
	CHECK(found_js == 1 && found_css == 1);
	/* (the page loads its script and style as files, none inline) */
	{
		char *text = calloc(1, page->size + 1);

		memcpy(text, page->data, page->size);
		CHECK(strstr(text, "<script src=\"/app.js\"") && strstr(text, "href=\"/app.css\""));
		CHECK(!strstr(text, "<style") && !strstr(text, " style=") && !strstr(text, "onclick"));
		free(text);
	}
}

/* ---------- Delta Control's roles (control_roles.c) */

static void test_roles(void)
{
	struct control_moderator moderator;
	struct control_actor_limiter limiter;
	struct control_audit_event event;
	const char *reason = "";
	char line[512];
	uint8_t key[32];
	char text[65];
	int changes = 0;
	int index;
	int64_t retry = 0;

	/* the roles: each holds the one below's permissions, and more */
	CHECK(!control_role_permissions(CONTROL_ROLE_NONE));
	CHECK((control_role_permissions(CONTROL_ROLE_MODERATOR) & (CONTROL_PERMISSION_KICK | CONTROL_PERMISSION_WARN |
		CONTROL_PERMISSION_BAN_TIMED | CONTROL_PERMISSION_VIEW)) == (CONTROL_PERMISSION_KICK | CONTROL_PERMISSION_WARN |
		CONTROL_PERMISSION_BAN_TIMED | CONTROL_PERMISSION_VIEW));
	CHECK(!(control_role_permissions(CONTROL_ROLE_MODERATOR) & (CONTROL_PERMISSION_BAN | CONTROL_PERMISSION_UNBAN |
		CONTROL_PERMISSION_MAP | CONTROL_PERMISSION_SETTINGS | CONTROL_PERMISSION_ROLES | CONTROL_PERMISSION_INVITE)));
	CHECK((control_role_permissions(CONTROL_ROLE_ADMIN) & control_role_permissions(CONTROL_ROLE_MODERATOR)) ==
		control_role_permissions(CONTROL_ROLE_MODERATOR));
	CHECK(control_role_permissions(CONTROL_ROLE_ADMIN) & CONTROL_PERMISSION_UNBAN);
	CHECK(control_role_permissions(CONTROL_ROLE_ADMIN) & CONTROL_PERMISSION_MAP);
	CHECK(!(control_role_permissions(CONTROL_ROLE_ADMIN) & CONTROL_PERMISSION_ROLES));
	CHECK(control_role_permissions(CONTROL_ROLE_OWNER) & CONTROL_PERMISSION_ROLES);
	/* (no role is the console's) */
	for (index = 0; index < CONTROL_ROLE_COUNT; index++)
		CHECK(!(control_role_permissions(index) & CONTROL_PERMISSION_CONSOLE));
	CHECK(control_role_parse("moderator") == CONTROL_ROLE_MODERATOR && control_role_parse("owner") == CONTROL_ROLE_OWNER);
	CHECK(control_role_parse("none") < 0 && control_role_parse("Owner") < 0 && control_role_parse("") < 0);

	/* the commands' permissions */
	CHECK(control_command_permission("sv_status", &changes) == CONTROL_PERMISSION_VIEW && !changes);
	CHECK(control_command_permission("sv_kick 3", &changes) == CONTROL_PERMISSION_KICK && changes);
	CHECK(control_command_permission("sv_warn 3 \"stop that\"", &changes) == CONTROL_PERMISSION_WARN && changes);
	/* (what the server refused of a player: a moderator's to read, changing nothing) */
	CHECK(control_command_permission("sv_evidence", &changes) == CONTROL_PERMISSION_WARN && !changes);
	CHECK(control_command_permission("sv_evidence 3", &changes) == CONTROL_PERMISSION_WARN && !changes);
	CHECK(control_command_permission("sv_ban 3 2h", NULL) == CONTROL_PERMISSION_BAN_TIMED);
	CHECK(control_command_permission("sv_ban 3 7d", NULL) == CONTROL_PERMISSION_BAN_TIMED);
	CHECK(control_command_permission("sv_ban 3 1w", NULL) == CONTROL_PERMISSION_BAN_TIMED);
	CHECK(control_command_permission("sv_ban 3 1d12h \"why\"", NULL) == CONTROL_PERMISSION_BAN_TIMED);
	CHECK(control_command_permission("sv_ban \"Master Chief\" 30 x", NULL) == CONTROL_PERMISSION_BAN_TIMED);
	CHECK(control_command_permission("sv_ban 3 8d", NULL) == CONTROL_PERMISSION_BAN);
	CHECK(control_command_permission("sv_ban 3 7d1s", NULL) == CONTROL_PERMISSION_BAN);
	CHECK(control_command_permission("sv_ban 3", NULL) == CONTROL_PERMISSION_BAN);
	CHECK(control_command_permission("sv_ban 3 forever", NULL) == CONTROL_PERMISSION_BAN);
	CHECK(control_command_permission("sv_ban 3 0", NULL) == CONTROL_PERMISSION_BAN);
	CHECK(control_command_permission("sv_unban 1", NULL) == CONTROL_PERMISSION_UNBAN);
	CHECK(control_command_permission("sv_map bloodgulch ctf", NULL) == CONTROL_PERMISSION_MAP);
	CHECK(control_command_permission("sv_playlist_use x", NULL) == CONTROL_PERMISSION_MAP);
	CHECK(control_command_permission("sv_name", &changes) == CONTROL_PERMISSION_VIEW && !changes);
	CHECK(control_command_permission("sv_name x", &changes) == CONTROL_PERMISSION_SETTINGS && changes);
	CHECK(control_command_permission("sv_maxplayers 8", NULL) == CONTROL_PERMISSION_SETTINGS);
	CHECK(control_command_permission("sv_gametype_set x score_limit 50", NULL) == CONTROL_PERMISSION_SETTINGS);
	CHECK(control_command_permission("sv_mod_add 3 moderator", NULL) == CONTROL_PERMISSION_ROLES);
	CHECK(control_command_permission("sv_mod_list", NULL) == CONTROL_PERMISSION_ROLES);
	CHECK(control_command_permission("sv_link", NULL) == CONTROL_PERMISSION_ROLES);
	CHECK(control_command_permission("sv_admin_add x", NULL) == CONTROL_PERMISSION_CONSOLE);
	CHECK(control_command_permission("sv_account_invite owner", NULL) == CONTROL_PERMISSION_CONSOLE);
	CHECK(control_command_permission("sv_welcome", &changes) == CONTROL_PERMISSION_VIEW && !changes);
	CHECK(control_command_permission("sv_welcome \"hi there\"", &changes) == CONTROL_PERMISSION_SETTINGS && changes);
	CHECK(control_command_permission("sv_welcome off", &changes) == CONTROL_PERMISSION_SETTINGS && changes);
	/* (denied by default: a command the table leaves out is the console's) */
	CHECK(control_command_permission("sv_nothing", &changes) == CONTROL_PERMISSION_CONSOLE && !changes);
	CHECK(control_command_permission("sv_nothing x y", NULL) == CONTROL_PERMISSION_CONSOLE);
	CHECK(!(control_role_permissions(CONTROL_ROLE_OWNER) & CONTROL_PERMISSION_CONSOLE));
	CHECK(!control_command_permission("", NULL) && !control_command_permission("# a comment", NULL));
	CHECK(!control_command_permission("sv_kick \"unclosed", NULL));

	/* keys */
	for (index = 0; index < 32; index++)
		key[index] = (uint8_t)(index * 7 + 1);
	control_key_text(key, text);
	{
		uint8_t back[32];
		char upper[65];
		char short_text[9];

		CHECK(control_key_parse(text, back) && !memcmp(back, key, 32));
		for (index = 0; index < 64; index++)
			upper[index] = (char)(text[index] >= 'a' ? text[index] - 32 : text[index]);
		upper[64] = 0;
		CHECK(control_key_parse(upper, back) && !memcmp(back, key, 32));
		CHECK(!control_key_parse("00", back));
		upper[10] = 'g';
		CHECK(!control_key_parse(upper, back));
		control_key_short(key, short_text);
		CHECK(strlen(short_text) == 8 && !strncmp(short_text, text, 8));
	}
	CHECK(control_display_name_valid("Odb718") && control_display_name_valid("Master Chief"));
	CHECK(!control_display_name_valid("") && !control_display_name_valid("   ") && !control_display_name_valid("a\"b"));
	CHECK(!control_display_name_valid("0123456789012345678901234567890123"));

	/* the moderators file's lines */
	snprintf(line, sizeof(line), "moderator %s Odb718\n", text);
	CHECK(control_moderator_parse(line, &moderator, &reason) == 1 && moderator.role == CONTROL_ROLE_MODERATOR &&
		!memcmp(moderator.key, key, 32) && !strcmp(moderator.name, "Odb718"));
	snprintf(line, sizeof(line), "  admin\t%s   Master Chief  \r\n", text);
	CHECK(control_moderator_parse(line, &moderator, &reason) == 1 && moderator.role == CONTROL_ROLE_ADMIN &&
		!strcmp(moderator.name, "Master Chief"));
	snprintf(line, sizeof(line), "owner %s", text);
	CHECK(control_moderator_parse(line, &moderator, &reason) == 1 && !moderator.name[0]);
	CHECK(control_moderator_parse("# a comment", &moderator, &reason) == 0);
	CHECK(control_moderator_parse("\n", &moderator, &reason) == 0);
	snprintf(line, sizeof(line), "god %s x", text);
	CHECK(control_moderator_parse(line, &moderator, &reason) < 0);
	CHECK(control_moderator_parse("moderator 1234 x", &moderator, &reason) < 0);
	snprintf(line, sizeof(line), "moderator %s a\"b", text);
	CHECK(control_moderator_parse(line, &moderator, &reason) < 0);
	moderator.role = CONTROL_ROLE_OWNER;
	snprintf(moderator.name, sizeof(moderator.name), "Milenko");
	memcpy(moderator.key, key, 32);
	CHECK(control_moderator_line(&moderator, line, sizeof(line)) > 0);
	{
		struct control_moderator back;

		CHECK(control_moderator_parse(line, &back, &reason) == 1 && back.role == CONTROL_ROLE_OWNER &&
			!memcmp(back.key, key, 32) && !strcmp(back.name, "Milenko"));
	}
	/* (a Delta account's line: 32 hex digits, back the same) */
	CHECK(control_moderator_parse("moderator 31ea6b25b20006a252c816cd2077ff5b Zatchbot", &moderator, &reason) == 1 &&
		moderator.account && moderator.key[0] == 0x31 && moderator.key[15] == 0x5b && !moderator.key[16] &&
		!strcmp(moderator.name, "Zatchbot"));
	CHECK(control_moderator_line(&moderator, line, sizeof(line)) > 0 &&
		!strcmp(line, "moderator 31ea6b25b20006a252c816cd2077ff5b Zatchbot"));
	CHECK(control_moderator_parse("moderator 31ea6b25b20006a252c816cd2077ff5 x", &moderator, &reason) < 0);
	CHECK(control_moderator_parse("moderator 31ea6b25b20006a252c816cd2077ffzz x", &moderator, &reason) < 0);
	moderator.account = 0;
	moderator.role = CONTROL_ROLE_NONE;
	CHECK(control_moderator_line(&moderator, line, sizeof(line)) < 0);
	/* (random lines: never more than the line, never a crash) */
	for (index = 0; index < 2000; index++)
	{
		char junk[120];
		int length = (int)(random_next() % (sizeof(junk) - 1));
		int at;

		for (at = 0; at < length; at++)
			junk[at] = (char)(random_next() % 4 ? " moderatoradmin0123456789abcdef\t\n#\"x"[random_next() % 36] :
				(char)(random_next() & 0xFF));
		junk[length] = 0;
		control_moderator_parse(junk, &moderator, &reason);
	}

	/* how often a person acts: a burst, then so many a minute; one person's
	limit is not another's */
	control_actor_limiter_initialize(&limiter);
	for (index = 0; index < CONTROL_ACTOR_BURST; index++)
		CHECK(control_actor_allowed(&limiter, "web alice", 1000, &retry));
	CHECK(!control_actor_allowed(&limiter, "web alice", 1000, &retry) && retry >= 1 && retry <= 3);
	CHECK(control_actor_allowed(&limiter, "web bob", 1000, &retry));
	CHECK(!control_actor_allowed(&limiter, "web alice", 1500, &retry));
	CHECK(control_actor_allowed(&limiter, "web alice", 1000 + 3000, &retry));
	CHECK(!control_actor_allowed(&limiter, "web alice", 1000 + 3000, &retry));
	/* (a minute on, the burst again) */
	for (index = 0; index < CONTROL_ACTOR_BURST; index++)
		CHECK(control_actor_allowed(&limiter, "web alice", 1000 + 3000 + 60000, &retry));
	/* (more people than slots: the least recently seen goes) */
	for (index = 0; index < CONTROL_ACTOR_SLOTS * 2; index++)
	{
		char who[32];

		snprintf(who, sizeof(who), "game p%d", index);
		CHECK(control_actor_allowed(&limiter, who, 200000 + index, &retry));
	}

	/* the audit file's lines: JSON, with what is given, and no control
	characters */
	memset(&event, 0, sizeof(event));
	event.time = 1791168674;
	event.via = "web";
	event.actor = "alice";
	event.role = CONTROL_ROLE_MODERATOR;
	event.action = "sv_kick";
	event.target = "Odb\"718";
	event.reason = "camping\n\\";
	event.ok = 1;
	event.detail = "kicked Odb718\nsecond line";
	CHECK(control_audit_line(&event, line, sizeof(line)) > 0);
	CHECK(!strcmp(line, "{\"time\": 1791168674, \"via\": \"web\", \"actor\": \"alice\", \"role\": \"moderator\", "
		"\"action\": \"sv_kick\", \"target\": \"Odb\\\"718\", \"reason\": \"camping?\\\\\", \"detail\": "
		"\"kicked Odb718\", \"ok\": true}\n"));
	event.target = event.reason = event.detail = NULL;
	event.ok = 0;
	CHECK(control_audit_line(&event, line, sizeof(line)) > 0 && !strstr(line, "target") && strstr(line, "\"ok\": false"));
	CHECK(control_audit_line(&event, line, 20) < 0);
}

/* ---------- Delta Control's accounts (control_accounts.c) */

static void test_accounts(void)
{
	struct control_account account, back;
	struct control_invite invite, invite_back;
	struct control_account_backoff backoff;
	uint8_t id[4] = { 1, 2, 3, 4 };
	uint8_t salt[16] = { 9 };
	uint8_t code_bytes[CONTROL_CODE_BYTES] = { 7 };
	char line[CONTROL_ACCOUNT_LINE];
	char code[CONTROL_CODE_TEXT + 1];
	const char *reason;
	int64_t retry = 0;
	int64_t last = 0;
	int value;
	int index;

	CHECK(control_account_name_valid("alice") && control_account_name_valid("odb718") &&
		control_account_name_valid("a.b-c_d"));
	CHECK(!control_account_name_valid("") && !control_account_name_valid("Alice") && !control_account_name_valid("_a") &&
		!control_account_name_valid("a b") && !control_account_name_valid("0123456789012345678901234567890123"));
	CHECK(control_password_acceptable("correct horse battery", &reason));
	CHECK(!control_password_acceptable("short", &reason));
	CHECK(!control_password_acceptable("aaaaaaaaaaaaaaaa", &reason));
	CHECK(!control_password_acceptable("tab\tinside password", &reason));

	/* an account (a cheap Argon2id cost for the test), its password, its
	line and back */
	CHECK(control_account_make("alice", id, CONTROL_ROLE_ADMIN, "correct horse battery", salt, 8, 1, 1791168674,
		&account));
	CHECK(control_account_check(&account, "correct horse battery") == 1);
	CHECK(control_account_check(&account, "correct horse batterY") == 0);
	account.has_totp = 1;
	for (index = 0; index < CONTROL_TOTP_SECRET_BYTES; index++)
		account.totp_secret[index] = (uint8_t)index;
	account.totp_last_step = 59704;
	account.has_key = 1;
	memset(account.key, 0xAB, sizeof(account.key));
	CHECK(control_account_line(&account, line, sizeof(line)) > 0);
	CHECK(control_account_parse(line, &back) && !strcmp(back.name, "alice") && !strcmp(back.id, "01020304") &&
		back.role == CONTROL_ROLE_ADMIN && back.has_totp && !memcmp(back.totp_secret, account.totp_secret, 20) &&
		back.totp_last_step == 59704 && back.has_key && back.key[5] == 0xAB && back.created == 1791168674 &&
		!memcmp(back.hash, account.hash, 32));
	CHECK(control_account_check(&back, "correct horse battery") == 1 && back.totp_clear);
	/* (the second factor sealed with a key: not in clear in the line, read
	back with the key, and not with another or none; the longest name fits) */
	{
		uint8_t totp_key[CONTROL_TOTP_KEY_BYTES];
		char sealed_line[CONTROL_ACCOUNT_LINE];
		char clear_secret[2 * CONTROL_TOTP_SECRET_BYTES + 1];
		struct control_account longest = account;

		memset(totp_key, 0x5A, sizeof(totp_key));
		control_account_totp_key(totp_key);
		CHECK(control_account_line(&account, sealed_line, sizeof(sealed_line)) > 0);
		control_hex_text(account.totp_secret, CONTROL_TOTP_SECRET_BYTES, clear_secret);
		CHECK(!strstr(sealed_line, clear_secret) && strstr(sealed_line, " s"));
		CHECK(control_account_parse(sealed_line, &back) && back.has_totp && !back.totp_clear &&
			!memcmp(back.totp_secret, account.totp_secret, 20));
		/* (written the same each time) */
		CHECK(control_account_line(&account, line, sizeof(line)) > 0 && !strcmp(line, sealed_line));
		/* (an older line in clear is still read) */
		control_account_totp_key(NULL);
		CHECK(control_account_line(&account, line, sizeof(line)) > 0);
		control_account_totp_key(totp_key);
		CHECK(control_account_parse(line, &back) && back.totp_clear);
		/* (another account's id, another key, or none: not opened) */
		{
			char *id_at = strstr(sealed_line, " 01020304 ");
			char moved[CONTROL_ACCOUNT_LINE];

			snprintf(moved, sizeof(moved), "%s", sealed_line);
			memcpy(moved + (id_at - sealed_line), " 01020305 ", 10);
			CHECK(!control_account_parse(moved, &back));
		}
		totp_key[0] ^= 1;
		control_account_totp_key(totp_key);
		CHECK(!control_account_parse(sealed_line, &back));
		control_account_totp_key(NULL);
		CHECK(!control_account_parse(sealed_line, &back));
		totp_key[0] ^= 1;
		control_account_totp_key(totp_key);
		snprintf(longest.name, sizeof(longest.name), "%s", "abcdefghijklmnopqrstuvwxyz01234");
		longest.created = 999999999999999999LL;
		longest.totp_last_step = 999999999999999999LL;
		CHECK(control_account_line(&longest, sealed_line, sizeof(sealed_line)) > 0 &&
			control_account_parse(sealed_line, &back) && !strcmp(back.name, longest.name));
		control_account_totp_key(NULL);
	}
	/* (a new password: the old one no longer) */
	salt[0] = 10;
	CHECK(control_account_set_password(&back, "another long password", salt, 8, 1));
	CHECK(control_account_check(&back, "correct horse battery") == 0 &&
		control_account_check(&back, "another long password") == 1);
	/* (lines it does not take) */
	CHECK(!control_account_parse("v1 account alice", &back));
	CHECK(!control_account_parse("v2 account alice 01020304 admin 8 1 00 00 - 0 - 0", &back));
	{
		char changed[CONTROL_ACCOUNT_LINE];
		char *role;

		snprintf(changed, sizeof(changed), "%s", line);
		role = strstr(changed, " admin ");
		memcpy(role, " gods  ", 7);
		CHECK(!control_account_parse(changed, &back));
		snprintf(changed, sizeof(changed), "%s  ", line);
		CHECK(!control_account_parse(changed, &back));
	}
	for (index = 0; index < 3000; index++)
	{
		char junk[CONTROL_ACCOUNT_LINE];
		int length = (int)(random_next() % (sizeof(junk) - 1));
		int at;

		snprintf(junk, sizeof(junk), "%s", line);
		for (at = 0; at < 1 + (int)(random_next() % 4); at++)
			junk[random_next() % (strlen(line) ? strlen(line) : 1)] = (char)(random_next() & 0x7F);
		if (index % 3 == 0)
			junk[length % (strlen(line) + 1)] = 0;
		control_account_parse(junk, &back);
	}

	/* invitations: the code's hash kept, not the code */
	control_code_text("inv_", code_bytes, code, sizeof(code));
	CHECK(strlen(code) == CONTROL_CODE_TEXT && control_code_valid("inv_", code) && !control_code_valid("set_", code));
	CHECK(!control_code_valid("inv_", "inv_00") && !control_code_valid("inv_", "inv_zz"));
	memset(&invite, 0, sizeof(invite));
	snprintf(invite.id, sizeof(invite.id), "aabbccdd");
	invite.role = CONTROL_ROLE_MODERATOR;
	control_code_hash(code, invite.code_hash);
	invite.expires = 1791999999;
	snprintf(invite.made_by, sizeof(invite.made_by), "alice");
	CHECK(control_invite_line(&invite, line, sizeof(line)) > 0 && !strstr(line, code + 4));
	CHECK(control_invite_parse(line, &invite_back) && invite_back.role == CONTROL_ROLE_MODERATOR &&
		!memcmp(invite_back.code_hash, invite.code_hash, 32) && invite_back.expires == 1791999999 &&
		!invite_back.account[0] && !strcmp(invite_back.made_by, "alice"));
	snprintf(invite.account, sizeof(invite.account), "bob");
	CHECK(control_invite_line(&invite, line, sizeof(line)) > 0 && control_invite_parse(line, &invite_back) &&
		!strcmp(invite_back.account, "bob"));
	CHECK(control_require_2fa_parse("v1 require_2fa 1", &value) && value == 1);
	CHECK(control_require_2fa_parse("v1 require_2fa 0\n", &value) && value == 0);
	CHECK(!control_require_2fa_parse("v1 require_2fa 2", &value) && !control_require_2fa_parse("v1 require_2fa", &value));

	/* TOTP: RFC 6238's SHA-1 vectors (their last six digits) */
	{
		static const uint8_t secret[20] = { '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '1', '2', '3', '4', '5',
			'6', '7', '8', '9', '0' };
		char result[8];
		char base32[40];
		char uri[256];

		CHECK(control_totp_code(secret, 59 / 30, result) && !strcmp(result, "287082"));
		CHECK(control_totp_code(secret, 1111111109 / 30, result) && !strcmp(result, "081804"));
		CHECK(control_totp_code(secret, 1234567890 / 30, result) && !strcmp(result, "005924"));
		CHECK(control_totp_code(secret, 2000000000 / 30, result) && !strcmp(result, "279037"));
		/* (a step either side; each code once; never an older one) */
		last = 0;
		CHECK(control_totp_check(secret, "081804", 1111111109 + 30, &last) && last == 1111111109 / 30);
		CHECK(!control_totp_check(secret, "081804", 1111111109 + 30, &last));
		CHECK(!control_totp_check(secret, "081804", 1111111109 + 95, &(int64_t){ 0 }));
		last = 0;
		CHECK(!control_totp_check(secret, "08180", 1111111109, &last) && !control_totp_check(secret, "08180a",
			1111111109, &last) && !control_totp_check(secret, "", 1111111109, &last));
		control_base32(secret, 20, base32, sizeof(base32));
		CHECK(!strcmp(base32, "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ"));
		CHECK(control_totp_uri(secret, "ChupathingyCE Server", "alice", uri, sizeof(uri)) > 0 &&
			!strcmp(uri, "otpauth://totp/ChupathingyCE%20Server:alice?secret=GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ&issuer="
			"ChupathingyCE%20Server&algorithm=SHA1&digits=6&period=30"));
	}

	/* one account's backoff: five wrong, a minute locked, doubling to an
	hour; a right one clears it */
	memset(&backoff, 0, sizeof(backoff));
	{
		static const uint8_t here[16] = { 1 };
		static const uint8_t there[16] = { 2 };

		for (index = 0; index < CONTROL_ACCOUNT_FAILURES - 1; index++)
		{
			control_backoff_failed(&backoff, here, 100);
			CHECK(control_backoff_allowed(&backoff, here, 100, &retry));
		}
		control_backoff_failed(&backoff, here, 100);
		CHECK(!control_backoff_allowed(&backoff, here, 100, &retry) && retry == CONTROL_ACCOUNT_LOCK_SECONDS);
		CHECK(control_backoff_locked(&backoff, 100));
		/* (locked for that source alone: the owner elsewhere still logs in) */
		CHECK(control_backoff_allowed(&backoff, there, 100, &retry));
		CHECK(control_backoff_allowed(&backoff, here, 100 + CONTROL_ACCOUNT_LOCK_SECONDS, &retry));
		CHECK(!control_backoff_locked(&backoff, 100 + CONTROL_ACCOUNT_LOCK_SECONDS));
		control_backoff_failed(&backoff, here, 200);
		CHECK(!control_backoff_allowed(&backoff, here, 200, &retry) && retry == 2 * CONTROL_ACCOUNT_LOCK_SECONDS);
		for (index = 0; index < 20; index++)
			control_backoff_failed(&backoff, here, 300);
		CHECK(!control_backoff_allowed(&backoff, here, 300, &retry) && retry == CONTROL_ACCOUNT_LOCK_MAXIMUM);
		control_backoff_succeeded(&backoff, there);
		CHECK(!control_backoff_allowed(&backoff, here, 300, &retry));
		control_backoff_succeeded(&backoff, here);
		CHECK(control_backoff_allowed(&backoff, here, 300, &retry));
		/* failures decay: four, a quiet while, four more: never locked */
		for (index = 0; index < CONTROL_ACCOUNT_FAILURES - 1; index++)
			control_backoff_failed(&backoff, here, 1000);
		for (index = 0; index < CONTROL_ACCOUNT_FAILURES - 1; index++)
			control_backoff_failed(&backoff, here, 1000 + CONTROL_ACCOUNT_DECAY_SECONDS);
		CHECK(control_backoff_allowed(&backoff, here, 1000 + CONTROL_ACCOUNT_DECAY_SECONDS, &retry));
		/* many sources: the table is not overrun, and the locked stay so */
		control_backoff_clear(&backoff);
		for (index = 0; index < CONTROL_ACCOUNT_FAILURES; index++)
			control_backoff_failed(&backoff, here, 5000);
		for (index = 0; index < 500; index++)
		{
			uint8_t source[16] = { 9 };

			source[14] = (uint8_t)(index >> 8);
			source[15] = (uint8_t)index;
			control_backoff_failed(&backoff, source, 5001);
		}
		CHECK(!control_backoff_allowed(&backoff, here, 5002, &retry));
		control_backoff_clear(&backoff);
		CHECK(control_backoff_allowed(&backoff, here, 5002, &retry) && !control_backoff_locked(&backoff, 5002));
	}
}

/* ---------- request bodies of string fields (control_parse_fields) */

static void test_fields(void)
{
	static const char *const names[] = { "user", "password", "text" };
	char user[16], password[32], text[64];
	char *outs[] = { user, password, text };
	const size_t sizes[] = { sizeof(user), sizeof(password), sizeof(text) };
	const char *reason;
	const char *body;

#define FIELDS(text_, multiline) control_parse_fields(text_, strlen(text_), names, outs, sizes, 3, multiline, &reason)
	body = "{\"user\": \"alice\", \"password\": \"a \\\"b\\\" c\"}";
	CHECK(FIELDS(body, 0) && !strcmp(user, "alice") && !strcmp(password, "a \"b\" c") && !text[0]);
	CHECK(FIELDS("{}", 0) && !user[0]);
	CHECK(FIELDS("  { \"text\" : \"x\" }  ", 0) && !strcmp(text, "x"));
	CHECK(!FIELDS("{\"user\": \"a\", \"user\": \"b\"}", 0) && !user[0]);
	CHECK(!FIELDS("{\"other\": \"a\"}", 0));
	CHECK(!FIELDS("{\"user\": 1}", 0));
	CHECK(!FIELDS("{\"user\": \"a\",}", 0));
	CHECK(!FIELDS("{\"user\": \"a\"} x", 0));
	CHECK(!FIELDS("[\"user\"]", 0));
	CHECK(!FIELDS("{\"user\": \"0123456789abcdefg\"}", 0));
	/* (line ends only where a field may have them: a file's text) */
	CHECK(!FIELDS("{\"user\": \"a\\nb\"}", 1u << 2));
	CHECK(FIELDS("{\"text\": \"bloodgulch slayer\\nprisoner ctf\\n\"}", 1u << 2) &&
		!strcmp(text, "bloodgulch slayer\nprisoner ctf\n"));
	CHECK(!FIELDS("{\"text\": \"a\\nb\"}", 0));
	CHECK(!FIELDS("{\"user\": \"\\u0001\"}", 0));
#undef FIELDS
}

/* ---------- the server's files' text (server_config.c) */

static void test_server_config(int rounds)
{
	struct server_playlist playlist, back;
	struct server_gametype gametype;
	struct server_settings settings;
	char error[SERVER_CONFIG_ERROR_SIZE];
	char text[SERVER_PLAYLIST_TEXT_SIZE + 1];
	const char *good = "# a playlist\nbloodgulch slayer\nprisoner team_slayer\n\ntimberland@ce ctf # a Halo PC map\n";
	int index;

	CHECK(server_playlist_parse(good, strlen(good), 1, &playlist, error, sizeof(error)) && playlist.count == 3 &&
		!strcmp(playlist.entries[2].map, "timberland@ce") && !strcmp(playlist.entries[1].game_type, "team_slayer"));
	CHECK(server_playlist_format(&playlist, "big", text, sizeof(text)) > 0);
	CHECK(server_playlist_parse(text, strlen(text), 1, &back, error, sizeof(error)) && back.count == 3 &&
		!memcmp(&back, &playlist, sizeof(back)));
	CHECK(!server_playlist_parse("bloodgulch\n", 11, 1, &playlist, error, sizeof(error)) && strstr(error, "line 1"));
	CHECK(!server_playlist_parse("../x slayer\n", 12, 1, &playlist, error, sizeof(error)));
	CHECK(!server_playlist_parse("a b c\n", 6, 1, &playlist, error, sizeof(error)));
	/* (a map's name with a space in quotes, written back so) */
	{
		const char *quoted = "\"skedar v2@ce\" slayer # HaloNet's\n\"a#b@ce\"\tctf\nbigassv2,104@ce king\n";

		CHECK(server_playlist_parse(quoted, strlen(quoted), 1, &playlist, error, sizeof(error)) && playlist.count == 3 &&
			!strcmp(playlist.entries[0].map, "skedar v2@ce") && !strcmp(playlist.entries[1].map, "a#b@ce") &&
			!strcmp(playlist.entries[1].game_type, "ctf") && !strcmp(playlist.entries[2].map, "bigassv2,104@ce"));
		CHECK(server_playlist_format(&playlist, "quoted", text, sizeof(text)) > 0 && strstr(text, "\"skedar v2@ce\""));
		CHECK(server_playlist_parse(text, strlen(text), 1, &back, error, sizeof(error)) &&
			!memcmp(&back, &playlist, sizeof(back)));
		CHECK(!server_playlist_parse("\"skedar v2@ce slayer\n", 21, 1, &playlist, error, sizeof(error)));
		CHECK(!server_playlist_parse("\"a\"b slayer\n", 12, 1, &playlist, error, sizeof(error)));
		CHECK(server_playlist_parse("\"skedar v2@ce slayer\n", 21, 0, &playlist, error, sizeof(error)) &&
			playlist.count == 0);
	}
	/* (not strict, as a playlist file has always been read: the rest of a
	line left out) */
	CHECK(server_playlist_parse("a b c\n", 6, 0, &playlist, error, sizeof(error)) && playlist.count == 1);
	CHECK(server_config_name_valid("big_maps") && !server_config_name_valid("Big") && !server_config_name_valid("../x"));
	CHECK(server_gametype_parse("base = \"oddball\"\nscore_limit = 50\n", 34, &gametype, error, sizeof(error)));
	CHECK(gametype.set[SERVER_GAMETYPE_SCORE_LIMIT] && gametype.values[SERVER_GAMETYPE_SCORE_LIMIT] == 50);
	CHECK(server_gametype_format(&gametype, "oddball50", text, sizeof(text)) > 0);
	CHECK(server_gametype_parse(text, strlen(text), &gametype, error, sizeof(error)) &&
		gametype.values[SERVER_GAMETYPE_SCORE_LIMIT] == 50);
	CHECK(!server_gametype_parse("score_limit = 50\n", 17, &gametype, error, sizeof(error)));
	CHECK(!server_gametype_parse("base = \"oddball\"\nscore_limit = 100000\n", 38, &gametype, error, sizeof(error)));
	CHECK(!server_gametype_parse("base = \"oddball\"\nnothing = 1\n", 29, &gametype, error, sizeof(error)));
	/* (the starting grenades: a count of 0 to 4, kept as one more, or
	"default"; written back as the number) */
	{
		const char *grenades = "base = \"slayer\"\n[items]\nfrag_grenades = 0\nplasma_grenades = 4\n";

		CHECK(server_gametype_parse(grenades, strlen(grenades), &gametype, error, sizeof(error)) &&
			gametype.set[SERVER_GAMETYPE_FRAG_GRENADES] && gametype.values[SERVER_GAMETYPE_FRAG_GRENADES] == 1 &&
			gametype.values[SERVER_GAMETYPE_PLASMA_GRENADES] == 5);
		CHECK(server_gametype_format(&gametype, "grenades", text, sizeof(text)) > 0 &&
			strstr(text, "frag_grenades = 0\n") && strstr(text, "plasma_grenades = 4\n"));
		grenades = "base = \"slayer\"\n[items]\nfrag_grenades = \"default\"\nplasma_grenades = \"2\"\n";
		CHECK(server_gametype_parse(grenades, strlen(grenades), &gametype, error, sizeof(error)) &&
			gametype.values[SERVER_GAMETYPE_FRAG_GRENADES] == 0 && gametype.values[SERVER_GAMETYPE_PLASMA_GRENADES] == 3);
		grenades = "base = \"slayer\"\n[items]\nfrag_grenades = 5\n";
		CHECK(!server_gametype_parse(grenades, strlen(grenades), &gametype, error, sizeof(error)));
		grenades = "base = \"slayer\"\n[items]\nfrag_grenades = -1\n";
		CHECK(!server_gametype_parse(grenades, strlen(grenades), &gametype, error, sizeof(error)));
	}
	CHECK(server_settings_parse("name = \"Friday\"\nmaximum_players = 16\n", 37, &settings, error, sizeof(error)));
	CHECK(!server_settings_parse("maximum_players = 500\n", 22, &settings, error, sizeof(error)));
	/* random text: never a crash, nor more than the buffers */
	for (index = 0; index < rounds; index++)
	{
		static const char alphabet[] = "abcdefghijklmnopqrstuvwxyz_0123456789@=\"#[].-\n\t \r";
		int length = (int)(random_next() % 600);
		int at;

		for (at = 0; at < length; at++)
			text[at] = random_next() % 8 ? alphabet[random_next() % (sizeof(alphabet) - 1)] : (char)(random_next() & 0xFF);
		text[length] = 0;
		server_playlist_parse(text, (size_t)length, (int)(index & 1), &playlist, error, sizeof(error));
		server_gametype_parse(text, (size_t)length, &gametype, error, sizeof(error));
		server_settings_parse(text, (size_t)length, &settings, error, sizeof(error));
	}
}

/* ---------- game type files, both ways (the game's gametype editor and the
server write them with server_gametype_format, and read them with
server_gametype_parse: port/common/content/game/gametype_files.c) */

/* a game type as an editor makes one: a base, a name of any printable
characters, and settings of its engine's (and every engine's), each a value
its setting takes */
static void random_gametype(struct server_gametype *gametype)
{
	int engine;
	int field;
	int length;
	int index;

	memset(gametype, 0, sizeof(*gametype));
	gametype->values[SERVER_GAMETYPE_BASE] = (int)(random_next() % (unsigned int)server_builtin_count);
	gametype->set[SERVER_GAMETYPE_BASE] = 1;
	engine = server_builtins[gametype->values[SERVER_GAMETYPE_BASE]].engine;
	length = (int)(random_next() % SERVER_GAMETYPE_TITLE_SIZE);
	for (index = 0; index < length; index++)
		gametype->title[index] = (char)(0x20 + random_next() % (0x7F - 0x20));
	gametype->set[SERVER_GAMETYPE_NAME] = length > 0;
	for (field = SERVER_GAMETYPE_SCORE_LIMIT; field < SERVER_GAMETYPE_FIELDS; field++)
	{
		const struct server_gametype_field *description = &server_gametype_fields[field];

		if ((description->engine && description->engine != engine) || random_next() % 3 == 0)
			continue;
		switch (description->kind)
		{
		case SERVER_FIELD_BOOLEAN:
			gametype->values[field] = (int)(random_next() & 1);
			break;
		case SERVER_FIELD_CHOICE:
			gametype->values[field] = description->choices[random_next() % (unsigned int)description->choice_count].value;
			break;
		default:
			gametype->values[field] = description->minimum +
				(int)(random_next() % (unsigned int)(description->maximum - description->minimum + 1));
			break;
		}
		gametype->set[field] = 1;
	}
	/* (capture the flag is played in teams) */
	if (engine == SERVER_ENGINE_CTF && gametype->set[SERVER_GAMETYPE_TEAMS])
		gametype->values[SERVER_GAMETYPE_TEAMS] = 1;
}

static int gametypes_equal(const struct server_gametype *a, const struct server_gametype *b)
{
	int field;

	if (strcmp(a->title, b->title))
		return 0;
	for (field = 0; field < SERVER_GAMETYPE_FIELDS; field++)
	{
		if (!a->set[field] != !b->set[field] || (a->set[field] && field != SERVER_GAMETYPE_NAME &&
			a->values[field] != b->values[field]))
		{
			return 0;
		}
	}
	return 1;
}

static void test_gametype_files(int rounds)
{
	static char text[SERVER_GAMETYPE_TEXT_SIZE];
	static char again[SERVER_GAMETYPE_TEXT_SIZE];
	struct server_gametype written, read, back;
	char error[SERVER_CONFIG_ERROR_SIZE];
	const char *server_file = "# ctf_pro\nbase = \"ctf\"\nname = \"CTF \\\"Pro\\\"\"\nscore_limit = 9999\n\n"
		"[items]\nloadout = \"custom\"\nprimary_weapon = \"pistol\"\nsecondary_weapon = \"assault_rifle\"\n\n"
		"[vehicles]\nred = \"pc\"\nblue = \"custom\"\nblue_ghost = 4\n";
	int index;

	/* a file a server wrote, as the game reads it, and written back by the
	game, as the server reads that: the same settings */
	CHECK(server_gametype_parse(server_file, strlen(server_file), &read, error, sizeof(error)));
	CHECK(!strcmp(read.title, "CTF \"Pro\"") && read.values[SERVER_GAMETYPE_SCORE_LIMIT] == 9999);
	CHECK(read.values[SERVER_GAMETYPE_RED_VEHICLES] == SERVER_VEHICLES_PC &&
		read.values[SERVER_GAMETYPE_BLUE_VEHICLES] == SERVER_VEHICLES_CUSTOM &&
		read.values[SERVER_GAMETYPE_BLUE_GHOST] == 4 && !read.set[SERVER_GAMETYPE_TIME_LIMIT]);
	CHECK(server_gametype_format(&read, "ctf_pro", text, sizeof(text)) > 0);
	CHECK(server_gametype_parse(text, strlen(text), &back, error, sizeof(error)) && gametypes_equal(&read, &back));
	/* every setting, at its ends */
	memset(&written, 0, sizeof(written));
	written.set[SERVER_GAMETYPE_BASE] = 1;
	written.values[SERVER_GAMETYPE_BASE] = 0;
	written.set[SERVER_GAMETYPE_SCORE_LIMIT] = 1;
	written.values[SERVER_GAMETYPE_SCORE_LIMIT] = SERVER_SCORE_LIMIT_MAXIMUM;
	written.set[SERVER_GAMETYPE_TIME_LIMIT] = 1;
	written.values[SERVER_GAMETYPE_TIME_LIMIT] = 0;
	CHECK(server_gametype_format(&written, "ends", text, sizeof(text)) > 0);
	CHECK(server_gametype_parse(text, strlen(text), &read, error, sizeof(error)) && gametypes_equal(&written, &read));
	/* game types as the editors make them: written, read, written again,
	the same text and settings each way */
	for (index = 0; index < rounds; index++)
	{
		random_gametype(&written);
		CHECK(server_gametype_format(&written, "random", text, sizeof(text)) > 0);
		CHECK(server_gametype_parse(text, strlen(text), &read, error, sizeof(error)));
		CHECK(gametypes_equal(&written, &read));
		CHECK(server_gametype_format(&read, "random", again, sizeof(again)) > 0 && !strcmp(text, again));
	}
}

/* ---------- Delta Control's link (control_link_protocol.c) */

/* ---------- blocked names (port/linux/host/blocked_names.txt) */

/* a name written in ROT13 (as the list is, so this file prints no slurs)
decoded; anything but ASCII letters as it is */
static int names_blocked_rot13(const char *text)
{
	char name[64];
	size_t index;

	for (index = 0; text[index] && index < sizeof(name) - 1; index++)
	{
		char c = text[index];

		if (c >= 'a' && c <= 'z')
			c = (char)('a' + (c - 'a' + 13) % 26);
		else if (c >= 'A' && c <= 'Z')
			c = (char)('A' + (c - 'A' + 13) % 26);
		name[index] = c;
	}
	name[index] = 0;
	return server_names_blocked_text(name);
}

static void test_names(void)
{
	static char text[64 * 1024];
	char path[1024];
	const char *slash = strrchr(__FILE__, '/');
	FILE *file;
	size_t length = 0;
	static const unsigned int empty[] = { 0 };

	/* (the repository's list, port/linux/host's) */
	snprintf(path, sizeof(path), "%.*s/../../port/linux/host/blocked_names.txt", slash ? (int)(slash - __FILE__) : 1,
		slash ? __FILE__ : ".");
	file = fopen(path, "rb");
	CHECK(file != NULL);
	if (file)
	{
		length = fread(text, 1, sizeof(text) - 1, file);
		fclose(file);
	}
	CHECK(server_names_parse(text, length) > 20);
	CHECK(names_blocked_rot13("rivyencvfg"));
	CHECK(!names_blocked_rot13("gurencvfg"));
	CHECK(!names_blocked_rot13("CP Fcvpr"));
	CHECK(!names_blocked_rot13("fcvpxl"));
	CHECK(!names_blocked_rot13("CRQBS"));
	CHECK(!names_blocked_rot13("XVXR"));
	CHECK(!names_blocked_rot13("xvxr01"));
	CHECK(names_blocked_rot13("avvvttn"));
	CHECK(names_blocked_rot13("N ERGNEQ"));
	CHECK(!names_blocked_rot13("Xavtug"));
	/* (look-alikes: a Cyrillic letter, digits and signs, digits at the end) */
	CHECK(names_blocked_rot13("e\xd0\xb0" "cvfg"));
	CHECK(names_blocked_rot13("R.I.V.L_e4c1fg99"));
	CHECK(!names_blocked_rot13(""));
	CHECK(!names_blocked_rot13("1234"));
	CHECK(!names_blocked_rot13("Znfgre Puvrs"));
	CHECK(!server_names_blocked(empty, 0));
	/* (an empty list blocks nothing) */
	server_names_clear();
	CHECK(!names_blocked_rot13("rivyencvfg"));
	{
		static const char bad[] = "# nothing\nanywhere\nbogus nop\nwhole 12\n";

		CHECK(server_names_parse(bad, sizeof(bad) - 1) == 0);
	}
}

/* the reserved names' words (server_names_has_word) */
static void test_name_words(void)
{
	CHECK(server_names_has_word_text("BOT_SLAYER", "bot"));
	CHECK(server_names_has_word_text("BOT_SERVER", "bot"));
	CHECK(server_names_has_word_text("BOT_SERVER", "server"));
	CHECK(server_names_has_word_text("[bot] Sarge", "bot"));
	CHECK(server_names_has_word_text("Sarge (BOT)", "bot"));
	CHECK(server_names_has_word_text("B0T", "bot"));
	CHECK(server_names_has_word_text("bot7", "bot"));
	CHECK(server_names_has_word_text("|BOT|", "bot"));
	CHECK(server_names_has_word_text("SERV3R", "server"));
	CHECK(server_names_has_word_text("The Server", "server"));
	CHECK(server_names_has_word_text("\xef\xbc\xa2\xef\xbc\xaf\xef\xbc\xb4", "bot"));
	CHECK(!server_names_has_word_text("Robot", "bot"));
	CHECK(!server_names_has_word_text("Abbott", "bot"));
	CHECK(!server_names_has_word_text("Bottle", "bot"));
	CHECK(!server_names_has_word_text("R0B0T", "bot"));
	CHECK(!server_names_has_word_text("Servers", "server"));
	CHECK(!server_names_has_word_text("Observer", "server"));
	CHECK(!server_names_has_word_text("", "bot"));
	CHECK(!server_names_has_word_text("bot", ""));
}

/* a name (ASCII or UTF-8) as code points, against a name rule */
static int name_rule_matches(const char *rule, const char *name)
{
	unsigned int characters[64];
	const unsigned char *cursor = (const unsigned char *)name;
	int count = 0;

	while (*cursor && count < 64)
	{
		unsigned int character = *cursor++;
		int more = character >= 0xF0 ? 3 : character >= 0xE0 ? 2 : character >= 0xC0 ? 1 : 0;

		if (more)
			character &= 0x3F >> more;
		for (; more && (*cursor & 0xC0) == 0x80; more--)
			character = (character << 6) | (*cursor++ & 0x3F);
		characters[count++] = character;
	}
	return server_names_rule_matches(rule, characters, count);
}

/* bans.txt's name rules (name=): the whole name, case, color codes, spaces
and look-alike letters aside; never a longer or shorter name */
static void test_name_rules(void)
{
	char key[SERVER_NAMES_RULE_KEY_SIZE];
	static const unsigned int empty[] = { 0 };

	CHECK(name_rule_matches("ifty", "ifty"));
	/* (case) */
	CHECK(name_rule_matches("ifty", "IFTY"));
	CHECK(name_rule_matches("ifty", "IfTy"));
	CHECK(name_rule_matches("IFTY", "ifty"));
	/* (color codes) */
	CHECK(name_rule_matches("ifty", "^1ifty"));
	CHECK(name_rule_matches("ifty", "^1i^2f^3t^4y"));
	CHECK(name_rule_matches("ifty", "ifty^7"));
	/* (spaces, Unicode's too, and what draws as nothing) */
	CHECK(name_rule_matches("ifty", " i f t y "));
	CHECK(name_rule_matches("ifty", "i\xc2\xa0" "fty"));
	CHECK(name_rule_matches("ifty", "if\xe2\x80\x8bty"));
	CHECK(name_rule_matches("ifty", "i|fty"));
	CHECK(name_rule_matches("i f t y", "ifty"));
	/* (accents, full-width forms, a Cyrillic look-alike) */
	CHECK(name_rule_matches("ifty", "\xc3\xae" "fty"));
	CHECK(name_rule_matches("ifty", "\xef\xbc\xa9\xef\xbc\xa6\xef\xbc\xb4\xef\xbc\xb9"));
	CHECK(name_rule_matches("ifty", "\xd1\x96" "fty"));
	/* (other scripts: each character itself, so only the same name matches;
	CJK, Arabic, Hangul, emoji, and a UTF-16 pair as a wide name has one) */
	CHECK(name_rule_matches("\xe5\xb1\xb1\xe7\x94\xb0", "\xe5\xb1\xb1\xe7\x94\xb0"));
	CHECK(!name_rule_matches("\xe5\xb1\xb1\xe7\x94\xb0", "\xe7\x94\xb0\xe4\xb8\xad"));
	CHECK(!name_rule_matches("\xe5\xb1\xb1\xe7\x94\xb0", "\xe5\xb1\xb1"));
	CHECK(name_rule_matches("\xe5\xb1\xb1 \xe7\x94\xb0", "\xe5\xb1\xb1\xe7\x94\xb0"));
	CHECK(name_rule_matches("\xd8\xb9\xd9\x84\xd9\x8a", "\xd8\xb9\xd9\x84\xd9\x8a"));
	CHECK(!name_rule_matches("\xd8\xb9\xd9\x84\xd9\x8a", "\xd8\xb3\xd9\x84\xd9\x8a"));
	CHECK(!name_rule_matches("\xd8\xb9\xd9\x84\xd9\x8a", "\xe5\xb1\xb1\xe7\x94\xb0"));
	CHECK(name_rule_matches("\xea\xb9\x80", "\xea\xb9\x80"));
	CHECK(!name_rule_matches("\xea\xb9\x80", "\xeb\xb0\x95"));
	CHECK(name_rule_matches("ab\xf0\x9f\x98\x80", "ab\xf0\x9f\x98\x80"));
	CHECK(!name_rule_matches("ab\xf0\x9f\x98\x80", "ab\xf0\x9f\x98\x83"));
	CHECK(!name_rule_matches("\xf0\x9f\x98\x80", "\xf0\x9f\x98\x83"));
	CHECK(!name_rule_matches("\xf0\x9f\x98\x80", "\xe5\xb1\xb1"));
	CHECK(!name_rule_matches("ab\xf0\x9f\x98\x80", "ab"));
	{
		static const unsigned int smile[] = { 'a', 'b', 0xD83D, 0xDE00 };
		static const unsigned int other[] = { 'a', 'b', 0xD83D, 0xDE03 };

		CHECK(server_names_rule_matches("ab\xf0\x9f\x98\x80", smile, 4));
		CHECK(!server_names_rule_matches("ab\xf0\x9f\x98\x80", other, 4));
	}
	/* (other names: longer, shorter, a letter changed, digits kept as they
	are) */
	CHECK(!name_rule_matches("ifty", "nifty"));
	CHECK(!name_rule_matches("ifty", "fifty"));
	CHECK(!name_rule_matches("ifty", "Nifty"));
	CHECK(!name_rule_matches("ifty", "iftyy"));
	CHECK(!name_rule_matches("ifty", "ift"));
	CHECK(!name_rule_matches("ifty", "ifty2"));
	CHECK(!name_rule_matches("ifty", "1fty"));
	CHECK(!name_rule_matches("ifty", "if.ty"));
	CHECK(!name_rule_matches("ifty", "ifty_"));
	CHECK(!name_rule_matches("ifty", "^ifty"));
	CHECK(!name_rule_matches("ifty", "Player"));
	/* (a digit is no color code without its "^") */
	CHECK(name_rule_matches("Player1", "player1"));
	CHECK(!name_rule_matches("Player1", "Player"));
	/* (an empty rule, or one of spaces and color codes alone, matches
	nothing) */
	CHECK(!name_rule_matches("", ""));
	CHECK(!name_rule_matches("", "ifty"));
	CHECK(!name_rule_matches("  ^1 ", "^2"));
	CHECK(!server_names_rule_matches("ifty", empty, 0));
	CHECK(!server_names_rule_matches("ifty", NULL, 4));
	CHECK(server_names_rule_key_text("^1I f T y", key, sizeof(key)) == 4 && !strcmp(key, "ifty"));
	CHECK(server_names_rule_key_text("", key, sizeof(key)) == 0 && !key[0]);
	/* (a key larger than its room: cut, ended) */
	CHECK(server_names_rule_key_text("abcdef", key, 4) == 3 && !strcmp(key, "abc"));
}

static void test_link(int rounds)
{
	static struct control_link_poll poll;
	static char body[64 * 1024];
	static char payload[64 * 1024];
	static struct control_json_token tokens[256];
	uint8_t seed[32], public_key[32], secret[32], nonce[16];
	char answer[2048];
	char line[300];
	const char *why;
	int index;
	int length;

	for (index = 0; index < 32; index++)
	{
		seed[index] = (uint8_t)(index + 1);
		secret[index] = (uint8_t)(0x40 + index);
	}
	for (index = 0; index < 16; index++)
		nonce[index] = (uint8_t)(0xA0 + index);
	control_link_public_key(seed, public_key);

	/* a signed request: its signature checks with the public key, over
	exactly the message the site rebuilds */
	length = control_link_signed_body("/v1/control/poll", "s_1", seed, 1791168674, nonce, "{\"wait\": 0}", body,
		sizeof(body));
	CHECK(length > 0);
	CHECK(control_json_parse(body, (size_t)length, tokens, 256) > 0);
	{
		int signature_token = control_json_member(body, tokens, 0, "signature");
		char signature_text[130];
		uint8_t signature[64];
		char message[256];
		int message_length = snprintf(message, sizeof(message), "delta control request v1\n/v1/control/poll\ns_1\n"
			"1791168674\na0a1a2a3a4a5a6a7a8a9aaabacadaeaf\n{\"wait\": 0}");

		CHECK(signature_token >= 0 && control_json_text(body, &tokens[signature_token], signature_text,
			sizeof(signature_text)) && strlen(signature_text) == 128);
		for (index = 0; index < 64; index++)
		{
			unsigned int byte;

			sscanf(signature_text + 2 * index, "%2x", &byte);
			signature[index] = (uint8_t)byte;
		}
		CHECK(!crypto_ed25519_check(signature, public_key, (const uint8_t *)message, (size_t)message_length));
		message[message_length - 2] = '1';
		CHECK(crypto_ed25519_check(signature, public_key, (const uint8_t *)message, (size_t)message_length));
	}
	CHECK(control_link_signed_body("/v1/control/poll", "s_1", seed, 1, nonce, "{}", body, 20) < 0);
	/* (a payload of tens of kilobytes, as twenty reports or a shared ban
	list make, is signed: it once needed six times its size in a 64 KB
	buffer; one whose body would pass what the site reads is not) */
	{
		static char big_payload[CONTROL_LINK_BODY_MOST], big_body[2 * CONTROL_LINK_BODY_MOST];
		size_t fill;

		fill = (size_t)snprintf(big_payload, sizeof(big_payload), "{\"reports\": \"");
		while (fill < 40 * 1024)
			big_payload[fill++] = 'r';
		snprintf(big_payload + fill, sizeof(big_payload) - fill, "\"}");
		length = control_link_signed_body("/v1/control/poll", "s_1", seed, 1, nonce, big_payload, big_body,
			sizeof(big_body));
		CHECK(length > 40 * 1024 && length <= CONTROL_LINK_BODY_MOST);
		while (fill < CONTROL_LINK_BODY_MOST - 64)
			big_payload[fill++] = 'r';
		snprintf(big_payload + fill, sizeof(big_payload) - fill, "\"}");
		CHECK(control_link_signed_body("/v1/control/poll", "s_1", seed, 1, nonce, big_payload, big_body,
			sizeof(big_body)) < 0);
	}

	/* an answer: taken only with the right MAC, of this request's nonce */
	{
		const char *inner = "{\"commands\": [{\"id\": 7, \"actor\": \"odb\", \"command\": \"sv_kick 2\", \"reason\": "
			"\"spawn \\\"camping\\\"\"}], \"roles\": {\"version\": 3, \"entries\": [{\"handle\": \"odb\", \"role\": "
			"\"moderator\", \"keys\": [\"72f7b19d4735618403dab4fe9e4c8c0d13e510709552140a17cd9b9ed2a798ec\"]}, "
			"{\"handle\": \"milenko\", \"role\": \"owner\", \"keys\": []}]}, \"unlinked\": false, \"poll_seconds\": 1}";
		char quoted[2048];
		uint8_t mac[32];
		char mac_text[65];
		crypto_blake2b_ctx context;

		crypto_blake2b_keyed_init(&context, 32, secret, 32);
		crypto_blake2b_update(&context, (const uint8_t *)"delta control response v1\na0a1a2a3a4a5a6a7a8a9aaabacadaeaf\n",
			26 + 32 + 1);
		crypto_blake2b_update(&context, (const uint8_t *)inner, strlen(inner));
		crypto_blake2b_final(&context, mac);
		control_hex_text(mac, 32, mac_text);
		control_json_string(inner, quoted, sizeof(quoted));
		snprintf(answer, sizeof(answer), "{\"payload\": %s, \"mac\": \"%s\"}", quoted, mac_text);
		CHECK(control_link_open_answer(answer, strlen(answer), secret, nonce, payload, sizeof(payload)) &&
			!strcmp(payload, inner));
		CHECK(control_link_parse_poll(payload, strlen(payload), &poll));
		CHECK(poll.command_count == 1 && poll.commands[0].id == 7 && !strcmp(poll.commands[0].actor, "odb") &&
			!strcmp(poll.commands[0].command, "sv_kick 2") && !strcmp(poll.commands[0].reason, "spawn \"camping\""));
		CHECK(poll.has_roles && poll.roles_version == 3 && poll.role_count == 2 &&
			poll.roles[0].role == CONTROL_ROLE_MODERATOR && poll.roles[0].key_count == 1 &&
			poll.roles[0].keys[0][0] == 0x72 && poll.roles[1].role == CONTROL_ROLE_OWNER && !poll.unlinked &&
			poll.poll_seconds == 1);
		/* (another nonce, another secret, a changed payload: refused) */
		nonce[0] ^= 1;
		CHECK(!control_link_open_answer(answer, strlen(answer), secret, nonce, payload, sizeof(payload)));
		nonce[0] ^= 1;
		secret[3] ^= 1;
		CHECK(!control_link_open_answer(answer, strlen(answer), secret, nonce, payload, sizeof(payload)));
		secret[3] ^= 1;
		answer[30] = answer[30] == 'x' ? 'y' : 'x';
		CHECK(!control_link_open_answer(answer, strlen(answer), secret, nonce, payload, sizeof(payload)));
	}
	/* polls the server does not take */
	CHECK(!control_link_parse_poll("[]", 2, &poll));
	CHECK(!control_link_parse_poll("{\"commands\": [{\"id\": -1, \"actor\": \"a\", \"command\": \"x\"}]}", 56, &poll));
	CHECK(!control_link_parse_poll("{\"roles\": {\"version\": 1, \"entries\": [{\"handle\": \"a\", \"role\": \"god\"}]}}", 72,
		&poll));
	CHECK(!control_link_parse_poll("{\"roles\": {\"version\": 1, \"entries\": [{\"handle\": \"a\", \"role\": \"admin\", "
		"\"keys\": [\"12\"]}]}}", 87, &poll));
	CHECK(!control_link_parse_poll("{\"unlinked\": \"yes\"}", 19, &poll));
	/* (a role entry's account: 32 hex digits, or the whole poll refused) */
	{
		const char *with = "{\"roles\": {\"version\": 1, \"entries\": [{\"handle\": \"a\", \"role\": \"admin\", "
			"\"account\": \"31ea6b25b20006a252c816cd2077ff5b\"}]}}";
		const char *bad = "{\"roles\": {\"version\": 1, \"entries\": [{\"handle\": \"a\", \"role\": \"admin\", "
			"\"account\": \"31ea\"}]}}";

		CHECK(control_link_parse_poll(with, strlen(with), &poll) && poll.role_count == 1 && poll.roles[0].has_account &&
			poll.roles[0].account[0] == 0x31 && poll.roles[0].account[15] == 0x5b);
		CHECK(!control_link_parse_poll(bad, strlen(bad), &poll));
	}
	CHECK(control_link_parse_poll("{\"unlinked\": true}", 18, &poll) && poll.unlinked && !poll.command_count);
	/* the link's start and state */
	{
		char code[16], token[72], state[16], server_id[64], owner[32];
		int expires = 0;
		const char *start = "{\"code\": \"ABCD-EFGH\", \"expires\": 600, \"token\": \"0123abcd\"}";
		const char *linked = "{\"state\": \"linked\", \"server_id\": \"s_42\", \"owner\": \"milenko\"}";

		CHECK(control_link_parse_start(start, strlen(start), code, sizeof(code), token, sizeof(token), &expires) &&
			!strcmp(code, "ABCD-EFGH") && !strcmp(token, "0123abcd") && expires == 600);
		CHECK(!control_link_parse_start("{\"code\": \"\"}", 12, code, sizeof(code), token, sizeof(token), &expires));
		CHECK(control_link_parse_status(linked, strlen(linked), state, sizeof(state), server_id, sizeof(server_id), owner,
			sizeof(owner)) && !strcmp(state, "linked") && !strcmp(server_id, "s_42") && !strcmp(owner, "milenko"));
		CHECK(!control_link_parse_status("{\"state\": \"linked\", \"server_id\": \"../x\"}", 42, state, sizeof(state),
			server_id, sizeof(server_id), owner, sizeof(owner)));
	}
	/* sv_link_status's JSON: strings escaped, the code only when given */
	{
		struct control_link_status status;
		char json[2048];

		memset(&status, 0, sizeof(status));
		status.enabled = 1;
		status.state = "linking";
		status.site = "https://stats.chupathingy.org";
		status.server_id = "";
		status.owner = "a\"b\\c";
		status.code = "";
		status.heard_seconds_ago = -1;
		status.role_cap = "admin";
		status.problem = "line\none";
		status.roles_state = "none";
		CHECK(control_link_status_json(&status, json, sizeof(json)) > 0);
		CHECK(strstr(json, "\"code\": null") && strstr(json, "\"server_id\": null") && strstr(json, "\"page\": null"));
		CHECK(strstr(json, "\"owner\": \"a\\\"b\\\\c\"") && strstr(json, "\"problem\": \"line\\none\""));
		status.code = "ABCD-1234";
		CHECK(control_link_status_json(&status, json, sizeof(json)) > 0 && strstr(json, "\"code\": \"ABCD-1234\""));
		CHECK(strstr(json, "\"page\": \"https://chupathingy.org/account/servers/add?code=ABCD-1234\"") != NULL);
		CHECK(control_link_status_json(&status, json, 40) == -1);
		/* the badge: off with nothing set, else its state, tier, label and
		expiry */
		CHECK(control_link_status_json(&status, json, sizeof(json)) > 0);
		CHECK(strstr(json, "\"badge\": {\"state\": \"off\", \"tier\": null, \"label\": null, \"expires\": 0}") != NULL);
		status.badge_state = "good";
		status.badge_tier = "official";
		status.badge_label = "Chupa \"C\"";
		status.badge_expires = 1821536000ULL;
		CHECK(control_link_status_json(&status, json, sizeof(json)) > 0);
		CHECK(strstr(json, "\"badge\": {\"state\": \"good\", \"tier\": \"official\", \"label\": \"Chupa \\\"C\\\"\", "
			"\"expires\": 1821536000}") != NULL);
	}
	/* the link page: ours on chupathingy.org whatever our services address,
	another network's on its own site */
	{
		char page[256];

		CHECK(control_link_page("https://stats.chupathingy.org", "ABCD-1234", page, sizeof(page)) > 0 &&
			!strcmp(page, "https://chupathingy.org/account/servers/add?code=ABCD-1234"));
		CHECK(control_link_page("https://halo.milenko.org", "ABCD-1234", page, sizeof(page)) > 0 &&
			!strcmp(page, "https://chupathingy.org/account/servers/add?code=ABCD-1234"));
		CHECK(control_link_page("https://chupathingy.org", "", page, sizeof(page)) > 0 &&
			!strcmp(page, "https://chupathingy.org/account/servers/add"));
		CHECK(control_link_page("https://stats.example-net.org", "ABCD-1234", page, sizeof(page)) > 0 &&
			!strcmp(page, "https://stats.example-net.org/servers/link?code=ABCD-1234"));
		CHECK(control_link_page("http://127.0.0.1:18390", "", page, sizeof(page)) > 0 &&
			!strcmp(page, "http://127.0.0.1:18390/servers/link"));
		CHECK(!strcmp((control_link_page("https://xchupathingy.org", "A", page, sizeof(page)), page),
			"https://xchupathingy.org/servers/link?code=A"));
		CHECK(control_link_page("https://stats.chupathingy.org", "ABCD-1234", page, 10) == -1);
	}
	/* a 429's wait: its Retry-After, else a minute, at most ten; none for
	another answer */
	CHECK(control_link_busy_seconds(429, "HTTP 429, Retry-After: 120") == 120);
	CHECK(control_link_busy_seconds(429, "") == CONTROL_LINK_BUSY_SECONDS &&
		control_link_busy_seconds(429, NULL) == CONTROL_LINK_BUSY_SECONDS);
	CHECK(control_link_busy_seconds(429, "HTTP 429, Retry-After: 86400") == CONTROL_LINK_BUSY_MOST);
	CHECK(control_link_busy_seconds(200, "HTTP 429, Retry-After: 120") == 0 &&
		control_link_busy_seconds(503, "HTTP 503, Retry-After: 30") == 0 && control_link_busy_seconds(0, NULL) == 0);
	/* the site's address: HTTPS, or plain HTTP to this machine alone */
	CHECK(control_link_url_allowed("https://stats.chupathingy.org"));
	CHECK(control_link_url_allowed("https://example.org:8443/x"));
	CHECK(control_link_url_allowed("http://127.0.0.1"));
	CHECK(control_link_url_allowed("http://127.0.0.1:8080"));
	CHECK(control_link_url_allowed("http://localhost/"));
	CHECK(control_link_url_allowed("http://[::1]:5000/site"));
	CHECK(!control_link_url_allowed("http://127.0.0.1.example.org"));
	CHECK(!control_link_url_allowed("http://localhost.example.org/"));
	CHECK(!control_link_url_allowed("http://localhost@example.org"));
	CHECK(!control_link_url_allowed("http://127.0.0.10"));
	CHECK(!control_link_url_allowed("http://127.0.0.1:"));
	CHECK(!control_link_url_allowed("http://127.0.0.1:80x"));
	CHECK(!control_link_url_allowed("http://example.org"));
	CHECK(!control_link_url_allowed("https://"));
	CHECK(!control_link_url_allowed("ftp://localhost"));
	CHECK(!control_link_url_allowed(""));
	/* the commands the link takes, and their reasons */
	CHECK(control_link_command_line("sv_kick 3", "camping", line, sizeof(line), &why) &&
		!strcmp(line, "sv_kick 3 \"camping\""));
	CHECK(control_link_command_line("sv_warn 3", "say \"hi\"\\", line, sizeof(line), &why) &&
		!strcmp(line, "sv_warn 3 \"say \\\"hi\\\"\\\\\""));
	CHECK(control_link_command_line("sv_map bloodgulch ctf", "ignored", line, sizeof(line), &why) &&
		!strcmp(line, "sv_map bloodgulch ctf"));
	CHECK(!control_link_command_line("sv_mod_add 3 owner", NULL, line, sizeof(line), &why));
	CHECK(!control_link_command_line("sv_set name x", NULL, line, sizeof(line), &why));
	CHECK(!control_link_command_line("sv_admin_add x", NULL, line, sizeof(line), &why));
	CHECK(!control_link_command_line("sv_kickx 3", NULL, line, sizeof(line), &why));
	CHECK(!control_link_command_line("sv_kick 3; sv_unlink", NULL, line, sizeof(line), &why));
	CHECK(!control_link_command_line("sv_kick 3", "a\nb", line, sizeof(line), &why));
	/* JSON: random text, cut answers, deep nesting */
	{
		char deep[64];

		memset(deep, '[', 40);
		memset(deep + 40, ']', 20);
		CHECK(control_json_parse(deep, 60, tokens, 256) < 0);
		CHECK(control_json_parse("{\"a\": tru}", 10, tokens, 256) < 0);
		CHECK(control_json_parse("{\"a\": \"\\x\"}", 11, tokens, 256) < 0);
		CHECK(control_json_parse("{\"a\": 1,}", 9, tokens, 256) < 0);
		CHECK(control_json_parse("{\"a\": [1, 2, {\"b\": null}]}", 26, tokens, 256) == 8);
	}
	for (index = 0; index < rounds; index++)
	{
		static const char alphabet[] = "{}[]\":, \\0123456789abcdetrufalsn-.u\n";
		int size = (int)(random_next() % 300);
		int at;

		for (at = 0; at < size; at++)
			payload[at] = random_next() % 16 ? alphabet[random_next() % (sizeof(alphabet) - 1)] :
				(char)(random_next() & 0xFF);
		payload[size] = 0;
		control_link_parse_poll(payload, (size_t)size, &poll);
		control_link_open_answer(payload, (size_t)size, secret, nonce, body, sizeof(body));
	}
}

/* the site's role list kept in delta_roles.cache: read back as written,
refused with another secret or any change, and fresh for its hours only */
static void test_roles_cache(int rounds)
{
	static struct control_link_poll poll, back;
	static char text[96 * 1024];
	uint8_t secret[32];
	int64_t heard = 0;
	int length;
	int index;

	for (index = 0; index < 32; index++)
		secret[index] = (uint8_t)(0x10 + index);
	memset(&poll, 0, sizeof(poll));
	CHECK(control_link_roles_cache_text(&poll, 1791168674, secret, text, sizeof(text)) < 0);
	poll.has_roles = 1;
	poll.roles_version = 12;
	poll.role_count = 2;
	snprintf(poll.roles[0].handle, sizeof(poll.roles[0].handle), "odb \"the\" mod");
	poll.roles[0].role = CONTROL_ROLE_MODERATOR;
	poll.roles[0].key_count = 2;
	memset(poll.roles[0].keys[0], 0x72, 32);
	memset(poll.roles[0].keys[1], 0xA5, 32);
	snprintf(poll.roles[1].handle, sizeof(poll.roles[1].handle), "milenko");
	poll.roles[1].role = CONTROL_ROLE_OWNER;
	poll.roles[1].has_account = 1;
	memset(poll.roles[1].account, 0x3C, 16);
	length = control_link_roles_cache_text(&poll, 1791168674, secret, text, sizeof(text));
	CHECK(length > 0 && (size_t)length == strlen(text) && text[0] == '#');
	CHECK(control_link_roles_cache_open(text, (size_t)length, secret, &back, &heard));
	CHECK(heard == 1791168674 && back.has_roles && back.roles_version == 12 && back.role_count == 2 &&
		!strcmp(back.roles[0].handle, "odb \"the\" mod") && back.roles[0].role == CONTROL_ROLE_MODERATOR &&
		back.roles[0].key_count == 2 && back.roles[0].keys[1][31] == 0xA5 && back.roles[1].role == CONTROL_ROLE_OWNER &&
		!back.roles[1].key_count && !back.command_count);
	/* (an account kept, and none where the site sent none) */
	CHECK(!back.roles[0].has_account && back.roles[1].has_account && back.roles[1].account[0] == 0x3C &&
		back.roles[1].account[15] == 0x3C);
	/* (another link's secret; any byte changed, the time heard among them) */
	secret[5] ^= 1;
	CHECK(!control_link_roles_cache_open(text, (size_t)length, secret, &back, &heard));
	secret[5] ^= 1;
	for (index = 0; index < length; index++)
	{
		char was = text[index];

		/* (a comment's bytes are not the list's) */
		if (index < (int)(strstr(text, "\nv1 ") - text) + 1)
			continue;
		text[index] = (char)(was == 'a' ? 'b' : 'a');
		CHECK(!control_link_roles_cache_open(text, (size_t)length, secret, &back, &heard));
		text[index] = was;
	}
	CHECK(control_link_roles_cache_open(text, (size_t)length, secret, &back, &heard));
	CHECK(!control_link_roles_cache_open(text, (size_t)length - 3, secret, &back, &heard));
	CHECK(control_link_roles_cache_text(&poll, 1791168674, secret, text, 400) < 0);
	/* (fresh for the hours given, 1 to 3 days; a time to come is not) */
	/* (the site's bans: a few at once, then one a minute) */
	{
		struct control_link_ban_budget budget;
		int count;

		memset(&budget, 0, sizeof(budget));
		for (count = 0; count < CONTROL_LINK_BANS_AT_ONCE; count++)
			CHECK(control_link_ban_allowed(&budget, 5000));
		CHECK(!control_link_ban_allowed(&budget, 5000));
		CHECK(!control_link_ban_allowed(&budget, 5059));
		CHECK(control_link_ban_allowed(&budget, 5060));
		CHECK(!control_link_ban_allowed(&budget, 5061));
		CHECK(control_link_ban_allowed(&budget, 5000 + 60 * 30));
		CHECK(control_link_command_bans("sv_ban 3 1d"));
		CHECK(control_link_command_bans("sv_ban_account abc"));
		CHECK(!control_link_command_bans("sv_banlist"));
		CHECK(!control_link_command_bans("sv_kick 3"));
	}
	CHECK(control_link_roles_fresh(1000000, 1000000 + 23 * 3600, 24));
	CHECK(!control_link_roles_fresh(1000000, 1000000 + 24 * 3600, 24));
	CHECK(!control_link_roles_fresh(1000000, 1000000 + 3600, 0));
	CHECK(control_link_roles_fresh(1000000, 1000000 + 3599, 0));
	CHECK(control_link_roles_fresh(1000000, 1000000 + 4 * 86400, 100000) == 0);
	CHECK(control_link_roles_fresh(1000000, 1000000 + 3 * 86400, 100000) == 0);
	CHECK(control_link_roles_fresh(1000000, 1000000 + 3 * 86400 - 3600, 100000));
	CHECK(!control_link_roles_fresh(1000000 + 3600, 1000000, 24));
	CHECK(!control_link_roles_fresh(0, 1000000, 24));
	for (index = 0; index < rounds; index++)
	{
		int size = (int)(random_next() % 400);
		int at;

		for (at = 0; at < size; at++)
			text[at] = random_next() % 8 ? "v1 0123456789abcdef{}\"#\n"[random_next() % 24] : (char)(random_next() & 0xFF);
		text[size] = 0;
		control_link_roles_cache_open(text, (size_t)size, secret, &back, &heard);
	}
}

/* the poll's newer members: the reports the site took, what it has of the
server's shared bans, the lists the server takes, and their cache */
static void test_link_extras(int rounds)
{
	static struct control_link_poll poll, back;
	static char text[64 * 1024];
	static const char answer[] = "{\"commands\": [], \"unlinked\": false, \"poll_seconds\": 5, "
		"\"reports_taken\": [\"00112233445566778899aabbccddeeff\"], "
		"\"reports_refused\": [\"ffeeddccbbaa99887766554433221100\"], "
		"\"bans_digest\": \"abc123\", \"bans_sharing\": true, "
		"\"shared_bans\": {\"version\": 7, \"entries\": ["
		"{\"list\": \"milenko\", \"list_name\": \"milenko's bans\", \"ref\": \"0123456789abcdef0123456789abcdef\", "
		"\"accounts\": [\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\", \"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\"], \"device\": null, "
		"\"handles\": [\"cheater\", \"alt\"], \"reason\": \"aimbot\", \"time\": 1791168674, \"until\": 0, "
		"\"source\": \"[C] Gulch\"}, "
		"{\"list\": \"milenko\", \"ref\": \"fedcba9876543210fedcba9876543210\", \"accounts\": [], "
		"\"device\": \"cccccccccccccccccccccccccccccccc\", \"handles\": [], \"reason\": \"\", \"time\": 1, "
		"\"until\": 1791999999, \"source\": \"x\"}]}}";
	uint8_t secret[32];
	int64_t heard = 0;
	char line[300];
	const char *why;
	int length, index;

	CHECK(control_link_parse_poll(answer, sizeof(answer) - 1, &poll));
	CHECK(poll.reports_taken_count == 2 && !strcmp(poll.reports_taken[0], "00112233445566778899aabbccddeeff") &&
		!strcmp(poll.reports_taken[1], "ffeeddccbbaa99887766554433221100"));
	CHECK(poll.has_bans_digest && !strcmp(poll.bans_digest, "abc123"));
	CHECK(poll.has_shared_bans && poll.shared_bans_version == 7 && poll.shared_ban_count == 2);
	CHECK(poll.shared_bans[0].account_count == 2 && !poll.shared_bans[0].has_device &&
		poll.shared_bans[0].accounts[1][15] == 0xbb && !strcmp(poll.shared_bans[0].handles, "cheater, alt") &&
		!strcmp(poll.shared_bans[0].source, "[C] Gulch") && !strcmp(poll.shared_bans[0].list_name, "milenko's bans") &&
		poll.shared_bans[0].until == 0 && poll.shared_bans[0].time == 1791168674);
	CHECK(poll.shared_bans[1].has_device && !poll.shared_bans[1].account_count &&
		poll.shared_bans[1].until == 1791999999);
	/* (the member's text is the object's, braces and all) */
	CHECK(answer[poll.shared_bans_start] == '{' && answer[poll.shared_bans_end - 1] == '}');
	/* (an entry naming no one, a ref or account that isn't 32 hex digits,
	text that isn't printable ASCII or too long: that entry left out, the
	others and the rest of the poll taken; a ref that isn't: left out; a
	member that isn't right at all: ignored, the poll taken) */
	{
		static const char good[] = "{\"list\": \"a\", \"ref\": \"00000000000000000000000000000001\", "
			"\"device\": \"cccccccccccccccccccccccccccccccc\"}";
		static const char *const bad[] = {
			"{\"list\": \"a\", \"ref\": \"0123456789abcdef0123456789abcdef\", \"accounts\": []}",
			"{\"list\": \"a\", \"ref\": \"0123456789abcdef0123456789abcdef\", \"accounts\": [\"xyz\"]}",
			"{\"list\": \"a\", \"ref\": \"short\", \"device\": \"cccccccccccccccccccccccccccccccc\"}",
			"{\"list\": \"a\", \"ref\": \"0123456789ABCDEF0123456789ABCDEF\", "
				"\"device\": \"cccccccccccccccccccccccccccccccc\"}",
			"{\"list\": \"a\", \"ref\": \"0123456789abcdef0123456789abcdef\", "
				"\"device\": \"cccccccccccccccccccccccccccccccc\", \"reason\": \"caf\\u00e9\"}",
			"{\"list\": \"a\", \"ref\": \"0123456789abcdef0123456789abcdef\", "
				"\"device\": \"cccccccccccccccccccccccccccccccc\", \"source\": "
				"\"a source name far longer than the thirty-two bytes a server keeps\"}",
			"{\"list\": \"a list id longer than twenty-four\", \"ref\": \"0123456789abcdef0123456789abcdef\", "
				"\"device\": \"cccccccccccccccccccccccccccccccc\"}",
			"\"not an object\"",
		};
		static char poll_text[4096];

		for (index = 0; index < (int)(sizeof(bad) / sizeof(bad[0])); index++)
		{
			snprintf(poll_text, sizeof(poll_text), "{\"commands\": [{\"id\": 9, \"actor\": \"a\", \"command\": "
				"\"sv_lock\"}], \"shared_bans\": {\"version\": 3, \"entries\": [%s, %s, %s]}}", good, bad[index], good);
			CHECK(control_link_parse_poll(poll_text, strlen(poll_text), &back) && back.command_count == 1 &&
				back.has_shared_bans && back.shared_bans_version == 3 && back.shared_ban_count == 2 &&
				back.shared_bans_skipped == 1);
		}
		CHECK(control_link_parse_poll("{\"commands\": [], \"reports_taken\": [\"NOTHEX\", "
			"\"00112233445566778899aabbccddeeff\"]}", 81, &back) && back.reports_taken_count == 1);
		CHECK(control_link_parse_poll("{\"commands\": [], \"reports_taken\": \"00112233445566778899aabbccddeeff\"}",
			69, &back) && !back.reports_taken_count);
		CHECK(control_link_parse_poll("{\"commands\": [], \"shared_bans\": {\"entries\": []}}", 48, &back) &&
			!back.has_shared_bans);
		CHECK(control_link_parse_poll("{\"commands\": [], \"bans_digest\": \"xyz\"}", 38, &back) &&
			!back.has_bans_digest);
	}
	/* (an older site's answer: none of them) */
	CHECK(control_link_parse_poll("{\"commands\": []}", 16, &back) && !back.has_shared_bans && !back.has_bans_digest &&
		!back.reports_taken_count);

	/* the cache: written, read back, refused when edited or another link's */
	for (index = 0; index < 32; index++)
		secret[index] = (uint8_t)(0x30 + index);
	length = control_link_shared_bans_cache_text(answer, &poll, 1791168674, secret, text, sizeof(text));
	CHECK(length > 0 && (size_t)length == strlen(text) && text[0] == '#');
	CHECK(control_link_shared_bans_cache_open(text, (size_t)length, secret, &back, &heard));
	CHECK(heard == 1791168674 && back.shared_bans_version == 7 && back.shared_ban_count == 2 &&
		!strcmp(back.shared_bans[0].ref, "0123456789abcdef0123456789abcdef"));
	secret[0] ^= 1;
	CHECK(!control_link_shared_bans_cache_open(text, (size_t)length, secret, &back, &heard));
	secret[0] ^= 1;
	text[length - 10] = text[length - 10] == '1' ? '2' : '1';
	CHECK(!control_link_shared_bans_cache_open(text, (size_t)length, secret, &back, &heard));
	for (index = 0; index < rounds; index++)
	{
		int size = (int)(random_next() % 600);
		int at;

		for (at = 0; at < size; at++)
			text[at] = random_next() % 8 ? "v1 0123456789abcdef{}[]\":,#\n"[random_next() % 28] : (char)(random_next() & 0xFF);
		text[size] = 0;
		control_link_shared_bans_cache_open(text, (size_t)size, secret, &back, &heard);
		control_link_parse_poll(text, (size_t)size, &back);
	}

	/* the site's new commands, and their permissions */
	CHECK(control_link_command_line("sv_lock", "", line, sizeof(line), &why) && !strcmp(line, "sv_lock"));
	CHECK(control_link_command_line("sv_unlock", "why", line, sizeof(line), &why) && !strcmp(line, "sv_unlock"));
	CHECK(control_link_command_line("sv_ban_account 0123456789abcdef0123456789abcdef 1d", "cheating", line,
		sizeof(line), &why) && !strcmp(line, "sv_ban_account 0123456789abcdef0123456789abcdef 1d \"cheating\""));
	CHECK(!control_link_command_line("sv_reports", "", line, sizeof(line), &why));
	CHECK(!control_link_command_line("sv_ban_lists", "", line, sizeof(line), &why));
	CHECK(control_command_permission("sv_lock", NULL) == CONTROL_PERMISSION_KICK);
	CHECK(control_command_permission("sv_unlock", NULL) == CONTROL_PERMISSION_KICK);
	CHECK(control_command_permission("sv_reports", NULL) == CONTROL_PERMISSION_WARN);
	CHECK(control_command_permission("sv_report_close 3", NULL) == CONTROL_PERMISSION_WARN);
	CHECK(control_command_permission("sv_ban_lists", NULL) == CONTROL_PERMISSION_VIEW);
	CHECK(control_command_permission("sv_ban_account 0123456789abcdef0123456789abcdef 2h", NULL) ==
		CONTROL_PERMISSION_BAN_TIMED);
	CHECK(control_command_permission("sv_ban_account 0123456789abcdef0123456789abcdef", NULL) ==
		CONTROL_PERMISSION_BAN);
	CHECK(control_command_permission("sv_ban_account 0123456789abcdef0123456789abcdef 30d", NULL) ==
		CONTROL_PERMISSION_BAN);
}

/* matchmaking: the site's reservation in a poll, and its tickets */
/* donated servers: the site's answer, and the checks of what the host sets */
static void test_link_donate(int rounds)
{
	static struct control_link_poll poll;
	static const char approved[] = "{\"commands\": [], \"donate\": {\"state\": \"approved\", \"line\": "
		"\"This matchmaking server was donated by Grif.\", \"want\": [\"bloodgulch\", \"dangercanyon@ce\", "
		"\"BAD name\", \"x@\"], \"problems\": [\"build\"]}}";
	char text[512];
	char invite[CONTROL_LINK_DONATE_INVITE_SIZE];
	char address[64];
	int index;

	CHECK(control_link_parse_poll(approved, sizeof(approved) - 1, &poll) && poll.has_donate);
	CHECK(!strcmp(poll.donate.state, "approved") &&
		!strcmp(poll.donate.line, "This matchmaking server was donated by Grif."));
	/* (names that are not a map's are left out, the rest kept) */
	CHECK(poll.donate.wanted_count == 2 && !strcmp(poll.donate.wanted[0], "bloodgulch") &&
		!strcmp(poll.donate.wanted[1], "dangercanyon@ce"));
	CHECK(poll.donate.problem_count == 1 && !strcmp(poll.donate.problems[0], "build"));
	/* (the line only with the server approved) */
	snprintf(text, sizeof(text), "{\"donate\": {\"state\": \"pending\", \"line\": \"donated by Grif\"}}");
	CHECK(control_link_parse_poll(text, strlen(text), &poll) && poll.has_donate && !poll.donate.line[0]);
	/* (a state that is not one: no donate at all; the rest of the answer stands) */
	snprintf(text, sizeof(text), "{\"match_cancel\": \"00112233445566778899aabbccddeeff\", \"donate\": "
		"{\"state\": \"owner\"}}");
	CHECK(control_link_parse_poll(text, strlen(text), &poll) && !poll.has_donate && poll.match_cancel[0]);
	snprintf(text, sizeof(text), "{\"donate\": \"approved\"}");
	CHECK(control_link_parse_poll(text, strlen(text), &poll) && !poll.has_donate);
	CHECK(control_link_parse_poll("{\"commands\": []}", 16, &poll) && !poll.has_donate);
	/* (a line of two lines is no line) */
	snprintf(text, sizeof(text), "{\"donate\": {\"state\": \"approved\", \"line\": \"a\\nb\"}}");
	CHECK(control_link_parse_poll(text, strlen(text), &poll) && poll.has_donate && !poll.donate.line[0]);
	/* (more wants than kept: the first ones) */
	{
		static char many[8192];
		int length = snprintf(many, sizeof(many), "{\"donate\": {\"state\": \"pending\", \"want\": [");
		for (index = 0; index < CONTROL_LINK_DONATE_WANTED + 10; index++)
			length += snprintf(many + length, sizeof(many) - (size_t)length, "%s\"m%d\"", index ? ", " : "", index);
		snprintf(many + length, sizeof(many) - (size_t)length, "]}}");
		CHECK(control_link_parse_poll(many, strlen(many), &poll) && poll.donate.wanted_count == CONTROL_LINK_DONATE_WANTED &&
			!strcmp(poll.donate.wanted[0], "m0"));
	}
	/* domains */
	CHECK(control_link_donate_domain_valid("chupathingy.org") && control_link_donate_domain_valid("127.0.0.1:18390") &&
		control_link_donate_domain_valid("stats.example-net.org"));
	CHECK(!control_link_donate_domain_valid("") && !control_link_donate_domain_valid("Chupathingy.org") &&
		!control_link_donate_domain_valid(".org") && !control_link_donate_domain_valid("a.org.") &&
		!control_link_donate_domain_valid("a.org:") && !control_link_donate_domain_valid("a.org:123456") &&
		!control_link_donate_domain_valid("a.org/x") && !control_link_donate_domain_valid("https://a.org") &&
		!control_link_donate_domain_valid(NULL));
	CHECK(control_link_donate_url_matches("https://chupathingy.org", "chupathingy.org") &&
		control_link_donate_url_matches("https://Chupathingy.ORG/", "chupathingy.org") &&
		control_link_donate_url_matches("http://127.0.0.1:18390", "127.0.0.1:18390"));
	CHECK(control_link_donate_url_matches("https://stats.chupathingy.org", "chupathingy.org") &&
		control_link_donate_url_matches("https://a.b.chupathingy.org/v1", "chupathingy.org"));
	CHECK(!control_link_donate_url_matches("https://chupathingy.org.example.com", "chupathingy.org") &&
		!control_link_donate_url_matches("https://xchupathingy.org", "chupathingy.org") &&
		!control_link_donate_url_matches("https://chupathingy.org", "stats.chupathingy.org") &&
		!control_link_donate_url_matches("http://127.0.0.1:18391", "127.0.0.1:18390") &&
		!control_link_donate_url_matches("chupathingy.org", "chupathingy.org"));
	/* handles */
	CHECK(control_link_donate_handle_valid("Grif") && control_link_donate_handle_valid("Blue Team_2.0-x") &&
		control_link_donate_handle_valid("abcdefghijklmnopqrstuvwx"));
	CHECK(!control_link_donate_handle_valid("") && !control_link_donate_handle_valid(" Grif") &&
		!control_link_donate_handle_valid("Grif ") && !control_link_donate_handle_valid("abcdefghijklmnopqrstuvwxy") &&
		!control_link_donate_handle_valid("<b>") && !control_link_donate_handle_valid("a\"b") &&
		!control_link_donate_handle_valid("caf\xc3\xa9"));
	/* invites */
	CHECK(control_link_donate_invite_clean("abcd-efgh", invite) && !strcmp(invite, "ABCD-EFGH"));
	CHECK(control_link_donate_invite_clean("23456789", invite) && !strcmp(invite, "2345-6789"));
	CHECK(!control_link_donate_invite_clean("ABCD-EFG", invite) && !control_link_donate_invite_clean("ABCD-EFGHJ", invite) &&
		!control_link_donate_invite_clean("ABCD-EFG0", invite) && !control_link_donate_invite_clean("AB-CDEFGH", invite) &&
		!control_link_donate_invite_clean("", invite) && !control_link_donate_invite_clean("ABCD EFGH", invite));
	/* map names */
	CHECK(control_link_donate_map_valid("bloodgulch") && control_link_donate_map_valid("dangercanyon@ce") &&
		control_link_donate_map_valid("burial_mounds"));
	CHECK(!control_link_donate_map_valid("") && !control_link_donate_map_valid("@ce") &&
		!control_link_donate_map_valid("a@") && !control_link_donate_map_valid("a@b@c") &&
		!control_link_donate_map_valid("../ui") && !control_link_donate_map_valid("Blood"));
	/* addresses masked */
	snprintf(address, sizeof(address), "203.0.113.57");
	control_link_mask_address(address);
	CHECK(!strcmp(address, "203.0.113.x"));
	snprintf(address, sizeof(address), "203.0.113.57:2302");
	control_link_mask_address(address);
	CHECK(!strcmp(address, "203.0.113.x:2302"));
	snprintf(address, sizeof(address), "2001:db8:1:2:3:4:5:6");
	control_link_mask_address(address);
	CHECK(!strcmp(address, "2001:db8:1::x"));
	snprintf(address, sizeof(address), "[2001:db8:1:2::9]:2302");
	control_link_mask_address(address);
	CHECK(!strcmp(address, "[2001:db8:1::x]:2302"));
	snprintf(address, sizeof(address), "2001:db8::9");
	control_link_mask_address(address);
	CHECK(!strcmp(address, "2001:db8::x"));
	snprintf(address, sizeof(address), "fe80::1:2:3%%eth0");
	control_link_mask_address(address);
	CHECK(!strcmp(address, "fe80::1:x"));
	snprintf(address, sizeof(address), "addr#3f2a9c:2302");
	control_link_mask_address(address);
	CHECK(!strcmp(address, "addr#3f2a9c:2302"));
	snprintf(address, sizeof(address), "unknown");
	control_link_mask_address(address);
	CHECK(!strcmp(address, "unknown"));
	snprintf(address, sizeof(address), "1.2.3");
	control_link_mask_address(address);
	CHECK(!strcmp(address, "1.2.3"));
	/* (random answers: never past the arrays, never a line on its own) */
	for (index = 0; index < rounds; index++)
	{
		int length = (int)(sizeof(approved) - 1);
		int at;

		memcpy(text, approved, (size_t)length);
		for (at = 0; at < 3; at++)
			text[random_next() % (unsigned int)length] = (char)(32 + random_next() % 95);
		if (control_link_parse_poll(text, (size_t)length, &poll) && poll.has_donate)
		{
			CHECK(poll.donate.wanted_count <= CONTROL_LINK_DONATE_WANTED &&
				poll.donate.problem_count <= CONTROL_LINK_DONATE_PROBLEMS);
			CHECK(!poll.donate.line[0] || !strcmp(poll.donate.state, "approved"));
		}
		snprintf(address, sizeof(address), "%u.%u.%u.%u:%u", random_next() % 256, random_next() % 256, random_next() % 256, random_next() % 256,
			random_next() % 65536);
		control_link_mask_address(address);
		CHECK(strchr(address, 'x') != NULL);
	}
}

static void test_link_match(int rounds)
{
	static const char answer[] = "{\"commands\": [], \"match\": {\"id\": \"00112233445566778899aabbccddeeff\", "
		"\"playlist\": \"team_slayer\", \"map\": \"bloodgulch\", \"game_type\": \"team_slayer\", \"teams\": true, "
		"\"min_players\": 4, \"expires\": 1791168674, \"ticket_key\": "
		"\"d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a\", \"players\": ["
		"{\"account\": \"0123456789abcdef0123456789abcdef\", \"slot\": 0, \"team\": 0, \"players\": 2, "
		"\"kind\": \"profile\"}, "
		"{\"account\": \"fedcba9876543210fedcba9876543210\", \"slot\": 1, \"team\": 1, \"kind\": \"guest\"}], "
		"\"now\": 1791168600}, "
		"\"match_done\": \"ffeeddccbbaa99887766554433221100\"}";
	/* (RFC 8032's first test key: its seed, whose public key the answer names) */
	static const uint8_t seed[32] = {
		0x9d, 0x61, 0xb1, 0x9d, 0xef, 0xfd, 0x5a, 0x60, 0xba, 0x84, 0x4a, 0xf4, 0x92, 0xec, 0x2c, 0xc4,
		0x44, 0x49, 0xc5, 0x69, 0x7b, 0x32, 0x69, 0x19, 0x70, 0x3b, 0xac, 0x03, 0x1c, 0xae, 0x7f, 0x60 };
	static const uint8_t server[8] = { 0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef };
	static struct control_link_poll poll;
	struct control_link_ticket ticket, read;
	uint8_t bytes[CONTROL_LINK_TICKET_BYTES];
	char text[1400];
	int index;

	CHECK(control_link_parse_poll(answer, sizeof(answer) - 1, &poll) && poll.has_match && !poll.match_refused);
	CHECK(!strcmp(poll.match.id, "00112233445566778899aabbccddeeff") && !strcmp(poll.match.map, "bloodgulch") &&
		poll.match.teams && poll.match.minimum_players == 4 && poll.match.player_count == 2 &&
		poll.match.players[0].players == 2 && poll.match.players[0].team == 0 && poll.match.players[1].players == 1 &&
		poll.match.players[1].slot == 1 && poll.match.expires == 1791168674);
	/* (newer sites: whose each slot is, and the site's clock) */
	CHECK(poll.match.players[0].profile && !poll.match.players[1].profile && poll.match.site_time == 1791168600);
	CHECK(!strcmp(poll.match_done, "ffeeddccbbaa99887766554433221100") && !poll.match_cancel[0]);
	/* (an older site's: no bots) */
	CHECK(poll.match.bots == 0);
	/* (newer sites) a match started short: the bots the server adds */
	snprintf(text, sizeof(text), "%.*s\"bots\": 6, %s", (int)(strstr(answer, "\"now\"") - answer), answer,
		strstr(answer, "\"now\""));
	CHECK(control_link_parse_poll(text, strlen(text), &poll) && poll.has_match && poll.match.bots == 6);
	snprintf(text, sizeof(text), "%.*s\"bots\": 99, %s", (int)(strstr(answer, "\"now\"") - answer), answer,
		strstr(answer, "\"now\""));
	CHECK(control_link_parse_poll(text, strlen(text), &poll) && !poll.has_match && poll.match_refused);
	/* (an older site's: no veto) */
	CHECK(control_link_parse_poll(answer, sizeof(answer) - 1, &poll) && poll.match.vetoes == 0 &&
		poll.match.pick_count == 0);
	/* (newer sites) a playlist's veto: its vetoes (no more than the picks), seconds, share and picks */
	snprintf(text, sizeof(text), "%.*s\"veto\": {\"vetoes\": 3, \"seconds\": 12, \"picks\": [{\"map\": "
		"\"prisoner\", \"game_type\": \"slayer\"}, {\"map\": \"wizard\", \"game_type\": \"ctf\"}]}, %s",
		(int)(strstr(answer, "\"now\"") - answer), answer, strstr(answer, "\"now\""));
	CHECK(control_link_parse_poll(text, strlen(text), &poll) && poll.has_match && poll.match.vetoes == 2 &&
		poll.match.veto_seconds == 12 && poll.match.veto_percent == 51 && poll.match.pick_count == 2 &&
		!strcmp(poll.match.pick_maps[1], "wizard") && !strcmp(poll.match.pick_game_types[1], "ctf"));
	/* (a veto that doesn't read: the match stands, without one) */
	snprintf(text, sizeof(text), "%.*s\"veto\": {\"vetoes\": 1, \"percent\": 0, \"picks\": [{\"map\": "
		"\"prisoner\", \"game_type\": \"slayer\"}]}, %s",
		(int)(strstr(answer, "\"now\"") - answer), answer, strstr(answer, "\"now\""));
	CHECK(control_link_parse_poll(text, strlen(text), &poll) && poll.has_match && poll.match.vetoes == 0);
	snprintf(text, sizeof(text), "%.*s\"veto\": {\"vetoes\": 1, \"picks\": [{\"map\": \"pri soner\", "
		"\"game_type\": \"slayer\"}]}, %s",
		(int)(strstr(answer, "\"now\"") - answer), answer, strstr(answer, "\"now\""));
	CHECK(control_link_parse_poll(text, strlen(text), &poll) && poll.has_match && poll.match.vetoes == 0 &&
		poll.match.pick_count == 0);
	/* (an older site's: no loadout, the game type's own weapons; newer sites: the battle rifle start, and a
	loadout that is not a word is the game type's own, the match still taken) */
	CHECK(control_link_parse_poll(answer, sizeof(answer) - 1, &poll) && poll.has_match && !poll.match.loadout[0]);
	snprintf(text, sizeof(text), "%.*s\"loadout\": \"br\", %s", (int)(strstr(answer, "\"now\"") - answer), answer,
		strstr(answer, "\"now\""));
	CHECK(control_link_parse_poll(text, strlen(text), &poll) && poll.has_match && !strcmp(poll.match.loadout, "br"));
	snprintf(text, sizeof(text), "%.*s\"loadout\": \"two words\", %s", (int)(strstr(answer, "\"now\"") - answer), answer,
		strstr(answer, "\"now\""));
	CHECK(control_link_parse_poll(text, strlen(text), &poll) && poll.has_match && !poll.match.loadout[0]);
	snprintf(text, sizeof(text), "%.*s\"loadout\": 7, %s", (int)(strstr(answer, "\"now\"") - answer), answer,
		strstr(answer, "\"now\""));
	CHECK(control_link_parse_poll(text, strlen(text), &poll) && poll.has_match && !poll.match.loadout[0]);
	/* (a reservation that is not right is left out; the rest of the answer stands) */
	snprintf(text, sizeof(text), "{\"commands\": [], \"match\": {\"id\": \"x\"}, \"match_cancel\": "
		"\"00112233445566778899aabbccddeeff\"}");
	CHECK(control_link_parse_poll(text, strlen(text), &poll) && !poll.has_match && poll.match_refused &&
		!strcmp(poll.match_cancel, "00112233445566778899aabbccddeeff"));
	snprintf(text, sizeof(text), "%s", answer);
	memcpy(strstr(text, "\"slot\": 1"), "\"slot\": 0", 9);
	CHECK(control_link_parse_poll(text, strlen(text), &poll) && !poll.has_match);
	CHECK(control_link_parse_poll("{\"commands\": []}", 16, &poll) && !poll.has_match && !poll.match_refused);
	/* tickets */
	CHECK(control_link_parse_poll(answer, sizeof(answer) - 1, &poll) && poll.has_match);
	memset(&ticket, 0, sizeof(ticket));
	ticket.players = 2;
	ticket.team = 0;
	ticket.slot = 0;
	ticket.issued = 1791168000;
	ticket.expires = 1791168120;
	memcpy(ticket.match, "\x00\x11\x22\x33\x44\x55\x66\x77\x88\x99\xaa\xbb\xcc\xdd\xee\xff", 16);
	memcpy(ticket.server, server, 8);
	memcpy(ticket.account, "\x01\x23\x45\x67\x89\xab\xcd\xef\x01\x23\x45\x67\x89\xab\xcd\xef", 16);
	control_link_sign_ticket(&ticket, seed, bytes);
	CHECK(control_link_check_ticket(bytes, &poll.match, "s0123456789abcdef", 1791168010, &read) ==
		CONTROL_LINK_TICKET_GOOD && read.slot == 0 && read.players == 2 && read.team == 0 && read.profile);
	CHECK(control_link_check_ticket(bytes, &poll.match, "s0123456789abcdee", 1791168010, &read) ==
		CONTROL_LINK_TICKET_OTHER_SERVER);
	/* (a clock a little apart: taken up to CONTROL_LINK_TICKET_SKEW past) */
	CHECK(control_link_check_ticket(bytes, &poll.match, "s0123456789abcdef", 1791168120 + CONTROL_LINK_TICKET_SKEW - 1,
		&read) == CONTROL_LINK_TICKET_GOOD);
	CHECK(control_link_check_ticket(bytes, &poll.match, "s0123456789abcdef", 1791168120 + CONTROL_LINK_TICKET_SKEW,
		&read) == CONTROL_LINK_TICKET_EXPIRED);
	CHECK(control_link_check_ticket(bytes, &poll.match, "s0123456789abcdef", 1791168000 - 301, &read) ==
		CONTROL_LINK_TICKET_EXPIRED);
	bytes[100] ^= 1;
	CHECK(control_link_check_ticket(bytes, &poll.match, "s0123456789abcdef", 1791168010, &read) ==
		CONTROL_LINK_TICKET_NOT_SIGNED);
	/* (another slot's account, and more players than reserved) */
	ticket.slot = 1;
	control_link_sign_ticket(&ticket, seed, bytes);
	CHECK(control_link_check_ticket(bytes, &poll.match, "s0123456789abcdef", 1791168010, &read) ==
		CONTROL_LINK_TICKET_NOT_RESERVED);
	ticket.slot = 0;
	ticket.players = 3;
	control_link_sign_ticket(&ticket, seed, bytes);
	CHECK(control_link_check_ticket(bytes, &poll.match, "s0123456789abcdef", 1791168010, &read) ==
		CONTROL_LINK_TICKET_NOT_RESERVED);
	ticket.players = 1;
	ticket.match[0] ^= 1;
	control_link_sign_ticket(&ticket, seed, bytes);
	CHECK(control_link_check_ticket(bytes, &poll.match, "s0123456789abcdef", 1791168010, &read) ==
		CONTROL_LINK_TICKET_OTHER_MATCH);
	memcpy(bytes, "CMTX", 4);
	CHECK(control_link_check_ticket(bytes, &poll.match, "s0123456789abcdef", 1791168010, &read) ==
		CONTROL_LINK_TICKET_MALFORMED);
	for (index = 0; index < rounds; index++)
	{
		int at;

		for (at = 0; at < CONTROL_LINK_TICKET_BYTES; at++)
			bytes[at] = (uint8_t)random_next();
		if (index & 1)
			memcpy(bytes, "CMTK\x01", 5);
		CHECK(control_link_check_ticket(bytes, &poll.match, "s0123456789abcdef", 1791168010, &read) !=
			CONTROL_LINK_TICKET_GOOD);
	}
}

/* matchmaking: who gets how long for a ticket or a proof, and who is a
no-show */
static void test_match_admission(void)
{
	/* (a server as big as the match, 8 on 8: a joiner's own place is in the
	game before its ticket comes, and is never counted against it) */
	CHECK(!control_link_match_crowded(8, 1, 1, 8));
	CHECK(!control_link_match_crowded(8, 8, 1, 1));
	CHECK(!control_link_match_crowded(16, 16, 8, 8));
	CHECK(!control_link_match_crowded(16, 9, 2, 1));
	/* (full, and more ticketless players than open reserved places: some
	are not the match's) */
	CHECK(control_link_match_crowded(8, 8, 2, 1));
	CHECK(control_link_match_crowded(8, 8, 1, 0));
	/* (7 admitted on 8, a ticketless intruder in the last place: the 8th
	player is shut out, so the intruder gets the short wait) */
	CHECK(control_link_match_full(8, 8, 1));
	CHECK(!control_link_match_full(8, 7, 1));
	CHECK(!control_link_match_full(8, 8, 0));
	CHECK(control_link_match_ticket_wait(0, 0, 0) == CONTROL_LINK_MATCH_TICKET_WAIT);
	CHECK(control_link_match_ticket_wait(1, 0, 0) == CONTROL_LINK_MATCH_PLAYING_WAIT);
	CHECK(control_link_match_ticket_wait(0, 1, 0) == CONTROL_LINK_MATCH_FULL_WAIT);
	CHECK(control_link_match_ticket_wait(0, 1, 1) == CONTROL_LINK_MATCH_REFUSED_WAIT);
	CHECK(control_link_match_ticket_wait(0, 0, 1) == CONTROL_LINK_MATCH_REFUSED_WAIT);
	/* (the full wait outlasts a lost first ticket: the client sends it again
	at half a second, three times, after WELCOME) */
	CHECK(CONTROL_LINK_MATCH_FULL_WAIT < CONTROL_LINK_MATCH_TICKET_WAIT && CONTROL_LINK_MATCH_FULL_WAIT >= 5000);
	/* (a profile's ticket: the proof gap is 10 s, so one lost proof is
	never the end; a machine dropped before for no proof gets one gap) */
	CHECK(control_link_match_identity_wait(0) >= 2 * 10000 + 5000);
	CHECK(control_link_match_identity_wait(1) > 10000 && control_link_match_identity_wait(1) < control_link_match_identity_wait(0));
	CHECK(control_link_match_pending(0, 0, 0, 10001, 0) == CONTROL_LINK_MATCH_PENDING_WAIT);
	CHECK(control_link_match_pending(0, 0, 0, (unsigned int)CONTROL_LINK_MATCH_IDENTITY_WAIT, 0) == CONTROL_LINK_MATCH_PENDING_NOT_VERIFIED);
	CHECK(control_link_match_pending(0, 0, 0, (unsigned int)CONTROL_LINK_MATCH_REFUSED_IDENTITY_WAIT, 1) ==
		CONTROL_LINK_MATCH_PENDING_NOT_VERIFIED);
	CHECK(control_link_match_pending(0, 1, 1, 5, 0) == CONTROL_LINK_MATCH_PENDING_ADMIT);
	CHECK(control_link_match_pending(0, 1, 0, 5, 0) == CONTROL_LINK_MATCH_PENDING_OTHER_ACCOUNT);
	/* (its slot taken by another machine meanwhile: dropped at once, even
	verified) */
	CHECK(control_link_match_pending(1, 0, 0, 0, 0) == CONTROL_LINK_MATCH_PENDING_SLOT_TAKEN);
	CHECK(control_link_match_pending(1, 1, 1, 0, 0) == CONTROL_LINK_MATCH_PENDING_SLOT_TAKEN);
	/* (no-shows: only after the whole wait, never for a player kept out) */
	/* (a match still filling takes later players: every one taken kept,
	more of them, within the most) */
	CHECK(control_link_match_grows(1, 1, 2, 2, 3, 3, 16));
	CHECK(!control_link_match_grows(0, 1, 2, 2, 3, 3, 16));
	CHECK(!control_link_match_grows(1, 0, 2, 2, 3, 3, 16));
	CHECK(!control_link_match_grows(1, 1, 1, 2, 3, 3, 16));
	CHECK(!control_link_match_grows(1, 1, 2, 2, 2, 2, 16));
	CHECK(!control_link_match_grows(1, 1, 2, 2, 17, 17, 32));
	CHECK(!control_link_match_grows(1, 1, 2, 2, 3, 9, 8));
	CHECK(control_link_match_no_show(0, 1, 0));
	CHECK(!control_link_match_no_show(1, 1, 0));
	CHECK(!control_link_match_no_show(0, 0, 0));
	CHECK(!control_link_match_no_show(0, 1, 1));
}

/* the room as the server's wait notes it each frame, before anyone is
dropped (server_matchmaking.c's note_room, then the drops) */
static void room_frames(struct control_link_match_room *room, unsigned int *now, unsigned int milliseconds,
	int maximum, int players, int unticketed, const int *open)
{
	int open_places = 0, slot;
	unsigned int end = *now + milliseconds;

	for (slot = 0; slot < CONTROL_LINK_MATCH_ROOM_SLOTS; slot++)
		open_places += open[slot];
	for (; *now < end; *now += 33)
	{
		int crowded = control_link_match_crowded(maximum, players, unticketed, open_places);

		control_link_match_note_room(room, control_link_match_full(maximum, players, open_places), crowded, *now, open,
			CONTROL_LINK_MATCH_ROOM_SLOTS);
	}
}

static void test_match_room(void)
{
	struct control_link_match_room room;
	int open[CONTROL_LINK_MATCH_ROOM_SLOTS];
	unsigned int now = 100000;
	int round;

	/* (8 for 8, 7 in; the 8th, slot 7, joins without a ticket for the full
	wait and is dropped: 5 s is no reason to spare anyone) */
	memset(&room, 0, sizeof(room));
	memset(open, 0, sizeof(open));
	open[7] = 1;
	room_frames(&room, &now, CONTROL_LINK_MATCH_FULL_WAIT, 8, 8, 1, open);
	room_frames(&room, &now, 10000, 8, 7, 0, open);
	CHECK(!control_link_match_kept_out(&room, 7));
	CHECK(control_link_match_no_show(0, 1, control_link_match_kept_out(&room, 7)));
	/* (and again: three spells of the full wait stay under the room's
	limit; a fourth passes it, and only the place that was open is spared,
	never the others) */
	for (round = 0; round < 2; round++)
	{
		room_frames(&room, &now, CONTROL_LINK_MATCH_FULL_WAIT, 8, 8, 1, open);
		room_frames(&room, &now, 10000, 8, 7, 0, open);
	}
	CHECK(!control_link_match_kept_out(&room, 7));
	room_frames(&room, &now, CONTROL_LINK_MATCH_FULL_WAIT, 8, 8, 1, open);
	CHECK(control_link_match_kept_out(&room, 7));
	CHECK(!control_link_match_kept_out(&room, 6) && !control_link_match_kept_out(&room, 0));
	/* (crowded: a mass join without tickets on a bigger server; those
	machines are dropped at once, and the full game counts for nothing, the
	whole wait long) */
	memset(&room, 0, sizeof(room));
	memset(open, 0, sizeof(open));
	open[2] = open[3] = 1;
	room_frames(&room, &now, 45000, 16, 16, 12, open);
	CHECK(!control_link_match_kept_out(&room, 2) && !control_link_match_kept_out(&room, 3));
	/* (an intruder holding the last place the whole wait: the player of
	that place is spared, the others who never came are not) */
	memset(&room, 0, sizeof(room));
	memset(open, 0, sizeof(open));
	open[5] = 1;
	room_frames(&room, &now, 30000, 8, 8, 1, open);
	CHECK(control_link_match_kept_out(&room, 5) && !control_link_match_kept_out(&room, 4));
	/* (a gap between frames, as a stall: counted a second at most) */
	memset(&room, 0, sizeof(room));
	control_link_match_note_room(&room, 1, 0, 1000, open, CONTROL_LINK_MATCH_ROOM_SLOTS);
	control_link_match_note_room(&room, 1, 0, 61000, open, CONTROL_LINK_MATCH_ROOM_SLOTS);
	CHECK(room.held[5] == 1000);
	/* (not full: the spell ends, the next starts from nothing) */
	control_link_match_note_room(&room, 0, 0, 62000, open, CONTROL_LINK_MATCH_ROOM_SLOTS);
	CHECK(room.last == 0);
	control_link_match_note_room(&room, 1, 0, 90000, open, CONTROL_LINK_MATCH_ROOM_SLOTS);
	CHECK(room.held[5] == 1000);
}

int main(int argc, char **argv)
{
	int rounds = argc > 1 ? atoi(argv[1]) : 5000;

	test_command_line();
	fuzz_command_line(rounds);
	test_requests();
	fuzz_requests(rounds);
	test_credentials();
	test_limiter();
	test_log();
	test_web_requests();
	test_sessions();
	test_web_headers();
	test_web_files();
	test_hosts();
	test_roles();
	test_accounts();
	test_fields();
	test_server_config(rounds);
	test_gametype_files(rounds);
	test_link(rounds);
	test_roles_cache(rounds);
	test_link_extras(rounds);
	test_link_match(rounds / 10 + 1);
	test_link_donate(rounds / 10 + 1);
	test_match_admission();
	test_match_room();
	test_names();
	test_name_words();
	test_name_rules();
	printf("%d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
