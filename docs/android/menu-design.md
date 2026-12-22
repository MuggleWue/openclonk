# Android menu design integration

The authoritative rules for all OpenClonk menus are in the shared [menu design guidelines](../menu-design.md). They cover desktop engine menus, Android, future iOS/iPadOS and SailfishOS ports, ingame menus, accessibility and the Apple Liquid Glass research sources.

## Android implementation

- `TouchTheme.kt` and the shared C++ `MenuDesign` palette use identical ARGB tokens. Native screens use gradients, rounded outlines, elevation and ripple/pressed feedback; engine dialogs use the corresponding C++ drawing primitives.
- The native start screen and the engine screens opened with `--android-native-menu` follow the same Regular/Strong surface rules. The persistent game HUD is not converted into a glass content layer; transient tutorial controls and tooltips may use glass because they are interactive.
- Native screens use the bundled Inter Regular/Bold fonts and engine dialogs use Inter Regular with synthetic bold weighting. Original OpenClonk artwork, large touch targets of at least 48 dp (52 dp preferred), and English/German strings are retained. `tools/android/pack_game_data.py` copies the unmodified font files into generated Android assets; `TouchTheme.uiTypeface` loads them with a system-font fallback.
- Menu transitions use 200–350 ms and pressed feedback 80–120 ms. `TouchTheme.motionDuration` maps the system animator duration scale to these animations; zero disables nonessential motion.
- Custom dialog content, including release notes, uses the same panel, text and button tokens. Release notes use the Strong surface and a scrollable message area for small screens. Platform system components should be preferred when they already provide a native material effect.
- The vector launcher icon retains the shared dark-blue surface and light-blue accent. It is not a reason to add more accent colors to individual menus.

## Compact layouts and orientation

- `StartActivity` adapts to portrait and landscape, applies system-window insets to its padding and card width, and places the primary action above two-column portrait or up to four-column landscape action rows. A `ScrollView` keeps the actions reachable at short heights.
- Phone-sized engine screens use density-independent UI scaling. Compact scenario, player, network and mod dialogs keep lists and details side by side in landscape, stack them in portrait, and wrap action grids only when their measured contents do not fit.
- Compact settings pages and credits scroll. Dialog focus handling scrolls focused controls into view, and narrow forms place long labels above their fields.
- `MainActivity` intentionally remains landscape for now. Engine startup dialogs do not yet reconstruct themselves with preserved scenario, player, settings or network state after rotation; removing the manifest lock without that reconstruction would leave stale bounds and lose context.

## Crash logging

`CrashLog.kt` complements the existing native POSIX/Windows crash handlers rather than replacing them. Android uncaught exceptions are appended with timestamp, thread and stack trace to the same active persistent log shown in Settings > Log. The previous system handler is always chained, writes are serialized, and the existing reload/export actions are unchanged.

The previous Android-only restriction is removed: desktop and ingame engine menus use the shared design too. See `src/gui/C4Gui.cpp`, `src/gui/C4Menu.cpp` and `docs/menu-design.md` for the cross-platform implementation and the exact Regular/Clear, contrast, layout and motion rules.
