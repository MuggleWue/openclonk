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

#ifdef _WIN32
#include "platform/C4windowswrapper.h"
#include <shellapi.h>
bool OpenURL(const char *szURL)
{
	return (intptr_t)ShellExecuteW(nullptr, L"open", GetWideChar(szURL), nullptr, nullptr, SW_SHOW) > 32;
}

bool EraseItemSafe(const char *szFilename)
{
	auto wide_filename = GetWideChar(szFilename, true); // wide_filename holds the buffer; pFrom needs double null termination
	SHFILEOPSTRUCTW shs;
	shs.hwnd=nullptr;
	shs.wFunc=FO_DELETE;
	shs.pFrom = wide_filename;
	shs.pTo=nullptr;
	shs.fFlags=FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT;
	shs.fAnyOperationsAborted=false;
	shs.hNameMappings=nullptr;
	shs.lpszProgressTitle=nullptr;
	auto error = SHFileOperationW(&shs);
	return !error;
}

bool IsGermanSystem()
{
	return PRIMARYLANGID(GetUserDefaultLangID()) == LANG_GERMAN;
}

#elif !defined(__APPLE__)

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

#if defined(WITH_QT_EDITOR)
#include <QDesktopServices>
#include <QUrl>
bool OpenURL(char const* url)
{
	return QDesktopServices::openUrl(QUrl::fromUserInput(url));
}
#endif // otherwise see C4AppSDL.cpp

#endif

#ifdef _WIN32
#undef CopyFile
bool CopyFile(const char *szSource, const char *szTarget, bool FailIfExists);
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

bool RestartApplication(std::vector<const char *> parameters)
{
	// restart with given parameters
	bool success = false;
#ifdef _WIN32
	wchar_t buf[_MAX_PATH];
	DWORD sz = ::GetModuleFileName(::GetModuleHandle(nullptr), buf, _MAX_PATH);
	if (sz)
	{
		std::string params;
		for (auto p : parameters)
		{
			params += R"(")";
			params += p;
			params += R"(" )";
		}
		intptr_t iError = (intptr_t)::ShellExecute(nullptr, nullptr, buf, params.empty() ? nullptr : GetWideChar(params.c_str()).p, GetWideChar(C4Config::Active().General.ExePath.c_str()), SW_SHOW);
		if (iError > 32) success = true;
	}
#else
	pid_t pid;
	switch (pid = fork())
	{
	case -1: break; // error message shown below
	case 0:
	{
		std::vector<const char*> params = {C4Application::Instance().argv0};
		params.insert(params.end(), parameters.begin(), parameters.end());
		params.push_back(nullptr);
#ifdef PROC_SELF_EXE
		execv(PROC_SELF_EXE, const_cast<char *const *>(params.data()));
		perror("editor launch via " PROC_SELF_EXE " failed");
#endif
		execvp(C4Application::Instance().argv0, const_cast<char *const *>(params.data()));
		perror("editor launch via argv[0] failed");
		exit(1);
	}
	default:
		success = true;
	}
#endif
	// must quit ourselves for new instance to be shown
	if (success) C4Application::Instance().Quit();
	return success;
}
