/*
ANDROID64_STEAM_SECRET.C

The Android app's side of the game's own Steam download: where it keeps the
sign-in, and the import's Download from Steam.

Where the game's own Steam download (port/linux/src/steam_content) keeps
its Steam sign-in on the phone: the token sealed with a key that lives in
the Android Keystore and never leaves it, in the app's private storage
(SteamSecret.java, through HaloActivity). The data folder the rest of the
game uses is shared storage, so the token is never written there
(steam_content_host's store_required, steam_bridge_pipe.c).

Called on the content client's threads, one call at a time: each gets the
thread's JNIEnv from SDL (which attaches a thread it hasn't seen), and the
methods through the activity's class, as host_touch.c's calls do: a thread
the game started has only the system's class loader, which can't find the
app's classes by name. The token is never logged.

SPDX-FileCopyrightText: Milenko x Horrible Dev
SPDX-License-Identifier: MIT
*/

#include <SDL3/SDL_system.h>
#include <jni.h>
#include <string.h>

/* (steam_bridge_pipe.c's pipe_init hands these to the content client) */
int android64_steam_downloads_asked(int take);
int android64_steam_secret_put(const char *account, const char *token);
int android64_steam_secret_get(const char *account, char *token, int size);
void android64_steam_secret_delete(const char *account);

/* the activity and its method: 0 and nothing to free when either is missing */
static int method_of(JNIEnv **env, jobject *activity, jmethodID *method, const char *name, const char *signature)
{
	jclass activity_class;

	*env = (JNIEnv *)SDL_GetAndroidJNIEnv();
	*activity = *env ? (jobject)SDL_GetAndroidActivity() : NULL;
	*method = NULL;
	if (!*activity)
		return 0;
	activity_class = (**env)->GetObjectClass(*env, *activity);
	if (activity_class)
	{
		*method = (**env)->GetMethodID(*env, activity_class, name, signature);
		(**env)->DeleteLocalRef(*env, activity_class);
	}
	if ((**env)->ExceptionCheck(*env))
		(**env)->ExceptionClear(*env);
	if (!*method)
	{
		(**env)->DeleteLocalRef(*env, *activity);
		return 0;
	}
	return 1;
}

/* (a pending Java exception would break the thread's next JNI call) */
static int done_with(JNIEnv *env, jobject activity, jstring account)
{
	int thrown = (*env)->ExceptionCheck(env);

	if (thrown)
		(*env)->ExceptionClear(env);
	if (account)
		(*env)->DeleteLocalRef(env, account);
	(*env)->DeleteLocalRef(env, activity);
	return !thrown;
}

int android64_steam_secret_put(const char *account, const char *token)
{
	JNIEnv *env;
	jobject activity;
	jmethodID method;
	jstring name;
	jbyteArray bytes;
	jsize length = (jsize)strlen(token);
	jboolean kept = JNI_FALSE;

	if (!method_of(&env, &activity, &method, "steamSecretPut", "(Ljava/lang/String;[B)Z"))
		return 0;
	name = (*env)->NewStringUTF(env, account);
	bytes = name ? (*env)->NewByteArray(env, length) : NULL;
	if (bytes)
	{
		(*env)->SetByteArrayRegion(env, bytes, 0, length, (const jbyte *)token);
		kept = (*env)->CallBooleanMethod(env, activity, method, name, bytes);
		(*env)->DeleteLocalRef(env, bytes);
	}
	return done_with(env, activity, name) && kept;
}

int android64_steam_secret_get(const char *account, char *token, int size)
{
	JNIEnv *env;
	jobject activity;
	jmethodID method;
	jstring name;
	jbyteArray bytes = NULL;
	int found = 0;

	token[0] = 0;
	if (!method_of(&env, &activity, &method, "steamSecretGet", "(Ljava/lang/String;)[B"))
		return 0;
	name = (*env)->NewStringUTF(env, account);
	if (name)
		bytes = (jbyteArray)(*env)->CallObjectMethod(env, activity, method, name);
	if (bytes && !(*env)->ExceptionCheck(env))
	{
		jsize length = (*env)->GetArrayLength(env, bytes);

		if (length > 0 && length < size)
		{
			(*env)->GetByteArrayRegion(env, bytes, 0, length, (jbyte *)token);
			token[length] = 0;
			/* (one line of text, as the sign-in file's token is) */
			found = (int)strlen(token) == length && !strchr(token, '\n') && !strchr(token, '\r');
			if (!found)
				memset(token, 0, (size_t)size);
		}
	}
	if (bytes)
		(*env)->DeleteLocalRef(env, bytes);
	return done_with(env, activity, name) && found;
}

void android64_steam_secret_delete(const char *account)
{
	JNIEnv *env;
	jobject activity;
	jmethodID method;
	jstring name;

	if (!method_of(&env, &activity, &method, "steamSecretDelete", "(Ljava/lang/String;)V"))
		return;
	name = (*env)->NewStringUTF(env, account);
	if (name)
		(*env)->CallVoidMethod(env, activity, method, name);
	done_with(env, activity, name);
}

/* ---------- Download from Steam (the app's import, MapImporter.java): the
Delta Guide's WORKSHOP opened, where each game's files from MCC are got */

static int downloads_asked;

JNIEXPORT void JNICALL Java_com_halo_decomp_HaloActivity_nativeOpenSteamDownloads(JNIEnv *env, jclass cls)
{
	(void)env;
	(void)cls;
	__atomic_store_n(&downloads_asked, 1, __ATOMIC_RELEASE);
}

/* whether it was asked for; take: and no longer (the Guide's, each frame, guide.c) */
int android64_steam_downloads_asked(int take)
{
	if (take)
		return __atomic_exchange_n(&downloads_asked, 0, __ATOMIC_ACQ_REL);
	return __atomic_load_n(&downloads_asked, __ATOMIC_ACQUIRE);
}
