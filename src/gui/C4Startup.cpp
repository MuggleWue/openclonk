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
// Startup screen for non-parameterized engine start

#include "C4Include.h"
#include "config/C4Config.h"
#include "game/C4Game.h"
#include "c4group/C4Language.h"
#include "C4ForbidLibraryCompilation.h"
#include "gui/C4Startup.h"

#include "C4Version.h"
#include "c4group/C4Components.h"
#include "c4group/C4PackCache.h"
#include "config/C4Reloc.h"
#include "game/C4Application.h"
#include "game/C4GraphicsSystem.h"
#include "graphics/C4FontLoader.h"
#include "graphics/C4GraphicsResource.h"
#include "graphics/C4Surface.h"
#include "gui/C4StartupAboutDlg.h"
#include "gui/C4StartupLegalDlg.h"
#include "gui/C4StartupMainDlg.h"
#include "gui/C4StartupNetDlg.h"
#include "gui/C4StartupOptionsDlg.h"
#include "gui/C4StartupPlrSelDlg.h"
#include "gui/C4StartupRail.h"
#include "gui/C4StartupSandboxDlg.h"
#include "gui/C4StartupScenSelDlg.h"
#include "gui/C4StartupModsDlg.h"

bool C4StartupGraphics::LoadFile(C4FacetID &rToFct, const char *szFilename)
{
	return C4Application::Instance().GraphicsResource.LoadFile(rToFct, szFilename, C4Application::Instance().GraphicsResource.Files, C4FCT_Full, C4FCT_Full, false, 0);
}

bool C4StartupGraphics::Init()
{
	C4Application::Instance().GraphicsResource.ProgressStart = 50;
	C4Application::Instance().GraphicsResource.ProgressIncrement = 8;
	// load startup specific graphics from gfxsys groupset
	C4Game::Active().SetInitProgress(38.0f);
	if (!LoadFile(fctDlgPaper, "StartupDlgPaper")) return false;
	if (!LoadFile(fctStartupLogo, "StartupLogo")) return false;
	C4Application::Instance().GraphicsResource.ProgressStart = 92;
	C4Application::Instance().GraphicsResource.ProgressIncrement = 0.5;
	if (!LoadFile(fctMainButtons, "StartupBigButton")) return false;
	barMainButtons.SetHorizontal(fctMainButtons);
	if (!LoadFile(fctMainButtonsDown, "StartupBigButtonDown")) return false;
	barMainButtonsDown.SetHorizontal(fctMainButtonsDown);
	if (!LoadFile(fctBookScroll, "StartupBookScroll")) return false;
	sfctBookScroll.Set(fctBookScroll);
	sfctBookScrollR.Set(fctBookScroll, 1);
	sfctBookScrollG.Set(fctBookScroll, 2);
	sfctBookScrollB.Set(fctBookScroll, 3);
	if (!LoadFile(fctContext, "StartupContext")) return false;
	fctContext.Set(fctContext.Surface,0,0,fctContext.Hgt,fctContext.Hgt);
	if (!LoadFile(fctScenSelIcons, "StartupScenSelIcons")) return false;
	fctScenSelIcons.Wdt = fctScenSelIcons.Hgt; // icon width is determined by icon height
	if (!LoadFile(fctScenSelTitleOverlay, "StartupScenSelTitleOv")) return false;
	if (!LoadFile(fctOptionsIcons, "StartupOptionIcons")) return false;
	fctOptionsIcons.Set(fctOptionsIcons.Surface, 0,0,fctOptionsIcons.Hgt,fctOptionsIcons.Hgt);
	if (!LoadFile(fctOptionsTabClip, "StartupTabClip")) return false;
#ifndef USE_CONSOLE
	if (!InitFonts()) return false;
#endif
	C4Game::Active().SetInitProgress(100);
	return true;
}

