/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2001-2009, RedWolf Design GmbH, http://www.clonk.de/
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
// About/credits screen

#include "C4Include.h"
#include "game/C4Application.h"
#include "c4group/C4Language.h"
#include "gui/C4StartupAboutDlg.h"

#include <functional>

#include "C4Version.h"
#include "graphics/C4GraphicsResource.h"

#include <fstream>

struct PersonList
{
	struct Entry
	{
		const char *name, *nick;
	};
	using LineFn = std::function<void(const char *text, bool heading)>;
	virtual void WriteTo(const LineFn &add_line) = 0;
	virtual std::string ToString() = 0;
	virtual ~PersonList() { }
};

static struct DeveloperList : public PersonList
{
	std::vector<Entry> developers;

	DeveloperList(std::initializer_list<Entry> l) : developers(l) { }

	void WriteTo(const LineFn &add_line) override
	{
		for (auto& p : developers)
		{
			add_line(FormatString("%s <c f7f76f>(%s)</c>", p.name, p.nick).c_str(), false);
		}
	}

	std::string ToString()
	{
		std::stringstream out;
		for (auto& p : developers)
		{
			out << p.name << " (" << p.nick << ")\n";
		}
		return out.str();
	}
}
// the following lists are all sorted by all-time commit count: git shortlog -s | sort -rn
engineAndTools =
{
	{"Sven Eberhardt", "Sven2"},
	{"Günther Brammer", "Günther"},
	{"Nicolas Hake", "Isilkor"},
	{"Armin Burgmeier", "Clonk-Karl"},
	{"Lukas Werling", "Luchs"},
	{"Martin Plicht", "Mortimer"},
	{"Julius Michaelis", "JCaesar"},
	{"Peter Wortmann", "PeterW"},
},
scriptingAndContent =
{
	{"Maikel de Vries", "Maikel"},
	{"David Dormagen", "Zapper"},
	{"Mark Haßelbusch", "Marky"},
	{"Felix Wagner", "Clonkonaut"},
	{"Bernhard Bonigl", "Boni"},
},
administration =
{
	{"Tobias Zwick", "Newton"},
},
artAndContent =
{
	{"Charles Spurrill", "Ringwaul"},
	{"Richard Gerum", "Randrian"},
	{"Timo Stabbert", "Mimmo"},
	{"Matthias Rottländer", "Matthi"},
},
musicAndSound =
{
	{"David Oerther", "ala"},
	{"Martin Strohmeier", "K-Pone"},
};

// Page of the app, shown with the mobile versions and opened by the first button
#ifdef OC_PLATFORM_IOS
// The support page instead of GitHub: Apple does not allow apps to lead to
// donations outside of the App Store, should the project ask for some there
// again (see docs/ios/README.md)
static const char *GetHomepageURL() { return LoadResStr("IDS_URL_SUPPORT"); } // depends on the language
static const char *GetHomepageCaption() { return LoadResStr("IDS_BTN_SUPPORT"); }
static const char *GetHomepageToolTip() { return LoadResStr("IDS_DESC_SUPPORT"); }
#else
static const char *GetHomepageURL() { return "https://github.com/MuggleWue/openclonk"; }
static const char *GetHomepageCaption() { return LoadResStr("IDS_BTN_HOMEPAGE"); }
static const char *GetHomepageToolTip() { return LoadResStr("IDS_DESC_HOMEPAGE"); }
#endif

// The mobile versions, with what was contributed. Translated, unlike the lists of names.
static struct MobileVersionsList : public PersonList
{
	const char *const developer = "MuggleWue";

	void WriteTo(const LineFn &add_line) override
	{
		add_line(LoadResStr("IDS_ABOUT_FORK"), false);
		add_line(FormatString("<c f7f76f>%s</c>", developer).c_str(), false);
		add_line(LoadResStr("IDS_ABOUT_MOBILE_ANDROID"), false);
		add_line(FormatString("%s: %s", GetHomepageCaption(), GetHomepageURL()).c_str(), false);
	}

