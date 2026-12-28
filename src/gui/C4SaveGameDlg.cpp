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

#include "C4Include.h"
#include "gui/C4SaveGameDlg.h"

#include "c4group/C4Language.h"
#include "game/C4Application.h"
#include "game/C4Game.h"
#include "game/C4GraphicsSystem.h"
#include "game/C4SavedGames.h"
#include "graphics/C4Draw.h"
#include "graphics/C4GraphicsResource.h"
#include "network/C4Network2.h"

#include <ctime>

using namespace C4GUI;

namespace
{
	constexpr int32_t Margin = 12, Gap = 10;

	// Phones have wide screens, so the picture and the texts are side by side.
	C4Rect GetDialogSize()
	{
		const C4Rect screen = GetSafeRect();
		return C4Rect(0, 0, std::min<int32_t>(780, screen.Wdt - 16), std::min<int32_t>(380, screen.Hgt - 16));
	}
}

class C4SaveGameDlg::PictureView : public Element
{
public:
	PictureView(const C4GamePicture &picture, const C4Rect &bounds) : picture(picture) { SetBounds(bounds); }

protected:
	void DrawElement(C4TargetFacet &cgo) override
	{
		const float x = cgo.TargetX + rcBounds.x, y = cgo.TargetY + rcBounds.y;
		MenuDesign::DrawInset(cgo.Surface, x, y, rcBounds.Wdt, rcBounds.Hgt, 0x38070b12, MenuDesign::SpecularSoft, 14.0f);
		if (!surface) surface = picture.CreateSurface();
		if (!surface) return;
		constexpr float border = 6;
		const float zoom = std::min((rcBounds.Wdt - 2 * border) / surface->Wdt, (rcBounds.Hgt - 2 * border) / surface->Hgt);
		const float wdt = surface->Wdt * zoom, hgt = surface->Hgt * zoom;
		C4Application::Instance().pDraw->Blit(surface.get(), 0, 0, surface->Wdt, surface->Hgt, cgo.Surface,
		                                      x + (rcBounds.Wdt - wdt) / 2, y + (rcBounds.Hgt - hgt) / 2, wdt, hgt);
	}

private:
	const C4GamePicture &picture;
	std::unique_ptr<C4Surface> surface;
};

C4SaveGameDlg::C4SaveGameDlg()
	: Dialog(GetDialogSize().Wdt, GetDialogSize().Hgt, LoadResStr("IDS_MENU_CPSAVEGAME"), false), picture(std::make_shared<C4GamePicture>())
{
	UpdateSize();
	const auto &game = C4Game::Active();
	auto &resources = C4Application::Instance().GraphicsResource;
	const C4Rect area = GetContainedClientRect();
	const int32_t button_hgt = MenuDesign::TouchTargetHeight(38), button_y = area.Hgt - Margin - button_hgt;
	const int32_t picture_wdt = (area.Wdt - 2 * Margin - Gap) * 3 / 5, picture_hgt = button_y - 2 * Gap;
	AddElement(new PictureView(*picture, C4Rect(Margin, Gap, picture_wdt, picture_hgt)));

	const int32_t text_x = Margin + picture_wdt + Gap, text_wdt = area.Wdt - Margin - text_x;
	int32_t y = Gap + 4;
	const auto add_text = [&](const std::string &text, CStdFont &font, uint32_t clr)
	{
		auto [broken, hgt] = font.BreakMessage(text.c_str(), text_wdt, true);
		AddElement(new Label(broken.c_str(), C4Rect(text_x, y, text_wdt, hgt), ALeft, clr, &font, false, false));
		y += hgt + 6;
	};
	add_text(game.ScenarioTitle, resources.CaptionFont, MenuDesign::TextPrimary);
	add_text(C4SavedGames::FormatTime(time(nullptr)), resources.TextFont, MenuDesign::Accent);
	add_text(FormatString(LoadResStr("IDS_DESC_DURATION"), int(game.Time / 3600), int(game.Time % 3600 / 60), int(game.Time % 60)), resources.TextFont, MenuDesign::TextSecondary);
	y += 6;
	add_text(LoadResStr("IDS_SAVE_HINT"), resources.TextFont, MenuDesign::TextSecondary);

	const int32_t button_wdt = (area.Wdt - 2 * Margin - Gap) / 2;
	AddElement(new CancelButton(C4Rect(Margin, button_y, button_wdt, button_hgt)));
	C4Rect save_bounds(Margin + button_wdt + Gap, button_y, button_wdt, button_hgt);
	save_button = new CallbackButton<C4SaveGameDlg>(LoadResStr("IDS_BTN_SAVE"), save_bounds, &C4SaveGameDlg::OnSaveBtn);
	AddElement(save_button);
	SetFocus(save_button, false);
	C4Application::Instance().GraphicsSystem.RequestPicture(picture);
}

C4SaveGameDlg::~C4SaveGameDlg() = default;

bool C4SaveGameDlg::Show()
{
	auto *screen = C4Application::Instance().pGUI;
	return screen && C4Game::Active().CanQuickSave() && screen->ShowRemoveDlg(new C4SaveGameDlg());
}

void C4SaveGameDlg::OnShown()
{
	// What is saved is what the picture shows. Network games go on for everyone.
	auto &game = C4Game::Active();
	if (game.IsRunning && !C4Application::Instance().isEditor && !C4Application::Instance().Network.isEnabled() && !game.IsPaused())
		paused_game = game.Pause();
}

void C4SaveGameDlg::OnClosed(bool ok)
{
	if (paused_game && C4Game::Active().IsRunning) C4Game::Active().Unpause();
	paused_game = false;
	Dialog::OnClosed(ok); // may delete this
}

void C4SaveGameDlg::DoSave()
{
	if (!IsShown() || IsFadingOut()) return;
	// Saving takes a moment. Show that before it starts.
	save_button->SetText(LoadResStr("IDS_HOLD_SAVINGGAME"));
	save_button->SetEnabled(false);
	C4Application::Instance().GraphicsSystem.Execute();
	auto &game = C4Game::Active();
	const bool saved = game.QuickSave(C4SavedGames::GetNewFilename(time(nullptr)).c_str(), game.ScenarioTitle.c_str(), picture.get());
	Close(saved); // may delete this
	if (!saved) C4Application::Instance().pGUI->ShowMessage(LoadResStr("IDS_GAME_FAILSAVEGAME"), LoadResStr("IDS_MENU_CPSAVEGAME"), Ico_Error);
}