#ifndef USE_CONSOLE
bool C4StartupGraphics::InitFonts(bool fReportProgress)
{
	const char *szFont = C4Config::Active().General.RXFontName.c_str();
	if (!C4Application::Instance().GraphicsResource.FontLoader.InitFont(&BookFontCapt, szFont, C4FontLoader::C4FT_Caption, C4Config::Active().General.RXFontSize, &C4Application::Instance().GraphicsResource.Files, false, C4Application::Instance().GetUIScale()))
		{ LogFatal("Font Error (1)"); return false; }
	if (fReportProgress) C4Game::Active().SetInitProgress(97);
	if (!C4Application::Instance().GraphicsResource.FontLoader.InitFont(&BookFont, szFont, C4FontLoader::C4FT_Main, C4Config::Active().General.RXFontSize, &C4Application::Instance().GraphicsResource.Files, false, C4Application::Instance().GetUIScale()))
		{ LogFatal("Font Error (2)"); return false; }
	if (fReportProgress) C4Game::Active().SetInitProgress(98);
	if (!C4Application::Instance().GraphicsResource.FontLoader.InitFont(&BookFontTitle, szFont, C4FontLoader::C4FT_Title, C4Config::Active().General.RXFontSize, &C4Application::Instance().GraphicsResource.Files, false, C4Application::Instance().GetUIScale()))
		{ LogFatal("Font Error (3)"); return false; }
	if (fReportProgress) C4Game::Active().SetInitProgress(99);
	if (!C4Application::Instance().GraphicsResource.FontLoader.InitFont(&BookSmallFont, szFont, C4FontLoader::C4FT_MainSmall, C4Config::Active().General.RXFontSize, &C4Application::Instance().GraphicsResource.Files, false, C4Application::Instance().GetUIScale()))
		{ LogFatal("Font Error (4)"); return false; }
	const std::string heading_font = FormatString("%s,%d,700", std::string(TextUntil(szFont, ',')).c_str(), static_cast<int>(C4Config::Active().General.RXFontSize * 16 / 14));
	if (!C4Application::Instance().GraphicsResource.FontLoader.InitFont(&HeadingFont, heading_font.c_str(), C4FontLoader::C4FT_Caption, C4Config::Active().General.RXFontSize, &C4Application::Instance().GraphicsResource.Files, true, C4Application::Instance().GetUIScale()))
		{ LogFatal("Font Error (5)"); return false; }
	return true;
}
#endif

CStdFont &C4StartupGraphics::GetBlackFontByHeight(int32_t iHgt, float *pfZoom)
{
	// get optimal font for given control size
	CStdFont *pUseFont;
	if (iHgt <= BookSmallFont.GetFontHeight()) pUseFont = &BookSmallFont;
	else if (iHgt <= BookFont.GetFontHeight()) pUseFont = &BookFont;
	else if (iHgt <= BookFontCapt.GetFontHeight()) pUseFont = &BookFontCapt;
	else pUseFont = &BookFontTitle;
	// determine zoom
	if (pfZoom)
	{
		int32_t iFontHgt = pUseFont->GetFontHeight();
		if (iFontHgt)
			*pfZoom = (float) iHgt / (float) iFontHgt;
		else
			*pfZoom = 1.0f; // error
	}
	return *pUseFont;
}

// statics
C4Startup::DialogID C4Startup::eLastDlgID = C4Startup::SDID_Main;
C4Startup::DialogID C4Startup::eBackDlgID = C4Startup::SDID_Main;
std::string C4Startup::sSubDialog;
std::string C4Startup::sLastPlayedScenario;

// startup singleton instance
C4Startup *C4Startup::pInstance = nullptr;

C4Startup::C4Startup()
{
	// must be single!
	assert(!pInstance);
	pInstance = this;
}

C4Startup::~C4Startup()
{
	pInstance = nullptr;
	pLastDlg.reset();
	pCurrDlg.reset();
}

namespace
{
constexpr int32_t rail_margin = 8;
}

C4StartupDlg::C4StartupDlg(const char *szTitle) : C4GUI::FullscreenDialog(nullptr, nullptr)
{
	// Only now the margins of this class are used.
	UpdateOwnPos();
	SetTitle(szTitle);
	AddElement(new C4StartupRail(C4Rect(std::max(rail_margin, SafeInsets.Left) - GetMarginLeft(), std::max(rail_margin, SafeInsets.Top) - GetMarginTop(), C4StartupRail::GetWidth(),
	                                     rcBounds.Hgt - std::max(rail_margin, SafeInsets.Top) - std::max(rail_margin, SafeInsets.Bottom))));
}

int32_t C4StartupDlg::GetMarginLeft() { return std::max(rail_margin, SafeInsets.Left) + C4StartupRail::GetWidth() + std::max<int32_t>(iDlgMarginX, 12); }
int32_t C4StartupDlg::GetMarginRight() { return std::max<int32_t>({iDlgMarginX, 12, SafeInsets.Right}); }
int32_t C4StartupDlg::GetMarginTop() { return SafeInsets.Top + (C4GUI::MenuDesign::IsCompact() ? 48 : 64); }
int32_t C4StartupDlg::GetMarginBottom() { return std::max<int32_t>(C4GUI::MenuDesign::IsCompact() ? 8 : std::max<int32_t>(iDlgMarginY, 12), SafeInsets.Bottom); }

