/**
	Controller Crew Bar

	Displays the selected and the next crew member as cards in the top left corner.

	@authors Maikel, Clonkonaut
*/

/*
	crew_bars contains an array of proplists with the following attributes:
		ID: submenu ID. Unique in combination with the target == this
		shown: If the bar is currently shown

		Default bars are:
		0 - Health
		1 - Magic
		2 - Breath
*/

/*
	crew_warnings contains an array of integers, for proper positioning of crew warnings
	See IssueWarning()
*/

// HUD margin and size in tenths of em.
static const GUI_Controller_CrewBar_Margin = 4; // distance to the screen border and between the cards
static const GUI_Controller_CrewBar_CursorWidth = 105; // card of the selected clonk
static const GUI_Controller_CrewBar_CursorSize = 40;
static const GUI_Controller_CrewBar_NextWidth = 85; // card of the next clonk
static const GUI_Controller_CrewBar_IconSize = 27;
static const GUI_Controller_CrewBar_BarTop = 17; // first bar below the name
static const GUI_Controller_CrewBar_BarSize = 5;
static const GUI_Controller_CrewBar_BarMargin = 2;

local crew_bars;
local crew_warnings;

// To not have magic numbers
local crew_health_bar;
local crew_magic_bar;
local crew_breath_bar;
local crew_cursor_id;
local crew_next_id;
local crew_warning_id;

local crew_gui_menu;
local crew_gui_id;

// Shown when there are more than 3 crew members, clickable
local crew_plus_menu;
local crew_plus_id;

// Shown when the plus icon was clicked
local crew_info_menu;
local crew_info_id;

/* GUI creation */

// For custom HUD graphics overload the following function as deemed fit.

func AssembleCrewBar()
{
	var margin = GUI_Controller_CrewBar_Margin;
	var next_y = 2 * margin + GUI_Controller_CrewBar_CursorSize;
	var next_y_end = next_y + GUI_Controller_CrewBar_IconSize;
	var next_x_end = margin + GUI_Controller_CrewBar_NextWidth;

	crew_cursor_id = 1;
	crew_next_id = 10;
	crew_warning_id = 20;

	// Opens the list of all crew members
	crew_plus_menu =
	{
		Target = this,
		Player = GetOwner(),
		Style = GUI_Multiple | GUI_Glass,
		BackgroundColor = GUI_Glass_Tint,
		Left = ToEmString(next_x_end + margin),
		Right = ToEmString(next_x_end + margin + GUI_Controller_CrewBar_IconSize),
		Top = ToEmString(next_y),
		Bottom = ToEmString(next_y_end),
		Priority = 10,
		OnClick = GuiAction_Call(this, "OpenCrewInfo"),
		count = { Style = GUI_TextHCenter | GUI_TextVCenter, Text = "" }
	};

	crew_info_menu =
	{
		Target = this,
		Player = GetOwner(),
		Style = GUI_Multiple | GUI_FitChildren | GUI_Glass,
		BackgroundColor = GUI_Glass_Tint,
		Left = ToEmString(margin),
		Right = ToEmString(margin + 120),
		Top = ToEmString(next_y_end + margin),
		Bottom = ToEmString(next_y_end + margin + 30),
		Priority = 11
	};

	return
	{
		Target = this,
		ID = 1,
		Style = GUI_Multiple | GUI_NoCrop | GUI_TouchOnly,
		cursor =
		{
			Target = this,
			Player = NO_OWNER, // will be shown once a crew member is recruited
			ID = crew_cursor_id,
			Style = GUI_NoCrop | GUI_Glass,
			BackgroundColor = GUI_Glass_Tint,
			Left = ToEmString(margin),
			Right = ToEmString(margin + GUI_Controller_CrewBar_CursorWidth),
			Top = ToEmString(margin),
			Bottom = ToEmString(margin + GUI_Controller_CrewBar_CursorSize),
			OnClick = GuiAction_Call(this, "OnCrewCursorClick"),
			portrait = CrewCardPortrait(GUI_Controller_CrewBar_CursorSize, crew_cursor_id + 1)
		},
		next_clonk =
		{
			Target = this,
			Player = NO_OWNER, // will be shown once at least two crew members are recruited
			ID = crew_next_id,
			Style = GUI_NoCrop | GUI_Glass,
			BackgroundColor = GUI_Glass_Tint,
			Left = ToEmString(margin),
			Right = ToEmString(next_x_end),
			Top = ToEmString(next_y),
			Bottom = ToEmString(next_y_end),
			OnClick = GuiAction_Call(this, "OnCrewNextClick"),
			portrait = CrewCardPortrait(GUI_Controller_CrewBar_IconSize, crew_next_id + 1),
			health = CrewCardBar(crew_next_id + 2, GUI_Controller_CrewBar_IconSize, 14, RGB(255, 90, 80)),
			breath = CrewCardBar(crew_next_id + 3, GUI_Controller_CrewBar_IconSize, 20, RGB(80, 200, 255))
		},
		warning =// Displays warning signals for additional crew members
		{
			Target = this,
			Player = GetOwner(), // content will be added whenever something happens to a crew members not displayed
			ID = crew_warning_id,
			Style = GUI_NoCrop | GUI_IgnoreMouse,
			Left = ToEmString(margin),
			Right = ToEmString(margin + GUI_Controller_CrewBar_CursorWidth),
			Top = ToEmString(next_y_end + margin),
			Bottom = ToEmString(next_y_end + margin + 20),
			Priority = 10
		}
	};
}

