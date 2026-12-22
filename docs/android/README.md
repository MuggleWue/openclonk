# OpenClonk on Android

Status: **debug APK builds successfully and starts on an Android device**
(validated end-to-end with Android SDK + NDK r26: dependency cross-build,
engine compile and link for `arm64-v8a` and `x86_64`, APK packaging, and an
on-device launch). The native start screen and tutorial are usable. The
shared Liquid Glass-inspired design now covers engine menus and dialogs;
modernization of the persistent in-game HUD is still in progress.
This document describes the architecture, the validated build workflow, and
the remaining work.

## Architecture

The engine stays C++; there is no Kotlin rewrite of the game (at ~250k lines
of engine C++ plus ~150k lines of C4Script content that would be a
multi-year project). Instead:

- **Engine (C++)**: built as a shared library `libmain.so` via CMake and the
  Android NDK. SDL3 provides window, GL context, audio and input; SDLActivity
  loads the library and calls the engine's `main()`.
- **App shell (Kotlin)**: `MainActivity` (extends SDLActivity) extracts the
  packed game data from the APK assets and passes the app-private data
  directories to the engine via command line arguments.
- **Rendering**: the engine's existing GLES3 render path (introduced for the
  Web port, `OC_PLATFORM_WEB`) is reused; Android defines
  `OC_PLATFORM_ANDROID` and selects the same path in `src/graphics/C4GL.h`
  and `src/platform/C4WindowSDL.cpp`. Epoxy (desktop GL loader) is not used.
- **Touch input**: `src/platform/C4TouchGestures.cpp` translates raw SDL
  finger events into the mouse/keyboard events the engine already
  understands. Gameplay and GUI need no touch-specific code.

## Touch gesture mapping

Implemented in `C4TouchGestures` (thresholds in density-independent points):

| Gesture | Engine input |
| --- | --- |
| Single-finger tap | Left click |
| Double tap | Left double click |
| Long press (500 ms, resting finger) | Right click (button held while pressing, release on lift; moving afterwards right-drags) |
| Single-finger drag | Left-button drag (select, drag & drop, sliders) |
| Two-finger tap | Right click |
| Two-finger drag in gameplay | Pan the local player camera; the world follows the fingers |
| Two-finger vertical drag in a GUI | Mouse wheel (scroll lists, menus) |
| Pinch (factor 1.3 per step) | Zoom keys F5/F6 (viewport zoom in/out) |

SDL's synthetic touch→mouse events are disabled
(`SDL_HINT_TOUCH_MOUSE_EVENTS=0`) when touch handling is active, so input is
never handled twice. Extra fingers during an active drag are ignored until
all fingers lift, and cancellations release held buttons, so no input state
can get stuck.

On desktop builds touch handling can be forced for testing with
`OPENCLONK_TOUCH=1` (requires a touchscreen or an SDL setup that delivers
finger events).

## Data paths

Android has no `$HOME` and no writable `/tmp`. The Kotlin shell passes:

```
--user-data-path=<filesDir>/user/     (config, savegames, screenshots)
--system-data-path=<filesDir>/game/   (packed game data, extracted from assets)
```

The engine parses these in `C4Application::DoInit` into
`C4ConfigGeneral::CmdLineUserDataPath` / `CmdLineSystemDataPath`, which
`C4ConfigGeneral::DeterminePaths()` prefers over config file values. Temporary files go to
`<user-data-path>/tmp/`. Without these arguments the engine falls back to
relative `user/` and `game/` directories (useful for command line tests).

## Logging and release notes

The shared engine settings dialog contains **Log** and **News** actions. The
log viewer reads the active `OpenClonk.log`, including fatal errors and native
crash signals, and can reload it while the game is running. Log files are
opened in append mode so a restart does not erase the previous crash details.
The viewer limits only its displayed text to the latest 512 KiB; exports always
contain the complete file.

On Android, **Export log** opens the system `ACTION_CREATE_DOCUMENT` dialog.
The app copies the selected log to the user-chosen destination without requiring
storage permissions. Other platforms write `OpenClonk-export.log` to the user
data directory. The native Android start screen shows the release notes once
per app version; they remain available through **Settings > News**.

## Building in Android Studio (zero configuration)

1. **Open** the `android/` directory in Android Studio (standard Gradle
   project with wrapper). Android Studio generates `android/local.properties`
   with `sdk.dir` and installs the pinned NDK/CMake if missing.
2. **Press Run** (green play button) – or `cd android && ./gradlew assembleDebug`.

That is all. The first build takes roughly 30–60 minutes and automatically:

