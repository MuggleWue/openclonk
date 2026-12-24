/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#ifndef INC_C4TouchGestures
#define INC_C4TouchGestures

#include <array>
#include <cstdint>
#include <initializer_list>

struct SDL_TouchFingerEvent;
class C4Player;
class C4Surface;
class C4Viewport;
namespace C4GUI { class Element; }

// Native touch control. In the game, gestures are recognized here and sent to
// the player as game controls (walk, dig, throw, ...); no mouse or keyboard
// input is imitated. Fingers that touch a menu operate that menu directly.
// Enabled by default on Android; can be forced on other platforms with
// OPENCLONK_TOUCH=1 for testing. See docs/android/README.md for the gestures.
class C4TouchGestures
{
public:
	void SetEnabled(bool enable) { enabled_ = touch_was_last_ = enable; }
	bool IsEnabled() const { return enabled_; }
	// Whether touch is the pointing device in use. A connected mouse takes over
	// when it is moved and gives control back at the next touch.
	bool IsActive() const { return enabled_ && touch_was_last_; }
	void OnMouseUsed() { touch_was_last_ = false; }

	// Feed an SDL_EVENT_FINGER_DOWN/MOTION/UP/CANCELED event.
	// No-op when disabled.
	void HandleFingerEvent(const SDL_TouchFingerEvent &event);
	// A finger event in drawable pixels. scale is pixels per density-independent point.
	// time is when the finger did it on the clock of SDL_GetTicks(), which may be a while ago after a slow frame.
	enum class Phase { Down, Move, Up, Cancel };
	void HandleFinger(Phase phase, uint64_t id, float x, float y, int width, int height, float scale, uint64_t time);
	// Pumped from the main loop so time-based gestures fire even while the
	// finger rests. No-op when disabled.
	void OnTimer();
	// The back button of the device opens the player menu if there is nothing to close.
	bool HandleBackButton() const;
	// Ends all gestures, e.g. when the window loses focus.
	void CancelAll();
	// Movement stick, aim marker and jump button, in screen pixels.
	void Draw(C4Surface *surface) const;
	// Leaves out what Draw shows, to record the game without it (tools/help/record_gestures.py).
	void SetVisible(bool visible) { visible_ = visible; }

private:
	enum class Role
	{
		None,       // slot is free
		Movement,   // movement area: stick, interaction, picking up
		Action,     // anywhere else: use, throw, build
		Pair,       // one of two fingers that move or zoom the view
		Menu,       // operates a dialog or menu
		MenuZoom,   // second finger on a picture in a menu that can be zoomed
		Jump,       // on the jump button
		Object,     // drags or selects an object that wants to be touched
		Finished    // gesture is over, waits for the finger to lift
	};
	enum class MoveState { Waiting, Walking, PickingUp, Interacting };
	enum class MenuState { Pressed, Scrolling, Dragging, Peeking, ContextClick };

	struct Finger
	{
		uint64_t id = 0;
		Role role = Role::None;
		float x = 0, y = 0;               // current position, drawable pixels
		float start_x = 0, start_y = 0;   // position at finger down
		uint64_t down_time = 0;           // on the clock of SDL_GetTicks()
		bool moved = false;               // left the area a resting finger covers
		// Movement
		MoveState move = MoveState::Waiting;
		float step_x = 0, step_y = 0;     // start of the next selection step
		// Action
		bool using_item = false;
		float travel_x = 0, travel_y = 0; // where and when the finger last moved on
		uint64_t travel_time = 0;
		bool aiming = false;              // moves something that follows the aim, e.g. a building preview
		// Menu
		MenuState menu = MenuState::Pressed;
		bool script_menu = false;
		float scrolled_y = 0;
	};
	enum Direction { Left, Right, Up, Down, DirectionCount };

	Finger *FindFinger(uint64_t id);
	Finger *FindRole(Role role);
	const Finger *FindRole(Role role) const { return const_cast<C4TouchGestures *>(this)->FindRole(role); }
	float Points(float points) const { return points * scale_; }

	void FingerDown(uint64_t id, float x, float y);
	void FingerMove(Finger &finger, float x, float y);
	void FingerUp(Finger &finger);
	void FingerCancel(Finger &finger);
	bool IsMovementArea(float x, float y) const;
	// Centre and radius of the jump button. False while it is not shown.
	static bool GetJumpButton(float &x, float &y, float &radius);
	static float GetDisplayScale();

	void MoveMovement(Finger &finger);
	void EndMovement(Finger &finger, bool cancel);
	void SetDirections(const std::array<bool, DirectionCount> &wanted);
	void SelectionStep(Finger &finger, const char *left, const char *right, const char *up, const char *down);
	void FlushTap();

	void UpdateAim();
	void StartUse(Finger &finger);
	void EndAction(Finger &finger, bool cancel);
	bool MayFling(const Finger &finger, uint64_t time) const; // or else it uses the item
	void Fling(const Finger &finger);
	void AimFromClonk(float dx, float dy) const; // aims in a direction, wherever the finger is
	void UpdateSteering(const Finger &action);
	void AimUse(const Finger &finger) const;

	void StartPair(Finger &a, Finger &b);
	void MovePair();
	void EndPair(bool cancel);

	bool StartMenu(Finger &finger);
	void MoveMenu(Finger &finger);
	void EndMenu(Finger &finger, bool cancel);
	void ZoomMenu(); // after one of the two fingers has moved
	void MenuPointer(const Finger &finger, int32_t button, uint32_t flags = 0) const;

	bool Send(std::initializer_list<const char *> controls, bool down) const;
	bool CloseMenu() const; // a touch beside the open menu closes it
	void SetAim(float x, float y) const;
	static C4Player *GetPlayer(C4Viewport **viewport = nullptr);

	static constexpr int kMaxFingers = 5;
	bool enabled_ = false;
	bool touch_was_last_ = false;
	bool visible_ = true;
	std::array<Finger, kMaxFingers> fingers_{};
	int width_ = 0, height_ = 0;
	float scale_ = 1.0f;

	std::array<bool, DirectionCount> directions_{};
	bool falling_through_ = false;
	uint64_t last_down_time_ = 0;
	uint64_t event_time_ = 0; // time of the finger event that is being handled
	// A tap in the movement area waits briefly: a second touch turns it into choosing the target.
	uint64_t pending_tap_time_ = 0;
	// List item in a menu that a second tap would open. Never dereferenced: it may be deleted by now.
	const C4GUI::Element *tapped_item_ = nullptr;
	uint64_t tapped_time_ = 0;

	// The stick steers items such as the shovel while the action finger uses them.
	bool steer_ready_ = false;            // the item in use can be steered, and the values below are set
	bool steering_ = false;               // the stick aims, not the finger
	float steer_x_ = 0, steer_y_ = 0;     // last direction of the stick
	float aim_from_x_ = 0, aim_from_y_ = 0;     // where the action finger and the stick were
	float stick_from_x_ = 0, stick_from_y_ = 0; // when one of them took over the aim
	uint64_t stick_time_ = 0;             // tells whether the stick was put down anew

	bool pair_moved_ = false;
	bool pair_using_ = false;             // alternative use while both fingers rest
	uint64_t pair_time_ = 0;
	float pair_x_ = 0, pair_y_ = 0, pair_distance_ = 0;
};

#endif // INC_C4TouchGestures
