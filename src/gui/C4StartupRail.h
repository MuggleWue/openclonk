/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */
// Navigation shared by all startup screens: a glass rail at the left border

#ifndef INC_C4StartupRail
#define INC_C4StartupRail

#include "gui/C4Startup.h"

namespace StartupSymbol
{
	enum Type { Home, Play, Learn, Network, Players, Mods, Settings, About, Exit, Notes, Editor };
	// Line symbol in the given square
	void Draw(C4Surface *sfc, Type type, float x, float y, float size, uint32_t clr);
}

// The rail itself. Every entry leads to one of the main screens.
class C4StartupRail : public C4GUI::Window
{
public:
	static int32_t GetWidth();
	C4StartupRail(const C4Rect &bounds);

protected:
	void DrawElement(C4TargetFacet &cgo) override;
};

// Large glass card with a symbol, a title and a description
class C4StartupCard : public C4GUI::Button
{
public:
	C4StartupCard(StartupSymbol::Type symbol, const char *title, const char *description, const C4Rect &bounds, std::function<void()> action, bool primary = false);

protected:
	void DrawElement(C4TargetFacet &cgo) override;
	void OnPress() override;

private:
	StartupSymbol::Type symbol;
	std::string description;
	std::function<void()> action;
	bool primary;
};

// Small glass button with a symbol and a text, as wide as needed
class C4StartupChip : public C4GUI::Button
{
public:
	C4StartupChip(StartupSymbol::Type symbol, const char *text, const C4Rect &bounds, std::function<void()> action);
	static int32_t GetNeededWidth(const char *text, int32_t height);

protected:
	void DrawElement(C4TargetFacet &cgo) override;
	void OnPress() override;

private:
	StartupSymbol::Type symbol;
	std::function<void()> action;
};

#endif
