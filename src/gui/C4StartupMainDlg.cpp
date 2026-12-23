/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2005-2009, RedWolf Design GmbH, http://www.clonk.de/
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
// Startup screen for non-parameterized engine start (stub)

#include "C4Include.h"
#include "config/C4Config.h"
#include "game/C4Game.h"
#include "c4group/C4Language.h"
#include "gui/C4StartupMainDlg.h"
#include "gui/C4StartupRail.h"

#include "C4Version.h"
#include "c4group/C4Components.h"
#include "game/C4Application.h"
#include "graphics/C4Draw.h"
#include "graphics/C4GraphicsResource.h"
#include "gui/C4HelpDlg.h"
#include "gui/C4Startup.h"
#include "gui/C4StartupAboutDlg.h"
#include "gui/C4StartupNetDlg.h"
#include "gui/C4StartupModsDlg.h"
#include "gui/C4StartupOptionsDlg.h"
#include "gui/C4StartupPlrSelDlg.h"
#include "gui/C4StartupScenSelDlg.h"
#include "gui/C4UpdateDlg.h"

#ifdef _WIN32
#include <shellapi.h>
#endif


C4StartupMainDlg::C4StartupMainDlg() : C4StartupDlg(nullptr)
{
	fFirstShown = true;
	if (const auto notes = C4Startup::GetReleaseNotes(); !notes.empty()) sVersion = notes.front().title;
	const C4Rect rcClient = GetClientRect();
	const bool fCompact = C4GUI::MenuDesign::IsCompact();
	const int32_t gap = fCompact ? 10 : 16;
	const int32_t chip_hgt = C4GUI::MenuDesign::TouchTargetHeight(38);

	// Logo at the top left, selected players at the top right. The screen has no title, so the
	// room for it is used, too.
	const int32_t top = 8 - GetMarginTop();
	const auto &logo = C4Startup::Get()->Graphics.fctStartupLogo;
	const int32_t logo_max_wdt = rcClient.Wdt / 2 - gap, logo_max_hgt = std::max<int32_t>(chip_hgt, rcBounds.Hgt / 6);
	const float logo_scale = std::min(1.0f, std::min(logo_max_wdt / std::max(logo.Wdt, 1.0f), logo_max_hgt / std::max(logo.Hgt, 1.0f)));
	const int32_t logo_hgt = int32_t(logo.Hgt * logo_scale);
	rcLogo = C4Rect(GetMarginLeft(), 8, int32_t(logo.Wdt * logo_scale), logo_hgt);
	rcPlayers = C4Rect(rcClient.Wdt / 2, top + (logo_hgt - chip_hgt) / 2, rcClient.Wdt / 2, chip_hgt);
	if (rcPlayers.y < top) rcPlayers.y = top;
	AddElement(pPlayersChip = new C4StartupChip(StartupSymbol::Players, "", rcPlayers, [this]() { C4Startup::Get()->Navigate(C4Startup::SDID_PlrSel); }));

	// What most players come for, as large cards
	const int32_t cards_y = top + std::max(logo_hgt, chip_hgt) + gap;
	const int32_t cards_hgt = std::min<int32_t>(rcClient.Hgt - chip_hgt - gap - cards_y, 360);
	const int32_t cards_offset = (rcClient.Hgt - chip_hgt - gap - cards_y - cards_hgt) / 2;
	const int32_t card_wdt = (rcClient.Wdt - 3 * gap) / 4;
	const int32_t y = cards_y + cards_offset;
	auto *play_card = new C4StartupCard(StartupSymbol::Play, LoadResStr("IDS_BTN_LOCALGAME"), LoadResStr("IDS_NAV_PLAY_DESC"),
		C4Rect(0, y, card_wdt, cards_hgt), []() { C4Startup::Get()->Navigate(C4Startup::SDID_ScenSel); }, true);
	auto *sandbox_card = new C4StartupCard(StartupSymbol::SandCastle, LoadResStr("IDS_NAV_SANDBOX"), LoadResStr("IDS_NAV_SANDBOX_DESC"),
		C4Rect(card_wdt + gap, y, card_wdt, cards_hgt), []() { C4Startup::Get()->Navigate(C4Startup::SDID_Sandbox); });
	auto *learn_card = new C4StartupCard(StartupSymbol::Learn, LoadResStr("IDS_NAV_LEARN"), LoadResStr("IDS_NAV_LEARN_DESC"),
		C4Rect(2 * (card_wdt + gap), y, card_wdt, cards_hgt), [this]() { OnLearnBtn(); });
	auto *network_card = new C4StartupCard(StartupSymbol::Network, LoadResStr("IDS_BTN_NETWORKGAME"), LoadResStr("IDS_NAV_NETWORK_DESC"),
		C4Rect(3 * (card_wdt + gap), y, card_wdt, cards_hgt), []() { C4Startup::Get()->Navigate(C4Startup::SDID_NetJoin); });
	pStartButton = play_card;
	std::string widest_title;
	int32_t widest_title_wdt = 0;
	for (C4StartupCard *card : {play_card, sandbox_card, learn_card, network_card})
	{
		AddElement(card);
		const int32_t title_wdt = C4Application::Instance().GraphicsResource.CaptionFont.GetTextWidth(card->GetText(), true);
		if (title_wdt <= widest_title_wdt) continue;
		widest_title_wdt = title_wdt;
		widest_title = card->GetText();
	}
	for (C4StartupCard *card : {play_card, sandbox_card, learn_card, network_card})
		card->SetWidestTitle(widest_title);

	// Less important actions at the bottom
	int32_t chip_x = rcClient.Wdt;
	const auto add_chip = [&](StartupSymbol::Type symbol, const char *text, const char *tooltip, std::function<void()> action)
	{
		const int32_t wdt = C4StartupChip::GetNeededWidth(text, chip_hgt);
		chip_x -= wdt;
		auto *chip = new C4StartupChip(symbol, text, C4Rect(chip_x, rcClient.Hgt - chip_hgt, wdt, chip_hgt), std::move(action));
		if (tooltip) chip->SetToolTip(tooltip);
		AddElement(chip);
		chip_x -= gap;
	};
#ifndef OC_PLATFORM_IOS // players leave apps with the home gesture; Apple does not accept a button for it
	add_chip(StartupSymbol::Exit, LoadResStr("IDS_DLG_EXIT"), LoadResStr("IDS_DLGTIP_EXIT"), []() { C4Application::Instance().Quit(); });
#endif
	add_chip(StartupSymbol::Notes, LoadResStr("IDS_DLG_RELEASENOTES"), nullptr, [this]() { C4Startup::ShowReleaseNotes(GetScreen()); });
	add_chip(StartupSymbol::Question, LoadResStr("IDS_DLG_HELP"), LoadResStr("IDS_DLGTIP_HELP"), []() { C4HelpDlg::Toggle(); });
#ifdef WITH_QT_EDITOR
	add_chip(StartupSymbol::Editor, LoadResStr("IDS_DLG_EDITOR"), LoadResStr("IDS_DLGTIP_EDITOR"), [this]() { OnEditorBtn(nullptr); });
#endif
	pPlayersChip->SetToolTip(LoadResStr("IDS_DLGTIP_SELECTEDPLAYERS"));
	UpdateParticipants();
	pPlayersChip->SetContextHandler(new C4GUI::CBContextHandler<C4StartupMainDlg>(this, &C4StartupMainDlg::OnPlayerSelContext));
	C4CustomKey::CodeList keys;
	keys.emplace_back(K_DOWN); keys.emplace_back(K_RIGHT);
	if (C4Config::Active().Controls.GamepadGuiControl)
	{
		ControllerKeys::Down(keys);
	}
	pKeyDown = std::make_unique<C4KeyBinding>(keys, "StartupMainCtrlNext", KEYSCOPE_Gui,
	                            new C4GUI::DlgKeyCBEx<C4StartupMainDlg, bool>(*this, false, &C4StartupMainDlg::KeyAdvanceFocus), C4CustomKey::PRIO_CtrlOverride);
	keys.clear(); keys.emplace_back(K_UP); keys.emplace_back(K_LEFT);
	if (C4Config::Active().Controls.GamepadGuiControl)
	{
		ControllerKeys::Up(keys);
	}
	pKeyUp = std::make_unique<C4KeyBinding>(keys, "StartupMainCtrlPrev", KEYSCOPE_Gui,
	                          new C4GUI::DlgKeyCBEx<C4StartupMainDlg, bool>(*this, true, &C4StartupMainDlg::KeyAdvanceFocus), C4CustomKey::PRIO_CtrlOverride);
	keys.clear(); keys.emplace_back(K_RETURN);
	pKeyEnter = std::make_unique<C4KeyBinding>(keys, "StartupMainOK", KEYSCOPE_Gui,
	                             new C4GUI::DlgKeyCB<C4StartupMainDlg>(*this, &C4StartupMainDlg::KeyEnterDown, &C4StartupMainDlg::KeyEnterUp), C4CustomKey::PRIO_CtrlOverride);
}

