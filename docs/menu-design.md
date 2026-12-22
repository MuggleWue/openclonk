# Menu design guidelines

## Scope

These rules apply to every OpenClonk menu: startup and main menus, scenario and network selection, player and mod management, settings, about and legal screens, message and input dialogs, drop-down and context menus, player/object menus in game, tooltips and release notes. They apply to the shared engine on desktop and to Android, iOS/iPadOS and SailfishOS ports.

The game HUD and scenario artwork are content, not menu chrome. Keep their existing presentation unless a control is itself transiently interactive. Native platform shells must use these same tokens and rules; a native shell may additionally use the system Liquid Glass material where the platform provides it.

The shared C++ renderer provides a Liquid Glass-inspired approximation with translucency, gradients, rounded floating shapes, specular edges and shadows. It does not claim to implement Apple's real-time refraction or lensing. Do not replace readable system materials with a custom approximation when a native port can use the real system effect.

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
| Panel | `#66182330` | Regular translucent menu surface |
| Strong panel | `#80182330` | Lists, readers, dialogs and other text-heavy content |
| Button | `#4D263747` | Primary and secondary buttons |
| Subtle button | `#33202C3A` | Secondary navigation and input fields |
| Stroke | `#774F46E5` | Fine component borders |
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

Inter is distributed under the SIL Open Font License 1.1. The unmodified font files and `Inter-LICENSE.txt` are bundled in `planet/Graphics.ocg`; the license is also included in the engine's legal notices. Android copies the same files into its generated menu assets. Native screens use Regular and Bold directly; the engine uses Inter Regular with its existing synthetic bold weighting.

## Compact phone layouts

- When the shortest screen side is below 720 dp, automatic engine UI scaling uses the display pixel density so GUI units remain density-independent. Editor scaling, explicit user scaling and the separate HUD scale remain unchanged.
- The shared compact mode is determined from full-screen bounds, never from an individual button or panel rectangle. Phone layouts use at least 52 GUI units for primary touch targets and 48 for form fields; compact tabs and icon actions are at least 48.
- Portrait layouts stack scenario/player lists and details and use two-column action grids. Landscape layouts keep lists and details side by side and use single-row action bars whenever the measured labels and icons fit. Actions wrap according to available width instead of being compressed below the touch-target minimum.
- Settings and credits use scrollable content on compact screens. Keyboard, gamepad and touch focus must remain visible; focused controls are scrolled into view. Long form labels move above their controls on narrow pages.
- Native shells apply safe-area insets and keep primary actions reachable through scrolling on short displays. Unlocking engine rotation additionally requires state-preserving dialog reconstruction after a resolution change; changing only the manifest orientation is not sufficient.

## Component rules

- **Main and startup menus:** preserve the original OpenClonk background and logo. Navigation buttons use the shared glass treatment even when legacy button artwork is present.
- **Scenario, network, player, mods and settings:** use Regular/Strong surfaces for lists and forms, clear selected rows, readable descriptions and large open/join/save actions. No parchment pages or high-contrast white pages inside the menu layer.
- **Context menus and drop-downs:** use a floating Strong panel, rounded selection and a visible focus state. Keep submenu arrows and icons legible.
- **Lists and scrolling:** keep row separators subtle and use a glass track, rounded thumb and clear arrow/pressed states for menu scrollbars. Do not restyle persistent HUD scrollbars as menu chrome.
- **Ingame player/object menus:** use the same panel, selection and text tokens as startup menus without changing menu commands, synchronization or multiplayer behavior.
- **Messages, input, progress and release notes:** use a Strong dialog surface, light text and glass buttons. Progress fills use Accent with a transparent track.
- **Tooltips and transient controls:** these may use glass over the HUD because they are temporarily interactive. Keep them small and do not turn the persistent HUD into a glass layer.
- **Native dialogs:** style custom dialog content and window backgrounds with the same tokens. Prefer the platform's system Liquid Glass component when it already provides the effect.

## Motion and accessibility

Use 200–350 ms for menu transitions and 80–120 ms for pressed feedback. Motion must not postpone input or hide the current context. Where the renderer cannot modulate lensing, a short fade/slide is an acceptable fallback, not a reason to add long or elaborate animations.

Android uses the system animator duration scale; a value of zero disables the nonessential scale and fade animations. Native iOS/iPadOS and SailfishOS integrations must map their reduced-motion, reduced-transparency and contrast settings to the same behavior. Always verify keyboard, gamepad and touch focus, screen-reader labels and contrast with real artwork.

## Implementation map

- `src/gui/C4Gui.cpp`, `src/gui/C4Gui.h` and the other `src/gui/C4Gui*.cpp` files contain the shared palette, context detection and drawing primitives.
- `src/gui/C4Menu.cpp` applies the same treatment to the separate ingame menu renderer.
- `src/gui/C4ScriptGuiWindow.cpp` and `src/gui/C4ScriptGuiWindow.h` apply the shared surfaces and focus treatment to non-`GUI_Multiple` script menus. `GUI_Multiple` windows remain HUD/content, while script background colors and symbol graphics are preserved; menu frame decorations yield to the shared glass edge.
- `android/app/src/main/java/org/openclonk/app/ui/TouchTheme.kt` contains the native Android tokens, gradients, elevation, touch feedback and motion handling.
- `docs/android/menu-design.md` records Android-specific integration notes. iOS/iPadOS and SailfishOS shells are not yet implemented; their future native layers must reuse this document and the shared engine implementation rather than creating a divergent menu style.

## Research sources

- [Apple Human Interface Guidelines: Materials](https://developer.apple.com/design/human-interface-guidelines/materials) — functional layer, Regular and Clear variants, legibility and restrained use.
- [Apple Human Interface Guidelines: Color](https://developer.apple.com/design/human-interface-guidelines/color) — adaptive color, contrast and sparing tint.
- [Apple Human Interface Guidelines: Layout](https://developer.apple.com/design/human-interface-guidelines/layout) — content edge-to-edge, hierarchy, grouping and adaptive layout.
- [Apple: Adopting Liquid Glass](https://developer.apple.com/documentation/technologyoverviews/adopting-liquid-glass) — system components, custom backgrounds, accessibility and arbitrary window sizes.
- [WWDC25: Meet Liquid Glass](https://developer.apple.com/videos/play/wwdc2025/219/) — lensing, specular behavior, rounded floating forms, adaptivity and motion.
- [Inter font project](https://github.com/rsms/inter) and [SIL Open Font License 1.1](https://openfontlicense.org/) — bundled Regular/Bold font files, licensing and redistribution terms.
