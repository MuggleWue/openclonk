/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */
// Plays a scene of the help and draws the fingers that operate it

#ifndef INC_C4HelpSceneView
#define INC_C4HelpSceneView

#include "graphics/C4FacetEx.h"
#include "gui/C4Gui.h"
#include "gui/C4HelpScene.h"
#include "platform/C4TimeMilliseconds.h"

class C4HelpSceneView : public C4GUI::Window
{
public:
	// The scene must live as long as this.
	C4HelpSceneView(const C4HelpScene &scene, const C4Rect &bounds);
	static int32_t GetNeededHeight(const C4HelpScene &scene, int32_t wdt);

protected:
	void DrawElement(C4TargetFacet &cgo) override;

private:
	const C4HelpScene &scene;
	C4FacetSurface picture;
	C4TimeMilliseconds start;

	// Where the scene is drawn. Left-handed players see it mirrored, like their controls.
	struct Area
	{
		C4Surface *surface;
		float x, y, scale;
		int32_t wdt;
		bool mirrored;
		float X(float scene_x) const { return x + (mirrored ? wdt - scene_x : scene_x) * scale; }
		float Y(float scene_y) const { return y + scene_y * scale; }
		float Points(float points) const;
	};

	static int32_t GetCaptionHeight();
	void DrawPicture(const Area &area, int32_t time) const;
	void DrawFinger(const Area &area, const C4HelpScene::Finger &finger, int32_t time) const;
	void DrawMenu(const Area &area, int32_t time) const;
	void DrawCaption(const Area &area, int32_t time) const;
	std::string GetCaption(int32_t time) const;
};

#endif
