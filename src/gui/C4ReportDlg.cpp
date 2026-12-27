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
#include "C4ForbidLibraryCompilation.h"
#include "gui/C4ReportDlg.h"

#include "c4group/C4Language.h"
#include "config/C4Config.h"
#include "C4Version.h"
#include "game/C4Application.h"
#include "game/C4Game.h"
#include "graphics/C4Draw.h"
#include "graphics/C4GraphicsResource.h"
#include "network/C4Client.h"
#include "network/C4Network2Reference.h"

#include <ctime>

namespace
{
	constexpr int32_t Margin = 12, Gap = 8;

	const char *const ReasonNames[C4ReportDlg::ReasonCount] =
	{
		"IDS_REPORT_INSULT", "IDS_REPORT_HATE", "IDS_REPORT_SEXUAL",
		"IDS_REPORT_NAME", "IDS_REPORT_SPAM", "IDS_REPORT_OTHER",
	};

	int32_t GetDialogWidth()
	{
		return std::min<int32_t>(600, C4GUI::GetSafeRect().Wdt - 16);
	}

	void DrawChoice(C4TargetFacet &cgo, const C4Rect &bounds, bool active, bool highlight)
	{
		using namespace C4GUI;
		MenuDesign::DrawInset(cgo.Surface, cgo.TargetX + bounds.x, cgo.TargetY + bounds.y, bounds.Wdt, bounds.Hgt,
		                      active ? MenuDesign::Selection : MenuDesign::ButtonSecondary, highlight || active ? MenuDesign::Accent : 0x00000000);
	}

	std::string Shorten(const std::string &text, size_t length)
	{
		if (text.size() <= length) return text;
		// not in the middle of a character
		while (length && (static_cast<unsigned char>(text[length]) & 0xc0) == 0x80) --length;
		return text.substr(0, length) + "...";
	}

	// Text that is made smaller if there is not enough room
	void DrawFitted(C4TargetFacet &cgo, const char *text, float x, const C4Rect &bounds, int32_t room, uint32_t clr, int align)
	{
		auto &font = C4Application::Instance().GraphicsResource.TextFont;
		const int32_t width = font.GetTextWidth(text, false);
		const float zoom = width > room ? std::max(0.6f, float(room) / width) : 1.0f;
		C4Application::Instance().pDraw->TextOut(text, font, zoom, cgo.Surface, x, cgo.TargetY + bounds.y + (bounds.Hgt - font.GetFontHeight() * zoom) / 2, clr, align, false);
	}
}

/* Report */

class C4ReportDlg::ReasonButton : public C4GUI::Button
{
public:
	ReasonButton(C4ReportDlg &dlg, int reason, const C4Rect &bounds) : Button(LoadResStr(ReasonNames[reason]), bounds), dlg(dlg), reason(reason) {}

protected:
	void OnPress() override { dlg.reason = reason; }

	void DrawElement(C4TargetFacet &cgo) override
	{
		DrawChoice(cgo, rcBounds, dlg.reason == reason || fDown, HasDrawFocus());
		DrawFitted(cgo, LoadResStr(ReasonNames[reason]), cgo.TargetX + rcBounds.x + rcBounds.Wdt / 2.0f, rcBounds, rcBounds.Wdt - 12, C4GUI::MenuDesign::TextPrimary, ACenter);
	}

private:
	C4ReportDlg &dlg;
	int reason;
};

C4ReportDlg::C4ReportDlg(Subject new_subject)
	: Dialog(GetDialogWidth(), 300 /* set below */, FormatString(LoadResStr(new_subject.is_game ? "IDS_REPORT_TITLEGAME" : "IDS_REPORT_TITLE"), new_subject.is_game ? new_subject.game.c_str() : new_subject.person.name.c_str()).c_str(), false),
	  subject(std::move(new_subject))
{
	CStdFont &font = C4Application::Instance().GraphicsResource.TextFont;
	const int32_t width = GetClientRect().Wdt - 2 * Margin;
	const int32_t button_height = C4GUI::MenuDesign::TouchTargetHeight(36), reason_height = std::min<int32_t>(button_height, 44);
	int32_t y = Gap;

	const int32_t reason_width = (width - Gap) / 2;
	for (int i = 0; i < ReasonCount; ++i)
		AddElement(new ReasonButton(*this, i, C4Rect(Margin + i % 2 * (reason_width + Gap), y + i / 2 * (reason_height + Gap), reason_width, reason_height)));
	y += (ReasonCount + 1) / 2 * (reason_height + Gap);

	const int32_t check_height = std::max<int32_t>(font.GetLineHeight(), C4GUI::MenuDesign::IsTouch() ? 32 : 24);
	block_check = new C4GUI::CheckBox(C4Rect(Margin, y, width, check_height), LoadResStr(subject.is_game ? "IDS_REPORT_BLOCKHOST" : "IDS_REPORT_BLOCK"), true);
	block_check->SetFont(&font, C4GUI::MenuDesign::TextPrimary, C4GUI::MenuDesign::TextSecondary);
	block_check->SetFormStyle(C4GUI::FormVariant::Panel);
	AddElement(block_check);
	y += check_height + Gap / 2;

	auto [hint, hint_height] = font.BreakMessage(LoadResStr("IDS_REPORT_HINT"), width, true);
	AddElement(new C4GUI::Label(hint.c_str(), C4Rect(Margin, y, width, hint_height), ALeft, C4GUI::MenuDesign::TextSecondary, &font, false, false));
	y += hint_height + Gap;

	auto *cancel = new C4GUI::CancelButton(C4Rect(Margin, y, reason_width, button_height));
	AddElement(cancel);
	auto *send = new C4GUI::OKButton(C4Rect(Margin + reason_width + Gap, y, reason_width, button_height));
	send->SetText(LoadResStr("IDS_REPORT_SEND"));
	AddElement(send);
	SetClientSize(GetClientRect().Wdt, y + button_height + Margin);
}

