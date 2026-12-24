/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#ifndef INC_C4Sailfish
#define INC_C4Sailfish

#include "lib/C4Rect.h"

#include <SDL3/SDL.h>

// Connects the engine to the home screen of SailfishOS (see docs/sailfishos/README.md).
//
// The home screen never rotates windows of apps: the window always has the size and orientation of the
// screen, which is portrait on phones. The game is always landscape, so it is drawn into a texture
// that is turned when it is shown, and touch positions are turned back.
//
// "Game coordinates" are pixels of the turned picture, as used by the rest of the engine.
namespace C4Sailfish
{
	// Creates the only window. The attributes for OpenGL must be set already.
	SDL_Window *CreateGameWindow(const char *title);
	void WindowDestroyed();
	void GetGameSize(int &width, int &height);
	float GetDisplayScale(); // pixels per density-independent point
	C4SafeInsets GetSafeInsets(); // parts of the picture that the camera or round corners may cover, in pixels

	// Makes the texture the target for everything drawn to the screen. The context must be current.
	void BindFramebuffer();
	// Shows the texture. Call SDL_GL_SwapWindow afterwards.
	void PresentFramebuffer();
	void DestroyFramebuffer(); // before the context is destroyed

	void TurnFinger(SDL_TouchFingerEvent &event);
	void TurnMousePosition(float &x, float &y);

	// Opens or closes the keyboard for a text field at the given place (game coordinates).
	void SetTextInput(bool active, const SDL_Rect &field, bool is_password);
	void ShowKeyboardAgain(); // it can be closed without notice

	// Call regularly: receives the keyboard input, follows the device orientation and keeps the screen on.
	void Execute(bool game_is_running);
	bool IsInBackground();

	bool OpenURL(const char *url); // in the browser
}

#endif