void C4StartupMainDlg::DrawElement(C4TargetFacet &cgo)
{
	// inherited
	typedef C4GUI::FullscreenDialog Base;
	Base::DrawElement(cgo);
	auto &logo = C4Startup::Get()->Graphics.fctStartupLogo;
	logo.DrawX(cgo.Surface, cgo.TargetX + rcLogo.x, cgo.TargetY + rcLogo.y, rcLogo.Wdt, rcLogo.Hgt);
	// The version as in the version history; the log has the exact one of the engine.
	const std::string version = sVersion.empty() ? FormatString(LoadResStr("IDS_DLG_VERSION"), C4VERSION) : sVersion;
	auto &font = C4Application::Instance().GraphicsResource.TextFont;
	C4Application::Instance().pDraw->TextOut(version.c_str(), font, 0.85f, cgo.Surface, cgo.TargetX + GetMarginLeft() + 4,
	                                         cgo.TargetY + rcBounds.Hgt - GetMarginBottom() - font.GetFontHeight() - 4, 0xd0ffffff, ALeft, true);
}

C4GUI::ContextMenu *C4StartupMainDlg::OnPlayerSelContext(C4GUI::Element *pBtn, int32_t iX, int32_t iY)
{
	// preliminary player selection via simple context menu
	C4GUI::ContextMenu *pCtx = new C4GUI::ContextMenu();
	pCtx->AddItem("Add", "Add participant", C4GUI::Ico_None, nullptr, new C4GUI::CBContextHandler<C4StartupMainDlg>(this, &C4StartupMainDlg::OnPlayerSelContextAdd));
	pCtx->AddItem("Remove", "Remove participant", C4GUI::Ico_None, nullptr, new C4GUI::CBContextHandler<C4StartupMainDlg>(this, &C4StartupMainDlg::OnPlayerSelContextRemove));
	return pCtx;
}