- cross-builds all native dependencies (zlib, libpng, libjpeg-turbo,
  freetype, harfbuzz, OpenSSL, curl, SDL3) for `arm64-v8a` and `x86_64`
  into `android/build/android-deps` (`checkOpenClonkConfig` triggers
  `tools/android/build_dependencies.sh`; validated with NDK r26,
  incremental via stamps),
- builds the host tools (`buildHostTools`) and packs the game data
  (`packGameData`),
- copies the dependency shared libraries and the SDL3 Java sources
  (`syncNativeLibs`/`syncSdlJava`),
- compiles the engine for both ABIs and packages the APK.

Subsequent builds are incremental and take only a few minutes.

**Prerequisites:** Android SDK (installed by Android Studio), a C++ host
toolchain with CMake (for the host tools), python3, and **bash** for the
dependency build. On Windows, run the first build from WSL2 or Git Bash, or
pre-build the dependencies manually (below). NDK and CMake are offered for
install by Android Studio on sync.

**Optional overrides** in `android/local.properties` (only needed for
non-standard locations; all default to the automatic locations above):

```properties
openclonkDepsPrefix=/path/to/prefix        # default: android/build/android-deps
openclonkSdl3Sources=/path/to/SDL3-3.2.16  # default: <deps-prefix>/.build/src/SDL3-3.2.16
openclonkNativeTools=/path/to/NativeToolsExport.cmake # default: build/host-tools
ndk.dir=/path/to/ndk                       # default: sdk.dir/ndk/26.1.10909125
```

The same keys work as `-P` Gradle properties.

**Troubleshooting** – if the dependency build fails with
`Compatibility with CMake < 3.5 has been removed from CMake`, your system
CMake is 4.x: the script passes `-DCMAKE_POLICY_VERSION_MINIMUM=3.5` for the
older dependency projects (libjpeg-turbo, freetype). Update to the latest
script version (`git pull`) and rerun; the build resumes where it stopped.

If the native configure fails with
`Could NOT find Freetype` (or another dependency), the dependency prefix is
missing or incomplete (e.g. an earlier dependency build was aborted). The
build detects incomplete prefixes via sentinel files and resumes the
dependency build automatically; to force a clean retry:

```sh
cd android
rm -rf app/.cxx build/android-deps   # stale CMake cache + partial dependencies
./gradlew assembleDebug              # rebuilds everything automatically
```

If you set `openclonkDepsPrefix` to a custom location, remove that line (or
delete the custom prefix as well) so the automatic default is used again.

To pre-build the dependencies manually instead of letting the build do it:

```sh
export ANDROID_NDK_ROOT=/path/to/android-ndk
export OC_ANDROID_PREFIX=/path/to/prefix
tools/android/build_dependencies.sh
```

## Native touch start screen

The app opens a native `StartActivity` in the current orientation with the
original `Loader1.jpg` menu background and `StartupLogo.png`, large touch
targets, translucent panels, ripple feedback and fade/slide transitions. The
primary action uses the full card width; secondary actions use two columns in
portrait and up to four in landscape. Window insets keep the card clear of system
bars and display cutouts, and a scroll view keeps all actions reachable on short
screens. Its buttons open the existing engine screens directly through the
`--startup` argument (scenario selection, network, options, players, mods and
about), so the established game logic remains in C++.

`MainActivity`, the game and the engine menus currently remain in landscape.
Startup dialogs are constructed for the current resolution, but state-preserving
reconstruction after rotation is not yet implemented; the engine orientation is
therefore not unlocked prematurely. The shared engine nevertheless uses
compact, density-independent metrics and orientation-aware layouts for phone-sized
screens. Original graphics and the unmodified Inter Regular/Bold fonts are copied
from `planet/` into Android assets by `tools/android/pack_game_data.py`.
`TouchTheme` uses the same SIL OFL-licensed font family as the engine, with a
system-font fallback if an asset is unavailable. The engine uses Inter Regular
with its existing synthetic bold weighting; the native shell uses the bundled
Regular and Bold files directly.

The touch tutorial button opens `Tutorials.ocf/TouchPractice.ocs` directly in
the real engine; there are no abstract gesture cards. The scenario contains a
Clonk, a diggable earth wall, a shovel and a chest. A translucent Android
overlay provides large hold buttons for walking, jumping and digging plus a
large guide-next button. The dedicated `TouchPractice` control set maps these
buttons directly to the engine's normal `Left`, `Right`, `Jump` and `Use`
controls; digging uses the current cursor position. The loose shovel can be
dragged into the chest, and two-finger pan and pinch operate on the real camera.
A dedicated app-private practice player is refreshed on every launch, so the
exercise does not depend on a previously configured player or retain an
outdated control set. The overlay's main-menu button returns to `StartActivity`
and releases all held keys.

