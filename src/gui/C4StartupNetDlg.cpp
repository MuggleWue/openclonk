/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2006-2009, RedWolf Design GmbH, http://www.clonk.de/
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
// Startup screen for non-parameterized engine start: Network game selection dialog

#include "C4Include.h"
#include "config/C4Config.h"
#include "game/C4Game.h"
#include "c4group/C4Language.h"
#include "gui/C4StartupNetDlg.h"

#include "game/C4Application.h"
#include "graphics/C4Draw.h"
#include "graphics/C4GraphicsResource.h"
#include "gui/C4ChatDlg.h"
#include "gui/C4StartupScenSelDlg.h"
#include "gui/C4UpdateDlg.h"
#include "network/C4Network2Reference.h"

// Browsers can neither search in the local network nor host games in it
#ifdef OC_PLATFORM_WEB
static constexpr bool HasLocalNetwork = false;
#else
static constexpr bool HasLocalNetwork = true;
#endif

// ----------- C4StartupNetListEntry -----------------------------------------------------------------------

C4StartupNetListEntry::C4StartupNetListEntry(C4GUI::ListBox *pForListBox, C4GUI::Element *pInsertBefore, C4StartupNetDlg *pNetDlg)
		: pNetDlg(pNetDlg), pList(pForListBox), fError(false), eQueryType(NRQT_Unknown), iTimeout(0), iInfoIconCount(0), iSortOrder(0), fIsSmall(false), fIsCollapsed(false), fIsEnabled(true), fIsImportant(false)
{
	// calc height
	int32_t iLineHgt = C4Application::Instance().GraphicsResource.TextFont.GetLineHeight(), iHeight = iLineHgt * 2 + 4;
	// add icons - normal icons use small size, only animated netgetref uses full size
	rctIconLarge.Set(0, 0, iHeight, iHeight);
	int32_t iSmallIcon = iHeight * 2 / 3; rctIconSmall.Set((iHeight - iSmallIcon)/2, (iHeight - iSmallIcon)/2, iSmallIcon, iSmallIcon);
	pIcon = new C4StartupScenarioIcon(rctIconSmall, C4GUI::Ico_Host);
	AddElement(pIcon);
	SetBounds(pIcon->GetBounds());
	// add to listbox (will get resized horizontally and moved)
	pForListBox->InsertElement(this, pInsertBefore);
	// add status icons and text labels now that width is known
	CStdFont *pUseFont = &(C4Application::Instance().GraphicsResource.TextFont);
	int32_t iIconSize = pUseFont->GetLineHeight();
	C4Rect rcIconRect = GetContainedClientRect();
	int32_t iThisWdt = rcIconRect.Wdt;
	rcIconRect.x = iThisWdt - iIconSize * (iInfoIconCount + 1);
	rcIconRect.Wdt = rcIconRect.Hgt = iIconSize;
	for (auto & pInfoIcon : pInfoIcons)
	{
		AddElement(pInfoIcon = new C4GUI::Icon(rcIconRect, C4GUI::Ico_None));
		rcIconRect.x -= rcIconRect.Wdt;
	}
	C4Rect rcLabelBounds;
	rcLabelBounds.x = iHeight+3;
	rcLabelBounds.Hgt = iLineHgt;
	for (int i=0; i<InfoLabelCount; ++i)
	{
		C4GUI::Label *pLbl;
		rcLabelBounds.y = 1+i*(iLineHgt+2);
		rcLabelBounds.Wdt = iThisWdt - rcLabelBounds.x - 1;
		if (!i) rcLabelBounds.Wdt -= iLineHgt; // leave space for topright extra icon
		AddElement(pLbl = pInfoLbl[i] = new C4GUI::Label("", rcLabelBounds, ALeft, C4GUI_CaptionFontClr));
		// label will have collapsed due to no text: Repair it
		pLbl->SetAutosize(false);
		pLbl->SetBounds(rcLabelBounds);
	}
	// update small state, which will resize this to a small entry
	UpdateSmallState();
	// Set*-function will fill icon and text and calculate actual size
}

C4StartupNetListEntry::~C4StartupNetListEntry()
{
	ClearRef();
}

void C4StartupNetListEntry::DrawElement(C4TargetFacet &cgo)
{
	typedef C4GUI::Window ParentClass;
	// background if important and not selected
	if (fIsImportant && !IsSelectedChild(this))
	{
		int32_t x1 = cgo.X+cgo.TargetX+rcBounds.x;
		int32_t y1 = cgo.Y+cgo.TargetY+rcBounds.y;
		C4Application::Instance().pDraw->DrawBoxDw(cgo.Surface, x1,y1, x1+rcBounds.Wdt, y1+rcBounds.Hgt, C4GUI_ImportantBGColor);
	}
	// inherited
	ParentClass::DrawElement(cgo);
}

void C4StartupNetListEntry::ClearRef()
{
	// del old ref data
	if (pRefClient)
	{
		C4InteractiveThread &Thread = C4Application::Instance().InteractiveThread;
		Thread.RemoveProc(pRefClient.get());
		pRefClient.reset();
	}
	pRef.reset();
	eQueryType = NRQT_Unknown;
	iTimeout = iRequestTimeout = 0;
	fError = false;
	sError.clear();
	int32_t i;
	for (i=0; i<InfoLabelCount; ++i) sInfoText[i].clear();
	InvalidateStatusIcons();
	sRefClientAddress.clear();
	fIsEnabled = true;
	fIsImportant = false;
	fIsLocal = false;
	tReference = 0;
}

void C4StartupNetListEntry::Expire()
{
	fExpired = true;
	iTimeout = 1;
	SetVisibility(false);
}

void C4StartupNetListEntry::SetLocalNetworkState(bool fConnected, int32_t iGames, int32_t iPlayers)
{
	const C4GUI::Icons eIcon = !fConnected ? C4GUI::Ico_Disconnect : iGames ? C4GUI::Ico_Ex_InternetOn : C4GUI::Ico_NetWait;
	std::string text = !fConnected ? LoadResStr("IDS_NET_LOCALNET_NONE") :
		iGames ? FormatString(LoadResStr("IDS_NET_INFOGAMES"), (int) iGames, (int) iPlayers) :
		LoadResStr("IDS_NET_LOCALNET_SEARCH");
	if (eQueryType == NRQT_LocalNetwork && text == sInfoText[1]) return;
	eQueryType = NRQT_LocalNetwork;
	iSortOrder = SO_LocalNetwork;
	pIcon->SetIcon(eIcon);
	pIcon->SetBounds(eIcon == C4GUI::Ico_NetWait ? rctIconLarge : rctIconSmall);
	sInfoText[0] = GetQueryTypeName(eQueryType);
	sInfoText[1] = text;
	UpdateSmallState(); UpdateText();
}

bool C4StartupNetListEntry::IsRecentLocalGame(const C4NetIO::addr_t &addr) const
{
	if (!IsLocalGame() || time(nullptr) >= tReference + C4NetGameDiscoveryInterval - 1) return false;
	// (the addresses in the reference have no scope)
	C4NetIO::HostAddress host = addr.GetHost();
	host.SetScopeId(0);
	for (int i = 0; i < pRef->getAddrCnt(); i++)
		if (pRef->getAddr(i).getAddr().GetHost() == host)
			return true;
	return false;
}

const char *C4StartupNetListEntry::GetQueryTypeName(QueryType eQueryType)
{
	switch (eQueryType)
	{
	case NRQT_LocalNetwork:
	case NRQT_GameDiscovery: return LoadResStr("IDS_NET_QUERY_LOCALNET");
	case NRQT_Masterserver:  return LoadResStr("IDS_NET_QUERY_MASTERSRV");
	case NRQT_DirectJoin:    return LoadResStr("IDS_NET_QUERY_DIRECTJOIN");
	default: return "";
	};
}

void C4StartupNetListEntry::SetRefQuery(const char *szAddress, enum QueryType eQueryType)
{
	// safety: clear previous
	ClearRef();
	// setup layout
	pIcon->SetIcon(C4GUI::Ico_NetWait);
	pIcon->SetBounds(rctIconLarge);
	// init a new ref client to query
	sRefClientAddress = szAddress ? szAddress : "";
	this->eQueryType = eQueryType;
	pRefClient = std::make_unique<C4Network2RefClient>();
	if (!pRefClient->Init() || !pRefClient->SetServer(szAddress))
	{
		// should not happen
		sInfoText[0].clear();
		SetError(pRefClient->GetError(), TT_RefReqWait);
		return;
	}
	// set info
	sInfoText[0] = FormatString(LoadResStr("IDS_NET_CLIENTONNET"), GetQueryTypeName(eQueryType), pRefClient->getServerName());
	sInfoText[1] = LoadResStr("IDS_NET_INFOQUERY");
	UpdateSmallState(); UpdateText();
	pRefClient->SetNotify(&C4Application::Instance().InteractiveThread);
	// masterserver: always on top
	if (eQueryType == NRQT_Masterserver)
		iSortOrder = SO_Masterserver;
	// local network: the entry for the search tells enough; show only games
	if (eQueryType == NRQT_GameDiscovery)
		SetVisibility(false);
	// register proc
	C4InteractiveThread &Thread = C4Application::Instance().InteractiveThread;
	Thread.AddProc(pRefClient.get());
	// start querying!
	QueryReferences();
}

