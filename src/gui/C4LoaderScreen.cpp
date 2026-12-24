/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2003-2009, RedWolf Design GmbH, http://www.clonk.de/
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
// startup screen

#include "C4Include.h"
#include "game/C4Application.h"
#include "game/C4Game.h"
#include "config/C4Reloc.h"
#include "c4group/C4Language.h"
#include "gui/C4Gui.h"
#include "gui/C4LoaderScreen.h"

#include "c4group/C4Components.h"
#include "c4group/C4GroupSet.h"
#include "graphics/C4Draw.h"
#include "graphics/C4GraphicsResource.h"
#include "lib/C4Markup.h"
#include "lib/C4Random.h"


C4LoaderScreen::C4LoaderScreen()
{
	// zero fields
	fBlackScreen = false;
}

C4LoaderScreen::~C4LoaderScreen() = default;

bool C4LoaderScreen::Init(std::string loaderSpec)
{
	// Determine loader specification
	if (loaderSpec.empty())
		loaderSpec = "Loader*";

	C4Group *pGroup = nullptr;
	// query groups of equal priority in set
	while ((pGroup=C4Game::Active().GroupSet.FindGroup(C4GSCnt_Loaders, pGroup, true)))
	{
		SeekLoaderScreens(*pGroup, loaderSpec);
	}
	// nothing found? seek in main gfx grp
	C4Group GfxGrp;
	if (loaders.empty())
	{
		// open it
		GfxGrp.Close();
		if (!C4Application::Instance().Reloc.Open(GfxGrp, C4CFN_Graphics))
		{
			LogFatal(FormatString(LoadResStr("IDS_PRC_NOGFXFILE"),C4CFN_Graphics,GfxGrp.GetError()).c_str());
			return false;
		}
		// seek for loaders
		SeekLoaderScreens(GfxGrp, loaderSpec);

		// Still nothing found: fall back to general loader spec in main graphics group
		if (loaders.empty())
		{
			SeekLoaderScreens(GfxGrp, "Loader*");
		}
		// Not even default loaders available? Fail.
		if (loaders.empty())
		{
			LogFatal(FormatString("No loaders found for loader specification: %s", loaderSpec.c_str()).c_str());
			return false;
		}
	}

	// choose random loader
	auto entry = loaders.begin();
	std::advance(entry, UnsyncedRandom(loaders.size()));

	// load loader
	fctBackground.GetFace().SetBackground();
	if (!fctBackground.Load(*(entry->first), entry->second.c_str(), C4FCT_Full, C4FCT_Full, true, 0)) return false;

	// load info
	szInfo.reset();

	// done, success!
	return true;
}

void C4LoaderScreen::SetBlackScreen(bool fIsBlack)
{
	// enabled/disables drawing of loader screen
	fBlackScreen = fIsBlack;
	// will be updated when drawn next time
}

void C4LoaderScreen::SeekLoaderScreens(C4Group &rFromGrp, const std::string &wildcard)
{
	// seek for png, jpg, jpeg, bmp
	std::string filename;
	for (bool found = rFromGrp.FindEntry(wildcard.c_str(), &filename); found; found = rFromGrp.FindNextEntry(wildcard.c_str(), &filename))
	{
		// potential candidate - check file extension
		std::string extension{ GetExtension(filename.c_str()) };
		std::transform(extension.begin(), extension.end(), extension.begin(), ::tolower);
		if (extension == "png" || extension == "jpg" || extension == "jpeg" || extension == "bmp") {
			loaders.emplace(&rFromGrp, std::string(filename.c_str()));
		}
	}
}

const char *C4LoaderScreen::GetStepText(int32_t progress)
{
	// The values are those C4Game passes to SetInitProgress.
	if (progress < 12) return LoadResStr("IDS_MSG_LOADPREPARE");
	if (progress < 60) return LoadResStr("IDS_MSG_LOADOBJECTS");
	if (progress < 88) return LoadResStr("IDS_MSG_LOADLANDSCAPE");
	if (progress < 97) return LoadResStr("IDS_MSG_LOADWORLD");
	return LoadResStr("IDS_MSG_LOADREADY");
}

