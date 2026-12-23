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
// Startup screen for non-parameterized engine start: Options dialog

#include "C4Include.h"
#include <deque>
#include <sstream>
#include <tuple>
#include "config/C4Config.h"
#include "game/C4PerformanceMonitor.h"
#include "game/C4Game.h"
#include "c4group/C4Language.h"
#include "C4ForbidLibraryCompilation.h"
#include "gui/C4StartupOptionsDlg.h"

#include "game/C4Application.h"
#include "graphics/C4Draw.h"
#include "graphics/C4GraphicsResource.h"
#include "gui/C4MouseControl.h"
#include "gui/C4KeyboardInput.h"
#include "gui/C4StartupMainDlg.h"
#include "lib/C4Log.h"
#include "network/C4Network2.h"
#include "platform/C4GamePadCon.h"
#include "platform/PlatformAbstraction.h"

#include "graphics/C4DrawGL.h"

namespace
{
	// label text with a trailing colon
	std::string FormLabelText(const char *szText)
	{
		std::string text = szText ? szText : "";
		while (!text.empty() && text.back() == ' ') text.pop_back();
		if (!text.empty() && text.back() != ':') text += ':';
		return text;
	}

	// Lays out a form on an options page: section headings, then rows of a label and a control
	class FormLayout
	{
		C4GUI::Window *pPage;
		CStdFont *pFont;
		int32_t x, y, wdt, label_wdt;
		bool fFirst = true;
		bool fStackLabels;
	public:
		FormLayout(C4GUI::Window *pPage, CStdFont *pFont, int32_t x, int32_t y, int32_t wdt, int32_t label_wdt, bool fContinued = false, bool fStackLabels = false)
			: pPage(pPage), pFont(pFont), x(x), y(y), wdt(wdt), label_wdt(label_wdt), fFirst(!fContinued), fStackLabels(fStackLabels && label_wdt > 0) {}

		int32_t GetY() const { return y; }
		void SetY(int32_t new_y) { y = new_y; }
		int32_t GetX() const { return x; }
		int32_t GetWidth() const { return wdt; }
		int32_t GetLabelWidth() const { return fStackLabels ? 0 : label_wdt; }
		void Gap(int32_t hgt) { y += hgt; }

		// width of a label column that fits all given label texts
		static int32_t LabelWidth(CStdFont *pFont, std::initializer_list<const char *> labels)
		{
			int32_t max_wdt = 80;
			for (const char *label : labels)
			{
				int32_t w = 0, h = 0;
				pFont->GetTextExtent(FormLabelText(label).c_str(), w, h, true);
				max_wdt = std::max(max_wdt, w);
			}
			return max_wdt + C4GUI_FormLabelSpacing;
		}

		void Section(const char *szTitle)
		{
			if (!fFirst) y += 2*C4GUI_FormRowSpacing;
			C4Rect rc(x, y, wdt, C4Startup::Get()->Graphics.BookFontCapt.GetFontHeight() + 5);
			auto *pHeading = new C4GUI::GroupBox(rc);
			pHeading->SetFont(&C4Startup::Get()->Graphics.BookFontCapt);
			pHeading->SetTitle(szTitle);
			pHeading->SetFormStyle();
			pPage->AddElement(pHeading);
			y += pHeading->GetMarginTop();
			fFirst = false;
		}

		// row with a label on the left; returns the area of the control
		C4Rect Row(const char *szLabel, const char *szToolTip = nullptr, int32_t control_wdt = -1, int32_t hgt = 0)
		{
			if (hgt <= 0) hgt = C4GUI::MenuDesign::FormFieldHeight();
			if (szLabel)
			{
				const int32_t font_hgt = pFont->GetFontHeight();
				const int32_t label_y = fStackLabels ? y : y + (hgt - font_hgt)/2;
				auto *pLabel = new C4GUI::Label(FormLabelText(szLabel).c_str(), C4Rect(x, label_y, fStackLabels ? wdt : label_wdt, font_hgt), ALeft, C4StartupFontClr, pFont, false, false);
				if (szToolTip) pLabel->SetToolTip(szToolTip);
				pPage->AddElement(pLabel);
				if (fStackLabels) y += font_hgt + 2;
			}
			const int32_t control_label_wdt = fStackLabels ? 0 : label_wdt;
			const int32_t avail_wdt = wdt - control_label_wdt;
			C4Rect rc(x + control_label_wdt, y, control_wdt < 0 ? avail_wdt : std::min(control_wdt, avail_wdt), hgt);
			y += hgt + C4GUI_FormRowSpacing;
			fFirst = false;
			return rc;
		}

		// row for a checkbox; indented to the control column if fIndent
		C4Rect CheckRow(bool fIndent)
		{
			const int32_t indent = fIndent && !fStackLabels ? label_wdt : 0;
			C4Rect rc(x + indent, y, wdt - indent, std::max<int32_t>(C4GUI::MenuDesign::FormFieldHeight(), std::max<int32_t>(C4GUI_FormCheckSize + 4, pFont->GetFontHeight())));
			y += rc.Hgt + C4GUI_FormRowSpacing;
			fFirst = false;
			return rc;
		}

		C4Rect CustomRow(int32_t hgt)
		{
			C4Rect rc(x, y, wdt, hgt);
			y += hgt + C4GUI_FormRowSpacing;
			fFirst = false;
			return rc;
		}
	};

	class OptionsPage
	{
		C4GUI::Window *pPage;
		C4GUI::ScrollWindow *pScroll;
	public:
		OptionsPage(C4GUI::Window *pParent, bool fCompact) : pPage(pParent), pScroll(nullptr)
		{
			if (!fCompact) return;
			const C4Rect rc = pParent->GetContainedClientRect();
			pScroll = new C4GUI::ScrollWindow(pParent);
			pScroll->SetDecoration(nullptr, true);
			pScroll->SetClientHeight(rc.Hgt);
			pPage = pScroll;
		}

		C4GUI::Window *Get() const { return pPage; }
		C4Rect GetClientRect() const { return pPage->GetContainedClientRect(); }
		void Finish(int32_t iContentHeight)
		{
			if (pScroll) pScroll->SetClientHeight(std::max(pScroll->GetBounds().Hgt, iContentHeight));
		}
	};

	C4GUI::ComboBox *NewFormCombo(const C4Rect &rc, CStdFont *pFont)
	{
		auto *pCombo = new C4GUI::ComboBox(rc);
		pCombo->SetFont(pFont);
		pCombo->SetFormStyle();
		return pCombo;
	}

	// checkbox width needed for a caption in form style
	int32_t FormCheckWidth(CStdFont *pFont, const char *szCaption)
	{
		int32_t w = 0, h = 0;
		pFont->GetTextExtent(szCaption, w, h, true);
		return C4GUI_FormCheckSize + C4GUI_FormFieldPadding + w + 4;
	}

	// Page that lists the installed version and all previous ones. Their release notes can be folded out.
	class VersionSheet : public C4GUI::Tabular::Sheet
	{
	private:
		struct Entry { C4GUI::Button *header; C4GUI::Label *text; int32_t text_hgt; bool open; };

		class Header : public C4GUI::Button
		{
		public:
			Header(const char *title, const C4Rect &bounds, VersionSheet *page, size_t index) : Button(title, bounds), page(page), index(index) {}
		protected:
			bool IsFocusOnClick() override { return true; }
			void OnPress() override { page->Toggle(index); }
			void DrawElement(C4TargetFacet &cgo) override
			{
				using namespace C4GUI;
				const bool open = page->entries[index].open;
				const float x = cgo.TargetX + rcBounds.x, y = cgo.TargetY + rcBounds.y;
				MenuDesign::DrawInset(cgo.Surface, x, y, rcBounds.Wdt, rcBounds.Hgt, open || fDown ? MenuDesign::Selection : MenuDesign::ButtonSecondary,
				                      HasDrawFocus() || fMouseOver ? MenuDesign::Accent : 0x00000000);
				// arrow: to the right when folded, down when open
				const float cx = x + 20, cy = y + rcBounds.Hgt / 2.0f;
				const float dx1 = open ? -5 : -3, dy1 = open ? -3 : -5, dx2 = open ? 0 : 3, dy2 = open ? 3 : 0, dx3 = open ? 5 : -3, dy3 = open ? -3 : 5;
				DrawFormStroke(cgo.Surface, cx + dx1, cy + dy1, cx + dx2, cy + dy2, 2, MenuDesign::Accent);
				DrawFormStroke(cgo.Surface, cx + dx2, cy + dy2, cx + dx3, cy + dy3, 2, MenuDesign::Accent);
				auto &heading_font = C4Startup::Get()->Graphics.HeadingFont;
				auto &font = C4Application::Instance().GraphicsResource.TextFont;
				C4Application::Instance().pDraw->TextOut(sText.c_str(), heading_font, 1.0f, cgo.Surface, x + 38, y + (rcBounds.Hgt - heading_font.GetFontHeight()) / 2, MenuDesign::TextPrimary, ALeft, false);
				// The first entry is this version
				if (!index)
					C4Application::Instance().pDraw->TextOut(LoadResStr("IDS_MSG_VERSIONINSTALLED"), font, 1.0f, cgo.Surface, x + rcBounds.Wdt - 14, y + (rcBounds.Hgt - font.GetFontHeight()) / 2, MenuDesign::Accent, ARight, false);
			}
		private:
			VersionSheet *page;
			size_t index;
		};

		C4GUI::ScrollWindow *pScroll{nullptr};
		std::vector<Entry> entries;
		int32_t iTop{0};

		void Toggle(size_t index)
		{
			entries[index].open = !entries[index].open;
			UpdateLayout();
			// Show as much as possible of what was folded out, but always the version
			const C4Rect &header = entries[index].header->GetBounds();
			if (entries[index].open) pScroll->ScrollRangeInView(header.y, std::min(header.Hgt + entries[index].text_hgt + 16, pScroll->GetBounds().Hgt));
		}

		void UpdateLayout()
		{
			int32_t y = iTop;
			for (auto &entry : entries)
			{
				C4Rect rc = entry.header->GetBounds();
				rc.y = y;
				entry.header->SetBounds(rc);
				y += rc.Hgt + 8;
				entry.text->SetVisibility(entry.open);
				if (!entry.open) continue;
				rc = entry.text->GetBounds();
				rc.y = y;
				entry.text->SetBounds(rc);
				y += entry.text_hgt + 16;
			}
			pScroll->SetClientHeight(std::max(pScroll->GetBounds().Hgt, y));
		}

	public:
		VersionSheet(const char *title) : Sheet(title, C4Rect(0, 0, 10, 10)) {}

		// Called when the final size is known
		void CreateContents()
		{
			const auto notes = C4Startup::GetReleaseNotes();
			auto &font = C4Application::Instance().GraphicsResource.TextFont;
			auto &heading_font = C4Startup::Get()->Graphics.HeadingFont;
			const C4Rect area = GetContainedClientRect();
			pScroll = new C4GUI::ScrollWindow(this);
			pScroll->SetDecoration(&C4Startup::Get()->Graphics.sfctBookScroll, true);
			pScroll->SetClientHeight(area.Hgt);
			const int32_t x = 12, wdt = pScroll->GetContainedClientRect().Wdt - 2 * x, hgt = C4GUI::MenuDesign::TouchTargetHeight(36);
			int32_t y = 8;
			pScroll->AddElement(new C4GUI::Label(LoadResStr("IDS_DLG_VERSIONHISTORY"), C4Rect(x, y, wdt, heading_font.GetLineHeight()), ALeft, C4GUI::MenuDesign::Accent, &heading_font, false, false));
			y += heading_font.GetLineHeight() + 4;
			auto [info, info_hgt] = font.BreakMessage(LoadResStr("IDS_MSG_VERSIONHISTORY"), wdt, true);
			pScroll->AddElement(new C4GUI::Label(info.c_str(), C4Rect(x, y, wdt, info_hgt), ALeft, C4GUI::MenuDesign::TextSecondary, &font, false, false));
			iTop = y + info_hgt + 10;
			for (size_t i = 0; i < notes.size(); ++i)
			{
				auto *header = new Header(notes[i].title.c_str(), C4Rect(x, 0, wdt, hgt), this, i);
				auto [text, text_hgt] = font.BreakMessage(notes[i].text.c_str(), wdt - 38 - 12, true);
				auto *label = new C4GUI::Label(text.c_str(), C4Rect(x + 38, 0, wdt - 38 - 12, text_hgt), ALeft, C4GUI::MenuDesign::TextPrimary, &font, false, false);
				entries.push_back({header, label, text_hgt, i == 0});
				pScroll->AddElement(header);
				pScroll->AddElement(label);
			}
			UpdateLayout();
		}
	};

	// Page that shows the log or the log of network games and lets it be saved and deleted
	class LogSheet : public C4GUI::Tabular::Sheet
	{
	private:
		enum class Filter { All, Errors, Performance, Network };

		class FilterButton : public C4GUI::Button
		{
		public:
			FilterButton(const char *text, const C4Rect &bounds, LogSheet *page, Filter filter) : Button(text, bounds), page(page), filter(filter) {}
		protected:
			void OnPress() override { page->SetFilter(filter); }
			void DrawElement(C4TargetFacet &cgo) override
			{
				using namespace C4GUI;
				const float x = cgo.TargetX + rcBounds.x, y = cgo.TargetY + rcBounds.y;
				const bool active = page->filter == filter;
				MenuDesign::DrawInset(cgo.Surface, x, y, rcBounds.Wdt, rcBounds.Hgt, active || fDown ? MenuDesign::Selection : MenuDesign::ButtonSecondary,
				                      HasDrawFocus() || fMouseOver ? MenuDesign::Accent : 0x00000000, rcBounds.Hgt / 2.0f);
				auto &font = C4Application::Instance().GraphicsResource.TextFont;
				C4Application::Instance().pDraw->TextOut(sText.c_str(), font, 1.0f, cgo.Surface, x + rcBounds.Wdt / 2, y + (rcBounds.Hgt - font.GetFontHeight()) / 2,
				                                         active ? 0xffffffff : MenuDesign::TextPrimary, ACenter, true);
			}
		private:
			LogSheet *page;
			Filter filter;
		};

