/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */
// Contents of the ingame help: categories and their entries

#ifndef INC_C4HelpContent
#define INC_C4HelpContent

#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The facts of all entries are in Help.txt, names and descriptions in HelpDE.txt and HelpUS.txt.
class C4HelpContent
{
public:
	struct Entry
	{
		std::string id, name, text;
		std::string symbol; // instead of a picture; that of the category if empty
		int32_t picture{-1}; // index in HelpPictures.png; none if negative
		int32_t value{0}, energy{0}, food{0}, power_need{0}, power_output{0};
		std::vector<std::pair<std::string, int32_t>> cost; // what it is made of; the amount is zero if it varies
		std::vector<std::string> made_in, products, used_for, see; // IDs of other entries
	};
	struct Category
	{
		std::string id, name, symbol;
		std::vector<Entry> entries;
	};
	struct Position { size_t category, entry; };

	// Entries without a name in the given language are left out, and so are links to unknown entries.
	void Load(std::string_view facts, std::string_view texts);

	const std::vector<Category> &GetCategories() const { return categories; }
	const Entry *Find(const std::string &id, Position *position = nullptr) const;

private:
	std::vector<Category> categories;
	std::map<std::string, Position> positions;
};

#endif
