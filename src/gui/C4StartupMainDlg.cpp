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

#include "C4Version.h"
#include "c4group/C4Components.h"
#include "game/C4Application.h"
#include "graphics/C4Draw.h"
#include "graphics/C4GraphicsResource.h"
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
	fCompactLayout = C4GUI::MenuDesign::IsCompact(rcBounds);
	const bool fCompact = fCompactLayout;
	const C4Rect rcClient = GetClientRect();
	const int32_t iButtonPadding = fCompact ? 8 : 2;
	const int32_t iButtonHeight = fCompact ? 52 : C4GUI_BigButtonHgt;
	C4GUI::ComponentAligner caMain(rcBounds, 0, 0, true);
	C4GUI::ComponentAligner caRightPanel(fCompact ? C4Rect() : caMain.GetFromLeft(rcBounds.Wdt*2/5), fCompact ? 0 : rcBounds.Wdt/26, fCompact ? 0 : 40+rcBounds.Hgt/5);
	C4GUI::ComponentAligner caButtons(fCompact ? C4Rect() : caRightPanel.GetAll(), 0, iButtonPadding);
	C4Rect rcCompactButtons;
	int32_t iCompactColumns = 1;
	int32_t iCompactButtonHeight = iButtonHeight;
	int32_t iButtonCount = 7;
	if (fCompact)
	{
		const int32_t iMarginX = std::max(12, rcClient.Wdt/24);
		const int32_t iMarginY = std::max(8, rcClient.Hgt/32);
		const bool fLandscape = rcClient.Wdt > rcClient.Hgt;
		iCompactColumns = fLandscape ? (rcClient.Wdt >= 640 ? 4 : 3) : 2;
#ifdef WITH_QT_EDITOR
		++iButtonCount;
#endif
		const int32_t iRows = (iButtonCount + iCompactColumns - 1) / iCompactColumns;
		auto &rLogo = C4Startup::Get()->Graphics.fctStartupLogo;
		int32_t iLogoW = std::max(1, std::min<int32_t>(static_cast<int32_t>(rLogo.Wdt), (rcClient.Wdt-2*iMarginX)*3/4));
		int32_t iLogoH = rLogo.Wdt > 0 ? iLogoW*rLogo.Hgt/rLogo.Wdt : 0;
		const int32_t iMaxLogoH = std::max(36, rcClient.Hgt/(fLandscape ? 6 : 4));
		if (iLogoH > iMaxLogoH)
		{
			iLogoH = iMaxLogoH;
			iLogoW = rLogo.Hgt > 0 ? iLogoH*rLogo.Wdt/rLogo.Hgt : iLogoW;
		}
		rcLogo = C4Rect(rcClient.x+(rcClient.Wdt-iLogoW)/2, rcClient.y+iMarginY, iLogoW, iLogoH);
		const int32_t iParticipantsH = C4Application::Instance().GraphicsResource.TextFont.GetLineHeight()+8;
		const int32_t iButtonsY = rcLogo.y+rcLogo.Hgt+12;
		const int32_t iButtonsBottom = rcClient.y+rcClient.Hgt-iMarginY-iParticipantsH;
		const int32_t iAvailableH = std::max(0, iButtonsBottom-iButtonsY);
		iCompactButtonHeight = std::max(48, std::min(56, (iAvailableH-(iRows-1)*iButtonPadding)/iRows));
		rcCompactButtons = C4Rect(rcClient.x+iMarginX, iButtonsY, rcClient.Wdt-2*iMarginX, std::max(0, iButtonsBottom-iButtonsY));
	}
	int32_t iCompactButtonIndex = 0;
	auto nextButtonRect = [&]() -> C4Rect
	{
		if (!fCompact) return caButtons.GetFromTop(iButtonHeight);
		const int32_t iIndex = iCompactButtonIndex++;
		const int32_t iRow = iIndex/iCompactColumns;
		const int32_t iCol = iIndex%iCompactColumns;
		const int32_t iCellW = (rcCompactButtons.Wdt-(iCompactColumns-1)*iButtonPadding)/iCompactColumns;
		const int32_t iItemsInRow = std::min<int32_t>(iCompactColumns, iButtonCount-iRow*iCompactColumns);
		const int32_t iRowW = iItemsInRow*iCellW+(iItemsInRow-1)*iButtonPadding;
		return C4Rect(rcCompactButtons.x+(rcCompactButtons.Wdt-iRowW)/2+iCol*(iCellW+iButtonPadding), rcCompactButtons.y+iRow*(iCompactButtonHeight+iButtonPadding), iCellW, iCompactButtonHeight);
	};
	auto addButton = [&](const char *szText, const char *szTip, void (C4StartupMainDlg::*pCallback)(C4GUI::Control *), bool fPrimary = false)
	{
		C4Rect rcButton = nextButtonRect();
		auto *pButton = new C4GUI::CallbackButton<C4StartupMainDlg>(szText, rcButton, pCallback);
		pButton->SetToolTip(szTip);
		if (!fCompact) pButton->SetCustomGraphics(&C4Startup::Get()->Graphics.barMainButtons, &C4Startup::Get()->Graphics.barMainButtonsDown);
		AddElement(pButton);
		if (fPrimary) pStartButton = pButton;
	};
	addButton(LoadResStr("IDS_BTN_LOCALGAME"), LoadResStr("IDS_DLGTIP_STARTGAME"), &C4StartupMainDlg::OnStartBtn, true);
	addButton(LoadResStr("IDS_BTN_NETWORKGAME"), LoadResStr("IDS_DLGTIP_NETWORKGAME"), &C4StartupMainDlg::OnNetJoinBtn);
	addButton(LoadResStr("IDS_DLG_PLAYERSELECTION"), LoadResStr("IDS_DLGTIP_PLAYERSELECTION"), &C4StartupMainDlg::OnPlayerSelectionBtn);
	addButton(LoadResStr("IDS_DLG_OPTIONS"), LoadResStr("IDS_DLGTIP_OPTIONS"), &C4StartupMainDlg::OnOptionsBtn);