		C4GUI::TextWindow *pLogText{nullptr};
		C4GUI::Label *pSummary{nullptr};
		Filter filter{Filter::All};

		static bool Contains(const std::string &line, std::initializer_list<const char *> texts)
		{
			return std::any_of(texts.begin(), texts.end(), [&line](const char *text) { return line.find(text) != std::string::npos; });
		}

		enum class Kind { Normal, Crash, Error, Drop, Performance, NetworkGame };
		static Kind GetKind(const std::string &line, bool network)
		{
			// (names of players and files could look like something else)
			if (network) return Contains(line, {C4NetworkLog::TagProblem}) ? Kind::Error : Contains(line, {C4NetworkLog::GameStart}) ? Kind::NetworkGame : Kind::Normal;
			if (Contains(line, {"[CRASH]", "Caught signal", "[Android runtime crash]"})) return Kind::Crash;
			if (Contains(line, {C4PerformanceMonitor::TagDrop})) return Kind::Drop;
			if (Contains(line, {C4PerformanceMonitor::TagSummary})) return Kind::Performance;
			if (Contains(line, {"ERROR", "Error", "error:", "WARNING", "Warning", "FATAL", "Exception", "Fehler", "failed"})) return Kind::Error;
			return Kind::Normal;
		}

		void Reload()
		{
			auto &font = C4Application::Instance().GraphicsResource.TextFont;
			const auto add_line = [&](const std::string &text, uint32_t clr) { pLogText->AddTextLine(text.empty() ? " " : text.c_str(), &font, clr, false, false); };
			pLogText->ClearText(false);
			const bool network = filter == Filter::Network;
			const std::string log = (network ? NetworkLog().GetContents() : GetLogContents()).value_or(std::string());
			// The numbers are of the whole file, but only the end of it is shown.
			constexpr size_t max_display_size = 96 * 1024;
			struct Line { std::string text; Kind kind; };
			std::deque<Line> lines;
			size_t shown_size = 0;
			bool truncated = false, in_details = false;
			int32_t crashes = 0, errors = 0, drops = 0, network_games = 0;
			std::istringstream stream(log);
			for (std::string text; std::getline(stream, text); )
			{
				if (!text.empty() && text.back() == '\r') text.pop_back();
				Kind kind = GetKind(text, network);
				// what follows a crash without a time belongs to it: stack trace
				const bool has_time = text.size() > 9 && text[0] == '[' && text[3] == ':' && text[6] == ':';
				if (has_time) in_details = false;
				if (kind == Kind::Crash)
				{
					// The note at the next start is about the same crash.
					if (!Contains(text, {"Details are above"})) ++crashes;
					in_details = !has_time;
				}
				else if (in_details) kind = Kind::Crash;
				else if (kind == Kind::Error) ++errors;
				else if (kind == Kind::NetworkGame) ++network_games;
				else if (kind == Kind::Drop && !Contains(text, {"drop ended"})) ++drops;
				if (filter == Filter::Errors && kind != Kind::Crash && kind != Kind::Error) continue;
				if (filter == Filter::Performance && kind != Kind::Drop && kind != Kind::Performance) continue;
				shown_size += text.size();
				lines.push_back({std::move(text), kind});
				while (shown_size > max_display_size)
				{
					shown_size -= lines.front().text.size();
					lines.pop_front();
					truncated = true;
				}
			}
			if (truncated) add_line(LoadResStr("IDS_MSG_LOGTRUNCATED"), C4GUI::MenuDesign::TextSecondary);
			if (lines.empty()) add_line(LoadResStr(network ? "IDS_MSG_NETLOGEMPTY" : log.empty() ? "IDS_MSG_LOGEMPTY" : "IDS_MSG_LOGNOENTRIES"), C4GUI::MenuDesign::TextSecondary);
			for (const auto &line : lines)
				add_line(line.text, line.kind == Kind::Crash ? 0xffff8a80 : line.kind == Kind::Error ? 0xffffb4a8 : line.kind == Kind::Drop ? 0xffffd479 :
				         line.kind == Kind::Performance || line.kind == Kind::NetworkGame ? 0xff9fd0ff : 0xffe0e6ee);
			// at the end, as this is what is seen first
			if (network) add_line(LoadResStr("IDS_MSG_NETLOGINFO"), C4GUI::MenuDesign::TextSecondary);
			pLogText->UpdateHeight();
			pLogText->ScrollToBottom();
			const int size = int((log.size() + 1023) / 1024);
			if (network) pSummary->SetText(FormatString(LoadResStr("IDS_MSG_NETLOGSUMMARY"), int(network_games), int(errors), size).c_str(), false);
			else pSummary->SetText(FormatString(LoadResStr("IDS_MSG_LOGSUMMARY"), int(crashes), int(errors), int(drops), size).c_str(), false);
		}

		static C4NetworkLog &NetworkLog() { return C4Application::Instance().Network.NetLog; }

		void SetFilter(Filter to_filter) { filter = to_filter; Reload(); }

		void OnReloadBtn(C4GUI::Control *) { Reload(); }

		void OnDeleteBtn(C4GUI::Control *)
		{
			if (!GetScreen()->ShowMessageModal(LoadResStr(filter == Filter::Network ? "IDS_MSG_NETLOGDELETE" : "IDS_MSG_LOGDELETE"), LoadResStr("IDS_DLG_LOG"), C4GUI::MessageDialog::btnYesNo, C4GUI::Ico_Confirm)) return;
			if (!(filter == Filter::Network ? NetworkLog().Clear() : ClearLog()))
				GetScreen()->ShowMessageModal(LoadResStr("IDS_MSG_LOGDELETEERROR"), LoadResStr("IDS_DLG_LOG"), C4GUI::MessageDialog::btnOK, C4GUI::Ico_Error);
			Reload();
		}

		void OnExportBtn(C4GUI::Control *)
		{
			const std::string path = filter == Filter::Network ? C4NetworkLog::GetPath() : GetLogFilePath();
			if (filter == Filter::Network && !FileExists(path.c_str()))
			{
				GetScreen()->ShowMessageModal(LoadResStr("IDS_MSG_NETLOGEMPTY"), LoadResStr("IDS_DLG_LOG"), C4GUI::MessageDialog::btnOK, C4GUI::Ico_Notify);
				return;
			}
			std::string target;
			if (!ExportLogFile(path.c_str(), &target))
				GetScreen()->ShowMessageModal(LoadResStr("IDS_MSG_LOGEXPORTERROR"), LoadResStr("IDS_DLG_LOG"), C4GUI::MessageDialog::btnOK, C4GUI::Ico_Error);
			else if (!target.empty())
				GetScreen()->ShowMessageModal(FormatString(LoadResStr("IDS_MSG_LOGEXPORTSUCCESS"), target.c_str()).c_str(), LoadResStr("IDS_DLG_LOG"), C4GUI::MessageDialog::btnOK, C4GUI::Ico_Notify);
		}

	protected:
		void OnShown(bool by_user) override { if (pLogText) Reload(); }

	public:
		LogSheet(const char *title) : Sheet(title, C4Rect(0, 0, 10, 10)) {}

		// Called when the final size is known
		void CreateContents()
		{
			const int32_t gap = 8, hgt = C4GUI::MenuDesign::TouchTargetHeight(36);
			auto &font = C4Application::Instance().GraphicsResource.TextFont;
			C4Rect area = GetContainedClientRect();
			area.x += gap; area.y += gap; area.Wdt -= 2 * gap; area.Hgt -= 2 * gap;
			const auto button_width = [&](const char *text)
			{
				std::string shown = text; uint32_t hotkey;
				C4GUI::ExpandHotkeyMarkup(shown, hotkey);
				return font.GetTextWidth(shown.c_str(), true) + 28;
			};
			int32_t x = area.x;
			const std::pair<const char *, Filter> filters[] = {{"IDS_LOG_ALL", Filter::All}, {"IDS_LOG_ERRORS", Filter::Errors}, {"IDS_LOG_PERFORMANCE", Filter::Performance}, {"IDS_LOG_NETWORK", Filter::Network}};
			for (const auto &[id, value] : filters)
			{
				const int32_t wdt = button_width(LoadResStr(id));
				AddElement(new FilterButton(LoadResStr(id), C4Rect(x, area.y, wdt, hgt), this, value));
				x += wdt + 4;
			}
			// Actions at the right, or in a row at the bottom if they do not fit
			const std::tuple<const char *, const char *, void (LogSheet::*)(C4GUI::Control *)> actions[] = {
				{"IDS_BTN_LOGDELETE", "IDS_DLGTIP_LOGDELETE", &LogSheet::OnDeleteBtn},
				{"IDS_BTN_LOGEXPORT", "IDS_DLGTIP_LOGEXPORT", &LogSheet::OnExportBtn},
				{"IDS_BTN_RELOAD", "IDS_DLGTIP_LOGRELOAD", &LogSheet::OnReloadBtn}};
			int32_t actions_wdt = 0;
			for (const auto &action : actions) actions_wdt += button_width(LoadResStr(std::get<0>(action))) + gap;
			const bool one_row = x + actions_wdt <= area.x + area.Wdt;
			const int32_t actions_y = one_row ? area.y : area.y + area.Hgt - hgt;
			int32_t right = area.x + area.Wdt;
			for (const auto &[id, tip, callback] : actions)
			{
				const int32_t wdt = button_width(LoadResStr(id));
				C4Rect bounds(right - wdt, actions_y, wdt, hgt);
				auto *button = new C4GUI::CallbackButton<LogSheet>(LoadResStr(id), bounds, callback, this);
				button->SetToolTip(LoadResStr(tip));
				AddElement(button);
				right -= wdt + gap;
			}
			int32_t y = area.y + hgt + gap;
			AddElement(pSummary = new C4GUI::Label("", C4Rect(area.x + 6, y, area.Wdt - 12, font.GetFontHeight()), ALeft, C4GUI::MenuDesign::TextSecondary, &font, false, false));
			y += font.GetFontHeight() + 4;
			C4Rect text_area(area.x, y, area.Wdt, area.y + area.Hgt - y - (one_row ? 0 : hgt + gap));
			AddElement(pLogText = new C4GUI::TextWindow(text_area, 0, 0, 0, 100000, 1024*1024, "", false, nullptr, 0, false));
			pLogText->SetDecoration(false, false, &C4Startup::Get()->Graphics.sfctBookScroll, true);
		}
	};
}

// ------------------------------------------------
// --- C4StartupOptionsDlg::SmallButton

void C4StartupOptionsDlg::SmallButton::DrawElement(C4TargetFacet &cgo)
{
	// form style button: field with the label in the accent color
	CStdFont &rUseFont = C4Startup::Get()->Graphics.BookFont;
	const float x0 = cgo.TargetX + rcBounds.x, y0 = cgo.TargetY + rcBounds.y;
	const bool fHighlight = fEnabled && (HasDrawFocus() || (fMouseOver && IsInActiveDlg(false)));
	const C4GUI::FormColors &colors = C4GUI::GetFormColors(C4GUI::FormVariant::Strong);
	C4GUI::DrawFormField(cgo.Surface, x0, y0, rcBounds.Wdt, rcBounds.Hgt, colors, fHighlight, fDown);
	const int32_t iTxtOff = fDown ? 1 : 0;
	C4Application::Instance().pDraw->TextOut(sText.c_str(), rUseFont, 1.0f, cgo.Surface, x0 + rcBounds.Wdt/2.0f + iTxtOff, y0 + (rcBounds.Hgt - rUseFont.GetFontHeight())/2 + iTxtOff, C4GUI::MenuDesign::TextColor(fEnabled ? colors.button_text : 0xff8f7f5f, this), ACenter, true);
}

int32_t C4StartupOptionsDlg::SmallButton::GetDefaultButtonHeight()
{
	return C4GUI::MenuDesign::FormFieldHeight();
}


// ------------------------------------------------
// --- C4StartupOptionsDlg::ResChangeConfirmDlg

C4StartupOptionsDlg::ResChangeConfirmDlg::ResChangeConfirmDlg()
		: C4GUI::Dialog(C4GUI_MessageDlgWdt, 100 /* will be resized */, LoadResStr("IDS_MNU_SWITCHRESOLUTION"), false)
{
	// update-timer
	C4Application::Instance().Add(this);
	// An independant group of fourteen highly trained apes and one blind lawnmower have determined
	//  that twelve seconds is just right for normal people
	iResChangeSwitchTime = 12;
	// However, some people need more time
	// Those can be identified by their configuration settings
	if (SEqualNoCase(C4Config::Active().GetRegistrationData("Nick"), "flgr")) iResChangeSwitchTime *= 10;
	// get positions
	C4GUI::ComponentAligner caMain(GetClientRect(), C4GUI_DefDlgIndent, C4GUI_DefDlgIndent, true);
	// place icon
	C4Rect rcIcon = caMain.GetFromLeft(C4GUI_IconWdt); rcIcon.Hgt = C4GUI_IconHgt;
	C4GUI::Icon *pIcon = new C4GUI::Icon(rcIcon, C4GUI::Ico_Confirm); AddElement(pIcon);
	// place message labels
	// use text with line breaks
	auto [sMsgBroken, iMsgHeight] = C4Application::Instance().GraphicsResource.TextFont.BreakMessage(LoadResStr("IDS_MNU_SWITCHRESOLUTION_LIKEIT"), caMain.GetInnerWidth(), true);
	C4GUI::Label *pLblMessage = new C4GUI::Label(sMsgBroken.c_str(), caMain.GetFromTop(iMsgHeight), ACenter, C4GUI_MessageFontClr, &C4Application::Instance().GraphicsResource.TextFont, false);
	AddElement(pLblMessage);
	std::tie(sMsgBroken, iMsgHeight) = C4Application::Instance().GraphicsResource.TextFont.BreakMessage(FormatString(LoadResStr("IDS_MNU_SWITCHRESOLUTION_UNDO"),
	             (int)iResChangeSwitchTime).c_str(),
	             caMain.GetInnerWidth(), true);
	pOperationCancelLabel = new C4GUI::Label(sMsgBroken.c_str(), caMain.GetFromTop(iMsgHeight), ACenter, C4GUI_MessageFontClr, &C4Application::Instance().GraphicsResource.TextFont, false, false);
	AddElement(pOperationCancelLabel);
	// place buttons
	C4GUI::ComponentAligner caButtonArea(caMain.GetFromTop(C4GUI_ButtonAreaHgt), 0,0);
	int32_t iButtonCount = 2;
	C4Rect rcBtn = caButtonArea.GetCentered(iButtonCount*C4GUI_DefButton2Wdt+(iButtonCount-1)*C4GUI_DefButton2HSpace, C4GUI_ButtonHgt);
	rcBtn.Wdt = C4GUI_DefButton2Wdt;
	// Yes
	C4GUI::Button *pBtnYes = new C4GUI::YesButton(rcBtn);
	AddElement(pBtnYes);
	rcBtn.x += C4GUI_DefButton2Wdt+C4GUI_DefButton2HSpace;
	// No
	C4GUI::Button *pBtnNo = new C4GUI::NoButton(rcBtn);
	AddElement(pBtnNo);
	// initial focus on abort button, to prevent accidental acceptance of setting by "blind" users
	SetFocus(pBtnNo, false);
	// resize to actually needed size
	SetClientSize(GetClientRect().Wdt, GetClientRect().Hgt - caMain.GetHeight());
}