// Picture, name and rank of a crew member: the left side of its card and the line above the bars.
private func CrewCardPortrait(int size, int heart_id)
{
	return
	{
		Target = this,
		Style = GUI_NoCrop | GUI_IgnoreMouse,
		picture =
		{
			Target = this,
			Left = "0.2em",
			Right = ToEmString(size - 4),
			Top = "0.2em",
			Bottom = "100%-0.2em",
			Priority = 3
		},
		name =
		{
			Target = this,
			Left = ToEmString(size),
			Right = "100%-2em",
			Top = "0.25em",
			Bottom = "1.35em",
			Style = GUI_TextLeft,
			Text = "",
			Priority = 3
		},
		rank =
		{
			Target = this,
			Style = GUI_NoCrop,
			Left = "0.2em",
			Right = "1.1em",
			Top = "0.2em",
			Bottom = "1.1em",
			Symbol = Icon_Rank,
			Priority = 5,
			grade = {
				Target = this,
				Left = "-20%",
				Right = "80%",
				Top = "-20%",
				Bottom = "80%",
				Symbol = Icon_Rank,
				Priority = 6
			}
		},
		heart =
		{
			Target = this,
			Player = NO_OWNER,
			ID = heart_id,
			Left = "0.4em",
			Right = ToEmString(size - 6),
			Top = "0.4em",
			Bottom = "100%-0.4em",
			Symbol = CrewHealIcon().Symbol,
			GraphicsName = CrewHealIcon().GraphicsName,
			Priority = 7
		}
	};
}

// A bar on a card. The value is shown in the line of the name.
private func CrewCardBar(int bar_id, int left, int top, int color)
{
	return
	{
		Target = this,
		Player = NO_OWNER,
		Style = GUI_NoCrop | GUI_GlassInset | GUI_GlassRound | GUI_IgnoreMouse,
		BackgroundColor = GUI_Glass_Track,
		ID = bar_id,
		Left = ToEmString(left),
		Right = "100%-0.5em",
		Top = ToEmString(top),
		Bottom = ToEmString(top + GUI_Controller_CrewBar_BarSize),
		Priority = 7,
		fill =
		{
			Target = this,
			Style = GUI_GlassInset | GUI_GlassRound,
			BackgroundColor = color,
			Priority = 1
		},
		text =
		{
			Target = this,
			Style = GUI_NoCrop | GUI_TextRight,
			Top = ToEmString(3 - top),
			Bottom = "0em",
			Text = "",
			Priority = 2
		}
	};
}