bool C4StartupNetListEntry::QueryReferences()
{
	// begin querying
	if (!pRefClient->QueryReferences())
	{
		SetError(pRefClient->GetError(), TT_RefReqWait);
		return false;
	}
	// set up timeout
	iRequestTimeout = time(nullptr) + C4NetRefRequestTimeout;
	return true;
}

bool C4StartupNetListEntry::Execute()
{
	// update entries
	// if the return value is false, this entry will be deleted
	// timer running?
	if (iTimeout) if (time(nullptr) >= iTimeout)
		{
			// timeout!
			// for internet servers, this means refresh needed - search anew!
			if (pRefClient && eQueryType == NRQT_Masterserver)
			{
				fError = false;
				sError.clear();
				pIcon->SetIcon(C4GUI::Ico_NetWait);
				pIcon->SetBounds(rctIconLarge);
				sInfoText[1] = LoadResStr("IDS_NET_INFOQUERY");
				iTimeout = 0;
				QueryReferences();
				// always keep item even if query failed
				return true;
			}
			// any other item is just removed - return value marks this
			return false;
		}
	// a host in the local network that cannot be asked is none (or is found by another address)
	if (fError && eQueryType == NRQT_GameDiscovery) return false;
	// failed without a timer. Nothing to be done about it.
	if (fError) return true;
	// updates need to be done for references being retrieved only
	if (!pRefClient) return true;
	// check if it has arrived
	if (pRefClient->isBusy())
		// still requesting - but do not wait forever
		if (time(nullptr) >= iRequestTimeout)
		{
			SetError(LoadResStr("IDS_NET_ERR_REFREQTIMEOUT"), TT_RefReqWait);
			pRefClient->Cancel("Timeout");
		}
	return true;
}

bool C4StartupNetListEntry::OnReference()
{
	// wrong type / still busy?
	if (!pRefClient || pRefClient->isBusy())
		return true;
	// successful?
	if (!pRefClient->isSuccess())
	{
		if (eQueryType == NRQT_GameDiscovery) return false;
		// couldn't get references
		SetError(pRefClient->GetError(), TT_RefReqWait);
		return true;
	}
	// Ref getting done!
	pIcon->SetIcon(C4GUI::Ico_Ex_InternetOn);
	pIcon->SetBounds(rctIconSmall);
	// Get reference information from client
	std::vector<std::unique_ptr<C4Network2Reference>> NewRefs;
	if (!pRefClient->GetReferences(NewRefs))
	{
		if (eQueryType == NRQT_GameDiscovery) return false;
		// References could be retrieved but not read
		SetError(LoadResStr("IDS_NET_ERR_REFINVALID"), TT_RefReqWait);
		return true;
	}
	int32_t iNewRefCount = NewRefs.size();
	if (!iNewRefCount)
	{
		// References retrieved but no game open: Inform user
		sInfoText[1] = LoadResStr("IDS_NET_INFONOGAME");
		UpdateText();
	}
	else
	{
		// Grab references, count players
		int iPlayerCount = 0;
		for (int i = 0; i < iNewRefCount; i++)
		{
			// the list entry now owns the reference and keeps it alive
			C4Network2Reference *pNewRef = NewRefs[i].get();
			iPlayerCount += pNewRef->Parameters.PlayerInfos.GetActivePlayerCount(false);
			AddReference(std::move(NewRefs[i]), eQueryType == NRQT_GameDiscovery);
		}
		// Count player
		sInfoText[1] = FormatString(LoadResStr("IDS_NET_INFOGAMES"), (int) iNewRefCount, iPlayerCount);
		UpdateText();
	}
	// special masterserver handling
	if (eQueryType == NRQT_Masterserver)
	{
		// masterserver: schedule next query
		sInfoText[1] = FormatString(LoadResStr("IDS_NET_INFOGAMES"), (int) iNewRefCount);
		SetTimeout(TT_Masterserver);
		return true;
	}
	// non-masterserver
	if (iNewRefCount || eQueryType == NRQT_GameDiscovery)
	{
		// this item has been "converted" into the references - remove without further feedback
		return false;
	}
	else
	{
		// no ref found on custom adress: Schedule re-check
		SetTimeout(TT_RefReqWait);
	}
	return true;
}

C4GUI::Element* C4StartupNetListEntry::GetNextLower(C4GUI::ListBox *pList, int32_t sortOrder)
{
	// search list for the next element of a lower sort order
	for (C4GUI::Element *pElem = pList->GetFirst(); pElem; pElem = pElem->GetNext())
	{
		C4StartupNetListEntry *pEntry = static_cast<C4StartupNetListEntry *>(pElem);
		if (pEntry->iSortOrder < sortOrder)
			return pElem;
	}
	// none found: insert at end
	return nullptr;
}


void C4StartupNetListEntry::UpdateCollapsed(bool fToCollapseValue)
{
	// if collapsed state changed, update the text
	if (fIsCollapsed == fToCollapseValue) return;
	fIsCollapsed = fToCollapseValue;
	UpdateSmallState();
}

void C4StartupNetListEntry::UpdateSmallState()
{
	// small view: Always collapsed if there is no extended text
	bool fNewIsSmall = sInfoText[2].empty() || fIsCollapsed;
	if (fNewIsSmall == fIsSmall) return;
	fIsSmall = fNewIsSmall;
	for (int i=2; i<InfoLabelCount; ++i) pInfoLbl[i]->SetVisibility(!fIsSmall);
	UpdateEntrySize();
}

void C4StartupNetListEntry::UpdateEntrySize()
{
	if(fVisible) {
		// restack all labels by their size
		int32_t iLblCnt = (fIsSmall ? 2 : InfoLabelCount), iY=1;
		// a small entry is as high as its icon, with the text in the middle
		if (fIsSmall) iY = std::max(1, (rctIconLarge.Hgt - pInfoLbl[0]->GetBounds().Hgt - pInfoLbl[1]->GetBounds().Hgt - 2) / 2);
		for (int i=0; i<iLblCnt; ++i)
		{
			C4Rect rcBounds = pInfoLbl[i]->GetBounds();
			rcBounds.y = iY;
				iY += rcBounds.Hgt + 2;
		pInfoLbl[i]->SetBounds(rcBounds);
		}
		// resize this control
		GetBounds().Hgt = std::max(iY-1, rctIconLarge.Hgt);
	} else GetBounds().Hgt = 0;
	UpdateSize();
}

void C4StartupNetListEntry::UpdateText()
{
	bool fRestackElements=false;
	CStdFont *pUseFont = &(C4Application::Instance().GraphicsResource.TextFont);
	// adjust icons
	int32_t sx=iInfoIconCount*pUseFont->GetLineHeight();
	int32_t i;
	for (i=iInfoIconCount; i<MaxInfoIconCount; ++i)
	{
		pInfoIcons[i]->SetIcon(C4GUI::Ico_None);
		pInfoIcons[i]->SetToolTip(nullptr);
	}
	// text to labels
	for (i=0; i<InfoLabelCount; ++i)
	{
		int iAvailableWdt = GetClientRect().Wdt - pInfoLbl[i]->GetBounds().x - 1;
		if (!i) iAvailableWdt -= sx;
		std::string BrokenText = std::get<0>(pUseFont->BreakMessage(sInfoText[i].c_str(), iAvailableWdt, true));
		int32_t iHgt, iWdt;
		if (pUseFont->GetTextExtent(BrokenText.c_str(), iWdt, iHgt, true))
		{
			if ((pInfoLbl[i]->GetBounds().Hgt != iHgt) || (pInfoLbl[i]->GetBounds().Wdt != iAvailableWdt))
			{
				C4Rect rcBounds = pInfoLbl[i]->GetBounds();
				rcBounds.Wdt = iAvailableWdt;
				rcBounds.Hgt = iHgt;
				pInfoLbl[i]->SetBounds(rcBounds);
				fRestackElements = true;
			}
		}
		pInfoLbl[i]->SetText(BrokenText.c_str());
		pInfoLbl[i]->SetColor(fIsEnabled ? C4GUI_MessageFontClr : C4GUI_InactMessageFontClr);
	}
	if (fRestackElements) UpdateEntrySize();
}

void C4StartupNetListEntry::SetVisibility(bool fToValue) {
	bool fChange = fToValue != fVisible;
	C4GUI::Window::SetVisibility(fToValue);
	if(fChange) UpdateEntrySize();
}

void C4StartupNetListEntry::AddStatusIcon(C4GUI::Icons eIcon, const char *szToolTip)
{
	// safety
	if (iInfoIconCount==MaxInfoIconCount) return;
	// set icon to the left of the existing icons to the desired data
	pInfoIcons[iInfoIconCount]->SetIcon(eIcon);
	pInfoIcons[iInfoIconCount]->SetToolTip(szToolTip);
	++iInfoIconCount;
}