C4StartupOptionsDlg::ResChangeConfirmDlg::~ResChangeConfirmDlg()
{
	C4Application::Instance().Remove(this);
}

void C4StartupOptionsDlg::ResChangeConfirmDlg::OnSec1Timer()
{
	// timer ran out? Then cancel dlg
	if (!--iResChangeSwitchTime)
	{
		Close(false); return;
	}
	// update timer label
	std::string sTimerText = std::get<0>(C4Application::Instance().GraphicsResource.TextFont.BreakMessage(FormatString(LoadResStr("IDS_MNU_SWITCHRESOLUTION_UNDO"),
	                                       (int)iResChangeSwitchTime).c_str(),
	                                       pOperationCancelLabel->GetBounds().Wdt, true));
	pOperationCancelLabel->SetText(sTimerText.c_str());
}

// ------------------------------------------------
// --- C4StartupOptionsDlg::KeySelDialog

C4StartupOptionsDlg::KeySelDialog::KeySelDialog(const C4PlayerControlAssignment *assignment, const C4PlayerControlAssignmentSet *assignment_set)
	: C4GUI::MessageDialog(GetDlgMessage(assignment, assignment_set).c_str(), LoadResStr("IDS_MSG_DEFINEKEY"), C4GUI::MessageDialog::btnAbort | C4GUI::MessageDialog::btnReset, GetDlgIcon(assignment_set), C4GUI::MessageDialog::dsRegular),
		key(KEY_Undefined), assignment(assignment), assignment_set(assignment_set)
{
	const uint32_t KEYS_Allmod = KEYS_Shift | KEYS_Control | KEYS_Alt;
	C4CustomKey::CodeList keys;
	static_assert(KEYS_None == 0, "");
	for (uint32_t k = KEYS_None; k <= KEYS_Allmod; k++) {
		if (~KEYS_Allmod & k) // There is some efficient bit-twiddling (k = KEYS_Allmod & (k - KEYS_Allmod) instead of k++), but I figure that's overkill. (Relies on (defined) unsigned overflow)
			continue;
		keys.emplace_back(KEY_Any, k);
	}
	KeyListeners = std::make_unique<C4KeyBinding>(
		keys,
		"DefineKey",
		KEYSCOPE_Gui,
		new C4GUI::DlgKeyCBPassKey<C4StartupOptionsDlg::KeySelDialog>(
			*this,
			&C4StartupOptionsDlg::KeySelDialog::KeyDown,
			&C4StartupOptionsDlg::KeySelDialog::KeyUp
		),
		C4CustomKey::PRIO_PlrControl
	);
}

std::string C4StartupOptionsDlg::KeySelDialog::GetDlgMessage(const C4PlayerControlAssignment *assignment, const C4PlayerControlAssignmentSet *assignment_set)
{
	// compose message asking for key, gamepad button and/or mouse button depending on used control set
	if (!assignment || !assignment_set) return "err";
	std::string result_string;
	if (assignment_set->HasGamepad())
		result_string = FormatString(LoadResStr("IDS_MSG_PRESSBTN"), assignment->GetGUIName(C4Game::Active().PlayerControlDefs));
	else
		result_string = FormatString(LoadResStr("IDS_MSG_PRESSKEY"), assignment->GetGUIName(C4Game::Active().PlayerControlDefs));
	const char *ctrl_desc = assignment->GetGUIDesc(C4Game::Active().PlayerControlDefs);

	if (ctrl_desc && *ctrl_desc)
	{
		result_string += "||";
		result_string += ctrl_desc;
	}
	return result_string;
}

C4GUI::Icons C4StartupOptionsDlg::KeySelDialog::GetDlgIcon(const C4PlayerControlAssignmentSet *assignment_set)
{
	if (!assignment_set) return C4GUI::Ico_Error;
	if (assignment_set->HasGamepad()) return C4GUI::Ico_Gamepad;
	return C4GUI::Ico_Keyboard;
}

void C4StartupOptionsDlg::KeySelDialog::MouseInput(C4GUI::CMouse& rMouse, int32_t iButton, int32_t iX, int32_t iY, uint32_t dwKeyParam)
{
	// Original action
	C4GUI::MessageDialog::MouseInput(rMouse, iButton, iX, iY, dwKeyParam);

	// Find out to where the input was made (code duplication with C4GUI::Window::MouseInput)
	// get client pos
	C4Rect &rcClientRect = GetClientRect(), &rcBounds = GetBounds();
	iX -= rcClientRect.x - rcBounds.x; iY -= rcClientRect.y - rcBounds.y;
	// forward to topmost child element
	for (Element *pChild = pLast; pChild; pChild = pChild->GetPrev())
		if (pChild->fVisible && pChild->GetBounds().Contains(iX, iY))
		{
			if (dynamic_cast<C4GUI::Label*>(pChild))
				break;
			else
				return;
		}
	// Only process the input event if the user certainly didn't click a button or anything...

	if (iButton == C4MC_Button_None) // mouse got moved
		return;
	bool down;
	auto key = C4KeyCodeEx::FromC4MC(0 /* FIXME: more mice! */, iButton, dwKeyParam, &down);
	KeyPress(key, down);
}

bool C4StartupOptionsDlg::KeySelDialog::KeyPress(const C4KeyCodeEx &key, bool fDown)
{
	// safety
	if (!assignment || !assignment_set) return false;
	// check if key is valid for this set
	if (Key_IsGamepad(key.Key))
	{
		if (!assignment_set->HasGamepad()) return false;
	}
	else if (Key_IsMouse(key.Key))
	{
		if (!assignment_set->HasMouse()) return false;
	}
	else
	{
		if (!assignment_set->HasKeyboard()) return false;
	}
	// FIXME: There doesn't seem to be any kind of KEY_IsModifier function…
	if ((KEY_IsModifier(key.Key) &&  fDown) ||
	   (!KEY_IsModifier(key.Key) && !fDown))
		return false;
	// okay, use it
	this->key=key;
	Close(true);
	return true;
}


// ------------------------------------------------
// --- C4StartupOptionsDlg::ControlConfigListBox::ControlAssignmentLabel

C4StartupOptionsDlg::ControlConfigListBox::ControlAssignmentLabel::ControlAssignmentLabel(class C4PlayerControlAssignment *assignment, class C4PlayerControlAssignmentSet *assignment_set, const C4Rect &bounds)
	: C4GUI::Label("", bounds, ALeft, 0xffffffff, nullptr, false, false, true), assignment(assignment), assignment_set(assignment_set)
{
	UpdateAssignmentString();
}

void C4StartupOptionsDlg::ControlConfigListBox::ControlAssignmentLabel::MouseInput(C4GUI::CMouse &rMouse, int32_t iButton, int32_t iX, int32_t iY, uint32_t dwKeyParam)
	{
	// left-click to change key
	if (iButton == C4MC_Button_LeftDown && assignment)
	{
		if(!assignment->IsGUIDisabled())
		{
			auto dlg = std::make_unique<KeySelDialog>(assignment, assignment_set);
			dlg->SetDelOnClose(false);
			bool success = GetScreen()->ShowModalDlg(dlg.get(), false);
			C4KeyCodeEx key = dlg->GetKeyCode();
			dlg.reset();
			if (success)
			{
				// dialog closed by pressing a key or by the Reset button (in which case, key==KEY_Undefined)
				// assign new config
				C4StartupOptionsDlg::ControlConfigListBox::SetUserKey(assignment_set, assignment, key);
				UpdateAssignmentString();
			}
		}
	}
	// inherited
	Element::MouseInput(rMouse, iButton, iX, iY, dwKeyParam);
	}

void C4StartupOptionsDlg::ControlConfigListBox::ControlAssignmentLabel::UpdateAssignmentString()
{
	// assignment label text from assigned key
	C4KeyCodeEx key(0);
	if (assignment)
	{
		SetText(assignment->GetKeysAsString(true, false).c_str());
	}
	else
	{
		SetText("");
	}
	uint32_t color = C4GUI_CaptionFontClr;
	if (assignment)
	{
		if(assignment->IsGUIDisabled())
			color = C4GUI_InactCaptionFontClr;
		else if(assignment->IsKeyChanged())
			color = C4GUI_Caption2FontClr;
	}
	SetColor(color);
}

// ------------------------------------------------
// --- C4StartupOptionsDlg::ControlConfigListBox::ListItem

C4StartupOptionsDlg::ControlConfigListBox::ListItem::ListItem(ControlConfigListBox *parent_list, class C4PlayerControlAssignment *assignment, class C4PlayerControlAssignmentSet *assignment_set, bool has_extra_spacing)
	: C4GUI::Window(), assignment_label(nullptr), has_extra_spacing(has_extra_spacing)
{
	int32_t margin = 2;
	// adding to listbox will size the element horizontally and move to proper position
	int32_t height = C4Application::Instance().GraphicsResource.TextFont.GetLineHeight() + 2 * margin;
	if (C4GUI::MenuDesign::IsCompact()) height = std::max<int32_t>(height, 48);
	SetBounds(C4Rect(0,0,42,height));
	parent_list->InsertElement(this, nullptr);
	int32_t name_col_width = GetBounds().Wdt * 2/3;
	// child elements: two labels for two columns
	const char *gui_name = assignment->GetGUIName(C4Game::Active().PlayerControlDefs);
	const char *gui_desc = assignment->GetGUIDesc(C4Game::Active().PlayerControlDefs);
	C4GUI::Label *name_label = new C4GUI::Label(gui_name ? gui_name : "?undefined?", margin, margin);
	C4Rect assignment_label_bounds = C4Rect(name_col_width + margin, margin, GetBounds().Wdt - name_col_width - margin, GetBounds().Hgt - 2 * margin);
	assignment_label = new ControlAssignmentLabel(assignment, assignment_set, assignment_label_bounds);
	AddElement(name_label);
	AddElement(assignment_label);
	if (gui_desc && *gui_desc) SetToolTip(gui_desc);
}


// ------------------------------------------------
// --- C4StartupOptionsDlg::ControlConfigListBox

C4StartupOptionsDlg::ControlConfigListBox::ControlConfigListBox(const C4Rect &rcBounds, class C4PlayerControlAssignmentSet *set)
	: C4GUI::ListBox(rcBounds), set(nullptr)
{
	SetAssignmentSet(set);
}

void C4StartupOptionsDlg::ControlConfigListBox::SetAssignmentSet(class C4PlayerControlAssignmentSet *new_set)
{
	set = new_set;
	// clear previous elements
	if (pClientWindow) pClientWindow->ClearChildren();
	// populate with new assignments
	if (set)
	{
		C4PlayerControlAssignment *assignment;
		
		std::vector<C4PlayerControlAssignment *> grouped_assignments;
		for (int32_t i=0; (assignment = set->GetAssignmentByIndex(i)); ++i)
			grouped_assignments.push_back(assignment);

		std::stable_sort(grouped_assignments.begin(),grouped_assignments.end(),&C4StartupOptionsDlg::ControlConfigListBox::sort_by_group);

		int32_t current_group = 0;
		for (auto & grouped_assignment : grouped_assignments)
		{
			assignment = grouped_assignment;
			bool first_element_of_group = assignment->GetGUIGroup() > current_group;
			current_group = assignment->GetGUIGroup();
			// only show assignments of GUI-named controls
			const char *gui_name = assignment->GetGUIName(C4Game::Active().PlayerControlDefs);
			if (gui_name && *gui_name)
			{
				ListItem *element = new ListItem(this, assignment, set, first_element_of_group);
				AddElement(element);
			}
		}
	}
}

