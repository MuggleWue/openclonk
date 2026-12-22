/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#include "C4Include.h"
#include "platform/C4TouchGestures.h"

#include <SDL3/SDL.h>

#include "game/C4Application.h"
#include "game/C4Game.h"
#include "game/C4Viewport.h"
#include "gui/C4Gui.h"
#include "gui/C4KeyboardInput.h"
#include "gui/C4MouseControl.h"
#include "player/C4Player.h"
#include "player/C4PlayerList.h"

#include <cmath>

namespace
{
// Gesture thresholds in density-independent points, scaled by the window's
// pixel density so gestures feel the same on every screen.
constexpr float kDragThresholdPt = 10.0f;
constexpr float kDoubleTapDistancePt = 30.0f;
constexpr float kWheelStepPt = 40.0f;
constexpr uint64_t kTapMaxMs = 300;
constexpr uint64_t kDoubleTapMaxMs = 300;
constexpr uint64_t kLongPressMs = 500;
constexpr float kPinchStepFactor = 1.3f;

float Distance(float x1, float y1, float x2, float y2)
{
	const float dx = x2 - x1, dy = y2 - y1;
	return std::sqrt(dx * dx + dy * dy);
}

void EmitMouse(int32_t button, float x, float y, uint32_t extra_flags = 0)
{
	const int32_t px = static_cast<int32_t>(x), py = static_cast<int32_t>(y);
	const uint32_t flags = SDL_GetModState() | extra_flags;
	if (button != C4MC_Button_None)
		C4GUI::MouseMove(C4MC_Button_None, px, py, flags, nullptr);
	C4GUI::MouseMove(button, px, py, flags, nullptr);
}

void EmitWheel(float x, float y, bool up)
{
	// Same encoding as SDL_EVENT_MOUSE_WHEEL in C4AbstractApp::HandleSDLEvent.
	const uint32_t flags = up ? (+32) << 16 : static_cast<uint32_t>(-32) << 16;
	EmitMouse(C4MC_Button_Wheel, x, y, flags);
}

bool CanPanCamera()
{
	if (!C4Game::Active().IsRunning) return false;
	auto *screen = C4GUI::Screen::GetScreenS();
	return !screen || !screen->IsActive();
}

void EmitPan(float x, float y)
{
	auto &game = C4Game::Active();
	for (auto *viewport = C4Application::Instance().Viewports.GetFirstViewport(); viewport; viewport = viewport->GetNext())
	{
		const int32_t player_number = viewport->GetPlayer();
		if (player_number == NO_OWNER) continue;
		auto *player = game.Players.Get(player_number);
		if (!player || !player->LocalControl) continue;
		const float zoom = viewport->GetZoom();
		if (zoom <= 0.0f) continue;
		player->ScrollView(-x / zoom, -y / zoom, viewport->ViewWdt / zoom, viewport->ViewHgt / zoom);
		return;
	}
}

void EmitKeyTap(C4KeyCode key)
{
	auto &game = C4Game::Active();
	game.DoKeyboardInput(key, KEYEV_Down, false, false, false, false, nullptr);
	game.DoKeyboardInput(key, KEYEV_Up, false, false, false, false, nullptr);
}
}

C4TouchGestures::Finger *C4TouchGestures::FindFinger(uint64_t id)
{
	for (Finger &finger : fingers_)
		if (finger.down && finger.id == id)
			return &finger;
	return nullptr;
}

int C4TouchGestures::CountDownFingers() const
{
	int count = 0;
	for (const Finger &finger : fingers_)
		if (finger.down)
			++count;
	return count;
}

void C4TouchGestures::ReleaseButtons(Finger &finger)
{
	if (finger.long_press)
		EmitMouse(C4MC_Button_RightUp, finger.x, finger.y);
	else if (finger.dragging)
		EmitMouse(C4MC_Button_LeftUp, finger.x, finger.y);
	finger.dragging = false;
	finger.long_press = false;
}