func AddCrewBars()
{
	// Health bar
	crew_health_bar = AddCrewBar(RGB(255, 90, 80));
	// Magic bar
	crew_magic_bar = AddCrewBar(RGB(150, 120, 255));
	// Breath bar
	crew_breath_bar = AddCrewBar(RGB(80, 200, 255));
}

func CrewRecruitmentIcon()
{
	return Icon_Arrow;
}

func CrewDeathIcon()
{
	return Icon_Skull;
}

func CrewHealIcon()
{
	return { Symbol = Icon_Heart, GraphicsName = "" };
}

func CrewFireDamageIcon()
{
	return { Symbol = Icon_Heart, GraphicsName = "OnFire" };
}

func CrewDamageIcon()
{
	return { Symbol = Icon_Heart, GraphicsName = "Broken" };
}

func CrewBreathIcon()
{
	return Icon_Bubbles;
}

/* Creation / Destruction */

private func Construction()
{
	crew_bars = [];
	crew_warnings = [];

	crew_gui_menu = AssembleCrewBar();

	crew_gui_id = GuiOpen(crew_gui_menu);

	AddCrewBars();

	return _inherited(...);
}

private func Destruction()
{
	GuiClose(crew_gui_id);
	crew_gui_id = nil;
	crew_bars = [];
	if (crew_plus_id)
	{
		GuiClose(crew_plus_id);
		crew_plus_id = nil;
	}
	CloseCrewInfo();

	_inherited(...);
}

/* Callbacks */

public func OnCrewRecruitment(object clonk, int plr)
{
	UpdateCrewDisplay();
	IssueWarning(clonk, Icon_Arrow, "Right");

	return _inherited(clonk, plr, ...);
}

public func OnCrewDeRecruitment(object clonk, int plr)
{
	UpdateCrewDisplay();

	return _inherited(clonk, plr, ...);
}

public func OnCrewDeath(object clonk, int killer)
{
	UpdateCrewDisplay();

	var next_index = GetNextCrewIndex(GetCursorIndex());
	if (GetCursor(GetOwner()) != clonk && GetCrew(GetOwner(), next_index) != clonk)
		IssueWarning(this, CrewDeathIcon(), "", clonk->GetName()); // this for target because Clonk might get deleted

	return _inherited(clonk, killer, ...);
}

public func OnCrewDestruction(object clonk)
{
	UpdateCrewDisplay();

	return _inherited(clonk, ...);
}

public func OnCrewDisabled(object clonk)
{
	UpdateCrewDisplay();

	return _inherited(clonk, ...);
}

public func OnCrewEnabled(object clonk)
{
	UpdateCrewDisplay();

	return _inherited(clonk, ...);
}

public func OnCrewSelection(object clonk, bool unselect)
{
	UpdateCrewDisplay();

	return _inherited(clonk, unselect, ...);
}

public func OnCrewNameChange(object clonk)
{
	UpdateCrewDisplay();

	return _inherited(clonk, ...);
}

public func OnCrewRankChange(object clonk)
{
	UpdateCrewDisplay();

	return _inherited(clonk, ...);
}

