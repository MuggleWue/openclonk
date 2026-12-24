/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#include "C4Include.h"
#include "gui/C4HelpContent.h"

#include <algorithm>
#include <cstdlib>

namespace
{
struct Section
{
	std::string name;
	std::map<std::string, std::string, std::less<>> values;

	std::string Get(std::string_view key) const
	{
		const auto it = values.find(key);
		return it == values.end() ? std::string() : it->second;
	}
	int32_t GetInt(std::string_view key, int32_t default_value = 0) const
	{
		const auto it = values.find(key);
		return it == values.end() ? default_value : std::atoi(it->second.c_str());
	}
	std::vector<std::string> GetList(std::string_view key) const
	{
		std::vector<std::string> result;
		const std::string list = Get(key);
		for (size_t pos = 0; pos < list.size(); )
		{
			const size_t end = std::min(list.find(',', pos), list.size());
			if (end > pos) result.push_back(list.substr(pos, end - pos));
			pos = end + 1;
		}
		return result;
	}
};

std::vector<Section> ParseSections(std::string_view data)
{
	std::vector<Section> result;
	while (!data.empty())
	{
		const size_t end = data.find('\n');
		std::string_view line = data.substr(0, end);
		data.remove_prefix(end == std::string_view::npos ? data.size() : end + 1);
		if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
		if (line.empty() || line.front() == '#') continue;
		if (line.front() == '[' && line.back() == ']')
		{
			result.push_back({std::string(line.substr(1, line.size() - 2)), {}});
			continue;
		}
		const size_t separator = line.find('=');
		if (separator == std::string_view::npos || result.empty()) continue;
		result.back().values[std::string(line.substr(0, separator))] = std::string(line.substr(separator + 1));
	}
	return result;
}

constexpr std::string_view CategoryPrefix = "Category_";
}

void C4HelpContent::Load(std::string_view facts, std::string_view texts)
{
	categories.clear();
	positions.clear();
	std::map<std::string, Section> text_sections;
	for (auto &section : ParseSections(texts))
	{
		std::string name = section.name;
		text_sections[std::move(name)] = std::move(section);
	}
	// Entries belong to the category above them.
	for (const auto &section : ParseSections(facts))
	{
		const auto text = text_sections.find(section.name);
		const std::string name = text == text_sections.end() ? std::string() : text->second.Get("Name");
		if (std::string_view(section.name).substr(0, CategoryPrefix.size()) == CategoryPrefix)
		{
			categories.push_back({section.name.substr(CategoryPrefix.size()), name, section.Get("Symbol"), {}});
			continue;
		}
		if (name.empty() || categories.empty()) continue;
		Entry entry;
		entry.id = section.name;
		entry.name = name;
		entry.text = text->second.Get("Text");
		entry.symbol = section.Get("Symbol");
		entry.picture = section.GetInt("Picture", -1);
		entry.value = section.GetInt("Value");
		entry.energy = section.GetInt("Energy");
		entry.food = section.GetInt("Food");
		entry.power_need = section.GetInt("PowerNeed");
		entry.power_output = section.GetInt("PowerOutput");
		entry.made_in = section.GetList("MadeIn");
		entry.see = section.GetList("See");
		for (const auto &part : section.GetList("Cost"))
		{
			const size_t separator = part.find(':');
			entry.cost.emplace_back(part.substr(0, separator), separator == std::string::npos ? 0 : std::atoi(part.c_str() + separator + 1));
		}
		positions[entry.id] = {categories.size() - 1, categories.back().entries.size()};
		categories.back().entries.push_back(std::move(entry));
	}
	// The links back
	const auto unknown = [this](const std::string &id) { return !positions.count(id); };
	const auto get = [this](const std::string &id) -> Entry &
	{
		const Position &position = positions.at(id);
		return categories[position.category].entries[position.entry];
	};
	for (auto &category : categories)
		for (auto &entry : category.entries)
		{
			entry.made_in.erase(std::remove_if(entry.made_in.begin(), entry.made_in.end(), unknown), entry.made_in.end());
			entry.see.erase(std::remove_if(entry.see.begin(), entry.see.end(), unknown), entry.see.end());
			entry.cost.erase(std::remove_if(entry.cost.begin(), entry.cost.end(), [&](const auto &part) { return unknown(part.first); }), entry.cost.end());
			for (const auto &id : entry.made_in) get(id).products.push_back(entry.id);
			for (const auto &part : entry.cost) get(part.first).used_for.push_back(entry.id);
		}
}

const C4HelpContent::Entry *C4HelpContent::Find(const std::string &id, Position *position) const
{
	const auto it = positions.find(id);
	if (it == positions.end()) return nullptr;
	if (position) *position = it->second;
	return &categories[it->second.category].entries[it->second.entry];
}
