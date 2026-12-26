# OpenClonk on Android

Status: **debug APK builds successfully and starts on an Android device**
(validated end-to-end with Android SDK 36 + NDK r28: dependency cross-build,
engine compile and link for `arm64-v8a` and `x86_64`, APK packaging, and an
on-device launch). Menus and HUD share one glass design made for landscape.
This document describes the architecture, the validated build workflow, and
the remaining work.

## Architecture

The engine stays C++; there is no Kotlin rewrite of the game (at ~250k lines
of engine C++ plus ~150k lines of C4Script content that would be a
multi-year project). Instead:

- **Engine (C++)**: built as a shared library `libmain.so` via CMake and the
  Android NDK. SDL3 provides window, GL context, audio and input; SDLActivity
  loads the library and calls the engine's `main()`.
- **App shell (Kotlin)**: `StartActivity` is a loading screen that extracts the
  packed game data from the APK assets when it is new. `MainActivity` (extends
  SDLActivity) passes the app-private data directories to the engine via
  command line arguments. All menus are part of the engine.
- **Rendering**: the engine's GLES3 render path, which the app for iPhone and iPad
  shares. Android defines `OC_PLATFORM_ANDROID`, which selects it in `src/graphics/C4GL.h`
  and `src/platform/C4WindowSDL.cpp`. Epoxy (desktop GL loader) is not used.
- **Touch input**: `src/platform/C4TouchGestures.cpp` recognizes gestures and
  sends them to the player as game controls (`Left`, `Use`, `Throw`, ...) through
  the synchronized control queue. No mouse or keyboard input is imitated.

## Touch gestures

The left 38 % of the screen below the inventory, but at most 400 points, is the
**movement side**, the rest is the **action side** (swapped with Settings > Controls > Mirror). Distances
are density-independent points.

| Gesture | Movement side | Action side |
| --- | --- | --- |
| Drag | Walk, climb, swim; upwards also jumps, downwards rolls | |
| Tap | Interact (enter, grab, talk) | Use the item once |
| Tap, then hold | Choose what to interact with by dragging | |
| Hold | Pick up; drag to choose | Use while held; the finger aims |
| Swipe | | Throw in that direction; downwards drops |
| Down twice | Fall through a platform or let go | |

| Anywhere | |
| --- | --- |
| Drag two fingers | Move the view |
| Spread or pinch two fingers | Zoom |
| Tap with two fingers | Second function of the item |
| Third finger | Player menu |

A **swipe** has to be at least 36 points long. The finger has 350 ms for it as long
as it keeps moving fast enough. A finger that rests, or that moves too slowly, uses
the item after 190 ms (a finger that stops during a swipe after another 100 ms).

While a **shovel** is in use, dragging on the movement side sets the digging
direction, because digging ignores the walking direction. It stays when the thumb
lets go, until the finger on the action side moves by 24 points and aims again.
Items opt in to this with the script function `IsSteeredByMovement`.

The **jump button** in the lower corner of the action side sends the control
`Jump`, so one hand can walk while the other jumps. It only takes the touches on
its own circle, never pairs up with another finger, and is hidden while a menu
is open or the scenario has disabled jumping. Dragging up on the movement side
also jumps. Settings > Controls turns the button off
(`TouchJumpButton` in the configuration); mirroring moves it to the other corner.
Both sides and the button keep clear of notches and system bars and follow the screen
when the device is folded or unfolded, which also releases all held touches.

On the HUD, tap an inventory slot to select it, the chest next to the slots for
the exchange menu, the card of a Clonk to switch to it, the pill at the
bottom to interact and the button at the top right for the player menu. In
menus, tap to press, drag to scroll, and hold for a description or context menu.
Two quick taps on the same list entry open it like a double click: a folder or
scenario in the game selection, a network game, a player or a mod.
A tap beside a menu closes it. The player menu also contains the scoreboard, chat,
connections and pause; a touch continues a paused game.
`Tutorials.ocf/TouchPractice.ocs` teaches the gestures step by step. It is won by
throwing three gold nuggets into the lorry at the end.
The help shows every gesture in an animated scene. After changing a gesture, adjust
`tools/help/gestures.json` and record the scenes again (see [README.md](../../README.md), "Help in the game").
The other tutorials pass a second text for touch to `AddGuideMessage`, in which
`#move#` and `#act#` stand for the two sides.
`GetPlayerControlAssignment` returns the names of the gestures instead of keys,
so all tutorials describe the right input.

