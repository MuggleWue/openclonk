/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#include "C4Include.h"
#include "gui/C4StartupRail.h"

#include "game/C4Application.h"
#include "graphics/C4Draw.h"
#include "graphics/C4GraphicsResource.h"

namespace
{
struct RailEntry
{
	C4Startup::DialogID dialog;
	StartupSymbol::Type symbol;
	const char *label;
};

const RailEntry rail_entries[] =
{
	{ C4Startup::SDID_Main,    StartupSymbol::Home,     "IDS_NAV_HOME" },
	{ C4Startup::SDID_ScenSel, StartupSymbol::Play,     "IDS_NAV_PLAY" },
	{ C4Startup::SDID_NetJoin, StartupSymbol::Network,  "IDS_NAV_NETWORK" },
	{ C4Startup::SDID_PlrSel,  StartupSymbol::Players,  "IDS_NAV_PLAYERS" },
#if OC_ONLINE_SERVICES
	{ C4Startup::SDID_Mods,    StartupSymbol::Mods,     "IDS_NAV_MODS" },
#endif
	{ C4Startup::SDID_Options, StartupSymbol::Settings, "IDS_NAV_SETTINGS" },
	{ C4Startup::SDID_About,   StartupSymbol::About,    "IDS_NAV_ABOUT" },
};

class RailButton : public C4GUI::Button
{
public:
	RailButton(const RailEntry &entry, const C4Rect &bounds)
		: Button("", bounds), entry(entry), label(LoadResStr(entry.label))
	{
		SetToolTip(label.c_str());
	}

protected:
	bool IsFocusOnClick() override { return false; }

	bool IsCurrent() const { return C4Startup::GetSection() == entry.dialog; }

	void OnPress() override
	{
		if (!IsCurrent() || C4Startup::GetCurrentID() != entry.dialog)
			C4Startup::Get()->Navigate(entry.dialog);
	}

	void DrawElement(C4TargetFacet &cgo) override
	{
		using namespace C4GUI;
		const float x = cgo.TargetX + rcBounds.x, y = cgo.TargetY + rcBounds.y, wdt = rcBounds.Wdt, hgt = rcBounds.Hgt;
		const bool current = IsCurrent();
		const bool highlight = HasDrawFocus() || (fMouseOver && IsInActiveDlg(false));
		if (current || fDown || highlight)
			MenuDesign::DrawInset(cgo.Surface, x + 4, y + 2, wdt - 8, hgt - 4, current ? MenuDesign::Selection : fDown ? MenuDesign::Button : MenuDesign::ButtonSecondary,
			                      HasDrawFocus() ? MenuDesign::Accent : 0x00000000, 14.0f);
		auto &font = C4Application::Instance().GraphicsResource.TextFont;
		const float scale = 0.72f, text_hgt = font.GetFontHeight() * scale;
		const float symbol_size = std::max(16.0f, std::min(26.0f, hgt - text_hgt - 12));
		const float top = y + (hgt - symbol_size - text_hgt - 2) / 2;
		const uint32_t clr = current ? 0xffffffff : MenuDesign::TextPrimary;
		StartupSymbol::Draw(cgo.Surface, entry.symbol, x + (wdt - symbol_size) / 2, top, symbol_size, clr);
		C4Application::Instance().pDraw->TextOut(label.c_str(), font, scale, cgo.Surface, x + wdt / 2, top + symbol_size + 2, clr, ACenter, false);
	}

private:
	const RailEntry &entry;
	std::string label;
};
}

/* Symbols */