public func OnCrewHealthChange(object clonk, int change, int cause, int caused_by)
{
	var health_phys = clonk->~GetMaxEnergy();
	if (health_phys && change != 0) // no false positives where change is zero
	{
		var health_val = clonk->GetEnergy();
		if (GetCursor(GetOwner()) == clonk)
		{
			// Show current health
			SetCrewBarValue(crew_health_bar, 1000 * health_val / health_phys, clonk->GetEnergy());
			// Show heart / broken heart
			var graphics = "";
			if (change < 0)
				graphics = "Broken";
			if (clonk->OnFire())
				graphics = "OnFire";
			Heartbeat(graphics, crew_cursor_id + 1);
		}
		else
		{
			// Clonk is next in line, show health changes
			var next_index = GetNextCrewIndex(GetCursorIndex());
			if (GetCrew(GetOwner(), next_index) == clonk)
			{
				SetNextHealthValue(1000 * health_val / health_phys, clonk->GetEnergy());
				var graphics = "";
				if (change < 0)
					graphics = "Broken";
				if (clonk->OnFire())
					graphics = "OnFire";
				Heartbeat(graphics, crew_next_id + 1);
			}
			else // Show a warning
			{
				var graphics = CrewHealIcon();
				if (change < 0)
					graphics = CrewDamageIcon();
				if (clonk->OnFire())
					graphics = CrewFireDamageIcon();
				IssueWarning(clonk, graphics.Symbol, graphics.GraphicsName);
			}
		}
	}

	return _inherited(clonk, change, cause, caused_by, ...);
}

public func OnCrewBreathChange(object clonk, int change)
{
	var breath_phys = clonk->~GetMaxBreath();
	if (breath_phys)
	{
		var breath_val = clonk->GetBreath();
		if (GetCursor(GetOwner()) == clonk)
		{
			// Hide bar if full breath
			if (breath_val == breath_phys)
				HideCrewBar(crew_breath_bar);
			// Else show bar!
			else
			{
				ShowCrewBar(crew_breath_bar);
				SetCrewBarValue(crew_breath_bar, 1000 * breath_val / breath_phys);
			}
		}
		else
		{
			// Clonk is next in line, show breath changes
			var next_index = GetNextCrewIndex(GetCursorIndex());
			if (GetCrew(GetOwner(), next_index) == clonk)
			{
				SetNextBreathValue(1000 * breath_val / breath_phys);
			}
			else if (change < 0 && breath_val < breath_phys) // Show a warning if decreasing
			{
				IssueWarning(clonk, Icon_Bubbles, "");
			}
		}
	}

	return _inherited(clonk, change, ...);
}

public func OnCrewMagicChange(object clonk, int change)
{
	var magic_phys = clonk->~GetMaxMagicEnergy();
	if (magic_phys)
	{
		var magic_val = clonk->GetMagicEnergy();
		if (GetCursor(GetOwner()) == clonk) // Only displayed for cursor
		{
			// Hide bar if no magic
			if (magic_val == 0)
				HideCrewBar(crew_magic_bar);
			// Else show bar!
			else
			{
				ShowCrewBar(crew_magic_bar);
				SetCrewBarValue(crew_magic_bar, 1000 * magic_val / magic_phys);
			}
		}
	}

	return _inherited(clonk, change, ...);
}

/* Display */

