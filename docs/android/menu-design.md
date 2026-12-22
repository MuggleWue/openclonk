# Android menu design guidelines

These rules apply to the native Android screens and to engine dialogs opened with `--android-native-menu`. The game HUD and desktop menus are not changed by this design.

## Principles

- Keep the original OpenClonk artwork visible behind every menu.
- Use one visual language for navigation, lists, forms, dialogs and feedback.
- Preserve the existing engine behavior; redesign presentation, not game logic.
- Use landscape layouts and touch targets of at least 48 dp, preferably 52 dp or more.
- Keep text readable over changing artwork with translucent surfaces and sufficient contrast.

## Color palette

Colors use Android ARGB notation. The same values are used by the native Kotlin theme and the C++ menu design.

| Role | Color | Usage |
| --- | --- | --- |
| Panel | `#66182330` | Standard translucent menu surface |
| Strong panel | `#80182330` | Lists, readers and content that needs more contrast |
| Button | `#4D263747` | Primary and secondary buttons |
| Subtle button | `#33202C3A` | Secondary navigation |
| Stroke | `#774F46E5` | Fine component borders |
| Accent | `#FF8AB4FF` | Selection, focus, links and active controls |
| Primary text | `#FFF4F7FB` | Titles, labels and values |
| Secondary text | `#FFB8C4D4` | Descriptions and disabled content |
| Background shade | `#33070B12` to `#66070B12` | Light full-screen shading; never an opaque cover |

Do not introduce additional accent hues for individual screens. Errors and warnings may retain their semantic colors.

## Shape and spacing

- Panels: 24 dp corner radius, 16–24 dp inner padding.
- Buttons and form fields: 16 dp corner radius for native screens; 8–12 GUI units for engine controls.
- Use a 1 dp or 1 GUI-unit border with the stroke color; use the accent color for focus and selection.
- Keep 8 dp between related controls and 16–24 dp between independent groups.
- Lists use strong translucent panels, rounded selection markers and subtle row separators.

## Typography

- Screen titles: 24–28 sp, bold.
- Section titles: 18–22 sp, bold.
- Body text and buttons: 16–18 sp.
- Descriptions: 14–16 sp in secondary text color.
- Engine fonts keep their existing family and scaling, but dark legacy text is replaced by the light palette on dark glass surfaces.

## Components

- **Navigation:** persistent main-menu/back action, large touch target, no unexpected return to the classic start menu.
- **Buttons:** translucent fill, fine border, pressed scaling or pressed fill, accent focus.
- **Scenario and network lists:** strong glass background, clear selection, readable title and description, large open/join actions.
- **Player, mods and settings:** the same panels and form fields as scenario selection; no parchment or high-contrast white pages in Android native-menu mode.
- **About:** readable translucent content columns with the same title and navigation treatment.
- **Tutorial:** one continuous real game scene with contextual instructions and large controls; no abstract card deck.

## Motion

Use short fade/slide transitions of 200–350 ms. Pressed feedback takes 80–120 ms. Motion must not delay input or hide the current context.

## App icon

The launcher icon uses the same dark blue surface and light blue accent as the menus, with a simplified Clonk face that remains recognizable at small sizes. It is delivered as a vector drawable so it scales without raster artifacts.