void C4StartupOptionsDlg::ControlConfigListBox::SetUserKey(class C4PlayerControlAssignmentSet *assignment_set, class C4PlayerControlAssignment *assignment, C4KeyCodeEx &key)
{
	// change key in the specified assignment set to the specified value
	// also changes config values so change is kept after restart
	// safety
	if (!assignment || !assignment_set) return;
	class C4PlayerControlAssignmentSet *config_set = C4Config::Active().Controls.UserSets.GetSetByName(assignment_set->GetName());
	// change key
	if (key.Key == KEY_Undefined)
	{
		// reset to default
		assignment->ResetKeyToInherited();
		// also reset in config
		if (config_set)
		{
			config_set->RemoveAssignmentByControlName(assignment->GetControlName());
			if (!config_set->GetAssignmentByIndex(0))
			{
				// if config set is empty, no overrides exist and the set can be deleted (unless it's a custom config set)
				if (C4Game::Active().PlayerControlDefaultAssignmentSets.GetSetByName(config_set->GetName()))
				{
					C4Config::Active().Controls.UserSets.RemoveSetByName(assignment_set->GetName());
				}
			}
		}
	}
	else
	{
		// set to specified value
		assignment->SetKey(key);
		// also set in config
		if (!config_set) config_set = C4Config::Active().Controls.UserSets.CreateEmptySetByTemplate(*assignment_set);
		C4PlayerControlAssignment *config_assignment = config_set->GetAssignmentByControlName(assignment->GetControlName());
		if (!config_assignment) config_assignment = config_set->CreateAssignmentForControl(assignment->GetControlName());
		config_assignment->SetKey(key);
		// check for duplicates. Allow them in principle because they can be used with priorities
		// however, do warn because usually it may be unintended
		// Just deleting the old assignments is also usually undesirable, because half of the time a newbi changes a control and creates a conflict,
		// they may want to change the key they just assigned to something else instead
		C4PlayerControlAssignment *other_assignment;
		for (int32_t i = 0; (other_assignment = assignment_set->GetAssignmentByIndex(i)); ++i)
			if (other_assignment != assignment)
				if (other_assignment->GetTriggerKey() == key)
				{
					const char *gui_name = other_assignment->GetGUIName(C4Game::Active().PlayerControlDefs);
					// only warn for assignable keys, because other keys are typically derived from the settable keys
					if (gui_name && *gui_name)
					{
						C4Application::Instance().pGUI->ShowMessage(FormatString(LoadResStr("IDS_MSG_DEFINEKEYDUPLICATE"), key.ToString(true, false).c_str(), gui_name).c_str(), LoadResStr("IDS_MSG_DEFINEKEY"), C4GUI::Ico_Error);
					}
				}

	}
}

// ------------------------------------------------
// --- C4StartupOptionsDlg::ControlConfigArea

C4StartupOptionsDlg::ControlConfigArea::ControlConfigArea(const C4Rect &rcArea, int32_t iHMargin, int32_t iVMargin, bool fGamepad, C4StartupOptionsDlg *pOptionsDlg)
		: C4GUI::Window(), fGamepad(fGamepad), pOptionsDlg(pOptionsDlg), pGUICtrl(nullptr)
{
	CStdFont *pUseFontSmall = &(C4Startup::Get()->Graphics.BookSmallFont);
	SetBounds(rcArea);
	C4GUI::ComponentAligner caArea(rcArea, iHMargin, iVMargin, true);
	// get number of control sets to be configured
	C4PlayerControlAssignmentSets &assignment_sets = C4Game::Active().PlayerControlUserAssignmentSets;
	iMaxControlSets = std::max<size_t>(assignment_sets.GetSetCount(),1u); // do not devide by zero
	ppKeyControlSetBtns.resize(iMaxControlSets);
	// top line buttons to select control configuration
	C4Facet fctCtrlDefPic = C4Application::Instance().GraphicsResource.fctKeyboard; // 
	int32_t iCtrlSetWdt = caArea.GetWidth() - caArea.GetHMargin()*2;
	int32_t iCtrlSetHMargin = 5, iCtrlSetVMargin = 5;
	int32_t iCtrlSetBtnWdt = Clamp<int32_t>((iCtrlSetWdt - iMaxControlSets*iCtrlSetHMargin*2) / iMaxControlSets, 5, fctCtrlDefPic.Wdt);
	int32_t iCtrlSetBtnHgt = fctCtrlDefPic.GetHeightByWidth(iCtrlSetBtnWdt);
	if (C4GUI::MenuDesign::IsCompact()) iCtrlSetBtnHgt = std::max<int32_t>(iCtrlSetBtnHgt, 48);
	if (C4GUI::MenuDesign::IsCompact())
	{
		// wide buttons with the picture and the name side by side
		iCtrlSetBtnHgt = 48;
		iCtrlSetBtnWdt = std::max<int32_t>(2*iCtrlSetBtnHgt, iCtrlSetWdt/iMaxControlSets - 8);
	}
	iCtrlSetHMargin = (iCtrlSetWdt - iCtrlSetBtnWdt*iMaxControlSets) / (iMaxControlSets*2);
	C4GUI::ComponentAligner caKeyboardSetSel(caArea.GetFromTop(2*iCtrlSetVMargin+iCtrlSetBtnHgt), iCtrlSetHMargin, iCtrlSetVMargin);
	const char *szCtrlSetHotkeys = "1234567890"; /* 2do */
	uint32_t i;
	for (i = 0; i < assignment_sets.GetSetCount(); ++i)
	{
		C4PlayerControlAssignmentSet *assignment_set = assignment_sets.GetSetByIndex(i);
		char cCtrlSetHotkey = 0;
		if (i <= strlen(szCtrlSetHotkeys)) cCtrlSetHotkey = szCtrlSetHotkeys[i];
		C4GUI::CallbackButton<C4StartupOptionsDlg::ControlConfigArea, C4GUI::IconButton> *pBtn = new C4GUI::CallbackButton<C4StartupOptionsDlg::ControlConfigArea, C4GUI::IconButton>(C4GUI::Ico_None, caKeyboardSetSel.GetFromLeft(iCtrlSetBtnWdt), cCtrlSetHotkey, &C4StartupOptionsDlg::ControlConfigArea::OnCtrlSetBtn, this);
		C4Facet fctCtrlPic = assignment_set->GetPicture();
		pBtn->SetFacet(fctCtrlPic);
		AddElement(ppKeyControlSetBtns[i] = pBtn);
		pBtn->SetText(assignment_set->GetGUIName());
		pBtn->SetFont(pUseFontSmall, C4StartupFontClr);
		pBtn->SetToolTip(LoadResStr("IDS_DLGTIP_CHANGECTRL"));
	}
	iSelectedCtrlSet = 0;
	caArea.ExpandTop(caArea.GetVMargin());
	EmplaceElement<C4GUI::HorizontalLine>(caArea.GetFromTop(2), C4GUI_FormRuleClr, 0x00000000);
	caArea.ExpandTop(caArea.GetVMargin());
	control_list = new ControlConfigListBox(caArea.GetFromLeft(caArea.GetInnerWidth()), nullptr);
	AddElement(control_list);

	UpdateCtrlSet();
}

void C4StartupOptionsDlg::ControlConfigArea::OnCtrlSetBtn(C4GUI::Control *btn)
{
	// select Ctrl set of pressed btn
	int i;
	for (i = 0; i < iMaxControlSets; ++i)
		if (btn == ppKeyControlSetBtns[i])
		{
			iSelectedCtrlSet = i;
			break;
		}
	// update shown keys
	UpdateCtrlSet();
}

void C4StartupOptionsDlg::ControlConfigArea::UpdateCtrlSet()
{
	// selected keyboard set btn gets a highlight
	int i;
	for (i = 0; i < iMaxControlSets; ++i)
		ppKeyControlSetBtns[i]->SetHighlight(i == iSelectedCtrlSet);
	// update list
	control_list->SetAssignmentSet(C4Game::Active().PlayerControlUserAssignmentSets.GetSetByIndex(iSelectedCtrlSet));
}

void C4StartupOptionsDlg::ControlConfigArea::OnResetKeysBtn(C4GUI::Control *btn)
{
	// default keys and axis reset
	C4Config::Active().Controls.ResetKeys();
	UpdateCtrlSet();
}

void C4StartupOptionsDlg::ControlConfigArea::OnGUIGamepadCheckChange(C4GUI::Element *pCheckBox)
{
	// same as before?
	bool fChecked = ((C4GUI::CheckBox *)(pCheckBox))->GetChecked();
	if (fChecked == !!C4Config::Active().Controls.GamepadGuiControl) return;
	// reflect change
	C4Config::Active().Controls.GamepadGuiControl = fChecked;
	C4Application::Instance().pGUI->UpdateGamepadGUIControlEnabled();
	pOptionsDlg->RecreateDialog(false);
}



// ------------------------------------------------
// --- C4StartupOptionsDlg::NetworkPortConfig

C4StartupOptionsDlg::NetworkPortConfig::NetworkPortConfig(const C4Rect &rcBounds, const char *szName, int32_t *pConfigValue, int32_t iDefault)
		: C4GUI::Window(), pConfigValue(pConfigValue)
{
	// ctor: "Active" checkbox and port field side by side (the name is shown in the label column of the form)
	CStdFont *pUseFont = &(C4Startup::Get()->Graphics.BookFont);
	SetBounds(rcBounds);
	bool fEnabled = (*pConfigValue != -1);
	const char *szText = LoadResStr("IDS_CTL_ACTIVE");
	const int32_t iCheckWdt = FormCheckWidth(pUseFont, szText);
	pEnableCheck = new C4GUI::CheckBox(C4Rect(0, 0, iCheckWdt, rcBounds.Hgt), szText, fEnabled);
	pEnableCheck->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
	pEnableCheck->SetFormStyle();
	pEnableCheck->SetOnChecked(new C4GUI::CallbackHandler<C4StartupOptionsDlg::NetworkPortConfig>(this, &C4StartupOptionsDlg::NetworkPortConfig::OnEnabledCheckChange));
	AddElement(pEnableCheck);
	int32_t iEditWdt = 0, iEditHgt = 0;
	pUseFont->GetTextExtent("000000", iEditWdt, iEditHgt, false);
	iEditWdt += 2*C4GUI_FormFieldPadding;
	pPortEdit = new C4GUI::Edit(C4Rect(iCheckWdt + C4GUI_FormFieldPadding, 0, std::min<int32_t>(iEditWdt, rcBounds.Wdt - iCheckWdt - C4GUI_FormFieldPadding), rcBounds.Hgt), true);
	pPortEdit->SetFont(pUseFont);
	pPortEdit->SetFormStyle();
	pPortEdit->InsertText(FormatString("%d", fEnabled ? ((int) *pConfigValue) : (int) iDefault).c_str(), false);
	pPortEdit->SetMaxText(10); // 65535 is five characters long - but allow some more for easier editing
	pPortEdit->SetVisibility(fEnabled);
	AddElement(pPortEdit);
}

void C4StartupOptionsDlg::NetworkPortConfig::OnEnabledCheckChange(C4GUI::Element *pCheckBox)
{
	pPortEdit->SetVisibility(pEnableCheck->GetChecked());
}

void C4StartupOptionsDlg::NetworkPortConfig::SavePort()
{
	*pConfigValue=GetPort();
}

int32_t C4StartupOptionsDlg::NetworkPortConfig::GetPort()
{
	// controls to config
	if (!pEnableCheck->GetChecked())
		return -1;
	else
		return atoi(pPortEdit->GetText());
}

bool C4StartupOptionsDlg::NetworkPortConfig::GetControlSize(int *piWdt, int *piHgt)
{
	CStdFont *pUseFont = &(C4Startup::Get()->Graphics.BookFont);
	// get size needed for control
	if (piWdt)
	{
		const char *szText = LoadResStr("IDS_CTL_ACTIVE");
		if (!C4GUI::CheckBox::GetStandardCheckBoxSize(piWdt, piHgt, szText, pUseFont)) return false;
		*piWdt *= 2;
	}
	if (piHgt) *piHgt = C4GUI::Edit::GetCustomEditHeight(pUseFont) + pUseFont->GetLineHeight()+2*4;
	return true;
}


// ------------------------------------------------
// --- C4StartupOptionsDlg::NetworkServerAddressConfig

C4StartupOptionsDlg::NetworkServerAddressConfig::NetworkServerAddressConfig(const C4Rect &rcBounds, const char *szName, int32_t *piConfigEnableValue, std::string *szConfigAddressValue, int iTabWidth)
		: C4GUI::Window(), piConfigEnableValue(piConfigEnableValue), szConfigAddressValue(szConfigAddressValue)
{
	// ctor
	CStdFont *pUseFont = &(C4Startup::Get()->Graphics.BookFont);
	SetBounds(rcBounds);
	const int32_t iFieldHgt = C4GUI::MenuDesign::FormFieldHeight();
	const bool fStack = C4GUI::MenuDesign::IsCompact() && rcBounds.Wdt < 600 && rcBounds.Hgt >= 2*iFieldHgt+4;
	C4Rect rcCheck, rcAddress;
	if (fStack)
	{
		rcCheck = C4Rect(0, 0, rcBounds.Wdt, iFieldHgt);
		rcAddress = C4Rect(0, iFieldHgt+4, rcBounds.Wdt, std::max(0, rcBounds.Hgt-iFieldHgt-4));
	}
	else
	{
		const int32_t iCheckW = std::max(0, std::min(iTabWidth, rcBounds.Wdt));
		rcCheck = C4Rect(0, 0, iCheckW, rcBounds.Hgt);
		rcAddress = C4Rect(iCheckW+C4GUI_FormFieldPadding, 0, std::max(0, rcBounds.Wdt-iCheckW-C4GUI_FormFieldPadding), rcBounds.Hgt);
	}
	pEnableCheck = new C4GUI::CheckBox(rcCheck, szName, !!*piConfigEnableValue);
	pEnableCheck->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
	pEnableCheck->SetFormStyle();
	pEnableCheck->SetOnChecked(new C4GUI::CallbackHandler<C4StartupOptionsDlg::NetworkServerAddressConfig>(this, &C4StartupOptionsDlg::NetworkServerAddressConfig::OnEnabledCheckChange));
	AddElement(pEnableCheck);
	pAddressEdit = new C4GUI::Edit(rcAddress, true);
	pAddressEdit->SetFont(pUseFont);
	pAddressEdit->SetFormStyle();
	pAddressEdit->InsertText(szConfigAddressValue->c_str(), false);
	pAddressEdit->SetMaxText(CFG_MaxString);
	pAddressEdit->SetVisibility(!!*piConfigEnableValue);
	AddElement(pAddressEdit);
}

void C4StartupOptionsDlg::NetworkServerAddressConfig::OnEnabledCheckChange(C4GUI::Element *pCheckBox)
{
	// warn about using alternate servers
	if (pEnableCheck->GetChecked())
	{
		GetScreen()->ShowMessage(LoadResStr("IDS_NET_NOOFFICIALLEAGUE"), LoadResStr("IDS_NET_QUERY_MASTERSRV"), C4GUI::Ico_Notify, &C4Config::Active().Startup.HideMsgNoOfficialLeague);
	}
	// callback when checkbox is ticked
	pAddressEdit->SetVisibility(pEnableCheck->GetChecked());
}