std::string C4ReportDlg::GetReport() const
{
	const auto line = [](const char *name, const std::string &value) { return value.empty() ? std::string() : FormatString("%s: %s\n", LoadResStr(name), value.c_str()); };
	std::string person = subject.person.name;
	if (!subject.person.id.empty()) person += " (" + subject.person.id + ")";
	char date[32] = "";
	const time_t now = time(nullptr);
	if (const tm *local = localtime(&now)) strftime(date, sizeof(date), "%Y-%m-%d %H:%M", local);

	std::string text = line("IDS_REPORT_REASON", LoadResStr(ReasonNames[reason]));
	text += line(subject.is_game ? "IDS_REPORT_HOST" : "IDS_REPORT_PLAYER", person);
	text += line("IDS_REPORT_GAME", subject.game);
	text += line("IDS_CTL_COMMENT", subject.comment);
	text += line("IDS_REPORT_TIME", date);
	text += line("IDS_REPORT_VERSION", C4RELEASE " (" C4_OS ")");
	const auto messages = C4Moderation::GetMessages(subject.person);
	if (!messages.empty())
	{
		text += FormatString("\n%s:\n", LoadResStr("IDS_REPORT_MESSAGES"));
		// Mail apps do not take addresses of any length
		for (const auto &message : messages) text += "- " + Shorten(message, 120) + "\n";
	}
	text += FormatString("\n%s\n", LoadResStr("IDS_REPORT_MORE"));
	return text;
}

void C4ReportDlg::OnClosed(bool ok)
{
	if (ok)
	{
		const std::string report = GetReport();
		// The report is also in the clipboard, as there may be no mail app
		C4Application::Instance().Copy(FormatString("%s\n\n%s", C4Moderation::ContactAddress, report.c_str()));
#ifndef USE_CONSOLE
		OpenURL(C4Moderation::GetMailURL(LoadResStr("IDS_REPORT_SUBJECT"), report).c_str());
#endif
		C4Application::Instance().pGUI->ShowMessage(FormatString(LoadResStr("IDS_REPORT_DONE"), C4Moderation::ContactAddress).c_str(), LoadResStr("IDS_BTN_REPORT"), C4GUI::Ico_Notify);
		if (block_check->GetChecked())
		{
			// Somebody who is in the current game is removed by the host
			const C4Client *client = nullptr;
			if (!subject.is_game && C4Application::Instance().Network.isEnabled())
				while ((client = C4Game::Active().Clients.getClient(client)))
					if (!client->isLocal() && subject.person.id == client->getCore().getInstallID() && subject.person.name == client->getName()) break;
			if (client) C4Moderation::SetClientBlocked(*client, true);
			else C4Moderation::Block(subject.person);
		}
	}
	Dialog::OnClosed(ok);
}

void C4ReportDlg::ShowForClient(int32_t client_id)
{
	const C4Client *client = C4Game::Active().Clients.getClientByID(client_id);
	if (!client || client->isLocal()) return;
	Subject subject;
	subject.person = C4Moderation::GetPerson(client->getCore());
	subject.game = C4Game::Active().ScenarioTitle;
	C4Application::Instance().pGUI->ShowRemoveDlg(new C4ReportDlg(std::move(subject)));
}

void C4ReportDlg::ShowForGame(const C4Network2Reference &game)
{
	Subject subject;
	if (const C4Client *host = game.Parameters.Clients.getHost()) subject.person = C4Moderation::GetPerson(host->getCore());
	subject.game = game.getTitle();
	subject.comment = game.getComment();
	subject.is_game = true;
	C4Application::Instance().pGUI->ShowRemoveDlg(new C4ReportDlg(std::move(subject)));
}

/* Blocked players */

// One blocked player. A tap unblocks them, another one blocks them again.
class C4BlockedPlayersDlg::PersonButton : public C4GUI::Button
{
public:
	PersonButton(C4Moderation::Person person, const C4Rect &bounds) : Button(person.name.c_str(), bounds), person(std::move(person)) {}

protected:
	void OnPress() override
	{
		is_blocked = !is_blocked;
		if (is_blocked) C4Moderation::Block(person);
		else C4Moderation::Unblock(person);
	}