C4Startup::DialogID C4Startup::GetSection()
{
	switch (eLastDlgID)
	{
	case SDID_ScenSelNetwork: return SDID_NetJoin;
	case SDID_Legal: return SDID_About;
	case SDID_Sandbox: return SDID_ScenSel;
	default: return eLastDlgID;
	}
}

void C4Startup::Navigate(DialogID eToDlg)
{
	if (pCurrDlg && !pCurrDlg->CanLeave()) return;
	if (SwitchDialog(eToDlg)) fBackToMain = true;
}

C4StartupDlg *C4Startup::SwitchDialog(DialogID eToDlg, bool fFade, const char *szSubDialog)
{
#ifdef USE_CONSOLE
	return nullptr;
#else
	// Don't switch startup screens while pre-lobby game init is running on top of the menu
	if (C4Game::Active().IsPreLobbyInit()) return nullptr;
	// The previous dialog is gone if the current one had to be built again for another screen size.
	if (eToDlg == SDID_Back && fRebuilt && !fLastDlgWasBack && !fBackToMain) eToDlg = eBackDlgID;
	fRebuilt = false;
	// can't go back twice, because dialog is not remembered: Always go back to main in this case
	if (eToDlg == SDID_Back && (fLastDlgWasBack || fBackToMain || !pLastDlg)) eToDlg = SDID_Main;
	fBackToMain = false;
	fLastDlgWasBack = false;
	// create new dialog
	std::unique_ptr<C4StartupDlg> pToDlg;
	switch (eToDlg)
	{
	case SDID_Main:
		pToDlg = std::make_unique<C4StartupMainDlg>();
		break;
	case SDID_ScenSel:
		pToDlg = std::make_unique<C4StartupScenSelDlg>(false);
		break;
	case SDID_ScenSelNetwork:
		pToDlg = std::make_unique<C4StartupScenSelDlg>(true);
		break;
	case SDID_NetJoin:
		pToDlg = std::make_unique<C4StartupNetDlg>();
		break;
	case SDID_Options:
		pToDlg = std::make_unique<C4StartupOptionsDlg>();
		break;
	case SDID_About:
		pToDlg = std::make_unique<C4StartupAboutDlg>();
		break;
	case SDID_Legal:
		pToDlg = std::make_unique<C4StartupLegalDlg>();
		break;
	case SDID_PlrSel:
		pToDlg = std::make_unique<C4StartupPlrSelDlg>();
		break;
	case SDID_Mods:
		pToDlg = std::make_unique<C4StartupModsDlg>();
		break;
	case SDID_Sandbox:
		pToDlg = std::make_unique<C4StartupSandboxDlg>();
		break;
	case SDID_Back:
		pToDlg = std::move(pLastDlg);
		fLastDlgWasBack = true;
		break;
	};
	assert(pToDlg);
	if (!pToDlg) return nullptr;
	if (eToDlg == SDID_Back)
		eLastDlgID = eBackDlgID;
	else
	{
		// remember current position
		eBackDlgID = eLastDlgID;
		eLastDlgID = eToDlg;
		if (eToDlg != SDID_ScenSel && eToDlg != SDID_ScenSelNetwork)
			sLastPlayedScenario.clear();
		// kill any old dialog
		pLastDlg.reset();
	}
	// retain current dialog as last, so it can fade out and may be used later
	if ((pLastDlg = std::move(pCurrDlg)))
	{
		if (fFade)
		{
			if (!pLastDlg->IsShown()) pLastDlg->Show(C4Application::Instance().pGUI, false);
			pLastDlg->FadeOut(true);
		}
		else
		{
			pLastDlg.reset();
		}
	}
	// Okay; now using this dialog
	C4StartupDlg *pNewDlg = pToDlg.get();
	pCurrDlg = std::move(pToDlg);
	// go to dialog subscreen
	if (szSubDialog) pCurrDlg->SetSubscreen(szSubDialog);
	// fade in new dlg
	if (fFade)
	{
		if (!pNewDlg->FadeIn(C4Application::Instance().pGUI))
		{
			pCurrDlg.reset();
			return nullptr;
		}
	}
	else
	{
		if (!pNewDlg->Show(C4Application::Instance().pGUI, true))
		{
			pCurrDlg.reset();
			return nullptr;
		}
	}
	return pNewDlg;
#endif
}