void StartupSymbol::Draw(C4Surface *sfc, Type type, float x, float y, float size, uint32_t clr)
{
	const float w = std::max(1.5f, size * 0.085f);
	const auto line = [&](float x1, float y1, float x2, float y2)
	{ C4GUI::DrawFormStroke(sfc, x + x1 * size, y + y1 * size, x + x2 * size, y + y2 * size, w, clr); };
	const auto arc = [&](float cx, float cy, float r, float from, float to)
	{
		const int segments = std::max(4, int((to - from) * 4));
		for (int i = 0; i < segments; ++i)
		{
			const float a = from + (to - from) * i / segments, b = from + (to - from) * (i + 1) / segments;
			line(cx + std::cos(a) * r, cy + std::sin(a) * r, cx + std::cos(b) * r, cy + std::sin(b) * r);
		}
	};
	const auto dot = [&](float cx, float cy, float r)
	{ C4GUI::DrawFormDot(sfc, x + cx * size, y + cy * size, r * size, clr); };
	const float pi = float(M_PI);
	switch (type)
	{
	case Home:
		line(0.08f, 0.5f, 0.5f, 0.12f); line(0.5f, 0.12f, 0.92f, 0.5f);
		line(0.2f, 0.42f, 0.2f, 0.88f); line(0.8f, 0.42f, 0.8f, 0.88f); line(0.2f, 0.88f, 0.8f, 0.88f);
		line(0.42f, 0.88f, 0.42f, 0.62f); line(0.42f, 0.62f, 0.58f, 0.62f); line(0.58f, 0.62f, 0.58f, 0.88f);
		break;
	case Play:
	{
		float vtx[8] = { x + 0.24f * size, y + 0.12f * size, x + 0.88f * size, y + 0.5f * size, x + 0.24f * size, y + 0.88f * size, x + 0.24f * size, y + 0.88f * size };
		C4Application::Instance().pDraw->DrawQuadDw(sfc, vtx, clr, clr, clr, clr, nullptr);
		break;
	}
	case Learn:
		line(0.04f, 0.36f, 0.5f, 0.16f); line(0.5f, 0.16f, 0.96f, 0.36f); line(0.96f, 0.36f, 0.5f, 0.56f); line(0.5f, 0.56f, 0.04f, 0.36f);
		line(0.24f, 0.48f, 0.24f, 0.74f); line(0.76f, 0.48f, 0.76f, 0.74f); arc(0.5f, 0.6f, 0.29f, pi * 0.15f, pi * 0.85f);
		line(0.92f, 0.38f, 0.92f, 0.72f);
		break;
	case Network:
		arc(0.5f, 0.5f, 0.42f, 0, 2 * pi);
		line(0.08f, 0.5f, 0.92f, 0.5f);
		for (int side = -1; side <= 1; side += 2)
			for (int i = 0; i < 8; ++i)
			{
				const float a = -pi / 2 + pi * i / 8, b = -pi / 2 + pi * (i + 1) / 8;
				line(0.5f + side * 0.19f * std::cos(a), 0.5f + 0.42f * std::sin(a), 0.5f + side * 0.19f * std::cos(b), 0.5f + 0.42f * std::sin(b));
			}
		break;
	case Players:
		arc(0.5f, 0.3f, 0.19f, 0, 2 * pi);
		arc(0.5f, 0.92f, 0.34f, pi, 2 * pi);
		line(0.16f, 0.92f, 0.84f, 0.92f);
		break;
	case Mods:
		for (int i = 0; i < 4; ++i)
		{
			const float bx = i % 2 ? 0.56f : 0.12f, by = i / 2 ? 0.56f : 0.12f;
			if (i == 1)
			{
				line(bx + 0.16f, by - 0.04f, bx + 0.16f, by + 0.36f);
				line(bx - 0.04f, by + 0.16f, bx + 0.36f, by + 0.16f);
				continue;
			}
			line(bx, by, bx + 0.32f, by); line(bx + 0.32f, by, bx + 0.32f, by + 0.32f);
			line(bx + 0.32f, by + 0.32f, bx, by + 0.32f); line(bx, by + 0.32f, bx, by);
		}
		break;
	case Settings:
	{
		const float knobs[] = { 0.68f, 0.32f, 0.58f };
		for (int i = 0; i < 3; ++i)
		{
			const float ly = 0.22f + 0.28f * i;
			line(0.08f, ly, 0.92f, ly);
			dot(knobs[i], ly, 0.11f);
		}
		break;
	}
	case About:
		arc(0.5f, 0.5f, 0.42f, 0, 2 * pi);
		dot(0.5f, 0.3f, 0.06f);
		line(0.5f, 0.46f, 0.5f, 0.72f);
		break;
	case Exit:
		arc(0.5f, 0.54f, 0.36f, -pi * 0.3f, pi * 1.3f);
		line(0.5f, 0.08f, 0.5f, 0.5f);
		break;
	case Notes:
		line(0.2f, 0.1f, 0.8f, 0.1f); line(0.8f, 0.1f, 0.8f, 0.9f); line(0.8f, 0.9f, 0.2f, 0.9f); line(0.2f, 0.9f, 0.2f, 0.1f);
		line(0.34f, 0.32f, 0.66f, 0.32f); line(0.34f, 0.5f, 0.66f, 0.5f); line(0.34f, 0.68f, 0.54f, 0.68f);
		break;
	case Editor:
		line(0.14f, 0.86f, 0.24f, 0.62f); line(0.24f, 0.62f, 0.74f, 0.12f); line(0.74f, 0.12f, 0.88f, 0.26f);
		line(0.88f, 0.26f, 0.38f, 0.76f); line(0.38f, 0.76f, 0.14f, 0.86f);
		break;
	case Record:
		arc(0.5f, 0.5f, 0.42f, 0, 2 * pi);
		dot(0.5f, 0.5f, 0.22f);
		break;
	case Games:
		// gamepad
		line(0.28f, 0.24f, 0.72f, 0.24f);
		arc(0.28f, 0.48f, 0.24f, pi * 0.75f, pi * 1.5f); arc(0.72f, 0.48f, 0.24f, -pi * 0.5f, pi * 0.25f);
		line(0.11f, 0.65f, 0.08f, 0.72f); line(0.89f, 0.65f, 0.92f, 0.72f);
		arc(0.17f, 0.74f, 0.09f, pi * 0.25f, pi * 1.1f); arc(0.83f, 0.74f, 0.09f, -pi * 0.1f, pi * 0.75f);
		line(0.235f, 0.8f, 0.37f, 0.66f); line(0.765f, 0.8f, 0.63f, 0.66f); line(0.37f, 0.66f, 0.63f, 0.66f);
		line(0.2f, 0.45f, 0.4f, 0.45f); line(0.3f, 0.35f, 0.3f, 0.55f);
		dot(0.64f, 0.51f, 0.05f); dot(0.76f, 0.39f, 0.05f);
		break;
	case Chat:
	case Comment:
		// speech bubble
		line(0.24f, 0.14f, 0.76f, 0.14f); line(0.92f, 0.3f, 0.92f, 0.54f); line(0.76f, 0.7f, 0.46f, 0.7f); line(0.08f, 0.54f, 0.08f, 0.3f);
		arc(0.24f, 0.3f, 0.16f, pi, pi * 1.5f); arc(0.76f, 0.3f, 0.16f, -pi * 0.5f, 0);
		arc(0.76f, 0.54f, 0.16f, 0, pi * 0.5f); arc(0.24f, 0.54f, 0.16f, pi * 0.5f, pi);
		line(0.46f, 0.7f, 0.26f, 0.88f); line(0.26f, 0.88f, 0.26f, 0.7f);
		if (type == Chat)
			for (int i = -1; i <= 1; ++i) dot(0.5f + 0.19f * i, 0.42f, 0.055f);
		else
		{
			line(0.28f, 0.34f, 0.72f, 0.34f); line(0.28f, 0.5f, 0.56f, 0.5f);
		}
		break;
	case League:
		// cup
		line(0.28f, 0.1f, 0.72f, 0.1f); line(0.28f, 0.1f, 0.28f, 0.36f); line(0.72f, 0.1f, 0.72f, 0.36f);
		arc(0.5f, 0.36f, 0.22f, 0, pi);
		line(0.28f, 0.2f, 0.1f, 0.2f); arc(0.28f, 0.2f, 0.18f, pi * 0.5f, pi);
		line(0.72f, 0.2f, 0.9f, 0.2f); arc(0.72f, 0.2f, 0.18f, 0, pi * 0.5f);
		line(0.5f, 0.58f, 0.5f, 0.88f); line(0.3f, 0.88f, 0.7f, 0.88f);
		break;
	case Lock:
	case Unlock:
		line(0.18f, 0.46f, 0.82f, 0.46f); line(0.82f, 0.46f, 0.82f, 0.9f); line(0.82f, 0.9f, 0.18f, 0.9f); line(0.18f, 0.9f, 0.18f, 0.46f);
		line(0.3f, 0.46f, 0.3f, 0.3f); arc(0.5f, 0.3f, 0.2f, pi, 2 * pi);
		if (type == Lock) line(0.7f, 0.3f, 0.7f, 0.46f);
		dot(0.5f, 0.68f, 0.07f);
		break;
	case Update:
		line(0.5f, 0.08f, 0.5f, 0.62f); line(0.28f, 0.42f, 0.5f, 0.64f); line(0.72f, 0.42f, 0.5f, 0.64f);
		line(0.12f, 0.66f, 0.12f, 0.88f); line(0.12f, 0.88f, 0.88f, 0.88f); line(0.88f, 0.88f, 0.88f, 0.66f);
		break;
	case Clock:
		arc(0.5f, 0.5f, 0.42f, 0, 2 * pi);
		line(0.5f, 0.24f, 0.5f, 0.52f); line(0.5f, 0.52f, 0.68f, 0.62f);
		break;
	case Join:
		// arrow into a door
		line(0.5f, 0.1f, 0.88f, 0.1f); line(0.88f, 0.1f, 0.88f, 0.9f); line(0.88f, 0.9f, 0.5f, 0.9f);
		line(0.08f, 0.5f, 0.62f, 0.5f); line(0.42f, 0.3f, 0.62f, 0.5f); line(0.42f, 0.7f, 0.62f, 0.5f);
		break;
	case Star:
		for (int i = 0; i < 10; ++i)
		{
			const float a = -pi / 2 + pi * i / 5, b = a + pi / 5;
			const float ra = i % 2 ? 0.2f : 0.45f, rb = i % 2 ? 0.45f : 0.2f;
			line(0.5f + ra * std::cos(a), 0.53f + ra * std::sin(a), 0.5f + rb * std::cos(b), 0.53f + rb * std::sin(b));
		}
		break;
	case Folder:
		line(0.08f, 0.24f, 0.08f, 0.76f); line(0.92f, 0.38f, 0.92f, 0.76f);
		arc(0.16f, 0.76f, 0.08f, pi * 0.5f, pi); arc(0.84f, 0.76f, 0.08f, 0, pi * 0.5f); line(0.16f, 0.84f, 0.84f, 0.84f);
		arc(0.16f, 0.24f, 0.08f, pi, pi * 1.5f); line(0.16f, 0.16f, 0.38f, 0.16f); line(0.38f, 0.16f, 0.48f, 0.3f);
		line(0.48f, 0.3f, 0.84f, 0.3f); arc(0.84f, 0.38f, 0.08f, -pi * 0.5f, 0);
		line(0.08f, 0.46f, 0.92f, 0.46f);
		break;
	case Book:
		line(0.5f, 0.24f, 0.5f, 0.86f);
		for (int side = -1; side <= 1; side += 2)
		{
			line(0.5f, 0.24f, 0.5f + side * 0.14f, 0.16f); line(0.5f + side * 0.14f, 0.16f, 0.5f + side * 0.42f, 0.16f);
			line(0.5f + side * 0.42f, 0.16f, 0.5f + side * 0.42f, 0.78f);
			line(0.5f + side * 0.42f, 0.78f, 0.5f + side * 0.14f, 0.78f); line(0.5f + side * 0.14f, 0.78f, 0.5f, 0.86f);
		}
		break;
	case Save:
		line(0.12f, 0.12f, 0.7f, 0.12f); line(0.7f, 0.12f, 0.88f, 0.3f); line(0.88f, 0.3f, 0.88f, 0.88f); line(0.88f, 0.88f, 0.12f, 0.88f); line(0.12f, 0.88f, 0.12f, 0.12f);
		line(0.32f, 0.12f, 0.32f, 0.34f); line(0.32f, 0.34f, 0.62f, 0.34f); line(0.62f, 0.34f, 0.62f, 0.12f);
		line(0.28f, 0.88f, 0.28f, 0.58f); line(0.28f, 0.58f, 0.72f, 0.58f); line(0.72f, 0.58f, 0.72f, 0.88f);
		break;
	case Warning:
		line(0.5f, 0.1f, 0.94f, 0.86f); line(0.94f, 0.86f, 0.06f, 0.86f); line(0.06f, 0.86f, 0.5f, 0.1f);
		line(0.5f, 0.38f, 0.5f, 0.6f);
		dot(0.5f, 0.73f, 0.05f);
		break;
	case Picture:
		// landscape with sun
		line(0.08f, 0.16f, 0.92f, 0.16f); line(0.92f, 0.16f, 0.92f, 0.84f); line(0.92f, 0.84f, 0.08f, 0.84f); line(0.08f, 0.84f, 0.08f, 0.16f);
		line(0.08f, 0.74f, 0.36f, 0.46f); line(0.36f, 0.46f, 0.6f, 0.7f); line(0.6f, 0.7f, 0.72f, 0.58f); line(0.72f, 0.58f, 0.92f, 0.76f);
		dot(0.7f, 0.35f, 0.075f);
		break;
	case Cube:
		line(0.5f, 0.06f, 0.88f, 0.28f); line(0.88f, 0.28f, 0.88f, 0.72f); line(0.88f, 0.72f, 0.5f, 0.94f);
		line(0.5f, 0.94f, 0.12f, 0.72f); line(0.12f, 0.72f, 0.12f, 0.28f); line(0.12f, 0.28f, 0.5f, 0.06f);
		line(0.12f, 0.28f, 0.5f, 0.5f); line(0.88f, 0.28f, 0.5f, 0.5f); line(0.5f, 0.5f, 0.5f, 0.94f);
		break;
	case Package:
		line(0.08f, 0.14f, 0.92f, 0.14f); line(0.92f, 0.14f, 0.92f, 0.36f); line(0.92f, 0.36f, 0.08f, 0.36f); line(0.08f, 0.36f, 0.08f, 0.14f);
		line(0.15f, 0.36f, 0.15f, 0.88f); line(0.15f, 0.88f, 0.85f, 0.88f); line(0.85f, 0.88f, 0.85f, 0.36f);
		line(0.38f, 0.54f, 0.62f, 0.54f);
		break;
	case Group:
		arc(0.36f, 0.32f, 0.17f, 0, 2 * pi);
		arc(0.36f, 0.88f, 0.29f, pi, 2 * pi); line(0.07f, 0.88f, 0.65f, 0.88f);
		arc(0.66f, 0.32f, 0.17f, -pi * 0.5f, pi * 0.5f);
		arc(0.68f, 0.88f, 0.27f, -pi * 0.45f, 0); line(0.8f, 0.88f, 0.95f, 0.88f);
		break;
	case Check:
		arc(0.5f, 0.5f, 0.42f, 0, 2 * pi);
		line(0.3f, 0.52f, 0.44f, 0.66f); line(0.44f, 0.66f, 0.7f, 0.36f);
		break;
	case Question:
		arc(0.5f, 0.5f, 0.42f, 0, 2 * pi);
		arc(0.5f, 0.38f, 0.13f, -pi, pi * 0.4f); line(0.54f, 0.5f, 0.5f, 0.6f);
		dot(0.5f, 0.74f, 0.055f);
		break;
	case Search:
		arc(0.42f, 0.42f, 0.3f, 0, 2 * pi);
		line(0.64f, 0.64f, 0.9f, 0.9f);
		break;
	case Next:
		arc(0.5f, 0.5f, 0.42f, 0, 2 * pi);
		line(0.42f, 0.3f, 0.62f, 0.5f); line(0.62f, 0.5f, 0.42f, 0.7f);
		break;
	case Paw:
		dot(0.17f, 0.46f, 0.09f); dot(0.38f, 0.24f, 0.1f); dot(0.62f, 0.24f, 0.1f); dot(0.83f, 0.46f, 0.09f);
		dot(0.5f, 0.6f, 0.17f); dot(0.38f, 0.74f, 0.12f); dot(0.62f, 0.74f, 0.12f);
		break;
	case Leaf:
		arc(0.88f, 0.88f, 0.76f, pi, pi * 1.5f); arc(0.12f, 0.12f, 0.76f, 0, pi * 0.5f);
		line(0.08f, 0.92f, 0.66f, 0.34f);
		break;
	case Cart:
		line(0.06f, 0.24f, 0.94f, 0.24f); line(0.06f, 0.24f, 0.18f, 0.64f); line(0.94f, 0.24f, 0.82f, 0.64f); line(0.18f, 0.64f, 0.82f, 0.64f);
		arc(0.32f, 0.79f, 0.11f, 0, 2 * pi); arc(0.68f, 0.79f, 0.11f, 0, 2 * pi);
		break;
	case Tool:
		// pickaxe
		line(0.12f, 0.88f, 0.7f, 0.3f);
		arc(0.3f, 0.7f, 0.57f, -pi * 0.56f, pi * 0.06f);
		break;
	case Sword:
		line(0.9f, 0.1f, 0.32f, 0.68f); line(0.2f, 0.52f, 0.48f, 0.8f); line(0.34f, 0.66f, 0.12f, 0.88f);
		break;
	case Flag:
		line(0.2f, 0.08f, 0.2f, 0.92f); line(0.2f, 0.12f, 0.86f, 0.12f); line(0.86f, 0.12f, 0.7f, 0.34f); line(0.7f, 0.34f, 0.86f, 0.56f); line(0.86f, 0.56f, 0.2f, 0.56f);
		break;
	case Tap:
		dot(0.5f, 0.5f, 0.15f); arc(0.5f, 0.5f, 0.32f, 0, 2 * pi);
		break;
	case Hold:
		dot(0.5f, 0.5f, 0.15f); arc(0.5f, 0.5f, 0.28f, 0, 2 * pi); arc(0.5f, 0.5f, 0.43f, 0, 2 * pi);
		break;
	case DragSide:
		dot(0.5f, 0.5f, 0.13f);
		line(0.72f, 0.5f, 0.95f, 0.5f); line(0.84f, 0.38f, 0.95f, 0.5f); line(0.84f, 0.62f, 0.95f, 0.5f);
		line(0.28f, 0.5f, 0.05f, 0.5f); line(0.16f, 0.38f, 0.05f, 0.5f); line(0.16f, 0.62f, 0.05f, 0.5f);
		break;
	case DragUp:
		dot(0.5f, 0.78f, 0.15f);
		line(0.5f, 0.54f, 0.5f, 0.08f); line(0.32f, 0.26f, 0.5f, 0.08f); line(0.68f, 0.26f, 0.5f, 0.08f);
		break;
	case DragDown:
		dot(0.5f, 0.22f, 0.15f);
		line(0.5f, 0.46f, 0.5f, 0.92f); line(0.32f, 0.74f, 0.5f, 0.92f); line(0.68f, 0.74f, 0.5f, 0.92f);
		break;
	case HoldDrag:
		dot(0.28f, 0.72f, 0.12f); arc(0.28f, 0.72f, 0.23f, 0, 2 * pi);
		line(0.52f, 0.48f, 0.9f, 0.1f); line(0.64f, 0.1f, 0.9f, 0.1f); line(0.9f, 0.36f, 0.9f, 0.1f);
		break;
	case Stick:
		arc(0.5f, 0.5f, 0.43f, 0, 2 * pi); dot(0.63f, 0.4f, 0.17f);
		break;
	case Swipe:
		dot(0.24f, 0.76f, 0.13f);
		line(0.4f, 0.6f, 0.9f, 0.1f); line(0.64f, 0.1f, 0.9f, 0.1f); line(0.9f, 0.36f, 0.9f, 0.1f);
		line(0.22f, 0.5f, 0.42f, 0.3f); line(0.5f, 0.78f, 0.7f, 0.58f);
		break;
	case TwoFingers:
		dot(0.36f, 0.64f, 0.12f); dot(0.64f, 0.36f, 0.12f);
		line(0.24f, 0.76f, 0.08f, 0.92f); line(0.08f, 0.7f, 0.08f, 0.92f); line(0.3f, 0.92f, 0.08f, 0.92f);
		line(0.76f, 0.24f, 0.92f, 0.08f); line(0.7f, 0.08f, 0.92f, 0.08f); line(0.92f, 0.3f, 0.92f, 0.08f);
		break;
	case ThreeFingers:
		dot(0.2f, 0.6f, 0.13f); dot(0.5f, 0.4f, 0.13f); dot(0.8f, 0.54f, 0.13f);
		break;
	case SandCastle:
		line(0.08f, 0.92f, 0.08f, 0.5f); line(0.08f, 0.5f, 0.22f, 0.5f); line(0.22f, 0.5f, 0.22f, 0.6f); line(0.22f, 0.6f, 0.36f, 0.6f);
		line(0.36f, 0.6f, 0.36f, 0.34f); line(0.36f, 0.34f, 0.64f, 0.34f); line(0.64f, 0.34f, 0.64f, 0.6f);
		line(0.64f, 0.6f, 0.78f, 0.6f); line(0.78f, 0.6f, 0.78f, 0.5f); line(0.78f, 0.5f, 0.92f, 0.5f); line(0.92f, 0.5f, 0.92f, 0.92f);
		line(0.92f, 0.92f, 0.08f, 0.92f);
		line(0.42f, 0.92f, 0.42f, 0.8f); arc(0.5f, 0.8f, 0.08f, pi, 2 * pi); line(0.58f, 0.8f, 0.58f, 0.92f);
		line(0.5f, 0.34f, 0.5f, 0.06f); line(0.5f, 0.06f, 0.72f, 0.13f); line(0.72f, 0.13f, 0.5f, 0.21f);
		break;
	case Plus:
		line(0.5f, 0.14f, 0.5f, 0.86f);
		[[fallthrough]];
	case Minus:
		line(0.14f, 0.5f, 0.86f, 0.5f);
		break;
	case Block:
		arc(0.5f, 0.5f, 0.4f, 0, 2 * pi);
		line(0.22f, 0.22f, 0.78f, 0.78f);
		break;
	case Trash:
		line(0.12f, 0.24f, 0.88f, 0.24f); line(0.38f, 0.24f, 0.38f, 0.1f); line(0.38f, 0.1f, 0.62f, 0.1f); line(0.62f, 0.1f, 0.62f, 0.24f);
		line(0.22f, 0.24f, 0.28f, 0.9f); line(0.28f, 0.9f, 0.72f, 0.9f); line(0.72f, 0.9f, 0.78f, 0.24f);
		line(0.42f, 0.42f, 0.42f, 0.72f); line(0.58f, 0.42f, 0.58f, 0.72f);
		break;
	case Rotate:
		// clockwise, open at the upper right
		arc(0.5f, 0.54f, 0.36f, 0, pi * 1.65f);
		line(0.66f, 0.22f, 0.68f, 0.02f); line(0.66f, 0.22f, 0.46f, 0.26f);
		break;
	}
}

