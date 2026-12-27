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
#include "network/C4Moderation.h"

#include "c4group/C4Language.h"
#include "config/C4Config.h"
#include "game/C4Application.h"
#include "game/C4Game.h"
#include "lib/C4Markup.h"
#include "lib/C4WordFilter.h"
#include "control/C4GameParameters.h"
#include "network/C4Client.h"
#include "network/C4Network2.h"

#include <deque>
#include <random>

namespace
{
	constexpr size_t MaxMessages = 100, MaxMessagesPerReport = 8, MaxBlocked = 500;

	struct Message
	{
		C4Moderation::Person person;
		std::string text;
	};
	std::deque<Message> messages;

	// The settings hold the list as text: "ID:name;ID:name", the names in hexadecimal digits
	std::vector<C4Moderation::Person> blocked;
	std::string blocked_text; // from which the list was read

	std::string ToHex(std::string_view text)
	{
		std::string result;
		for (unsigned char c : text) result += FormatString("%02x", c);
		return result;
	}

	std::string FromHex(std::string_view hex)
	{
		std::string result;
		for (size_t i = 0; i + 1 < hex.size(); i += 2)
			result += static_cast<char>(std::strtoul(std::string(hex.substr(i, 2)).c_str(), nullptr, 16));
		return result;
	}

	void UpdateList()
	{
		const std::string &text = C4Config::Active().Moderation.Blocked;
		if (text == blocked_text) return;
		blocked_text = text;
		blocked.clear();
		for (size_t i = 0; std::optional<std::string_view> entry = GetSection(text, i, ';'); ++i)
		{
			const size_t separator = entry->find(':');
			if (separator == std::string_view::npos) continue;
			blocked.push_back({std::string(entry->substr(0, separator)), FromHex(entry->substr(separator + 1))});
		}
	}

	void SaveList()
	{
		std::string text;
		for (const auto &person : blocked)
		{
			if (!text.empty()) text += ';';
			text += person.id + ':' + ToHex(person.name);
		}
		blocked_text = C4Config::Active().Moderation.Blocked = text;
		// Phones close apps without asking
		if (C4Config::Active().ConfigLoaded) C4Config::Active().Save();
	}

	bool IsSame(const C4Moderation::Person &a, const C4Moderation::Person &b)
	{
		if (!a.id.empty() && !b.id.empty()) return a.id == b.id;
		// Older versions have no ID. A hidden name could be anybody's.
		return !a.name.empty() && a.name.find('*') == std::string::npos && EqualsNoCase(a.name, b.name);
	}
}

C4Moderation::Person C4Moderation::GetPerson(const C4ClientCore &core)
{
	return {core.getInstallID(), core.getName()};
}

const std::string &C4Moderation::GetInstallID()
{
	std::string &id = C4Config::Active().Moderation.InstallID;
	if (id.empty())
	{
		std::random_device random;
		for (int i = 0; i < 3; ++i) id += FormatString("%08x", static_cast<unsigned int>(random()));
		// Phones close apps without asking
		if (C4Config::Active().ConfigLoaded) C4Config::Active().Save();
	}
	return id;
}

const std::vector<C4Moderation::Person> &C4Moderation::GetBlocked()
{
	UpdateList();
	return blocked;
}

bool C4Moderation::IsBlocked(const C4ClientCore &core)
{
	UpdateList();
	if (blocked.empty()) return false;
	const Person person = GetPerson(core);
	return std::any_of(blocked.begin(), blocked.end(), [&](const Person &other) { return IsSame(person, other); });
}

void C4Moderation::Block(const Person &person)
{
	Unblock(person);
	if (blocked.size() >= MaxBlocked) blocked.erase(blocked.begin());
	blocked.push_back(person);
	SaveList();
}

void C4Moderation::Unblock(const Person &person)
{
	UpdateList();
	if (std::erase_if(blocked, [&](const Person &other) { return IsSame(person, other); })) SaveList();
}

void C4Moderation::SetClientBlocked(const C4Client &client, bool blocked)
{
	if (client.isLocal()) return;
	const Person person = GetPerson(client.getCore());
	if (!blocked)
	{
		Unblock(person);
		return;
	}
	Block(person);
	LogF(LoadResStr("IDS_MSG_PLAYERBLOCKED"), person.name.c_str());
	// In the league, the others have to agree
	if (C4Application::Instance().Network.isHost() && !C4Game::Active().Parameters.isLeague())
		C4Game::Active().Clients.CtrlRemove(&client, LoadResStr("IDS_MSG_KICKFROMCLIENTLIST"));
}

void C4Moderation::NoteMessage(const C4ClientCore &core, std::string_view text)
{
	std::string plain(text);
	C4Markup::StripMarkup(plain);
	messages.push_back({GetPerson(core), std::move(plain)});
	if (messages.size() > MaxMessages) messages.pop_front();
}

std::vector<std::string> C4Moderation::GetMessages(const Person &person)
{
	std::vector<std::string> result;
	for (auto message = messages.rbegin(); message != messages.rend() && result.size() < MaxMessagesPerReport; ++message)
		if (IsSame(message->person, person)) result.insert(result.begin(), message->text);
	return result;
}

void C4Moderation::ClearMessages()
{
	messages.clear();
}

std::string C4Moderation::GameName(std::string_view name)
{
	return C4Application::Instance().Network.isEnabled() ? C4WordFilter::Censor(name) : std::string(name);
}

std::string C4Moderation::GetMailURL(std::string_view subject, std::string_view body)
{
	const auto encode = [](std::string_view text)
	{
		std::string result;
		for (unsigned char c : text)
		{
			if (c < 0x80 && (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')) result += static_cast<char>(c);
			else if (c == '\n') result += "%0D%0A";
			else result += FormatString("%%%02X", c);
		}
		return result;
	};
	return FormatString("mailto:%s?subject=%s&body=%s", ContactAddress, encode(subject).c_str(), encode(body).c_str());
}