void C4TouchGestures::EmitTap(const Finger &finger, float scale)
{
	const uint64_t now = SDL_GetTicks();
	if (have_last_tap_ && now - last_tap_time_ <= kDoubleTapMaxMs &&
	    Distance(last_tap_x_, last_tap_y_, finger.x, finger.y) <= kDoubleTapDistancePt * scale)
	{
		EmitMouse(C4MC_Button_LeftDouble, finger.x, finger.y);
		EmitMouse(C4MC_Button_LeftUp, finger.x, finger.y);
		have_last_tap_ = false;
		return;
	}
	EmitMouse(C4MC_Button_LeftDown, finger.x, finger.y);
	EmitMouse(C4MC_Button_LeftUp, finger.x, finger.y);
	last_tap_time_ = now;
	last_tap_x_ = finger.x;
	last_tap_y_ = finger.y;
	have_last_tap_ = true;
}

void C4TouchGestures::HandleTwoFingerMotion(float scale)
{
	Finger *a = &fingers_[0], *b = &fingers_[1];
	if (!a->down || !b->down) return;
	const float mid_x = (a->x + b->x) / 2, mid_y = (a->y + b->y) / 2;
	const float distance = std::max(Distance(a->x, a->y, b->x, b->y), 1.0f);

	if (Distance(a->start_x, a->start_y, a->x, a->y) > kDragThresholdPt * scale ||
	    Distance(b->start_x, b->start_y, b->x, b->y) > kDragThresholdPt * scale)
		two_finger_moved_ = true;

	// Pinch to zoom: mapped to the engine's zoom keys (F5/F6). The baseline
	// is rebased after each step so a long pinch zooms repeatedly.
	const float factor = distance / two_finger_start_distance_;
	if (factor >= kPinchStepFactor)
	{
		EmitKeyTap(K_F5);
		two_finger_start_distance_ = distance;
		two_finger_moved_ = true;
	}
	else if (factor <= 1.0f / kPinchStepFactor)
	{
		EmitKeyTap(K_F6);
		two_finger_start_distance_ = distance;
		two_finger_moved_ = true;
	}

	const float delta_x = mid_x - two_finger_last_mid_x_;
	const float delta_y = mid_y - two_finger_last_mid_y_;
	if (CanPanCamera())
	{
		two_finger_pan_accum_ = 0;
		if (delta_x != 0.0f || delta_y != 0.0f)
			EmitPan(delta_x, delta_y);
	}
	else
	{
		two_finger_pan_accum_ += delta_y;
		const float step = kWheelStepPt * scale;
		while (two_finger_pan_accum_ >= step)
		{
			EmitWheel(mid_x, mid_y, true);
			two_finger_pan_accum_ -= step;
			two_finger_moved_ = true;
		}
		while (two_finger_pan_accum_ <= -step)
		{
			EmitWheel(mid_x, mid_y, false);
			two_finger_pan_accum_ += step;
			two_finger_moved_ = true;
		}
	}
	two_finger_last_mid_x_ = mid_x;
	two_finger_last_mid_y_ = mid_y;
}

