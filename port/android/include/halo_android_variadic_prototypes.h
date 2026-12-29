/*
HALO_ANDROID_VARIADIC_PROTOTYPES.H

Force-included by the Switch port's ILP32 guest build into the game files
that call these variadic functions without a prototype in scope (the
manifest's variadic-prototypes tag: VARIADIC_PROTOTYPE_FILES in
tools/android_build.py). x86 passes every argument on the stack either way,
but the guest's calling convention (Darwin's arm64) passes variadic
arguments on the stack and the others in registers, so such a call must see
the real prototype.
*/

#ifndef __HALO_ANDROID_VARIADIC_PROTOTYPES_H
#define __HALO_ANDROID_VARIADIC_PROTOTYPES_H

union real_argb_color;

void error(short priority, const char *format, ...);
void console_printf(unsigned char clear, char const *format, ...);
void terminal_printf(union real_argb_color const *color, char const *format, ...);

#endif