namespace
{
const uint32_t ErrorColor = 0xffff8a80;

// Globe seen from the side; turn moves the meridians, 0 to 1 is the way from one to the next
void DrawGlobe(C4Surface *sfc, float cx, float cy, float r, float turn, float w, uint32_t clr)
{
	const float pi = float(M_PI);
	const int segments = 28, meridians = 3;
	for (int i = 0; i < segments; ++i)
	{
		const float a = 2 * pi * i / segments, b = 2 * pi * (i + 1) / segments;
		C4GUI::DrawFormStroke(sfc, cx + r * std::cos(a), cy + r * std::sin(a), cx + r * std::cos(b), cy + r * std::sin(b), w, clr);
	}
	C4GUI::DrawFormStroke(sfc, cx - r, cy, cx + r, cy, w, clr);
	for (int m = 0; m < meridians; ++m)
	{
		const float side = std::sin(((m + turn) / meridians - 0.5f) * pi);
		for (int i = 0; i < segments / 2; ++i)
		{
			const float a = -pi / 2 + 2 * pi * i / segments, b = -pi / 2 + 2 * pi * (i + 1) / segments;
			C4GUI::DrawFormStroke(sfc, cx + side * r * std::cos(a), cy + r * std::sin(a), cx + side * r * std::cos(b), cy + r * std::sin(b), w, clr);
		}
	}
}
}

