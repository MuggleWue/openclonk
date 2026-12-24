/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#include "C4Include.h"
#include "gui/C4HelpSceneView.h"

#include "c4group/C4Components.h"
#include "config/C4Config.h"
#include "config/C4Reloc.h"
#include "game/C4Application.h"
#include "graphics/C4Draw.h"
#include "graphics/C4GraphicsResource.h"
#include "gui/C4StartupRail.h"

#include <cmath>

using namespace C4GUI;
using Kind = C4HelpScene::Kind;

namespace
{
constexpr int32_t fade_time = 450;      // from the end of the scene to its beginning
constexpr int32_t approach_time = 350;  // the finger can be seen before it touches the screen
constexpr int32_t release_time = 350;
constexpr int32_t trail_time = 1000;     // the trail of a swipe stays for a while, because the swipe itself is quick
constexpr float phone_points = 812;     // width of the screen that the scene stands for, see tools/help/record_gestures.py
// Same as in C4TouchGestures.cpp
constexpr float stick_radius = 64, stick_knob = 28, aim_radius = 34, jump_radius = 34, jump_edge = 76;
constexpr float finger_radius = 21;
constexpr float movement_part = 0.38f;

uint32_t WithAlpha(uint32_t clr, float alpha)
{
	return (uint32_t((clr >> 24) * std::clamp(alpha, 0.0f, 1.0f)) << 24) | (clr & 0xffffff);
}

void DrawCircle(C4Surface *surface, float x, float y, float radius, uint32_t fill, uint32_t rim)
{
	MenuDesign::DrawInset(surface, x - radius, y - radius, 2 * radius, 2 * radius, fill, rim, radius);
}
}

float C4HelpSceneView::Area::Points(float points) const
{
	return points * wdt * scale / phone_points;
}

int32_t C4HelpSceneView::GetCaptionHeight()
{
	return C4Application::Instance().GraphicsResource.TextFont.GetFontHeight() + 6;
}

int32_t C4HelpSceneView::GetNeededHeight(const C4HelpScene &scene, int32_t wdt)
{
	return GetCaptionHeight() + wdt * scene.hgt / scene.wdt;
}

C4HelpSceneView::C4HelpSceneView(const C4HelpScene &scene, const C4Rect &bounds) : scene(scene), start(C4TimeMilliseconds::Now())
{
	SetBounds(bounds);
	// Only the scene that is shown takes up memory.
	C4Group graphics;
	if (C4Application::Instance().Reloc.Open(graphics, C4CFN_Graphics) && picture.GetFace().Load(graphics, scene.picture.c_str(), false, true, 0))
		picture.C4FacetSurface::Set(&picture.GetFace(), 0, 0, scene.wdt, scene.hgt);
}

void C4HelpSceneView::DrawElement(C4TargetFacet &cgo)
{
	const bool mirrored = C4Config::Active().Controls.TouchMirrored;
	const Area area{cgo.Surface, cgo.TargetX + float(rcBounds.x), cgo.TargetY + float(rcBounds.y + GetCaptionHeight()), float(rcBounds.Wdt) / scene.wdt, scene.wdt, mirrored};
	const int32_t time = (C4TimeMilliseconds::Now() - start) % (scene.length + fade_time);
	DrawPicture(area, time);
	if (time < scene.length)
	{
		if (std::any_of(scene.fingers.begin(), scene.fingers.end(), [](const auto &finger) { return finger.kind == Kind::Jump; }))
		{
			// The button looks the same as in the game.
			const float x = area.X(scene.wdt * (1 - jump_edge / phone_points)), y = area.Y(scene.hgt - scene.wdt * jump_edge / phone_points), radius = area.Points(jump_radius);
			const bool pressed = std::any_of(scene.fingers.begin(), scene.fingers.end(), [&](const auto &finger) { return finger.kind == Kind::Jump && finger.IsDown(time); });
			DrawCircle(area.surface, x, y, radius, pressed ? MenuDesign::Selection : MenuDesign::Panel, pressed ? MenuDesign::Accent : MenuDesign::Stroke);
			const float size = radius * 0.42f;
			const auto stroke = [&](float x1, float y1, float x2, float y2)
			{ DrawFormStroke(area.surface, x + x1 * size, y + y1 * size, x + x2 * size, y + y2 * size, radius * 0.11f, MenuDesign::TextPrimary); };
			stroke(0, -1, 0, 0.55f);
			stroke(-0.65f, -0.35f, 0, -1);
			stroke(0.65f, -0.35f, 0, -1);
			stroke(-0.75f, 1, 0.75f, 1);
		}
		DrawMenu(area, time);
		for (const auto &finger : scene.fingers) DrawFinger(area, finger, time);
	}
	DrawCaption(area, std::min(time, scene.length));
	MenuDesign::DrawInset(area.surface, area.x, area.y, rcBounds.Wdt, rcBounds.Hgt - GetCaptionHeight(), 0x00000000, MenuDesign::Stroke, 3.0f);
}