void C4StartupNetListEntry::SetReference(std::unique_ptr<C4Network2Reference> pNewRef, bool fLocal)
{
	// safety: clear previous
	ClearRef();
	// set info
	pRef = std::move(pNewRef);
	fIsLocal = fLocal;
	tReference = time(nullptr);
	int32_t iIcon = pRef->getIcon();
	if (!Inside<int32_t>(iIcon, 0, C4StartupScenSel_IconCount-1)) iIcon = C4StartupScenSel_DefaultIcon_Scenario;
	pIcon->SetScenario(C4Startup::Get()->Graphics.fctScenSelIcons.GetPhase(iIcon), iIcon);
	pIcon->SetBounds(rctIconSmall);
	int32_t iPlrCnt = pRef->isEditor() ? pRef->Parameters.PlayerInfos.GetActivePlayerCount(false) : pRef->Parameters.Clients.getClientCnt();
	C4Client *pHost = pRef->Parameters.Clients.getHost();
	sInfoText[0] = FormatString(LoadResStr("IDS_NET_REFONCLIENT"), pRef->getTitle(), pHost ? pHost->getName() : "unknown");
	if (pRef->isEditor())
	{
		sInfoText[1] = FormatString(LoadResStr("IDS_NET_INFOEDITOR"),
			(int)iPlrCnt,
			pRef->getGameStatus().getDescription());
	}
	else
	{
		sInfoText[1] = FormatString(LoadResStr("IDS_NET_INFOPLRSGOALDESC"),
			(int)iPlrCnt,
			(int)pRef->Parameters.MaxPlayers,
			pRef->getGameGoalString().c_str(),
			pRef->getGameStatus().getDescription());
	}
	if (pRef->getTime() > 0)
	{
		std::string strDuration = FormatString("%02d:%02d:%02d", pRef->getTime()/3600, (pRef->getTime() % 3600) / 60, pRef->getTime() % 60);
		sInfoText[1] += " - "; sInfoText[1] += strDuration;
	}
	sInfoText[2] = FormatString(LoadResStr("IDS_DESC_VERSION"), pRef->getReleaseText().c_str());
	sInfoText[3] = FormatString("%s: %s", LoadResStr("IDS_CTL_COMMENT"), pRef->getComment());
	std::string sAddress;
	for (int i=0; i<pRef->getAddrCnt(); ++i)
	{
		if (i) sAddress += ", ";
		sAddress += pRef->getAddr(i).toString();
	}
	// editor reference
	if (pRef->isEditor())
		AddStatusIcon(C4GUI::Ico_Editor, LoadResStr("IDS_CNS_CONSOLE"));
	// password
	if (pRef->isPasswordNeeded())
		AddStatusIcon(C4GUI::Ico_Ex_LockedFrontal, LoadResStr("IDS_NET_INFOPASSWORD"));
	// league
	if (pRef->Parameters.isLeague())
		AddStatusIcon(C4GUI::Ico_Ex_League, pRef->Parameters.getLeague());
	// lobby active
	if (pRef->getGameStatus().isLobbyActive())
		AddStatusIcon(C4GUI::Ico_Lobby, LoadResStr("IDS_DESC_EXPECTING"));
	// game running
	if (pRef->getGameStatus().isPastLobby())
		AddStatusIcon(C4GUI::Ico_GameRunning, LoadResStr("IDS_NET_INFOINPROGR"));
	// runtime join
	if (pRef->isJoinAllowed() && pRef->getGameStatus().isPastLobby()) // A little workaround to determine RuntimeJoin...
		AddStatusIcon(C4GUI::Ico_RuntimeJoin, LoadResStr("IDS_NET_RUNTIMEJOINFREE"));
	// official server
	if (pRef->isOfficialServer() && !C4Config::Active().Network.UseAlternateServer) // Offical server icon is only displayed if references are obtained from official league server
	{
		fIsImportant = true;
		AddStatusIcon(C4GUI::Ico_OfficialServer, LoadResStr("IDS_NET_OFFICIALSERVER"));
	}
	// list participating player/client names
	if (pRef->isEditor())
	{
		sInfoText[4] = FormatString("%s%s", LoadResStr("IDS_DESC_CLIENTS"), iPlrCnt ? pRef->Parameters.Clients.GetAllClientNames().c_str() : LoadResStr("IDS_CTL_NONE"));
	}
	else
	{
		sInfoText[4] = FormatString("%s: %s", LoadResStr("IDS_CTL_PLAYER"), iPlrCnt ? pRef->Parameters.PlayerInfos.GetActivePlayerNames(false).c_str() : LoadResStr("IDS_CTL_NONE"));
	}
	// disabled if join is not possible for some reason
	if (!pRef->isJoinAllowed() || !pRef->isSameRelease())
	{
		fIsEnabled = false;
	}
	// another release: say so where it is always visible
	if (!pRef->isSameRelease())
	{
		sInfoText[1] = FormatString(LoadResStr("IDS_NET_INFOOTHERVERSION"), pRef->getReleaseText().c_str(), C4RELEASE);
	}
	// store sort order
	iSortOrder = pRef->getSortOrder() + (fIsLocal ? SO_LocalGames : 0);
	// all references expire after a while
	SetTimeout(TT_Reference);
	UpdateSmallState(); UpdateText();
}

void C4StartupNetListEntry::SetError(const char *szErrorText, TimeoutType eTimeout)
{
	// set error message
	if (szErrorText && *szErrorText)
		C4Application::Instance().Network.NetLog.NoteOnce("List of games: " + (sRefClientAddress.empty() ? "" : sRefClientAddress + ": ") + szErrorText);
	fError = true;
	sInfoText[1] = szErrorText ? szErrorText : "";
	for (int i=2; i<InfoLabelCount; ++i) sInfoText[i].clear();
	InvalidateStatusIcons();
	UpdateSmallState(); UpdateText();
	pIcon->SetIcon(C4GUI::Ico_Disconnect);
	pIcon->SetBounds(rctIconSmall);
	SetTimeout(eTimeout);
}

void C4StartupNetListEntry::SetTimeout(TimeoutType eTimeout)
{
	int iTime = 0;
	switch (eTimeout)
	{
	case TT_RefReqWait: iTime = (eQueryType == NRQT_Masterserver) ? C4NetMasterServerQueryInterval : C4NetErrorRefTimeout; break;
	case TT_Reference: iTime = fIsLocal ? C4NetLocalReferenceTimeout : C4NetReferenceTimeout; break;
	case TT_Masterserver: iTime = C4NetMasterServerQueryInterval; break;
	};
	if (!iTime) return;
	iTimeout = time(nullptr) + iTime;
}

C4StartupNetListEntry *C4StartupNetListEntry::AddReference(std::unique_ptr<C4Network2Reference> pAddRef, bool fLocal)
{
	bool fSelect = false;
	// check list whether the same reference has been added already
	for (C4GUI::Element *pElem = pList->GetFirst(); pElem; pElem = pElem->GetNext())
	{
		C4StartupNetListEntry *pEntry = static_cast<C4StartupNetListEntry *>(pElem);
		// match to existing reference entry:
		// * same host (checking for same name and nick)
		// * at least one match in address and port
		// * the incoming reference is newer than (or same as) the current one
		if ( pEntry->IsSameHost(pAddRef.get())
		     && pEntry->IsSameAddress(pAddRef.get())
		     && (pEntry->GetReference()->getStartTime() <= pAddRef->getStartTime()) )
		{
			// A game found both in the local network and on the internet is
			// listed as local game: that is the shorter way.
			if (pEntry->IsLocalGame() && !fLocal)
				return pEntry;
			if (fLocal && !pEntry->IsLocalGame())
			{
				// replace the entry, because it is in the wrong group
				fSelect = (pList->GetSelectedItem() == pEntry);
				pEntry->Expire();
				continue;
			}
			// update existing entry
			pEntry->SetReference(std::move(pAddRef), fLocal);
			return pEntry;
		}
	}
	// no update - just add
	C4StartupNetListEntry *pNewRefEntry = new C4StartupNetListEntry(pList, GetNextLower(pList, pAddRef->getSortOrder() + (fLocal ? SO_LocalGames : 0)), pNetDlg);
	pNewRefEntry->SetReference(std::move(pAddRef), fLocal);
	if (fSelect) pList->SelectEntry(pNewRefEntry, false);
	pNetDlg->OnReferenceEntryAdd(pNewRefEntry);
	return pNewRefEntry;
}

bool C4StartupNetListEntry::IsSameHost(const C4Network2Reference *pRef2)
{
	// not if ref has not been retrieved yet
	if (!pRef || fExpired) return false;
	C4Client *pHost1 = pRef->Parameters.Clients.getHost();
	C4Client *pHost2 = pRef2->Parameters.Clients.getHost();
	if (!pHost1 || !pHost2) return false;
	// check
	return SEqual(pHost1->getCUID(), pHost2->getCUID()) && SEqual(pHost1->getName(), pHost2->getName());
}