// Update everything
private func UpdateCrewDisplay()
{
	var cursor = GetCursor(GetOwner());
	var cursor_index = GetCursorIndex();

	// No cursor: Don't display cursor information
	if (!cursor || !cursor->GetCrewEnabled())
	{
		if (crew_gui_menu.cursor.Player != NO_OWNER)
		{
			crew_gui_menu.cursor.Player = NO_OWNER;
			GuiUpdate(crew_gui_menu.cursor, crew_gui_id, 1, this);
		}
	}
	else
	{
		// Update cursor information
		var update =
		{
			Player = GetOwner(),
			portrait =
			{
				picture =
				{
					Symbol = cursor
				},
				name =
				{
					Text = cursor->GetName()
				},
				rank =
				{
					GraphicsName = Format("%d", cursor->~GetRank() % 24),
					grade =
					{
						GraphicsName = Format("Upgrade%d", cursor->~GetRank() / 24)
					}
				}
			}
		};
		GuiUpdate(update, crew_gui_id, crew_cursor_id, this);

		// Health
		var health_phys = cursor->~GetMaxEnergy();

		if (health_phys)
		{
			var health_val = cursor->GetEnergy();
			ShowCrewBar(crew_health_bar);
			SetCrewBarValue(crew_health_bar, 1000 * health_val / health_phys, cursor->GetEnergy());
		}
		else
			HideCrewBar(crew_health_bar);

		// Magic
		var magic_phys = cursor->~GetMaxMagicEnergy();
		var magic_val = cursor->~GetMagicEnergy();

		if (magic_phys && magic_val > 0)
		{
			ShowCrewBar(crew_magic_bar);
			SetCrewBarValue(crew_magic_bar, 1000 * magic_val / magic_phys);
		}
		else
			HideCrewBar(crew_magic_bar);

		// Breath
		var breath_phys = cursor->~GetMaxBreath();
		var breath_val = cursor->~GetBreath();

		if (breath_phys && breath_val < breath_phys)
		{
			ShowCrewBar(crew_breath_bar);
			SetCrewBarValue(crew_breath_bar, 1000 * breath_val / breath_phys);
		}
		else
			HideCrewBar(crew_breath_bar);
	}

	// Display next crew member
	var next_index = GetNextCrewIndex(cursor_index);
	if (next_index != cursor_index)
	{
		crew_gui_menu.next_clonk.Player = GetOwner();
		var next_clonk = GetCrew(GetOwner(), next_index);

		var health_visible = NO_OWNER;
		var health_phys = next_clonk->~GetMaxEnergy();
		var health_val = 0;
		if (health_phys)
		{
			health_visible = GetOwner();
			health_val = 1000 * next_clonk->GetEnergy() / health_phys;
		}

		var breath_visible = NO_OWNER;
		var breath_phys = next_clonk->~GetMaxBreath();
		var breath_val = 1000;
		if (breath_phys && breath_val < breath_phys)
		{
			breath_visible = GetOwner();
			breath_val = 1000 * next_clonk->GetBreath() / breath_phys;
		}

		var update =
		{
			Player = GetOwner(),
			portrait =
			{
				picture =
				{
					Symbol = next_clonk
				},
				name =
				{
					Text = next_clonk->GetName()
				},
				rank =
				{
					GraphicsName = Format("%d", next_clonk->~GetRank() % 24),
					grade =
					{
						GraphicsName = Format("Upgrade%d", next_clonk->~GetRank() / 24)
					}
				}
			},
			health =
			{
				Player = health_visible,
				fill =
				{
					Right = ToPercentString(health_val)
				},
				text =
				{
					Text = Format("%d", next_clonk->GetEnergy())
				}
			},
			breath =
			{
				Player = breath_visible,
				fill =
				{
					Right = ToPercentString(breath_val)
				}
			}
		};
		GuiUpdate(update, crew_gui_id, crew_next_id, this);
	}
	else
	{
		// Hide second clonk display
		if (crew_gui_menu.next_clonk.Player != NO_OWNER)
		{
			crew_gui_menu.next_clonk.Player = NO_OWNER;
			GuiUpdate(crew_gui_menu.next_clonk, crew_gui_id, crew_next_id, this);
		}
	}

	// More crew members? Show plus sign
	if (GetCrewCount(GetOwner()) > 2)
	{
		crew_plus_menu.count.Text = Format("+%d", GetCrewCount(GetOwner()) - 2);
		if (!crew_plus_id)
			crew_plus_id = GuiOpen(crew_plus_menu);
		else
			GuiUpdate(crew_plus_menu, crew_plus_id);
	}
	else if (crew_plus_id)
	{
		GuiClose(crew_plus_id);
		crew_plus_id = nil;
	}
}

// Touching the own card shows the Clonk again after the view was moved
public func OnCrewCursorClick()
{
	ResetCursorView(GetOwner());
}

// Touching the card of the next Clonk selects it
public func OnCrewNextClick()
{
	SelectClonk(GetNextCrewIndex(GetCursorIndex()));
}

