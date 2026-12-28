/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#include "C4Include.h"
#include "gui/C4HelpDlg.h"

#include "c4group/C4ComponentHost.h"
#include "c4group/C4Components.h"
#include "c4group/C4Language.h"
#include "config/C4Config.h"
#include "config/C4Reloc.h"
#include "game/C4Application.h"
#include "game/C4Game.h"
#include "graphics/C4Draw.h"
#include "graphics/C4GraphicsResource.h"
#include "gui/C4HelpSceneView.h"
#include "network/C4Network2.h"

using namespace C4GUI;

namespace
{
constexpr int32_t gap = 8;
constexpr int32_t picture_size = 160; // of one picture in HelpPictures.png

CStdFont &TextFont() { return C4Application::Instance().GraphicsResource.TextFont; }

StartupSymbol::Type GetSymbol(const std::string &name)
{
	static const std::pair<const char *, StartupSymbol::Type> symbols[] =
	{
		{ "Learn", StartupSymbol::Learn }, { "Paw", StartupSymbol::Paw }, { "Home", StartupSymbol::Home }, { "Cart", StartupSymbol::Cart },
		{ "Tool", StartupSymbol::Tool }, { "Sword", StartupSymbol::Sword }, { "Cube", StartupSymbol::Cube }, { "Leaf", StartupSymbol::Leaf },
		{ "Flag", StartupSymbol::Flag }, { "Save", StartupSymbol::Save },
		{ "Tap", StartupSymbol::Tap }, { "Hold", StartupSymbol::Hold }, { "DragSide", StartupSymbol::DragSide }, { "DragUp", StartupSymbol::DragUp },
		{ "DragDown", StartupSymbol::DragDown }, { "HoldDrag", StartupSymbol::HoldDrag }, { "Stick", StartupSymbol::Stick }, { "Swipe", StartupSymbol::Swipe },
		{ "TwoFingers", StartupSymbol::TwoFingers }, { "ThreeFingers", StartupSymbol::ThreeFingers }
	};
	for (const auto &symbol : symbols)
		if (name == symbol.first) return symbol.second;
	return StartupSymbol::Question;
}

// Text of a single line, shortened to the given width
void DrawLine(C4TargetFacet &cgo, const std::string &text, CStdFont &font, float x, float y, int32_t wdt, uint32_t clr)
{
	std::string shown = text;
	while (!shown.empty() && font.GetTextWidth(shown == text ? text.c_str() : (shown + "...").c_str(), false) > wdt)
	{
		// whole characters only
		while (shown.size() > 1 && (shown.back() & 0xc0) == 0x80) shown.pop_back();
		shown.pop_back();
	}
	if (shown != text) shown += "...";
	C4Application::Instance().pDraw->TextOut(shown.c_str(), font, 1.0f, cgo.Surface, x, y, clr, ALeft, false);
}

// Button on glass that is lit up while its contents are shown
class SelectButton : public Button
{
public:
	SelectButton(const C4Rect &bounds, std::function<void()> action, bool selected) : Button("", bounds), action(std::move(action)), selected(selected) {}
	bool IsSelected() const { return selected; }

protected:
	void OnPress() override { action(); }

	void DrawBackground(C4TargetFacet &cgo, uint32_t color)
	{
		const bool highlight = HasDrawFocus() || (fMouseOver && IsInActiveDlg(false));
		const uint32_t background = selected || fDown ? MenuDesign::Selection : color;
		if (background || highlight)
			MenuDesign::DrawInset(cgo.Surface, cgo.TargetX + rcBounds.x, cgo.TargetY + rcBounds.y, rcBounds.Wdt, rcBounds.Hgt, background,
			                      highlight ? MenuDesign::Accent : 0x00000000, 12.0f);
	}

private:
	std::function<void()> action;
	bool selected;
};

class CategoryButton : public SelectButton
{
public:
	CategoryButton(const C4HelpContent::Category &category, const C4Rect &bounds, std::function<void()> action, bool selected)
		: SelectButton(bounds, std::move(action), selected), category(category) {}

protected:
	void DrawElement(C4TargetFacet &cgo) override
	{
		DrawBackground(cgo, 0);
		const float x = cgo.TargetX + rcBounds.x, y = cgo.TargetY + rcBounds.y, size = 20;
		StartupSymbol::Draw(cgo.Surface, GetSymbol(category.symbol), x + 10, y + (rcBounds.Hgt - size) / 2, size, IsSelected() ? 0xffffffff : MenuDesign::Accent);
		auto &font = TextFont();
		DrawLine(cgo, category.name, font, x + 38, y + (rcBounds.Hgt - font.GetFontHeight()) / 2, rcBounds.Wdt - 42, MenuDesign::TextPrimary);
	}

private:
	const C4HelpContent::Category &category;
};

// Picture and name of an entry
class EntryButton : public SelectButton
{
public:
	EntryButton(const C4HelpDlg &dlg, const C4HelpContent::Entry &entry, const C4HelpContent::Category &category, const std::string &label, const C4Rect &bounds,
	            std::function<void()> action, bool selected, uint32_t color)
		: SelectButton(bounds, std::move(action), selected), dlg(dlg), entry(entry), category(category), label(label), color(color) {}

