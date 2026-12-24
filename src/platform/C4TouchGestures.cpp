/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#include "C4Include.h"
#include "platform/C4TouchGestures.h"

#include <SDL3/SDL.h>

#include "config/C4Config.h"
#include "control/C4PlayerControl.h"
#include "game/C4Application.h"
#include "game/C4Game.h"
#include "game/C4Viewport.h"
#include "gui/C4Gui.h"
#include "gui/C4MouseControl.h"
#include "gui/C4ScriptGuiWindow.h"
#include "object/C4Object.h"
#include "object/C4ObjectMenu.h"
#include "player/C4Player.h"
#include "player/C4PlayerList.h"
#ifdef OC_PLATFORM_SAILFISH
#include "platform/C4Sailfish.h"
#endif

#include <cmath>
#include <utility>

namespace
{
// Distances are density-independent points, so gestures need the same movement
// of the finger on every screen.
constexpr float kRestPt = 12.0f;          // a finger that moves less than this rests
constexpr float kStickRadiusPt = 64.0f;   // the stick follows a finger that moves further
constexpr float kFlingPt = 36.0f;
constexpr float kSelectionStepPt = 44.0f;
constexpr float kAimMarkerPt = 34.0f;
constexpr float kJumpButtonPt = 34.0f;      // radius
constexpr float kJumpButtonEdgePt = 76.0f;  // from its centre to the edges of the screen
constexpr float kJumpButtonGapPt = 12.0f;   // from its rim to a notch or system bar
constexpr float kMovementWidthPt = 400.0f;  // at most: thumbs do not get longer on tablets
constexpr float kJumpButtonSlackPt = 6.0f;  // touches just beside it count, too
constexpr float kSteerPt = 24.0f;           // the finger or the stick has to move this far to take over the aim
constexpr uint64_t kTapMs = 280;
constexpr uint64_t kUseDelayMs = 190;     // time to tell a fling from holding
constexpr uint64_t kFlingMs = 350;        // a finger that is already on its way gets this long for the fling
constexpr uint64_t kFlingRestMs = 100;    // unless it stops for this long
constexpr float kFlingRestPt = 4.0f;      // a finger that moves less than this has stopped
constexpr uint64_t kPickUpDelayMs = 380;
constexpr uint64_t kSecondTapMs = 220;
constexpr uint64_t kDoubleTapMs = 400;    // in menus, from lifting the finger to the second touch
constexpr uint64_t kPairMs = 160;         // both fingers have to land within this time
constexpr uint64_t kPeekDelayMs = 480;
constexpr uint64_t kFallThroughMs = 420;

float Distance(float x1, float y1, float x2, float y2)
{
	return std::hypot(x2 - x1, y2 - y1);
}
}

/* Access to the game */

C4Player *C4TouchGestures::GetPlayer(C4Viewport **viewport_out)
{
	auto &game = C4Game::Active();
	if (!game.IsRunning) return nullptr;
	for (auto *viewport = C4Application::Instance().Viewports.GetFirstViewport(); viewport; viewport = viewport->GetNext())
	{
		if (viewport->GetPlayer() == NO_OWNER) continue;
		auto *player = game.Players.Get(viewport->GetPlayer());
		if (!player || !player->LocalControl) continue;
		if (viewport_out) *viewport_out = viewport;
		return player;
	}
	return nullptr;
}

bool C4TouchGestures::Send(std::initializer_list<const char *> controls, bool down) const
{
	auto *player = GetPlayer();
	return player && player->Control.SendControls(controls, down ? C4PlayerControl::CONS_Down : C4PlayerControl::CONS_Up);
}

bool C4TouchGestures::CloseMenu() const
{
	// Ask the Clonk itself: the controls for menus stay enabled when a menu removes itself, e.g. by its close button.
	auto *player = GetPlayer();
	return player && player->Cursor && player->Cursor->Call("GetMenu") && Send({"CancelMenu"}, true);
}

bool C4TouchGestures::HandleBackButton() const
{
	auto *player = GetPlayer();
	if (!player || C4Application::Instance().pGUI->IsActive() || player->Menu.IsActive()) return false;
	if (player->Cursor && player->Cursor->Menu && player->Cursor->Menu->IsActive()) return false;
	auto &script_gui = C4Game::Active().ScriptGuiRoot;
	if (script_gui && script_gui->GetActiveMainWindow(player->Number)) return false;
	return Send({"PlayerMenu"}, true);
}