/* Bars (health, breath, ...) */

// Adds a new bar to the portrait.
// The bar is not shown until ShowCrewBar() is called. Bars will appear in order of creation.
private func AddCrewBar(int foreground)
{
	if (!crew_gui_id) return;
	if (!foreground) return;

	var new_bar = 
	{
		ID = 100 + GetLength(crew_bars),
		shown = false
	};
	PushBack(crew_bars, new_bar);

	var crew_gui_bar_name = Format("bar%d", new_bar.ID);
	crew_gui_menu.cursor[crew_gui_bar_name] = CrewCardBar(new_bar.ID, GUI_Controller_CrewBar_CursorSize, GUI_Controller_CrewBar_BarTop, foreground);

	GuiUpdate(crew_gui_menu, crew_gui_id);
	
	// Prevent further calls to GuiUpdate on the main panel from overwriting values in the bars with their defaults
	crew_gui_menu.cursor[crew_gui_bar_name] = nil;
	
	UpdateCrewDisplay();

	return GetLength(crew_bars)-1;
}

// Shows the bar that was saved in crew_bars[bar]
private func ShowCrewBar(int bar)
{
	if (!crew_bars[bar]) return;
	if (crew_bars[bar].shown) return;
	if (GetOwner() == NO_OWNER) return;

	var top = GUI_Controller_CrewBar_BarTop;
	var i = 0;
	while (i < bar)
	{
		if (crew_bars[i] && crew_bars[i].shown)
			top += GUI_Controller_CrewBar_BarSize + GUI_Controller_CrewBar_BarMargin;
		i++;
	}
	var bottom = ToEmString(top + GUI_Controller_CrewBar_BarSize);
	top = ToEmString(top);

	crew_bars[bar].shown = GuiUpdate({ Player = GetOwner(), Top = top, Bottom = bottom }, crew_gui_id, crew_bars[bar].ID, this);
}

// Sets the fill status of the bar. value is between 0 and 1000
// Shows text_val before the bar if given
private func SetCrewBarValue(int bar, int value, int text_val)
{
	if (!crew_bars[bar]) return;
	value = BoundBy(value, 0, 1000);
	var plr = GetOwner();
	var bar_text = "";
	if (text_val) bar_text = Format("%d", text_val);
	// Displaying the fill with Top = 100% creates an unwanted scrollbar
	//if (value == 0) plr = NO_OWNER;

	GuiUpdate({ fill = { Player = plr, Right = ToPercentString(value) }, text = { Text = bar_text } }, crew_gui_id, crew_bars[bar].ID, this);
}

// Hides the bar that was saved in crew_bars[bar]
private func HideCrewBar(int bar)
{
	if (!crew_bars[bar]) return;
	if (!crew_bars[bar].shown) return;

	GuiUpdate({ Player = NO_OWNER }, crew_gui_id, crew_bars[bar].ID, this);
	crew_bars[bar].shown = false;

	// Update position of all following bars
	for (var i = bar; i < GetLength(crew_bars); i++)
		if (crew_bars[i].shown)
		{
			crew_bars[i].shown = false;
			ShowCrewBar(i);
		}
}

/* Crew indices */

// Returns the crew index of the cursor
private func GetCursorIndex()
{
	var cursor = GetCursor(GetOwner());
	if (!cursor) return;
	var cursor_index;
	for (var i = 0; i < GetCrewCount(GetOwner()); i++)
		if (GetCrew(GetOwner(), i) == cursor)
		{
			cursor_index = i;
			break;
		}
	if (!GetCrew(GetOwner(), cursor_index)) return;
	return cursor_index;
}

