# OpenClonk for SailfishOS

The app for SailfishOS 5.1 or newer on 64-bit devices (aarch64). It is the same
engine with the same game data, menus and touch controls as on Android and iOS;
there is no second user interface in Qt or Silica. Older devices with a 32-bit
system (armv7hl) and older releases of SailfishOS are not supported.

## Install

Take `harbour-openclonk-*.aarch64.rpm` from the latest release
(https://github.com/MuggleWue/openclonk/releases/latest), for a test build from the
artifact `OpenClonk-SailfishOS` of a CI run, or build it (see below). On the device:

1. Allow it once: Settings > Untrusted software > Allow untrusted software.
2. Copy the file to the device and tap it in the file manager, or in a terminal
   (developer mode): `devel-su pkcon install-local harbour-openclonk-*.rpm`.

The package is not signed and not in the Jolla Store. A newer version replaces
the old one; players and saved games stay.

## Build

Any Linux computer will do, the SailfishOS SDK is not needed. On Ubuntu 24.04:

    sudo apt install cmake ninja-build meson pkg-config python3 rpm \
      g++-aarch64-linux-gnu libwayland-dev wayland-protocols libxkbcommon-dev \
      libegl-dev libgles-dev libpulse-dev libdbus-1-dev zlib1g-dev
    tools/sailfishos/build.sh

The result is in `build/sailfishos`. The first run takes a while because it also
builds the libraries (`tools/sailfishos/build_dependencies.sh`). They have the
versions and checksums of the Android libraries and are linked statically,
except for OpenAL Soft, whose license wants it to be replaceable. Libraries of
the system (Wayland, EGL, PulseAudio, D-Bus) are used from the device; stubs
take their place while linking. The script checks that no newer C library is
needed than the one of SailfishOS 5.1 (2.41).

## How it works

`src/platform/C4Sailfish.cpp` has everything that is special about the home
screen. SDL 3 provides the window, OpenGL ES, touch and events.

- **Window:** SDL only knows xdg-shell. The home screen reserves borders for such
  windows and does not turn them. Therefore the window gets the role of a
  `wl_shell` window, as Qt apps have it (`SDL_PROP_WINDOW_CREATE_WAYLAND_SURFACE_ROLE_CUSTOM_BOOLEAN`).
- **Landscape:** the screen itself is always in portrait, and apps turn their own
  picture. The engine draws into a framebuffer in landscape
  (`C4PictureBuffer`), which is drawn turned on the screen; touch positions are turned back. The home screen
  learns the orientation from `set_content_orientation_mask` (protocol
  `src/platform/wayland-surface-extension.xml`), so its own gestures and
  notifications match. If the device is held the other way round, the picture
  turns by 180 degrees.
- **Gestures of the system:** a swipe from the edge of the screen leaves the game,
  as in every app.
- **Camera and round corners:** the engine reads the place of the camera and the
  radius of the corners from the settings of the system
  (`/desktop/sailfish/silica/cutouts` and `rounded_corners` in dconf). Buttons
  and menus stay clear of them, the landscape fills the whole screen.
- **Links:** opened by the home screen (`qt_windowmanager`), as for Qt apps.
  `xdg-open` does not work in the sandbox.
- **Background:** the home screen reports when the app is minimized or covered. The
  game and the sound then pause, except for network games, in which others would
  have to wait.
- **Keyboard:** the keyboard of the system (Maliit) is a program of its own. The
  engine talks to it over D-Bus. If it would cover the text field, the picture
  moves up.
- **Display:** while a game runs, the display does not turn off by itself
  (`com.nokia.mce`).
- **Sound:** OpenAL Soft with PulseAudio. The role `x-maemo` makes the volume keys work.
- **Graphics:** the OpenGL ES 3 renderer that Android uses, but chosen at run
  time (Epoxy) and without antialiasing of edges.

## Files and permissions

The app runs in the sandbox of the system (Sailjail). The permissions are in
`packaging/sailfishos/harbour-openclonk.desktop`:

| Permission | Used for |
| --- | --- |
| `Internet` | network games, also in the same Wi-Fi |
| `Audio` | music and sounds |
| `Pictures` | choosing a player picture |
| `Downloads` | saving a log so that other apps can open it |

| What | Where |
| --- | --- |
| Settings, players, saved games, logs | `~/.local/share/org.openclonk/openclonk` |
| Temporary files | `~/.cache/org.openclonk/openclonk` |
| Saved copies of logs | `~/Downloads` |
| Game data | `/usr/share/harbour-openclonk/game` |

## Testing without a device

`-DOC_PLATFORM_SAILFISH=ON` also works on a Linux computer. The app then needs a
home screen that offers `wl_shell` and an SDL 3 with Wayland.
`tools/sailfishos/test/` has a small one: it shows no window, but takes
commands (tap, turn, minimize) and saves pictures.

    python3 tools/sailfishos/test/run.py build-directory/openclonk --screenshots out

CI does this with the app from the package on an ARM computer, for a phone, a
small phone and a tablet (`.github/workflows/sailfishos.yml`, screenshots in the
artifact). With the SailfishOS SDK, `rpmvalidation` checks the package against the
rules of the Jolla Store.

## Open

- The app has not been tested on a real device yet. Please report the model and
  the log if something does not work.
- The rotation lock of the system has no effect between the two landscape
  orientations.
- The home screen shows the last picture of the game as cover; there is no cover
  of its own.
