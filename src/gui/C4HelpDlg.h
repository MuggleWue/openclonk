/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */
// Help with descriptions of animals, structures, items and more. Can be opened from the home screen and in the game.

#ifndef INC_C4HelpDlg
#define INC_C4HelpDlg

#include "graphics/C4FacetEx.h"
#include "gui/C4Gui.h"
#include "gui/C4HelpContent.h"
#include "gui/C4HelpScene.h"
#include "gui/C4StartupRail.h"

#include <functional>
#include <memory>

class C4HelpDlg : public C4GUI::Dialog
{
public:
	C4HelpDlg();
	~C4HelpDlg() override;

	static bool Toggle(); // opens the help, or closes it if it is open

	const C4HelpContent &GetContent() const { return content; }
	size_t GetCategoryIndex() const { return category; }
	size_t GetEntryIndex() const { return entry; }
	const C4HelpContent::Category *GetCategory() const;
	const C4HelpContent::Entry *GetEntry() const;
	// The contents change with the next frame, as the button that was pressed may be among what is replaced.
	void SelectCategory(size_t index);
	void SelectEntry(size_t index);
	void OpenEntry(const std::string &id);

	void DrawPicture(C4Surface *surface, const C4HelpContent::Entry &entry, const C4HelpContent::Category &category, float x, float y, float size) const;

	void Draw(C4TargetFacet &cgo) override;

protected:
	const char *GetID() override { return "HelpDialog"; }
	bool IsExclusiveDialog() override { return true; }
	bool OnEnter() override { return true; } // Enter presses the button with the focus, but does not close the help
	bool AdaptsToScreenSize() override { return true; }
	void OnScreenSizeChanged() override;
	void OnShown() override;
	void OnClosed(bool ok) override;

private:
	class Panel;

	static C4HelpDlg *instance;

	C4HelpContent content;
	C4FacetID pictures;
	std::map<std::string, C4HelpScene> scenes;
	size_t category{0}, entry{0};
	bool update_categories{true}, update_entries{true}, update_details{true};
	bool paused_game{false};
	Panel *category_panel{nullptr}, *entry_panel{nullptr}, *detail_panel{nullptr};
	std::unique_ptr<C4KeyBinding> key_previous, key_next;

	void LoadContent();
	void CreatePanels();
	void UpdateContents();
	void FillCategories();
	void FillEntries();
	void FillDetails();
	bool KeySelectNeighbor(int offset);
};

#endif