	std::string ToString() override
	{
		std::stringstream out;
		out << LoadResStr("IDS_ABOUT_FORK") << "\n";
		out << developer << "\n";
		out << LoadResStr("IDS_ABOUT_MOBILE_ANDROID") << "\n";
		out << GetHomepageCaption() << ": " << GetHomepageURL() << "\n";
		return out.str();
	}
} mobileVersions;

static struct ContributorList : public PersonList
{
	static const std::vector<Entry> contributorsThisRelease, contributors, packageMaintainers;

	std::string ConcatNames(const std::vector<Entry>& names, bool with_color)
	{
		const char *opening_tag = with_color ? "<c f7f76f>" : "";
		const char *closing_tag = with_color ? "</c>" : "";
		std::stringstream result;
		bool first = true;
		for (auto& p : names)
		{
			if (!first) result << ", ";
			first = false;
			if (p.nick)
				result << p.name << " " << opening_tag << "(" << p.nick << ")" << closing_tag;
			else 
				result << p.name;
		}
		return result.str();
	}

	template<typename Func>
	std::string WriteLines(Func f, bool with_color)
	{
		std::stringstream text;

		text << "Contributors for OpenClonk 8.0:";
		f(text, true);
		text << ConcatNames(contributorsThisRelease, with_color);
		f(text, false);

		text << "Previous contributors:";
		f(text, true);
		text << ConcatNames(contributors, with_color);
		f(text, false);

		text << "Also thanks to our Linux package maintainers:";
		f(text, true);
		text << ConcatNames(packageMaintainers, with_color);
		text << ", and more";
		f(text, false);

		text << "Finally, a big thanks to Matthes Bender and all those who contributed to previous Clonk titles for the passion they put into the game and for agreeing to make Clonk open source.";
		f(text, false);

		return text.str();
	}

	void WriteTo(const LineFn &add_line) override
	{
		WriteLines([&](std::stringstream& text, bool heading)
		{
			add_line(text.str().c_str(), heading);
			text.str("");
		}, true);
	}

	std::string ToString()
	{
		return WriteLines([&](std::stringstream& text, bool heading)
		{
			text << (heading ? " " : "\n");
		}, false);
	}
} contributors;

// Sorted by commit count this release, e.g.: git shortlog -s v7.0.. | sort -rn
// Stuff from the milestone project sorted in-between as those commits usually end up squashed.
const std::vector<ContributorList::Entry> ContributorList::contributorsThisRelease = {
	{"George Tokmaji", "Fulgen"},      // 75 commits
	{"Martin Adam", "Win"},            // lava core animal
	{"Merten Ehmig", "pluto"},         // helmet
	{"Florian Graier", "Nachtfalter"}, // tree and guidepost
	{"Philip Holzmann", "Foaly"},      // "another decorative deciduous tree"
	{"Dominik Bayerl", "Kanibal"},     // 7 commits
	{"Linus Heckemann", "sphalerite"}, // 6 commits
	{"Pyrit", nullptr},                // texture to sproutberry bush
	{"Armin Schäfer", nullptr},        // 5 commits
	{"Tushar Maheshwari", nullptr},    // 4 commits
	{"jok", nullptr},                  // 3 commits
	{"Tarte", nullptr},                // fixed normal map for brick textures
	{"Philip Kern", "pkern"},          // 2 commits
	{"Arne Schauf", "NativeException"},// 1 commit
	{"Matthias Mailänder", nullptr},   // 1 commit
	{"marsmoon", nullptr},             // 1 commit
};