void C4StartupOptionsDlg::NetworkServerAddressConfig::Save2Config()
{
	// controls to config
	*piConfigEnableValue = pEnableCheck->GetChecked();
	*szConfigAddressValue = pAddressEdit->GetText();
}

bool C4StartupOptionsDlg::NetworkServerAddressConfig::GetControlSize(int *piWdt, int *piHgt, int *piTabPos, const char *szForText)
{
	CStdFont *pUseFont = &(C4Startup::Get()->Graphics.BookFont);
	int iWdt=120;
	C4GUI::CheckBox::GetStandardCheckBoxSize(&iWdt, piHgt, szForText, pUseFont);
	int32_t iEdtWdt=120, iEdtHgt=24;
	pUseFont->GetTextExtent("sorgentelefon@treffpunktclonk.net", iEdtWdt, iEdtHgt, false);
	if (piWdt) *piWdt = iWdt+iEdtWdt+2;
	if (piTabPos) *piTabPos = iWdt+2;
	if (piHgt) *piHgt = C4GUI::Edit::GetCustomEditHeight(pUseFont)+2*2;
	return true;
}

C4StartupOptionsDlg::NetworkModDatabaseServerAddressConfig::NetworkModDatabaseServerAddressConfig(const C4Rect &rcBounds, const char *szName, int32_t *piConfigEnableValue, std::string *szConfigAddressValue, int iTabWidth)
	: NetworkServerAddressConfig(rcBounds, szName, piConfigEnableValue, szConfigAddressValue, iTabWidth)
{

}

void C4StartupOptionsDlg::NetworkModDatabaseServerAddressConfig::OnEnabledCheckChange(C4GUI::Element *pCheckBox)
{
	// callback when checkbox is ticked
	pAddressEdit->SetVisibility(pEnableCheck->GetChecked());
}

// ------------------------------------------------
// --- C4StartupOptionsDlg::BoolConfig

C4StartupOptionsDlg::BoolConfig::BoolConfig(const C4Rect &rcBounds, const char *szName, bool *pbVal, int32_t *piVal, bool fInvert, int32_t *piRestartChangeCfgVal)
		: C4GUI::CheckBox(rcBounds, szName, fInvert != (pbVal ? *pbVal : !!*piVal)), pbVal(pbVal), fInvert(fInvert), piVal(piVal), piRestartChangeCfgVal(piRestartChangeCfgVal)
{
	SetOnChecked(new C4GUI::CallbackHandler<BoolConfig>(this, &BoolConfig::OnCheckChange));
}

void C4StartupOptionsDlg::BoolConfig::OnCheckChange(C4GUI::Element *pCheckBox)
{
	if (pbVal) *pbVal = (GetChecked() != fInvert);
	if (piVal) *piVal = (GetChecked() != fInvert);
	if (piRestartChangeCfgVal) GetScreen()->ShowMessage(LoadResStr("IDS_MSG_RESTARTCHANGECFG"), GetText(),
		    C4GUI::Ico_Notify, piRestartChangeCfgVal);
}

// ------------------------------------------------
// --- C4StartupOptionsDlg::EditConfig

C4StartupOptionsDlg::EditConfig::EditConfig(const C4Rect &rcBounds, const char *szName, ValidatedStringBase *psConfigVal, int32_t *piConfigVal, bool fMultiline)
		: C4GUI::LabeledEdit(rcBounds, szName, fMultiline, psConfigVal ? psConfigVal->c_str() : nullptr, &(C4Startup::Get()->Graphics.BookFont), C4StartupFontClr), psConfigVal(psConfigVal), piConfigVal(piConfigVal)
{
	// ctor
	GetEdit()->SetFormStyle();
	if (piConfigVal) SetIntVal(*piConfigVal);
	GetEdit()->SetMaxText(CFG_MaxString);
}

void C4StartupOptionsDlg::EditConfig::Save2Config()
{
	// controls to config
	if (psConfigVal)
		psConfigVal->CopyValidated(GetEdit()->GetText());
	if (piConfigVal)
		*piConfigVal = GetIntVal();
}

bool C4StartupOptionsDlg::EditConfig::GetControlSize(int *piWdt, int *piHgt, const char *szForText, bool fMultiline)
{
	CStdFont *pUseFont = &(C4Startup::Get()->Graphics.BookFont);
	typedef C4GUI::LabeledEdit BaseEdit;
	return BaseEdit::GetControlSize(piWdt, piHgt, szForText, pUseFont, fMultiline);
}

// ------------------------------------------------
// --- C4StartupOptionsDlg