void StartupSymbol::DrawSearching(C4Surface *sfc, float x, float y, float size)
{
	const float pi = float(M_PI), cx = x + size / 2, cy = y + size / 2, w = std::max(1.5f, size * 0.06f);
	// by time, so the speed does not depend on the frame rate
	const uint32_t now = C4TimeMilliseconds::Now().AsInt();
	DrawGlobe(sfc, cx, cy, size * 0.3f, (now % 1200) / 1200.0f, std::max(1.0f, w * 0.7f), C4GUI::MenuDesign::TextSecondary);
	const float head = 2 * pi * (now % 1400) / 1400.0f, r = size * 0.45f, r1 = r - w / 2, r2 = r + w / 2;
	const int segments = 28;
	for (int i = 0; i < segments; ++i)
	{
		// the tail fades out
		const float a = head - pi * 1.4f * (segments - i) / segments, b = head - pi * 1.4f * (segments - i - 1) / segments;
		const uint32_t rgb = C4GUI::MenuDesign::TextPrimary & 0xffffff;
		const uint32_t clr_a = (uint32_t(255 * i / segments) << 24) | rgb, clr_b = (uint32_t(255 * (i + 1) / segments) << 24) | rgb;
		float vtx[8] = { cx + r1 * std::cos(a), cy + r1 * std::sin(a), cx + r2 * std::cos(a), cy + r2 * std::sin(a),
		                 cx + r2 * std::cos(b), cy + r2 * std::sin(b), cx + r1 * std::cos(b), cy + r1 * std::sin(b) };
		C4Application::Instance().pDraw->DrawQuadDw(sfc, vtx, clr_a, clr_a, clr_b, clr_b, nullptr);
	}
	C4GUI::DrawFormDot(sfc, cx + r * std::cos(head), cy + r * std::sin(head), w, 0xffffffff);
}

