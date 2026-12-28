# Menu design guidelines

## Scope

These rules apply to every OpenClonk menu: startup and main menus, scenario and network selection, player and mod management, settings, about and legal screens, message and input dialogs, drop-down and context menus, player/object menus in game, tooltips and release notes. They apply to the shared engine and to the apps for Android, iOS/iPadOS and SailfishOS.

The game HUD follows the same rules: inventory, crew, goals, wealth, clock, messages and progress bars are small glass surfaces over the game. The game graphics themselves (landscape, objects, effects, scenario artwork) are content and are never restyled. Native platform shells must use these same tokens and rules.

The shared C++ renderer (`src/graphics/C4Glass.cpp`) blurs and refracts a copy of what is behind a surface and adds a tint, a light-catching rim and a shadow. **Graphics > Glass effects** turns the blur off; surfaces then use a stronger tint. Glass is never drawn on glass: controls that lie on a glass surface use an inset (`DrawInset`, `GUI_GlassInset`).

## Structure of the menus

- All menus are made for landscape. A **navigation rail** at the left (`C4StartupRail`) leads to Home, Play, Network, Players, Mods, Settings and About from everywhere; the screen in use is marked. Screens lay out their contents in the client area right of it.
- **Home** shows what most players come for as large cards next to each other (play, free play, learn, network), the selected players at the top right and the less important actions as small chips at the bottom.
- **Free play** (`C4StartupSandboxDlg`) is the screen of the sandbox. The menus call it "Free Play" and mention the sandbox in the description; the scenario itself is still named Sandbox. It shows every option of the scenario as a row: name and meaning of the current choice at the left, all choices next to each other at the right. Never hide the choices in a drop-down there. New options in `ParameterDefs.txt` of the scenario appear by themselves; give each option a short name and a `Description`. The sandbox is left out of the Tutorials folder in both lists of games; the list for network games offers it as Free Play at the top, with the symbol of the home screen, next to the folders.
- **Settings** list their categories at the left, including **Log**, which also shows the log of network games. On touch devices, **Controls** describes the gestures instead of the key assignments, mirrors them and shows or hides the jump button, and resolution and window mode are left out, as the game always fills the screen. **Versions** marks the installed version; the notes of each version fold out.
- **In the game**, the menu button at the top right opens the player menu below it. Long menus use several columns before they scroll. On touch devices, it also contains what is on the keyboard otherwise: scoreboard, chat, connections and pause. Leave out what a device with touch control does not need: mice, a second player on the same device, technical displays such as the frame rate, and a second way to do the same (the host removes others only under Network). A touch anywhere continues a paused game. Log lines are off by default (`ShowLog`); wrap a `C4LogOnScreen` around messages that answer the player and must always be seen.
- The **jump button** (`C4TouchGestures`) is a round glass surface of 68 dp in the lower corner of the action side, lit up in Selection while it is pressed. Keep that corner free of other HUD elements.
- The **help** (`C4HelpDlg`) opens from a chip on the home screen and from the player menu. Categories, entries and details stand side by side, on phones with nearly the whole screen. Everything an entry refers to is a button with a picture that leads to that entry. A local game is paused while the help is open. Its section "Gestures" plays recorded scenes of the game; the fingers, the stick and the captions are drawn on top by the engine, so they are sharp on every screen, translated, and mirrored for left-handed players.
- On compact screens, the few options of a screen (record, search on the internet, filters) sit in the title row, and the list below uses the full height. The search bar of the scenario selection is between Back and Open.
- The **lobby** has no rail. Chat is on the left; tabs with names (teams, players, files, options, scenario) are above the list on the right.

## Apple principles adopted here

The following rules are derived from Apple's Human Interface Guidelines and the WWDC25 Liquid Glass sessions linked at the end of this document:

- **Separate function from content.** Menus and navigation form a distinct functional layer floating above the game artwork. Let the artwork remain visible edge-to-edge instead of covering it with an opaque page.
- **Use glass sparingly.** Apply the effect to navigation, menus, dialogs and important controls, not indiscriminately to every content card, label or background. Too many nested glass effects destroy hierarchy and distract from the game.
- **Choose Regular or Clear deliberately.** Regular glass adjusts luminance and blurs the background for legibility; use it for text-heavy menus, lists, alerts, sidebars and popovers. Clear glass is only for small elements over visually rich media, with bold foreground content and, when needed, a localized dimming layer. Do not mix the variants without a clear functional reason.
- **Preserve optical depth.** Use rounded, concentric shapes, a fine light-catching edge, restrained tint and a soft shadow. Specular highlights and edge definition may suggest lensing, but must not reduce contrast or make controls look like opaque plastic.
- **Keep content legible.** Text and symbols need sufficient contrast over changing artwork. Use stronger Regular surfaces for reading and dense forms. Test light and dark artwork, increased contrast and reduced transparency. Color is a semantic accent, not decoration for every element.
- **Adapt the layout.** Support different display sizes, orientations and safe areas. Align related controls, group them with spacing and use progressive disclosure for large option sets. Touch targets are at least 48 dp, preferably 52 dp or more.
- **Make interaction fluid but immediate.** Use short, coherent transitions and pressed feedback without delaying input. Respect reduced-motion settings. Native ports should also honor reduced-transparency and increased-contrast settings; use the stronger surface and disable nonessential motion when requested.

## Color tokens

Colors are written as `#AARRGGBB` for Android and `0xAARRGGBB` in C++. The Kotlin and C++ implementations use the same values.

| Role | Color | Usage |
| --- | --- | --- |
| Panel | `#5C141C28` | Regular translucent menu surface |
| Strong panel | `#7A121924` | Lists, readers, dialogs and other text-heavy content |
| Button | `#2EFFFFFF` | Buttons, as inset on glass |
| Subtle button | `#1AFFFFFF` | Secondary navigation and input fields |
| Stroke | `#99FFFFFF` | Rim light of surfaces |
| Selection | `#66589DFF` | Background of the active or pressed element |
| Accent | `#FF8AB4FF` | Selection, focus, links and active controls |
| Primary text | `#FFF4F7FB` | Titles, labels and values |
| Secondary text | `#FFB8C4D4` | Descriptions and disabled content |
| Specular | `#66FFFFFF` | Restrained top-edge highlight |
| Soft specular | `#2FFFFFFF` | Inner light edge and separators |
| Shadow | `#38070B12` | Soft depth below floating surfaces |
| Background shade | `#33070B12` to `#66070B12` | Light full-screen shading; never an opaque cover |

Do not introduce additional accent hues for individual screens. Errors, warnings and player colors retain their semantic meaning. When reduced transparency or increased contrast is requested, prefer Strong panel and opaque-enough foreground contrast over decorative transparency.

## Shape, spacing and typography

- Panels use a 24 dp corner radius on native touch screens and 16–24 dp inner padding. Engine controls use approximately 8–16 GUI units, scaled with the existing UI zoom.
- Buttons and form fields use 16 dp native corner radius and 8–12 GUI units in the engine. Nested radii decrease concentrically instead of using unrelated curves.
- Use a 1 dp or 1 GUI-unit border. Focus and selection use Accent; ordinary borders use Stroke. Add only a restrained top/inner specular line and a soft bottom shadow.
- Keep 8 dp between related controls and 16–24 dp between independent groups. Lists use Strong panel, rounded selection markers and subtle separators.
- Native screen titles are 24–28 sp bold, section titles 18–22 sp bold, body text and buttons 16–18 sp, and descriptions 14–16 sp in Secondary text. Use the bundled **Inter 4.0 Regular/Bold** family for native screens and as the default engine UI font for new configurations. Inter's open apertures, distinct glyphs and sturdy strokes keep small labels readable; do not substitute light or condensed weights for compact layouts. Endeavour, existing user font choices and scenario-specific fonts remain available. Legacy dark text is mapped to the light palette only inside menu contexts.

Inter is distributed under the SIL Open Font License 1.1. The unmodified font files and `Inter-LICENSE.txt` are bundled in `planet/Graphics.ocg`; the license is also included in the engine's legal notices. The engine uses Inter Regular with its existing synthetic bold weighting.

## Compact phone layouts

- When the shortest screen side is below 720 dp, and on touch devices of any size, automatic engine UI scaling uses the display pixel density so GUI units remain density-independent. Editor scaling, explicit user scaling and the separate HUD scale remain unchanged.
- The shared compact mode is determined from full-screen bounds, never from an individual button or panel rectangle. Phone layouts use at least 52 GUI units for primary touch targets and 48 for form fields; compact tabs and icon actions are at least 48.
- Lists and details are side by side. Action bars use a single row whenever the measured labels and icons fit and wrap otherwise instead of being compressed below the touch-target minimum.
- Settings and credits use scrollable content on compact screens. Keyboard, gamepad and touch focus must remain visible; focused controls are scrolled into view. Long form labels move above their controls on narrow pages.
- Hotkey letters and key names are not shown on touch screens.