Native screens and engine dialogs opened in native-menu mode follow the shared
[menu design guidelines](../menu-design.md) and the
[Android integration notes](menu-design.md). The same Liquid Glass-inspired
rules now apply to desktop and ingame engine menus as well. The vector launcher
icon uses the same palette and a simplified Clonk face.
Strings are provided in English and German. These screens use only Android
framework APIs and add no library dependencies. Engine screens launched from
the native menu receive `--android-native-menu`; navigating back to the classic
main dialog then closes only the engine activity and reveals `StartActivity`
again instead of showing the old menu.

`CrashLog.kt` installs an uncaught-exception handler in both activities, appends
the thread, exception and stack trace to the active `OpenClonk.log` (or the
numbered log selected by the engine), and chains to the previous handler. Writes
are serialized and use append mode. Until the engine reports its active path, the
handler falls back to `user/OpenClonk.log`. The existing Settings > Log viewer,
reload and complete-file export therefore include Android runtime crashes as well
as output from the native crash handlers; entries persist across restarts.

## Porting notes (engine changes for Android)

- `OC_PLATFORM_ANDROID` selects the GLES3 render path; the new
  `OC_PLATFORM_GLES` macro (Web + Android) marks code that must avoid
  desktop-GL-only functions/constants (Epoxy, `GL_BGRA`, `glGetTexImage`,
  `glPolygonMode`, `GL_DEPTH_CLAMP`, desktop debug output, primitive
  restart, base-vertex drawing). Android conservatively follows the Web
  code path for GL capabilities (e.g. `HasBaseVertex=false`,
  software-transform fallback); web-specific behavior (emscripten, JS
  callbacks, metadata texture tiling, single-threaded particles,
  browser screenshot readback) stays web-only.
- `src/lib/StdFormatAndroid.h` provides a small `std::format` replacement
  for the NDK's libc++, which omits `std::format` for the targeted API
  levels. It supports the placeholder subset the engine uses (`{}`,
  `{:x}`, `{:0N}`, `{:.Nf}`) and disables itself once the NDK provides
  `std::format`.
- `FindHarfBuzz.cmake` skips the config package and pkg-config on Android
  (both pick up wrong/host libraries when cross-compiling) and uses plain
  library/header search against the dependency prefix instead.
- `execinfo.h`/backtrace, LTO and `librt` are disabled on Android.

## Remaining work after the first on-device start

- **Touch UI roadmap (confirmed)**:
  1. Native start screen with original game graphics and tutorial cards plus
     practice (current).
  2. Modern settings, mods, network, player-selection and scenario-selection
     menus with reliable navigation back to the native main menu (implemented
     with the shared menu design).
  3. Full, direct gesture control for selection, camera and actions, with the
     tutorial linked from the main menu.
  4. Density-independent game HUD scaling and a modern translucent design
     (the persistent HUD remains separate from the menu glass layer).
- **On-device stabilization**: verify GL context creation on real Adreno/Mali
  GPUs, shader compilation, multisampling fallbacks in `C4WindowSDL.cpp`,
  asset extraction, and the conservative GLES code paths (software transform,
  no primitive restart) during real playtests.
- **Audio**: first builds use `Audio_TK=none`. OpenAL Soft supports Android
  (AAudio/OpenSL ES); wiring it up includes `C4MusicSystem.cpp` lifecycle on
  pause/resume.
- **Lifecycle**: pause/resume on app backgrounding
  (SDL sends `SDL_EVENT_WILL_ENTER_BACKGROUND` / `SDL_EVENT_DID_ENTER_FOREGROUND`),
  GL context loss on backgrounding, and clean shutdown need handling and
  testing. Multiplayer sessions must disconnect or resync on backgrounding.
- **Text input**: SDL text input drives the Android soft keyboard; verify
  `UpdateTextInput()` behavior with the on-screen keyboard.
- **Game data**: the asset zip currently packs the same groups as the Web
  port; scenarios/maps packaging and downloadable content need a strategy
  (APK size limits — the debug APK is ~88 MB).
- **Touch controls UX**: implement the confirmed direct-manipulation mapping
  for Clonk selection, command issuance and camera instead of relying only on
  mouse emulation; evaluate it with real playtests and the built-in tutorial.
- **Store packaging**: signing, versioning, Play Store requirements.

## iOS/iPadOS and SailfishOS

Not started. Both reuse the same approach (engine stays C++, SDL platform
layer): iOS via SDL3's iOS backend (Objective-C app shell instead of
Kotlin), SailfishOS via its Qt/Silica shell. The touch gesture layer is
platform-independent and can be enabled there with the same
`C4TouchGestures` mechanism. The shared engine menu design is already
platform-independent; future native shells must follow `docs/menu-design.md`
and use native Liquid Glass materials where available instead of creating a
separate visual language.