// Returns the next valid crew member index
// Wraps around, ignores dead and disabled crew members
private func GetNextCrewIndex(int start)
{
	// Endless loop protection
	if (!GetCrew(GetOwner(), start)) return;
	if (!GetCrew(GetOwner(), start)->GetAlive()) return;
	if (!GetCrew(GetOwner(), start)->GetCrewEnabled()) return;

	var index = start;
	do {
		index++;
		var crew = GetCrew(GetOwner(), index);
		if (crew && crew->GetAlive() && crew->GetCrewEnabled())
			break;
		if (index >= GetCrewCount(GetOwner()))
			index = -1;
	} while (true);
	return index;
}

/* Next clonk display */

// Sets the fill status of the next clonk health bar. Value is between 0 and 1000
private func SetNextHealthValue(int value, int text_val)
{
	value = BoundBy(value, 0, 1000);

	GuiUpdate({ fill = { Right = ToPercentString(value) }, text = { Text = Format("%d", text_val) } }, crew_gui_id, crew_next_id + 2, this);
}

// Sets the fill status of the next clonk breath bar. Value is between 0 and 1000
// Hides the bar if value == 1000
private func SetNextBreathValue(int value)
{
	value = BoundBy(value, 0, 1000);

	var plr = GetOwner();
	if (value == 1000) plr = NO_OWNER;

	GuiUpdate({ Player = plr, fill = { Right = ToPercentString(value) } }, crew_gui_id, crew_next_id + 3, this);
}

/* Warning effects */

// Shows a heart overlay icon in the portrait on energy changes
// graphics may either be "" or "Broken", id is the gui id to change
private func Heartbeat(string graphics, int id)
{
	// Already triggered
	for (var i = 0; i < GetEffectCount("Heartbeat", this); i++)
		if (GetEffect("Heartbeat", this, i).id == id)
			return;

	var update =
	{
		Player = GetOwner(),
		GraphicsName = graphics
	};

	GuiUpdate(update, crew_gui_id, id, this);
	// Remove heart after ~1 second
	var effect = AddEffect("Heartbeat", this, 1, 35, this);
	effect.id = id;
}

private func FxHeartbeatStop(object o, proplist effect)
{
	GuiUpdate({ Player = NO_OWNER }, crew_gui_id, effect.id, this);
}

// Shows various warnings regarding crew members not displayed (not cursor, not next cursor)
private func IssueWarning(object clonk, id icon, string graphics, string name)
{
	var next_warning_id = GetNextWarningID();
	var effect = AddEffect("IntHUDWarning", clonk, 2, 70, this, nil, icon, graphics, next_warning_id);
	// Make sure the exact same warning isn't already showing (effect gets rejected)
	if (!effect) return;
	if (!name) name = clonk->GetName();

	var next_warning =
	{
		Target = this,
		ID = 500 + next_warning_id, // let's hope there won't ever be more than 500 warnings
		Top = ToEmString(0),
		Bottom = ToEmString(14),
		Style = GUI_Glass,
		BackgroundColor = GUI_Glass_Tint,
		symbol =
		{
			Symbol = icon,
			GraphicsName = graphics,
			Left = "0.3em", Right = "1.3em", Top = "0.2em", Bottom = "1.2em"
		},
		text =
		{
			Style = GUI_TextLeft | GUI_TextVCenter,
			Text = name,
			Left = "1.6em"
		}
	};

	// Save position of this warning
	crew_warnings[next_warning_id] = 0;
	// Show
	GuiUpdate({ _new_warning = next_warning }, crew_gui_id, crew_warning_id, this);

	// Lower all other crew warnings
	RepositionCrewWarnings(next_warning_id, 16);
}

private func RemoveWarning(int warning_id)
{
	if (!crew_warnings) return;
	if (crew_warnings[warning_id] == nil || crew_warnings[warning_id] == -1) return;

	GuiClose(crew_gui_id, 500 + warning_id, this);
	
	crew_warnings[warning_id] = -1;
}