// First real names sorted by last name (sort -k2), then nicks (sort)
const std::vector<ContributorList::Entry> ContributorList::contributors = {
	{"Tim Blume", nullptr},
	{"Sven-Hendrik Haase", nullptr},
	{"Carl-Philip Hänsch", "Carli"},
	{"Jan Heberer", nullptr},
	{"Benjamin Herr", "Loriel"},
	{"Lauri Niskanen", "Ape"},
	{"Johannes Nixdorf", "mixi"},
	{"Misty de Meo", nullptr}, // note: three part name
	{"Fabian Pietsch", nullptr},
	{"Manuel Rieke", "MrBeast"},
	{"Felix Riese", "Fungiform"},
	{"Sebastian Rühl", nullptr},
	{"Oliver Schneider", "ker"},
	{"Lorenz Schwittmann", nullptr},
	{"Alexander Semeniuk", "AlteredARMOR"},
	{"Daniel Theuke", "ST-DDT"},
	{"Andriel", nullptr},
	{"Apfelclonk", nullptr},
	{"Asmageddon", nullptr},
	{"Checkmaty", nullptr},
	{"Clonkine", nullptr},
	{"dylanstrategie", nullptr},
	{"Faby", nullptr},
	{"grgecko", nullptr},
	{"Gurkenglas", nullptr},
	{"hasufell", nullptr},
	{"Koronis", nullptr},
	{"mizipzor", nullptr},
	{"Peewee", nullptr},
	{"Russell", nullptr},
	{"Stan", nullptr},
	{"TomyLobo", nullptr},
};

// Sorted alphabetically: sort -k2
const std::vector<ContributorList::Entry> ContributorList::packageMaintainers = {
	{"Benedict Etzel", "B_E"}, // Arch
	{"Linus Heckemann", "sphalerite"}, // NixOS
	{"Philip Kern", "pkern"}, // Debian
	{"Matthias Mailänder", nullptr}, // OpenSUSE
	{"Julian Ospald", "hasufell"}, // Gentoo
	{"Kevin Zheng", nullptr}, // FreeBSD
};

// ------------------------------------------------
// --- C4StartupAboutDlg