void StartupSymbol::DrawNoConnection(C4Surface *sfc, float x, float y, float size)
{
	DrawGlobe(sfc, x + size * 0.46f, y + size * 0.46f, size * 0.38f, 0.5f, std::max(1.0f, size * 0.05f), C4GUI::MenuDesign::TextSecondary);
	const float r = size * 0.22f, cx = x + size - r, cy = y + size - r, a = r * 0.4f, w = std::max(1.5f, size * 0.07f);
	C4GUI::DrawFormDot(sfc, cx, cy, r, ErrorColor);
	C4GUI::DrawFormStroke(sfc, cx - a, cy - a, cx + a, cy + a, w, 0xff2a1518);
	C4GUI::DrawFormStroke(sfc, cx + a, cy - a, cx - a, cy + a, w, 0xff2a1518);
}

namespace
{
struct IconSymbol
{
	int32_t icon;
	StartupSymbol::Type symbol;
	enum State { Plain, On, Off } state;
};

const IconSymbol icon_symbols[] =
{
	{ C4GUI::Ico_Ex_RecordOn,      StartupSymbol::Record,   IconSymbol::On },
	{ C4GUI::Ico_Ex_RecordOff,     StartupSymbol::Record,   IconSymbol::Off },
	{ C4GUI::Ico_Ex_InternetOn,    StartupSymbol::Network,  IconSymbol::On },
	{ C4GUI::Ico_Ex_InternetOff,   StartupSymbol::Network,  IconSymbol::Off },
	{ C4GUI::Ico_Ex_LeagueOn,      StartupSymbol::League,   IconSymbol::On },
	{ C4GUI::Ico_Ex_LeagueOff,     StartupSymbol::League,   IconSymbol::Off },
	{ C4GUI::Ico_Ex_Locked,        StartupSymbol::Lock,     IconSymbol::On },
	{ C4GUI::Ico_Ex_Unlocked,      StartupSymbol::Unlock,   IconSymbol::Plain },
	{ C4GUI::Ico_Ex_League,        StartupSymbol::League,   IconSymbol::Plain },
	{ C4GUI::Ico_Ex_LockedFrontal, StartupSymbol::Lock,     IconSymbol::Plain },
	{ C4GUI::Ico_Ex_Update,        StartupSymbol::Update,   IconSymbol::Plain },
	{ C4GUI::Ico_Ex_Chat,          StartupSymbol::Chat,     IconSymbol::Plain },
	{ C4GUI::Ico_Ex_Comment,       StartupSymbol::Comment,  IconSymbol::Plain },
	{ C4GUI::Ico_Ex_GameList,      StartupSymbol::Games,    IconSymbol::Plain },
	{ C4GUI::Ico_Lobby,            StartupSymbol::Clock,    IconSymbol::Plain },
	{ C4GUI::Ico_GameRunning,      StartupSymbol::Play,     IconSymbol::Plain },
	{ C4GUI::Ico_RuntimeJoin,      StartupSymbol::Join,     IconSymbol::Plain },
	{ C4GUI::Ico_OfficialServer,   StartupSymbol::Star,     IconSymbol::Plain },
};

const IconSymbol *FindIconSymbol(int32_t icon)
{
	for (const auto &entry : icon_symbols)
		if (entry.icon == icon) return &entry;
	return nullptr;
}
}