C4StartupOptionsDlg::C4StartupOptionsDlg() : C4StartupDlg(LoadResStrNoAmp("IDS_DLG_OPTIONS"))
{
	// ctor
	UpdateSize();
	const bool fCompact = C4GUI::MenuDesign::IsCompact(), fTouch = C4GUI::MenuDesign::IsTouch();
	bool fSmall = fCompact || (GetClientRect().Wdt < 750);
	CStdFont *pUseFont = &(C4Startup::Get()->Graphics.BookFont);

	// key bindings
	C4CustomKey::CodeList keys;
	keys.emplace_back(K_BACK); keys.emplace_back(K_LEFT);
	pKeyBack = std::make_unique<C4KeyBinding>(keys, "StartupOptionsBack", KEYSCOPE_Gui,
	                            new C4GUI::DlgKeyCB<C4StartupOptionsDlg>(*this, &C4StartupOptionsDlg::KeyBack), C4CustomKey::PRIO_Dlg);
	keys.clear();
	keys.emplace_back(K_F3); // overloading global toggle with higher priority here, so a new name is required
	pKeyToggleMusic = std::make_unique<C4KeyBinding>(keys, "OptionsMusicToggle", KEYSCOPE_Gui,
	                                   new C4GUI::DlgKeyCB<C4StartupOptionsDlg>(*this, &C4StartupOptionsDlg::KeyMusicToggle), C4CustomKey::PRIO_Dlg);

	// screen calculations
	C4GUI::ComponentAligner caMain(GetClientRect(), 0,0, true);
	// The categories are listed at the left; the navigation rail leads out of the dialog.
	pOptionsTabular = new C4GUI::Tabular(caMain.GetAll(), C4GUI::Tabular::tbLeft);
	pOptionsTabular->SetSheetMargin(8);
	if (!C4GUI::MenuDesign::IsEnabled(this))
		pOptionsTabular->SetGfx(&C4Startup::Get()->Graphics.fctDlgPaper, &C4Startup::Get()->Graphics.fctOptionsTabClip, &C4Startup::Get()->Graphics.fctOptionsIcons, &C4Startup::Get()->Graphics.BookSmallFont, true);
	AddElement(pOptionsTabular);
	C4GUI::Tabular::Sheet *pSheetGeneral  = pOptionsTabular->AddSheet(LoadResStr("IDS_DLG_PROGRAM") );
	C4GUI::Tabular::Sheet *pSheetGraphics = pOptionsTabular->AddSheet(LoadResStr("IDS_DLG_GRAPHICS"));
	C4GUI::Tabular::Sheet *pSheetSound    = pOptionsTabular->AddSheet(LoadResStr("IDS_DLG_SOUND")   );
	C4GUI::Tabular::Sheet *pSheetControls= pOptionsTabular->AddSheet(LoadResStr("IDS_DLG_CONTROLS"));
	C4GUI::Tabular::Sheet *pSheetNetwork  = pOptionsTabular->AddSheet(LoadResStr("IDS_DLG_NETWORK") );

	auto *pSheetVersions = new VersionSheet(LoadResStr("IDS_DLG_VERSIONS"));
	pOptionsTabular->AddCustomSheet(pSheetVersions);
	pSheetVersions->CreateContents();
	auto *pSheetLog = new LogSheet(LoadResStr("IDS_BTN_LOG"));
	pOptionsTabular->AddCustomSheet(pSheetLog);
	pSheetLog->CreateContents();

	OptionsPage pageGeneral(pSheetGeneral, fCompact), pageGraphics(pSheetGraphics, fCompact), pageSound(pSheetSound, fCompact), pageNetwork(pSheetNetwork, fCompact);
	C4GUI::Window *pGeneralPage = pageGeneral.Get(), *pGraphicsPage = pageGraphics.Get(), *pSoundPage = pageSound.Get(), *pNetworkPage = pageNetwork.Get();
	C4GUI::CheckBox *pCheck;

	// Pages are laid out as forms (see FormLayout): section headings, labels in a left column
	const C4Rect rcPage = pageGeneral.GetClientRect();
	const bool fStackForm = fCompact && rcPage.Wdt < 600;
	const int32_t iFormX = fCompact ? 12 : std::max<int32_t>(C4GUI_DefDlgIndent, rcPage.Wdt / 16), iFormY = fCompact ? 8 : std::max<int32_t>(C4GUI_DefDlgIndent, rcPage.Hgt / 14);
	const int32_t iFormWdt = fCompact ? std::max<int32_t>(40, rcPage.Wdt - 2*iFormX) : std::min<int32_t>(560, rcPage.Wdt - 2*iFormX);
	const int32_t iFieldHgt = fCompact ? 48 : C4GUI_FormFieldHgt;
	int32_t w, q;

	// --- page program
	{
		const char *szLangTip = LoadResStr("IDS_MSG_SELECTLANG");
		const char *szFontTip = LoadResStr("IDS_DESC_SELECTFONT");
		FormLayout form(pGeneralPage, pUseFont, iFormX, iFormY, iFormWdt, FormLayout::LabelWidth(pUseFont, {LoadResStr("IDS_CTL_LANGUAGE"), LoadResStr("IDS_CTL_FONT")}), false, fStackForm);
		// language
		pUseFont->GetTextExtent("XX: Top Secret Language", w,q,true);
		pLangCombo = NewFormCombo(form.Row(LoadResStr("IDS_CTL_LANGUAGE"), szLangTip, w + 3*C4GUI_FormFieldPadding + 10), pUseFont);
		pLangCombo->SetToolTip(szLangTip);
		pLangCombo->SetComboCB(new C4GUI::ComboBox_FillCallback<C4StartupOptionsDlg>(this, &C4StartupOptionsDlg::OnLangComboFill, &C4StartupOptionsDlg::OnLangComboSelChange));
		pGeneralPage->AddElement(pLangCombo);
		// language description below the combo box
		const int32_t iInfoHgt = pUseFont->GetLineHeight()*2;
		C4Rect rcInfo(form.GetX() + form.GetLabelWidth(), form.GetY() - C4GUI_FormRowSpacing/2, form.GetWidth() - form.GetLabelWidth(), iInfoHgt);
		pLangInfoLabel = new C4GUI::Label(nullptr, rcInfo, ALeft, C4StartupFontClr, pUseFont, false);
		pLangInfoLabel->SetToolTip(szLangTip);
		pGeneralPage->AddElement(pLangInfoLabel);
		form.Gap(iInfoHgt);
		UpdateLanguage();
		// font face and size
		pUseFont->GetTextExtent("Comic Sans MS", w,q,true);
		C4Rect rcFont = form.Row(LoadResStr("IDS_CTL_FONT"), szFontTip);
		const int32_t iFaceWdt = std::min<int32_t>(w*2, rcFont.Wdt*2/3);
		pFontFaceCombo = NewFormCombo(C4Rect(rcFont.x, rcFont.y, iFaceWdt, rcFont.Hgt), pUseFont);
		pFontFaceCombo->SetToolTip(szFontTip);
		pFontFaceCombo->SetComboCB(new C4GUI::ComboBox_FillCallback<C4StartupOptionsDlg>(this, &C4StartupOptionsDlg::OnFontFaceComboFill, &C4StartupOptionsDlg::OnFontComboSelChange));
		pGeneralPage->AddElement(pFontFaceCombo);
		pUseFont->GetTextExtent("00", w,q,true);
		pFontSizeCombo = NewFormCombo(C4Rect(rcFont.x + iFaceWdt + C4GUI_FormFieldPadding, rcFont.y, std::min<int32_t>(w + 3*C4GUI_FormFieldPadding + 10, rcFont.Wdt - iFaceWdt - C4GUI_FormFieldPadding), rcFont.Hgt), pUseFont);
		pFontSizeCombo->SetToolTip(LoadResStr("IDS_DESC_FONTSIZE"));
		pFontSizeCombo->SetComboCB(new C4GUI::ComboBox_FillCallback<C4StartupOptionsDlg>(this, &C4StartupOptionsDlg::OnFontSizeComboFill, &C4StartupOptionsDlg::OnFontComboSelChange));
		pGeneralPage->AddElement(pFontSizeCombo);
		UpdateFontControls();
#ifdef _WIN32
		// MM timer
		pCheck = new BoolConfig(form.CheckRow(true), LoadResStr("IDS_CTL_MMTIMER"), nullptr, &C4Config::Active().General.MMTimer, true, &C4Config::Active().Startup.HideMsgMMTimerChange);
		pCheck->SetToolTip(LoadResStr("IDS_MSG_MMTIMER_DESC"));
		pCheck->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
		pCheck->SetFormStyle();
		pGeneralPage->AddElement(pCheck);
#endif
		// reset configuration
		form.Gap(2*C4GUI_FormRowSpacing);
		const char *szBtnText = LoadResStr("IDS_BTN_RESETCONFIG");
		pUseFont->GetTextExtent(szBtnText, w, q, true);
		C4GUI::CallbackButton<C4StartupOptionsDlg, SmallButton> *pSmallBtn;
		C4Rect rcResetBtn = form.Row(nullptr, nullptr, w + 4*C4GUI_FormFieldPadding, SmallButton::GetDefaultButtonHeight());
		pSmallBtn = new C4GUI::CallbackButton<C4StartupOptionsDlg, SmallButton>(szBtnText, rcResetBtn, &C4StartupOptionsDlg::OnResetConfigBtn, this);
		pGeneralPage->AddElement(pSmallBtn);
		pSmallBtn->SetToolTip(LoadResStr("IDS_DESC_RESETCONFIG"));
		pageGeneral.Finish(form.GetY() + 8);
	}

	// --- page graphics
	{
		FormLayout form(pGraphicsPage, pUseFont, iFormX, iFormY, iFormWdt, FormLayout::LabelWidth(pUseFont, {LoadResStr(fTouch ? "IDS_CTL_ANTIALIASING" : "IDS_CTL_RESOLUTION"), LoadResStr(fTouch ? "IDS_CTL_ANTIALIASING" : "IDS_CTL_FULLSCREENMODE"), LoadResStr("IDS_CTL_ANTIALIASING")}), false, fStackForm);
		// Mobile devices always use the whole screen
		if (!fTouch)
		{
			form.Section(LoadResStrNoAmp("IDS_CTL_DISPLAY"));
			// resolution
			pUseFont->GetTextExtent("1600 x 1200 (60 Hz)", w,q,true);
			C4GUI::ComboBox *pGfxResCombo = NewFormCombo(form.Row(LoadResStr("IDS_CTL_RESOLUTION"), LoadResStr("IDS_MSG_RESOLUTION_DESC"), w + 3*C4GUI_FormFieldPadding + 10), pUseFont);
			pGfxResCombo->SetToolTip(LoadResStr("IDS_MSG_RESOLUTION_DESC"));
			pGfxResCombo->SetComboCB(new C4GUI::ComboBox_FillCallback<C4StartupOptionsDlg>(this, &C4StartupOptionsDlg::OnGfxResComboFill, &C4StartupOptionsDlg::OnGfxResComboSelChange));
			pGfxResCombo->SetText(GetGfxResString(C4Config::Active().Graphics.ResX, C4Config::Active().Graphics.ResY).c_str());
			pGraphicsPage->AddElement(pGfxResCombo);
			// window mode: wide enough for the longest mode name
			int32_t wmax = 0;
			for (int i = 0; i < 3; ++i)
			{
				pUseFont->GetTextExtent(GetWindowedName(i),w,q,true);
				wmax = std::max<int32_t>(w, wmax);
			}
			C4GUI::ComboBox *pCombo = NewFormCombo(form.Row(LoadResStr("IDS_CTL_FULLSCREENMODE"), LoadResStr("IDS_MSG_FULLSCREEN_DESC"), wmax + 3*C4GUI_FormFieldPadding + 10), pUseFont);
			pCombo->SetComboCB(new C4GUI::ComboBox_FillCallback<C4StartupOptionsDlg>(this, &C4StartupOptionsDlg::OnWindowedModeComboFill, &C4StartupOptionsDlg::OnWindowedModeComboSelChange));
			pCombo->SetToolTip(LoadResStr("IDS_MSG_FULLSCREEN_DESC"));
			pCombo->SetText(GetWindowedName());
			pGraphicsPage->AddElement(pCombo);
		}
		form.Section(LoadResStrNoAmp("IDS_DLG_OPTIONS"));
		// multisampling
		pUseFont->GetTextExtent("Off", w, q, true);
		C4GUI::ComboBox *pGfxMSCombo = NewFormCombo(form.Row(LoadResStr("IDS_CTL_ANTIALIASING"), LoadResStr("IDS_MSG_ANTIALIASING_DESC"), std::max<int32_t>(w, 40) + 3*C4GUI_FormFieldPadding + 10), pUseFont);
		pGfxMSCombo->SetToolTip(LoadResStr("IDS_MSG_ANTIALIASING_DESC"));
		pGfxMSCombo->SetComboCB(new C4GUI::ComboBox_FillCallback<C4StartupOptionsDlg>(this, &C4StartupOptionsDlg::OnGfxMSComboFill, &C4StartupOptionsDlg::OnGfxMSComboSelChange));
		// Pre-Select current setting
		std::string Current;
		if(C4Config::Active().Graphics.MultiSampling) Current = FormatString("%dx", C4Config::Active().Graphics.MultiSampling);
		else Current = "Off";
		pGfxMSCombo->SetText(Current.c_str());
		// Set control read only if multisampling is not available
		std::vector<int> multisamples;
		C4Application::Instance().pWindow->EnumerateMultiSamples(multisamples);
		pGfxMSCombo->SetReadOnly(multisamples.empty());
		pGraphicsPage->AddElement(pGfxMSCombo);
		// automatic gfx frame skip
		pCheck = new BoolConfig(form.CheckRow(true), LoadResStr("IDS_MSG_AUTOFRAMESKIP"), nullptr, &C4Config::Active().Graphics.AutoFrameSkip);
		pCheck->SetToolTip(LoadResStr("IDS_DESC_AUTOFRAMESKIP"));
		pCheck->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
		pCheck->SetFormStyle();
		pGraphicsPage->AddElement(pCheck);
		// glass effects
		pCheck = new BoolConfig(form.CheckRow(true), LoadResStr("IDS_CTL_GLASSEFFECTS"), nullptr, &C4Config::Active().Graphics.GlassEffects);
		pCheck->SetToolTip(LoadResStr("IDS_DESC_GLASSEFFECTS"));
		pCheck->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
		pCheck->SetFormStyle();
		pGraphicsPage->AddElement(pCheck);
		// log messages during the game
		pCheck = new BoolConfig(form.CheckRow(true), LoadResStr("IDS_CTL_SHOWLOG"), nullptr, &C4Config::Active().Graphics.ShowLog);
		pCheck->SetToolTip(LoadResStr("IDS_DESC_SHOWLOG"));
		pCheck->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
		pCheck->SetFormStyle();
		pGraphicsPage->AddElement(pCheck);
		pageGraphics.Finish(form.GetY() + 8);
	}

	// --- page sound
	{
		const bool fStackSound = fCompact && rcPage.Wdt < 600;
		const int32_t iColWdt = fStackSound ? iFormWdt : (iFormWdt - 3*C4GUI_FormFieldPadding) / 2;
		FormLayout menu(pSoundPage, pUseFont, iFormX, iFormY, iColWdt, 0);
		menu.Section(LoadResStrNoAmp("IDS_CTL_FRONTEND"));
		pCheck = pFEMusicCheck = new C4GUI::CheckBox(menu.CheckRow(false), LoadResStr("IDS_CTL_MUSIC"), !!C4Config::Active().Sound.FEMusic);
		pCheck->SetToolTip(LoadResStr("IDS_DESC_MENUMUSIC"));
		pCheck->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
		pCheck->SetFormStyle();
		pCheck->SetOnChecked(new C4GUI::CallbackHandler<C4StartupOptionsDlg>(this, &C4StartupOptionsDlg::OnFEMusicCheck));
		pSoundPage->AddElement(pCheck);
		pCheck = pFESoundCheck = new BoolConfig(menu.CheckRow(false), LoadResStr("IDS_CTL_SOUNDFX"), nullptr, &C4Config::Active().Sound.FESamples);
		pCheck->SetToolTip(LoadResStr("IDS_DESC_MENUSOUND"));
		pCheck->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
		pCheck->SetFormStyle();
		pSoundPage->AddElement(pCheck);
		FormLayout game(pSoundPage, pUseFont, fStackSound ? iFormX : iFormX + iFormWdt - iColWdt, fStackSound ? menu.GetY() + C4GUI_FormRowSpacing : iFormY, iColWdt, 0);
		game.Section(LoadResStrNoAmp("IDS_CTL_GAME"));
		pCheck = new BoolConfig(game.CheckRow(false), LoadResStr("IDS_CTL_MUSIC"), nullptr, &C4Config::Active().Sound.RXMusic);
		pCheck->SetToolTip(LoadResStr("IDS_DESC_GAMEMUSIC"));
		pCheck->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
		pCheck->SetFormStyle();
		pSoundPage->AddElement(pCheck);
		pCheck = new C4GUI::CheckBox(game.CheckRow(false), LoadResStr("IDS_CTL_SOUNDFX"), !!C4Config::Active().Sound.RXSound);
		pCheck->SetToolTip(LoadResStr("IDS_DESC_GAMESOUND"));
		pCheck->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
		pCheck->SetFormStyle();
		pCheck->SetOnChecked(new C4GUI::CallbackHandler<C4StartupOptionsDlg>(this, &C4StartupOptionsDlg::OnRXSoundCheck));
		pSoundPage->AddElement(pCheck);
		// volume sliders
		FormLayout volume(pSoundPage, pUseFont, iFormX, std::max(menu.GetY(), game.GetY()), iFormWdt, FormLayout::LabelWidth(pUseFont, {LoadResStr("IDS_CTL_MUSIC"), LoadResStr("IDS_CTL_SOUNDFX")}), true, fStackForm);
		volume.Section(LoadResStrNoAmp("IDS_CTL_VOLUME"));
		for (int32_t i=0; i<2; ++i)
		{
			const char *szTip = i ? LoadResStr("IDS_DESC_VOLUMESOUND") : LoadResStr("IDS_DESC_VOLUMEMUSIC");
			C4Rect rcSlider = volume.Row(LoadResStr(i ? "IDS_CTL_SOUNDFX" : "IDS_CTL_MUSIC"), szTip);
			const int32_t font_hgt = pUseFont->GetFontHeight(), label_y = rcSlider.y + (rcSlider.Hgt - font_hgt)/2;
			int32_t iQuietWdt = 0, iLoudWdt = 0;
			pUseFont->GetTextExtent(LoadResStr("IDS_CTL_SILENT"), iQuietWdt, q, true);
			pUseFont->GetTextExtent(LoadResStr("IDS_CTL_LOUD"), iLoudWdt, q, true);
			pSoundPage->AddElement(new C4GUI::Label(LoadResStr("IDS_CTL_SILENT"), C4Rect(rcSlider.x, label_y, iQuietWdt, font_hgt), ALeft, C4GUI_FormMutedTextClr, pUseFont, false, false));
			pSoundPage->AddElement(new C4GUI::Label(LoadResStr("IDS_CTL_LOUD"), C4Rect(rcSlider.x + rcSlider.Wdt - iLoudWdt, label_y, iLoudWdt, font_hgt), ALeft, C4GUI_FormMutedTextClr, pUseFont, false, false));
			auto *pCB = new C4GUI::ParCallbackHandler<C4StartupOptionsDlg, int32_t>(this, i ? &C4StartupOptionsDlg::OnSoundVolumeSliderChange : &C4StartupOptionsDlg::OnMusicVolumeSliderChange);
			// the visible track starts after the (invisible) arrow area and half a thumb; let those overlap the labels
			const int32_t iTrackInset = C4GUI_ScrollArrowWdt + C4GUI_ScrollThumbWdt/2 - C4GUI_FormFieldPadding;
			const int32_t slider_x = rcSlider.x + iQuietWdt - iTrackInset;
			C4Rect rcBar(slider_x, rcSlider.y + (rcSlider.Hgt - C4GUI_ScrollBarHgt)/2, rcSlider.x + rcSlider.Wdt - iLoudWdt + iTrackInset - slider_x, C4GUI_ScrollBarHgt);
			auto *pSlider = new C4GUI::ScrollBar(rcBar, true, pCB, 101);
			pSlider->SetDecoration(&C4Startup::Get()->Graphics.sfctBookScroll, false);
			pSlider->SetFormSlider();
			pSlider->SetToolTip(szTip);
			pSlider->SetScrollPos(i ? C4Config::Active().Sound.SoundVolume : C4Config::Active().Sound.MusicVolume);
			pSoundPage->AddElement(pSlider);
		}
		pageSound.Finish(volume.GetY() + 8);
	}

	// --- page controls
	if (!fTouch)
		pSheetControls->AddElement(pControlConfigArea = new ControlConfigArea(pSheetControls->GetClientRect(), fCompact ? 8 : 20, fCompact ? 8 : 16, false, this));

	// --- page network
	{
		const char *szNick = LoadResStr("IDS_NET_USERNAME");
		FormLayout form(pNetworkPage, pUseFont, iFormX, iFormY, iFormWdt, FormLayout::LabelWidth(pUseFont, {LoadResStr("IDS_NET_PORT_TCP"), LoadResStr("IDS_NET_PORT_UDP"), LoadResStr("IDS_NET_PORT_REFERENCE"), LoadResStr("IDS_NET_PORT_DISCOVERY"), szNick}), false, fStackForm);
		form.Section(LoadResStrNoAmp("IDS_CTL_PORTS"));
		auto port_row = [&](const char *szName, const char *szTip, int32_t *piConfig, int32_t iDefault)
		{
			auto *pCfg = new NetworkPortConfig(form.Row(szName, szTip), szName, piConfig, iDefault);
			pCfg->SetToolTip(szTip);
			pNetworkPage->AddElement(pCfg);
			return pCfg;
		};
		pPortCfgTCP = port_row(LoadResStr("IDS_NET_PORT_TCP"), LoadResStr("IDS_NET_PORT_TCP_DESC"), &(C4Config::Active().Network.PortTCP), C4NetStdPortTCP);
		pPortCfgUDP = port_row(LoadResStr("IDS_NET_PORT_UDP"), LoadResStr("IDS_NET_PORT_UDP_DESC"), &(C4Config::Active().Network.PortUDP), C4NetStdPortUDP);
		pPortCfgRef = port_row(LoadResStr("IDS_NET_PORT_REFERENCE"), LoadResStr("IDS_NET_PORT_REFERENCE_DESC"), &(C4Config::Active().Network.PortRefServer), C4NetStdPortRefServer);
		pPortCfgDsc = port_row(LoadResStr("IDS_NET_PORT_DISCOVERY"), LoadResStr("IDS_NET_PORT_DISCOVERY_DESC"), &(C4Config::Active().Network.PortDiscovery), C4NetStdPortDiscovery);
		// alternate servers: checkbox, and the address next to it when checked
		form.Section(LoadResStrNoAmp("IDS_CTL_SERVERS"));
		std::string sServerText = LoadResStr("IDS_CTL_USEOTHERSERVER");
		const char *szModServerText = LoadResStr("IDS_CTL_USEOTHERMODSDATABASESERVER");
		const int32_t iServerTabWdt = std::max(FormCheckWidth(pUseFont, sServerText.c_str()), FormCheckWidth(pUseFont, szModServerText)) + C4GUI_FormFieldPadding;
		auto server_row = [&]() -> C4Rect
		{
			if (fCompact) return form.CustomRow(fStackForm ? 2*iFieldHgt+4 : iFieldHgt);
			C4Rect rc = form.CheckRow(false);
			rc.Hgt = iFieldHgt;
			form.Gap(iFieldHgt - (C4GUI_FormCheckSize + 4));
			return rc;
		};
		C4Rect rcServer = server_row();
		pLeagueServerCfg = new NetworkServerAddressConfig(rcServer, sServerText.c_str(), &(C4Config::Active().Network.UseAlternateServer), &C4Config::Active().Network.AlternateServerAddress, iServerTabWdt);
		pLeagueServerCfg->SetToolTip(LoadResStr("IDS_NET_MASTERSRV_DESC"));
		pNetworkPage->AddElement(pLeagueServerCfg);
		rcServer = server_row();
		pModDatabaseServerCfg = new NetworkModDatabaseServerAddressConfig(rcServer, szModServerText, &(C4Config::Active().Network.UseAlternateModDatabaseServer), &C4Config::Active().Network.AlternateModDatabaseServerAddress, iServerTabWdt);
		pModDatabaseServerCfg->SetToolTip(LoadResStr("IDS_NET_USEOTHERMODSDATABASESERVER_DESC"));
		pNetworkPage->AddElement(pModDatabaseServerCfg);
		// connection
		form.Section(LoadResStrNoAmp("IDS_CTL_CONNECTION"));
#ifdef WITH_AUTOMATIC_UPDATE
		pCheck = new BoolConfig(form.CheckRow(false), LoadResStr("IDS_CTL_AUTOMATICUPDATES"), nullptr, &C4Config::Active().Network.AutomaticUpdate, false);
		pCheck->SetToolTip(LoadResStr("IDS_DESC_AUTOMATICUPDATES"));
		pCheck->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
		pCheck->SetFormStyle();
		pNetworkPage->AddElement(pCheck);
#endif
		pCheck = new BoolConfig(form.CheckRow(false), LoadResStr("IDS_CTL_PACKETLOGGING"), nullptr, &C4Config::Active().Network.PacketLogging, false);
		pCheck->SetToolTip(LoadResStr("IDS_DESC_PACKETLOGGING"));
		pCheck->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
		pCheck->SetFormStyle();
		pNetworkPage->AddElement(pCheck);
		// chat name: the label is in the label column, so the edit gets no label of its own
		form.Gap(C4GUI_FormRowSpacing);
		pNetworkNickEdit = new EditConfig(form.Row(szNick, LoadResStr("IDS_NET_USERNAME_DESC"), 260), "", &C4Config::Active().Network.Nick, nullptr, false);
		pNetworkNickEdit->SetToolTip(LoadResStr("IDS_NET_USERNAME_DESC"));
		pNetworkPage->AddElement(pNetworkNickEdit);

		std::string NickBuf(C4Config::Active().Network.Nick);
		if (NickBuf.empty()) NickBuf = C4Config::Active().GetRegistrationData("Nick");
		pNetworkNickEdit->GetEdit()->SetText(NickBuf.c_str(), false);
		pageNetwork.Finish(form.GetY() + 8);
	}

	// --- page controls of touch devices: gestures instead of keys
	if (fTouch)
	{
		OptionsPage page(pSheetControls, fCompact);
		C4GUI::Window *pTouchPage = page.Get();
		FormLayout form(pTouchPage, pUseFont, iFormX, iFormY, iFormWdt, 0, false, fStackForm);
		form.Section(LoadResStrNoAmp("IDS_DLG_CONTROLS"));
		pCheck = new BoolConfig(form.CheckRow(false), LoadResStr("IDS_CTL_TOUCHMIRRORED"), &C4Config::Active().Controls.TouchMirrored, nullptr);
		pCheck->SetToolTip(LoadResStr("IDS_DESC_TOUCHMIRRORED"));
		pCheck->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
		pCheck->SetFormStyle();
		pTouchPage->AddElement(pCheck);
		pCheck = new BoolConfig(form.CheckRow(false), LoadResStr("IDS_CTL_TOUCHJUMPBUTTON"), &C4Config::Active().Controls.TouchJumpButton, nullptr);
		pCheck->SetToolTip(LoadResStr("IDS_DESC_TOUCHJUMPBUTTON"));
		pCheck->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
		pCheck->SetFormStyle();
		pTouchPage->AddElement(pCheck);
		// overview of the gestures
		form.Gap(C4GUI_FormRowSpacing);
		auto [help, help_hgt] = pUseFont->BreakMessage(LoadResStr("IDS_MSG_TOUCHHELP"), form.GetWidth(), true);
		pTouchPage->AddElement(new C4GUI::Label(help.c_str(), C4Rect(form.GetX(), form.GetY(), form.GetWidth(), help_hgt), ALeft, C4StartupFontClr, pUseFont, false));
		form.Gap(help_hgt + 2*C4GUI_FormRowSpacing);
		const char *szPractice = LoadResStr("IDS_BTN_TOUCHPRACTICE");
		pUseFont->GetTextExtent(szPractice, w, q, true);
		C4Rect rcPractice = form.Row(nullptr, nullptr, w + 4*C4GUI_FormFieldPadding, iFieldHgt);
		pTouchPage->AddElement(new C4GUI::CallbackButton<C4StartupOptionsDlg, SmallButton>(szPractice, rcPractice, &C4StartupOptionsDlg::OnTouchPracticeBtn, this));
		page.Finish(form.GetY() + 8);
	}

	// initial focus is on tab selection
	SetFocus(pOptionsTabular, false);
}

