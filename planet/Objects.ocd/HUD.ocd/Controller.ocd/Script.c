/**
	HUD Controller
	Controls the player HUD and all its subsystems, which are:
		* Inventory
		* Actionbar
		* Crew selectors
		* Goal
		* Menu button
		* Wealth
	All of the subsystems are handled by different included definitions
	and use overloaded functions.

	Receives all engine callbacks that are forwarded to environment objects.

	Creates and removes the crew selectors as well as reorders them and
	manages when a crew changes it's controller. Responsible for taking
	care of the action bar.

	@authors Newton, Mimmo_O, Zapper, Maikel
*/

// Tints of the glass surfaces, see GUI_Glass and GUI_GlassInset.
static const GUI_Glass_Tint = 0x5c141c28;
static const GUI_Glass_Slot = 0x24ffffff;
static const GUI_Glass_Selected = 0x9958a0ff;
static const GUI_Glass_Track = 0x59000000;

// Include the different subsystems of the HUD. They all handle their part
// themselves via overloading of callbacks.
#include GUI_Controller_InventoryBar
#include GUI_Controller_ActionBar
#include GUI_Controller_CrewBar
#include GUI_Controller_Goal
#include GUI_Controller_Menu
#include GUI_Controller_Wealth
// Include the basic functionality of the HUD
#include Library_HUDController

// Name of the key for a control. Empty if the player plays with touch gestures instead of keys.
public func GetControlLabel(int control)
{
	if (HasTouchControl(GetOwner())) return "";
	return Format("<c b8c4d4>%s</c>", GetPlayerControlAssignment(GetOwner(), control, true, true));
}

// Forwards a control to the selected Clonk as if the key for it was pressed and released.
private func TapControl(int control)
{
	var clonk = GetCursor(GetOwner());
	if (!clonk || !clonk->GetCrewEnabled()) return;
	clonk->~ObjectControl(GetOwner(), control, 0, 0, 100, false, CONS_Down);
	if (clonk) clonk->~ObjectControl(GetOwner(), control, 0, 0, 100, false, CONS_Up);
}