bool StartupSymbol::HasSymbol(int32_t icon)
{
	return (icon & ~0xff) == C4GUI::Ico_Symbol || icon == C4GUI::Ico_NetWait || icon == C4GUI::Ico_Disconnect || icon == C4GUI::Ico_Error || FindIconSymbol(icon);
}

bool StartupSymbol::IsSwitchedOn(int32_t icon)
{
	const auto *entry = FindIconSymbol(icon);
	return entry && entry->state == IconSymbol::On;
}

bool StartupSymbol::DrawIcon(C4Surface *sfc, int32_t icon, float x, float y, float size, bool enabled)
{
	switch (icon)
	{
	case C4GUI::Ico_NetWait: DrawSearching(sfc, x, y, size); return true;
	case C4GUI::Ico_Disconnect: DrawNoConnection(sfc, x, y, size); return true;
	case C4GUI::Ico_Error: Draw(sfc, Warning, x, y, size, ErrorColor); return true;
	}
	if ((icon & ~0xff) == C4GUI::Ico_Symbol)
	{
		Draw(sfc, Type(icon & 0xff), x, y, size, enabled ? C4GUI::MenuDesign::TextPrimary : C4GUI::MenuDesign::TextSecondary);
		return true;
	}
	const auto *entry = FindIconSymbol(icon);
	if (!entry) return false;
	const bool off = entry->state == IconSymbol::Off;
	const uint32_t clr = off || !enabled ? C4GUI::MenuDesign::TextSecondary : C4GUI::MenuDesign::TextPrimary;
	Draw(sfc, entry->symbol, x, y, size, clr);
	// switched off: crossed out, so the state does not depend on the color alone
	if (off) C4GUI::DrawFormStroke(sfc, x + size * 0.06f, y + size * 0.94f, x + size * 0.94f, y + size * 0.06f, std::max(1.5f, size * 0.085f), clr);
	return true;
}

