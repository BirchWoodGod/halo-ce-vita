/* tools/test_bgfx_backend_order.py's program: port/linux/src/
bgfx_backend_order.h's order for a display.renderer value, printed as the
backends' words, one line.

	bgfx_backend_order_test <renderer> <windows 0|1> <bgfx's OpenGL 0|1> */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bgfx_backend_order.h"

static const char *const words[NUMBER_OF_BG_BACKENDS] = { "vulkan", "d3d11", "d3d12", "gl" };

int main(int argc, char **argv)
{
	int chain[NUMBER_OF_BG_BACKENDS], count, index;

	if (argc != 4)
		return 2;
	count = bg_backend_chain(argv[1], atoi(argv[2]), atoi(argv[3]), chain);
	for (index = 0; index < count; index++)
		printf("%s%s", index ? " " : "", words[chain[index]]);
	printf("\n");
	return 0;
}
