/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#include "C4Include.h"
#include "gui/C4HelpScene.h"

#include <gtest/gtest.h>

namespace
{
constexpr const char *scenes =
	"# comment\r\n"
	"[Throw]\r\nPicture=Throw.jpg\nSize=100,50\nLength=1000\n"
	"Finger=swipe,200,10,20,400,30,40\nFinger=stick,800,5,5,900,5,5\n"
	"Part=0,50,16,16\nPart=16,50,16,16\n"
	"Frame=0\nFrame=300,0,8,8\nFrame=600,1,24,8,7,0,0\n"
	"[NoFinger]\nPicture=Throw.jpg\nSize=100,50\nLength=1000\n"
	"[View]\nPicture=View.jpg\nSize=100,50\nLength=1000\nFinger=drag,0,1,1\nView=0,50,25,100,500,60,25,200\n";
}

TEST(C4HelpSceneTest, ShowsTheLatestFrame)
{
	const auto loaded = C4HelpScene::Load(scenes);
	const C4HelpScene &scene = loaded.at("Throw");
	EXPECT_EQ("Throw.jpg", scene.picture);
	EXPECT_TRUE(scene.GetFrame(299)->parts.empty());
	ASSERT_EQ(1u, scene.GetFrame(300)->parts.size());
	EXPECT_EQ(8, scene.GetFrame(599)->parts[0].x);
	// Part 7 does not exist.
	ASSERT_EQ(1u, scene.GetFrame(5000)->parts.size());
	EXPECT_EQ(1u, scene.GetFrame(5000)->parts[0].part);
}

TEST(C4HelpSceneTest, MovesFingers)
{
	const auto loaded = C4HelpScene::Load(scenes);
	const C4HelpScene &scene = loaded.at("Throw");
	const auto &finger = scene.fingers.at(0);
	EXPECT_FALSE(finger.IsDown(199));
	EXPECT_TRUE(finger.IsDown(200));
	EXPECT_FALSE(finger.IsDown(400));
	EXPECT_FLOAT_EQ(20, finger.GetPosition(300).x);
	EXPECT_FLOAT_EQ(30, finger.GetPosition(300).y);
	EXPECT_FLOAT_EQ(10, finger.GetPosition(0).x);
	EXPECT_FLOAT_EQ(30, finger.GetPosition(900).x);
	EXPECT_EQ(&scene.fingers[0], scene.GetExplained(0));
	EXPECT_EQ(&scene.fingers[1], scene.GetExplained(700));
}

TEST(C4HelpSceneTest, MovesTheView)
{
	const auto loaded = C4HelpScene::Load(scenes);
	const C4HelpScene &scene = loaded.at("View");
	EXPECT_EQ(nullptr, scene.GetFrame(100));
	EXPECT_FLOAT_EQ(1.5f, scene.GetView(250).zoom);
	EXPECT_FLOAT_EQ(55, scene.GetView(250).x);
	EXPECT_FLOAT_EQ(2, scene.GetView(900).zoom);
	EXPECT_FLOAT_EQ(50, loaded.at("Throw").GetView(100).x);
}

TEST(C4HelpSceneTest, SurvivesBrokenFiles)
{
	EXPECT_EQ(0u, C4HelpScene::Load(scenes).count("NoFinger"));
	EXPECT_TRUE(C4HelpScene::Load("").empty());
	EXPECT_TRUE(C4HelpScene::Load("Size=1,1\n[A]\nFinger=\nFinger=tap\nFinger=tap,1\nFinger=wave,1,1,1\nPart=1\nFrame=\nView=1\nSize=\nMenu=,\n[").empty());
}