bool C4StartupNetListEntry::IsSameAddress(const C4Network2Reference *pRef2)
{
	// not if ref has not been retrieved yet
	if (!pRef) return false;
	// check all of our addresses
	for (int i = 0; i < pRef->getAddrCnt(); i++)
		// against all of the other ref's addresses
		for (int j = 0; j < pRef2->getAddrCnt(); j++)
			// at least one match!
			if (pRef->getAddr(i) == pRef2->getAddr(j))
				return true;
	// no match
	return false;
}

bool C4StartupNetListEntry::IsSameRefQueryAddress(const char *szJoinaddress)
{
	// only unretrieved references
	if (!pRefClient) return false;
	// if request failed, create a duplicate anyway in case the game is opened now
	// except masterservers, which would re-search some time later anyway
	if (fError && eQueryType != NRQT_Masterserver) return false;
	// check equality of address
	// do it the simple way for now
	return szJoinaddress && EqualsNoCase(sRefClientAddress, szJoinaddress);
}

bool C4StartupNetListEntry::KeywordMatch(const char *szMatch)
{
	// only finished references
	if (!pRef) return false;
	if(SSearchNoCase(pRef->getTitle(),szMatch)) return true;
	C4Client *pHost = pRef->Parameters.Clients.getHost();
	if(pHost && SSearchNoCase(pHost->getName(),szMatch)) return true;
	if(SSearchNoCase(pRef->getComment(),szMatch)) return true;
	return false;
}

const char *C4StartupNetListEntry::GetJoinAddress()
{
	// only unresolved references
	if (!pRefClient) return nullptr;
	// not masterservers (cannot join directly on clonk.de)
	if (eQueryType == NRQT_Masterserver) return nullptr;
	// return join address
	return pRefClient->getServerName();
}

std::shared_ptr<C4Network2Reference> C4StartupNetListEntry::GrabReference()
{
	return pRef;
}




// ----------- C4StartupNetDlg ---------------------------------------------------------------------------------

