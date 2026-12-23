/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2008-2009, RedWolf Design GmbH, http://www.clonk.de/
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
// file selection dialogs

#include "C4Include.h"
#include "game/C4Application.h"
#include "config/C4Config.h"
#include "c4group/C4Language.h"
#include "gui/C4FileSelDlg.h"

#include "C4Version.h"
#include "graphics/C4Draw.h"
#include "graphics/C4GraphicsResource.h" // only for single use of Application.GraphicsResource.fctOKCancel below...

#ifdef _WIN32
#ifndef _WIN32_IE
#define _WIN32_IE 0x0400
#endif
#undef MK_ALT
#include <shlobj.h>
#ifndef CSIDL_MYPICTURES
#define CSIDL_MYPICTURES 0x0027
#endif
#endif

// ---------------------------------------------------
// C4FileSelDlg::ListItem

C4FileSelDlg::ListItem::ListItem(const char *szFilename) : C4GUI::Control(C4Rect(0,0,0,0))
{
	if (szFilename) sFilename = szFilename; else sFilename.clear();
}

C4FileSelDlg::ListItem::~ListItem() = default;

// ---------------------------------------------------
// C4FileSelDlg::DefaultListItem

C4FileSelDlg::DefaultListItem::DefaultListItem(const char *szFilename, bool fTruncateExtension, bool fCheckbox, bool fGrayed, C4GUI::Icons eIcon)
		: C4FileSelDlg::ListItem(szFilename), pLbl(nullptr), pCheck(nullptr), pKeyCheck(nullptr), fGrayed(fGrayed)
{
	std::string sLabel = szFilename ? ::GetFilename(szFilename) : LoadResStr("IDS_CTL_NONE");
	if (szFilename && fTruncateExtension)
	{
		const char *szExtension = GetExtension(sLabel.c_str());
		if (*szExtension) sLabel.resize(szExtension - 1 - sLabel.c_str());
	}
	rcBounds.Hgt = C4Application::Instance().GraphicsResource.TextFont.GetLineHeight();
	UpdateSize();
	C4GUI::ComponentAligner caMain(GetContainedClientRect(),0,0);
	int32_t iHeight = caMain.GetInnerHeight();
	if (fCheckbox)
	{
		pCheck = new C4GUI::CheckBox(caMain.GetFromLeft(iHeight), nullptr, false);
		if (fGrayed) pCheck->SetEnabled(false);
		AddElement(pCheck);
		pKeyCheck = std::make_unique<C4KeyBinding>(C4KeyCodeEx(K_SPACE), "FileSelToggleFileActive", KEYSCOPE_Gui,
		                             new C4GUI::ControlKeyCB<ListItem>(*this, &ListItem::UserToggleCheck), C4CustomKey::PRIO_Ctrl);
	}
	C4GUI::Icon *pIco = new C4GUI::Icon(caMain.GetFromLeft(iHeight), eIcon);
	AddElement(pIco);
	pLbl = new C4GUI::Label(sLabel.c_str(), caMain.GetAll(), ALeft, fGrayed ? C4GUI_CheckboxDisabledFontClr : C4GUI_CheckboxFontClr);
	AddElement(pLbl);
}

void C4FileSelDlg::DefaultListItem::UpdateOwnPos()
{
	BaseClass::UpdateOwnPos();
	if (!pLbl) return;
	C4GUI::ComponentAligner caMain(GetContainedClientRect(),0,0);
	caMain.GetFromLeft(caMain.GetInnerHeight()*(1+!!pCheck));
	pLbl->SetBounds(caMain.GetAll());
}

bool C4FileSelDlg::DefaultListItem::IsChecked() const
{
	return pCheck ? pCheck->GetChecked() : false;
}

void C4FileSelDlg::DefaultListItem::SetChecked(bool fChecked)
{
	// store new state in checkbox
	if (pCheck) pCheck->SetChecked(fChecked);
}

bool C4FileSelDlg::DefaultListItem::UserToggleCheck()
{
	// toggle if possible
	if (pCheck && !IsGrayed())
	{
		pCheck->ToggleCheck(true);
		return true;
	}
	return false;
}




