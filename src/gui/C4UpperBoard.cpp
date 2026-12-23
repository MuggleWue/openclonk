/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2001-2009, RedWolf Design GmbH, http://www.clonk.de/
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
#include "C4Include.h"
#include "game/C4Application.h"
#include "config/C4Config.h"
#include "game/C4Game.h"
#include "gui/C4Gui.h"
#include "gui/C4ScriptGuiWindow.h"
#include "player/C4Player.h"
#include "player/C4PlayerList.h"
#include "gui/C4UpperBoard.h"

#include "game/C4GraphicsSystem.h"
#include "graphics/C4Draw.h"
#include "graphics/C4GraphicsResource.h"

C4UpperBoard::C4UpperBoard() = default;

C4UpperBoard::~C4UpperBoard() = default;

void C4UpperBoard::Execute()
{
	if (!C4Config::Active().Graphics.UpperBoard) return;
	Draw(Output);
}

void C4UpperBoard::Draw(C4Facet &cgo)
{
	if (!cgo.Surface) return;
	// Menus take up the whole screen on touch devices.
	auto &menus = C4Game::Active().ScriptGuiRoot;
	const C4Player *player = C4Game::Active().Players.GetLocalByIndex(0);
	if (C4GUI::MenuDesign::IsTouch() && menus && player && menus->HasMenu(player->Number)) return;
	auto &font = C4Application::Instance().GraphicsResource.FontRegular;
	// Scenario title, playing time, clock and frame rate in one line
	std::vector<std::string> sections;
	const int32_t seconds = C4Game::Active().Time;
	sections.push_back(C4Game::Active().ScenarioTitle);
	sections.push_back(FormatString("%02d:%02d:%02d", seconds / 3600, (seconds % 3600) / 60, seconds % 60));
	if (C4Config::Active().Graphics.ShowClock)
	{
		char clock[16];
		const time_t now = time(nullptr);
		strftime(clock, sizeof(clock), "[%H:%M:%S]", localtime(&now));
		sections.emplace_back(clock);
	}
	if (C4Config::Active().General.FPS)
		sections.push_back(FormatString("%d FPS (%d TPS)", C4Application::Instance().GraphicsSystem.GetRenderFPS(), C4Game::Active().FPS));

	const float scale = 0.8f;
	const int32_t gap = 12;
	// Digits differ in width, so a zero is measured for each of them: the board must not twitch.
	std::vector<int32_t> widths;
	int32_t width = gap;
	for (const auto &section : sections)
	{
		std::string measured = section;
		if (&section != &sections.front())
			for (char &c : measured) if (c >= '0' && c <= '9') c = '0';
		widths.push_back(static_cast<int32_t>(font.GetTextWidth(measured.c_str()) * scale));
		width += widths.back() + gap;
	}
	const int32_t height = static_cast<int32_t>(font.GetFontHeight() * scale) + 8;
	const C4SafeInsets &insets = C4GUI::Screen::GetScreenS()->GetSafeInsets();
	const int32_t x = cgo.Wdt - width - std::max<int32_t>(8, insets.Right), y = cgo.Hgt - height - std::max<int32_t>(8, insets.Bottom);
	C4GUI::MenuDesign::DrawGlass(cgo.Surface, x, y, width, height, C4GUI::MenuDesign::Panel, C4GUI::MenuDesign::Stroke, height / 2.0f);
	int32_t text_x = x + gap;
	for (size_t i = 0; i < sections.size(); ++i)
	{
		C4Application::Instance().pDraw->TextOut(sections[i].c_str(), font, scale, cgo.Surface, text_x, y + 4,
		                                         i ? C4GUI::MenuDesign::TextPrimary : C4GUI::MenuDesign::TextSecondary);
		text_x += widths[i] + gap;
	}
}

void C4UpperBoard::Init(C4Facet &cgo)
{
	Output = cgo;
}