## Screen sizes, notches and foldable devices

- Every screen must work from 640x340 to large tablets, in any shape between a phone in landscape and an upright split-screen window. On touch devices, one GUI unit is one density-independent point on phones and tablets alike; if fewer than 640x340 units (menus) or 760x360 units (HUD) fit, everything is scaled down instead of overlapping (`C4Application::UpdateUIScale`).
- **Safe area:** notches, camera holes, rounded corners and system bars are left out by `C4GUI::Screen::GetSafeInsets` (GUI units) and `C4Application::GetSafeInsets` (pixels). Backgrounds reach the edge of the screen; texts and controls never do. Use `GetSafeRect` instead of the screen size to place something, and never place anything at the bare edge. Full-screen dialogs, dialogs, context menus, ingame menus and the windows of `GUI` scripts already do this, so scripts keep using percentages and `em`.
- **The size can change at any time**, by folding, unfolding, turning or resizing a window. Startup screens and the lobby are created again (`C4Startup::RebuildDialog`, `C4Network2::RebuildLobby`); return what has to be kept from `GetSubscreen` or take it over in `TakeState`. Other dialogs are moved back onto the screen; those that can change their size override `AdaptsToScreenSize` and `OnScreenSizeChanged`. The game goes on without a pause, and held touches are released.
- **Title row:** buttons next to the title show their caption only if it fits beside the symbol, and never below it.
- **Test** with `OPENCLONK_TOUCH=1` and `tools/oc_ctl.py resize 2034x1398 --scale 3 --safe-area 0,0,84,34`, which changes the running game like folding does. Look at German texts at these sizes:

| Device | Pixels | Scale | Safe area (left, top, right, bottom) |
| --- | --- | --- | --- |
| iPhone SE | 1334x750 | 2 | 0,0,0,0 |
| iPhone 18 Pro | 2622x1206 | 3 | 62,0,62,21 |
| iPhone 18 Pro Max | 2868x1320 | 3 | 62,0,62,20 |
| iPhone Duo, closed | 2034x1398 | 3 | 84,0,0,34 |
| iPhone Duo, open | 2853x2007 | 3 | 0,0,84,20 |
| iPad mini | 2316x1512 | 2 | 0,0,0,20 |
| iPad Pro 13" | 2752x2064 | 2 | 0,24,0,20 |
| iPad, half of the screen | 1376x2064 | 2 | 0,24,0,20 |
| Foldable, open | 2184x1968 | 2.6 | 0,0,0,0 |
| Foldable, closed | 2376x1080 | 2.6 | 40,0,0,0 |
| Outer display of a flip phone | 1048x948 | 2.3 | 0,0,0,0 |

The safe areas of the iPhone 18 Pro Max, the closed iPhone Duo and the iPad mini are measured in the simulator, the others are estimates. The side of a camera depends on how the device is turned. The engine writes the values of the current device into the log ("Display: ...").

## Component rules