// ---------------------------------------------------
// C4FileSelDlg

C4FileSelDlg::C4FileSelDlg(const char *szRootPath, const char *szTitle, C4FileSel_BaseCB *pSelCallback, bool fInitElements)
		: C4GUI::Dialog(Clamp(C4GUI::GetSafeRect().Wdt*2/3+10, 300,600), Clamp(C4GUI::GetSafeRect().Hgt*2/3+10, 220,500), szTitle, false),
		pLocationComboBox(nullptr), pFileListBox(nullptr), pSelectionInfoBox(nullptr), btnOK(nullptr), iLocationCount(0), pSelection(nullptr), pSelCallback(pSelCallback)
{
	sTitle = szTitle ? szTitle : "";
	// key bindings
	pKeyRefresh = std::make_unique<C4KeyBinding>(C4KeyCodeEx(K_F5), "FileSelReload", KEYSCOPE_Gui,
	                               new C4GUI::DlgKeyCB<C4FileSelDlg>(*this, &C4FileSelDlg::KeyRefresh), C4CustomKey::PRIO_CtrlOverride);
	pKeyEnterOverride = std::make_unique<C4KeyBinding>(C4KeyCodeEx(K_RETURN), "FileSelConfirm", KEYSCOPE_Gui,
	                                     new C4GUI::DlgKeyCB<C4FileSelDlg>(*this, &C4FileSelDlg::KeyEnter), C4CustomKey::PRIO_CtrlOverride);
	if (fInitElements) InitElements();
	sPath = szRootPath ? szRootPath : "";
}

void C4FileSelDlg::InitElements()
{
	UpdateSize();
	CStdFont *pUseFont = &(C4Application::Instance().GraphicsResource.TextFont);
	// main calcs
	bool fHasOptions = HasExtraOptions();
	C4GUI::ComponentAligner caMain(GetClientRect(), 0,0, true);
	C4Rect rcOptions;
	C4GUI::ComponentAligner caButtonArea(caMain.GetFromBottom(C4GUI_ButtonAreaHgt, 2*C4GUI_DefButton2Wdt+4*C4GUI_DefButton2HSpace),C4GUI_DefButton2HSpace,(C4GUI_ButtonAreaHgt-C4GUI_ButtonHgt)/2);
	if (fHasOptions) rcOptions = caMain.GetFromBottom(pUseFont->GetLineHeight() + 2*C4GUI_DefDlgSmallIndent);
	C4GUI::ComponentAligner caUpperArea(caMain.GetAll(), C4GUI_DefDlgIndent, C4GUI_DefDlgIndent, true);
	// create file selection area
	if (iLocationCount)
	{
		C4GUI::ComponentAligner caLocations(caUpperArea.GetFromTop(C4GUI::ComboBox::GetDefaultHeight() + 2*C4GUI_DefDlgSmallIndent), C4GUI_DefDlgIndent,C4GUI_DefDlgSmallIndent, false);
		std::string sText(LoadResStr("IDS_TEXT_LOCATION"));
		EmplaceElement<C4GUI::Label>(sText.c_str(), caLocations.GetFromLeft(pUseFont->GetTextWidth(sText.c_str())), ALeft);
		pLocationComboBox = new C4GUI::ComboBox(caLocations.GetAll());
		pLocationComboBox->SetComboCB(new C4GUI::ComboBox_FillCallback<C4FileSelDlg>(this, &C4FileSelDlg::OnLocationComboFill, &C4FileSelDlg::OnLocationComboSelChange));
		pLocationComboBox->SetText(pLocations[0].sName.c_str());

	}
	// create file selection area
	bool fHasPreview = HasPreviewArea();
	pFileListBox = new C4GUI::ListBox(fHasPreview ? caUpperArea.GetFromLeft(caUpperArea.GetWidth()/2) : caUpperArea.GetAll(), GetFileSelColWidth());
	pFileListBox ->SetSelectionChangeCallbackFn(new C4GUI::CallbackHandler<C4FileSelDlg>(this, &C4FileSelDlg::OnSelChange));
	pFileListBox ->SetSelectionDblClickFn(new C4GUI::CallbackHandler<C4FileSelDlg>(this, &C4FileSelDlg::OnSelDblClick));
	if (fHasPreview)
	{
		caUpperArea.ExpandLeft(C4GUI_DefDlgIndent);
		pSelectionInfoBox = new C4GUI::TextWindow(caUpperArea.GetAll());
		pSelectionInfoBox->SetDecoration(true, true, nullptr, true);
	}
	// create button area
	C4GUI::Button *btnAbort = new C4GUI::CancelButton(caButtonArea.GetFromRight(C4GUI_DefButton2Wdt));
	btnOK = new C4GUI::OKButton(caButtonArea.GetFromRight(C4GUI_DefButton2Wdt));
	// add components in tab order
	if (pLocationComboBox) AddElement(pLocationComboBox);
	AddElement(pFileListBox);
	if (pSelectionInfoBox) AddElement(pSelectionInfoBox);
	if (fHasOptions) AddExtraOptions(rcOptions);
	AddElement(btnOK);
	AddElement(btnAbort);
	SetFocus(pFileListBox, false);
	// no selection yet
	UpdateSelection();
}