void C4TouchGestures::SetAim(float x, float y) const
{
	C4Viewport *viewport = nullptr;
	auto *player = GetPlayer(&viewport);
	if (!player) return;
	const C4Rect out = viewport->GetOutputRect();
	x -= out.x;
	y -= out.y;
	float game_x, game_y;
	viewport->WindowToGame(x, y, game_x, game_y);
	player->Control.SetTouchPosition(int32_t(game_x), int32_t(game_y), int32_t(x / viewport->GetGUIZoom()), int32_t(y / viewport->GetGUIZoom()));
}

/* Finger bookkeeping */

C4TouchGestures::Finger *C4TouchGestures::FindFinger(uint64_t id)
{
	for (Finger &finger : fingers_)
		if (finger.role != Role::None && finger.id == id)
			return &finger;
	return nullptr;
}

C4TouchGestures::Finger *C4TouchGestures::FindRole(Role role)
{
	for (Finger &finger : fingers_)
		if (finger.role == role)
			return &finger;
	return nullptr;
}

bool C4TouchGestures::IsMovementArea(float x, float y) const
{
	const C4SafeInsets &insets = C4Application::Instance().GetSafeInsets();
	const bool mirrored = C4Config::Active().Controls.TouchMirrored;
	if (mirrored) x = width_ - x;
	const float edge = mirrored ? insets.Right : insets.Left;
	return x < edge + std::min((width_ - insets.Left - insets.Right) * 0.38f, Points(kMovementWidthPt)) && y > height_ * 0.28f;
}

float C4TouchGestures::GetDisplayScale()
{
	auto *app_window = C4Application::Instance().pWindow;
	const float scale = app_window ? app_window->GetDisplayScale() : 1.0f;
	return scale > 0.0f ? scale : 1.0f;
}

bool C4TouchGestures::GetJumpButton(float &x, float &y, float &radius)
{
	const auto &controls = C4Config::Active().Controls;
	if (!controls.TouchJumpButton) return false;
	C4Viewport *viewport = nullptr;
	auto *player = GetPlayer(&viewport);
	if (!player || !player->Cursor || !player->Control.IsControlEnabled("Jump")) return false;
	// Menus take up the whole screen on touch devices.
	if (C4GUI::IsActive() || player->Menu.IsActive() || (player->Cursor->Menu && player->Cursor->Menu->IsActive())) return false;
	auto &menus = C4Game::Active().ScriptGuiRoot;
	if (menus && menus->HasMenu(player->Number)) return false;
	const float scale = GetDisplayScale();
	const C4Rect out = viewport->GetOutputRect();
	radius = kJumpButtonPt * scale;
	const C4SafeInsets &insets = C4Application::Instance().GetSafeInsets();
	const auto from_edge = [scale, &radius](int32_t inset) { return std::max(kJumpButtonEdgePt * scale, inset + radius + kJumpButtonGapPt * scale); };
	x = controls.TouchMirrored ? out.x + from_edge(insets.Left) : out.x + out.Wdt - from_edge(insets.Right);
	// the scenario title and the clock are below it
	y = out.y + out.Hgt - insets.Bottom - kJumpButtonEdgePt * scale;
	return true;
}

void C4TouchGestures::HandleFingerEvent(const SDL_TouchFingerEvent &event)
{
	if (!enabled_) return;
	SDL_Window *window = SDL_GetWindowFromID(event.windowID);
	if (!window) return;
	int width = 0, height = 0;
#ifdef OC_PLATFORM_SAILFISH
	C4Sailfish::GetGameSize(width, height); // see C4Sailfish::TurnFinger
#else
	SDL_GetWindowSizeInPixels(window, &width, &height);
#endif
	if (width <= 0 || height <= 0) return;
	Phase phase;
	switch (event.type)
	{
	case SDL_EVENT_FINGER_DOWN: phase = Phase::Down; break;
	case SDL_EVENT_FINGER_MOTION: phase = Phase::Move; break;
	case SDL_EVENT_FINGER_UP: phase = Phase::Up; break;
	case SDL_EVENT_FINGER_CANCELED: phase = Phase::Cancel; break;
	default: return;
	}
	// Finger coordinates are normalized to the window.
	HandleFinger(phase, event.fingerID, event.x * width, event.y * height, width, height, GetDisplayScale(), SDL_NS_TO_MS(event.timestamp));
}