C4GUI::ContextMenu *C4StartupMainDlg::OnPlayerSelContextAdd(C4GUI::Element *pBtn, int32_t iX, int32_t iY)
{
	C4GUI::ContextMenu *pCtx = new C4GUI::ContextMenu();
	const char *szFn;
	std::string sSearchPath(C4Config::Active().General.UserDataPath);
//  sSearchPath.Format("%s%s", (const char *) C4Config::Active().General.ExePath, (const char *) C4Config::Active().General.PlayerPath);
	for (DirectoryIterator i(sSearchPath.c_str()); (szFn=*i); i++)
	{
		szFn = C4Config::Active().AtRelativePath(szFn);
		if (*GetFilename(szFn) == '.') continue;
		if (!WildcardMatch(C4CFN_PlayerFiles, GetFilename(szFn))) continue;
		if (!IsModule(C4Config::Active().General.Participants, szFn))
			pCtx->AddItem(GetFilenameOnly(szFn), "Let this player join in next game", C4GUI::Ico_Player,
			              new C4GUI::CBMenuHandlerEx<C4StartupMainDlg, std::string>(this, &C4StartupMainDlg::OnPlayerSelContextAddPlr, std::string(szFn)), nullptr);
	}
	return pCtx;
}

C4GUI::ContextMenu *C4StartupMainDlg::OnPlayerSelContextRemove(C4GUI::Element *pBtn, int32_t iX, int32_t iY)
{
	C4GUI::ContextMenu *pCtx = new C4GUI::ContextMenu();
	for (int i = 0; std::optional<std::string> player = GetModule(C4Config::Active().General.Participants, i); i++)
		if (!player->empty())
			pCtx->AddItem(GetFilenameOnly(player->c_str()), "Remove this player from participation list", C4GUI::Ico_Player, new C4GUI::CBMenuHandlerEx<C4StartupMainDlg, int>(this, &C4StartupMainDlg::OnPlayerSelContextRemovePlr, i), nullptr);
	return pCtx;
}