C4FileSelDlg::~C4FileSelDlg()
{
	if (pSelCallback) delete pSelCallback;
}

void C4FileSelDlg::OnLocationComboFill(C4GUI::ComboBox_FillCB *pFiller)
{
	// Add all locations
	for (int32_t i=0; i<iLocationCount; ++i)
		pFiller->AddEntry(pLocations[i].sName.c_str(), i);
}

bool C4FileSelDlg::OnLocationComboSelChange(C4GUI::ComboBox *pForCombo, int32_t idNewSelection)
{
	SetCurrentLocation(idNewSelection, true);
	// No text change by caller; text alread changed by SetCurrentLocation
	return true;
}

void C4FileSelDlg::SetPath(const char *szNewPath, bool fRefresh)
{
	sPath = szNewPath ? szNewPath : "";
	if (fRefresh && IsShown()) UpdateFileList();
}

void C4FileSelDlg::OnShown()
{
	BaseClass::OnShown();
	// load files
	UpdateFileList();
}

void C4FileSelDlg::UserClose(bool fOK)
{
	if (!fOK || pSelection)
	{
		// allow OK only if something is sth is selected
		Close(fOK);
	}
	else
	{
		GetScreen()->ShowErrorMessage(LoadResStr("IDS_ERR_PLEASESELECTAFILEFIRST"));
	}
}

void C4FileSelDlg::OnClosed(bool fOK)
{
	if (fOK && pSelection && pSelCallback)
		pSelCallback->OnFileSelected(pSelection->GetFilename());
	// base call: Might delete dlg
	BaseClass::OnClosed(fOK);
}

void C4FileSelDlg::OnSelDblClick(class C4GUI::Element *pEl)
{
	// item double-click: confirms with this file in single mode; toggles selection in multi mode
	if (IsMultiSelection())
	{
		ListItem *pItem = static_cast<ListItem *>(pEl);
		pItem->UserToggleCheck();
	}
	else
		UserClose(true);
}

C4FileSelDlg::ListItem *C4FileSelDlg::CreateListItem(const char *szFilename)
{
	// Default list item
	if (szFilename)
		return new DefaultListItem(szFilename, !!GetFileMask(), IsMultiSelection(), IsItemGrayed(szFilename), GetFileItemIcon());
	else
		return new DefaultListItem(nullptr, false, IsMultiSelection(), false, GetFileItemIcon());
}

void C4FileSelDlg::UpdateFileList()
{
	// reload files
	C4GUI::Element *pEl;
	while ((pEl = pFileListBox->GetFirst())) delete pEl;
	// file items
	const char *szFileMask = GetFileMask();
	std::vector<std::string> files;
	for (DirectoryIterator iter(sPath.c_str()); *iter; ++iter)
		if (!szFileMask || WildcardListMatch(szFileMask, *iter))
			files.emplace_back(*iter);
	SortFiles(files);
	for (const std::string &file : files)
		pFileListBox->AddElement(CreateListItem(file.c_str()));
	// none-item?
	if (HasNoneItem())
	{
		pFileListBox->AddElement(CreateListItem(nullptr));
	}
	// list now done
	// path into title
	const char *szPath = sPath.c_str();
	SetTitle(*szPath ? FormatString("%s [%s]", sTitle.c_str(), szPath).c_str() : sTitle.c_str());
	// initial no-selection
	UpdateSelection();
}