- **Main and startup menus:** keep the OpenClonk background and logo. Navigation belongs to the rail; dialogs do not add their own row of navigation buttons.
- **Scenario, network, player, mods and settings:** use Regular/Strong surfaces for lists and forms, clear selected rows, readable descriptions and large open/join/save actions. No parchment pages or high-contrast white pages inside the menu layer.
- **Symbols:** menus use the line symbols of `StartupSymbol` (`src/gui/C4StartupRail.cpp`) instead of painted icons. Icons and icon buttons with a standard icon that has a symbol show it automatically inside menus; `StartupSymbol::AsIcon` gives any other symbol. An option that is switched on has the Selection background; one that is switched off is dimmed and crossed out, so the state does not depend on color alone.
- **One set of symbols everywhere:** the icon sheets in `planet/Graphics.ocg` and the symbols of the HUD, goals, rules, scoreboard and object menus have the same line style. `tools/icon/render_symbols.py` draws all of them; change the script and run it, never edit the PNGs. Lines are Primary text with a soft shadow, as symbols also stand directly on the game. Color only carries a meaning: Accent for selected or switched on, green for allowed, buy and in, red for forbidden, sell and out, gold for money, stars and marks. A small sign at the lower right changes the meaning of a symbol (check, cross, plus, question mark, clock).
- **What is not a symbol:** pictures that show something of the game world (items, structures, vehicles, animals, plants, minerals, liquids, portraits of persons) stay as they are, also in menus. A symbol must not look like an object that can be picked up.
- **Parchment is no longer used** for goals and rules. New goals and rules get a line symbol on a transparent background.
- **Scenario lists:** every entry has a tile. Folders, books, saved games and numbers are symbols in Accent; the artwork of a scenario is shown unchanged on the tile.
- **Title pictures** of scenario folders and scenarios are 4:3 and at least 1024x768 pixels, as they take up to 1000 pixels on tablets. Those of the folders and tutorials have a transparent background and come from `tools/titles/render_titles.py`.
- **Mods:** a picture stands for a scenario, a cube for objects, a box for any other mod; the same symbols name the tags in the details. If the facts and tags do not fit below the description, as on phones, they follow it in the same scrolling text. On phones in landscape, the buttons for the selected mod are in the bar at the bottom.
- **Network games:** the list has two groups, first games in the same Wi-Fi, then games on the internet. An entry with the state of the search heads each group. A game with another version is grayed out and says which version is needed.
- **Strangers in network games:** blocking and reporting are always within reach where names of others are shown: in the menu of a player in the lobby, next to each player under Network in the game, and as a button below the list of games. The symbols are a crossed circle (block) and a warning triangle (report). Show names, titles and messages of others only after `C4WordFilter::Censor`.
- **Network state:** a turning globe with a light running around it means searching or connecting, a globe with a small cross means no connection.
- **Text input on touch devices:** no text field has the focus when a screen opens. The on-screen keyboard opens only when a field is tapped, and the field must stay visible above it (`C4AbstractApp::UpdateTextInput`). When the player closes the keyboard, the field loses the focus. If the system does not report that, another tap on the field still opens the keyboard (`C4AbstractApp::RequestTextInput`).
- **Lists:** one tap selects an entry, a double tap or double click does the same as the main button (`ListBox::SetSelectionDblClickFn`). A double tap counts only if both taps hit the same entry (`Screen::GetDoubleTapTarget`), so a list that has just opened is not operated by accident. Buttons and check boxes in an entry take every tap as a single one.
- **Player properties:** name, color, Clonk style and picture above OK and Cancel, small enough for a phone in landscape. The choice of a control set is only offered without touch control.
- **Saved games** (`C4SaveGameDlg`, `C4SavedGames`): saving from the player menu opens a window with a picture of the game without its menus, the scenario, date, time and playing time. The number of saved games is not limited. The list of games offers them at the top as "Load saved game", for local and network games, and only if there are any. The newest comes first, each with its picture, date and time and a bin to delete it after a question.
- **Player picture** (`C4StartupPortraitDlg`): the system's own photo picker or file dialog opens (`C4ImagePicker`), never a list of the game's folders. The picture is then moved, enlarged and rotated behind a square frame, with a finger, two fingers, the mouse, the wheel or the buttons. What is in the frame is what is saved.
- **Buttons always have a caption or a symbol.** Do not rely on a background picture for it, as glass surfaces replace those pictures. Arrow buttons show a chevron.
- **Context menus and drop-downs:** use a floating Strong panel, rounded selection and a visible focus state. Keep submenu arrows and icons legible.
- **Release notes:** `IDS_MSG_RELEASENOTES` holds all versions, the newest first, separated by `||`; the first line of each is its title. Write them in plain words for people without technical knowledge: what changes for the player, not how it was done.
- **Credits:** headings are bold in Accent, never red, which has too little contrast on glass. The mobile versions come first, with the person and the state of each system (`IDS_ABOUT_MOBILE*`); keep that state true when a system is added.
- **Lists and scrolling:** keep row separators subtle and use a thin rounded thumb without arrows for menu scrollbars.
- **Ingame player/object menus:** use the same panel, selection and text tokens as startup menus without changing menu commands, synchronization or multiplayer behavior.
- **Messages, input, progress and release notes:** use a Strong dialog surface, light text and glass buttons. Progress fills use Accent with a transparent track.
- **Loading screen:** a single Strong glass surface at the bottom center holds the scenario title, one line with the current step in plain words, the percentage and the progress bar (`C4LoaderScreen`). Log messages are never shown there; they are in Settings > Log. The artwork of the scenario stays visible above it. The native loading screen on Android looks the same.
- **Script menus in the center of the screen** (without `GUI_Multiple`): touch devices enlarge them by half and give them all the space below the HUD, so menus need no sizes of their own for touch. A window with a frame `Decoration` is drawn as glass, a nested one as inset. Entries use `GUI_GlassInset` with `GUI_Glass_Slot`, and `GUI_Glass_Selected` for the entry under the finger. The scenario title and clock are hidden while such a menu is open. While such a menu is open on a touch device, the scenario pill, log messages and the player name are hidden. `GuiAddCloseButton` adds the round close button.
- **HUD:** use `GUI_Glass` for free-standing surfaces and `GUI_GlassInset` for slots and buttons on them. Whatever can be tapped is at least 3 em wide and uses `GUI_TouchOnly`, so it does not catch mouse clicks meant for the game. Show key names only if `HasTouchControl` is false. The number of glass surfaces on the screen should stay small.
- **Native dialogs:** style custom dialog content and window backgrounds with the same tokens. Prefer the platform's system Liquid Glass component when it already provides the effect.