C4StartupNetDlg::C4StartupNetDlg() : C4StartupDlg(LoadResStr("IDS_DLG_NETSTART"))
{
	// ctor
	// key bindings
	C4CustomKey::CodeList keys;
	keys.emplace_back(K_BACK); keys.emplace_back(K_LEFT);
	pKeyBack = std::make_unique<C4KeyBinding>(keys, "StartupNetBack", KEYSCOPE_Gui,
	                            new C4GUI::DlgKeyCB<C4StartupNetDlg>(*this, &C4StartupNetDlg::KeyBack), C4CustomKey::PRIO_Dlg);
	pKeyRefresh = std::make_unique<C4KeyBinding>(C4KeyCodeEx(K_F5), "StartupNetReload", KEYSCOPE_Gui,
	                               new C4GUI::DlgKeyCB<C4StartupNetDlg>(*this, &C4StartupNetDlg::KeyRefresh), C4CustomKey::PRIO_CtrlOverride);

	// screen calculations
	UpdateSize();
	const C4Rect rcClient = GetClientRect();
	const bool fCompact = C4GUI::MenuDesign::IsCompact();
	const bool fCompactLandscape = fCompact && rcClient.Wdt > rcClient.Hgt;
	int32_t iIconSize = fCompact ? 48 : C4GUI_IconExWdt;
	int32_t iButtonWidth,iCaptionFontHgt;
	int32_t iButtonHeight = C4GUI::MenuDesign::TouchTargetHeight();
	int32_t iButtonIndent = fCompact ? 0 : GetBounds().Wdt/40;
	C4Application::Instance().GraphicsResource.CaptionFont.GetTextExtent("<< BACK", iButtonWidth, iCaptionFontHgt, true);
	iButtonWidth *= 3;
	C4GUI::ComponentAligner caMain(rcClient, 0,0, true);
	const int32_t iCompactButtonAreaH = fCompactLandscape ? iButtonHeight+12 : 2*iButtonHeight+8;
	C4GUI::ComponentAligner caButtonArea(caMain.GetFromBottom(fCompact ? iCompactButtonAreaH : caMain.GetHeight()/7),0,0);
	C4Rect rcBottomArea;
	const int32_t iBottomButtons = HasLocalNetwork ? 4 : 3;
	if (fCompact)
	{
		rcBottomArea = caButtonArea.GetAll();
		iButtonWidth = (rcBottomArea.Wdt-8)/2;
	}
	else
	{
		int32_t iButtonAreaWdt = caButtonArea.GetWidth()*7/8;
		iButtonWidth = std::min<int32_t>(iButtonWidth, (iButtonAreaWdt - 2 * iBottomButtons * iButtonIndent)/iBottomButtons);
		iButtonIndent = (iButtonAreaWdt - iBottomButtons * iButtonWidth) / (2 * iBottomButtons);
	}
	C4GUI::ComponentAligner caButtons(fCompact ? rcBottomArea : caButtonArea.GetCentered(caButtonArea.GetWidth()*7/8, iButtonHeight),iButtonIndent,0);
	C4Rect rcLeftArea, rcConfigArea;
	int32_t iSideSize = 0;
	int32_t iToolWdt = iIconSize;
	if (fCompactLandscape)
	{
		// next to the title
		const int32_t iTools = C4ChatDlg::IsChatEnabled() ? 4 : 2;
		const int32_t iTitleHgt = GetMarginTop()-SafeInsets.Top;
		iIconSize = iTitleHgt-8;
		iToolWdt = std::min<int32_t>(116, (rcClient.Wdt-260)/iTools-8);
		const int32_t iConfigW = 2*(iToolWdt+8);
		rcConfigArea = C4Rect(rcClient.Wdt-iConfigW, 4-iTitleHgt, iConfigW, iIconSize);
		rcLeftArea = C4Rect(rcClient.Wdt-iTools*(iToolWdt+8), rcConfigArea.y, iTools*(iToolWdt+8)-iConfigW, iIconSize);
	}
	else if (fCompact)
	{
		C4GUI::ComponentAligner caToolbar(caMain.GetFromTop(56), 0, 0, true);
		C4Rect rcToolbar = caToolbar.GetAll();
		const int32_t iLeftW = rcToolbar.Wdt/2;
		iToolWdt = std::clamp<int32_t>(iLeftW/2-8, iIconSize, 116);
		rcLeftArea = C4Rect(rcToolbar.x, rcToolbar.y, iLeftW, rcToolbar.Hgt);
		rcConfigArea = C4Rect(rcToolbar.x+iLeftW, rcToolbar.y, rcToolbar.Wdt-iLeftW, rcToolbar.Hgt);
	}
	else
	{
		iSideSize = std::max<int32_t>(GetBounds().Wdt/6, iIconSize);
		rcLeftArea = caMain.GetFromLeft(iSideSize);
		rcConfigArea = caMain.GetFromRight(iSideSize);
	}
	C4GUI::ComponentAligner caLeftBtnArea(rcLeftArea, fCompact ? 4 : std::min<int32_t>(caMain.GetWidth()/20, (iSideSize-C4GUI_IconExWdt)/2), fCompact ? 0 : caMain.GetHeight()/40);
	C4GUI::ComponentAligner caConfigArea(rcConfigArea, fCompact ? 4 : std::min<int32_t>(caMain.GetWidth()/20, (iSideSize-C4GUI_IconExWdt)/2), fCompact ? 0 : caMain.GetHeight()/40);
	auto leftButtonRect = [&]() -> C4Rect &
	{
		return fCompact ? caLeftBtnArea.GetFromLeft(iToolWdt, iIconSize) : caLeftBtnArea.GetFromTop(iIconSize, iIconSize);
	};
	auto configButtonRect = [&]() -> C4Rect &
	{
		return fCompact ? caConfigArea.GetFromLeft(iToolWdt, iIconSize) : caConfigArea.GetFromTop(iIconSize, iIconSize);
	};
	// Compact buttons are symbols only if there is no room for the caption next to the symbol.
	const bool fToolCaptions = !fCompact || iToolWdt >= 2*iIconSize;
	C4Rect rcBottomNext;
	int32_t iBottomButtonIndex = 0;
	auto bottomButtonRect = [&]() -> C4Rect &
	{
		if (!fCompact) return caButtons.GetFromLeft(iButtonWidth);
		const int32_t iIndex = iBottomButtonIndex++;
		const int32_t iColumns = fCompactLandscape ? iBottomButtons : 2;
		const int32_t iRow = iIndex/iColumns;
		const int32_t iCol = iIndex%iColumns;
		const int32_t iCellW = (rcBottomArea.Wdt-(iColumns-1)*8)/iColumns;
		const int32_t iGridH = fCompactLandscape ? iButtonHeight : 2*iButtonHeight+8;
		rcBottomNext = C4Rect(rcBottomArea.x+iCol*(iCellW+8), rcBottomArea.y+(rcBottomArea.Hgt-iGridH)/2+iRow*(iButtonHeight+8), iCellW, iButtonHeight);
		return rcBottomNext;
	};

	// left button area: Switch between chat and game list
	if (C4ChatDlg::IsChatEnabled())
	{
		btnGameList = new C4GUI::CallbackButton<C4StartupNetDlg, C4GUI::IconButton>(C4GUI::Ico_Ex_GameList, leftButtonRect(), '\0', &C4StartupNetDlg::OnBtnGameList);
		btnGameList->SetToolTip(LoadResStr("IDS_DESC_SHOWSAVAILABLENETWORKGAME"));
		if (fToolCaptions) btnGameList->SetText(LoadResStr("IDS_BTN_GAMES"));
		AddElement(btnGameList);
		btnChat = new C4GUI::CallbackButton<C4StartupNetDlg, C4GUI::IconButton>(C4GUI::Ico_Ex_Chat, leftButtonRect(), '\0', &C4StartupNetDlg::OnBtnChat);
		btnChat->SetToolTip(LoadResStr("IDS_DESC_CONNECTSTOANIRCCHATSERVER"));
		if (fToolCaptions) btnChat->SetText(LoadResStr("IDS_BTN_CHAT"));
		AddElement(btnChat);
	}
	else btnChat = nullptr;

	// main area: Tabular to switch between game list and chat
	pMainTabular = new C4GUI::Tabular(caMain.GetAll(), C4GUI::Tabular::tbNone);
	pMainTabular->SetDrawDecoration(false);
	pMainTabular->SetSheetMargin(0);
	AddElement(pMainTabular);

	// main area: game selection sheet
	C4GUI::Tabular::Sheet *pSheetGameList = pMainTabular->AddSheet(nullptr);
	C4GUI::ComponentAligner caGameList(pSheetGameList->GetContainedClientRect(), 0,0, false);
	C4GUI::WoodenLabel *pGameListLbl; int32_t iCaptHgt = C4GUI::WoodenLabel::GetDefaultHeight(&C4Application::Instance().GraphicsResource.TextFont);
	pGameListLbl = new C4GUI::WoodenLabel(LoadResStr("IDS_NET_GAMELIST"), fCompactLandscape ? C4Rect(0, 0, 0, 0) : caGameList.GetFromTop(iCaptHgt), C4GUI_Caption2FontClr, &C4Application::Instance().GraphicsResource.TextFont, ALeft);
	// search field: plain label and a form field (panel variant)
	const char *szSearchLblText = LoadResStr("IDS_NET_MSSEARCH");
	const char *szSearchTip = LoadResStr("IDS_NET_MSSEARCH_DESC");
	const int32_t iFieldRowHgt = (fCompact ? 48 : C4GUI_FormFieldHgt) + 2*C4GUI_DefDlgSmallIndent;
	// rows above and below the list get the list's background, so they form one panel with it
	auto add_row_background = [pSheetGameList, fCompactLandscape](C4Rect rc)
	{
		if (fCompactLandscape) return; // one panel for all
		auto *pBG = new C4GUI::GroupBox(rc);
		pBG->SetColors(0, 0, 0x7f000000);
		pSheetGameList->AddElement(pBG);
	};
	if (fCompactLandscape)
	{
		C4Rect rcSheet = pSheetGameList->GetContainedClientRect();
		auto *pBG = new C4GUI::GroupBox(rcSheet);
		pBG->SetColors(0, 0, 0x7f000000);
		pSheetGameList->AddElement(pBG);
	}
	C4Rect rcSearchRow = caGameList.GetFromTop(iFieldRowHgt);
	add_row_background(rcSearchRow);
	C4Rect rcSearchFieldRow = rcSearchRow, rcCompactIPRow;
	if (fCompactLandscape)
	{
		const int32_t iSearchW = (rcSearchRow.Wdt-8)/2;
		rcSearchFieldRow.Wdt = iSearchW;
		rcCompactIPRow = C4Rect(rcSearchRow.x+iSearchW+8, rcSearchRow.y, rcSearchRow.Wdt-iSearchW-8, rcSearchRow.Hgt);
	}
	C4GUI::ComponentAligner caSearch(rcSearchFieldRow, C4GUI_DefDlgSmallIndent*2, C4GUI_DefDlgSmallIndent);
	pSearchFieldEdt = new C4GUI::CallbackEdit<C4StartupNetDlg>(C4Rect(0,0,10,10), this, &C4StartupNetDlg::OnSearchFieldEnter);
	C4GUI::AddFormFieldRow(pSheetGameList, caSearch.GetAll(), szSearchLblText, szSearchTip, pSearchFieldEdt, C4GUI::FormVariant::Panel);
	if (fCompactLandscape)
	{
		C4GUI::ComponentAligner caCompactIP(rcCompactIPRow, C4GUI_DefDlgSmallIndent*2, C4GUI_DefDlgSmallIndent);
		pJoinAddressEdt = new C4GUI::CallbackEdit<C4StartupNetDlg>(C4Rect(0,0,10,10), this, &C4StartupNetDlg::OnJoinAddressEnter);
		C4GUI::AddFormFieldRow(pSheetGameList, caCompactIP.GetAll(), LoadResStr("IDS_NET_IP"), LoadResStr("IDS_NET_IP_DESC"), pJoinAddressEdt, C4GUI::FormVariant::Panel);
	}
	pSheetGameList->AddElement(pGameListLbl);
	pGameListLbl->SetVisibility(!fCompactLandscape);
	C4Rect rcListBounds = fCompactLandscape ? caGameList.GetAll() : caGameList.GetFromTop(caGameList.GetHeight() - iFieldRowHgt);
	pGameSelList = new C4GUI::ListBox(rcListBounds);
	pGameSelList->SetDecoration(!fCompactLandscape, nullptr, true, !fCompactLandscape);
	pGameSelList->UpdateElementPositions();
	pGameSelList->SetSelectionDblClickFn(new C4GUI::CallbackHandler<C4StartupNetDlg>(this, &C4StartupNetDlg::OnSelDblClick));
	pGameSelList->SetSelectionChangeCallbackFn(new C4GUI::CallbackHandler<C4StartupNetDlg>(this, &C4StartupNetDlg::OnSelChange));
	pSheetGameList->AddElement(pGameSelList);
	if (!fCompactLandscape)
	{
		C4Rect rcIPRow = caGameList.GetAll();
		add_row_background(rcIPRow);
		C4GUI::ComponentAligner caIP(rcIPRow, C4GUI_DefDlgSmallIndent*2, C4GUI_DefDlgSmallIndent);
		pJoinAddressEdt = new C4GUI::CallbackEdit<C4StartupNetDlg>(C4Rect(0,0,10,10), this, &C4StartupNetDlg::OnJoinAddressEnter);
		C4GUI::AddFormFieldRow(pSheetGameList, caIP.GetAll(), LoadResStr("IDS_NET_IP"), LoadResStr("IDS_NET_IP_DESC"), pJoinAddressEdt, C4GUI::FormVariant::Panel);
	}

	// main area: chat sheet
	if (C4ChatDlg::IsChatEnabled())
	{
		C4GUI::Tabular::Sheet *pSheetChat = pMainTabular->AddSheet(nullptr);
		C4GUI::ComponentAligner caChat(pSheetChat->GetContainedClientRect(), 0,0, false);
		pSheetChat->AddElement(pChatTitleLabel = new C4GUI::WoodenLabel("", caChat.GetFromTop(iCaptHgt), C4GUI_Caption2FontClr, &C4Application::Instance().GraphicsResource.TextFont, ALeft, false));
		C4GUI::GroupBox *pChatGroup = new C4GUI::GroupBox(caChat.GetAll());
		pChatGroup->SetColors(0u, C4GUI_CaptionFontClr, C4GUI_StandardBGColor);
		pChatGroup->SetMargin(2);
		pSheetChat->AddElement(pChatGroup);
		pChatCtrl = new C4ChatControl(&C4Application::Instance().IRCClient);
		pChatCtrl->SetBounds(pChatGroup->GetContainedClientRect());
		pChatCtrl->SetTitleChangeCB(new C4GUI::InputCallback<C4StartupNetDlg>(this, &C4StartupNetDlg::OnChatTitleChange));
		OnChatTitleChange(pChatCtrl->GetTitle());
		pChatGroup->AddElement(pChatCtrl);
	}

	// config area
	btnInternet = new C4GUI::CallbackButton<C4StartupNetDlg, C4GUI::IconButton>(C4Config::Active().Network.MasterServerSignUp ? C4GUI::Ico_Ex_InternetOn : C4GUI::Ico_Ex_InternetOff, configButtonRect(), '\0', &C4StartupNetDlg::OnBtnInternet);
	btnInternet->SetToolTip(LoadResStr("IDS_DLGTIP_SEARCHINTERNETGAME"));
	if (fToolCaptions) btnInternet->SetText(LoadResStr("IDS_CTL_INETSERVER"));
	AddElement(btnInternet);
	btnRecord = new C4GUI::CallbackButton<C4StartupNetDlg, C4GUI::IconButton>(C4Game::Active().Record ? C4GUI::Ico_Ex_RecordOn : C4GUI::Ico_Ex_RecordOff, configButtonRect(), '\0', &C4StartupNetDlg::OnBtnRecord);
	btnRecord->SetToolTip(LoadResStr("IDS_DLGTIP_RECORD"));
	if (fToolCaptions) btnRecord->SetText(LoadResStr("IDS_CTL_RECORD"));
	AddElement(btnRecord);
#ifdef WITH_AUTOMATIC_UPDATE
	btnUpdate = new C4GUI::CallbackButton<C4StartupNetDlg, C4GUI::IconButton>(C4GUI::Ico_Ex_Update, configButtonRect(), '\0', &C4StartupNetDlg::OnBtnUpdate);
	btnUpdate->SetVisibility(false); // update only available if masterserver notifies it
	btnUpdate->SetToolTip(LoadResStr("IDS_DLGTIP_UPDATE"));
	if (fToolCaptions) btnUpdate->SetText(LoadResStr("IDS_CTL_UPDATE"));
	AddElement(btnUpdate);
#endif

	// button area
	C4GUI::CallbackButton<C4StartupNetDlg> *btn;
	AddElement(btnRefresh = new C4GUI::CallbackButton<C4StartupNetDlg>(LoadResStr("IDS_BTN_RELOAD"), bottomButtonRect(), &C4StartupNetDlg::OnRefreshBtn));
	btnRefresh->SetToolTip(LoadResStr("IDS_NET_RELOAD_DESC"));
	AddElement(btnJoin = new C4GUI::CallbackButton<C4StartupNetDlg>(LoadResStr("IDS_NET_JOINGAME_BTN"), bottomButtonRect(), &C4StartupNetDlg::OnJoinGameBtn));
	btnJoin->SetToolTip(LoadResStr("IDS_NET_JOINGAME_DESC"));
	AddElement(btn = new C4GUI::CallbackButton<C4StartupNetDlg>(LoadResStr("IDS_NET_NEWGAME"), bottomButtonRect(), &C4StartupNetDlg::OnCreateGameBtn));
	btn->SetToolTip(LoadResStr("IDS_NET_NEWGAME_DESC"));
	if (HasLocalNetwork)
	{
		AddElement(btn = new C4GUI::CallbackButton<C4StartupNetDlg>(LoadResStr("IDS_NET_NEWLOCALGAME"), bottomButtonRect(), &C4StartupNetDlg::OnCreateLocalGameBtn));
		btn->SetToolTip(LoadResStr("IDS_NET_NEWLOCALGAME_DESC"));
	}

	// initial dlg mode
	UpdateDlgMode();

	// initial focus
	SetFocus(GetDlgModeFocusControl(), false);

	// initialize discovery
	if (HasLocalNetwork)
	{
		if (!DiscoverClient.Init(C4Config::Active().Network.PortDiscovery))
			LogF("Network: could not init discovery (%s)", DiscoverClient.GetError() ? DiscoverClient.GetError() : "");
		DiscoverClient.StartDiscovery();
	}
	iGameDiscoverInterval = C4NetGameDiscoveryInterval;

	// register timer
	C4Application::Instance().Add(this);

	// register as receiver of reference notifies
	C4Application::Instance().InteractiveThread.SetCallback(Ev_HTTP_Response, this);

}

