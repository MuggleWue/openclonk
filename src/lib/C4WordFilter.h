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
// Hides offensive words in texts that other players have written

#ifndef INC_C4WordFilter
#define INC_C4WordFilter

namespace C4WordFilter
{
	// The text with an asterisk for each character of an offensive word. Markup stays as it is.
	// Censoring a censored text changes nothing. The result only depends on the text, so all
	// devices in a network game get the same one.
	std::string Censor(std::string_view text);
	bool IsOffensive(std::string_view text);
}

#endif
