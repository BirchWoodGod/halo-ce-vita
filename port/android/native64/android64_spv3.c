/*
ANDROID64_SPV3.C

SPV3's install on the phone: the app's import (Spv3Installer.java) hands
the release zip the player picked with the system's file picker to the
desktop's installer (port/common/modes/spv3/host/spv3_installer.c), which checks it and
writes SPV3's maps into assets_halo/spv3 and its Lua scripts into lua/spv3
of the data folder, as the setup screen does on a computer. The zip is read
where it is, through the descriptor the picker gave (SPV3_DESCRIPTOR_PREFIX:
the file behind it is the system's, which the app can't open by its path),
never copied first: it is about 4.8 GB.

The install runs on the caller's thread (the app's, not the game's: the game
may not be running). Its progress is kept here for the app to ask for, and
Cancel stops it at its next chunk.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <jni.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "../../linux/src/spv3_installer.h"

static pthread_mutex_t spv3_lock = PTHREAD_MUTEX_INITIALIZER;
static char spv3_file[256];
static unsigned long long spv3_done, spv3_total;

static void spv3_progress(void *context, const char *file, unsigned long long done, unsigned long long total)
{
	(void)context;
	pthread_mutex_lock(&spv3_lock);
	snprintf(spv3_file, sizeof(spv3_file), "%s", file ? file : "");
	spv3_done = done;
	spv3_total = total;
	pthread_mutex_unlock(&spv3_lock);
}

/* whether the file behind the descriptor is SPV3's release zip */
JNIEXPORT jboolean JNICALL Java_com_halo_decomp_Spv3Installer_nativeIsRelease(JNIEnv *env, jclass cls, jint descriptor)
{
	char path[64];

	(void)env;
	(void)cls;
	snprintf(path, sizeof(path), SPV3_DESCRIPTOR_PREFIX "%d", (int)descriptor);
	return spv3_installer_is_release(path) ? JNI_TRUE : JNI_FALSE;
}

/* installs from the zip behind the descriptor into destination (the data
folder): NULL once it is done, else the line for the player */
JNIEXPORT jstring JNICALL Java_com_halo_decomp_Spv3Installer_nativeInstall(JNIEnv *env, jclass cls, jint descriptor,
	jstring destination)
{
	char path[64], error[512] = "";
	const char *folder;
	int ok;

	(void)cls;
	folder = destination ? (*env)->GetStringUTFChars(env, destination, NULL) : NULL;
	if (!folder)
		return (*env)->NewStringUTF(env, "The app's data folder is unavailable.");
	spv3_progress(NULL, "", 0, 0);
	snprintf(path, sizeof(path), SPV3_DESCRIPTOR_PREFIX "%d", (int)descriptor);
	ok = spv3_installer_install(path, folder, spv3_progress, NULL, error, (int)sizeof(error));
	(*env)->ReleaseStringUTFChars(env, destination, folder);
	if (ok)
		return NULL;
	return (*env)->NewStringUTF(env, error[0] ? error : "SPV3 could not be installed.");
}

/* the install's progress: {done, total} in bytes, and the file it is on */
JNIEXPORT jstring JNICALL Java_com_halo_decomp_Spv3Installer_nativeProgress(JNIEnv *env, jclass cls,
	jlongArray amounts)
{
	jlong values[2];
	char file[256];

	(void)cls;
	pthread_mutex_lock(&spv3_lock);
	values[0] = (jlong)spv3_done;
	values[1] = (jlong)spv3_total;
	snprintf(file, sizeof(file), "%s", spv3_file);
	pthread_mutex_unlock(&spv3_lock);
	if (amounts && (*env)->GetArrayLength(env, amounts) >= 2)
		(*env)->SetLongArrayRegion(env, amounts, 0, 2, values);
	return (*env)->NewStringUTF(env, file);
}

JNIEXPORT void JNICALL Java_com_halo_decomp_Spv3Installer_nativeCancel(JNIEnv *env, jclass cls)
{
	(void)env;
	(void)cls;
	spv3_installer_cancel();
}