## Motion and accessibility

Use 200–350 ms for menu transitions and 80–120 ms for pressed feedback. Motion must not postpone input or hide the current context. Where the renderer cannot modulate lensing, a short fade/slide is an acceptable fallback, not a reason to add long or elaborate animations.

Android uses the system animator duration scale; a value of zero disables the nonessential scale and fade animations. Native iOS/iPadOS and SailfishOS integrations must map their reduced-motion, reduced-transparency and contrast settings to the same behavior. Always verify keyboard, gamepad and touch focus, screen-reader labels and contrast with real artwork.

## Implementation map

- `src/gui/C4Gui.cpp`, `src/gui/C4Gui.h` and the other `src/gui/C4Gui*.cpp` files contain the shared palette, context detection and drawing primitives.
- `src/gui/C4Menu.cpp` applies the same treatment to the separate ingame menu renderer.
- `src/gui/C4ScriptGuiWindow.cpp` and `src/gui/C4ScriptGuiWindow.h` apply the shared surfaces and focus treatment to non-`GUI_Multiple` script menus. `GUI_Multiple` windows (the HUD) ask for glass explicitly with `GUI_Glass`. Script background colors and symbol graphics are preserved; menu frame decorations yield to the shared glass edge.
- `planet/Objects.ocd/HUD.ocd/ObjectInteractionMenu.ocd/OIM_NewStyle.ocd` is the look of the exchange menu, `planet/Objects.ocd/Libraries.ocd/Constructor.ocd` that of the construction menu.
- `src/gui/C4GameLobby.cpp` contains the lobby and its compact layout.
- `src/gui/C4StartupRail.cpp` contains the navigation rail, the cards and chips of the home screen and the line symbols.
- `src/gui/C4HelpDlg.cpp` shows the help, `src/gui/C4HelpContent.cpp` reads it from `planet/System.ocg/Help*.txt`. `src/gui/C4HelpSceneView.cpp` plays the scenes of the touch gestures, `src/gui/C4HelpScene.cpp` reads them from `planet/System.ocg/HelpScenes.txt`.
- `planet/Objects.ocd/HUD.ocd/` contains the HUD.
- `tools/icon/render_symbols.py` draws the icon sheets and all symbols of the game; `--check` lists pictures that differ from the script, `--preview file.png` writes an overview. Pictures that menus draw larger than their own size, such as ranks and awards, need a version with enough pixels for a list row on a phone (about 130).
- `docs/android/menu-design.md` records Android-specific integration notes. On iOS/iPadOS all menus are drawn by the engine; only the photo picker and the save dialog come from the system and bring its own Liquid Glass (see `docs/ios/README.md`). On SailfishOS, only the keyboard comes from the system (see `docs/sailfishos/README.md`).

## Research sources

- [Apple Human Interface Guidelines: Materials](https://developer.apple.com/design/human-interface-guidelines/materials) — functional layer, Regular and Clear variants, legibility and restrained use.
- [Apple Human Interface Guidelines: Color](https://developer.apple.com/design/human-interface-guidelines/color) — adaptive color, contrast and sparing tint.
- [Apple Human Interface Guidelines: Layout](https://developer.apple.com/design/human-interface-guidelines/layout) — content edge-to-edge, hierarchy, grouping and adaptive layout.
- [Apple: Adopting Liquid Glass](https://developer.apple.com/documentation/technologyoverviews/adopting-liquid-glass) — system components, custom backgrounds, accessibility and arbitrary window sizes.
- [WWDC25: Meet Liquid Glass](https://developer.apple.com/videos/play/wwdc2025/219/) — lensing, specular behavior, rounded floating forms, adaptivity and motion.
- [Inter font project](https://github.com/rsms/inter) and [SIL Open Font License 1.1](https://openfontlicense.org/) — bundled Regular/Bold font files, licensing and redistribution terms.
