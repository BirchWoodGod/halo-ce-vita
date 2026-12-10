/*
MINOR_FIXTURE_BACKEND.H

The stub backend, and for minor_fixture.c's newer backend the later minor
version's call (RD_FIXTURE_DEFINES_LATER_CALL)
*/

#include "stub_backend.h"

#if RD_BACKEND_MINOR >= RD_INTERFACE_MINOR && defined(RD_FIXTURE_DEFINES_LATER_CALL)
RD_API void rd_fixture_later_call(int value)
{
	(void)value;
}
#endif