C4StartupNetDlg::~C4StartupNetDlg()
{
	// disable notifies
	C4Application::Instance().InteractiveThread.ClearCallback(Ev_HTTP_Response, this);
	C4Application::Instance().InteractiveThread.RemoveProc(&pUpdateClient);

	DiscoverClient.Close();
	C4Application::Instance().Remove(this);
	if (pMasterserverClient) delete pMasterserverClient;
	// dtor
}

void C4StartupNetDlg::DrawElement(C4TargetFacet &cgo)
{
	// draw background
	typedef C4GUI::FullscreenDialog Base;
	Base::DrawElement(cgo);
}

void C4StartupNetDlg::OnShown()
{
	// callback when shown: Start searching for games
	C4StartupDlg::OnShown();
	CheckVersionUpdate();
	UpdateLocalNetwork();
	UpdateList();
	UpdateUpdateButton(); // in case update check was finished before callback registration
	UpdateMasterserver();
	OnSec1Timer();
	tLastRefresh = time(nullptr);
	// also update chat
	if (pChatCtrl) pChatCtrl->OnShown();
}

void C4StartupNetDlg::OnClosed(bool fOK)
{
	// dlg abort: return to main screen
	if (pMasterserverClient) { delete pMasterserverClient; pMasterserverClient=nullptr; }
	if (!fOK) DoBack();
}

C4GUI::Control *C4StartupNetDlg::GetDefaultControl()
{
	// default control depends on whether dlg is in chat or game list mode
	if (GetDlgMode() == SNDM_Chat && pChatCtrl)
		// chat mode: Chat input edit
		return pChatCtrl->GetDefaultControl();
	else
		// game list mode: No default control, because it would move focus away from IP input edit
		return nullptr;
}

C4GUI::Control *C4StartupNetDlg::GetDlgModeFocusControl()
{
	// default control depends on whether dlg is in chat or game list mode
	if (GetDlgMode() == SNDM_Chat && pChatCtrl)
		// chat mode: Chat input edit
		return pChatCtrl->GetDefaultControl();
	else
		// game list mode: Game list box
		return pGameSelList;
}

void C4StartupNetDlg::OnBtnGameList(C4GUI::Control *btn)
{
	// switch to game list dialog
	pMainTabular->SelectSheet(SNDM_GameList, true);
	UpdateDlgMode();
}

void C4StartupNetDlg::OnBtnChat(C4GUI::Control *btn)
{
	// toggle chat / game list
	if (pChatCtrl)
	{
		if (pMainTabular->GetActiveSheetIndex() == SNDM_GameList)
		{
			pMainTabular->SelectSheet(SNDM_Chat, true);
			pChatCtrl->OnShown();
			UpdateDlgMode();
		}
		else
		{
			pMainTabular->SelectSheet(SNDM_GameList, true);
			UpdateDlgMode();
		}
	}
}

void C4StartupNetDlg::OnBtnInternet(C4GUI::Control *btn)
{
	// toggle masterserver game search
	C4Config::Active().Network.MasterServerSignUp = !C4Config::Active().Network.MasterServerSignUp;
	UpdateMasterserver();
}

void C4StartupNetDlg::OnBtnRecord(C4GUI::Control *btn)
{
	// toggle league signup flag
	bool fCheck = !C4Game::Active().Record;
	C4Game::Active().Record = fCheck;
	C4Config::Active().General.DefRec = fCheck;
	btnRecord->SetIcon(fCheck ? C4GUI::Ico_Ex_RecordOn : C4GUI::Ico_Ex_RecordOff);
}

#ifdef WITH_AUTOMATIC_UPDATE
void C4StartupNetDlg::OnBtnUpdate(C4GUI::Control *btn)
{
	// do update
	if (!C4UpdateDlg::DoUpdate(UpdateURL.c_str(), GetScreen()))
	{
		GetScreen()->ShowMessage(LoadResStr("IDS_MSG_UPDATEFAILED"), LoadResStr("IDS_TYPE_UPDATE"), C4GUI::Ico_Ex_Update);
	}
}
#endif

void C4StartupNetDlg::UpdateLocalNetwork()
{
	if (!HasLocalNetwork) return;
	if (!pLocalNetwork)
		pLocalNetwork = new C4StartupNetListEntry(pGameSelList, pGameSelList->GetFirst(), this);
	int32_t iGames = 0, iPlayers = 0;
	for (C4GUI::Element *pElem = pGameSelList->GetFirst(); pElem; pElem = pElem->GetNext())
	{
		C4StartupNetListEntry *pEntry = static_cast<C4StartupNetListEntry *>(pElem);
		if (!pEntry->IsLocalGame()) continue;
		++iGames;
		iPlayers += pEntry->GetReference()->Parameters.PlayerInfos.GetActivePlayerCount(false);
	}
	pLocalNetwork->SetLocalNetworkState(iGames || !C4NetIO::GetBroadcastAddresses().empty(), iGames, iPlayers);
}

void C4StartupNetDlg::UpdateMasterserver()
{
	// update button icon to current state
	btnInternet->SetIcon(C4Config::Active().Network.MasterServerSignUp ? C4GUI::Ico_Ex_InternetOn : C4GUI::Ico_Ex_InternetOff);
	// creates masterserver object if masterserver is enabled; destroy otherwise
	if (!C4Config::Active().Network.MasterServerSignUp == !pMasterserverClient) return;
	if (!C4Config::Active().Network.MasterServerSignUp)
	{
		delete pMasterserverClient;
		pMasterserverClient = nullptr;
	}
	else
	{
		pMasterserverClient = new C4StartupNetListEntry(pGameSelList, C4StartupNetListEntry::GetNextLower(pGameSelList, C4StartupNetListEntry::SO_Masterserver), this);
		std::string strVersion = FormatString("%d.%d", C4XVER1, C4XVER2);
		std::string strQuery = FormatString("%s?version=%s&platform=%s", C4Config::Active().Network.GetLeagueServerAddress(), strVersion.c_str(), C4_OS);
		pMasterserverClient->SetRefQuery(strQuery.c_str(), C4StartupNetListEntry::NRQT_Masterserver);
	}
}

