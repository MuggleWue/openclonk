# OpenClonk on Android

Status: **initial port scaffolding** — the engine changes and the app shell
are in place, but an APK has not been built or run on a device yet. This
document describes the architecture, what is implemented, and the remaining
steps to a first runnable build.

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
| Two-finger vertical drag | Mouse wheel (scroll lists, menus) |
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

## Building (not yet verified end-to-end)

Prerequisites: Android SDK + NDK (pinned in `android/app/build.gradle.kts`),
CMake, Ninja, and a native host build of the same revision.

1. **Host tools** (c4group, oc-licenses-into-code) — needed for cross builds:

   ```sh
   cmake -S . -B out/host -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
   cmake --build out/host --target c4group oc-licenses-into-code
   # exports out/host/NativeToolsExport.cmake
   ```

2. **Android dependencies** — prebuilt per ABI into
   `<prefix>/<abi>/{include,lib,lib/cmake}` for `arm64-v8a` and `x86_64`:
   SDL3 (shared), freetype, harfbuzz, libpng, libjpeg-turbo, zlib, curl
   (+ OpenSSL for HTTPS). TinyXML-2 and getopt are bundled in-tree.
   The script `tools/android/build_dependencies.sh` cross-builds all of
   them with the NDK (pinned versions, static libs except SDL3/OpenSSL/curl,
   stamps for incremental rebuilds):

   ```sh
   export ANDROID_NDK_ROOT=/path/to/android-ndk
   export OC_ANDROID_PREFIX=/path/to/prefix
   tools/android/build_dependencies.sh
   ```

   **Not yet verified against a real NDK** — expect to fix per-library
   details on first run. Alternative: vcpkg with an Android triplet (the
   repo has a `vcpkg.json`; the `libepoxy` and `qtbase` features are
   desktop-only and must be skipped). Shared libraries are copied into the
   APK by the Gradle task `syncNativeLibs`.

3. **SDL3 Java sources**: pass `-PopenclonkSdl3Sources=/path/to/SDL3`;
   the Gradle task `syncSdlJava` copies `org/libsdl/app/*.java` from the
   pinned SDL3 source tree. Verify `SDLActivity.getArguments()` and
   `getLibraries()` against that exact SDL3 version.

4. **Game data**:

   ```sh
   python3 tools/android/pack_game_data.py --c4group out/host/c4group
   # writes android/app/src/main/assets/game-data.zip + game-data.version
   ```

5. **APK**:

   ```sh
   cd android
   ./gradlew -PopenclonkDepsPrefix=/path/to/prefix \
             -PopenclonkNativeTools=$PWD/../out/host/NativeToolsExport.cmake \
             -PopenclonkSdl3Sources=/path/to/SDL3 \
             assembleDebug
   ```

## Remaining work to a first runnable build

- **Compile fixing**: the Android configuration has not been compiled yet;
  expect platform issues (header checks, `config.h` feature macros, 64-bit
  assumptions). `HAVE_EXECINFO_H`, backward-cpp, `PROC_SELF_EXE` and `librt`
  are already excluded for Android.
- **GLES3 render audit**: the Web port proves the GLES3 path works, but
  shaders and context creation must be validated on real Adreno/Mali GPUs;
  multisampling fallbacks in `C4WindowSDL.cpp` need device testing.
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
  (APK size limits).
- **Touch controls UX**: the gesture mapping above is a starting point.
  In-game control (Clonk selection, command issuance, camera) likely needs
  game-specific touch UI beyond mouse emulation — evaluate with real
  playtests.
- **Store packaging**: signing, versioning, Play Store requirements.

## iOS/iPadOS and SailfishOS

Not started. Both reuse the same approach (engine stays C++, SDL platform
layer): iOS via SDL3's iOS backend (Objective-C app shell instead of
Kotlin), SailfishOS via its Qt/Silica shell. The touch gesture layer is
platform-independent and can be enabled there with the same
`C4TouchGestures` mechanism.
