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

struct SDL_TouchFingerEvent;

// Translates raw touch input (SDL finger events) into the mouse and keyboard
// events the engine already understands, so gameplay and GUI need no
// touch-specific code. Enabled by default on Android; can be forced on other
// platforms with OPENCLONK_TOUCH=1 for testing. See docs/android/README.md
// for the gesture mapping.
class C4TouchGestures
{
public:
	void SetEnabled(bool enable) { enabled_ = enable; }
	bool IsEnabled() const { return enabled_; }

	// Feed an SDL_EVENT_FINGER_DOWN/MOTION/UP/CANCELED event.
	// No-op when disabled.
	void HandleFingerEvent(const SDL_TouchFingerEvent &event);
	// Pumped from the main loop so time-based gestures (long press) fire
	// even while the finger rests. No-op when disabled.
	void OnTimer();

private:
	struct Finger
	{
		uint64_t id = 0;
		bool down = false;
		float x = 0, y = 0;               // current position, drawable pixels
		float start_x = 0, start_y = 0;   // position at finger down
		uint64_t down_time = 0;           // SDL_GetTicks() at finger down
		bool dragging = false;            // left button held for dragging
		bool long_press = false;          // right button held (long press fired)
	};

	Finger *FindFinger(uint64_t id);
	int CountDownFingers() const;
	void ReleaseButtons(Finger &finger);
	void EmitTap(const Finger &finger, float scale);
	void HandleTwoFingerMotion(float scale);

	static constexpr int kMaxFingers = 2;
	bool enabled_ = false;
	std::array<Finger, kMaxFingers> fingers_{};
	float scale_ = 1.0f; // last seen window pixel density
	// Set while extra fingers are ignored (e.g. a second finger lands during
	// a drag). Cleared once all tracked fingers are up again.
	bool ignore_until_all_up_ = false;
	bool two_finger_ = false;
	bool two_finger_moved_ = false;
	uint64_t two_finger_start_time_ = 0;
	float two_finger_start_distance_ = 0;
	float two_finger_last_mid_x_ = 0, two_finger_last_mid_y_ = 0;
	float two_finger_pan_accum_ = 0;
	// Last single-finger tap, for double-tap detection.
	uint64_t last_tap_time_ = 0;
	float last_tap_x_ = 0, last_tap_y_ = 0;
	bool have_last_tap_ = false;
};

#endif // INC_C4TouchGestures