void C4StartupMainDlg::OnPlayerSelContextAddPlr(C4GUI::Element *pTarget, const std::string &rsFilename)
{
	AddModule(C4Config::Active().General.Participants, rsFilename);
	UpdateParticipants();
}

void C4StartupMainDlg::OnPlayerSelContextRemovePlr(C4GUI::Element *pTarget, const int &iIndex)
{
	if (std::optional<std::string> player = GetModule(C4Config::Active().General.Participants, iIndex))
		RemoveModule(C4Config::Active().General.Participants, *player, false);
	UpdateParticipants();
}

void C4StartupMainDlg::UpdateParticipants()
{
	// First validate all participants (files must exist)
	std::string strPlayers = C4Config::Active().General.Participants;
	C4Config::Active().General.Participants.clear();
	for (int i = 0; std::optional<std::string> player = GetModule(strPlayers, i); i++)
	{
		if (player->empty()) continue;
		if (!FileExists((C4Config::Active().General.UserDataPath + *player).c_str())) continue;
		if (!SEqualNoCase(GetExtension(player->c_str()), "ocp")) continue; // additional sanity check to clear strange exe-path-only entries in player list?
		AddModule(C4Config::Active().General.Participants, *player);
	}
	// Display the selected profiles by filename.
	strPlayers = LoadResStr("IDS_DESC_PLRS");
	if (C4Config::Active().General.Participants.empty())
		strPlayers.append(LoadResStr("IDS_DLG_NOPLAYERSSELECTED"));
	else
		for (int i = 0; std::optional<std::string> player = GetModule(C4Config::Active().General.Participants, i); i++)
		{
			if (i > 0) strPlayers.append(", ");
			strPlayers.append(GetFilenameOnly(player->c_str()));
		}
	// The button is as wide as the names, but starts right of the logo at the latest.
	const int32_t wdt = std::min<int32_t>(C4StartupChip::GetNeededWidth(strPlayers.c_str(), rcPlayers.Hgt), rcPlayers.Wdt);
	pPlayersChip->SetText(strPlayers.c_str());
	pPlayersChip->SetBounds(C4Rect(rcPlayers.x + rcPlayers.Wdt - wdt, rcPlayers.y, wdt, rcPlayers.Hgt));
}

void C4StartupMainDlg::OnClosed(bool fOK)
{
	// if dlg got aborted (by user), quit startup
	// if it got closed with OK, the user pressed one of the buttons and dialog switching has been done already
	if (!fOK) C4Application::Instance().Quit();
}

