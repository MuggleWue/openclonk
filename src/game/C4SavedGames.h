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
// Saved games: names and dates of the files, and the picture of the game that is stored with them

#ifndef INC_C4SavedGames
#define INC_C4SavedGames

class C4Group;
class C4Surface;

// What the game looks like at the moment, made smaller
class C4GamePicture
{
public:
	static constexpr int MaxWidth = 640, ThumbnailWidth = 192;

	bool IsEmpty() const { return pixels.empty(); }
	int GetWidth() const { return width; }
	int GetHeight() const { return height; }

	// Rows of blue, green and red bytes, from top to bottom
	void Load(int source_width, int source_height, int max_width, const std::function<const uint8_t *(int)> &get_row);
	C4GamePicture GetScaled(int max_width) const;
	std::unique_ptr<C4Surface> CreateSurface() const;
	bool Save(C4Group &group, const char *entry_name) const;

private:
	int width{0}, height{0};
	std::vector<uint8_t> pixels; // blue, green, red
};

namespace C4SavedGames
{
	std::string GetFolder();
	// Name for a new saved game of the running round, relative to the folder. It contains the scenario and the time.
	std::string GetNewFilename(time_t time);
	// Full names of all saved games, in no particular order
	std::vector<std::string> Find();
	// When the game was saved: from the file name, or the time of the file for games that older versions have saved
	time_t GetTime(const std::string &filename);
	std::string FormatTime(time_t time);
}

#endif
