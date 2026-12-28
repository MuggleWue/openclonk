/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2026, The OpenClonk Team and contributors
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
#include "game/C4SavedGames.h"

#include "c4group/C4Components.h"
#include "c4group/C4Group.h"
#include "c4group/C4Language.h"
#include "config/C4Config.h"
#include "game/C4Game.h"
#include "graphics/C4Surface.h"
#include "graphics/StdPNG.h"

#include <ctime>

/* Picture */

void C4GamePicture::Load(int source_width, int source_height, int max_width, const std::function<const uint8_t *(int)> &get_row)
{
	pixels.clear();
	width = height = 0;
	if (source_width <= 0 || source_height <= 0) return;
	const int new_width = std::min(source_width, max_width);
	const int new_height = std::max(1, int(int64_t(source_height) * new_width / source_width));
	pixels.reserve(size_t(new_width) * new_height * 3);
	// Average of all pixels that fall together
	std::vector<uint32_t> sums(size_t(new_width) * 3);
	for (int y = 0; y < new_height; ++y)
	{
		const int from_y = int(int64_t(y) * source_height / new_height), to_y = int(int64_t(y + 1) * source_height / new_height);
		std::fill(sums.begin(), sums.end(), 0);
		for (int source_y = from_y; source_y < to_y; ++source_y)
		{
			const uint8_t *row = get_row(source_y);
			for (int x = 0; x < new_width; ++x)
				for (int source_x = int(int64_t(x) * source_width / new_width); source_x < int(int64_t(x + 1) * source_width / new_width); ++source_x)
					for (int i = 0; i < 3; ++i) sums[x * 3 + i] += row[source_x * 3 + i];
		}
		for (int x = 0; x < new_width; ++x)
		{
			const int columns = int(int64_t(x + 1) * source_width / new_width) - int(int64_t(x) * source_width / new_width);
			for (int i = 0; i < 3; ++i) pixels.push_back(uint8_t(sums[x * 3 + i] / (columns * (to_y - from_y))));
		}
	}
	width = new_width;
	height = new_height;
}

C4GamePicture C4GamePicture::GetScaled(int max_width) const
{
	C4GamePicture result;
	result.Load(width, height, max_width, [this](int y) { return &pixels[size_t(y) * width * 3]; });
	return result;
}

std::unique_ptr<C4Surface> C4GamePicture::CreateSurface() const
{
	if (IsEmpty()) return nullptr;
	auto surface = std::make_unique<C4Surface>(width, height, 0);
	if (!surface->Lock()) return nullptr;
	const uint8_t *pixel = pixels.data();
	for (int y = 0; y < height; ++y)
		for (int x = 0; x < width; ++x, pixel += 3)
			surface->SetPixDw(x, y, C4RGB(pixel[2], pixel[1], pixel[0]));
	surface->Unlock();
	return surface;
}

bool C4GamePicture::Save(C4Group &group, const char *entry_name) const
{
	if (IsEmpty()) return false;
	CPNGFile png;
	if (!png.Create(width, height, false)) return false;
	const uint8_t *pixel = pixels.data();
	for (int y = 0; y < height; ++y)
		for (int x = 0; x < width; ++x, pixel += 3)
			png.SetPix(x, y, C4RGB(pixel[2], pixel[1], pixel[0]));
	const std::string temp_filename = C4Config::Active().AtTempPath(C4CFN_TempTitle);
	return png.Save(temp_filename.c_str()) && group.Move(temp_filename.c_str(), entry_name);
}

/* Files */

std::string C4SavedGames::GetFolder()
{
	return C4Config::Active().AtUserDataPath(C4CFN_Savegames);
}

std::string C4SavedGames::GetNewFilename(time_t time)
{
	// A round that was loaded itself belongs to the original scenario.
	const auto &game = C4Game::Active();
	const auto &origin = game.C4S.Head.Origin;
	std::string name = GetFilenameOnly(game.C4S.Head.SaveGame && !origin.empty() ? origin.c_str() : game.ScenarioFilename.c_str());
	if (name.empty()) name = "Game";
	char stamp[32] = "";
	if (const tm *local = localtime(&time)) strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", local);
	return FormatString("%s.ocf%c%s_%s.ocs", name.c_str(), DirectorySeparator, name.c_str(), stamp);
}

std::vector<std::string> C4SavedGames::Find()
{
	std::vector<std::string> result;
	const auto search = [&](const std::string &folder, bool subfolders, const auto &self) -> void
	{
		for (DirectoryIterator it(folder.c_str()); *it; ++it)
		{
			const std::string filename = *it;
			if (*GetFilename(filename.c_str()) == '.') continue;
			if (WildcardMatch(C4CFN_ScenarioFiles, GetFilename(filename.c_str()))) result.push_back(filename);
			else if (subfolders && DirectoryExists(filename.c_str())) self(filename, false, self);
		}
	};
	if (const std::string folder = GetFolder(); DirectoryExists(folder.c_str())) search(folder, true, search);
	return result;
}

time_t C4SavedGames::GetTime(const std::string &filename)
{
	const std::string name = GetFilenameOnly(filename.c_str());
	constexpr size_t stamp_length = 16; // _20261228_140533
	if (name.size() > stamp_length)
	{
		tm local{};
		int length = 0;
		if (std::sscanf(name.c_str() + name.size() - stamp_length, "_%4d%2d%2d_%2d%2d%2d%n", &local.tm_year, &local.tm_mon, &local.tm_mday,
		                &local.tm_hour, &local.tm_min, &local.tm_sec, &length) == 6 && length == int(stamp_length))
		{
			local.tm_year -= 1900;
			local.tm_mon -= 1;
			local.tm_isdst = -1;
			if (const time_t time = mktime(&local); time != time_t(-1)) return time;
		}
	}
	return FileTime(filename.c_str());
}

std::string C4SavedGames::FormatTime(time_t time)
{
	char text[64] = "";
	if (const tm *local = localtime(&time)) strftime(text, sizeof(text), LoadResStr("IDS_SAVE_TIMEFORMAT"), local);
	return text;
}