void C4FileSelDlg::UpdateSelection()
{
	// update selection from list
	pSelection = static_cast<ListItem *>(pFileListBox->GetSelectedItem());
	// OK button only available if selection
	// SetEnabled would look a lot better here, but it doesn't exist yet :(
	// selection preview, if enabled
	if (pSelectionInfoBox)
	{
		// default empty
		pSelectionInfoBox->ClearText(false);
		if (!pSelection) { pSelectionInfoBox->UpdateHeight(); return; }
		// add selection description
		if (pSelection->GetFilename())
			pSelectionInfoBox->AddTextLine(pSelection->GetFilename(), &C4Application::Instance().GraphicsResource.TextFont, C4GUI_MessageFontClr, true, false);
	}
}

void C4FileSelDlg::SetSelection(const char *szNewSelection, bool fFilenameOnly)
{
	// check all selected definitions
	for (ListItem *pFileItem = static_cast<ListItem *>(pFileListBox->GetFirst()); pFileItem; pFileItem = static_cast<ListItem *>(pFileItem->GetNext()))
	{
		const char *szFileItemFilename = pFileItem->GetFilename();
		if (fFilenameOnly) szFileItemFilename = GetFilename(szFileItemFilename);
		pFileItem->SetChecked(szNewSelection && szFileItemFilename && IsModule(szNewSelection, szFileItemFilename));
	}
}

std::string C4FileSelDlg::GetSelection(const char *szFixedSelection, bool fFilenameOnly) const
{
	std::string sResult;
	if (!IsMultiSelection())
	{
		// get single selected file for single selection dlg
		if (pSelection && pSelection->GetFilename()) sResult = fFilenameOnly ? GetFilename(pSelection->GetFilename()) : pSelection->GetFilename();
	}
	else
	{
		// force fixed selection first
		if (szFixedSelection) sResult += szFixedSelection;
		//  get ';'-separated list for multi selection dlg
		for (ListItem *pFileItem = static_cast<ListItem *>(pFileListBox->GetFirst()); pFileItem; pFileItem = static_cast<ListItem *>(pFileItem->GetNext()))
			if (pFileItem->IsChecked())
			{
				const char *szAppendFilename = pFileItem->GetFilename();
				if (fFilenameOnly) szAppendFilename = GetFilename(szAppendFilename);
				// prevent adding entries twice (especially those from the fixed selection list)
				if (!IsModule(sResult, szAppendFilename))
				{
					if (!sResult.empty()) sResult += ';';
					sResult += szAppendFilename;
				}
			}
	}
	return sResult;
}

void C4FileSelDlg::AddLocation(const char *szName, const char *szPath)
{
	// add to list
	Location &NewLocation = pLocations.emplace_back();
	NewLocation.sName = szName ? szName : "";
	NewLocation.sPath = szPath ? szPath : "";
	iLocationCount = pLocations.size();
	// first location? Then set path to this
	if (iLocationCount == 1) SetPath(szPath, false);
}

void C4FileSelDlg::AddCheckedLocation(const char *szName, const char *szPath)
{
	// check location
	// path must exit
	if (!szPath || !*szPath) return;
	if (!DirectoryExists(szPath)) return;
	// path must not be in list yet
	for (int32_t i=0; i<iLocationCount; ++i)
		if (ItemIdentical(szPath, pLocations[i].sPath.c_str()))
			return;
	// OK; add it!
	AddLocation(szName, szPath);
}

int32_t C4FileSelDlg::GetCurrentLocationIndex() const
{
	return iCurrentLocationIndex;
}

void C4FileSelDlg::SetCurrentLocation(int32_t idx, bool fRefresh)
{
	// safety
	if (!Inside<int32_t>(idx, 0,iLocationCount)) return;
	// update ComboBox-text
	iCurrentLocationIndex = idx;
	if (pLocationComboBox) pLocationComboBox->SetText(pLocations[idx].sName.c_str());
	// set new path
	SetPath(pLocations[idx].sPath.c_str(), fRefresh);
}