void C4StartupOptionsDlg::OnTouchPracticeBtn(C4GUI::Control *btn)
{
	C4Startup::SetLastPlayedScenario("Tutorials.ocf/TouchPractice.ocs");
	C4Startup::Get()->Navigate(C4Startup::SDID_ScenSel);
}

void C4StartupOptionsDlg::OnClosed(bool fOK)
{
	// callback when dlg got closed - save config
	SaveConfig(true, false);
	C4StartupDlg::OnClosed(fOK);
}

void C4StartupOptionsDlg::OnResetConfigBtn(C4GUI::Control *btn)
{
	// confirmation
	std::string sWarningText = LoadResStr("IDS_MSG_PROMPTRESETCONFIG");
	sWarningText += '|';
	sWarningText += LoadResStr("IDS_MSG_RESTARTCHANGECFG");

	if (!GetScreen()->ShowMessageModal(sWarningText.c_str(), LoadResStr("IDS_BTN_RESETCONFIG"), C4GUI::MessageDialog::btnYesNo, C4GUI::Ico_Notify))
		// user cancelled
		return;
	// reset cfg
	C4Config::Active().Default();
	C4Config::Active().ConfigLoaded = true;
	// engine must be restarted now, because some crucial fields such as resolution and used gfx engine do not match their initialization
	C4Application::Instance().Quit();
}

void C4StartupOptionsDlg::OnGfxMSComboFill(C4GUI::ComboBox_FillCB *pFiller)
{
	// clear all old entries first to allow a clean refill
	pFiller->ClearEntries();

	pFiller->AddEntry("Off", 0);

	std::vector<int> multisamples;
	C4Application::Instance().pWindow->EnumerateMultiSamples(multisamples);

	std::sort(multisamples.begin(), multisamples.end());
	for(int multisample : multisamples)
	{
		std::string text = FormatString("%dx", multisample);
		pFiller->AddEntry(text.c_str(), multisample);
	}
}

bool C4StartupOptionsDlg::OnGfxMSComboSelChange(C4GUI::ComboBox *pForCombo, int32_t idNewSelection)
{
	C4Application::Instance().TexMgr.IntLock();
#ifndef USE_CONSOLE
	C4Application::Instance().pDraw->InvalidateDeviceObjects();
	// Note: This assumes there is only one GL context (the main context). This
	// is true in fullscreen mode, and since the startup dlg is only shown in
	// fullscreen mode we are safe this way.
	if(C4Application::Instance().pGL) C4Application::Instance().pGL->pMainCtx->Clear(true);
#endif
	int32_t PrevMultiSampling = C4Config::Active().Graphics.MultiSampling;
	C4Config::Active().Graphics.MultiSampling = idNewSelection;
	bool success = C4Application::Instance().pWindow->ReInit(&C4Application::Instance());

#ifndef USE_CONSOLE
	if(C4Application::Instance().pGL) C4Application::Instance().pGL->pMainCtx->Init(C4Application::Instance().pWindow, &C4Application::Instance());
	C4Application::Instance().pDraw->RestoreDeviceObjects();
	if(C4Application::Instance().pGL) C4Application::Instance().pGL->InitShaders(&C4Application::Instance().GraphicsResource.Files);
#endif
	C4Application::Instance().TexMgr.IntUnlock();
	if(!success) C4Config::Active().Graphics.MultiSampling = PrevMultiSampling;
	return !success;
}

void C4StartupOptionsDlg::OnGfxResComboFill(C4GUI::ComboBox_FillCB *pFiller)
{
	// clear all old entries first to allow a clean refill
	pFiller->ClearEntries();
	pFiller->AddEntry(LoadResStr("IDS_MNU_DEFAULTRESOLUTION"), -1);
	// fill with all possible resolutions
	int32_t idx = 0, iXRes, iYRes, iBitDepth, iRefreshRate;
	while (C4Application::Instance().GetIndexedDisplayMode(idx++, &iXRes, &iYRes, &iBitDepth, &iRefreshRate, C4Config::Active().Graphics.Monitor))
#ifdef _WIN32 // why only WIN32?
		if (iBitDepth == C4Draw::COLOR_DEPTH)
#endif
		{
			std::string sGfxString = GetGfxResString(iXRes, iYRes);
			if (!pFiller->FindEntry(sGfxString.c_str()))
				pFiller->AddEntry(sGfxString.c_str(), iXRes + (uint32_t(iYRes) << 12) + (uint32_t(iRefreshRate) << 24));
		}
}

bool C4StartupOptionsDlg::OnGfxResComboSelChange(C4GUI::ComboBox *pForCombo, int32_t idNewSelection)
{
	// get new resolution from string
	int iResX=(idNewSelection & 0xfff), iResY=(uint32_t(idNewSelection) >> 12) & 0xfff, iRefreshRate = (uint32_t(idNewSelection) >> 24) & 0xff;
	if (idNewSelection == -1)
	{
		iResX = iResY = -1;
		iRefreshRate = 0;
	}

	// different than current?
	if (iResX == C4Config::Active().Graphics.ResX && iResY == C4Config::Active().Graphics.ResY && iRefreshRate == C4Config::Active().Graphics.RefreshRate) return true;

	// try setting it
	if (!TryNewResolution(iResX, iResY, iRefreshRate))
	{
		// didn't work or declined by user
		return true; // do not change label, because dialog might hae been recreated!
	}
	// dialog has been recreated; so do not change the combo label
	return true;
}

bool C4StartupOptionsDlg::TryNewResolution(int32_t iResX, int32_t iResY, int32_t iRefreshRate)
{
	int32_t iOldResX = C4Config::Active().Graphics.ResX, iOldResY = C4Config::Active().Graphics.ResY;
	int32_t iOldRefreshRate = C4Config::Active().Graphics.RefreshRate;
	int32_t iOldFontSize = C4Config::Active().General.RXFontSize;
	C4GUI::Screen *pScreen = GetScreen();
	// resolution change may imply font size change
	int32_t iNewFontSize = 14; // default (at 800x600)
	if (iResY >= 0 && iResY < 600)
		iNewFontSize = 12;
	else if (iResY > 800)
		iNewFontSize = 16;
	// call application to set it
	if (!C4Application::Instance().SetVideoMode(iResX, iResY, iRefreshRate, C4Config::Active().Graphics.Monitor, !C4Config::Active().Graphics.Windowed))
	{
		std::string strChRes = LoadResStr("IDS_MNU_SWITCHRESOLUTION");
		pScreen->ShowMessage(FormatString(LoadResStr("IDS_ERR_SWITCHRES"), C4Application::Instance().GetLastError()).c_str(), strChRes.c_str(), C4GUI::Ico_Clonk, nullptr);
		return false;
	}
	// implied font change
	if (iNewFontSize != iOldFontSize)
		if (!C4Application::Instance().SetGameFont(C4Config::Active().General.RXFontName.c_str(), iNewFontSize))
		{
			// not changing font size is not fatal - just keep old size
			iNewFontSize = iOldFontSize;
		}
	// Set new resolution in config before dialog recreation so that the initial combo box value is correct (#230)
	C4Config::Active().Graphics.ResX = iResX;
	C4Config::Active().Graphics.ResY = iResY;
	C4Config::Active().Graphics.RefreshRate = iRefreshRate;
	// since the resolution was changed, everything needs to be moved around a bit
	RecreateDialog(false);
	// Now set old resolution again to make sure config is restored even if the program is closed during the confirmation dialog
	C4Config::Active().Graphics.ResX = iOldResX;
	C4Config::Active().Graphics.ResY = iOldResY;
	C4Config::Active().Graphics.RefreshRate = iOldRefreshRate;
	// Show confirmation dialog
	ResChangeConfirmDlg *pConfirmDlg = new ResChangeConfirmDlg();
	if (!pScreen->ShowModalDlg(pConfirmDlg, true))
	{
		// abort: Restore screen, if this was not some program abort
		if (C4Application::Instance().SetVideoMode(iOldResX, iOldResY, iOldRefreshRate, C4Config::Active().Graphics.Monitor, !C4Config::Active().Graphics.Windowed))
		{
			if (iNewFontSize != iOldFontSize) C4Application::Instance().SetGameFont(C4Config::Active().General.RXFontName.c_str(), iOldFontSize);
			RecreateDialog(false);
		}

		return false;
	}
	// resolution may be kept!
	C4Config::Active().Graphics.ResX = iResX;
	C4Config::Active().Graphics.ResY = iResY;
	C4Config::Active().Graphics.RefreshRate = iRefreshRate;
	if(C4Config::Active().Graphics.Windowed)
		C4Application::Instance().SetVideoMode(C4Application::Instance().GetConfigWidth(), C4Application::Instance().GetConfigHeight(), C4Config::Active().Graphics.RefreshRate, C4Config::Active().Graphics.Monitor, false);
	return true;
}

