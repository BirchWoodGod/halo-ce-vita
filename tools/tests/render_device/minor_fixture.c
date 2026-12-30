/*
MINOR_FIXTURE.C

tools/test_render_device.py's fixture for a later minor version: it builds
this against a copy of render_device.h whose minor version is one more, with
one call added as a later minor version's calls are
(rd_fixture_later_call, inside "#if RD_BACKEND_MINOR >= that minor"). Then:

- a backend of the older minor version builds, warning-free;
- a backend of the newer one that doesn't define the call fails;
- one that does builds;
- game code calling the call outside the same #if fails for an older
  backend.
*/

#include "rasterizer/render_device.h"

void rd_fixture_game(void);
void rd_fixture_game(void)
{
#if defined(RD_FIXTURE_UNGATED_CALL) || RD_BACKEND_MINOR >= RD_INTERFACE_MINOR
	rd_fixture_later_call(1);
#endif
}
