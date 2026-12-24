/*
VA_LOADER.C

libva's functions, as FFmpeg's VAAPI calls them (the clips' H.264 encoder
on Linux, capture_clips_vaapi.c), each one the system's own from
libva.so.2 and libva-drm.so.2, looked up the first time any of them is
called. The game links to this instead of libva, so it starts on a system
without libva; there, or where a function is newer than the system's
libva, the call fails as a driver without it would
(VA_STATUS_ERROR_UNIMPLEMENTED, or no display: clips are not on this
system), but for vaMapBuffer2, libva 2.21's, which is vaMapBuffer before it
as in libva itself.

Not one of the platform layer's units: tools/ffmpeg_build.py builds it into
the archive FFmpeg's configure and the game's link take in libva's place,
against libva's own headers (MIT, from its release tarball).
*/

#include <va/va.h>
#include <va/va_drm.h>
#include <va/va_str.h>

#include <dlfcn.h>
#include <pthread.h>
#include <stddef.h>

/* (the tests' stand-ins: tools/test_clips_vaapi.py) */
#ifndef VA_LOADER_LIBVA
#define VA_LOADER_LIBVA "libva.so.2"
#endif
#ifndef VA_LOADER_LIBVA_DRM
#define VA_LOADER_LIBVA_DRM "libva-drm.so.2"
#endif