void C4TouchGestures::HandleFinger(Phase phase, uint64_t id, float x, float y, int width, int height, float scale, uint64_t time)
{
	if (!enabled_) return;
	event_time_ = time;
	touch_was_last_ = true;
	width_ = width;
	height_ = height;
	scale_ = scale;
	Finger *finger = FindFinger(id);
	if (phase == Phase::Down)
	{
		if (!finger) FingerDown(id, x, y);
		return;
	}
	if (!finger) return;
	if (finger->role == Role::Menu && phase != Phase::Move)
	{
		if (phase == Phase::Up) FingerMove(*finger, x, y);
		// A button may open a dialog that runs until it is closed. The finger must be free for it.
		Finger ended = *finger;
		*finger = Finger();
		if (Finger *second = FindRole(Role::MenuZoom)) second->role = Role::Finished;
		EndMenu(ended, phase == Phase::Cancel);
		return;
	}
	if (phase == Phase::Cancel)
		FingerCancel(*finger);
	else
	{
		FingerMove(*finger, x, y);
		if (phase == Phase::Up) FingerUp(*finger);
	}
	if (phase != Phase::Move) *finger = Finger();
}

void C4TouchGestures::FingerDown(uint64_t id, float x, float y)
{
	Finger *slot = FindRole(Role::None);
	if (!slot) return;
	*slot = Finger();
	Finger &finger = *slot;
	finger.id = id;
	finger.x = finger.start_x = finger.step_x = finger.travel_x = x;
	finger.y = finger.start_y = finger.step_y = finger.travel_y = y;
	finger.down_time = finger.travel_time = event_time_;
	finger.role = Role::Finished;

	// A paused game executes no controls, so any touch continues it.
	if (C4Game::Active().IsRunning && C4Game::Active().HaltCount && !C4Application::Instance().isEditor && !C4GUI::IsActive())
	{
		C4Game::Active().Unpause();
		return;
	}
	if (StartMenu(finger)) return;
	// Menus and the game are never operated by the same touch.
	if (FindRole(Role::Menu)) return;
	C4Viewport *viewport = nullptr;
	auto *player = GetPlayer(&viewport);
	if (!player) return;

	// A third finger opens the player menu.
	if (FindRole(Role::Pair))
	{
		if (!pair_moved_)
		{
			EndPair(true);
			Send({"PlayerMenu"}, true);
		}
		return;
	}
	// The jump button is no part of the action side. Its finger never pairs up, so
	// walking and jumping can start at the same time.
	float jump_x, jump_y, jump_radius;
	if (GetJumpButton(jump_x, jump_y, jump_radius) && Distance(x, y, jump_x, jump_y) <= jump_radius + Points(kJumpButtonSlackPt))
	{
		finger.role = Role::Jump;
		Send({"Jump"}, true);
		return;
	}
	// Two fingers that land together move the view.
	for (Finger &other : fingers_)
	{
		if (&other == &finger || (other.role != Role::Movement && other.role != Role::Action)) continue;
		if (finger.down_time - other.down_time > kPairMs || other.moved || other.using_item || other.move != MoveState::Waiting) continue;
		StartPair(other, finger);
		return;
	}

	if (IsMovementArea(x, y) && !FindRole(Role::Movement))
	{
		finger.role = Role::Movement;
		if (pending_tap_time_)
		{
			// Tapped before: hold to choose what to interact with.
			pending_tap_time_ = 0;
			finger.move = MoveState::Interacting;
			Send({"Interact"}, true);
		}
		return;
	}
	if (auto *action = FindRole(Role::Action))
	{
		// Another finger while something is used stops using it.
		if (action->using_item)
		{
			Send({"CancelUse"}, true);
			Send({"Use"}, false);
			action->using_item = false;
			action->role = Role::Finished;
		}
		return;
	}
	const C4Rect out = viewport->GetOutputRect();
	auto *pointer = C4Game::Active().GetPlayerMouseControl(player->Number);
	if (pointer && pointer->TouchObject(C4MouseControl::TouchPhase::Down, x - out.x, y - out.y))
	{
		finger.role = Role::Object;
		return;
	}
	finger.role = Role::Action;
	// Without something in use, the aim is only enabled for things that follow it.
	finger.aiming = player->Control.IsControlEnabled("Aim");
}

void C4TouchGestures::FingerMove(Finger &finger, float x, float y)
{
	finger.x = x;
	finger.y = y;
	if (Distance(finger.start_x, finger.start_y, x, y) > Points(kRestPt)) finger.moved = true;
	if (Distance(finger.travel_x, finger.travel_y, x, y) > Points(kFlingRestPt))
	{
		finger.travel_x = x;
		finger.travel_y = y;
		finger.travel_time = event_time_;
	}
	switch (finger.role)
	{
	case Role::Movement: MoveMovement(finger); break;
	case Role::Pair: MovePair(); break;
	case Role::Menu:
		MoveMenu(finger);
		ZoomMenu();
		break;
	case Role::MenuZoom: ZoomMenu(); break;
	case Role::Object:
	{
		C4Viewport *viewport = nullptr;
		if (auto *player = GetPlayer(&viewport))
			if (auto *pointer = C4Game::Active().GetPlayerMouseControl(player->Number))
				pointer->TouchObject(C4MouseControl::TouchPhase::Move, x - viewport->GetOutputRect().x, y - viewport->GetOutputRect().y);
		break;
	}
	default: break; // aiming is updated by the timer
	}
}