bool C4Startup::RebuildDialog()
{
	if (!pCurrDlg || C4Game::Active().IsPreLobbyInit() || C4GUI::Screen::GetScreenS()->HasDialogAboveScreen()) return false;
	// Keep what the player has entered or selected.
	pCurrDlg->OnEnterBackground();
	const std::string subscreen = pCurrDlg->GetSubscreen();
	const DialogID back = eBackDlgID;
	const bool back_to_main = fBackToMain, was_back = fLastDlgWasBack;
	if (!SwitchDialog(eLastDlgID, false, subscreen.empty() ? nullptr : subscreen.c_str())) return false;
	eBackDlgID = back;
	fBackToMain = back_to_main;
	fLastDlgWasBack = was_back;
	fRebuilt = true;
	return true;
}

void C4Startup::DoStartup()
{
	assert(!fInStartup);
	assert(C4Application::Instance().pGUI);
	// now in startup!
	fInStartup = true;
	fLastDlgWasBack = false;

	C4Application::Instance().GraphicsSystem.EnableLoaderDrawing();

	// clear any previous
	pLastDlg.reset();
	pCurrDlg.reset();

	// start with the last dlg that was shown - at first startup main dialog
	SwitchDialog(eLastDlgID, true, sSubDialog.empty() ? nullptr : sSubDialog.c_str());

	// Pre-warm immutable base packs and Material.ocg textures in the background while
	// the player is in the menu so starting a round avoids disk scans and PNG decoding.
	// Note: live file monitoring (AutoFileReload) is only active when Application.isEditor is true.
	if (!C4Application::Instance().isEditor)
	{
		C4PackCache::SetPaused(false);
		C4MaterialTextureCache::SetPaused(false);
		const char *base_packs[] = { C4CFN_Objects, C4CFN_Material, C4CFN_System, C4CFN_Graphics };
		for (const char *pack : base_packs)
		{
			C4Group probe;
			if (C4Application::Instance().Reloc.Open(probe, pack) && !probe.IsPacked())
			{
				C4PackCache::PrewarmPackAsync(probe.GetFullName().c_str());
				if (SEqual(pack, C4CFN_Material))
					C4MaterialTextureCache::PrewarmDirectoryAsync(probe.GetFullName().c_str());
			}
		}
	}

	// show error dlg if restart
	ShowPendingError();
	ShowReleaseNotesIfNeeded();
}

std::vector<C4Startup::ReleaseNote> C4Startup::GetReleaseNotes()
{
	// The versions are separated by empty lines. The first line of each is its title.
	std::vector<ReleaseNote> result;
	std::string_view notes = LoadResStr("IDS_MSG_RELEASENOTES");
	while (!notes.empty())
	{
		const size_t end = notes.find("||");
		const std::string_view note = notes.substr(0, end);
		notes.remove_prefix(end == std::string_view::npos ? notes.size() : end + 2);
		const size_t title_end = note.find('|');
		std::string_view title = note.substr(0, title_end);
		if (!title.empty() && title.back() == ':') title.remove_suffix(1);
		if (title.empty()) continue;
		result.push_back({std::string(title), std::string(title_end == std::string_view::npos ? std::string_view() : note.substr(title_end + 1))});
	}
	return result;
}

void C4Startup::ShowReleaseNotes(C4GUI::Screen *pScreen)
{
	if (!pScreen) return;
	// Only this version. The others are in the version history of the settings.
	const auto notes = GetReleaseNotes();
	if (notes.empty()) return;
	pScreen->ShowRemoveDlg(new C4GUI::InfoDialog(LoadResStr("IDS_DLG_RELEASENOTES"), 12, notes.front().title + "||" + notes.front().text));
}

void C4Startup::ShowReleaseNotesIfNeeded()
{
	C4Config &config = C4Config::Active();
	if (config.Startup.LastReleaseNotesVersion == C4VERSION) return;
	config.Startup.LastReleaseNotesVersion = C4VERSION;
	config.Save();
	ShowReleaseNotes(C4Application::Instance().pGUI);
}