	static int32_t GetNeededWidth(const std::string &label, int32_t hgt) { return TextFont().GetTextWidth(label.c_str(), false) + hgt + 14; }

protected:
	void DrawElement(C4TargetFacet &cgo) override
	{
		DrawBackground(cgo, color);
		const float x = cgo.TargetX + rcBounds.x, y = cgo.TargetY + rcBounds.y, size = rcBounds.Hgt - 8;
		dlg.DrawPicture(cgo.Surface, entry, category, x + 6, y + 4, size);
		auto &font = TextFont();
		DrawLine(cgo, label, font, x + size + 12, y + (rcBounds.Hgt - font.GetFontHeight()) / 2, rcBounds.Wdt - size - 16, MenuDesign::TextPrimary);
	}

private:
	const C4HelpDlg &dlg;
	const C4HelpContent::Entry &entry;
	const C4HelpContent::Category &category;
	std::string label;
	uint32_t color;
};

class EntryPicture : public Window
{
public:
	EntryPicture(const C4HelpDlg &dlg, const C4HelpContent::Entry &entry, const C4HelpContent::Category &category, const C4Rect &bounds)
		: dlg(dlg), entry(entry), category(category) { SetBounds(bounds); }

protected:
	void DrawElement(C4TargetFacet &cgo) override
	{
		const float x = cgo.TargetX + rcBounds.x, y = cgo.TargetY + rcBounds.y;
		MenuDesign::DrawInset(cgo.Surface, x, y, rcBounds.Wdt, rcBounds.Hgt, MenuDesign::ButtonSecondary, 0x00000000, 14.0f);
		dlg.DrawPicture(cgo.Surface, entry, category, x + 6, y + 6, rcBounds.Wdt - 12);
	}

private:
	const C4HelpDlg &dlg;
	const C4HelpContent::Entry &entry;
	const C4HelpContent::Category &category;
};
}

/* Scrolling area on an inset */

class C4HelpDlg::Panel : public Window
{
public:
	Panel(const C4Rect &bounds)
	{
		SetBounds(bounds);
		scroll = new C4GUI::ScrollWindow(this);
		scroll->SetDecoration(nullptr, true);
	}

	C4GUI::ScrollWindow *GetScroll() const { return scroll; }
	int32_t GetInnerWidth() const { return scroll->GetBounds().Wdt; }
	void SetHeight(int32_t hgt) { scroll->SetClientHeight(std::max(hgt, scroll->GetBounds().Hgt)); }

protected:
	int32_t GetMarginLeft() override { return 6; }
	int32_t GetMarginTop() override { return 6; }
	int32_t GetMarginRight() override { return 2; }
	int32_t GetMarginBottom() override { return 6; }

	void DrawElement(C4TargetFacet &cgo) override
	{
		MenuDesign::DrawInset(cgo.Surface, cgo.TargetX + rcBounds.x, cgo.TargetY + rcBounds.y, rcBounds.Wdt, rcBounds.Hgt, 0x38070b12, 0x00000000, 14.0f);
	}

private:
	C4GUI::ScrollWindow *scroll;
};

/* Dialog */

C4HelpDlg *C4HelpDlg::instance = nullptr;

namespace
{
// Phones: nearly the whole screen. Large screens: as much as is comfortable to read.
C4Rect GetDialogSize()
{
	const C4Rect screen = C4GUI::GetSafeRect();
	const int32_t margin = MenuDesign::IsCompact() ? 8 : 40;
	return C4Rect(0, 0, std::min<int32_t>(screen.Wdt - 2 * margin, 1100), std::min<int32_t>(screen.Hgt - 2 * margin, 760));
}
}