void C4TouchGestures::FingerUp(Finger &finger)
{
	switch (finger.role)
	{
	case Role::Movement: EndMovement(finger, false); break;
	case Role::Action: EndAction(finger, false); break;
	case Role::Pair: EndPair(false); break;
	case Role::Object:
	{
		C4Viewport *viewport = nullptr;
		if (auto *player = GetPlayer(&viewport))
			if (auto *pointer = C4Game::Active().GetPlayerMouseControl(player->Number))
				pointer->TouchObject(C4MouseControl::TouchPhase::Up, finger.x - viewport->GetOutputRect().x, finger.y - viewport->GetOutputRect().y);
		break;
	}
	default: break;
	}
}

void C4TouchGestures::FingerCancel(Finger &finger)
{
	switch (finger.role)
	{
	case Role::Movement: EndMovement(finger, true); break;
	case Role::Action: EndAction(finger, true); break;
	case Role::Pair: EndPair(true); break;
	case Role::Menu: EndMenu(finger, true); break;
	case Role::Object:
		if (auto *player = GetPlayer())
			if (auto *pointer = C4Game::Active().GetPlayerMouseControl(player->Number))
				pointer->TouchObject(C4MouseControl::TouchPhase::Cancel, 0, 0);
		break;
	default: break;
	}
}

void C4TouchGestures::CancelAll()
{
	for (Finger &finger : fingers_)
	{
		FingerCancel(finger);
		finger = Finger();
	}
	pending_tap_time_ = 0;
}

/* Movement area */

void C4TouchGestures::SetDirections(const std::array<bool, DirectionCount> &wanted)
{
	if (directions_[Left] != wanted[Left]) Send({"Left"}, wanted[Left]);
	if (directions_[Right] != wanted[Right]) Send({"Right"}, wanted[Right]);
	// Jumping and rolling are done if climbing up or down is not possible.
	if (directions_[Up] != wanted[Up])
	{
		if (wanted[Up]) Send({"Up", "Jump"}, true);
		else Send({"Up"}, false);
	}
	if (directions_[Down] != wanted[Down])
	{
		if (wanted[Down])
		{
			if (last_down_time_ && event_time_ - last_down_time_ < kFallThroughMs)
				falling_through_ = Send({"FallThrough"}, true);
			last_down_time_ = event_time_;
			Send({"Down", "Roll"}, true);
		}
		else
		{
			Send({"Down"}, false);
			if (falling_through_) Send({"FallThrough"}, false);
			falling_through_ = false;
		}
	}
	directions_ = wanted;
}

void C4TouchGestures::SelectionStep(Finger &finger, const char *left, const char *right, const char *up, const char *down)
{
	const float dx = finger.x - finger.step_x, dy = finger.y - finger.step_y;
	if (std::max(std::abs(dx), std::abs(dy)) < Points(kSelectionStepPt)) return;
	Send({std::abs(dx) > std::abs(dy) ? (dx < 0 ? left : right) : (dy < 0 ? up : down)}, true);
	finger.step_x = finger.x;
	finger.step_y = finger.y;
}

void C4TouchGestures::MoveMovement(Finger &finger)
{
	switch (finger.move)
	{
	case MoveState::PickingUp:
		SelectionStep(finger, "PickUpNext_Left", "PickUpNext_Right", "PickUpNext_All", "PickUpNext_Stop");
		return;
	case MoveState::Interacting:
		SelectionStep(finger, "InteractNext_Left", "InteractNext_Right", "InteractNext_CycleObject", "InteractNext_Stop");
		return;
	case MoveState::Waiting:
		if (!finger.moved) return;
		finger.move = MoveState::Walking;
		break;
	case MoveState::Walking:
		break;
	}
	float dx = finger.x - finger.start_x, dy = finger.y - finger.start_y;
	const float distance = std::hypot(dx, dy);
	std::array<bool, DirectionCount> wanted{};
	if (distance > Points(kRestPt) * 0.8f)
	{
		// Wider sectors for a direction that is already held, so it does not flicker.
		const auto within = [&](float part, float limit, Direction direction)
		{ return part > distance * (directions_[direction] ? limit - 0.09f : limit); };
		wanted[Left] = within(-dx, 0.42f, Left);
		wanted[Right] = within(dx, 0.42f, Right);
		wanted[Up] = within(-dy, 0.52f, Up);
		wanted[Down] = within(dy, 0.62f, Down);
	}
	SetDirections(wanted);
	// Pull the stick along, so turning round never needs more than one stick length.
	const float radius = Points(kStickRadiusPt);
	if (distance > radius)
	{
		finger.start_x = finger.x - dx * radius / distance;
		finger.start_y = finger.y - dy * radius / distance;
	}
}

