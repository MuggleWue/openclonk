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


#include <C4Include.h>
#include "lib/C4WordFilter.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

using C4WordFilter::Censor;

TEST(C4WordFilterTest, HidesOffensiveWords)
{
	EXPECT_EQ("You ****ing noob", Censor("You fucking noob").replace(8, 3, "ing"));
	EXPECT_EQ("Du *********!", Censor("Du Arschloch!"));
	// one asterisk for each character, not for each byte
	EXPECT_EQ("***********", Censor("Arschlöcher"));
	EXPECT_EQ("*******", Censor("Scheiße"));
	EXPECT_EQ("****", Censor("FUCK"));
	EXPECT_EQ("**** *** 1", Censor("Fuck you 1").replace(5, 3, "***"));
	EXPECT_EQ("***********", Censor("Hurensohn12").replace(9, 2, "**"));
	EXPECT_EQ("**** ********", Censor("kill yourself"));
	EXPECT_EQ("**** **** ********!", Censor("shit Kill yourself!"));
	EXPECT_EQ("*** ****", Censor("Töte dich").replace(0, 4, "***"));
}

TEST(C4WordFilterTest, SeesThroughDisguises)
{
	EXPECT_EQ("*******", Censor("fuuuuck"));
	EXPECT_EQ("****", Censor("sh1t"));
	EXPECT_EQ("****!", Censor("sh!t!"));
	EXPECT_EQ("*****", Censor("n4z1s"));
	EXPECT_EQ("* * * *", Censor("f u c k"));
	EXPECT_EQ("*.*.*.*", Censor("f.u.c.k"));
	EXPECT_EQ("****_you", Censor("fuck_you"));
	EXPECT_EQ("****", Censor("f\u0443ck")); // Cyrillic letter
	EXPECT_EQ("**\u200b**", Censor("fu\u200bck")); // invisible character
	// Colors stay, but do not hide a word
	EXPECT_EQ("**<c ff0000>**</c> x", Censor("fu<c ff0000>ck</c> x"));
}

TEST(C4WordFilterTest, KeepsHarmlessTexts)
{
	for (const char *text : { "", "Hallo zusammen!", "Scunthorpe", "Das ist aber dick", "Der Schwanz vom Wipf", "Nigeria", "Kikeriki",
	                          "Das Pferd ist ein Rappe", "Vergaser", "Trafficking", "Nutella", "1337 455 5417", "100 $ !!!", "*** 5 ***",
	                          "a s d f", "Klasse", "assassin", "Moses", "Wir wanken", "<c ff00ff>Sven</c>", "\xff\xfe", "Übung", "日本" })
		EXPECT_EQ(text, Censor(text));
}

TEST(C4WordFilterTest, CensoringTwiceChangesNothing)
{
	for (const char *text : { "fuck", "f u c k y o u", "shit5hit", "xfuckxshit", "sh!t!!", "a$$hole", "fuck2", "Kill yourself you nazi1" })
	{
		const std::string once = Censor(text);
		EXPECT_NE(text, once);
		EXPECT_EQ(once, Censor(once));
	}
	EXPECT_TRUE(C4WordFilter::IsOffensive("fuck"));
	EXPECT_FALSE(C4WordFilter::IsOffensive("luck"));
}

// Names of Clonks and all texts of the game must never be hidden
TEST(C4WordFilterTest, KeepsTextsOfTheGame)
{
	int files = 0;
	for (const auto &entry : std::filesystem::recursive_directory_iterator(OC_TEST_PLANET_PATH))
	{
		if (!entry.is_regular_file() || entry.path().extension() != ".txt") continue;
		++files;
		std::ifstream file(entry.path());
		for (std::string line; std::getline(file, line); )
			EXPECT_EQ(line, Censor(line)) << entry.path();
	}
	EXPECT_GT(files, 100);
}
