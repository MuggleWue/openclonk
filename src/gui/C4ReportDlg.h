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
// Protection from strangers in network games: report somebody, the list of blocked players and the rules

#ifndef INC_C4ReportDlg
#define INC_C4ReportDlg

#include "gui/C4Gui.h"
#include "network/C4Moderation.h"

class C4Network2Reference;

// Asks for the reason and opens the mail app with a report to the publisher of the app
class C4ReportDlg : public C4GUI::Dialog
{
public:
	struct Subject
	{
		C4Moderation::Person person;
		std::string game, comment; // title of the round, what the host has written about it
		bool is_game{false};       // report a game in the list and not a player
	};

	explicit C4ReportDlg(Subject subject);
	static void ShowForClient(int32_t client_id);             // in the current game
	static void ShowForGame(const C4Network2Reference &game); // in the list of games

	static constexpr int ReasonCount = 6;

protected:
	const char *GetID() override { return "ReportDlg"; }
	void OnClosed(bool ok) override;

private:
	class ReasonButton;

	std::string GetReport() const;

	Subject subject;
	int reason{0};
	bool block{true};
	C4GUI::CheckBox *block_check;
};

// Players who were blocked. Each of them can be unblocked again.
class C4BlockedPlayersDlg : public C4GUI::Dialog
{
public:
	C4BlockedPlayersDlg();

protected:
	const char *GetID() override { return "BlockedPlayersDlg"; }

private:
	class PersonButton;
};

namespace C4GameRules
{
	// Games with strangers need the consent to the rules. Returns whether the player has agreed, now or before.
	bool IsAccepted();
	bool Ask();
}

#endif