	void DrawElement(C4TargetFacet &cgo) override
	{
		using namespace C4GUI;
		DrawChoice(cgo, rcBounds, fDown, HasDrawFocus() || fMouseOver);
		const float x = cgo.TargetX + rcBounds.x;
		const char *action = LoadResStr(is_blocked ? "IDS_BTN_UNBLOCK" : "IDS_BTN_BLOCKAGAIN");
		const int32_t action_width = C4Application::Instance().GraphicsResource.TextFont.GetTextWidth(action, false);
		DrawFitted(cgo, person.name.c_str(), x + 14, rcBounds, rcBounds.Wdt - action_width - 42, is_blocked ? MenuDesign::TextPrimary : MenuDesign::TextSecondary, ALeft);
		DrawFitted(cgo, action, x + rcBounds.Wdt - 14, rcBounds, action_width, MenuDesign::Accent, ARight);
	}

private:
	C4Moderation::Person person;
	bool is_blocked{true};
};

C4BlockedPlayersDlg::C4BlockedPlayersDlg()
	: Dialog(GetDialogWidth(), std::min<int32_t>(420, C4GUI::GetSafeRect().Hgt - 16), LoadResStr("IDS_DLG_BLOCKEDPLAYERS"), false)
{
	UpdateSize();
	CStdFont &font = C4Application::Instance().GraphicsResource.TextFont;
	const C4Rect area = GetContainedClientRect();
	const int32_t width = area.Wdt - 2 * Margin, height = C4GUI::MenuDesign::TouchTargetHeight(36);
	auto [hint, hint_height] = font.BreakMessage(LoadResStr(C4Moderation::GetBlocked().empty() ? "IDS_MSG_NOBLOCKEDPLAYERS" : "IDS_MSG_BLOCKEDPLAYERS"), width, true);
	AddElement(new C4GUI::Label(hint.c_str(), C4Rect(Margin, Gap, width, hint_height), ALeft, C4GUI::MenuDesign::TextSecondary, &font, false, false));

	const int32_t list_y = Gap + hint_height + Gap, button_y = area.Hgt - Margin - height;
	auto *panel = new C4GUI::Window();
	panel->SetBounds(C4Rect(Margin, list_y, width, button_y - list_y - Gap));
	AddElement(panel);
	auto *list = new C4GUI::ScrollWindow(panel);
	list->SetDecoration(nullptr, true);
	int32_t y = 0;
	const auto &blocked = C4Moderation::GetBlocked();
	// the latest first
	for (auto person = blocked.rbegin(); person != blocked.rend(); ++person, y += height + Gap)
		list->AddElement(new PersonButton(*person, C4Rect(0, y, list->GetContainedClientRect().Wdt - 4, height)));
	list->SetClientHeight(std::max(list->GetBounds().Hgt, y));

	const int32_t button_width = std::min<int32_t>(width, 200);
	AddElement(new C4GUI::CloseButton(LoadResStr("IDS_DLG_CLOSE"), C4Rect((area.Wdt - button_width) / 2, button_y, button_width, height), true));
}

/* Rules */

namespace
{
	class RulesDlg : public C4GUI::Dialog
	{
	public:
		RulesDlg() : Dialog(GetDialogWidth(), std::min<int32_t>(420, C4GUI::GetSafeRect().Hgt - 16), LoadResStr("IDS_DLG_GAMERULES"), false)
		{
			UpdateSize();
			const C4Rect area = GetContainedClientRect();
			const int32_t width = area.Wdt - 2 * Margin, height = C4GUI::MenuDesign::TouchTargetHeight(36);
			const int32_t button_y = area.Hgt - Margin - height, button_width = (width - Gap) / 2;
			C4Rect text_bounds(Margin, Gap, width, button_y - 2 * Gap);
			auto *window = new C4GUI::TextWindow(text_bounds, 0, 0, 0, 100, 4096, "  ", true);
			AddElement(window);
			const std::string text = FormatString(LoadResStr("IDS_MSG_GAMERULES"), C4Moderation::ContactAddress);
			for (size_t i = 0; std::optional<std::string_view> line = GetSection(text, i, '|'); ++i)
				window->AddTextLine(std::string(*line).c_str(), &C4Application::Instance().GraphicsResource.TextFont, C4GUI_MessageFontClr, false, true);
			window->UpdateHeight();
			AddElement(new C4GUI::CancelButton(C4Rect(Margin, button_y, button_width, height)));
			auto *agree = new C4GUI::OKButton(C4Rect(Margin + button_width + Gap, button_y, button_width, height));
			agree->SetText(LoadResStr("IDS_BTN_AGREE"));
			AddElement(agree);
		}

	protected:
		const char *GetID() override { return "RulesDlg"; }
	};
}

bool C4GameRules::IsAccepted()
{
	return !!C4Config::Active().Moderation.RulesAccepted;
}

bool C4GameRules::Ask()
{
	if (IsAccepted()) return true;
	if (!C4Application::Instance().pGUI->ShowModalDlg(new RulesDlg())) return false;
	C4Config::Active().Moderation.RulesAccepted = 1;
	// Phones close apps without asking
	C4Config::Active().Save();
	return true;
}