C4HelpDlg::C4HelpDlg() : Dialog(GetDialogSize().Wdt, GetDialogSize().Hgt, LoadResStr("IDS_DLG_HELP"), false)
{
	LoadContent();
	CreatePanels();
	UpdateContents();

	const auto bind = [this](C4KeyCode key, bool forward, const char *name)
	{
		C4CustomKey::CodeList keys;
		keys.emplace_back(key);
		if (C4Config::Active().Controls.GamepadGuiControl)
		{
			if (forward) ControllerKeys::Down(keys); else ControllerKeys::Up(keys);
		}
		return std::make_unique<C4KeyBinding>(keys, name, KEYSCOPE_Gui, new DlgKeyCBEx<C4HelpDlg, int>(*this, forward ? 1 : -1, &C4HelpDlg::KeySelectNeighbor), C4CustomKey::PRIO_CtrlOverride);
	};
	key_previous = bind(K_UP, false, "HelpPreviousEntry");
	key_next = bind(K_DOWN, true, "HelpNextEntry");
}

void C4HelpDlg::CreatePanels()
{
	delete category_panel;
	delete entry_panel;
	delete detail_panel;
	C4Rect area = GetContainedClientRect();
	area = C4Rect(area.x + gap, area.y + 2, area.Wdt - 2 * gap, area.Hgt - 2 - gap);
	const int32_t category_wdt = std::max<int32_t>(150, std::min<int32_t>(area.Wdt / 5, 210)), entry_wdt = std::max<int32_t>(190, std::min<int32_t>(area.Wdt * 27 / 100, 290));
	AddElement(category_panel = new Panel(C4Rect(area.x, area.y, category_wdt, area.Hgt)));
	AddElement(entry_panel = new Panel(C4Rect(area.x + category_wdt + gap, area.y, entry_wdt, area.Hgt)));
	const int32_t detail_x = category_wdt + entry_wdt + 2 * gap;
	AddElement(detail_panel = new Panel(C4Rect(area.x + detail_x, area.y, area.Wdt - detail_x, area.Hgt)));
	update_categories = update_entries = update_details = true;
}

void C4HelpDlg::OnScreenSizeChanged()
{
	const C4Rect size = GetDialogSize();
	SetBounds(C4Rect(rcBounds.x, rcBounds.y, size.Wdt, size.Hgt));
	CreatePanels();
}

C4HelpDlg::~C4HelpDlg()
{
	if (instance == this) instance = nullptr;
}

bool C4HelpDlg::Toggle()
{
	if (instance)
	{
		instance->Close(true);
		return true;
	}
	auto *screen = C4Application::Instance().pGUI;
	return screen && screen->ShowRemoveDlg(instance = new C4HelpDlg());
}

void C4HelpDlg::OnShown()
{
	// Nothing happens to the Clonk while the player is reading. Network games go on for everyone.
	auto &game = C4Game::Active();
	if (game.IsRunning && !C4Application::Instance().isEditor && !C4Application::Instance().Network.isEnabled() && !game.IsPaused())
		paused_game = game.Pause();
}

void C4HelpDlg::OnClosed(bool ok)
{
	if (instance == this) instance = nullptr;
	if (paused_game && C4Game::Active().IsRunning) C4Game::Active().Unpause();
	paused_game = false;
	Dialog::OnClosed(ok); // may delete this
}

void C4HelpDlg::LoadContent()
{
	// The groups are not kept open, neither in the menus nor in the game.
	C4Group system;
	C4ComponentHost facts, texts;
	if (C4Application::Instance().Reloc.Open(system, C4CFN_System))
	{
		facts.Load(system, "Help.txt", "US");
		texts.Load(system, "Help%s.txt", C4Config::Active().General.LanguageEx.c_str());
		if (!texts.GetData()) texts.Load(system, "Help%s.txt", "US");
	}
	content.Load(facts.GetDataBuf(), texts.GetDataBuf());
	if (C4ComponentHost recorded; recorded.Load(system, "HelpScenes.txt", "US")) scenes = C4HelpScene::Load(recorded.GetDataBuf());
	if (content.GetCategories().empty()) LogF("Help: no contents found");
	C4Group graphics;
	if (C4Application::Instance().Reloc.Open(graphics, C4CFN_Graphics) && pictures.GetFace().Load(graphics, "HelpPictures.png", false, true, 0))
		pictures.C4FacetSurface::Set(&pictures.GetFace(), 0, 0, picture_size, picture_size);
}

const C4HelpContent::Category *C4HelpDlg::GetCategory() const
{
	return category < content.GetCategories().size() ? &content.GetCategories()[category] : nullptr;
}