C4StartupAboutDlg::C4StartupAboutDlg() : C4StartupDlg(LoadResStr("IDS_DLG_ABOUT"))
{
	UpdateSize();
	const bool fCompact = C4GUI::MenuDesign::IsCompact();
	if (fCompact)
	{
		fCompactLayout = true;
		CStdFont &rUseFont = C4Application::Instance().GraphicsResource.TextFont;
		C4Rect rcClient = GetContainedClientRect();
		C4GUI::ComponentAligner caMain(rcClient, 0, 0, true);
		const int32_t iButtonsH = 64;
		const int32_t iTrademarkH = rUseFont.GetLineHeight();
		C4GUI::ComponentAligner caBottom(caMain.GetFromBottom(iButtonsH+iTrademarkH), 0, 0, false);
		C4Rect rcButtons = caBottom.GetFromTop(iButtonsH);
		C4Rect rcTrademark = caBottom.GetAll();
		EmplaceElement<C4GUI::Label>("'Clonk' is a registered trademark of Matthes Bender.", rcTrademark);
		const int32_t iButtonW = (rcButtons.Wdt-2*8)/3;
		const int32_t iButtonY = rcButtons.y + (iButtonsH == 64 ? (rcButtons.Hgt-52)/2 : 0);
		C4Rect rcHomepage(rcButtons.x, iButtonY, iButtonW, 52);
		C4Rect rcPrivacy(rcButtons.x+(rcButtons.Wdt-iButtonW)/2, iButtonY, iButtonW, 52);
		C4Rect rcLegal(rcButtons.x+rcButtons.Wdt-iButtonW, iButtonY, iButtonW, 52);
		auto *btn = EmplaceElement<C4GUI::CallbackButton<C4StartupAboutDlg>>(GetHomepageCaption(), rcHomepage, &C4StartupAboutDlg::OnHomepageBtn);
		btn->SetToolTip(GetHomepageToolTip());
		btn = EmplaceElement<C4GUI::CallbackButton<C4StartupAboutDlg>>(LoadResStr("IDS_BTN_PRIVACY"), rcPrivacy, &C4StartupAboutDlg::OnPrivacyBtn);
		btn->SetToolTip(LoadResStr("IDS_DESC_PRIVACY"));
		btn = EmplaceElement<C4GUI::CallbackButton<C4StartupAboutDlg>>(LoadResStr("IDS_DLG_DISPLAYLEGALNOTICE"), rcLegal, &C4StartupAboutDlg::OnLegalBtn);
		btn->SetToolTip(LoadResStr("IDS_DLGTIP_DISPLAYLEGALNOTICE"));
		C4Rect rcContent = caMain.GetAll();
		auto *pBG = new C4GUI::GroupBox(rcContent);
		pBG->SetColors(0, 0, 0x7f000000);
		AddElement(pBG);
		rcContent = C4Rect(rcContent.x + 10, rcContent.y + 8, rcContent.Wdt - 14, rcContent.Hgt - 16);
		pCreditsScroll = new C4GUI::ListBox(rcContent);
		pCreditsScroll->SetDecoration(false, nullptr, false, false);
		pCreditsScroll->SetSelectionDiabled(true);
		AddElement(pCreditsScroll);
		pCreditsContent = new C4GUI::Window();
		pCreditsContent->SetBounds(C4Rect(0, 0, rcContent.Wdt, rcContent.Hgt));
		pCreditsScroll->AddElement(pCreditsContent);
		pCreditsParent = pCreditsContent;
		const int32_t iContentW = pCreditsContent->GetClientRect().Wdt;
		int32_t y = 0;
		auto drawSection = [&](int title, PersonList &persons)
		{
			C4Rect rc(0, y, iContentW, std::max(80, 4*rUseFont.GetLineHeight()));
			y += DrawPersonList(title, persons, rc)+12;
		};
		drawSection(C4StartupAboutMobileVersions, mobileVersions);
		drawSection(C4StartupAboutEngineAndTools, engineAndTools);
		drawSection(C4StartupAboutScriptingAndContent, scriptingAndContent);
		drawSection(C4StartupAboutAdministration, administration);
		drawSection(C4StartupAboutArtAndContent, artAndContent);
		drawSection(C4StartupAboutMusicAndSound, musicAndSound);
		drawSection(C4StartupAboutContributors, contributors);
		C4Rect rcContentBounds = pCreditsContent->GetBounds();
		rcContentBounds.Hgt = std::max(rcContent.Hgt, y);
		pCreditsContent->SetBounds(rcContentBounds);
		pCreditsScroll->UpdateElementPositions();
	}
	else
	{
	CStdFont &rUseFont = C4Application::Instance().GraphicsResource.TextFont;
	C4Rect rcClient = GetContainedClientRect();

	// bottom line buttons and copyright messages
	C4GUI::ComponentAligner caMain(rcClient, 0,0, true);
	C4GUI::ComponentAligner caButtons(caMain.GetFromBottom(caMain.GetHeight()*1/8), 0,0, false);
	C4GUI::CallbackButton<C4StartupAboutDlg> *btn;
	int32_t iButtonWidth = caButtons.GetInnerWidth() / 4;
	const int32_t iButtonCount = 3;
	AddElement(btn = new C4GUI::CallbackButton<C4StartupAboutDlg>(GetHomepageCaption(), caButtons.GetGridCell(0,iButtonCount,0,1,iButtonWidth,C4GUI_ButtonHgt,true), &C4StartupAboutDlg::OnHomepageBtn));
	btn->SetToolTip(GetHomepageToolTip());
	AddElement(btn = new C4GUI::CallbackButton<C4StartupAboutDlg>(LoadResStr("IDS_BTN_PRIVACY"), caButtons.GetGridCell(1,iButtonCount,0,1,iButtonWidth,C4GUI_ButtonHgt,true), &C4StartupAboutDlg::OnPrivacyBtn));
	btn->SetToolTip(LoadResStr("IDS_DESC_PRIVACY"));
	AddElement(btn = new C4GUI::CallbackButton<C4StartupAboutDlg>(LoadResStr("IDS_DLG_DISPLAYLEGALNOTICE"), caButtons.GetGridCell(2,iButtonCount,0,1,iButtonWidth,C4GUI_ButtonHgt,true), &C4StartupAboutDlg::OnLegalBtn));
	btn->SetToolTip(LoadResStr("IDS_DLGTIP_DISPLAYLEGALNOTICE"));

	EmplaceElement<C4GUI::Label>("'Clonk' is a registered trademark of Matthes Bender.",
		caButtons.GetFromBottom(rUseFont.GetLineHeight()));

	// five lines with the space that the text box leaves between and around them
	const int32_t iMobileHgt = C4Startup::Get()->Graphics.HeadingFont.GetLineHeight() + 4 + 7*rUseFont.GetLineHeight();
	C4Rect rcMobile = caMain.GetFromTop(iMobileHgt);
	DrawPersonList(C4StartupAboutMobileVersions, mobileVersions, rcMobile);
	C4GUI::ComponentAligner caDevelopers(caMain.GetFromTop(caMain.GetHeight() * 1/2), 0,0, false);
	C4GUI::ComponentAligner caContributors(caMain.GetFromTop(caMain.GetHeight()), 0,0, false);
	DrawPersonList(C4StartupAboutEngineAndTools, engineAndTools, caDevelopers.GetFromLeft(caMain.GetWidth()*1/3));
	C4GUI::ComponentAligner caDevelopersCol2(caDevelopers.GetFromLeft(caMain.GetWidth()*1/3), 0,0, false);
	DrawPersonList(C4StartupAboutScriptingAndContent, scriptingAndContent, caDevelopersCol2.GetFromTop(caDevelopers.GetHeight()*2/3));
	DrawPersonList(C4StartupAboutAdministration, administration, caDevelopersCol2.GetFromTop(caDevelopers.GetHeight()*1/3));
	C4GUI::ComponentAligner caDevelopersCol3(caDevelopers.GetFromLeft(caMain.GetWidth()*1/3), 0,0, false);
	DrawPersonList(C4StartupAboutArtAndContent, artAndContent, caDevelopersCol3.GetFromTop(caDevelopers.GetHeight()*2/3));
	DrawPersonList(C4StartupAboutMusicAndSound, musicAndSound, caDevelopersCol3.GetFromTop(caDevelopers.GetHeight()*1/3));

	DrawPersonList(C4StartupAboutContributors, contributors, caContributors.GetFromTop(caContributors.GetHeight()));

	}
	keySaveCredits = std::make_unique<C4KeyBinding>(C4KeyCodeEx(K_S, KEYS_Control), "StartupAboutSaveCredits", KEYSCOPE_Gui,
			new C4GUI::DlgKeyCB<C4StartupAboutDlg>(*this, &C4StartupAboutDlg::SaveCredits), C4CustomKey::PRIO_CtrlOverride);
}

