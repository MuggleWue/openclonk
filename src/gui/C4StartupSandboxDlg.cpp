/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#include "C4Include.h"
#include "gui/C4StartupSandboxDlg.h"

#include "c4group/C4Components.h"
#include "c4group/C4Group.h"
#include "c4group/C4LangStringTable.h"
#include "c4group/C4Language.h"
#include "config/C4Config.h"
#include "config/C4Reloc.h"
#include "game/C4Application.h"
#include "game/C4Game.h"
#include "graphics/C4Draw.h"
#include "graphics/C4GraphicsResource.h"

namespace
{
constexpr const char *SandboxScenario = "Tutorials.ocf" DirSep "Sandbox.ocs";
constexpr float DescriptionZoom = 0.9f;

// Glass surface that holds the options
class OptionPanel : public C4GUI::Window
{
public:
	OptionPanel(const C4Rect &bounds) { SetBounds(bounds); }

protected:
	int32_t GetMarginTop() override { return 8; }
	int32_t GetMarginBottom() override { return 8; }
	int32_t GetMarginLeft() override { return 16; }
	int32_t GetMarginRight() override { return 8; }

	void DrawElement(C4TargetFacet &cgo) override
	{
		C4GUI::MenuDesign::DrawGlass(cgo.Surface, cgo.TargetX + rcBounds.x, cgo.TargetY + rcBounds.y, rcBounds.Wdt, rcBounds.Hgt, C4GUI::MenuDesign::PanelStrong);
	}
};
}

C4ScenarioParameters C4StartupSandboxDlg::parameters;

// Name of an option and, below it, what the current choice means
class C4StartupSandboxDlg::OptionLabel : public C4GUI::Element
{
public:
	OptionLabel(const C4StartupSandboxDlg &dlg, const C4ScenarioParameterDef &def, const C4Rect &bounds) : dlg(dlg), def(def) { SetBounds(bounds); }

protected:
	void DrawElement(C4TargetFacet &cgo) override
	{
		using namespace C4GUI;
		auto &font = C4Application::Instance().GraphicsResource.TextFont;
		const auto *choice = dlg.GetChoice(def);
		const char *description = choice && !choice->Description.empty() ? choice->Description.c_str() : def.GetDescription();
		auto [text, text_hgt] = font.BreakMessage(description ? description : "", rcBounds.Wdt, false, DescriptionZoom);
		const int32_t x = cgo.TargetX + rcBounds.x;
		const int32_t y = cgo.TargetY + rcBounds.y + std::max(0, (rcBounds.Hgt - font.GetFontHeight() - text_hgt) / 2);
		C4Application::Instance().pDraw->TextOut(def.GetName(), font, 1.0f, cgo.Surface, x, y, MenuDesign::TextPrimary, ALeft, false);
		C4Application::Instance().pDraw->TextOut(text.c_str(), font, DescriptionZoom, cgo.Surface, x, y + font.GetFontHeight(), MenuDesign::TextSecondary, ALeft, false);
	}

private:
	const C4StartupSandboxDlg &dlg;
	const C4ScenarioParameterDef &def;
};

// One of the choices of an option. All of them are visible next to each other.
class C4StartupSandboxDlg::ChoiceButton : public C4GUI::Button
{
public:
	ChoiceButton(const C4StartupSandboxDlg &dlg, const C4ScenarioParameterDef &def, const C4ScenarioParameterDef::Option &option, const C4Rect &bounds)
		: Button("", bounds), dlg(dlg), def(def), option(option)
	{
		if (!option.Description.empty()) SetToolTip(option.Description.c_str());
	}

protected:
	void OnPress() override { parameters.SetValue(def.GetID(), option.Value, false); }

	void DrawElement(C4TargetFacet &cgo) override
	{
		using namespace C4GUI;
		const float x = cgo.TargetX + rcBounds.x, y = cgo.TargetY + rcBounds.y;
		const bool active = dlg.GetChoice(def) == &option;
		const bool highlight = HasDrawFocus() || (fMouseOver && IsInActiveDlg(false));
		MenuDesign::DrawInset(cgo.Surface, x, y, rcBounds.Wdt, rcBounds.Hgt, active || fDown ? MenuDesign::Selection : MenuDesign::ButtonSecondary,
		                      highlight || active ? MenuDesign::Accent : 0x00000000, 12.0f);
		auto &font = C4Application::Instance().GraphicsResource.TextFont;
		const int32_t text_wdt = font.GetTextWidth(option.Name.c_str(), false), room = rcBounds.Wdt - 12;
		const float zoom = text_wdt > room ? std::max(0.7f, float(room) / text_wdt) : 1.0f;
		C4Application::Instance().pDraw->TextOut(option.Name.c_str(), font, zoom, cgo.Surface, x + rcBounds.Wdt / 2, y + (rcBounds.Hgt - font.GetFontHeight() * zoom) / 2,
		                                         active ? 0xffffffff : MenuDesign::TextPrimary, ACenter, false);
	}

private:
	const C4StartupSandboxDlg &dlg;
	const C4ScenarioParameterDef &def;
	const C4ScenarioParameterDef::Option &option;
};