void C4TouchGestures::EndMovement(Finger &finger, bool cancel)
{
	switch (finger.move)
	{
	case MoveState::Waiting:
		if (!cancel && event_time_ - finger.down_time <= kTapMs && !CloseMenu()) pending_tap_time_ = event_time_;
		break;
	case MoveState::Walking:
		SetDirections({});
		break;
	case MoveState::PickingUp:
		if (cancel) Send({"PickUpNext_Stop"}, true);
		Send({"PickUp"}, false);
		break;
	case MoveState::Interacting:
		if (cancel) Send({"InteractNext_Stop"}, true);
		Send({"Interact"}, false);
		break;
	}
}

void C4TouchGestures::FlushTap()
{
	if (!pending_tap_time_) return;
	pending_tap_time_ = 0;
	Send({"Interact"}, true);
	Send({"Interact"}, false);
}

/* Action area */

void C4TouchGestures::StartUse(Finger &finger)
{
	steer_ready_ = steering_ = false;
	SetAim(finger.x, finger.y);
	finger.using_item = Send({"Use"}, true);
}

void C4TouchGestures::AimFromClonk(float dx, float dy) const
{
	C4Viewport *viewport = nullptr;
	auto *player = GetPlayer(&viewport);
	if (!player || !player->Cursor) return;
	const float distance = std::max(std::hypot(dx, dy), 1.0f);
	float x, y;
	viewport->GameToWindow(player->Cursor->GetX(), player->Cursor->GetY(), x, y);
	const C4Rect out = viewport->GetOutputRect();
	const float reach = Points(120);
	SetAim(out.x + x + dx / distance * reach, out.y + y + dy / distance * reach);
}

void C4TouchGestures::UpdateSteering(const Finger &action)
{
	// Digging ignores the walking direction, so the stick steers it instead.
	auto *player = GetPlayer();
	C4Object *item = player && player->Cursor ? player->Cursor->Call("~GetUsedObject").getObj() : nullptr;
	if (!item || !item->Call("~IsSteeredByMovement"))
	{
		steer_ready_ = steering_ = false;
		return;
	}
	const Finger *stick = FindRole(Role::Movement);
	if (stick && (stick->move != MoveState::Walking || Distance(stick->start_x, stick->start_y, stick->x, stick->y) <= Points(kRestPt)))
		stick = nullptr;
	// The stick and the finger both can aim. Whichever was moved last does, also after the stick was let go.
	const bool was_steering = steering_;
	if (!steer_ready_)
		steering_ = stick;
	else if (steering_)
		steering_ = Distance(action.x, action.y, aim_from_x_, aim_from_y_) <= Points(kSteerPt);
	else if (stick)
		steering_ = stick->down_time != stick_time_ || Distance(stick->x, stick->y, stick_from_x_, stick_from_y_) > Points(kSteerPt);
	if (!steer_ready_ || steering_ != was_steering)
	{
		aim_from_x_ = action.x;
		aim_from_y_ = action.y;
		stick_time_ = stick ? stick->down_time : 0;
		stick_from_x_ = stick ? stick->x : 0;
		stick_from_y_ = stick ? stick->y : 0;
	}
	steer_ready_ = true;
	if (steering_ && stick)
	{
		steer_x_ = stick->x - stick->start_x;
		steer_y_ = stick->y - stick->start_y;
	}
}

void C4TouchGestures::AimUse(const Finger &finger) const
{
	if (steering_)
		AimFromClonk(steer_x_, steer_y_);
	else
		SetAim(finger.x, finger.y);
}

bool C4TouchGestures::MayFling(const Finger &finger, uint64_t time) const
{
	const uint64_t held = time - finger.down_time;
	if (held < kUseDelayMs) return true;
	if (held >= kFlingMs || time - finger.travel_time >= kFlingRestMs) return false;
	// Fast enough to get far enough in time?
	return Distance(finger.start_x, finger.start_y, finger.x, finger.y) >= Points(kFlingPt) * held / kFlingMs;
}

