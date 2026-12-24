/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#include "C4Include.h"
#include "gui/C4HelpScene.h"

#include <algorithm>
#include <cstdlib>
#include <optional>

namespace
{
constexpr int32_t explained_before = 600;

std::vector<int32_t> ReadNumbers(std::string_view text)
{
	std::vector<int32_t> result;
	while (!text.empty())
	{
		const size_t end = text.find(',');
		result.push_back(std::atoi(std::string(text.substr(0, end)).c_str()));
		text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
	}
	return result;
}

std::optional<C4HelpScene::Finger> ReadFinger(std::string_view text)
{
	using Kind = C4HelpScene::Kind;
	static const std::pair<std::string_view, Kind> kinds[] =
	{
		{ "stick", Kind::Stick }, { "tap", Kind::Tap }, { "hold", Kind::Hold }, { "swipe", Kind::Swipe }, { "aim", Kind::Aim }, { "jump", Kind::Jump }, { "drag", Kind::Drag }
	};
	const size_t separator = text.find(',');
	if (separator == std::string_view::npos) return {};
	const auto kind = std::find_if(std::begin(kinds), std::end(kinds), [&](const auto &entry) { return entry.first == text.substr(0, separator); });
	const auto numbers = ReadNumbers(text.substr(separator + 1));
	if (kind == std::end(kinds) || numbers.size() < 3) return {};
	C4HelpScene::Finger finger{kind->second, {}};
	for (size_t i = 0; i + 2 < numbers.size(); i += 3)
		finger.path.push_back({numbers[i], float(numbers[i + 1]), float(numbers[i + 2])});
	return finger;
}

// How far time is on the way from one point to the next
float GetProgress(int32_t from, int32_t to, int32_t time)
{
	return to > from ? std::clamp(float(time - from) / (to - from), 0.0f, 1.0f) : 1.0f;
}
}

C4HelpScene::Point C4HelpScene::Finger::GetPosition(int32_t time) const
{
	for (size_t i = 1; i < path.size(); ++i)
		if (time < path[i].time)
		{
			const Point &a = path[i - 1], &b = path[i];
			const float progress = GetProgress(a.time, b.time, time);
			return {time, a.x + (b.x - a.x) * progress, a.y + (b.y - a.y) * progress};
		}
	return {time, path.back().x, path.back().y};
}

const C4HelpScene::Frame *C4HelpScene::GetFrame(int32_t time) const
{
	const auto next = std::upper_bound(frames.begin(), frames.end(), time, [](int32_t time, const Frame &frame) { return time < frame.time; });
	return next == frames.begin() ? nullptr : &*std::prev(next);
}

C4HelpScene::View C4HelpScene::GetView(int32_t time) const
{
	if (views.empty()) return {time, wdt / 2.0f, hgt / 2.0f, 1.0f};
	for (size_t i = 1; i < views.size(); ++i)
		if (time < views[i].time)
		{
			const View &a = views[i - 1], &b = views[i];
			const float progress = GetProgress(a.time, b.time, time);
			return {time, a.x + (b.x - a.x) * progress, a.y + (b.y - a.y) * progress, a.zoom + (b.zoom - a.zoom) * progress};
		}
	return views.back();
}

const C4HelpScene::Finger *C4HelpScene::GetExplained(int32_t time) const
{
	const Finger *result = nullptr;
	for (const auto &finger : fingers)
		if (!result || (finger.path.front().time - explained_before <= time && finger.path.front().time > result->path.front().time))
			result = &finger;
	return result;
}

std::map<std::string, C4HelpScene> C4HelpScene::Load(std::string_view data)
{
	std::map<std::string, C4HelpScene> result;
	C4HelpScene *scene = nullptr;
	while (!data.empty())
	{
		const size_t end = data.find('\n');
		std::string_view line = data.substr(0, end);
		data.remove_prefix(end == std::string_view::npos ? data.size() : end + 1);
		if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
		if (line.empty() || line.front() == '#') continue;
		if (line.front() == '[' && line.back() == ']')
		{
			scene = &result[std::string(line.substr(1, line.size() - 2))];
			continue;
		}
		const size_t separator = line.find('=');
		if (!scene || separator == std::string_view::npos) continue;
		const std::string_view key = line.substr(0, separator), value = line.substr(separator + 1);
		if (key == "Picture")
		{
			scene->picture = value;
			continue;
		}
		if (key == "Finger")
		{
			if (auto finger = ReadFinger(value)) scene->fingers.push_back(std::move(*finger));
			continue;
		}
		const auto numbers = ReadNumbers(value);
		if (key == "Size" && numbers.size() == 2)
		{
			scene->wdt = numbers[0];
			scene->hgt = numbers[1];
		}
		else if (key == "Length" && numbers.size() == 1)
			scene->length = numbers[0];
		else if (key == "Menu" && numbers.size() == 2)
		{
			scene->menu_from = numbers[0];
			scene->menu_to = numbers[1];
		}
		else if (key == "View")
		{
			for (size_t i = 0; i + 3 < numbers.size(); i += 4)
				scene->views.push_back({numbers[i], float(numbers[i + 1]), float(numbers[i + 2]), std::max(numbers[i + 3], 100) / 100.0f});
		}
		else if (key == "Part" && numbers.size() == 4)
			scene->parts.push_back({numbers[0], numbers[1], numbers[2], numbers[3]});
		else if (key == "Frame" && !numbers.empty())
		{
			Frame frame{numbers[0], {}};
			for (size_t i = 1; i + 2 < numbers.size(); i += 3)
				if (numbers[i] >= 0 && size_t(numbers[i]) < scene->parts.size()) // all parts are listed before the frames
					frame.parts.push_back({size_t(numbers[i]), numbers[i + 1], numbers[i + 2]});
			scene->frames.push_back(std::move(frame));
		}
	}
	for (auto it = result.begin(); it != result.end(); )
	{
		const C4HelpScene &loaded = it->second;
		if (loaded.picture.empty() || loaded.wdt <= 0 || loaded.hgt <= 0 || loaded.length <= 0 || loaded.fingers.empty())
			it = result.erase(it);
		else
			++it;
	}
	return result;
}