std::string C4StartupOptionsDlg::GetGfxResString(int32_t iResX, int32_t iResY)
{
	// Display in format like "640 x 480"
	if (iResX == -1)
		return LoadResStr("IDS_MNU_DEFAULTRESOLUTION");
	return FormatString("%d x %d", (int)iResX, (int)iResY);
}

const char * C4StartupOptionsDlg::GetWindowedName(int32_t mode /* = -1*/)
{
	if(mode == -1)
		mode = C4Config::Active().Graphics.Windowed;
	if(mode == 0) return LoadResStr("IDS_MSG_FULLSCREEN");
	else if(mode == 1) return LoadResStr("IDS_MSG_WINDOWED");
	else if(mode == 2) return LoadResStr("IDS_MSG_AUTOWINDOWED");
	assert(!"Requested name for config value which does not exist");
	return "ERR: Unknown";
}

void C4StartupOptionsDlg::OnWindowedModeComboFill(C4GUI::ComboBox_FillCB *pFiller)
{
	pFiller->ClearEntries();
	for(int32_t i = 0; i < 3; ++i)
		pFiller->AddEntry(GetWindowedName(i), i);
}

bool C4StartupOptionsDlg::OnWindowedModeComboSelChange(C4GUI::ComboBox *pForCombo, int32_t idNewSelection)
{
	C4Config::Active().Graphics.Windowed = idNewSelection;
	C4Application::Instance().SetVideoMode(C4Config::Active().Graphics.ResX, C4Config::Active().Graphics.ResY, C4Config::Active().Graphics.RefreshRate, C4Config::Active().Graphics.Monitor, !C4Config::Active().Graphics.Windowed);
	pForCombo->SetText(GetWindowedName(idNewSelection));
	return true;
}

bool C4StartupOptionsDlg::SaveConfig(bool fForce, bool fKeepOpen)
{
	// prevent double save
	if (fConfigSaved) return true;
	// save any config fields that are not stored directly; return whether all values are OK
	// check port validity
	if (!fForce)
	{
		std::string strError = LoadResStr("IDS_ERR_CONFIG");
		if (pPortCfgTCP->GetPort()>0 && pPortCfgTCP->GetPort() == pPortCfgRef->GetPort())
		{
			GetScreen()->ShowMessage(LoadResStr("IDS_NET_ERR_PORT_TCPREF"), strError.c_str(), C4GUI::Ico_Error);
			return false;
		}
		if (pPortCfgUDP->GetPort()>0 && pPortCfgUDP->GetPort() == pPortCfgDsc->GetPort())
		{
			GetScreen()->ShowMessage(LoadResStr("IDS_NET_ERR_PORT_UDPDISC"), strError.c_str(), C4GUI::Ico_Error);
			return false;
		}
	}
	// store some config values
	pPortCfgTCP->SavePort();
	pPortCfgUDP->SavePort();
	pPortCfgRef->SavePort();
	pPortCfgDsc->SavePort();
	pLeagueServerCfg->Save2Config();
	pModDatabaseServerCfg->Save2Config();
	pNetworkNickEdit->Save2Config();
	// if nick is same as default by registry, don't save in config
	// so regkey updates will change the nick as well
	const char *szRegNick = C4Config::Active().GetRegistrationData("Nick");
	if (C4Config::Active().Network.Nick == szRegNick) C4Config::Active().Network.Nick.clear();
	// make sure config is saved, in case the game crashes later on or another instance is started
	C4Config::Active().Save();
	if (!fKeepOpen) fConfigSaved = true;
	// done; config OK
	return true;
}

void C4StartupOptionsDlg::DoBack()
{
	if (!SaveConfig(false, false)) return;
	// back 2 main
	C4Startup::Get()->SwitchDialog(fCanGoBack ? (C4Startup::SDID_Back) : (C4Startup::SDID_Main));
}

namespace
{
constexpr const char *page_names[] = { "general", "graphics", "sound", "controls", "network", "versions" };
constexpr const char *log_page_name = "log";
}

bool C4StartupOptionsDlg::SetSubscreen(const char *szToScreen)
{
	// go to specified property sheet
	// option sheets do not have a good identifier associated to them - just lookup from a static array
	int32_t page = 0;
	if (SEqualNoCase(szToScreen, log_page_name))
		page = pOptionsTabular->GetSheetCount() - 1; // The log is always the last page.
	else
	{
		while (page < int32_t(std::size(page_names)) && !SEqualNoCase(szToScreen, page_names[page])) ++page;
		// page name does not match?
		if (page == int32_t(std::size(page_names))) return false;
	}
	// page name OK; switch it
	pOptionsTabular->SelectSheet(page, false);
	return true;
}

std::string C4StartupOptionsDlg::GetSubscreen()
{
	const int32_t page = pOptionsTabular->GetActiveSheetIndex();
	if (page < 0) return std::string();
	return page < int32_t(std::size(page_names)) ? page_names[page] : log_page_name;
}

void C4StartupOptionsDlg::UpdateLanguage()
{
	// find currently specified language in language list and display its info
	C4LanguageInfo *pNfo = C4Application::Instance().Languages.FindInfo(C4Config::Active().General.Language.c_str());
	if (pNfo)
	{
		if (C4Config::Active().General.LanguageFromSystem)
			pLangCombo->SetText(LoadResStr("IDS_CTL_SYSTEMLANGUAGE"));
		else
			pLangCombo->SetText(FormatString("%s - %s", pNfo->Code.c_str(), pNfo->Name.c_str()).c_str());
		pLangInfoLabel->SetText(pNfo->Info.c_str());
	}
	else
	{
		pLangCombo->SetText(FormatString("unknown (%s)", C4Config::Active().General.Language.c_str()).c_str());
		pLangInfoLabel->SetText(LoadResStr("IDS_CTL_NOLANGINFO"));
		return; // no need to mess with fallbacks
	}
	// update language fallbacks
	std::string &lang = C4Config::Active().General.LanguageEx;
	lang = pNfo->Code;
	if (!pNfo->Fallback.empty())
	{
		lang += ',';
		lang += C4ConfigGeneral::GetLanguageSequence(pNfo->Fallback.c_str());
	}
	// internal fallbacks
	for (const char *fallback : { "US", "DE" })
		if (lang.find(fallback) == std::string::npos)
		{
			if (!lang.empty()) lang += ',';
			lang += fallback;
		}
}

void C4StartupOptionsDlg::OnLangComboFill(C4GUI::ComboBox_FillCB *pFiller)
{
	// fill with the system language and all possible languages
	pFiller->AddEntry(LoadResStr("IDS_CTL_SYSTEMLANGUAGE"), 0);
	C4LanguageInfo *pNfo;
	for (int i=0; i<C4Application::Instance().Languages.GetInfoCount(); ++i)
		if ((pNfo = C4Application::Instance().Languages.GetInfo(i)))
			pFiller->AddEntry(FormatString("%s - %s", pNfo->Code.c_str(), pNfo->Name.c_str()).c_str(), (unsigned char)(pNfo->Code[0]) + ((unsigned char)(pNfo->Code[1])<<8));
}

bool C4StartupOptionsDlg::OnLangComboSelChange(C4GUI::ComboBox *pForCombo, int32_t idNewSelection)
{
	// set new language by two-character-code
	// The selection ID holds the two-letter language code, or zero for the system language
	if (idNewSelection)
		C4Config::Active().General.Language = { char(idNewSelection & 0xff), char((idNewSelection & 0xff00) >> 8) };
	else
		C4Config::Active().General.Language.clear();
	C4Config::Active().General.DefaultLanguage();
	UpdateLanguage();
	C4Application::Instance().Languages.LoadLanguage(C4Config::Active().General.LanguageEx.c_str());
	C4Game::Active().UpdateLanguage();
	// recreate everything to reflect language changes
	RecreateDialog(true);
	return true;
}

void C4StartupOptionsDlg::UpdateFontControls()
{
	// display current language and size in comboboxes
	pFontFaceCombo->SetText(C4Config::Active().General.RXFontName.c_str());
	std::string sSize = FormatString("%d", (int) C4Config::Active().General.RXFontSize);
	pFontSizeCombo->SetText(sSize.c_str());
}

#ifdef _WIN32
const char *DefaultFonts[] = { "Arial Unicode MS", "Comic Sans MS", C4DEFAULT_FONT_NAME, "Endeavour", "Verdana", nullptr };
#else
const char *DefaultFonts[] = { C4DEFAULT_FONT_NAME, "Endeavour", nullptr };
#endif

void C4StartupOptionsDlg::OnFontFaceComboFill(C4GUI::ComboBox_FillCB *pFiller)
{
	// 2do: enumerate Fonts.txt fonts; then enumerate system fonts
	for (int32_t i=0; DefaultFonts[i]; ++i) pFiller->AddEntry(DefaultFonts[i], i);
}

void C4StartupOptionsDlg::OnFontSizeComboFill(C4GUI::ComboBox_FillCB *pFiller)
{
	// 2do: enumerate possible font sizes by the font here
	// 2do: Hide font sizes that would be too large for the selected resolution
	pFiller->AddEntry("10", 10);
	pFiller->AddEntry("12", 12);
	pFiller->AddEntry("14", 14);
	pFiller->AddEntry("16", 16);
	pFiller->AddEntry("18", 18);
	pFiller->AddEntry("20", 20);
	pFiller->AddEntry("22", 22);
	pFiller->AddEntry("24", 24);
	pFiller->AddEntry("26", 26);
	pFiller->AddEntry("28", 28);
}

bool C4StartupOptionsDlg::OnFontComboSelChange(C4GUI::ComboBox *pForCombo, int32_t idNewSelection)
{
	// set new value
	const char *szNewFontFace = C4Config::Active().General.RXFontName.c_str();
	int32_t iNewFontSize = C4Config::Active().General.RXFontSize;
	if (pForCombo == pFontFaceCombo)
		szNewFontFace = DefaultFonts[idNewSelection];
	else if (pForCombo == pFontSizeCombo)
		iNewFontSize = idNewSelection;
	else
		// can't happen
		return true;
	// set new fonts
	if (!C4Application::Instance().SetGameFont(szNewFontFace, iNewFontSize))
	{
		GetScreen()->ShowErrorMessage(LoadResStr("IDS_ERR_INITFONTS"));
		return true;
	}
	// recreate everything to reflect font changes
	RecreateDialog(true);
	return true;
}

void C4StartupOptionsDlg::RecreateDialog(bool fFade)
{
	// MUST fade for now, or calling function will fail because dialog is deleted immediately
	fFade = true;
	// this actually breaks the possibility to go back :(
	int32_t iPage = pOptionsTabular->GetActiveSheetIndex();
	C4StartupOptionsDlg *pNewDlg = static_cast<C4StartupOptionsDlg *>(C4Startup::Get()->SwitchDialog(C4Startup::SDID_Options, fFade));
	pNewDlg->pOptionsTabular->SelectSheet(iPage, false);
	pNewDlg->fCanGoBack = false;
}

void C4StartupOptionsDlg::OnFEMusicCheck(C4GUI::Element *pCheckBox)
{
	// option change is reflected immediately
	bool fIsOn = static_cast<C4GUI::CheckBox *>(pCheckBox)->GetChecked();
	if ((C4Config::Active().Sound.FEMusic = fIsOn))
		C4Application::Instance().MusicSystem.Play();
	else
		C4Application::Instance().MusicSystem.Stop();
}

void C4StartupOptionsDlg::OnMusicVolumeSliderChange(int32_t iNewVal)
{
	// option change is reflected immediately;
	C4Config::Active().Sound.MusicVolume = iNewVal;
	C4Application::Instance().MusicSystem.UpdateVolume();
}

void C4StartupOptionsDlg::OnSoundVolumeSliderChange(int32_t iNewVal)
{
	// sound system reads this value directly
	C4Config::Active().Sound.SoundVolume = iNewVal;
	// test sound
	StartSoundEffect("Objects::Arrow::HitGround", false, 100, nullptr);
}

void C4StartupOptionsDlg::OnRXSoundCheck(C4GUI::Element *pCheckBox)
{
	// toggling sounds on off must init/deinit sound system
	bool fIsOn = static_cast<C4GUI::CheckBox *>(pCheckBox)->GetChecked();
	if (fIsOn == !!C4Config::Active().Sound.RXSound) return;
	if (fIsOn)
	{
		C4Config::Active().Sound.RXSound = true;
		if (!C4Application::Instance().SoundSystem.Init())
		{
			GetScreen()->ShowMessage(LoadResStr("IDS_PRC_NOSND"), LoadResStr("IDS_DLG_LOG"), C4GUI::Ico_Error);

			C4Application::Instance().SoundSystem.Clear();
			C4Config::Active().Sound.RXSound = false;
			static_cast<C4GUI::CheckBox *>(pCheckBox)->SetChecked(false);
			fIsOn = false;
		}
	}
	else
	{
		C4Application::Instance().SoundSystem.Clear();
		C4Config::Active().Sound.RXSound = false;
	}
	// FE sound only enabled if global sound is enabled
	pFESoundCheck->SetEnabled(fIsOn);
	pFESoundCheck->SetChecked(fIsOn ? !!C4Config::Active().Sound.FESamples : false);
}

bool C4StartupOptionsDlg::KeyMusicToggle()
{
	// do toggle
	C4Application::Instance().MusicSystem.ToggleOnOff();
	// reflect in checkbox
	pFEMusicCheck->SetChecked(!!C4Config::Active().Sound.FEMusic);
	// key processed
	return true;
}

void C4StartupOptionsDlg::OnEnterBackground()
{
	SaveConfig(true, true);
}

void C4StartupOptionsDlg::OnKeyboardLayoutChanged()
{
	// keyboard layout changed and thus some keys might have been updated from scan codes
	// update display in control set
	if (pControlConfigArea) pControlConfigArea->UpdateCtrlSet();
}