// ---------------------------------------------------
// C4PlayerSelDlg

C4PlayerSelDlg::C4PlayerSelDlg(C4FileSel_BaseCB *pSelCallback)
		: C4FileSelDlg(C4Config::Active().General.UserDataPath.c_str(), LoadResStr("IDS_MSG_SELECTPLR"), pSelCallback)
{
}


// ---------------------------------------------------
// C4DefinitionSelDlg

C4DefinitionSelDlg::C4DefinitionSelDlg(C4FileSel_BaseCB *pSelCallback, const char *szFixedSelection)
		: C4FileSelDlg(C4Config::Active().General.UserDataPath.c_str(), FormatString(LoadResStr("IDS_MSG_SELECT"), LoadResStr("IDS_DLG_DEFINITIONS")).c_str(), pSelCallback)
{
	if (szFixedSelection) sFixedSelection = szFixedSelection;
}

void C4DefinitionSelDlg::OnShown()
{
	// base call: load file list
	C4FileSelDlg::OnShown();
	// initial selection
	if (!sFixedSelection.empty()) SetSelection(sFixedSelection.c_str(), true);
}

bool C4DefinitionSelDlg::IsItemGrayed(const char *szFilename) const
{
	// cannot change initial selection
	if (sFixedSelection.empty()) return false;
	return IsModule(sFixedSelection, GetFilename(szFilename));
}

bool C4DefinitionSelDlg::SelectDefinitions(C4GUI::Screen *pOnScreen, std::string *pSelection)
{
	// let the user select definitions by showing a modal selection dialog
	auto pDlg = std::make_unique<C4DefinitionSelDlg>(nullptr, pSelection->c_str());
	bool fResult;
	if ((fResult = pOnScreen->ShowModalDlg(pDlg.get(), false)))
	{
		*pSelection = pDlg->GetSelection(pSelection->c_str(), true);
	}
	return fResult;
}



// ---------------------------------------------------
// C4PortraitSelDlg::ListItem

C4PortraitSelDlg::ListItem::ListItem(const char *szFilename) : C4FileSelDlg::ListItem(szFilename)
{
	CStdFont *pUseFont = &(C4Application::Instance().GraphicsResource.MiniFont);
	// determine label text
	std::string sDisplayLabel;
	if (szFilename)
	{
		sDisplayLabel = ::GetFilename(szFilename);
		const char *szExtension = GetExtension(sDisplayLabel.c_str());
		if (*szExtension) sDisplayLabel.resize(szExtension - 1 - sDisplayLabel.c_str());
	}
	else
	{
		sDisplayLabel = LoadResStr("IDS_MSG_NOPORTRAIT");
	}
	// insert linebreaks into label text
	int iLineHgt;
	std::tie(sFilenameLabelText, iLineHgt) = pUseFont->BreakMessage(sDisplayLabel.c_str(), ImagePreviewSize-6, false);
	iLineHgt = std::max<int32_t>(iLineHgt, 1);
	// set size
	SetBounds(C4Rect(0,0,ImagePreviewSize,ImagePreviewSize+iLineHgt));
}

