/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#include "C4Include.h"
#include "platform/C4ImagePicker.h"

#include <SDL3/SDL.h>

#if defined(OC_PLATFORM_IOS)

// See C4ImagePickerIOS.mm

#elif defined(OC_PLATFORM_ANDROID)

#include <jni.h>

// The work is done by PicturePicker.kt.
namespace
{
	bool is_active = false;

	// Calls a method of MainActivity without arguments.
	template <typename Function> bool CallActivity(const char *name, const char *signature, Function call)
	{
		JNIEnv *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
		jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
		if (!env || !activity) return false;
		jclass clazz = env->GetObjectClass(activity);
		jmethodID method = clazz ? env->GetMethodID(clazz, name, signature) : nullptr;
		if (method) call(env, activity, method);
		const bool failed = !method || env->ExceptionCheck();
		if (env->ExceptionCheck()) env->ExceptionClear();
		if (clazz) env->DeleteLocalRef(clazz);
		env->DeleteLocalRef(activity);
		return !failed;
	}
}

void C4ImagePicker::Start()
{
	// If this fails, Poll fails, too.
	CallActivity("pickPicture", "()V", [](JNIEnv *env, jobject activity, jmethodID method) { env->CallVoidMethod(activity, method); });
	is_active = true;
}

C4ImagePicker::State C4ImagePicker::Poll(std::string &path, bool &temporary)
{
	if (!is_active) return State::Idle;
	// null: not finished, empty: canceled, "!": failed, otherwise the path
	std::string result;
	bool finished = false;
	const bool success = CallActivity("pickedPicture", "()Ljava/lang/String;", [&](JNIEnv *env, jobject activity, jmethodID method)
	{
		jstring string = static_cast<jstring>(env->CallObjectMethod(activity, method));
		if (!string || env->ExceptionCheck()) return;
		if (const char *chars = env->GetStringUTFChars(string, nullptr))
		{
			result = chars;
			env->ReleaseStringUTFChars(string, chars);
		}
		env->DeleteLocalRef(string);
		finished = true;
	});
	if (success && !finished) return State::Pending;
	is_active = false;
	if (!success || result == "!") return State::Failed;
	if (result.empty()) return State::Canceled;
	path = result;
	temporary = true;
	return State::Chosen;
}

void C4ImagePicker::Cancel()
{
	is_active = false;
}

#elif defined(OC_PLATFORM_WEB) || defined(OC_PLATFORM_SAILFISH)

// SDL has no file dialog here. The web client starts scenarios directly and has no player selection.
// On SailfishOS, C4StartupPortraitDlg shows a list of pictures of its own instead.
namespace
{
	bool is_active = false;
}

void C4ImagePicker::Start()
{
	is_active = true;
}

C4ImagePicker::State C4ImagePicker::Poll(std::string &path, bool &temporary)
{
	const State result = is_active ? State::Failed : State::Idle;
	is_active = false;
	return result;
}

void C4ImagePicker::Cancel()
{
	is_active = false;
}

#else

#include "game/C4Application.h"
#include "platform/C4Window.h"

#include <mutex>

namespace
{
	// The callback may come from another thread and after the player has given up waiting.
	std::mutex mutex;
	uintptr_t request = 0;
	C4ImagePicker::State state = C4ImagePicker::State::Idle;
	std::string chosen_path;

	void SDLCALL OnChosen(void *userdata, const char *const *files, int)
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (reinterpret_cast<uintptr_t>(userdata) != request || state != C4ImagePicker::State::Pending) return;
		if (!files)
			state = C4ImagePicker::State::Failed;
		else if (!*files || !**files) // some dialogs return an empty name
			state = C4ImagePicker::State::Canceled;
		else
		{
			chosen_path = *files;
			state = C4ImagePicker::State::Chosen;
		}
	}
}

void C4ImagePicker::Start()
{
	void *userdata;
	{
		std::lock_guard<std::mutex> lock(mutex);
		state = State::Pending;
		userdata = reinterpret_cast<void *>(++request);
	}
	static const SDL_DialogFileFilter filters[] = { { "PNG, JPEG", "png;jpg;jpeg" } };
	auto *window = C4Application::Instance().pWindow;
	SDL_ShowOpenFileDialog(OnChosen, userdata, window ? window->window : nullptr, filters, 1, SDL_GetUserFolder(SDL_FOLDER_PICTURES), false);
}

C4ImagePicker::State C4ImagePicker::Poll(std::string &path, bool &temporary)
{
	std::lock_guard<std::mutex> lock(mutex);
	const State result = state;
	if (result != State::Pending) state = State::Idle;
	if (result == State::Chosen) path = chosen_path;
	temporary = false;
	return result;
}

void C4ImagePicker::Cancel()
{
	std::lock_guard<std::mutex> lock(mutex);
	state = State::Idle;
}

#endif
