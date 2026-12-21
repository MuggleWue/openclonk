# OpenClonk on Android

Status: **debug APK builds successfully** (validated end-to-end in a clean
environment with Android SDK + NDK r26: dependency cross-build, engine
compile and link for `arm64-v8a` and `x86_64`, APK packaging). The APK has
not been run on a device or emulator yet — that is the next step. This
document describes the architecture, the validated build workflow, and the
remaining work.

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

## Building in Android Studio (validated workflow)

1. **Open** the `android/` directory in Android Studio (it is a standard
   Gradle project with wrapper). Android Studio generates
   `android/local.properties` with `sdk.dir` and offers to install the
   pinned NDK/CMake if missing.
2. **Cross-build the dependencies once** (the only manual prerequisite).
   Either run the Gradle task **openclonk → buildAndroidDeps** (requires
   bash; derives the NDK from `sdk.dir`), or from the repository root:

   ```sh
   export ANDROID_NDK_ROOT=/path/to/android-ndk   # or: $SDK/ndk/26.1.10909125
   export OC_ANDROID_PREFIX=/path/to/prefix
   tools/android/build_dependencies.sh
   ```

   The script is validated with NDK r26 and builds zlib, libpng,
   libjpeg-turbo, freetype, harfbuzz, OpenSSL, curl and SDL3 for both ABIs
   (pinned versions, incremental via stamps). It also downloads the SDL3
   source tree that the build needs for the SDLActivity Java classes.
3. **Add the prefix to `android/local.properties`**:

   ```properties
   openclonkDepsPrefix=/path/to/prefix
   # optional; defaults work when the steps above used the standard locations:
   # openclonkSdl3Sources=/path/to/SDL3-3.2.16
   # openclonkNativeTools=/path/to/NativeToolsExport.cmake
   ```

4. **Run** (green play button) or `./gradlew assembleDebug`. The build
   automatically: builds the host tools (`buildHostTools`), packs the game
   data (`packGameData`), copies the dependency shared libraries and SDL3
   Java sources (`syncNativeLibs`/`syncSdlJava`), compiles the engine for
   both ABIs and packages the APK. `checkOpenClonkConfig` fails early with
   actionable messages when something is missing.

   Equivalent CLI: `cd android && ./gradlew assembleDebug` (properties can
   also be passed as `-PopenclonkDepsPrefix=...` etc.).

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

## Remaining work to a first runnable build

- **On-device bring-up** (next step): install the debug APK on a device or
  emulator and fix runtime issues. Expected candidates: GL context creation
  on real Adreno/Mali GPUs, shader compilation, multisampling fallbacks in
  `C4WindowSDL.cpp`, asset extraction, and the conservative GLES code paths
  (software transform, no primitive restart) that need performance
  evaluation.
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