/* the functions that return a status: their name, parameters and
arguments */
#define VA_STATUS_FUNCTIONS(X) \
	X(vaInitialize, (VADisplay dpy, int *major_version, int *minor_version), (dpy, major_version, minor_version)) \
	X(vaTerminate, (VADisplay dpy), (dpy)) \
	X(vaSetDriverName, (VADisplay dpy, char *driver_name), (dpy, driver_name)) \
	X(vaQueryConfigProfiles, (VADisplay dpy, VAProfile *profile_list, int *num_profiles), \
		(dpy, profile_list, num_profiles)) \
	X(vaQueryConfigEntrypoints, (VADisplay dpy, VAProfile profile, VAEntrypoint *entrypoint_list, \
		int *num_entrypoints), (dpy, profile, entrypoint_list, num_entrypoints)) \
	X(vaGetConfigAttributes, (VADisplay dpy, VAProfile profile, VAEntrypoint entrypoint, \
		VAConfigAttrib *attrib_list, int num_attribs), (dpy, profile, entrypoint, attrib_list, num_attribs)) \
	X(vaCreateConfig, (VADisplay dpy, VAProfile profile, VAEntrypoint entrypoint, VAConfigAttrib *attrib_list, \
		int num_attribs, VAConfigID *config_id), (dpy, profile, entrypoint, attrib_list, num_attribs, config_id)) \
	X(vaDestroyConfig, (VADisplay dpy, VAConfigID config_id), (dpy, config_id)) \
	X(vaQuerySurfaceAttributes, (VADisplay dpy, VAConfigID config, VASurfaceAttrib *attrib_list, \
		unsigned int *num_attribs), (dpy, config, attrib_list, num_attribs)) \
	X(vaCreateSurfaces, (VADisplay dpy, unsigned int format, unsigned int width, unsigned int height, \
		VASurfaceID *surfaces, unsigned int num_surfaces, VASurfaceAttrib *attrib_list, unsigned int num_attribs), \
		(dpy, format, width, height, surfaces, num_surfaces, attrib_list, num_attribs)) \
	X(vaDestroySurfaces, (VADisplay dpy, VASurfaceID *surfaces, int num_surfaces), (dpy, surfaces, num_surfaces)) \
	X(vaCreateContext, (VADisplay dpy, VAConfigID config_id, int picture_width, int picture_height, int flag, \
		VASurfaceID *render_targets, int num_render_targets, VAContextID *context), \
		(dpy, config_id, picture_width, picture_height, flag, render_targets, num_render_targets, context)) \
	X(vaDestroyContext, (VADisplay dpy, VAContextID context), (dpy, context)) \
	X(vaCreateBuffer, (VADisplay dpy, VAContextID context, VABufferType type, unsigned int size, \
		unsigned int num_elements, void *data, VABufferID *buf_id), \
		(dpy, context, type, size, num_elements, data, buf_id)) \
	X(vaMapBuffer, (VADisplay dpy, VABufferID buf_id, void **pbuf), (dpy, buf_id, pbuf)) \
	X(vaUnmapBuffer, (VADisplay dpy, VABufferID buf_id), (dpy, buf_id)) \
	X(vaDestroyBuffer, (VADisplay dpy, VABufferID buffer_id), (dpy, buffer_id)) \
	X(vaAcquireBufferHandle, (VADisplay dpy, VABufferID buf_id, VABufferInfo *buf_info), (dpy, buf_id, buf_info)) \
	X(vaReleaseBufferHandle, (VADisplay dpy, VABufferID buf_id), (dpy, buf_id)) \
	X(vaExportSurfaceHandle, (VADisplay dpy, VASurfaceID surface_id, uint32_t mem_type, uint32_t flags, \
		void *descriptor), (dpy, surface_id, mem_type, flags, descriptor)) \
	X(vaBeginPicture, (VADisplay dpy, VAContextID context, VASurfaceID render_target), \
		(dpy, context, render_target)) \
	X(vaRenderPicture, (VADisplay dpy, VAContextID context, VABufferID *buffers, int num_buffers), \
		(dpy, context, buffers, num_buffers)) \
	X(vaEndPicture, (VADisplay dpy, VAContextID context), (dpy, context)) \
	X(vaSyncSurface, (VADisplay dpy, VASurfaceID render_target), (dpy, render_target)) \
	X(vaSyncBuffer, (VADisplay dpy, VABufferID buf_id, uint64_t timeout_ns), (dpy, buf_id, timeout_ns)) \
	X(vaQueryImageFormats, (VADisplay dpy, VAImageFormat *format_list, int *num_formats), \
		(dpy, format_list, num_formats)) \
	X(vaCreateImage, (VADisplay dpy, VAImageFormat *format, int width, int height, VAImage *image), \
		(dpy, format, width, height, image)) \
	X(vaDestroyImage, (VADisplay dpy, VAImageID image), (dpy, image)) \
	X(vaDeriveImage, (VADisplay dpy, VASurfaceID surface, VAImage *image), (dpy, surface, image)) \
	X(vaGetImage, (VADisplay dpy, VASurfaceID surface, int x, int y, unsigned int width, unsigned int height, \
		VAImageID image), (dpy, surface, x, y, width, height, image)) \
	X(vaPutImage, (VADisplay dpy, VASurfaceID surface, VAImageID image, int src_x, int src_y, \
		unsigned int src_width, unsigned int src_height, int dest_x, int dest_y, unsigned int dest_width, \
		unsigned int dest_height), \
		(dpy, surface, image, src_x, src_y, src_width, src_height, dest_x, dest_y, dest_width, dest_height))

/* the others: their type, name, parameters, arguments and what they give
without libva */
#define VA_OTHER_FUNCTIONS(X) \
	X(int, vaMaxNumProfiles, (VADisplay dpy), (dpy), 0) \
	X(int, vaMaxNumEntrypoints, (VADisplay dpy), (dpy), 0) \
	X(int, vaMaxNumImageFormats, (VADisplay dpy), (dpy), 0) \
	X(const char *, vaQueryVendorString, (VADisplay dpy), (dpy), NULL) \
	X(VAMessageCallback, vaSetErrorCallback, (VADisplay dpy, VAMessageCallback callback, void *user_context), \
		(dpy, callback, user_context), NULL) \
	X(VAMessageCallback, vaSetInfoCallback, (VADisplay dpy, VAMessageCallback callback, void *user_context), \
		(dpy, callback, user_context), NULL) \
	X(const char *, vaErrorStr, (VAStatus error_status), (error_status), "unknown libva error") \
	X(const char *, vaProfileStr, (VAProfile profile), (profile), "<unknown profile>") \
	X(const char *, vaEntrypointStr, (VAEntrypoint entrypoint), (entrypoint), "<unknown entrypoint>")

