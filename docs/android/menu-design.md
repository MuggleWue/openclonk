# Android menu design integration

The authoritative rules for all OpenClonk menus are in the shared [menu design guidelines](../menu-design.md). They cover desktop engine menus, Android, future iOS/iPadOS and SailfishOS ports, ingame menus, accessibility and the Apple Liquid Glass research sources.

## Android implementation

- `TouchTheme.kt` and the shared C++ `MenuDesign` palette use identical ARGB tokens. Native screens use gradients, rounded outlines, elevation and ripple/pressed feedback; engine dialogs use the corresponding C++ drawing primitives.
- The native start screen and the engine screens opened with `--android-native-menu` follow the same Regular/Strong surface rules. The persistent game HUD is not converted into a glass content layer; transient tutorial controls and tooltips may use glass because they are interactive.
- Native screens and engine dialogs keep landscape layouts, original OpenClonk artwork, large touch targets of at least 48 dp (52 dp preferred), and English/German strings.
- Menu transitions use 200–350 ms and pressed feedback 80–120 ms. `TouchTheme.motionDuration` maps the system animator duration scale to these animations; zero disables nonessential motion.
- Custom dialog content, including release notes, uses the same panel, text and button tokens. Release notes use the Strong surface and a scrollable message area for small screens. Platform system components should be preferred when they already provide a native material effect.
- The vector launcher icon retains the shared dark-blue surface and light-blue accent. It is not a reason to add more accent colors to individual menus.

The previous Android-only restriction is removed: desktop and ingame engine menus use the shared design too. See `src/gui/C4Gui.cpp`, `src/gui/C4Menu.cpp` and `docs/menu-design.md` for the cross-platform implementation and the exact Regular/Clear, contrast, layout and motion rules.