C4StartupAboutDlg::~C4StartupAboutDlg() = default;


int32_t C4StartupAboutDlg::DrawPersonList(int title, PersonList& persons, C4Rect& rect)
{
	static const char *const headings[] = { "Engine and tools", "Scripting and content", "Administration", "Art and content", "Music and sound", "Contributors" };
	const char *heading = title >= 0 && size_t(title) < std::size(headings) ? headings[title] : "";
	if (title == C4StartupAboutMobileVersions) heading = LoadResStr("IDS_ABOUT_MOBILE");
	CStdFont &rUseFont = C4Application::Instance().GraphicsResource.TextFont;
	CStdFont &rHeadingFont = C4Startup::Get()->Graphics.HeadingFont;
	C4GUI::Window *pParent = pCreditsParent ? pCreditsParent : this;
	pParent->AddElement(new C4GUI::Label(heading, rect.x, rect.y, ALeft, C4GUI::MenuDesign::Accent, &rHeadingFont));
	const int32_t iHeadingHgt = rHeadingFont.GetLineHeight() + 4;
	if (fCompactLayout)
	{
		// the whole text, as the list around it scrolls
		int32_t y = rect.y + iHeadingHgt;
		persons.WriteTo([&](const char *line, bool is_heading)
		{
			CStdFont &rFont = is_heading ? rHeadingFont : rUseFont;
			if (is_heading) y += 6;
			auto [text, text_hgt] = rFont.BreakMessage(line, rect.Wdt - 8, true);
			C4Rect rcLine(rect.x, y, rect.Wdt - 8, text_hgt);
			auto *label = new C4GUI::Label(text.c_str(), rcLine, ALeft, is_heading ? C4GUI::MenuDesign::Accent : C4GUI_MessageFontClr, &rFont, false, false);
			pParent->AddElement(label);
			y += text_hgt + 2;
		});
		return y - rect.y;
	}
	rect.y += iHeadingHgt; rect.Hgt -= iHeadingHgt;
	auto textbox = new C4GUI::TextWindow(rect, 0, 0, 0, 100, 4096, "", true, nullptr, 0, true);
	pParent->AddElement(textbox);
	textbox->SetDecoration(false, false, nullptr, true);
	persons.WriteTo([&](const char *line, bool is_heading)
	{
		textbox->AddTextLine(line, is_heading ? &rHeadingFont : &rUseFont, is_heading ? C4GUI::MenuDesign::Accent : C4GUI_MessageFontClr, false, true);
	});
	textbox->UpdateHeight();
	return iHeadingHgt + textbox->GetBounds().Hgt;
}