/* Rail */

int32_t C4StartupRail::GetWidth()
{
	return C4GUI::MenuDesign::IsCompact() || C4GUI::MenuDesign::IsTouch() ? 76 : 92;
}

C4StartupRail::C4StartupRail(const C4Rect &bounds)
{
	SetBounds(bounds);
	const int32_t count = std::size(rail_entries), padding = 6;
	const int32_t hgt = std::min<int32_t>(72, (bounds.Hgt - 2 * padding) / count);
	int32_t y = padding;
	for (const auto &entry : rail_entries)
	{
		// the last entry is set apart at the bottom
		if (&entry == &rail_entries[count - 1]) y = bounds.Hgt - padding - hgt;
		AddElement(new RailButton(entry, C4Rect(0, y, bounds.Wdt, hgt)));
		y += hgt;
	}
}

void C4StartupRail::DrawElement(C4TargetFacet &cgo)
{
	C4GUI::MenuDesign::DrawGlass(cgo.Surface, cgo.TargetX + rcBounds.x, cgo.TargetY + rcBounds.y, rcBounds.Wdt, rcBounds.Hgt,
	                             C4GUI::MenuDesign::PanelStrong, C4GUI::MenuDesign::Stroke, 20.0f);
}

/* Cards */

C4StartupCard::C4StartupCard(StartupSymbol::Type symbol, const char *title, const char *description, const C4Rect &bounds, std::function<void()> action, bool primary)
	: Button(title, bounds), symbol(symbol), description(description), action(std::move(action)), primary(primary)
{
	SetToolTip(description);
}

