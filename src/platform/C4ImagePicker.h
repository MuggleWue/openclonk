/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#ifndef INC_C4ImagePicker
#define INC_C4ImagePicker

#include <string>

// Lets the player choose one of their own pictures with the means of the system: the photo picker on
// Android, iPhone and iPad, the file dialog elsewhere. The app sees nothing but the chosen picture and needs no permission.
// The result arrives later: call Poll in the main thread until it is no longer Pending.
namespace C4ImagePicker
{
	enum class State
	{
		Idle,     // nothing was asked for, or the result has been fetched
		Pending,  // the player is still choosing, or the picture is being prepared
		Chosen,
		Canceled,
		Failed    // not available on this system, or the picture cannot be read
	};

	void Start();
	// If the state is Chosen, path is a PNG or JPEG file. If temporary is set, the caller deletes it.
	State Poll(std::string &path, bool &temporary);
	void Cancel(); // ignore the result
}

#endif
