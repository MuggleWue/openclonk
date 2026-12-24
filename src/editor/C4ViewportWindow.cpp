/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 1998-2000, Matthes Bender
 * Copyright (c) 2001-2009, RedWolf Design GmbH, http://www.clonk.de/
 * Copyright (c) 2009-2016, The OpenClonk Team and contributors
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

/* A viewport to each player */

#include "C4Include.h"
#include "game/C4Game.h"
#include "game/C4Application.h"
#include "config/C4Config.h"
#include "c4group/C4Language.h"
#include "editor/C4ViewportWindow.h"

#include "game/C4Viewport.h"
#include "editor/C4Console.h"
#include "landscape/C4Landscape.h"
#include "player/C4PlayerList.h"


void C4ViewportWindow::PerformUpdate()
{
	if (cvp)
	{
		cvp->UpdateOutputSize();
		cvp->Execute();
	}
}

C4Window * C4ViewportWindow::Init(int32_t Player)
{
	C4Window* result;
	const char * Title = Player == NO_OWNER ? LoadResStr("IDS_CNS_VIEWPORT") : C4Game::Active().Players.Get(Player)->GetName();
	C4Rect r(0,0,800,500);
	result = C4Window::Init(C4Window::W_Viewport, &C4Application::Instance(), Title, &r);

	if (!result) return result;

	pSurface = std::make_unique<C4Surface>(&C4Application::Instance(), this);
	// Position and size
	RestorePosition(FormatString("Viewport%i", Player+1).c_str(), C4Config::Active().GetSubkeyPath("Console"));
	return result;
}

void C4ViewportWindow::Close()
{
	C4Application::Instance().Viewports.CloseViewport(cvp);
}
void C4ViewportWindow::EditCursorMove(int X, int Y, uint32_t state)
{
	float x, y;
	cvp->WindowToGame(X, Y, x, y);
	C4Application::Instance().Console.EditCursor.Move(x, y, cvp->GetZoom(), state);
}