void C4TouchGestures::Fling(const Finger &finger)
{
	const float dx = finger.x - finger.start_x, dy = finger.y - finger.start_y;
	const float distance = std::max(std::hypot(dx, dy), 1.0f);
	if (dy > distance * 0.85f)
	{
		Send({"Drop"}, true);
		Send({"Drop"}, false);
		return;
	}
	// The throw starts at the Clonk, wherever on the screen the finger was.
	AimFromClonk(dx, dy);
	Send({"Throw"}, true);
	Send({"Throw"}, false);
}

void C4TouchGestures::EndAction(Finger &finger, bool cancel)
{
	if (finger.using_item)
	{
		if (cancel) Send({"CancelUse"}, true);
		AimUse(finger);
		Send({"Use"}, false);
		return;
	}
	if (cancel) return;
	if (finger.moved)
	{
		if (!finger.aiming && MayFling(finger, event_time_)
		    && Distance(finger.start_x, finger.start_y, finger.x, finger.y) >= Points(kFlingPt))
			Fling(finger);
		return;
	}
	if (CloseMenu()) return;
	StartUse(finger);
	Send({"Use"}, false);
}

/* Two fingers: view and alternative use */

void C4TouchGestures::StartPair(Finger &a, Finger &b)
{
	a.role = b.role = Role::Pair;
	pair_moved_ = pair_using_ = false;
	pair_time_ = event_time_;
	pair_x_ = (a.x + b.x) / 2;
	pair_y_ = (a.y + b.y) / 2;
	pair_distance_ = std::max(Distance(a.x, a.y, b.x, b.y), 1.0f);
}

void C4TouchGestures::MovePair()
{
	Finger *a = FindRole(Role::Pair), *b = nullptr;
	for (Finger &finger : fingers_)
		if (&finger != a && finger.role == Role::Pair) b = &finger;
	if (!a || !b) return;
	if (pair_using_)
	{
		SetAim((a->x + b->x) / 2, (a->y + b->y) / 2);
		return;
	}
	if (!pair_moved_ && !a->moved && !b->moved) return;
	C4Viewport *viewport = nullptr;
	auto *player = GetPlayer(&viewport);
	if (!player) return;
	const float x = (a->x + b->x) / 2, y = (a->y + b->y) / 2;
	const float distance = std::max(Distance(a->x, a->y, b->x, b->y), 1.0f);
	if (pair_moved_)
	{
		const float zoom = viewport->GetZoom();
		if (zoom > 0.0f)
			player->ScrollView((pair_x_ - x) / zoom, (pair_y_ - y) / zoom, viewport->ViewWdt / zoom, viewport->ViewHgt / zoom);
		viewport->ChangeZoom(distance / pair_distance_);
	}
	pair_moved_ = true;
	pair_x_ = x;
	pair_y_ = y;
	pair_distance_ = distance;
}

void C4TouchGestures::EndPair(bool cancel)
{
	float x = 0, y = 0;
	for (Finger &finger : fingers_)
	{
		if (finger.role != Role::Pair) continue;
		x += finger.x / 2;
		y += finger.y / 2;
		finger.role = Role::Finished;
	}
	if (pair_using_)
	{
		if (cancel) Send({"CancelUse"}, true);
		SetAim(x, y);
		Send({"UseAlt"}, false);
		pair_using_ = false;
	}
	else if (!cancel && !pair_moved_)
	{
		SetAim(x, y);
		Send({"UseAlt"}, true);
		Send({"UseAlt"}, false);
	}
}

/* Menus */

void C4TouchGestures::MenuPointer(const Finger &finger, int32_t button, uint32_t flags) const
{
	const int32_t x = int32_t(finger.x), y = int32_t(finger.y);
	if (!finger.script_menu)
	{
		C4GUI::Screen::GetScreenS()->TouchInput(button, x, y, flags);
		return;
	}
	C4Viewport *viewport = nullptr;
	auto *player = GetPlayer(&viewport);
	auto &root = C4Game::Active().ScriptGuiRoot;
	if (!player || !root) return;
	const C4Rect out = viewport->GetOutputRect();
	root->MouseInput(player->Number, button, x - out.x, y - out.y, flags);
}