void C4PortraitSelDlg::ListItem::Load()
{
	fWanted = false;
	// Photos are large. Keep only as much as is shown, or a folder with many of them would fill the memory.
	C4DecodedImage image;
	fError = !C4Surface::DecodeImageFromFile(sFilename.c_str(), GetExtension(sFilename.c_str()), image) || image.Wdt <= 0 || image.Hgt <= 0;
	if (fError) return;
	const int size = std::max(1, static_cast<int>(ImagePreviewSize * C4GUI::GetZoom()));
	const float scale = std::max(1.0f, static_cast<float>(std::max(image.Wdt, image.Hgt)) / size);
	const int width = std::max(1, static_cast<int>(image.Wdt / scale)), height = std::max(1, static_cast<int>(image.Hgt / scale));
	std::vector<uint32_t> pixels(static_cast<size_t>(width) * height);
	for (int y = 0; y < height; ++y)
		for (int x = 0; x < width; ++x)
		{
			// Average of the pixels that this one stands for, at most 8x8 of them
			const int left = static_cast<int>(x * scale), top = static_cast<int>(y * scale);
			const int right = std::clamp(static_cast<int>((x + 1) * scale), left + 1, std::max(left + 1, image.Wdt));
			const int bottom = std::clamp(static_cast<int>((y + 1) * scale), top + 1, std::max(top + 1, image.Hgt));
			const int step_x = std::max(1, (right - left) / 8), step_y = std::max(1, (bottom - top) / 8);
			uint32_t sum[4] = {}, count = 0;
			for (int from_y = top; from_y < bottom; from_y += step_y)
				for (int from_x = left; from_x < right; from_x += step_x, ++count)
				{
					const uint32_t color = image.Pixels[static_cast<size_t>(from_y) * image.Wdt + from_x];
					for (int channel = 0; channel < 4; ++channel) sum[channel] += (color >> (8 * channel)) & 0xff;
				}
			for (int channel = 0; channel < 4; ++channel)
				pixels[static_cast<size_t>(y) * width + x] |= (sum[channel] / count) << (8 * channel);
		}
	if (fctImage.GetFace().CreateFromPixels(width, height, 0, pixels.data()))
		fctImage.Set(&fctImage.GetFace(), 0, 0, width, height);
	else
		fError = true;
}

void C4PortraitSelDlg::ListItem::DrawElement(C4TargetFacet &cgo)
{
	// Draw picture
	CStdFont *pUseFont = &(C4Application::Instance().GraphicsResource.MiniFont);
	C4Facet cgoPicture(cgo.Surface, cgo.TargetX+rcBounds.x, cgo.TargetY+rcBounds.y, ImagePreviewSize, ImagePreviewSize);
	if (fError || sFilename.empty())
	{
		C4Facet &fctNoneImg = C4Application::Instance().GraphicsResource.fctOKCancel;
		fctNoneImg.Draw(cgoPicture.Surface, cgoPicture.X+(cgoPicture.Wdt-fctNoneImg.Wdt)/2, cgoPicture.Y+(cgoPicture.Hgt-fctNoneImg.Hgt)/2, 1,0);
	}
	else
	{
		if (!fctImage.Surface)
		{
			// not loaded yet
			fWanted = true;
			C4Application::Instance().pDraw->TextOut(LoadResStr("IDS_PRC_INITIALIZE"), C4Application::Instance().GraphicsResource.MiniFont, 1.0f, cgo.Surface, cgoPicture.X+cgoPicture.Wdt/2, cgoPicture.Y+(cgoPicture.Hgt-C4Application::Instance().GraphicsResource.MiniFont.GetFontHeight())/2, C4GUI_StatusFontClr, ACenter, false);
		}
		else
		{
			fctImage.Draw(cgoPicture);
		}
	}
	// draw filename
	C4Application::Instance().pDraw->TextOut(sFilenameLabelText.c_str(), *pUseFont, 1.0f, cgo.Surface, cgoPicture.X+rcBounds.Wdt/2, cgoPicture.Y+cgoPicture.Hgt, C4GUI_MessageFontClr, ACenter, false);
}


// ---------------------------------------------------
// C4PortraitSelDlg

