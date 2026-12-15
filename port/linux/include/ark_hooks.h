/*
ARK_HOOKS.H

(port) The engine's calls into Project Ark (port/linux/game/ark_mode.c), each
written on a line of the engine's own:

	ARK(code)                    the code with the mode, nothing without it
	ARK_ELSE(with_mode, without) a value: with_mode with the mode built in (it
	                             asks whether the mode is on itself), else
	                             without, the engine's own

Without HALO_ARK (every build but configure.py --ark) each is nothing, or the
engine's own value, and adds no line: every unit compiles line for line as it
did, its asserts' and the debug memory's line numbers unchanged, which
tools/port_neutrality_check.py proves. A hook that needs more than a line
goes in the mode's own units, called from one line here.

Read by every build, the consoles' too (halo_port_limits.h, which each
build's prefix header reads), so a hook in the shared code compiles
everywhere. tools/test_ark_hooks.py checks that each macro has its twin below
and that each hook is on one line.
*/

#ifndef __ARK_HOOKS_H
#define __ARK_HOOKS_H

#ifdef HALO_ARK

#define ARK(...) __VA_ARGS__
#define ARK_ELSE(with_mode, without) (with_mode)

#else

#define ARK(...)
#define ARK_ELSE(with_mode, without) without

#endif

#endif /* __ARK_HOOKS_H */
