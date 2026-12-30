/*
HOST.H

What the Android app's library (libmain.so) shares between the game's
native 64-bit code (port/android/native64) and the helpers here: the log,
the GL lookup and the Vulkan renderer's backend. See port/android/README.md.
*/

#ifndef __HALO_ANDROID_HOST_H
#define __HALO_ANDROID_HOST_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "halo_android_abi.h"

/* ---------- logging (logcat tag HOST_LOG_TAG) */

/* ChupathingyCE's, as the platform layer's log prefix (build_identity.h) */
#define HOST_LOG_TAG "chupathingyce"

void host_logf(int priority, const char *format, ...) __attribute__((format(printf, 2, 3)));
#define HOST_LOG_INFO 4
#define HOST_LOG_WARN 5
#define HOST_LOG_ERROR 6

/* ---------- the Vulkan renderer's backend (host_vk*.c; port/android/VULKAN.md) */

#include "host_vk_api.h"

/* ---------- GL (host_gl.c) */

void *host_gl_resolve(const char *name);

#endif
