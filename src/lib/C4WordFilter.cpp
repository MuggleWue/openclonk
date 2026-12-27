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
#include "lib/C4WordFilter.h"

#include "lib/C4Markup.h"

namespace
{
	// Lower case, without accents, ß as ss. An asterisk at the start or end stands for any letters.
	// Keep out what is also a harmless word in German or English (such as "dick" or "Schwanz") and
	// parts that occur in harmless words. The unit test checks all texts of the game against the list.
	constexpr std::string_view Words[] =
	{
		// English
		"*fuck*", "fck", "fcking", "fuk", "fuker", "fuking", "shit", "shits", "shitty", "shithead*", "shitface*", "*bullshit*",
		"cunt*", "bitch*", "whore*", "slut", "sluts", "slutty", "dickhead*", "dickpic*", "cocksuck*", "pussy", "pussies",
		"asshole*", "arsehole*", "dumbass*", "jackass*", "bastard*", "wank", "wanker", "wankers", "wanking", "twat", "twats",
		"nigger*", "nigga", "niggas", "niggaz", "faggot*", "fag", "fags", "retard", "retards", "retarded", "tranny", "trannies",
		"kike", "kikes", "gook", "gooks", "spic", "spics", "wetback*", "paki", "pakis",
		"porn", "porno*", "pornhub*", "hentai", "blowjob*", "handjob*", "dildo*", "jizz*", "penis", "vagina",
		"rape", "raped", "rapist*", "raping", "pedo", "pedos", "paedo*", "pedophil*", "kys",
		// German
		"*arschloch*", "arsch", "arschgeig*", "arschkriech*", "arschgesicht*", "*fotze*", "*hurensohn*", "hure", "huren", "huso",
		"nutte", "nutten", "nuttig*", "schlampe", "schlampen", "wichs*", "*wichser*", "ficken", "fick", "fickt", "ficker*", "fickdich*", "ficks*", "gefickt*", "*verfickt*", "*mutterfick*", "*kinderfick*",
		"schwuchtel*", "spast", "spasti", "spastis", "spasten", "missgeburt*", "mongo", "mongos", "kanake*", "kanacke*", "neger*", "zigeuner*",
		"titten*", "pimmel*", "*scheisse*", "scheiss*", "beschissen*", "drecksau*", "dreckssau*", "vergasen", "vergast",
		"judensau*", "judenschwein*", "drecksjud*", "nazi", "nazis", "hitler*", "siegheil", "heilhitler",
	};

	// Several words that are offensive only together
	constexpr std::string_view Phrases[] =
	{
		"kill yourself", "kill urself", "sieg heil", "heil hitler",
		"tote dich", "bring dich um", "hang dich auf", "geh sterben",
	};

	// One character of the text, ignoring markup
	struct Char
	{
		size_t start, end;       // bytes in the text
		std::string_view letter; // as in the list of words; empty for everything but letters
		bool substitute;         // a digit or sign that is often used instead of a letter
	};

	struct Word
	{
		size_t first, last; // characters, including the last one
	};

	std::string_view GetLetter(uint32_t c, bool &substitute)
	{
		static constexpr std::string_view Alphabet = "abcdefghijklmnopqrstuvwxyz";
		substitute = false;
		if (c >= 'A' && c <= 'Z') return Alphabet.substr(c - 'A', 1);
		if (c >= 'a' && c <= 'z') return Alphabet.substr(c - 'a', 1);
		if (c >= 0xff21 && c <= 0xff3a) return Alphabet.substr(c - 0xff21, 1); // full width
		if (c >= 0xff41 && c <= 0xff5a) return Alphabet.substr(c - 0xff41, 1);
		if (c >= 0xc0 && c <= 0xff)
		{
			static constexpr std::string_view Latin = "aaaaaaaceeeeiiiidnooooo ouuuuypsaaaaaaaceeeeiiiidnooooo ouuuuypy";
			if (c == 0xdf) return "ss";
			const std::string_view letter = Latin.substr(c - 0xc0, 1);
			return letter == " " ? std::string_view() : letter;
		}
		if (c == 0x1e9e) return "ss";
		substitute = true;
		switch (c)
		{
		case '0': return "o";
		case '1': case '!': return "i";
		case '3': return "e";
		case '4': case '@': return "a";
		case '5': case '$': return "s";
		case '7': return "t";
		}
		substitute = false;
		// Cyrillic and Greek letters that look the same
		switch (c)
		{
		case 0x430: case 0x410: case 0x391: case 0x3b1: return "a";
		case 0x412: case 0x392: return "b";
		case 0x441: case 0x421: return "c";
		case 0x435: case 0x415: case 0x395: return "e";
		case 0x41d: case 0x397: return "h";
		case 0x456: case 0x406: case 0x399: case 0x3b9: return "i";
		case 0x43a: case 0x41a: case 0x39a: case 0x3ba: return "k";
		case 0x43e: case 0x41e: case 0x39f: case 0x3bf: return "o";
		case 0x440: case 0x420: case 0x3a1: return "p";
		case 0x442: case 0x422: case 0x3a4: return "t";
		case 0x443: case 0x423: case 0x3c5: return "u";
		case 0x445: case 0x425: case 0x3a7: return "x";
		}
		return {};
	}

	bool IsInvisible(uint32_t c)
	{
		// soft hyphen, zero width characters, accents that belong to the letter before
		return c == 0xad || (c >= 0x200b && c <= 0x200f) || c == 0x2060 || c == 0xfeff || (c >= 0x300 && c <= 0x36f);
	}