bool C4StartupAboutDlg::SaveCredits()
{
	std::ofstream credits("Credits.txt", std::ios::out | std::ios::trunc);
	if (!credits)
	{
		GetScreen()->ShowMessageModal("Couldn't open Credits.txt", "Credits", C4GUI::MessageDialog::btnOK, C4GUI::Ico_Error, nullptr);
		return true;
	}

	credits << "<Engine and Tools>\n";
	credits << engineAndTools.ToString();
	
	credits << "\n<Scripting and Content>\n";
	credits << scriptingAndContent.ToString();

	credits << "\n<Art and Content>\n";
	credits << artAndContent.ToString();

	credits << "\n<Music and Sound>\n";
	credits << musicAndSound.ToString();

	credits << "\n<Administration>\n";
	credits << administration.ToString();

	credits << "\n<Mobile Versions>\n";
	credits << mobileVersions.ToString();

	credits << "\n<Special Thanks to Contributors>\n";
	credits << contributors.ToString();

	GetScreen()->ShowMessageModal("Saved to Credits.txt", "Credits", C4GUI::MessageDialog::btnOK, C4GUI::Ico_Notify, nullptr);
	return true;
}

void C4StartupAboutDlg::DoBack()
{
	C4Startup::Get()->SwitchDialog(C4Startup::SDID_Main);
}

void C4StartupAboutDlg::DrawElement(C4TargetFacet &cgo)
{
	if (C4GUI::MenuDesign::IsEnabled(this))
		C4GUI::FullscreenDialog::DrawElement(cgo);
}

void C4StartupAboutDlg::OnHomepageBtn(C4GUI::Control *btn)
{
	// Without a browser, the player can still read the address
	if (!OpenURL(GetHomepageURL()))
		GetScreen()->ShowMessage(FormatString(LoadResStr("IDS_MSG_HOMEPAGEFAILED"), GetHomepageURL()).c_str(), GetHomepageCaption(), C4GUI::Ico_Notify);
}

void C4StartupAboutDlg::OnPrivacyBtn(C4GUI::Control *btn)
{
	// The address depends on the language
	const char *url = LoadResStr("IDS_URL_PRIVACY");
	if (!OpenURL(url))
		GetScreen()->ShowMessage(FormatString(LoadResStr("IDS_MSG_HOMEPAGEFAILED"), url).c_str(), LoadResStr("IDS_BTN_PRIVACY"), C4GUI::Ico_Notify);
}

void C4StartupAboutDlg::OnLegalBtn(C4GUI::Control *btn)
{
	// advance to screen with license notices and whatnot
	C4Startup::Get()->SwitchDialog(C4Startup::SDID_Legal);
}
