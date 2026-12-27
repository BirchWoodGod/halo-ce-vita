/* platform.h's few calls port_mods.c and port_assets.c make, without its
XDK side, for mod_assets_test.c (tools/test_mod_assets.py) */
#ifndef MOD_ASSETS_PLATFORM_H
#define MOD_ASSETS_PLATFORM_H

void platform_log(const char *format, ...) __attribute__((format(printf, 1, 2)));
const char *platform_data_root(void);
int platform_is_contiguous(const void *address);
void memory_watch_prepare_write(void *address, unsigned long size);

#endif
