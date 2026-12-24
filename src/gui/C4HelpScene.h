/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */
// Recorded scenes of the game that show the touch gestures in the help

#ifndef INC_C4HelpScene
#define INC_C4HelpScene

#include <map>
#include <string>
#include <string_view>
#include <vector>

// One scene of HelpScenes.txt, which tools/help/record_gestures.py writes. Positions are pixels of the scene, times milliseconds.
struct C4HelpScene
{
	enum class Kind { Stick, Tap, Hold, Swipe, Aim, Jump, Drag };
	struct Point { int32_t time; float x, y; };
	struct Finger
	{
		Kind kind;
		std::vector<Point> path; // never empty; touches the screen from the first to the last point
		Point GetPosition(int32_t time) const;
		bool IsDown(int32_t time) const { return time >= path.front().time && time < path.back().time; }
	};
	struct View { int32_t time; float x, y, zoom; }; // centre and zoom
	struct Part { int32_t x, y, wdt, hgt; }; // in the picture
	struct Placed { size_t part; int32_t x, y; };
	struct Frame { int32_t time; std::vector<Placed> parts; }; // differences to the first frame

	std::string picture; // file in Graphics.ocg. Its upper left corner is the first frame.
	int32_t wdt{0}, hgt{0}, length{0};
	std::vector<Finger> fingers;
	std::vector<View> views;
	std::vector<Part> parts;
	std::vector<Frame> frames;
	int32_t menu_from{0}, menu_to{0}; // while a menu is shown

	const Frame *GetFrame(int32_t time) const;
	View GetView(int32_t time) const;
	// The finger that is explained at this time: the latest one, from shortly before it touches the screen
	const Finger *GetExplained(int32_t time) const;

	// Scenes that cannot be shown are left out.
	static std::map<std::string, C4HelpScene> Load(std::string_view data);
};

#endif