bool C4TouchGestures::StartMenu(Finger &finger)
{
	auto *screen = C4GUI::Screen::GetScreenS();
	if (screen && screen->IsTouchTarget(int32_t(finger.x), int32_t(finger.y)))
		finger.script_menu = false;
	else
	{
		C4Viewport *viewport = nullptr;
		auto *player = GetPlayer(&viewport);
		auto &root = C4Game::Active().ScriptGuiRoot;
		if (!player || !root) return false;
		const C4Rect out = viewport->GetOutputRect();
		if (!root->IsTouchTarget(player->Number, int32_t(finger.x) - out.x, int32_t(finger.y) - out.y)) return false;
		finger.script_menu = true;
	}
	// One finger per menu, except for zooming.
	if (Finger *first = FindRole(Role::Menu))
	{
		if (!finger.script_menu && !first->script_menu && !FindRole(Role::MenuZoom)
		    && (first->menu == MenuState::Pressed || first->menu == MenuState::Dragging)
		    && screen->TouchZoom(int32_t(first->start_x), int32_t(first->start_y), 1.0f))
		{
			finger.role = Role::MenuZoom;
			pair_distance_ = std::max(Distance(first->x, first->y, finger.x, finger.y), 1.0f);
			// Lifting the first finger is no tap any more.
			first->moved = true;
			MoveMenu(*first);
		}
		return true;
	}
	finger.role = Role::Menu;
	finger.scrolled_y = finger.y;
	// Show what is being touched.
	MenuPointer(finger, C4MC_Button_None);
	return true;
}

void C4TouchGestures::MoveMenu(Finger &finger)
{
	switch (finger.menu)
	{
	case MenuState::Pressed:
	{
		if (!finger.moved) return;
		Finger start = finger;
		start.x = finger.start_x;
		start.y = finger.start_y;
		bool scrolls = finger.script_menu;
		if (!finger.script_menu)
			scrolls = C4GUI::Screen::GetScreenS()->IsTouchScrollable(int32_t(start.x), int32_t(start.y));
		if (scrolls && std::abs(finger.y - finger.start_y) >= std::abs(finger.x - finger.start_x))
		{
			finger.menu = MenuState::Scrolling;
			finger.step_x = finger.start_x;
			finger.step_y = finger.start_y;
			MoveMenu(finger);
			return;
		}
		finger.menu = MenuState::Dragging;
		MenuPointer(start, C4MC_Button_LeftDown);
		MenuPointer(finger, C4MC_Button_None);
		return;
	}
	case MenuState::Scrolling:
	{
		// The list stays under the finger.
		const float zoom = finger.script_menu ? 1.0f : C4GUI::GetZoom();
		const int32_t amount = int32_t((finger.y - finger.scrolled_y) / zoom);
		if (!amount) return;
		finger.scrolled_y += amount * zoom;
		Finger at = finger;
		at.x = finger.step_x;
		at.y = finger.step_y;
		MenuPointer(at, C4MC_Button_Wheel, uint32_t(Clamp(amount, -32000, 32000)) << 16);
		return;
	}
	case MenuState::Dragging:
	case MenuState::Peeking:
		MenuPointer(finger, C4MC_Button_None);
		return;
	case MenuState::ContextClick:
		return;
	}
}

void C4TouchGestures::ZoomMenu()
{
	const Finger *first = FindRole(Role::Menu), *second = FindRole(Role::MenuZoom);
	if (!first || !second) return;
	const float distance = std::max(Distance(first->x, first->y, second->x, second->y), 1.0f);
	C4GUI::Screen::GetScreenS()->TouchZoom(int32_t(first->start_x), int32_t(first->start_y), distance / pair_distance_);
	pair_distance_ = distance;
}

void C4TouchGestures::EndMenu(Finger &finger, bool cancel)
{
	const C4GUI::Element *tapped = std::exchange(tapped_item_, nullptr);
	// The menu may close and delete the touched element at any of these calls.
	if (finger.menu == MenuState::Dragging)
		MenuPointer(finger, C4MC_Button_LeftUp);
	else if (finger.menu == MenuState::Pressed && !cancel)
	{
		// The second tap on the same list item opens it, like a double click.
		const auto *item = finger.script_menu ? nullptr : C4GUI::Screen::GetScreenS()->GetDoubleTapTarget(int32_t(finger.x), int32_t(finger.y));
		const bool opens = item && item == tapped && finger.down_time <= tapped_time_ + kDoubleTapMs;
		if (!opens)
		{
			tapped_item_ = item;
			tapped_time_ = event_time_;
		}
		MenuPointer(finger, opens ? C4MC_Button_LeftDouble : C4MC_Button_LeftDown);
		MenuPointer(finger, C4MC_Button_LeftUp);
	}
	// Nothing stays highlighted where no finger is.
	if (finger.menu != MenuState::ContextClick)
	{
		Finger away = finger;
		away.x = away.y = -1000;
		MenuPointer(away, C4MC_Button_None);
	}
}

/* Time */