#ifdef WITH_QT_EDITOR
	addButton(LoadResStr("IDS_DLG_EDITOR"), LoadResStr("IDS_DLGTIP_EDITOR"), &C4StartupMainDlg::OnEditorBtn);
#endif
	addButton(LoadResStr("IDS_DLG_MODS"), LoadResStr("IDS_DLGTIP_MODS"), &C4StartupMainDlg::OnModsBtn);
	addButton(LoadResStr("IDS_DLG_ABOUT"), LoadResStr("IDS_DLGTIP_ABOUT"), &C4StartupMainDlg::OnAboutBtn);
	addButton(LoadResStr("IDS_DLG_EXIT"), LoadResStr("IDS_DLGTIP_EXIT"), &C4StartupMainDlg::OnExitBtn);
	if (fCompact)
	{
		const int32_t iMarginX = std::max(12, rcClient.Wdt/24);
		const int32_t iMarginY = std::max(8, rcClient.Hgt/32);
		const int32_t iParticipantsH = C4Application::Instance().GraphicsResource.TextFont.GetLineHeight()+8;
		AddElement(pParticipantsLbl = new C4GUI::Label("test", C4Rect(rcClient.x+iMarginX, rcClient.y+rcClient.Hgt-iMarginY-iParticipantsH, rcClient.Wdt-2*iMarginX, iParticipantsH), ARight, 0xffffffff, &C4Application::Instance().GraphicsResource.TextFont, false));
	}
	else
	{
		AddElement(pParticipantsLbl = new C4GUI::Label("test", GetClientRect().Wdt*39/40, GetClientRect().Hgt*9/10, ARight, 0xffffffff, &C4Application::Instance().GraphicsResource.TitleFont, false));
	}
	pParticipantsLbl->SetToolTip(LoadResStr("IDS_DLGTIP_SELECTEDPLAYERS"));
	UpdateParticipants();
	pParticipantsLbl->SetContextHandler(new C4GUI::CBContextHandler<C4StartupMainDlg>(this, &C4StartupMainDlg::OnPlayerSelContext));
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
	C4FacetID * fctStartupLogo = &C4Startup::Get()->Graphics.fctStartupLogo;
	if (fCompactLayout && rcLogo.Wdt > 0 && rcLogo.Hgt > 0)
		fctStartupLogo->DrawX(cgo.Surface, rcLogo.x, rcLogo.y, rcLogo.Wdt, rcLogo.Hgt);
	else
		fctStartupLogo->DrawX(cgo.Surface, rcBounds.Wdt *1/21, rcBounds.Hgt/28, fctStartupLogo->Wdt, fctStartupLogo->Hgt);
	std::string sVer = FormatString(LoadResStr("IDS_DLG_VERSION"), C4VERSION);
	const int32_t iVersionX = fCompactLayout ? std::max(12, rcBounds.Wdt/24) : rcBounds.Wdt*1/40;
	const int32_t iVersionY = fCompactLayout ? rcBounds.Hgt-C4Application::Instance().GraphicsResource.TextFont.GetLineHeight()-8 : rcBounds.Hgt*38/40;
	C4Application::Instance().pDraw->TextOut(sVer.c_str(), C4Application::Instance().GraphicsResource.TextFont, 1.0f, cgo.Surface, iVersionX, iVersionY, 0xffffffff, ALeft, true);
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
	pParticipantsLbl->SetText(strPlayers.c_str());
}