// Returns the first index from crew_warnings with value -1 or GetLength(crew_warnings)
private func GetNextWarningID()
{
	var ret = GetLength(crew_warnings);

	for (var i = 0; i < GetLength(crew_warnings); i++)
		if (crew_warnings[i] == -1)
		{
			ret = i;
			break;
		}
	return ret;
}

// Adjusts the Top value of all crew warnings except for except_index by change
private func RepositionCrewWarnings(int except_index, int change)
{
	for (var i = 0; i < GetLength(crew_warnings); i++)
	{
		if (except_index == i)
			continue;
		crew_warnings[i] += change;
		GuiUpdate({ Top = ToEmString(crew_warnings[i]), Bottom = ToEmString(crew_warnings[i] + 14) }, crew_gui_id, 500 + i, this);
	}
}

private func FxIntHUDWarningStart(object clonk, proplist effect, int temp, id icon, string graphic, int gui_id)
{
	if (temp) return;

	effect.icon = icon;
	effect.graphic = graphic;
	effect.id = gui_id;
}

// Reject effects with same parameters
private func FxIntHUDWarningEffect(string effect_name, object target, proplist effect, var1, var2)
{
	if (effect_name != "IntHUDWarning") return;

	// Check if all parameters are the same
	if (effect.icon == var1)
		if (effect.graphic == var2)
			// Reject
			return -1;
}

private func FxIntHUDWarningStop(object clonk, proplist effect, int reason, bool temp)
{
	if (temp) return;

	RemoveWarning(effect.id);
}

/* Crew info menu */

private func OpenCrewInfo()
{
	if (crew_info_id) return CloseCrewInfo();

	crew_info_id = GuiOpen(crew_info_menu);

	var y = 0;
	for (var i = 0; i < GetCrewCount(GetOwner()); i++)
	{
		var crew = GetCrew(GetOwner(), i);
		if (!crew) continue;
		var portrait = crew->~GetPortrait();
		var portraitgraphics = "";
		if (portrait)
		{
			portraitgraphics = portrait.Name;
			portrait = portrait.Source;
		}
		else
			portrait = crew;

		var new_sub =
		{
			Target = this,
			Left = "0.3em",
			Right = "100%-0.3em",
			Top = ToEmString(y + 3),
			Bottom = ToEmString(y + 30),
			Priority = 12,
			Style = GUI_GlassInset,
			BackgroundColor = GUI_Glass_Slot,
			OnClick = GuiAction_Call(this, "SelectClonk", i),
			portrait =
			{
				Symbol = portrait,
				GraphicsName = portraitgraphics,
				Left = "0.2em",
				Right = "2.5em",
				Top = "0.2em",
				Bottom = "100%-0.2em",
				Priority = 13
			},
			name =
			{
				Style = GUI_TextLeft | GUI_TextVCenter,
				Text = crew->GetName(),
				Left = "3em",
				Right = "100%-3.4em",
				Priority = 13
			},
			heart =
			{
				Symbol = CrewHealIcon().Symbol,
				GraphicsName = CrewHealIcon().GraphicsName,
				Left = "100%-3.2em",
				Right = "100%-2.2em",
				Top = "50%-0.5em",
				Bottom = "50%+0.5em",
				Priority = 13
			},
			health =
			{
				Style = GUI_TextRight | GUI_TextVCenter,
				Text = Format("%d", crew->GetEnergy()),
				Right = "100%-0.4em",
				Priority = 13
			}
		};
		GuiUpdate({ _crew = new_sub }, crew_info_id);

		y += 30;
	}

	return true;
}

private func SelectClonk(int index)
{
	var clonk = GetCrew(GetOwner(), index);
	// Change allowed?
	if (clonk && clonk->GetCrewEnabled())
		SetCursor(GetOwner(), clonk);

	CloseCrewInfo();
}

private func CloseCrewInfo()
{
	if (!crew_info_id) return;

	GuiClose(crew_info_id);
	crew_info_id = nil;

	return true;
}