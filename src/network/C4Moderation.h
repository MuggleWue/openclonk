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
// Protection from what strangers write in network games: names without offensive words,
// players who stay blocked, and the data for a report

#ifndef INC_C4Moderation
#define INC_C4Moderation

#include <string>
#include <string_view>
#include <vector>

class C4Client;
class C4ClientCore;

namespace C4Moderation
{
	// Reports are sent to this address
	constexpr const char *ContactAddress = "mugglewue@pm.me";

	// Somebody at another device. The ID is a random number that the app has given itself, so
	// players are recognized in the next game, also if they have changed their name.
	struct Person
	{
		std::string id, name;
	};

	Person GetPerson(const C4ClientCore &core);
	const std::string &GetInstallID(); // of this device; created when needed first

	// The list is a part of the settings
	const std::vector<Person> &GetBlocked();
	bool IsBlocked(const C4ClientCore &core);
	void Block(const Person &person);
	void Unblock(const Person &person);

	// Block or unblock somebody in the current game. The host also removes them.
	void SetClientBlocked(const C4Client &client, bool blocked);

	// Keeps the last chat messages of other players for a report. They are never saved.
	void NoteMessage(const C4ClientCore &core, std::string_view text);
	std::vector<std::string> GetMessages(const Person &person);
	void ClearMessages();

	// A name as it is used in the current game: without offensive words in network games,
	// unchanged otherwise. All devices get the same result.
	std::string GameName(std::string_view name);

	// The address that opens the mail app with this text
	std::string GetMailURL(std::string_view subject, std::string_view body);
}

#endif