C4PortraitSelDlg::C4PortraitSelDlg(C4FileSel_BaseCB *pSelCallback)
		: C4FileSelDlg(C4Config::Active().General.SystemDataPath.c_str(), FormatString(LoadResStr("IDS_MSG_SELECT"), LoadResStr("IDS_TYPE_PORTRAIT")).c_str(), pSelCallback, false)
{
	std::string path;
	// add common picture locations
	std::string strLocation;
#ifdef OC_PLATFORM_SAILFISH
	// The folders that the app is allowed to read
	const std::string home = getenv("HOME") ? getenv("HOME") : "";
	AddCheckedLocation(LoadResStr("IDS_TEXT_CAMERA"), (home + "/Pictures/Camera").c_str());
	AddCheckedLocation(LoadResStr("IDS_TEXT_MYPICTURES"), (home + "/Pictures").c_str());
	AddCheckedLocation(LoadResStr("IDS_TEXT_DOWNLOADS"), (home + "/Downloads").c_str());
#endif
	path = C4Config::Active().General.UserDataPath;
	if (!path.empty() && path.back() == DirectorySeparator) path.pop_back();
	strLocation = FormatString("%s %s", C4ENGINECAPTION, LoadResStr("IDS_TEXT_USERPATH"));
	AddLocation(strLocation.c_str(), path.c_str());
	path = C4Config::Active().General.SystemDataPath;
	if (!path.empty() && path.back() == DirectorySeparator) path.pop_back();
	strLocation = FormatString("%s %s", C4ENGINECAPTION, LoadResStr("IDS_TEXT_PROGRAMDIRECTORY"));
	AddCheckedLocation(strLocation.c_str(), path.c_str());
#ifdef _WIN32
	wchar_t wpath[MAX_PATH+1];
	if (SHGetSpecialFolderPathW(nullptr, wpath, CSIDL_PERSONAL, false)) AddCheckedLocation(LoadResStr("IDS_TEXT_MYDOCUMENTS"), WStrToString(wpath).c_str());
	if (SHGetSpecialFolderPathW(nullptr, wpath, CSIDL_MYPICTURES, false)) AddCheckedLocation(LoadResStr("IDS_TEXT_MYPICTURES"), WStrToString(wpath).c_str());
	if (SHGetSpecialFolderPathW(nullptr, wpath, CSIDL_DESKTOPDIRECTORY, false)) AddCheckedLocation(LoadResStr("IDS_TEXT_DESKTOP"), WStrToString(wpath).c_str());
#endif
#ifdef __APPLE__
	AddCheckedLocation(LoadResStr("IDS_TEXT_HOME"), getenv("HOME"));
#else
	AddCheckedLocation(LoadResStr("IDS_TEXT_HOMEFOLDER"), getenv("HOME"));
#endif
#ifndef _WIN32
	path = FormatString("%s%c%s", getenv("HOME"), (char)DirectorySeparator, (const char *)"Desktop");
	AddCheckedLocation(LoadResStr("IDS_TEXT_DESKTOP"), path.c_str());
#endif
	// build dialog
	InitElements();
	// select last location
	SetCurrentLocation(C4Config::Active().Startup.LastPortraitFolderIdx, false);
}

void C4PortraitSelDlg::OnClosed(bool fOK)
{
	// remember location
	C4Config::Active().Startup.LastPortraitFolderIdx = GetCurrentLocationIndex();
	// inherited
	C4FileSelDlg::OnClosed(fOK);
}

C4FileSelDlg::ListItem *C4PortraitSelDlg::CreateListItem(const char *szFilename)
{
	// use own list item type
	return new ListItem(szFilename);
}

void C4PortraitSelDlg::SortFiles(std::vector<std::string> &files)
{
	std::vector<std::pair<int, std::string>> dated_files;
	for (std::string &file : files)
	{
		const int time = FileTime(file.c_str());
		dated_files.emplace_back(time, std::move(file));
	}
	std::stable_sort(dated_files.begin(), dated_files.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
	std::transform(dated_files.begin(), dated_files.end(), files.begin(), [](auto &file) { return std::move(file.second); });
}

void C4PortraitSelDlg::OnIdle()
{
	// Load one of the visible images at a time
	for (C4GUI::Element *element = pFileListBox->GetFirst(); element; element = element->GetNext())
	{
		ListItem *item = static_cast<ListItem *>(element);
		if (!item->IsWanted()) continue;
		item->Load();
		return;
	}
}

bool C4PortraitSelDlg::SelectPortrait(C4GUI::Screen *pOnScreen, std::string *pSelection)
{
	// let the user select a portrait by showing a modal selection dialog
	auto pDlg = std::make_unique<C4PortraitSelDlg>(nullptr);
	bool fResult;
	if ((fResult = pOnScreen->ShowModalDlg(pDlg.get(), false)))
	{
		*pSelection = pDlg->GetSelection(nullptr, false);

	}
	return fResult;
}
