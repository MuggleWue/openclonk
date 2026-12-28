/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2026, The OpenClonk Team and contributors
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
// Window that saves the running round, with a picture of the game, the date and the time

#ifndef INC_C4SaveGameDlg
#define INC_C4SaveGameDlg

#include "gui/C4Gui.h"

class C4GamePicture;

class C4SaveGameDlg : public C4GUI::Dialog
{
public:
	C4SaveGameDlg();
	~C4SaveGameDlg() override;

	static bool Show(); // false if this game cannot be saved here

protected:
	const char *GetID() override { return "SaveGameDlg"; }
	bool OnEnter() override { DoSave(); return true; }
	void OnShown() override;
	void OnClosed(bool ok) override;

private:
	class PictureView;

	void OnSaveBtn(C4GUI::Control *) { DoSave(); }
	void DoSave();

	std::shared_ptr<C4GamePicture> picture; // filled when the game is drawn the next time
	C4GUI::Button *save_button;
	bool paused_game{false};
};

#endif