void C4HelpSceneView::DrawPicture(const Area &area, int32_t time) const
{
	if (!picture.Surface) return;
	auto *draw = C4Application::Instance().pDraw;
	const auto view = scene.GetView(time);
	const float view_wdt = scene.wdt / view.zoom, view_hgt = scene.hgt / view.zoom;
	const float view_x = std::clamp(view.x - view_wdt / 2, 0.0f, scene.wdt - view_wdt), view_y = std::clamp(view.y - view_hgt / 2, 0.0f, scene.hgt - view_hgt);
	C4BltTransform mirror;
	mirror.SetMoveScale(2 * area.x + area.wdt * area.scale, 0, -1, 1);
	const C4BltTransform *transform = area.mirrored ? &mirror : nullptr;
	draw->Blit(picture.Surface, view_x, view_y, view_wdt, view_hgt, area.surface, area.x, area.y, area.wdt * area.scale, scene.hgt * area.scale, false, transform);
	const auto *frame = scene.GetFrame(std::min(time, scene.length));
	if (!frame || !scene.views.empty()) return;
	// At the end, everything fades to how it was at the beginning.
	if (time > scene.length) draw->ActivateBlitModulation(WithAlpha(0xffffffff, 1.0f - float(time - scene.length) / fade_time));
	for (const auto &placed : frame->parts)
	{
		const auto &part = scene.parts[placed.part];
		draw->Blit(picture.Surface, part.x, part.y, part.wdt, part.hgt, area.surface,
		           area.x + placed.x * area.scale, area.y + placed.y * area.scale, part.wdt * area.scale, part.hgt * area.scale, false, transform);
	}
	draw->DeactivateBlitModulation();
}

void C4HelpSceneView::DrawFinger(const Area &area, const C4HelpScene::Finger &finger, int32_t time) const
{
	const auto &first = finger.path.front(), &last = finger.path.back();
	const auto at = finger.GetPosition(time);
	const float x = area.X(at.x), y = area.Y(at.y), radius = area.Points(finger_radius);
	const bool down = finger.IsDown(time);

	if (finger.kind == Kind::Swipe && time >= first.time && time < last.time + trail_time)
	{
		// Wider and brighter towards the finger, with the head of an arrow at the end
		const float alpha = time < last.time ? 1.0f : 1.0f - float(time - last.time) / trail_time;
		const float from_x = area.X(first.x), from_y = area.Y(first.y), dx = x - from_x, dy = y - from_y;
		const float length = std::hypot(dx, dy);
		if (length > 2 * radius)
		{
			const float ux = dx / length * radius, uy = dy / length * radius;
			const uint32_t clr = WithAlpha(0xffffffff, alpha), faint = WithAlpha(0xffffffff, alpha * 0.15f);
			float trail[8] = { from_x - uy * 0.12f, from_y + ux * 0.12f, x - uy * 0.4f, y + ux * 0.4f, x + uy * 0.4f, y - ux * 0.4f, from_x + uy * 0.12f, from_y - ux * 0.12f };
			C4Application::Instance().pDraw->DrawQuadDw(area.surface, trail, faint, clr, clr, faint, nullptr);
			DrawFormStroke(area.surface, x - ux * 1.1f - uy * 1.1f, y - uy * 1.1f + ux * 1.1f, x + ux * 0.2f, y + uy * 0.2f, radius * 0.5f, clr);
			DrawFormStroke(area.surface, x - ux * 1.1f + uy * 1.1f, y - uy * 1.1f - ux * 1.1f, x + ux * 0.2f, y + uy * 0.2f, radius * 0.5f, clr);
		}
	}
	if (time < first.time)
	{
		// The finger comes closer.
		const float progress = 1.0f - float(first.time - time) / approach_time;
		if (progress <= 0) return;
		DrawCircle(area.surface, x, y, radius * (2.0f - progress), WithAlpha(0x50ffffff, progress), WithAlpha(0xffffffff, progress * 0.6f));
		return;
	}
	if (!down)
	{
		// It has left the screen: a ring runs outwards.
		const float progress = float(time - last.time) / release_time;
		if (progress < 1) DrawCircle(area.surface, x, y, radius * (1.0f + progress), 0x00000000, WithAlpha(0xffffffff, 1.0f - progress));
		return;
	}
	if (finger.kind == Kind::Stick)
	{
		const float center_x = area.X(first.x), center_y = area.Y(first.y);
		DrawCircle(area.surface, center_x, center_y, area.Points(stick_radius), 0x38ffffff, 0xb0ffffff);
		DrawCircle(area.surface, x, y, area.Points(stick_knob), 0x50ffffff, 0xffffffff);
	}
	if (finger.kind == Kind::Aim)
		DrawCircle(area.surface, x, y, area.Points(aim_radius), 0x18ffffff, 0xffffffff);
	if (finger.kind == Kind::Hold)
	{
		// A ring that fills up while the finger rests
		const float progress = float(time - first.time) / (last.time - first.time), ring = area.Points(aim_radius);
		DrawCircle(area.surface, x, y, ring, 0x18ffffff, 0x60ffffff);
		constexpr int pieces = 40;
		for (int i = 0; i < pieces * progress; ++i)
		{
			const float a = 2 * float(M_PI) * i / pieces - float(M_PI) / 2, b = 2 * float(M_PI) * (i + 1) / pieces - float(M_PI) / 2;
			DrawFormStroke(area.surface, x + std::cos(a) * ring, y + std::sin(a) * ring, x + std::cos(b) * ring, y + std::sin(b) * ring, radius * 0.3f, MenuDesign::Accent);
		}
	}
	DrawCircle(area.surface, x, y, radius, 0xd0ffffff, MenuDesign::Accent);
	// The touch itself, so that a short tap is noticed
	const float touched = float(time - first.time) / release_time;
	if (touched < 1) DrawCircle(area.surface, x, y, radius * (1.0f + touched), 0x00000000, WithAlpha(0xffffffff, 1.0f - touched));
}