	std::vector<Char> GetChars(const std::string &text)
	{
		std::vector<Char> chars;
		C4Markup markup(false);
		const char *pos = text.c_str();
		const char *const end = pos + text.size();
		while (pos < end)
		{
			markup.SkipTags(&pos);
			if (pos >= end) break;
			const char *start = pos;
			const uint32_t c = GetNextCharacter(&pos);
			if (pos <= start) pos = start + 1;
			if (pos > end) pos = end;
			if (IsInvisible(c)) continue;
			Char result{size_t(start - text.c_str()), size_t(pos - text.c_str()), {}, false};
			result.letter = GetLetter(c, result.substitute);
			chars.push_back(result);
		}
		return chars;
	}

	// Whether the letters are this word. Letters may be repeated: "shiiit" is "shit", but "as" is not "ass".
	// Two consonants instead of one often make a different word ("Rappe"), three never do.
	bool StartsWithWord(std::string_view letters, std::string_view word, bool to_end)
	{
		size_t pos = 0;
		for (size_t i = 0; i < word.size(); )
		{
			const char c = word[i];
			size_t needed = 0, found = 0;
			for (; i < word.size() && word[i] == c; ++i) ++needed;
			for (; pos < letters.size() && letters[pos] == c; ++pos) ++found;
			const bool vowel = std::string_view("aeiou").find(c) != std::string_view::npos;
			if (found < needed || (found == needed + 1 && !vowel)) return false;
		}
		return !to_end || pos == letters.size();
	}

	bool IsWord(std::string_view letters, std::string_view word)
	{
		const bool any_start = word.front() == '*', any_end = word.back() == '*';
		if (any_start) word.remove_prefix(1);
		if (any_end) word.remove_suffix(1);
		for (size_t start = 0; start < letters.size(); ++start)
		{
			if (StartsWithWord(letters.substr(start), word, !any_end)) return true;
			if (!any_start) break;
		}
		return false;
	}

	bool IsListed(std::string_view letters)
	{
		return std::any_of(std::begin(Words), std::end(Words), [&](std::string_view word) { return IsWord(letters, word); });
	}

	std::string GetLetters(const std::vector<Char> &chars, Word word)
	{
		std::string letters;
		for (size_t i = word.first; i <= word.last; ++i) letters += chars[i].letter;
		return letters;
	}
}

std::string C4WordFilter::Censor(std::string_view source)
{
	std::string text(source);
	const std::vector<Char> chars = GetChars(text);

	// Runs of letters
	std::vector<Word> words;
	for (size_t i = 0; i < chars.size(); ++i)
	{
		if (chars[i].letter.empty()) continue;
		if (i && !chars[i - 1].letter.empty()) words.back().last = i;
		else words.push_back({i, i});
	}
	// Numbers and signs alone are no words
	std::erase_if(words, [&](Word word)
	{
		return std::all_of(chars.begin() + word.first, chars.begin() + word.last + 1, [](const Char &c) { return c.substitute; });
	});

	std::vector<bool> hidden(chars.size());
	const auto hide = [&](size_t first, size_t last)
	{
		for (size_t i = first; i <= last; ++i)
			if (!chars[i].letter.empty()) hidden[i] = true;
	};

	std::vector<std::string> letters;
	for (const Word &word : words)
	{
		letters.push_back(GetLetters(chars, word));
		// Digits and exclamation marks around a word do not have to be a part of it
		Word core = word;
		while (chars[core.first].substitute) ++core.first;
		while (chars[core.last].substitute) --core.last;
		if (IsListed(letters.back())) hide(word.first, word.last);
		else if (IsListed(GetLetters(chars, core))) hide(core.first, core.last);
		else if (IsListed(GetLetters(chars, {word.first, core.last}))) hide(word.first, core.last);
		else if (IsListed(GetLetters(chars, {core.first, word.last}))) hide(core.first, word.last);
	}

	// Single letters with a gap: "f u c k"
	for (size_t i = 0; i < words.size(); )
	{
		size_t end = i;
		std::string joined;
		while (end < words.size() && words[end].first == words[end].last && (end == i || words[end].first == words[end - 1].last + 2))
			joined += letters[end++];
		if (joined.size() >= 4 && IsListed(joined)) hide(words[i].first, words[end - 1].last);
		i = std::max(end, i + 1);
	}

	for (std::string_view phrase : Phrases)
	{
		std::vector<std::string_view> parts;
		for (size_t i = 0; std::optional<std::string_view> part = GetSection(phrase, i, ' '); ++i) parts.push_back(*part);
		for (size_t i = 0; i + parts.size() <= words.size(); ++i)
		{
			bool found = true;
			for (size_t j = 0; found && j < parts.size(); ++j)
			{
				std::string word = GetLetters(chars, words[i + j]);
				// "kill yourself!"
				if (j + 1 == parts.size())
					for (size_t last = words[i + j].last; chars[last].substitute; --last) word.resize(word.size() - chars[last].letter.size());
				found = StartsWithWord(word, parts[j], true);
			}
			if (found) hide(words[i].first, words[i + parts.size() - 1].last);
		}
	}

	// From the end, so that the positions stay valid
	for (size_t i = chars.size(); i-- > 0; )
		if (hidden[i]) text.replace(chars[i].start, chars[i].end - chars[i].start, "*");
	return text;
}

bool C4WordFilter::IsOffensive(std::string_view text)
{
	return Censor(text) != text;
}