void C4TouchGestures::OnTimer()
{
	if (!enabled_) return;
	// Not before the latest event: its time stamp may be from another thread.
	const uint64_t now = std::max<uint64_t>(SDL_GetTicks(), event_time_);
	if (pending_tap_time_ && now - pending_tap_time_ > kSecondTapMs) FlushTap();
	for (Finger &finger : fingers_)
	{
		const uint64_t held = now - finger.down_time;
		if (finger.role == Role::Movement && finger.move == MoveState::Waiting && !finger.moved && held >= kPickUpDelayMs)
		{
			finger.move = MoveState::PickingUp;
			finger.step_x = finger.x;
			finger.step_y = finger.y;
			Send({"PickUp"}, true);
		}
		else if (finger.role == Role::Action && !finger.using_item && !finger.aiming && !MayFling(finger, now))
		{
			StartUse(finger);
			if (!finger.using_item) finger.role = Role::Finished;
		}
		else if (finger.role == Role::Menu && finger.menu == MenuState::Pressed && held >= kPeekDelayMs)
		{
			if (finger.script_menu)
				finger.menu = MenuState::Peeking; // keep the description open without choosing the entry
			else
			{
				finger.menu = MenuState::ContextClick;
				MenuPointer(finger, C4MC_Button_RightDown);
				MenuPointer(finger, C4MC_Button_RightUp);
			}
		}
	}
	if (!pair_using_ && !pair_moved_ && FindRole(Role::Pair) && now - pair_time_ >= kTapMs)
	{
		float x = 0, y = 0;
		for (const Finger &finger : fingers_)
			if (finger.role == Role::Pair) { x += finger.x / 2; y += finger.y / 2; }
		SetAim(x, y);
		pair_using_ = Send({"UseAlt"}, true);
		if (!pair_using_) pair_moved_ = true;
	}
	UpdateAim();
}

void C4TouchGestures::UpdateAim()
{
	auto *player = GetPlayer();
	if (!player) return;
	// The view may move below a resting finger, so this is not only done when the finger moves.
	const Finger *action = FindRole(Role::Action);
	const bool aims = action && (action->using_item || (action->aiming && action->moved));
	if (action && action->using_item) UpdateSteering(*action);
	else steer_ready_ = steering_ = false;
	if (aims) AimUse(*action);
	player->Control.SetTouchAiming(aims || pair_using_);
}

void C4TouchGestures::Draw(C4Surface *surface) const
{
	if (!IsActive() || !visible_) return;
	const auto circle = [&](float x, float y, float radius, uint32_t tint, uint32_t rim)
	{ C4GUI::MenuDesign::DrawGlass(surface, x - radius, y - radius, 2 * radius, 2 * radius, tint, rim, radius); };
	float x, y, radius;
	if (GetJumpButton(x, y, radius))
	{
		const bool pressed = FindRole(Role::Jump);
		circle(x, y, radius, pressed ? C4GUI::MenuDesign::Selection : C4GUI::MenuDesign::Panel, pressed ? C4GUI::MenuDesign::Accent : C4GUI::MenuDesign::Stroke);
		// Arrow that leaves the ground
		const float size = radius * 0.42f, thickness = radius * 0.11f;
		const auto stroke = [&](float x1, float y1, float x2, float y2)
		{ C4GUI::DrawFormStroke(surface, x + x1 * size, y + y1 * size, x + x2 * size, y + y2 * size, thickness, C4GUI::MenuDesign::TextPrimary); };
		stroke(0, -1, 0, 0.55f);
		stroke(-0.65f, -0.35f, 0, -1);
		stroke(0.65f, -0.35f, 0, -1);
		stroke(-0.75f, 1, 0.75f, 1);
	}
	if (const Finger *finger = FindRole(Role::Movement))
	{
		if (finger->move == MoveState::Walking)
			circle(finger->start_x, finger->start_y, Points(kStickRadiusPt), 0x26ffffff, 0x80ffffff);
		if (finger->move != MoveState::Waiting)
			circle(finger->x, finger->y, Points(28), finger->move == MoveState::Walking ? 0x40ffffff : C4GUI::MenuDesign::Selection, 0xffffffff);
	}
	if (const Finger *finger = FindRole(Role::Action))
		if (!steering_ && (finger->using_item || (finger->aiming && finger->moved)))
			C4GUI::MenuDesign::DrawInset(surface, finger->x - Points(kAimMarkerPt), finger->y - Points(kAimMarkerPt),
			                             Points(2 * kAimMarkerPt), Points(2 * kAimMarkerPt), 0x10ffffff, 0xffffffff, Points(kAimMarkerPt));
}
