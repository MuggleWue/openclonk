/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2001, Sven Eberhardt
 * Copyright (c) 2010-2016, The OpenClonk Team and contributors
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 *
 * "Clonk" is a registered trademark of Matthes Bender, used with permission.
 * See accompanying file "TRADEMARK" for details.
 *
 * To redistribute this file separately, substitute the full license texts
 * for the above references.
 */

#include "C4Include.h"
#include "config/C4Config.h"
#include "game/C4Application.h"

#ifdef OC_PLATFORM_ANDROID
#include <SDL3/SDL_locale.h>
#include <SDL3/SDL_system.h>
#include <jni.h>
#endif

#ifndef __APPLE__

bool IsGermanSystem()
{
#ifdef OC_PLATFORM_ANDROID
	// The C locale does not reflect the system language on Android. The first locale is the preferred one.
	int count = 0;
	SDL_Locale **locales = SDL_GetPreferredLocales(&count);
	const bool german = locales && count > 0 && SEqual(locales[0]->language, "de");
	SDL_free(locales);
	return german;
#else
	if (strstr(setlocale(LC_MESSAGES, nullptr), "de"))
		return true;
	else
		return false;
#endif
}

bool EraseItemSafe(const char *szFilename)
{
	return false;
}

#endif

void SetActiveLogFilePath(const char *szPath)
{
#ifdef OC_PLATFORM_ANDROID
	if (!szPath) return;
	JNIEnv *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
	if (!env) return;
	jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
	if (!activity) return;
	jclass clazz = env->GetObjectClass(activity);
	jmethodID method = clazz ? env->GetMethodID(clazz, "setActiveLogPath", "(Ljava/lang/String;)V") : nullptr;
	if (method)
	{
		jstring path = env->NewStringUTF(szPath);
		if (path)
		{
			env->CallVoidMethod(activity, method, path);
			env->DeleteLocalRef(path);
		}
	}
	if (env->ExceptionCheck()) env->ExceptionClear();
	if (clazz) env->DeleteLocalRef(clazz);
	env->DeleteLocalRef(activity);
#else
	(void)szPath;
#endif
}

#ifndef OC_PLATFORM_IOS // see C4AppIOS.mm
bool ExportLogFile(const char *szSourcePath, std::string *szTargetPath)
{
	if (!szSourcePath) return false;
#ifdef OC_PLATFORM_ANDROID
	if (szTargetPath) szTargetPath->clear();
	JNIEnv *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
	jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
	if (!env || !activity) return false;
	bool result = false;
	jclass clazz = env->GetObjectClass(activity);
	jmethodID method = clazz ? env->GetMethodID(clazz, "exportLogFile", "(Ljava/lang/String;)Z") : nullptr;
	if (method)
	{
		jstring path = env->NewStringUTF(szSourcePath);
		result = env->CallBooleanMethod(activity, method, path);
		env->DeleteLocalRef(path);
	}
	if (env->ExceptionCheck())
	{
		env->ExceptionClear();
		result = false;
	}
	if (clazz) env->DeleteLocalRef(clazz);
	env->DeleteLocalRef(activity);
	return result;
#else
	if (!szTargetPath) return false;
	std::string name = GetFilename(szSourcePath);
	name = name.substr(0, name.rfind(".log")) + "-export.log";
	std::string target_path = C4Config::Active().AtUserDataPath(name.c_str());
#ifdef OC_PLATFORM_SAILFISH
	// Other apps cannot see the directory of the app.
	if (const char *home = getenv("HOME"))
		if (std::string downloads = std::string(home) + "/Downloads"; DirectoryExists(downloads.c_str()))
			target_path = downloads + "/" + name;
#endif
	if (!CopyFile(szSourcePath, target_path.c_str(), false)) return false;
	*szTargetPath = target_path;
	return true;
#endif
}
#endif