void C4StartupNetDlg::UpdateList(bool fGotReference)
{
	// recursion check
	if (fUpdatingList) return;
	fUpdatingList = true;
	pGameSelList->FreezeScrolling();
	// Games display mask
	const char *szGameMask = pSearchFieldEdt->GetText();
	if (!szGameMask) szGameMask = "";
	// Update all child entries
	bool fAnyRemoval = false;
	C4GUI::Element *pElem, *pNextElem = pGameSelList->GetFirst();
	while ((pElem=pNextElem))
	{
		pNextElem = pElem->GetNext(); // determine next exec element now - execution
		C4StartupNetListEntry *pEntry = static_cast<C4StartupNetListEntry *>(pElem);
		// do item updates
		if(pEntry->GetReference()) pEntry->SetVisibility(pEntry->KeywordMatch(szGameMask));
		bool fKeepEntry = true;
		if (fGotReference)
			fKeepEntry = pEntry->OnReference();
		if (fKeepEntry)
			fKeepEntry = pEntry->Execute();
		// remove?
		if (!fKeepEntry)
		{
			// entry wishes to be removed
			// if the selected entry is being removed, the next entry should be selected (which might be the ref for a finished refquery)
			if (pGameSelList->GetSelectedItem() == pEntry)
				if (pEntry->GetNext())
				{
					pGameSelList->SelectEntry(pEntry->GetNext(), false);
				}
			delete pEntry;
			fAnyRemoval = true; // setting any removal will also update collapsed state of all entries; so no need to do updates because of selection change here
		}
	}

	// Add LAN games
	C4NetIO::addr_t Discover;
	while (DiscoverClient.PopDiscover(Discover))
	{
		// a host is found by each of its addresses: ask it only once
		bool fKnown = false;
		for (pElem = pGameSelList->GetFirst(); pElem && !fKnown; pElem = pElem->GetNext())
			fKnown = static_cast<C4StartupNetListEntry *>(pElem)->IsRecentLocalGame(Discover);
		if (fKnown) continue;
		std::string Address = Discover.ToString();
		AddReferenceQuery(Address.c_str(), C4StartupNetListEntry::NRQT_GameDiscovery);
	}

	UpdateLocalNetwork();

	// check whether view needs to be collapsed or uncollapsed
	if (fIsCollapsed && fAnyRemoval)
	{
		// try uncollapsing
		fIsCollapsed = false;
		UpdateCollapsed();
		// if scrolling is still necessary, the view will be collapsed again immediately
	}
	if (!fIsCollapsed && pGameSelList->IsScrollingNecessary())
	{
		fIsCollapsed = true;
		UpdateCollapsed();
	}

	fUpdatingList = false;
	// done; selection might have changed
	pGameSelList->UnFreezeScrolling();
	UpdateSelection(false);
}

void C4StartupNetDlg::UpdateCollapsed()
{
	// update collapsed state for all child entries
	for (C4GUI::Element *pElem = pGameSelList->GetFirst(); pElem; pElem = pElem->GetNext())
	{
		C4StartupNetListEntry *pEntry = static_cast<C4StartupNetListEntry *>(pElem);
		pEntry->UpdateCollapsed(fIsCollapsed && pElem != pGameSelList->GetSelectedItem());
	}
}

void C4StartupNetDlg::UpdateSelection(bool fUpdateCollapsed)
{
	// not during list updates - list update call will do this
	if (fUpdatingList) return;
	// in collapsed view, updating the selection may uncollapse something
	if (fIsCollapsed && fUpdateCollapsed) UpdateCollapsed();
}

void C4StartupNetDlg::UpdateDlgMode()
{
	DlgMode eMode = GetDlgMode();
	// buttons for game joining only visible in game list mode
	btnInternet->SetVisibility(eMode == SNDM_GameList);
	btnRecord->SetVisibility(eMode == SNDM_GameList);
	btnJoin->SetVisibility(eMode == SNDM_GameList);
	btnRefresh->SetVisibility(eMode == SNDM_GameList);
	// mark the page that is shown
	if (btnChat)
	{
		btnGameList->SetHighlight(eMode == SNDM_GameList);
		btnChat->SetHighlight(eMode == SNDM_Chat);
	}
	// focus update
	if (!GetFocus()) SetFocus(GetDlgModeFocusControl(), false);
}

C4StartupNetDlg::DlgMode C4StartupNetDlg::GetDlgMode()
{
	// dlg mode determined by active tabular sheet
	if (pMainTabular->GetActiveSheetIndex() == SNDM_Chat) return SNDM_Chat; else return SNDM_GameList;
}

void C4StartupNetDlg::OnThreadEvent(C4InteractiveEventType eEvent, void *pEventData)
{
	UpdateUpdateButton();
	UpdateList(true);
}

void C4StartupNetDlg::UpdateUpdateButton()
{
	if (!fUpdateCheckPending) return;
	if(!pUpdateClient.isSuccess() || pUpdateClient.isBusy()) return;

	pUpdateClient.SetNotify(nullptr);

	std::optional<std::string> versionInfo = pUpdateClient.GetVersion();
	if (std::optional<std::string> url = pUpdateClient.GetUpdateURL()) UpdateURL = *url;

#ifdef WITH_AUTOMATIC_UPDATE
	btnUpdate->SetVisibility(C4UpdateDlg::IsValidUpdate(versionInfo ? versionInfo->c_str() : nullptr));
#endif
	fUpdateCheckPending = false;
}