void C4TouchGestures::HandleFingerEvent(const SDL_TouchFingerEvent &event)
{
	if (!enabled_) return;

	SDL_Window *window = SDL_GetWindowFromID(event.windowID);
	if (!window) return;
	int width = 0, height = 0;
	SDL_GetWindowSizeInPixels(window, &width, &height);
	if (width <= 0 || height <= 0) return;
	const float density = SDL_GetWindowPixelDensity(window);
	const float scale = density > 0.0f ? density : 1.0f;
	scale_ = scale;
	// Finger coordinates are normalized to the window; the engine works in
	// drawable pixels.
	const float x = event.x * width;
	const float y = event.y * height;
	const uint64_t now = SDL_GetTicks();

	switch (event.type)
	{
	case SDL_EVENT_FINGER_DOWN:
	{
		if (ignore_until_all_up_) break;
		if (FindFinger(event.fingerID)) break; // duplicate down event
		Finger *slot = nullptr;
		for (Finger &finger : fingers_)
			if (!finger.down) { slot = &finger; break; }
		if (!slot) break; // more fingers than tracked; ignore extras
		*slot = Finger{};
		slot->id = event.fingerID;
		slot->down = true;
		slot->x = slot->start_x = x;
		slot->y = slot->start_y = y;
		slot->down_time = now;

		if (CountDownFingers() == 2 && !two_finger_)
		{
			Finger *first = (slot == &fingers_[0]) ? &fingers_[1] : &fingers_[0];
			if (first->dragging || first->long_press)
			{
				// A single-finger gesture is already in progress; leave the
				// extra finger untracked so it cannot perturb it.
				slot->down = false;
				ignore_until_all_up_ = true;
				break;
			}
			two_finger_ = true;
			two_finger_moved_ = false;
			two_finger_start_time_ = std::min(first->down_time, slot->down_time);
			two_finger_start_distance_ = std::max(Distance(first->x, first->y, slot->x, slot->y), 1.0f);
			two_finger_last_mid_x_ = (first->x + slot->x) / 2;
			two_finger_last_mid_y_ = (first->y + slot->y) / 2;
			two_finger_pan_accum_ = 0;
			have_last_tap_ = false;
		}
		break;
	}
	case SDL_EVENT_FINGER_MOTION:
	{
		Finger *finger = FindFinger(event.fingerID);
		if (!finger) break;
		finger->x = x;
		finger->y = y;
		if (two_finger_)
		{
			HandleTwoFingerMotion(scale);
			break;
		}
		if (finger->long_press)
		{
			// Right-button drag.
			EmitMouse(C4MC_Button_None, x, y);
			break;
		}
		if (!finger->dragging && Distance(finger->start_x, finger->start_y, x, y) > kDragThresholdPt * scale)
		{
			finger->dragging = true;
			have_last_tap_ = false;
			EmitMouse(C4MC_Button_LeftDown, finger->start_x, finger->start_y);
		}
		if (finger->dragging)
			EmitMouse(C4MC_Button_None, x, y);
		break;
	}
	case SDL_EVENT_FINGER_UP:
	{
		Finger *finger = FindFinger(event.fingerID);
		if (!finger) break;
		finger->x = x;
		finger->y = y;

		if (two_finger_)
		{
			Finger *other = (finger == &fingers_[0]) ? &fingers_[1] : &fingers_[0];
			const float mid_x = (finger->x + other->x) / 2;
			const float mid_y = (finger->y + other->y) / 2;
			const bool tap = !two_finger_moved_ && (now - two_finger_start_time_ <= kTapMaxMs);
			// End the gesture for both fingers. A physically remaining finger
			// stays untracked and cannot start a new gesture until it lifts
			// and touches down again.
			finger->down = false;
			other->down = false;
			two_finger_ = false;
			if (tap)
			{
				// Two-finger tap: right click.
				EmitMouse(C4MC_Button_RightDown, mid_x, mid_y);
				EmitMouse(C4MC_Button_RightUp, mid_x, mid_y);
			}
			have_last_tap_ = false;
			break;
		}

		if (finger->long_press)
			EmitMouse(C4MC_Button_RightUp, x, y);
		else if (finger->dragging)
			EmitMouse(C4MC_Button_LeftUp, x, y);
		else
			EmitTap(*finger, scale);
		finger->down = false;
		finger->dragging = false;
		finger->long_press = false;
		if (CountDownFingers() == 0)
			ignore_until_all_up_ = false;
		break;
	}
	case SDL_EVENT_FINGER_CANCELED:
	{
		Finger *finger = FindFinger(event.fingerID);
		if (!finger) break;
		ReleaseButtons(*finger);
		finger->down = false;
		if (two_finger_)
		{
			Finger *other = (finger == &fingers_[0]) ? &fingers_[1] : &fingers_[0];
			ReleaseButtons(*other);
			other->down = false;
			two_finger_ = false;
		}
		if (CountDownFingers() == 0)
		{
			ignore_until_all_up_ = false;
			have_last_tap_ = false;
		}
		break;
	}
	default:
		break;
	}
}

void C4TouchGestures::OnTimer()
{
	if (!enabled_ || two_finger_ || ignore_until_all_up_) return;
	const uint64_t now = SDL_GetTicks();
	for (Finger &finger : fingers_)
	{
		if (!finger.down || finger.dragging || finger.long_press) continue;
		if (now - finger.down_time < kLongPressMs) continue;
		// Only fire while the finger still rests at its initial position.
		if (Distance(finger.start_x, finger.start_y, finger.x, finger.y) > kDragThresholdPt * scale_) continue;
		finger.long_press = true;
		have_last_tap_ = false;
		EmitMouse(C4MC_Button_RightDown, finger.x, finger.y);
	}
}