SDL's synthetic touch→mouse events are disabled
(`SDL_HINT_TOUCH_MOUSE_EVENTS=0`) when touch handling is active, so input is
never handled twice. Extra fingers during an active drag are ignored until
all fingers lift, except for enlarging the player picture with two fingers, and cancellations release held buttons, so no input state
can get stuck.

On a test build for Linux, touch handling can be forced for testing with
`OPENCLONK_TOUCH=1` (requires a touchscreen or an SDL setup that delivers
finger events).

## On-screen keyboard

`C4AbstractApp::UpdateTextInput` opens the keyboard for the text field with the focus.
SDL only notices that the player closes it with the back button, not with the
keyboard's own button or a gesture. Every tap on a text field therefore also sends
`COMMAND_SHOW_KEYBOARD` to `MainActivity`, which shows the keyboard again.

## Player picture from the photo library

`C4ImagePicker::Start` calls `MainActivity.pickPicture`, and `PicturePicker` opens the
photo picker of the system (Android 13 and newer) or a file chooser for pictures.
The app gets only the chosen picture and needs no permission. It is turned
upright, scaled down to at most 1024 pixels and stored as a PNG file in the cache,
so every format that Android can read works. `C4StartupPortraitDlg` polls for the
file, deletes it after loading and lets the player choose the part to show.
Other systems use the file dialog of SDL.

## Data paths

Android has no `$HOME` and no writable `/tmp`. The Kotlin shell passes:

```
--user-data-path=<filesDir>/user/     (config, savegames, screenshots)
--system-data-path=<filesDir>/game/   (packed game data, extracted from assets)
```

The engine parses these in `C4Application::DoInit` into
`C4ConfigGeneral::CmdLineUserDataPath` / `CmdLineSystemDataPath`, which
`C4ConfigGeneral::DeterminePaths()` prefers over config file values. Temporary files go to
`<user-data-path>/tmp/`, and the configuration is `<user-data-path>/config`. Without these arguments the engine falls back to
relative `user/` and `game/` directories (useful for command line tests).

## Music and sounds

OpenAL Soft (`libopenal.so`) plays music and sounds with OpenSL ES, which is part of
all supported Android versions. It is a shared library because of its license, the LGPL.

- `Music.ocg` is a folder in the game data, not a packed group: the engine keeps all
  music of a packed group in memory, but reads files of a folder while it plays them.
- In the background, SDL stops the main thread, but not the threads of OpenAL.
  `PauseSoundInBackground` (`C4AppSDL.cpp`) therefore pauses the OpenAL device as soon as SDL reports
  the change. It listens to SDL events that iOS sends, too, so future apps can share it.
- The volume keys always change the media volume (`MainActivity`).

## Games in the same Wi-Fi

`C4Network2Discover.cpp` finds games in the local network with IPv6 multicast and
IPv4 broadcasts on UDP port 11114; the game itself uses ports 11111 (reference), 11112 (TCP)
and 11113 (UDP). `MainActivity` holds a `MulticastLock` while the game is visible, because many
devices drop these packets otherwise (`CHANGE_WIFI_MULTICAST_STATE`, granted at
installation).