const C4HelpContent::Entry *C4HelpDlg::GetEntry() const
{
	const auto *current = GetCategory();
	return current && entry < current->entries.size() ? &current->entries[entry] : nullptr;
}

void C4HelpDlg::SelectCategory(size_t index)
{
	category = index;
	entry = 0;
	update_categories = update_entries = update_details = true;
}

void C4HelpDlg::SelectEntry(size_t index)
{
	entry = index;
	update_entries = update_details = true;
}

void C4HelpDlg::OpenEntry(const std::string &id)
{
	C4HelpContent::Position position;
	if (!content.Find(id, &position)) return;
	SelectCategory(position.category);
	SelectEntry(position.entry);
}

bool C4HelpDlg::KeySelectNeighbor(int offset)
{
	const auto *current = GetCategory();
	if (!current) return false;
	if (offset < 0 ? entry > 0 : entry + 1 < current->entries.size()) SelectEntry(entry + offset);
	return true;
}

void C4HelpDlg::DrawPicture(C4Surface *surface, const C4HelpContent::Entry &entry, const C4HelpContent::Category &category, float x, float y, float size) const
{
	const int32_t columns = pictures.Surface ? pictures.Surface->Wdt / picture_size : 0;
	if (entry.picture >= 0 && columns)
	{
		C4Facet picture;
		picture.Set(pictures.Surface, (entry.picture % columns) * picture_size, (entry.picture / columns) * picture_size, picture_size, picture_size);
		picture.DrawX(surface, x, y, size, size);
		return;
	}
	const float symbol_size = std::min(size * 0.6f, 48.0f), offset = (size - symbol_size) / 2;
	StartupSymbol::Draw(surface, GetSymbol(entry.symbol.empty() ? category.symbol : entry.symbol), x + offset, y + offset, symbol_size, MenuDesign::Accent);
}

void C4HelpDlg::Draw(C4TargetFacet &cgo)
{
	UpdateContents();
	Dialog::Draw(cgo);
}

void C4HelpDlg::UpdateContents()
{
	// What had the focus may be replaced.
	const bool had_focus = GetFocus() != nullptr;
	if (update_categories) FillCategories();
	if (update_entries) FillEntries();
	if (update_details) FillDetails();
	update_categories = update_entries = update_details = false;
	if (had_focus && !GetFocus()) AdvanceFocus(false);
}

void C4HelpDlg::FillCategories()
{
	auto *scroll = category_panel->GetScroll();
	scroll->ClearChildren();
	const int32_t hgt = MenuDesign::IsCompact() ? 48 : 38, wdt = category_panel->GetInnerWidth();
	int32_t y = 0;
	for (size_t i = 0; i < content.GetCategories().size(); ++i)
	{
		scroll->AddElement(new CategoryButton(content.GetCategories()[i], C4Rect(0, y, wdt, hgt), [this, i]() { SelectCategory(i); }, i == category));
		y += hgt + 2;
	}
	category_panel->SetHeight(y);
	scroll->ScrollRangeInView(int32_t(category) * (hgt + 2), hgt);
}

void C4HelpDlg::FillEntries()
{
	auto *scroll = entry_panel->GetScroll();
	scroll->ClearChildren();
	const auto *current = GetCategory();
	if (!current) return;
	const int32_t hgt = 48, wdt = entry_panel->GetInnerWidth();
	int32_t y = 0;
	for (size_t i = 0; i < current->entries.size(); ++i)
	{
		const auto &shown = current->entries[i];
		scroll->AddElement(new EntryButton(*this, shown, *current, shown.name, C4Rect(0, y, wdt, hgt), [this, i]() { SelectEntry(i); }, i == entry, 0));
		y += hgt + 2;
	}
	entry_panel->SetHeight(y);
	scroll->ScrollRangeInView(int32_t(entry) * (hgt + 2), hgt);
}