bool C4StartupNetDlg::DoOK()
{
	// OK in chat mode? Forward to chat control
	if (GetDlgMode() == SNDM_Chat) return pChatCtrl->DlgEnter();
	// OK on editbox with text enetered: Add the specified IP for reference retrieval
	if (GetFocus() == pJoinAddressEdt)
	{
		const char *szDirectJoinAddress = pJoinAddressEdt->GetText();
		if (szDirectJoinAddress && *szDirectJoinAddress)
		{
			// First do some acrobatics to avoid trying to resolve addresses with leading
			// or trailing whitespace, which is easily pasted in with an IP address.
			// We can trivially skip whitespace at the beginning, but we need a copy to
			// omit whitespace at the end.
			while (std::isspace(*szDirectJoinAddress))
				// skip whitespace at the beginning
				++szDirectJoinAddress;
			if (!*szDirectJoinAddress)
				// entry empty, apart from whitespace
				return true;
			const char *szDirectJoinAddressEnd = szDirectJoinAddress + std::strlen(szDirectJoinAddress) - 1;
			while (std::isspace(*szDirectJoinAddressEnd))
				// skip whitespace at the end
				--szDirectJoinAddressEnd;
			if (*++szDirectJoinAddressEnd)
			{
				// Make a temporary copy of the part that is not trailing whitespace, if any
				std::string strDirectJoinAddressStripped(szDirectJoinAddress, szDirectJoinAddressEnd - szDirectJoinAddress);
				AddReferenceQuery(strDirectJoinAddressStripped.c_str(), C4StartupNetListEntry::NRQT_DirectJoin);
			}
			else
				AddReferenceQuery(szDirectJoinAddress, C4StartupNetListEntry::NRQT_DirectJoin);
			// Switch focus to list so another OK joins the specified address
			SetFocus(pGameSelList, true);
			return true;
		}
	}
	if (GetFocus() == pSearchFieldEdt)
	{
		UpdateList();
		return true;
	}
	// get currently selected item
	C4GUI::Element *pSelection = pGameSelList->GetSelectedItem();
	std::string strNoJoin(LoadResStr("IDS_NET_NOJOIN"));
	if (!pSelection)
	{
		// no ref selected: Oh noes!
		C4Application::Instance().pGUI->ShowMessageModal(
		  LoadResStr("IDS_NET_NOJOIN_NOREF"),
		  strNoJoin.c_str(),
		  C4GUI::MessageDialog::btnOK,
		  C4GUI::Ico_Error);
		return true;
	}
	C4StartupNetListEntry *pRefEntry = static_cast<C4StartupNetListEntry *>(pSelection);
	const char *szError;
	if ((szError = pRefEntry->GetError()))
	{
		// erroneous ref selected: Oh noes!
		C4Application::Instance().pGUI->ShowMessageModal(
		  FormatString(LoadResStr("IDS_NET_NOJOIN_BADREF"), szError).c_str(),
		  strNoJoin.c_str(),
		  C4GUI::MessageDialog::btnOK,
		  C4GUI::Ico_Error);
		return true;
	}
	C4Network2Reference *pRef = pRefEntry->GetReference();
	const char *szDirectJoinAddress = pRefEntry->GetJoinAddress();
	if (!pRef && !(szDirectJoinAddress && *szDirectJoinAddress))
	{
		// something strange has been selected (e.g., a masterserver entry). Error.
		C4Application::Instance().pGUI->ShowMessageModal(
		  LoadResStr("IDS_NET_NOJOIN_NOREF"),
		  strNoJoin.c_str(),
		  C4GUI::MessageDialog::btnOK,
		  C4GUI::Ico_Error);
		return true;
	}
	// check if join to this reference is possible at all
	if (pRef)
	{
		// version mismatch
		if (!pRef->isSameRelease())
		{
			C4Application::Instance().pGUI->ShowMessageModal(
			  FormatString(LoadResStr("IDS_NET_NOJOIN_BADVER"),
			               pRef->getReleaseText().c_str(), C4RELEASE).c_str(),
			  strNoJoin.c_str(),
			  C4GUI::MessageDialog::btnOK,
			  C4GUI::Ico_Error);
			return true;
		}
		if (pRef->getGameStatus().isPastLobby())
		{
			// no runtime join
			if (!pRef->isJoinAllowed())
			{
				if (!C4Application::Instance().pGUI->ShowMessageModal(
					  LoadResStr("IDS_NET_NOJOIN_NORUNTIME"),
					  strNoJoin.c_str(),
					  C4GUI::MessageDialog::btnYes | C4GUI::MessageDialog::btnNo,
					  C4GUI::Ico_Error))
				{
					return true;
				}
			}
			else
			{
				if (!C4Application::Instance().pGUI->ShowMessageModal(
					  LoadResStr("IDS_NET_NOJOIN_RUNTIMEBROKEN"),
					  strNoJoin.c_str(),
					  C4GUI::MessageDialog::btnYes | C4GUI::MessageDialog::btnNo,
					  C4GUI::Ico_Error))
				{
					return true;
				}
			}
		}
	}
	// OK; joining!
	if (pRef && pRef->isEditor())
	{
		bool success = false;
		// Editor mode join: Serialize reference to temp file and join on that
		// (could pass through environment, but that's hard to do platform-independent
		// (QProcessEnvironment? But then there's a Qt dependency in the network init code))
		std::string tmpfn = C4Config::Active().AtTempPath("ocjoin");
		MakeTempFilename(&tmpfn);
		std::string join_data = DecompileToBuf<StdCompilerINIWrite>(mkNamingAdapt(*pRef, "Reference"));
		if (!join_data.empty())
		{
			if (SaveStringToFile(tmpfn.c_str(), join_data))
			{
				if (RestartApplication({"--editor", FormatString("--join=%s%s", C4Game::DirectJoinFilePrefix, tmpfn.c_str()).c_str()})) // hope for no " in temp path
				{
					// Application.Quit() has been called. Will quit after returning from this callback.
					// The temp file will be deleted by the new instance
					success = true;
				}
				else
				{
					EraseFile(tmpfn.c_str());
				}
			}
		}
		if (!success)
		{
			C4Application::Instance().pGUI->ShowErrorMessage(LoadResStr("IDS_ERR_STARTEDITOR"));
		}
		return true;
	}
	else
	{
		// Player mode join
		// Take over reference
		std::shared_ptr<C4Network2Reference> pJoinRef = pRefEntry->GrabReference();
		// Set join parameters
		C4Game::Active().ScenarioFilename.clear();
		if (szDirectJoinAddress) C4Game::Active().DirectJoinAddress = szDirectJoinAddress; else C4Game::Active().DirectJoinAddress.clear();
		C4Game::Active().DefinitionFilenames = "Objects.ocd";
		C4Game::Active().NetworkActive = true;
		C4Game::Active().fObserve = false;
		C4Game::Active().pJoinReference = std::move(pJoinRef);
		// start with this set!
		C4Application::Instance().OpenGame();
		return true;
	}
}

bool C4StartupNetDlg::DoBack()
{
	// abort dialog: Back to main
	C4Startup::Get()->SwitchDialog(C4Startup::SDID_Back);
	return true;
}

void C4StartupNetDlg::DoRefresh()
{
	// check min refresh timer
	time_t tNow = time(nullptr);
	if (tLastRefresh && tNow < tLastRefresh + C4NetMinRefreshInterval)
	{
		// avoid hammering on refresh key
		C4GUI::GUISound("UI::Error");
		return;
	}
	tLastRefresh = tNow;
	// empty list of all old entries
	fUpdatingList = true;
	while (pGameSelList->GetFirst()) delete pGameSelList->GetFirst();
	pMasterserverClient = pLocalNetwork = nullptr;
	// (Re-)Start discovery, also in a network that this device has joined only now.
	// Without any network, the list says so.
	if (HasLocalNetwork)
	{
		DiscoverClient.Clear();
		if (!DiscoverClient.Init(C4Config::Active().Network.PortDiscovery) ||
		    (!DiscoverClient.StartDiscovery() && !C4NetIO::GetBroadcastAddresses().empty()))
		{
			std::string strNoDiscovery(LoadResStr("IDS_NET_NODISCOVERY"));
			C4Application::Instance().pGUI->ShowMessageModal(
			  FormatString(LoadResStr("IDS_NET_NODISCOVERY_DESC"), DiscoverClient.GetError()).c_str(),
			  strNoDiscovery.c_str(),
			  C4GUI::MessageDialog::btnAbort,
			  C4GUI::Ico_Error);
		}
	}
	UpdateLocalNetwork();
	iGameDiscoverInterval = C4NetGameDiscoveryInterval;
	// restart masterserver query
	UpdateMasterserver();
	// done; update stuff
	fUpdatingList = false;
	UpdateList();
}

void C4StartupNetDlg::CreateGame(bool fLocal)
{
	C4Config::Active().Network.LocalGame = fLocal;
	C4Startup::Get()->SwitchDialog(C4Startup::SDID_ScenSelNetwork);
}

void C4StartupNetDlg::OnSec1Timer()
{
	// no updates if dialog is inactive (e.g., because a join password dlg is shown!)
	if (!IsActive(true))
		return;

	// Execute discovery
	if (HasLocalNetwork)
	{
		if (--iGameDiscoverInterval <= 0)
		{
			DiscoverClient.StartDiscovery();
			iGameDiscoverInterval = C4NetGameDiscoveryInterval;
		}
		DiscoverClient.Execute(0);
	}

	UpdateList(false);
}

void C4StartupNetDlg::AddReferenceQuery(const char *szAddress, C4StartupNetListEntry::QueryType eQueryType)
{
	// Check for an active reference query to the same address
	for (C4GUI::Element *pElem = pGameSelList->GetFirst(); pElem; pElem = pElem->GetNext())
	{
		C4StartupNetListEntry *pEntry = static_cast<C4StartupNetListEntry *>(pElem);
		// same address
		if (pEntry->IsSameRefQueryAddress(szAddress))
		{
			// nothing to do, xcept maybe select it
			if (eQueryType == C4StartupNetListEntry::NRQT_DirectJoin) pGameSelList->SelectEntry(pEntry, true);
			return;
		}
	}
	// No reference from same host found - create a new entry
	C4StartupNetListEntry *pEntry = new C4StartupNetListEntry(pGameSelList, nullptr, this);
	pEntry->SetRefQuery(szAddress, eQueryType);
	if (eQueryType == C4StartupNetListEntry::NRQT_DirectJoin)
		pGameSelList->SelectEntry(pEntry, true);
	else if (fIsCollapsed)
		pEntry->UpdateCollapsed(true);
}

void C4StartupNetDlg::OnReferenceEntryAdd(C4StartupNetListEntry *pEntry)
{
	// collapse the new entry if desired
	if (fIsCollapsed && pEntry != pGameSelList->GetSelectedItem())
		pEntry->UpdateCollapsed(true);
}

void C4StartupNetDlg::CheckVersionUpdate()
{
#ifdef WITH_AUTOMATIC_UPDATE
	std::string strVersion = FormatString("%d.%d", C4XVER1, C4XVER2);
	std::string strQuery = FormatString("%s?version=%s&platform=%s&action=version", C4Config::Active().Network.UpdateServerAddress.c_str(), strVersion.c_str(), C4_OS);

	if (pUpdateClient.Init() && pUpdateClient.SetServer(strQuery.c_str())
 && pUpdateClient.QueryUpdateURL())
	{
		pUpdateClient.SetNotify(&C4Application::Instance().InteractiveThread);
		C4Application::Instance().InteractiveThread.AddProc(&pUpdateClient);
	}
	fUpdateCheckPending = true;
#endif
}

void C4StartupNetDlg::OnChatTitleChange(const std::string &sNewTitle)
{
	// update label
	if (pChatTitleLabel) pChatTitleLabel->SetText(FormatString("%s - %s", LoadResStr("IDS_DLG_CHAT"), sNewTitle.c_str()).c_str());

}