void C4Startup::ShowPendingError()
{
	if (C4Game::Active().fQuitWithError || GetFatalError())
	{
		C4Game::Active().fQuitWithError = false;
		// preferred: Show fatal error
		const char *szErr = GetFatalError();
		if (szErr)
		{
			C4Application::Instance().pGUI->ShowMessage(szErr, LoadResStr("IDS_DLG_LOG"), C4GUI::Ico_Error);
		}
		else
		{
			// fallback to showing complete log
			std::optional<std::string> sLastLog = GetLogSection(C4Game::Active().StartupLogPos, C4Game::Active().QuitLogPos - C4Game::Active().StartupLogPos);
			if (sLastLog && !sLastLog->empty())
				C4Application::Instance().pGUI->ShowRemoveDlg(new C4GUI::InfoDialog(LoadResStr("IDS_DLG_LOG"), 10, *sLastLog));
		}
		ResetFatalError();
	}
}

void C4Startup::DontStartup()
{
	// check whether startup was aborted
	pLastDlg.reset();
	if (pCurrDlg)
	{
		// deinit last shown dlg
		if (pCurrDlg->IsShown())
		{
			pCurrDlg->Close(true);
		}
		pCurrDlg.reset();
	}

	// now no more in startup!
	fInStartup = false;

	// after startup: cleanup
	C4Application::Instance().pGUI->CloseAllDialogs(true);
}

void C4Startup::CloseStartup()
{
	if (pInstance) pInstance->DontStartup();
}

C4Startup *C4Startup::EnsureLoaded()
{
	// create and load startup data if not done yet
	assert(C4Application::Instance().pGUI);
	if (!pInstance)
	{
		C4Game::Active().SetInitProgress(36.0f);
		C4Startup *pStartup = new C4Startup();
		C4Game::Active().SetInitProgress(37.0f);
		// load startup specific gfx
		if (!pStartup->Graphics.Init())
			{ LogFatal(LoadResStr("IDS_ERR_NOGFXSYS")); delete pStartup; return nullptr; }
	}
	return pInstance;
}

void C4Startup::Unload()
{
	// make sure startup data is destroyed
	if (pInstance) { delete pInstance; pInstance=nullptr; }
}

void C4Startup::InitStartup()
{
	// ensure gfx are loaded
	C4Startup *pStartup = EnsureLoaded();
	if (!pStartup)
	{
		C4Application::Instance().Quit();
		return;
	}
	// exec it
	pStartup->DoStartup();
}

void C4Startup::ResumeStartup()
{
	if (!pInstance)
	{
		InitStartup();
		return;
	}
	if (pInstance->fInStartup)
		pInstance->ShowPendingError();
	else
		pInstance->DoStartup();
}

bool C4Startup::SetStartScreen(const char *szScreen, const char *szSubDialog)
{
	sSubDialog.clear();
	if (szSubDialog != nullptr)
		sSubDialog = szSubDialog;

	// set dialog ID to be shown to specified value
	if (SEqualNoCase(szScreen, "main"))
		eLastDlgID = SDID_Main;
	if (SEqualNoCase(szScreen, "scen"))
		eLastDlgID = SDID_ScenSel;
	if (SEqualNoCase(szScreen, "netscen"))
		eLastDlgID = SDID_ScenSelNetwork;
	else if (SEqualNoCase(szScreen, "net"))
		eLastDlgID = SDID_NetJoin;
	else if (SEqualNoCase(szScreen, "sandbox"))
		eLastDlgID = SDID_Sandbox;
	else if (C4ConfigNetwork::OnlineServices && SEqualNoCase(szScreen, "mods"))
		eLastDlgID = SDID_Mods;
	else if (SEqualNoCase(szScreen, "options"))
		eLastDlgID = SDID_Options;
	else if (SEqual2NoCase(szScreen, "options-"))
	{
		eLastDlgID = SDID_Options;
		// subscreen of options
		sSubDialog = szScreen+8;

	}
	else if (SEqualNoCase(szScreen, "plrsel"))
		eLastDlgID = SDID_PlrSel;
	else if (SEqualNoCase(szScreen, "about"))
		eLastDlgID = SDID_About;
	else return false;
	return true;
}

std::string C4Startup::TakeLastPlayedScenario()
{
	std::string result = std::move(sLastPlayedScenario);
	sLastPlayedScenario.clear();
	return result;
}

void C4Startup::OnKeyboardLayoutChanged()
{
	// forward message to current dialog
	if (pCurrDlg) pCurrDlg->OnKeyboardLayoutChanged();
}

void C4Startup::OnEnterBackground()
{
	// forward message to current dialog
	if (pInstance && pInstance->pCurrDlg) pInstance->pCurrDlg->OnEnterBackground();
}

void C4Startup::OnLeagueOptionChanged()
{
	// forward message to current dialog
	if (pCurrDlg) pCurrDlg->OnLeagueOptionChanged();
}