void C4StartupCard::OnPress() { action(); }

void C4StartupCard::DrawElement(C4TargetFacet &cgo)
{
	using namespace C4GUI;
	const float x = cgo.TargetX + rcBounds.x, y = cgo.TargetY + rcBounds.y, wdt = rcBounds.Wdt, hgt = rcBounds.Hgt;
	const bool highlight = HasDrawFocus() || (fMouseOver && IsInActiveDlg(false));
	MenuDesign::DrawGlass(cgo.Surface, x, y, wdt, hgt, fDown ? 0x99589dff : primary ? 0x7a3d7de0 : MenuDesign::PanelStrong,
	                      highlight ? MenuDesign::Accent : MenuDesign::Stroke, 22.0f);
	auto &resources = C4Application::Instance().GraphicsResource;
	const float pad = 18;
	const char *widest = widest_title.empty() ? sText.c_str() : widest_title.c_str();
	const bool large = hgt > 150 && resources.TitleFont.GetTextWidth(widest, true) <= wdt - 2 * pad;
	auto &title_font = large ? resources.TitleFont : resources.CaptionFont;
	const float title_zoom = std::min(1.0f, (wdt - 2 * pad) / std::max(1, title_font.GetTextWidth(widest, true)));
	const float title_hgt = title_font.GetFontHeight() * title_zoom;
	auto &text_font = resources.TextFont;
	const float symbol_size = std::max(24.0f, std::min(56.0f, hgt * 0.26f));
	StartupSymbol::Draw(cgo.Surface, symbol, x + pad, y + pad, symbol_size, 0xffffffff);
	// Texts stand at the bottom, the description below the title.
	auto [text, text_hgt] = text_font.BreakMessage(description.c_str(), int32_t(wdt - 2 * pad), true);
	float text_y = y + hgt - pad - text_hgt;
	const float title_y = text_y - title_hgt - 4;
	if (title_y > y + pad + symbol_size)
		C4Application::Instance().pDraw->TextOut(text.c_str(), text_font, 1.0f, cgo.Surface, x + pad, text_y, primary ? 0xffe4edfb : MenuDesign::TextSecondary, ALeft);
	else
		text_y = y + hgt - pad + 4; // too low: title only
	C4Application::Instance().pDraw->TextOut(sText.c_str(), title_font, title_zoom, cgo.Surface, x + pad, text_y - title_hgt - 4, 0xffffffff, ALeft, true);
}

/* Chips */

C4StartupChip::C4StartupChip(StartupSymbol::Type symbol, const char *text, const C4Rect &bounds, std::function<void()> action)
	: Button(text, bounds), symbol(symbol), action(std::move(action)) {}

int32_t C4StartupChip::GetNeededWidth(const char *text, int32_t height)
{
	std::string shown = text;
	uint32_t hotkey;
	C4GUI::ExpandHotkeyMarkup(shown, hotkey);
	return C4Application::Instance().GraphicsResource.TextFont.GetTextWidth(shown.c_str(), true) + height + 14;
}

void C4StartupChip::OnPress() { action(); }

void C4StartupChip::DrawElement(C4TargetFacet &cgo)
{
	using namespace C4GUI;
	const float x = cgo.TargetX + rcBounds.x, y = cgo.TargetY + rcBounds.y, wdt = rcBounds.Wdt, hgt = rcBounds.Hgt;
	const bool highlight = HasDrawFocus() || (fMouseOver && IsInActiveDlg(false));
	MenuDesign::DrawGlass(cgo.Surface, x, y, wdt, hgt, fDown ? 0x99589dff : MenuDesign::PanelStrong, highlight ? MenuDesign::Accent : MenuDesign::Stroke, hgt / 2);
	const float symbol_size = hgt * 0.42f;
	StartupSymbol::Draw(cgo.Surface, symbol, x + hgt * 0.34f, y + (hgt - symbol_size) / 2, symbol_size, MenuDesign::TextPrimary);
	auto &font = C4Application::Instance().GraphicsResource.TextFont;
	C4Application::Instance().pDraw->TextOut(sText.c_str(), font, 1.0f, cgo.Surface, x + hgt * 0.34f + symbol_size + 8, y + (hgt - font.GetFontHeight()) / 2, MenuDesign::TextPrimary, ALeft, true);
}
