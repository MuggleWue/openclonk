/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2007, Alexander Post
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
#include "platform/C4App.h"
#include "platform/C4Window.h"

volatile std::sig_atomic_t C4AbstractApp::QuitRequested = 0;

void C4AbstractApp::Run()
{
	// Main message loop
	while (!fQuitMsgReceived)
		ScheduleProcs();
}

bool C4AbstractApp::DoScheduleProcs(int iTimeout)
{
	// Quit requested by a signal handler?
	if (QuitRequested)
	{
		QuitRequested = 0;
		Quit();
	}
	// Always fail after quit message
	if(fQuitMsgReceived)
		return false;
#ifndef USE_CONSOLE
	// Unfortunately, the SDL event loop needs to be polled
	FlushMessages();
	// Time-based touch gestures (long press) need a regular pump even when
	// no input events arrive. No-op unless touch input is enabled.
	TouchGestures.OnTimer();
#endif
	return StdScheduler::DoScheduleProcs(iTimeout);
}

void C4Window::PerformUpdate()
{
}

void C4AbstractApp::NotifyUserIfInactive()
{
		if (pWindow) pWindow->FlashWindow();
}