void C4LoaderScreen::DrawProgress(C4Facet &cgo, int32_t progress)
{
	namespace Design = C4GUI::MenuDesign;
	auto &graphics = C4Application::Instance().GraphicsResource;
	C4Draw *draw = C4Application::Instance().pDraw;
	CStdFont &title_font = graphics.FontCaption, &text_font = graphics.FontRegular;
	progress = Clamp<int32_t>(progress, 0, 100);

	// One surface at the bottom center, so that the artwork stays visible
	const int32_t margin = 20, padding = 18, spacing = 8, bar_height = 10;
	const C4SafeInsets &insets = C4GUI::Screen::GetScreenS()->GetSafeInsets();
	const int32_t wdt = std::min<int32_t>(cgo.Wdt - insets.Left - insets.Right - 2 * margin, 560);
	const int32_t text_wdt = wdt - 2 * padding;
	if (text_wdt <= 0) return;
	std::string title = C4Game::Active().ScenarioTitle;
	C4Markup::StripMarkup(title);
	const int32_t title_height = title.empty() ? 0 : title_font.GetLineHeight() + spacing / 2;
	const int32_t hgt = 2 * padding + title_height + text_font.GetLineHeight() + spacing + bar_height;
	const int32_t x = cgo.X + insets.Left + (cgo.Wdt - insets.Left - insets.Right - wdt) / 2, y = cgo.Y + cgo.Hgt - std::max(margin, insets.Bottom) - hgt;

	// The loading screen is drawn outside of the regular frames
	draw->BeginGlassFrame();
	Design::DrawGlass(cgo.Surface, x, y, wdt, hgt, Design::PanelStrong, Design::Stroke, 20.0f);

	int32_t line_y = y + padding;
	if (!title.empty())
	{
		// Shorten titles that do not fit, by whole UTF-8 characters
		if (title_font.GetTextWidth(title.c_str(), false) > text_wdt)
		{
			while (!title.empty() && title_font.GetTextWidth((title + "...").c_str(), false) > text_wdt)
			{
				while (title.size() > 1 && (title.back() & 0xc0) == 0x80) title.pop_back();
				title.pop_back();
			}
			title += "...";
		}
		draw->TextOut(title.c_str(), title_font, 1.0f, cgo.Surface, x + padding, line_y, Design::TextPrimary, ALeft, false);
		line_y += title_height;
	}
	draw->TextOut(GetStepText(progress), text_font, 1.0f, cgo.Surface, x + padding, line_y, Design::TextPrimary, ALeft, false);
	draw->TextOut(FormatString("%d%%", static_cast<int>(progress)).c_str(), text_font, 1.0f, cgo.Surface, x + wdt - padding, line_y, Design::TextPrimary, ARight, false);
	line_y += text_font.GetLineHeight() + spacing;

	Design::DrawInset(cgo.Surface, x + padding, line_y, text_wdt, bar_height, Design::Button, Design::SpecularSoft, bar_height / 2.0f);
	if (progress > 0)
	{
		// Never narrower than its round ends
		const float fill_wdt = std::max<float>(bar_height, text_wdt * progress / 100.0f);
		Design::DrawInset(cgo.Surface, x + padding, line_y, fill_wdt, bar_height, Design::Accent, Design::Specular, bar_height / 2.0f);
	}
}

void C4LoaderScreen::Draw(C4Facet &cgo, Flag options, int32_t progress)
{
	// simple black screen loader?
	if (fBlackScreen || options == Flag::BLACK)
	{
		C4Application::Instance().pDraw->FillBG();
		return;
	}
	if (options & Flag::BACKGROUND) fctBackground.DrawFullScreen(cgo);
	if (options & Flag::PROGRESS) DrawProgress(cgo, progress);
}