void C4HelpDlg::FillDetails()
{
	auto *scroll = detail_panel->GetScroll();
	scroll->ClearChildren();
	scroll->SetScroll(0);
	const auto *current_category = GetCategory();
	const auto *current = GetEntry();
	if (!current) return;
	auto &font = TextFont();
	auto &title_font = C4Application::Instance().GraphicsResource.CaptionFont;
	const int32_t left = 6, wdt = detail_panel->GetInnerWidth() - 2 * left;
	const auto add_text = [&](const std::string &text, int32_t x, int32_t y, int32_t text_wdt, uint32_t clr, CStdFont &text_font)
	{
		auto [broken, hgt] = text_font.BreakMessage(text.c_str(), text_wdt, true);
		scroll->AddElement(new Label(broken.c_str(), C4Rect(x, y, text_wdt, hgt), ALeft, clr, &text_font, false, false));
		return hgt;
	};

	// Picture, name and numbers side by side
	int32_t y = 4, x = left, picture_hgt = 0;
	if (current->picture >= 0)
	{
		picture_hgt = 104;
		scroll->AddElement(new EntryPicture(*this, *current, *current_category, C4Rect(left, y, picture_hgt, picture_hgt)));
		x += picture_hgt + 12;
	}
	int32_t head_y = y + 2;
	head_y += add_text(current->name, x, head_y, left + wdt - x, MenuDesign::TextPrimary, title_font) + 2;
	head_y += add_text(current_category->name, x, head_y, left + wdt - x, MenuDesign::Accent, font) + 4;
	std::string numbers;
	const auto add_number = [&](const char *id, int32_t number)
	{
		if (!number) return;
		if (!numbers.empty()) numbers += "|";
		numbers += FormatString(LoadResStr(id), int(number));
	};
	add_number("IDS_HELP_ENERGY", current->energy);
	add_number("IDS_HELP_FOOD", current->food);
	add_number("IDS_HELP_POWERNEED", current->power_need);
	add_number("IDS_HELP_POWEROUTPUT", current->power_output);
	add_number("IDS_HELP_VALUE", current->value);
	if (!numbers.empty()) head_y += add_text(numbers, x, head_y, left + wdt - x, MenuDesign::TextSecondary, font);
	y = std::max(y + picture_hgt, head_y) + 6;
	if (const auto scene = scenes.find(current->id); scene != scenes.end())
	{
		// Wide enough for large screens, and not so high that the text below is out of sight
		const int32_t scene_wdt = std::min<int32_t>(wdt, 620), scene_hgt = C4HelpSceneView::GetNeededHeight(scene->second, scene_wdt);
		scroll->AddElement(new C4HelpSceneView(scene->second, C4Rect(left + (wdt - scene_wdt) / 2, y, scene_wdt, scene_hgt)));
		y += scene_hgt + 6;
	}
	y += 4;

	std::string text = current->text;
	// The controls depend on the device.
	if (current->id == "Basics_Controls") text += std::string("||") + LoadResStr(MenuDesign::IsTouch() ? "IDS_MSG_TOUCHHELP" : "IDS_HELP_KEYS");
	y += add_text(text, left, y, wdt, MenuDesign::TextPrimary, font) + 12;

	// Links to other entries
	const auto add_links = [&](const char *title, const std::vector<std::pair<std::string, int32_t>> &links)
	{
		if (links.empty()) return;
		y += add_text(LoadResStr(title), left, y, wdt, MenuDesign::Accent, font) + 4;
		const int32_t hgt = MenuDesign::IsCompact() ? 48 : 38;
		int32_t link_x = left;
		for (const auto &link : links)
		{
			C4HelpContent::Position position;
			const auto *target = content.Find(link.first, &position);
			if (!target) continue;
			const std::string label = link.second ? FormatString("%d x %s", int(link.second), target->name.c_str()) : target->name;
			const int32_t link_wdt = std::min<int32_t>(EntryButton::GetNeededWidth(label, hgt), wdt);
			if (link_x > left && link_x + link_wdt > left + wdt)
			{
				link_x = left;
				y += hgt + 6;
			}
			scroll->AddElement(new EntryButton(*this, *target, content.GetCategories()[position.category], label, C4Rect(link_x, y, link_wdt, hgt),
				[this, id = link.first]() { OpenEntry(id); }, false, MenuDesign::ButtonSecondary));
			link_x += link_wdt + 6;
		}
		y += hgt + 12;
	};
	const auto add_ids = [&](const char *title, const std::vector<std::string> &ids)
	{
		std::vector<std::pair<std::string, int32_t>> links;
		for (const auto &id : ids) links.emplace_back(id, 0);
		add_links(title, links);
	};
	add_links("IDS_HELP_COST", current->cost);
	add_ids("IDS_HELP_MADEIN", current->made_in);
	add_ids("IDS_HELP_PRODUCTS", current->products);
	add_ids("IDS_HELP_USEDFOR", current->used_for);
	add_ids("IDS_HELP_SEE", current->see);
	detail_panel->SetHeight(y);
}
