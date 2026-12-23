/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#include "C4Include.h"
#include "gui/C4HelpContent.h"

#include <gtest/gtest.h>

namespace
{
constexpr const char *facts =
	"# comment\r\n"
	"[Category_Tools]\r\nSymbol=Tool\r\n"
	"[Shovel]\nPicture=2\nValue=10\nCost=Metal:1,Wood:2,Unknown:3\nMadeIn=Workshop,Unknown\n"
	"[NoText]\nValue=5\n"
	"[Category_Rest]\nSymbol=Cube\n"
	"[Workshop]\nPowerNeed=4\nSee=Shovel,NoText\n"
	"[Wood]\n[Metal]\n";
constexpr const char *texts =
	"[Category_Tools]\nName=Tools\n[Category_Rest]\nName=Rest\n"
	"[Shovel]\nName=Shovel\nText=Digs.||a=b\n"
	"[Workshop]\nName=Workshop\n[Wood]\nName=Wood\n[Metal]\nName=Metal\n";
}

TEST(C4HelpContentTest, ReadsEntries)
{
	C4HelpContent content;
	content.Load(facts, texts);
	ASSERT_EQ(2u, content.GetCategories().size());
	EXPECT_EQ("Tools", content.GetCategories()[0].name);
	EXPECT_EQ("Tool", content.GetCategories()[0].symbol);
	// Without a text, there is nothing to show.
	EXPECT_EQ(1u, content.GetCategories()[0].entries.size());
	EXPECT_EQ(nullptr, content.Find("NoText"));

	C4HelpContent::Position position;
	const auto *shovel = content.Find("Shovel", &position);
	ASSERT_NE(nullptr, shovel);
	EXPECT_EQ(0u, position.category);
	EXPECT_EQ(0u, position.entry);
	EXPECT_EQ("Digs.||a=b", shovel->text);
	EXPECT_EQ(2, shovel->picture);
	EXPECT_EQ(10, shovel->value);
	EXPECT_EQ(-1, content.Find("Wood")->picture);
}

TEST(C4HelpContentTest, LinksEntriesInBothDirections)
{
	C4HelpContent content;
	content.Load(facts, texts);
	const auto *shovel = content.Find("Shovel");
	const std::vector<std::pair<std::string, int32_t>> cost{{"Metal", 1}, {"Wood", 2}};
	EXPECT_EQ(cost, shovel->cost);
	EXPECT_EQ(std::vector<std::string>{"Workshop"}, shovel->made_in);
	EXPECT_EQ(std::vector<std::string>{"Shovel"}, content.Find("Workshop")->products);
	EXPECT_EQ(std::vector<std::string>{"Shovel"}, content.Find("Workshop")->see);
	EXPECT_EQ(std::vector<std::string>{"Shovel"}, content.Find("Wood")->used_for);
}

TEST(C4HelpContentTest, SurvivesBrokenFiles)
{
	C4HelpContent content;
	content.Load("", "");
	EXPECT_TRUE(content.GetCategories().empty());
	content.Load("Value=3\n[Shovel]\n[Category_\n[\n=\nCost=:,,\n", "[Shovel]\nName=Shovel");
	EXPECT_EQ(nullptr, content.Find("Shovel"));
}