C4StartupSandboxDlg::C4StartupSandboxDlg() : C4StartupDlg(LoadResStrNoAmp("IDS_NAV_SANDBOX"))
{
	UpdateSize();
	LoadScenario();
	const C4Rect client = GetClientRect();
	const int32_t gap = 8;
	const int32_t button_hgt = C4GUI::MenuDesign::TouchTargetHeight(38);

	// Buttons at the bottom
	const int32_t button_y = client.Hgt - button_hgt, back_wdt = std::min<int32_t>(client.Wdt / 3, 160);
	C4Rect back_rect(0, button_y, back_wdt, button_hgt), start_rect(back_wdt + gap, button_y, client.Wdt - back_wdt - gap, button_hgt);
	auto *back = new C4GUI::CallbackButton<C4StartupSandboxDlg>(LoadResStr("IDS_BTN_BACK"), back_rect, &C4StartupSandboxDlg::OnBackBtn);
	back->SetToolTip(LoadResStr("IDS_DLGTIP_BACKMAIN"));
	AddElement(back);
	auto *start = new C4GUI::CallbackButton<C4StartupSandboxDlg>(LoadResStr("IDS_BTN_STARTGAME"), start_rect, &C4StartupSandboxDlg::OnStartBtn);
	AddElement(start);

	// Options above
	auto *panel = new OptionPanel(C4Rect(0, 0, client.Wdt, button_y - gap));
	AddElement(panel);
	auto *list = new C4GUI::ScrollWindow(panel);
	list->SetDecoration(&C4Startup::Get()->Graphics.sfctBookScroll, true);
	list->SetBarOnlyWhenNeeded(true);
	const int32_t list_wdt = panel->GetContainedClientRect().Wdt - C4GUI_ScrollBarWdt, list_hgt = panel->GetContainedClientRect().Hgt;
	const int32_t label_wdt = list_wdt * 2 / 5 - gap, choices_x = list_wdt * 2 / 5, choices_wdt = list_wdt - choices_x;

	std::vector<const C4ScenarioParameterDef *> defs;
	for (size_t i = 0; const auto *def = parameter_defs.GetParameterDefByIndex(i); ++i)
		if (!def->IsAchievement() && def->GetOptionByIndex(1)) // there must be something to choose
			defs.push_back(def);

	// Spread the rows over the panel if there is room
	const int32_t min_row_hgt = C4GUI::MenuDesign::TouchTargetHeight(44);
	const int32_t count = std::max<int32_t>(1, defs.size());
	const int32_t row_gap = C4GUI::MenuDesign::IsCompact() ? 5 : gap;
	const int32_t row_hgt = std::clamp<int32_t>((list_hgt - (count - 1) * row_gap) / count, min_row_hgt, 72);
	int32_t y = 0;
	for (const auto *def : defs)
	{
		list->AddElement(new OptionLabel(*this, *def, C4Rect(0, y, label_wdt, row_hgt)));
		int32_t choices = 0;
		while (def->GetOptionByIndex(choices)) ++choices;
		for (int32_t i = 0; i < choices; ++i)
		{
			const int32_t x1 = (choices_wdt + gap) * i / choices, x2 = (choices_wdt + gap) * (i + 1) / choices - gap;
			list->AddElement(new ChoiceButton(*this, *def, *def->GetOptionByIndex(i), C4Rect(choices_x + x1, y, x2 - x1, row_hgt)));
		}
		y += row_hgt + row_gap;
	}
	list->SetClientHeight(std::max(list->GetBounds().Hgt, y - row_gap));

	SetFocus(start, false);
}

bool C4StartupSandboxDlg::IsSandbox(const std::string &scenario_filename)
{
	const std::string_view name(SandboxScenario);
	return scenario_filename.size() > name.size() && std::string_view(scenario_filename).substr(scenario_filename.size() - name.size()) == name;
}

std::string C4StartupSandboxDlg::FindSandbox()
{
	C4Group group;
	return C4Application::Instance().Reloc.Open(group, SandboxScenario) ? group.GetFullName() : std::string();
}

void C4StartupSandboxDlg::LoadScenario()
{
	C4Group group;
	scenario_filename = FindSandbox();
	if (scenario_filename.empty() || !group.Open(scenario_filename.c_str())) return;
	C4LangStringTable strings;
	C4Application::Instance().Languages.LoadComponentHost(&strings, group, C4CFN_ScriptStringTbl, C4Config::Active().General.LanguageEx.c_str());
	parameter_defs.Load(group, &strings);
}

const C4ScenarioParameterDef::Option *C4StartupSandboxDlg::GetChoice(const C4ScenarioParameterDef &def) const
{
	return def.GetOptionByValue(parameters.GetValueByID(def.GetID(), def.GetDefault()));
}

void C4StartupSandboxDlg::DoBack()
{
	C4Startup::Get()->Navigate(C4Startup::SDID_Main);
}

void C4StartupSandboxDlg::DoStart()
{
	const char *error = nullptr;
	if (scenario_filename.empty())
		error = "IDS_MSG_SANDBOXMISSING";
	else if (!ModuleCount(C4Config::Active().General.Participants))
		error = "IDS_MSG_SANDBOXNOPLAYER";
	if (error)
	{
		GetScreen()->ShowMessage(LoadResStr(error), LoadResStr("IDS_MSG_CANNOTSTARTSCENARIO"), C4GUI::Ico_Error);
		return;
	}
	auto &game = C4Game::Active();
	game.DefinitionFilenames = "Objects.ocd"; // the scenario adds its own
	game.NetworkActive = false;
	game.fLobby = false;
	game.fObserve = false;
	game.StartupScenarioParameters = parameters;
	C4Application::Instance().OpenGame(scenario_filename.c_str());
}