With `targetSdk` 37 or higher, Android 17 blocks the local network until the player
grants `ACCESS_LOCAL_NETWORK`; declare and request it before raising `targetSdk`
([documentation](https://developer.android.com/privacy-and-security/local-network-permission)).
Routers can keep Wi-Fi devices apart ("guest network", "AP isolation"); then no
game is found.

## Logging and release notes

**Settings > Log** shows the active `OpenClonk.log`, filtered by all entries,
crashes and errors, or performance. It can be saved and deleted there. Only the
latest part is displayed; the saved file is complete.

- Every run is framed by `=== Session start` and `=== Session end`. If the end is
  missing, the next start logs `[CRASH]`, or a note if the system ended the app
  in the background.
- Native crashes are written with signal and stack trace (library offsets for
  `addr2line`), uncaught Java exceptions by `CrashLog.kt`.
- `C4PerformanceMonitor` writes `[FPS]` entries when the frame rate falls below
  60 % of the usual rate or a frame takes 250 ms or longer, and a `[PERF]` summary every
  minute: average and lowest FPS, frame time percentiles, processor use, memory
  and number of objects. A second line, `time per frame`, says what the main
  thread was busy with. A long `output` means that it waited for the graphics
  chip. Time in the background or with the game paused does not count.
- During the game, log lines are not shown at the left of the screen unless
  `ShowLog` is set (**Settings > Graphics**, or Options > Display in the player
  menu). Lines logged while a `C4LogOnScreen` exists are always shown: chat and
  answers to the player's own input.
- At start, the log is cut to its latest 1 MiB once it exceeds 2 MiB.

**Settings > Log > Network games** shows `OpenClonk-Network.log`, written by
`C4NetworkLog` on all platforms:

- Every hosted or joined game is framed by `=== Network game start` and
  `=== Network game end`, with the reason why it ended and a summary.
- `[PROBLEM]` marks what players notice: waits of 300 ms or longer and the
  devices whose input was missing, a ping of 400 ms or more for 3 seconds,
  resent packets, lost connections, synchronization loss, a device that hangs,
  falls behind or puts the app in the background.
- An overview every 30 seconds has the ping, resent packets and connection type
  of each device, the data rates, and the progress of downloads.
- `Network:` messages of the regular log are taken over, chat messages never.
  Player names and network addresses are included.
- The file is cut to its latest 512 KiB once it exceeds 1 MiB.

On Android, **Save** opens the system `ACTION_CREATE_DOCUMENT` dialog and needs no
storage permission. Other platforms write `OpenClonk-export.log` or `OpenClonk-Network-export.log` to the user
data directory. The release notes are shown once per version and remain
available on the home screen and in **Settings > Versions**.

## App icon

`tools/icon/render_app_icon.py` renders the launcher icon from the Clonk and
Pickaxe models; do not edit the generated `mipmap-*` images by hand. Android 8
and later use the adaptive icon (`mipmap-anydpi-v26`), older versions the
finished `ic_launcher` images. Themed icons on Android 13 and later use the
hand-drawn `drawable/ic_launcher_monochrome.xml`.

## Building in Android Studio (zero configuration)

1. **Open** the `android/` directory in Android Studio (standard Gradle
   project with wrapper). Android Studio generates `android/local.properties`
   with `sdk.dir` and installs the pinned NDK/CMake if missing.
2. **Press Run** (green play button) – or `cd android && ./gradlew assembleDebug`.

That is all. The first build takes roughly 30–60 minutes and automatically:

- cross-builds all native dependencies (zlib, libpng, libjpeg-turbo,
  freetype, harfbuzz, OpenSSL, curl, SDL3, ogg, vorbis, OpenAL Soft) for `arm64-v8a` and `x86_64`
  into `android/build/android-deps` (`checkOpenClonkConfig` triggers
  `tools/android/build_dependencies.sh`; validated with NDK r28,
  incremental via stamps),
- builds the host tools (`buildHostTools`) and packs the game data
  (`packGameData`),
- copies the dependency shared libraries and the SDL3 Java sources
  (`syncNativeLibs`/`syncSdlJava`),
- compiles the engine for both ABIs and packages the APK.

Subsequent builds are incremental and take only a few minutes.

**Prerequisites:** Android SDK (installed by Android Studio), a C++ host
toolchain with CMake (for the host tools), python3, and **bash** for the
dependency build. The
dependencies can also be built manually beforehand (below). NDK and CMake are offered for
install by Android Studio on sync.

**Optional overrides** in `android/local.properties` (only needed for
non-standard locations; all default to the automatic locations above):

```properties
openclonkDepsPrefix=/path/to/prefix        # default: android/build/android-deps
openclonkSdl3Sources=/path/to/SDL3-3.4.22  # default: <deps-prefix>/.build/src/SDL3-3.4.22
openclonkNativeTools=/path/to/NativeToolsExport.cmake # default: build/host-tools
ndk.dir=/path/to/ndk                       # default: sdk.dir/ndk/28.2.13676358
```

The same keys work as `-P` Gradle properties.

**Updating the libraries:** versions and SHA-256 checksums are pinned at the top of
`tools/android/build_dependencies.sh`. Change both together. The next Gradle build
notices the changed script and rebuilds the libraries. `SDL3_VERSION` is also in
`app/build.gradle.kts` (its Java classes must match). Look for security updates of
OpenSSL, curl, libpng and freetype before each release. The CI job `android` builds the app.

**Certificates:** curl gets the certificates of the system from
`/apex/com.android.conscrypt/cacerts` or `/system/etc/security/cacerts`
(`C4HTTP.cpp`), because OpenSSL does not find them on Android by itself.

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

## Releases

The APKs at https://github.com/MuggleWue/openclonk/releases are signed with the
release key of this project (certificate `CN=MuggleWue`, SHA-256
`3ba4569b0a49c319f9b53129d8cfee254e9bcc75fbd430679e626ea7da1687b5`). Android only
installs an update that is signed with the same key, so every release needs it. Key and
password are not in the repository and must never get there, nor into logs. The build
itself does not know them:

```sh
cd android && ./gradlew assembleRelease     # app-release-unsigned.apk
zipalign -c -P 16 4 app-release-unsigned.apk
apksigner sign --ks openclonk-release.p12 --ks-key-alias openclonk \
  --out OpenClonk-<version>.apk app-release-unsigned.apk
apksigner verify --print-certs OpenClonk-<version>.apk
```

`apksigner` asks for the password. Raise `versionCode` with every release. Build the commit
that the tag `v<version>` points to, and add the RPM for SailfishOS of the same commit.

A debug APK has another key, so it cannot be updated to a release: Android wants the app
to be uninstalled first, which deletes players and saved games. For the Play Store, use this
key as the app signing key, so that both sources can update each other.

## Porting notes (engine changes for Android)

- `OC_PLATFORM_ANDROID` selects the GLES3 render path; the new
  `OC_PLATFORM_GLES` macro (Android and iOS) marks code that must avoid
  desktop-GL-only functions/constants (Epoxy, `GL_BGRA`, `glGetTexImage`,
  `glPolygonMode`, `GL_DEPTH_CLAMP`, desktop debug output,
  base-vertex drawing). `HasBaseVertex=false`, so meshes are
  skinned on the GPU with adjusted vertex buffer offsets and three uniform
  rows per bone.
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

- **On-device stabilization**: verify GL context creation on real Adreno/Mali
  GPUs, shader compilation, multisampling fallbacks in `C4WindowSDL.cpp`,
  asset extraction, and the conservative GLES code paths (GPU skinning
  without base-vertex drawing) during real playtests.
- **Audio**: check on real devices that music and sounds do not stutter, and that they
  follow headphones and Bluetooth devices. The game does not ask for the audio focus, so
  music of other apps keeps playing next to it.
- **Lifecycle**: pause/resume on app backgrounding
  (SDL sends `SDL_EVENT_WILL_ENTER_BACKGROUND` / `SDL_EVENT_DID_ENTER_FOREGROUND`),
  GL context loss on backgrounding, and clean shutdown need handling and
  testing. Multiplayer sessions must disconnect or resync on backgrounding.
- **Text input**: the engine passes the position of the focused text field to
  SDL, and `windowSoftInputMode="adjustPan"` lets Android move the picture up
  until the field is above the soft keyboard. Verify on a device that the
  keyboard opens only after a tap on a field, that the field stays visible and
  that the back button closes the keyboard for good. In the test build for Linux, the `gui`
  command of `tools/oc_ctl.py` reports `text_input` while a keyboard would be
  open.
- **Game data**: the asset zip has the groups of the game and the scenario
  folders Arena, Defense, Missions, Parkour and Worlds (`SCENARIO_GROUPS` in
  `tools/android/pack_game_data.py`). Music takes about 33 MB of it (option
  `--no-music` leaves it out). The debug APK is about 145 MB; downloadable content needs
  a strategy.
- **Touch controls UX**: evaluate the gestures with playtests on real devices.
- **Store packaging**: Play Store requirements.

## iOS/iPadOS and SailfishOS

The app for iPhone and iPad shares the engine, the libraries and the game data with
this one; see [docs/ios/README.md](../ios/README.md).

So does the app for SailfishOS; see [docs/sailfishos/README.md](../sailfishos/README.md).
