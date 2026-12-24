/* tools/test_bgfx_backend_order.py's program: port/linux/src/
bgfx_backend_order.h's order for a display.renderer value, printed as the
backends' words, one line; and the record of starts that did not get going:
a line's place and backend, or a backend's places after its note is found
that many times in a row.

	bgfx_backend_order_test <renderer> <windows 0|1> <bgfx's OpenGL 0|1>
	bgfx_backend_order_test record <line>
	bgfx_backend_order_test notes <count> */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bgfx_backend_order.h"

static const char *const words[NUMBER_OF_BG_BACKENDS] = { "vulkan", "d3d11", "d3d12", "gl" };
static const char *const places[] = { "none", "once", "left_out" };

int main(int argc, char **argv)
{
	int chain[NUMBER_OF_BG_BACKENDS], count, index;

	if (argc == 3 && strcmp(argv[1], "record") == 0)
	{
		int backend = -1, state = bg_record_line(argv[2], words, &backend);

		printf("%s %s\n", places[state], backend >= 0 ? words[backend] : "-");
		return 0;
	}
	if (argc == 3 && strcmp(argv[1], "notes") == 0)
	{
		int state = _bg_record_none;

		for (index = 0; index < atoi(argv[2]); index++)
		{
			state = bg_record_after_note(state);
			printf("%s%s", index ? " " : "", places[state]);
		}
		printf("\n");
		return 0;
	}
	if (argc != 4)
		return 2;
	count = bg_backend_chain(argv[1], atoi(argv[2]), atoi(argv[3]), chain);
	for (index = 0; index < count; index++)
		printf("%s%s", index ? " " : "", words[chain[index]]);
	printf("\n");
	return 0;
}
