# OpenClonk Mobile

OpenClonk is a free game of building, mining and fighting for phones and tablets. You
lead a crew of small, nimble Clonks: dig tunnels, set up a settlement, fly
airplanes, solve missions or compete with friends. It runs on Android, iPhone, iPad and
SailfishOS, and devices of all these systems can play together.

[Download](#download) · [Screenshots](#screenshots) · [Building](#building) ·
[Support](https://mugglewue.github.io/openclonk/support/en/) ·
[Privacy policy](https://mugglewue.github.io/openclonk/privacy/)

## Download

The [latest release](https://github.com/MuggleWue/openclonk/releases/latest) has the
files to install:

- **Android** 7 or newer, 64-bit: the APK
- **SailfishOS** 5.1 or newer, 64-bit: the RPM package. It has not been tested on a real
  device yet. See [docs/sailfishos/README.md](docs/sailfishos/README.md#install) for
  installing it.

## Screenshots

### In the game

<table>
<tr>
<td width="50%"><img src="docs/screenshots/readme/village.jpg" alt="A settlement with a log cabin, a foundry and a windmill"><br>Build a settlement, from the first log cabin to the windmill</td>
<td width="50%"><img src="docs/screenshots/readme/gold.jpg" alt="Two Clonks in a tunnel between large gold veins"><br>Dig for gold and blast your way through the ground</td>
</tr>
<tr>
<td width="50%"><img src="docs/screenshots/readme/air.jpg" alt="An airship, a Clonk with a boompack and an airplane between floating islands"><br>Take to the skies by airplane, airship or boompack</td>
<td width="50%"><img src="docs/screenshots/readme/raid.jpg" alt="Airplanes attack a village, explosions between the houses"><br>Take on missions, alone or together with others</td>
</tr>
<tr>
<td width="50%"><img src="docs/screenshots/readme/arena.jpg" alt="Clonks fight with swords and shields in a ruined garden"><br>Compete with friends on the same Wi-Fi or, on Android and SailfishOS, over the internet</td>
<td width="50%"><img src="docs/screenshots/readme/defense.jpg" alt="Windmills on floating islands under attack by rockets"><br>Defend your windmills against wave after wave</td>
</tr>
</table>

### Menus

<table>
<tr>
<td width="50%"><img src="docs/screenshots/readme/menu-home.jpg" alt="Home screen with large cards for playing, learning and network games"><br>Home screen</td>
<td width="50%"><img src="docs/screenshots/readme/menu-play.jpg" alt="List of scenario folders with title pictures"><br>Choosing a game</td>
</tr>
<tr>
<td width="50%"><img src="docs/screenshots/readme/menu-freeplay.jpg" alt="Options for map, landscape, goal and god mode"><br>Free play with your own rules</td>
<td width="50%"><img src="docs/screenshots/readme/menu-settings.jpg" alt="Settings with categories at the left"><br>Settings</td>
</tr>
</table>

## About this version

This repository is a fork of OpenClonk (https://github.com/openclonk/openclonk,
http://www.openclonk.org). It continues the original game with apps for mobile
devices, a redesigned menu and further changes. All credits and licenses of
OpenClonk still apply; see [COPYING](COPYING), [TRADEMARK](TRADEMARK) and [Credits.txt](Credits.txt).

## Support the project

The game is free and stays free. If you like it, you can voluntarily support my work
with a tip on [Ko-fi](https://ko-fi.com/mugglewue76995). You do not get anything in
return, and the game is the same for everyone.

## Platforms

OpenClonk is an app for phones and tablets: Android, iPhone and iPad, and
SailfishOS. There is no version for Windows, Linux, macOS or the browser, and no
editor. How a computer is still used to build and test the apps is described
below under "Test build on Linux".

## Building

### Requirements

The engine is written in C++20 and built with [CMake](http://www.cmake.org/). It
depends on a number of third-party libraries:

- [zlib](http://zlib.net/)
- [curl](https://curl.haxx.se/)
- [libpng](http://www.libpng.org/pub/png/libpng.html)
- [libjpeg-turbo](http://sourceforge.net/projects/libjpeg-turbo/files/)
- [FreeType](http://www.freetype.org/)
- [HarfBuzz](https://harfbuzz.github.io/)
- [SDL 3](https://www.libsdl.org/)
- [OpenAL Soft](https://openal-soft.org/)
- [libogg and libvorbis](https://www.xiph.org/downloads/)
- [Epoxy](https://github.com/anholt/libepoxy), not for Android, iPhone and iPad

The build scripts of the apps download and build all of them. For encrypted
connections, curl uses OpenSSL on Android and SailfishOS. The app for iPhone and iPad
uses the encryption of the system instead, see [docs/ios/README.md](docs/ios/README.md).

### Android

The app is built with Android Studio or Gradle in the folder android. The first
build also builds the libraries. See [docs/android/README.md](docs/android/README.md).

### iPhone and iPad

The app needs a Mac with Xcode, CMake and Ninja. `tools/ios/build.sh` builds
the libraries, the game data and the app for the simulator or for a device. See
[docs/ios/README.md](docs/ios/README.md) for signing, installing, TestFlight and testing.

### SailfishOS

The app for SailfishOS 5.1 or newer on 64-bit devices is built on Linux; the SDK of
SailfishOS is not needed. `tools/sailfishos/build.sh` builds the libraries, the game
data and the RPM package. See [docs/sailfishos/README.md](docs/sailfishos/README.md) for installing and testing.

### Test build on Linux

Some parts of the engine can still be built for a computer. They only serve to
build and test the apps; they are neither packaged nor published:

- `c4group` packs the game data for the apps. The build scripts build it on
  Linux or macOS.
- `openclonk-server` is the game without a picture. The automatic tests use it
  to check that the game computes the same on every device, saves and loads
  games and plays over the network. For the network test of the iPhone app, it
  also runs on macOS.
- `openclonk` is the game in a window, on Linux only, to look at menus and
  scenarios without a device (`tools/oc_ctl.py`).

On Ubuntu, install the packages listed in `.github/workflows/sanitizers.yml`, and
for the window also SDL 3, FreeType, HarfBuzz, Epoxy, OpenAL, libogg and
libvorbis. Then run:

```sh
python3 tools/worktree_setup.py
ninja -C build openclonk openclonk-server c4group c4script tests aul_test \
    StdMeshMath
ctest --test-dir build --output-on-failure
```

With `-DHEADLESS_ONLY=ON`, CMake leaves out the window.

The live-session controller `tools/oc_ctl.py` renews a session's lease on every
command. Its watchdog stops and removes sessions after 3600 seconds without
commands, even when the controlling agent session ended abruptly. Use
`start --idle-timeout SECONDS` to change the limit, or `0` to keep a live session
indefinitely. `start`, `list` and `gc` also collect exited or invalid leftovers;
run `gc` for a report. Logs of crashed sessions remain available until such a
cleanup. Always run `stop` when the work is done.

## More about the apps

### Logging

OpenClonk writes game messages, errors and crash information to `OpenClonk.log`
in the user data directory. Log entries are appended across launches so that
crash details remain available after a restart. Android uncaught runtime
exceptions are appended to the same active log as native crash handler output.
Log messages are not shown on the loading screen. During the game they are only
shown at the left of the screen if this is turned on: Settings > Graphics > Show
log during the game, or Options > Display in the player menu. Chat messages and
answers to the player's own input, such as saving the game, are always shown.
Open Settings > Log to view or reload the current log and to export the complete
file. On Android, iPhone and iPad, a dialog of the system asks where to save
the file. On SailfishOS, it is saved in the Downloads folder.

Network games are also written to a log of their own, `OpenClonk-Network.log`.
It helps to find out why a game stuttered, broke off or could not be joined:
connections and their quality, downloads, and which device the others had to
wait for. Lines marked [PROBLEM] are worth a look first. Open Settings > Log >
Network games to view, save (`OpenClonk-Network-export.log`) or delete it. The
file contains player names and network addresses, but no chat messages. If a
game had problems, save the logs of all devices and compare them by time.

### App icon

The mobile app icon shows a Clonk with a pickaxe and is rendered from the
game's own models by `tools/icon/render_app_icon.py`. The Android icon is in
`android/app/src/main/res`, the one for iOS/iPadOS in `ios/Assets.xcassets`; icons in
the sizes for SailfishOS are in `packaging/icons/sailfishos`.

### Symbols

All symbols in the menus and in the game share one line style on every
platform: goals, rules, the display during the game, buttons and settings.
They are drawn by `tools/icon/render_symbols.py` (needs Python 3 and Pillow);
change that script instead of the pictures. Pictures of things in the game,
such as tools, animals or buildings, are not symbols and stay as they are.

### Screenshots in this file

The pictures above are in `docs/screenshots/readme`. They were taken from the test build
on Linux with the touch controls of the apps (`OPENCLONK_TOUCH=1`), in English and in
the size of a phone. Replace them when the menus or the display during the game
look different. Keep the files small, as they stay in the history of the repository.

### Title pictures

The pictures of the scenario folders and of most tutorials show the game's own
models. The scenes are in `tools/titles/scenes.json`; `tools/titles/render_titles.py`
(needs Python 3, Pillow, NumPy and the test build on Linux) takes the pictures
with the engine in 1024x768, which is sharp on tablets, too. Change a scene and
run the script instead of editing the pictures.

### Playing in the same Wi-Fi

Two or more devices in the same Wi-Fi or local network can play together, also
without internet: one player chooses Network > New Wi-Fi game, the others see
the game at the top of the list under Network and join it. All devices need the
same version of OpenClonk; games of other versions are listed, but cannot be
joined. Only the version number counts: Android, iPhone, iPad and SailfishOS can
play together, also if their builds were made from different commits. The network
log notes such builds. The app for iPhone and iPad plays only on the local network for
now, without internet games, league, public chat and mods
([why](docs/ios/README.md#only-wi-fi-games)). If no game is found, check that the devices are not in a
guest network and that a firewall does not block UDP port 11114 (search) and the ports 11111
to 11113 (game). The ports can be changed in Settings > Network. iPhone and iPad
ask once whether OpenClonk may find devices on the local network; this can be
changed later in the settings of the system, under Privacy & Security > Local
Network.

### Safety in network games

Only the host can change the game for everyone, and players can only control
their own Clonks. The connection is not encrypted, though: the password of a
game and chat messages can be read by others in the same network. Do not use a
password that you also use elsewhere. Only join games and install mods from
people you trust.

Offensive words in the chat, in names and in game titles are replaced by
asterisks (German and English word list in `src/lib/C4WordFilter.cpp`). Players
can be blocked and reported: hold the finger on their name in the lobby, or open
Network in the menu during the game. Blocked players stay blocked in later
games. Their messages and games are hidden, and they cannot join games of the
player who has blocked them; Settings > Network shows the list. To recognize
them, each app gives itself a random number that it shows to the other devices.
A report opens the mail app with a prepared message to the publisher, as there
is no server for it. Games on the internet are listed and published only after
the player has agreed to a few rules. `src/network/C4Moderation.h` is the
place to start in the code.

### Help in the game

The home screen and the player menu open a help with the basics, a bestiary
and descriptions of all structures, vehicles, tools, weapons, resources, plants,
goals and rules. `planet/System.ocg/Help.txt` lists the entries, `HelpDE.txt` and
`HelpUS.txt` hold the texts. After adding or changing objects, adjust these files
and run `tools/help/update_help.py`, which reads costs, values and makers from the
object definitions and renders the pictures. With --check it only checks that no
text is missing; CI does this as well.

The section "Gestures" shows each touch gesture in an animated scene. The scenes are
recorded from the game: `tools/help/record_gestures.py` plays `tools/help/gestures.json`
on a small stage, operates the game with the same finger movements that the help
draws, and writes the pictures (`planet/Graphics.ocg/HelpTouch_*.jpg`) and their times
(`planet/System.ocg/HelpScenes.txt`). Run it again after changing the scenes, the
gestures or how the Clonk looks; it needs the test build on Linux, ffmpeg, Pillow
and NumPy. CI checks that no scene is missing.

### Free play (sandbox)

Free Play on the home screen leads to the sandbox, a game without a task. Its own
screen shows all options at a glance: shape and size of the map, landscape,
goal and god mode. The options come from `ParameterDefs.txt` in
`planet/Tutorials.ocf/Sandbox.ocs`. To play it with others, start a new
game under Network: Free Play is the first entry of the list there.

### Menu design

All startup, dialog, context and ingame menus use a shared Liquid
Glass-inspired design with translucent Regular/Strong surfaces, rounded
floating shapes, specular edges and clear focus states. The persistent HUD
remains a separate content layer. See [docs/menu-design.md](docs/menu-design.md) for the cross-platform
rules, accessibility requirements and Apple research sources; Android-specific
integration is documented in [docs/android/menu-design.md](docs/android/menu-design.md). Compact phone layouts
use orientation-aware grouping, scrolling and large touch targets. The on-screen
keyboard opens only when a text field is tapped, and the field stays visible
above it. Menus and HUD fit phones, tablets and foldable devices of any size, keep
clear of notches and rearrange themselves when a device is folded or unfolded, also
during the game. A double tap (or double click) on a list entry opens it, e.g. a folder
or scenario in the game selection. New
configurations use the bundled, SIL OFL-licensed Inter font for clear small-screen
text; native Android screens also use Inter Bold. Endeavour and custom font
choices remain available. Release notes are available on the home screen and
appear once on the first start of each new version. Settings > Versions shows the
installed version and what has changed in each version.

### Credits

The About page in the side bar names everyone who has contributed to OpenClonk.
The mobile versions are at the top: MuggleWue started and leads the apps for
Android, iPhone, iPad and SailfishOS and develops them further. The Homepage button
opens https://github.com/MuggleWue/openclonk in the browser. On iPhone and iPad, a Support
button opens the [support page](https://mugglewue.github.io/openclonk/support/en/) instead
([why](docs/ios/README.md#no-way-to-donations)). The names are in
`src/gui/C4StartupAboutDlg.cpp` and
[Credits.txt](Credits.txt). The Privacy button opens the privacy policy; its address is
`IDS_URL_PRIVACY` in the language files.
Legal Info shows the licenses and the authors of sounds, music and graphics. It
takes them from the authors.txt files next to the media: list every new file of
somebody else there, with source and license, and add a new authors.txt to
`OC_LICENSE_LIST` in `cmake/SourceLists.cmake`. The license in `planet/COPYING` lets everyone
use the game content, also commercially, so do not add media with a non-commercial
license. The wind and the shattering glass are computed by
`tools/sounds/make_sounds.py`.

### Support page and privacy policy

The app stores link to a support page and a privacy policy, both in German and
English. They are in `docs/website` and are published by GitHub Pages (Settings >
Pages > Deploy from a branch > master, /docs) at
https://mugglewue.github.io/openclonk/support/ and
https://mugglewue.github.io/openclonk/datenschutz/ (English: /support/en/ and
/privacy/). The contact details are in `docs/_config.yml`. Whenever the app stores or
transmits other data, update both languages of the privacy policy and their date.

### Settings

All settings are stored when the settings screen is closed and when a mobile
system moves the app to the background. Settings > Sound switches music and sounds on
or off and sets their volume. On mobile systems, both pause while the app is in the
background; on iPhone and iPad, they also follow the silent mode. Unless a language is chosen in Settings >
Program, the game follows the system language (German or English). On touch
devices, Settings > Controls explains the gestures, mirrors them for
left-handed players and turns the jump button off (while digging, the movement side
sets the direction). Name, color, Clonk style and picture of a player are changed in Players >
Properties. The picture can be any PNG or JPEG file (on Android, iPhone and iPad any
photo of the photo library, on SailfishOS those in the folders Pictures and
Downloads), which is then moved, enlarged, rotated and cropped in the game.
On Android, the configuration is the file "config" in the user data
directory of the app. On SailfishOS, configuration, players and logs are in
`~/.local/share/org.openclonk/openclonk`.
