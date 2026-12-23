/**
	ControllerMenu

	Shows a button for the player menu in the top right corner.
*/

// HUD margin and size in tenths of em.
static const GUI_Controller_Menu_IconSize = 30;
static const GUI_Controller_Menu_IconMargin = 4;

local menu_button_id;

private func Construction()
{
	var margin = GUI_Controller_Menu_IconMargin;
	var whole = margin + GUI_Controller_Menu_IconSize;
	var button =
	{
		Target = this,
		Player = GetOwner(),
		Style = GUI_Multiple | GUI_Glass,
		BackgroundColor = GUI_Glass_Tint,
		Left = Format("100%%%s", ToEmString(-whole)),
		Right = Format("100%%%s", ToEmString(-margin)),
		Top = ToEmString(margin),
		Bottom = ToEmString(whole),
		Priority = 1,
		Tooltip = "$Menu$",
		OnClick = GuiAction_Call(this, "OnMenuButtonClick")
	};
	// Three lines
	for (var i = 0; i < 3; ++i)
	{
		var line =
		{
			Style = GUI_GlassInset | GUI_GlassRound | GUI_IgnoreMouse,
			BackgroundColor = 0xffffffff,
			Left = "28%", Right = "72%",
			Top = Format("%d%%", 31 + 15 * i),
			Bottom = Format("%d%%", 38 + 15 * i)
		};
		button[Format("line%d", i)] = line;
	}
	menu_button_id = GuiOpen(button);
	return _inherited(...);
}

private func Destruction()
{
	GuiClose(menu_button_id);
	return _inherited(...);
}

public func OnMenuButtonClick()
{
	OpenPlayerMenu(GetOwner());
}