void C4StartupMainDlg::OnLearnBtn()
{
	// Show the tutorials. On touch screens, the first one teaches the gestures.
	C4Startup::SetLastPlayedScenario(C4GUI::MenuDesign::IsTouch() ? "Tutorials.ocf/TouchPractice.ocs" : "Tutorials.ocf/Tutorial01.ocs");
	C4Startup::Get()->Navigate(C4Startup::SDID_ScenSel);
}

void C4StartupMainDlg::OnNetJoin(const std::string &rsHostAddress)
{
	// no IP given: No join
	if (rsHostAddress.empty()) return;
	// set default startup parameters
	C4Game::Active().ScenarioFilename.clear();
	C4Game::Active().DefinitionFilenames = "Objects.ocd";
	C4Game::Active().NetworkActive = true;
	C4Game::Active().fLobby = true;
	C4Game::Active().fObserve = false;
	C4Game::Active().DirectJoinAddress = rsHostAddress;
	// start with this set!
	C4Application::Instance().OpenGame();
}

void C4StartupMainDlg::OnEditorBtn(C4GUI::Control *btn)
{
	if (!RestartApplication({"--editor"}))
	{
		C4Application::Instance().pGUI->ShowErrorMessage(LoadResStr("IDS_ERR_STARTEDITOR"));
	}
}

bool C4StartupMainDlg::KeyEnterDown()
{
	// just execute selected button: Re-Send as space
	return C4Game::Active().DoKeyboardInput(K_SPACE, KEYEV_Down, false, false, false, false, this);
}

bool C4StartupMainDlg::KeyEnterUp()
{
	// just execute selected button: Re-Send as space
	return C4Game::Active().DoKeyboardInput(K_SPACE, KEYEV_Up, false, false, false, false, this);
}

void C4StartupMainDlg::OnShown()
{
#ifdef WITH_AUTOMATIC_UPDATE
	// Incoming update
	if (!C4Application::Instance().IncomingUpdate.empty())
	{
		C4UpdateDlg::ApplyUpdate(C4Application::Instance().IncomingUpdate.c_str(), false, GetScreen());
		C4Application::Instance().IncomingUpdate.clear();
	}
	// Manual update by command line or url
	if (C4Application::Instance().CheckForUpdates)
	{
		C4UpdateDlg::CheckForUpdates(GetScreen(), false);
		C4Application::Instance().CheckForUpdates = false;
	}
	// Automatic update
	else
	{
		if (C4Config::Active().Network.AutomaticUpdate)
			C4UpdateDlg::CheckForUpdates(GetScreen(), true);
	}
#endif

	// first start evaluation
	if (C4Config::Active().General.FirstStart)
	{
		C4Config::Active().General.FirstStart = false;
	}
	// first thing that's needed is a new player, if there's none - independent of first start
	bool fHasPlayer = false;
	std::string sSearchPath(C4Config::Active().General.UserDataPath);
	const char *szFn;
//  sSearchPath.Format("%s%s", (const char *) C4Config::Active().General.ExePath, (const char *) C4Config::Active().General.PlayerPath);
	for (DirectoryIterator i(sSearchPath.c_str()); (szFn=*i); i++)

	{
		szFn = C4Config::Active().AtRelativePath(szFn);
		if (*GetFilename(szFn) == '.') continue; // ignore ".", ".." and private files (".*")
		if (!WildcardMatch(C4CFN_PlayerFiles, GetFilename(szFn))) continue;
		fHasPlayer = true;
		break;
	}
	if (!fHasPlayer)
	{
		// no player created yet: Create one
		C4GUI::Dialog *pDlg;
		GetScreen()->ShowModalDlg(pDlg=new C4StartupPlrPropertiesDlg(nullptr, nullptr), true);
	}
	// make sure participants are updated after switching back from player selection
	UpdateParticipants();

	// First show
	if (fFirstShown)
	{
		// Activate the application (trying to prevent flickering half-focus in win32...)
		C4Application::Instance().Activate();
		// Set the focus to the start button (we might still not have the focus after the update-check sometimes... :/)
		SetFocus(pStartButton, false);
	}
	fFirstShown = false;
}