#define VA_STATUS_POINTER(name, parameters, arguments) VAStatus (*name) parameters;
#define VA_OTHER_POINTER(type, name, parameters, arguments, missing) type (*name) parameters;

static pthread_once_t va_once = PTHREAD_ONCE_INIT;

static struct
{
	int loaded;
	VA_STATUS_FUNCTIONS(VA_STATUS_POINTER)
	VA_OTHER_FUNCTIONS(VA_OTHER_POINTER)
	VAStatus (*vaMapBuffer2)(VADisplay dpy, VABufferID buf_id, void **pbuf, uint32_t flags);
	VADisplay (*vaGetDisplayDRM)(int fd);
} va;

/* (a symbol's address as the pointer it is kept in: dlsym's void * to a
function's pointer, which C leaves to the system, POSIX's way) */
#define VA_FIND(library, name) (*(void **)&va.name = dlsym(library, #name))
#define VA_STATUS_FIND(name, parameters, arguments) VA_FIND(libva, name);
#define VA_OTHER_FIND(type, name, parameters, arguments, missing) VA_FIND(libva, name);

static void va_load(void)
{
	void *libva = dlopen(VA_LOADER_LIBVA, RTLD_NOW | RTLD_LOCAL);
	void *libva_drm = libva ? dlopen(VA_LOADER_LIBVA_DRM, RTLD_NOW | RTLD_LOCAL) : NULL;

	/* (both or neither: a display comes only from libva-drm) */
	if (!libva_drm)
	{
		if (libva)
			dlclose(libva);
		return;
	}
	VA_STATUS_FUNCTIONS(VA_STATUS_FIND)
	VA_OTHER_FUNCTIONS(VA_OTHER_FIND)
	VA_FIND(libva, vaMapBuffer2);
	VA_FIND(libva_drm, vaGetDisplayDRM);
	/* (a libva without its first function is not one) */
	va.loaded = va.vaInitialize && va.vaGetDisplayDRM;
}

/* (capture_clips_vaapi.c's) */
int va_loader_loaded(void);

int va_loader_loaded(void)
{
	pthread_once(&va_once, va_load);
	return va.loaded;
}

#define VA_STATUS_CALL(name, parameters, arguments) \
	VAStatus name parameters \
	{ \
		return va_loader_loaded() && va.name ? va.name arguments : VA_STATUS_ERROR_UNIMPLEMENTED; \
	}
#define VA_OTHER_CALL(type, name, parameters, arguments, missing) \
	type name parameters \
	{ \
		return va_loader_loaded() && va.name ? va.name arguments : missing; \
	}

VA_STATUS_FUNCTIONS(VA_STATUS_CALL)
VA_OTHER_FUNCTIONS(VA_OTHER_CALL)

/* (libva 2.21's, which FFmpeg maps images with: before it, vaMapBuffer, as
libva itself does for a driver without it) */
VAStatus vaMapBuffer2(VADisplay dpy, VABufferID buf_id, void **pbuf, uint32_t flags)
{
	if (!va_loader_loaded())
		return VA_STATUS_ERROR_UNIMPLEMENTED;
	if (va.vaMapBuffer2)
		return va.vaMapBuffer2(dpy, buf_id, pbuf, flags);
	return va.vaMapBuffer ? va.vaMapBuffer(dpy, buf_id, pbuf) : VA_STATUS_ERROR_UNIMPLEMENTED;
}

VADisplay vaGetDisplayDRM(int fd)
{
	return va_loader_loaded() ? va.vaGetDisplayDRM(fd) : NULL;
}