void C4HelpSceneView::DrawMenu(const Area &area, int32_t time) const
{
	if (time < scene.menu_from || time >= scene.menu_to) return;
	// Stands for the player menu. It has no texts, as they could not be read in this size.
	const float progress = std::min(float(time - scene.menu_from) / 200, 1.0f);
	const float wdt = scene.wdt * area.scale * 0.34f, hgt = scene.hgt * area.scale * 0.78f;
	const float x = area.x + (scene.wdt * area.scale - wdt) / 2, y = area.y + (scene.hgt * area.scale - hgt) / 2 + (1 - progress) * 10;
	MenuDesign::DrawInset(area.surface, x, y, wdt, hgt, WithAlpha(0xe0202c3c, progress), WithAlpha(MenuDesign::Stroke, progress), 8.0f);
	static const StartupSymbol::Type symbols[] = { StartupSymbol::Flag, StartupSymbol::Players, StartupSymbol::Save, StartupSymbol::Settings, StartupSymbol::Question };
	constexpr int rows = std::size(symbols);
	const float gap = hgt * 0.04f, row = (hgt - gap) / rows - gap;
	for (int i = 0; i < rows; ++i)
	{
		const float row_y = y + gap + i * (row + gap), size = row * 0.7f;
		MenuDesign::DrawInset(area.surface, x + gap, row_y, wdt - 2 * gap, row, WithAlpha(0x24ffffff, progress), 0x00000000, 5.0f);
		StartupSymbol::Draw(area.surface, symbols[i], x + 2 * gap, row_y + (row - size) / 2, size, WithAlpha(MenuDesign::Accent, progress));
		DrawFormStroke(area.surface, x + 3 * gap + size, row_y + row / 2, x + wdt * (i % 2 ? 0.8f : 0.65f), row_y + row / 2, row * 0.18f, WithAlpha(MenuDesign::TextSecondary, progress));
	}
}

std::string C4HelpSceneView::GetCaption(int32_t time) const
{
	const auto *finger = scene.GetExplained(time);
	if (!finger) return "";
	if (finger->kind == Kind::Drag)
	{
		// Do the two fingers move apart, towards each other or both to one side?
		const auto &path = finger->path;
		const auto *other = &scene.fingers.front();
		for (const auto &candidate : scene.fingers)
			if (&candidate != finger && candidate.path.front().time == path.front().time) other = &candidate;
		const float before = std::abs(path.front().x - other->path.front().x), after = std::abs(path.back().x - other->path.back().x);
		return LoadResStr(after > before + 40 ? "IDS_HELP_GESTURESPREAD" : after < before - 40 ? "IDS_HELP_GESTUREPINCH" : "IDS_HELP_GESTUREPAN");
	}
	if (scene.menu_to) return LoadResStr("IDS_HELP_GESTURETHREE");
	const char *gesture = "";
	switch (finger->kind)
	{
	case Kind::Jump: return LoadResStr("IDS_HELP_GESTUREJUMP");
	case Kind::Stick: gesture = "IDS_HELP_GESTUREDRAG"; break;
	case Kind::Tap: gesture = "IDS_HELP_GESTURETAP"; break;
	case Kind::Hold: gesture = "IDS_HELP_GESTUREHOLD"; break;
	case Kind::Swipe: gesture = "IDS_HELP_GESTURESWIPE"; break;
	case Kind::Aim: gesture = "IDS_HELP_GESTUREAIM"; break;
	case Kind::Drag: break;
	}
	const bool movement = finger->path.front().x < scene.wdt * movement_part;
	return std::string(LoadResStr(movement ? "IDS_HELP_MOVEMENTSIDE" : "IDS_HELP_ACTIONSIDE")) + ": " + LoadResStr(gesture);
}

void C4HelpSceneView::DrawCaption(const Area &area, int32_t time) const
{
	// Above the picture, where it hides nothing
	const std::string caption = GetCaption(time);
	auto &font = C4Application::Instance().GraphicsResource.TextFont;
	C4Application::Instance().pDraw->TextOut(caption.c_str(), font, 1.0f, area.surface, area.x + scene.wdt * area.scale / 2, area.y - GetCaptionHeight() + 1, MenuDesign::Accent, ACenter, false);
}