void C4StartupMainDlg::OnClosed(bool fOK)
{
	// if dlg got aborted (by user), quit startup
	// if it got closed with OK, the user pressed one of the buttons and dialog switching has been done already
	if (!fOK) C4Application::Instance().Quit();
}

void C4StartupMainDlg::OnStartBtn(C4GUI::Control *btn)
{
	// advance to scenario selection screen
	C4Startup::Get()->SwitchDialog(C4Startup::SDID_ScenSel);
}

void C4StartupMainDlg::OnPlayerSelectionBtn(C4GUI::Control *btn)
{
	// advance to player selection screen
	C4Startup::Get()->SwitchDialog(C4Startup::SDID_PlrSel);
}

void C4StartupMainDlg::OnNetJoinBtn(C4GUI::Control *btn)
{
	// advanced net join and host dlg!
	C4Startup::Get()->SwitchDialog(C4Startup::SDID_NetJoin);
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

void C4StartupMainDlg::OnModsBtn(C4GUI::Control *btn)
{
	// launch mod manachement dialogue.
	C4Startup::Get()->SwitchDialog(C4Startup::SDID_Mods);
}

void C4StartupMainDlg::OnOptionsBtn(C4GUI::Control *btn)
{
	// advance to options screen
	C4Startup::Get()->SwitchDialog(C4Startup::SDID_Options);
}

void C4StartupMainDlg::OnEditorBtn(C4GUI::Control *btn)
{
	if (!RestartApplication({"--editor"}))
	{
		C4Application::Instance().pGUI->ShowErrorMessage(LoadResStr("IDS_ERR_STARTEDITOR"));
	}
}

void C4StartupMainDlg::OnAboutBtn(C4GUI::Control *btn)
{
	// advance to about screen
	C4Startup::Get()->SwitchDialog(C4Startup::SDID_About);
}

void C4StartupMainDlg::OnExitBtn(C4GUI::Control *btn)
{
	// callback: exit button pressed
	C4Application::Instance().Quit();
}

void C4StartupMainDlg::OnTODO(C4GUI::Control *btn)
{
	GetScreen()->ShowMessage("not yet implemented", "2do", C4GUI::Ico_Error);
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
