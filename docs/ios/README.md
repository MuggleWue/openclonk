# OpenClonk on iPhone and iPad

The app is the same engine and the same game data as everywhere else. All menus are
drawn by the engine ([docs/menu-design.md](../menu-design.md)); only the photo picker and
the dialog for saving log files come from the system. The gestures are described in
[docs/android/README.md](../android/README.md#touch-gestures).

It needs iOS or iPadOS 16.3 or newer (the C++ library has `std::format` from there on).

## Building

Needs a Mac with Xcode, CMake, Ninja and python3.

```sh
tools/ios/build.sh simulator        # app for the simulator
tools/ios/build.sh device           # unsigned build/ios/OpenClonk.ipa
OC_IOS_TEAM=ABCDE12345 tools/ios/build.sh device   # signed
tools/ios/build.sh device --project-only           # prepare all, then build in Xcode
```

The first run builds the libraries (`tools/ios/build_dependencies.sh`); they have the
versions and checksums of `tools/android/build_dependencies.sh`. Build with a recent
Xcode: iOS decides by the SDK of an app whether it gets the full screen of new devices
such as the iPhone Duo. GitHub uses the newest Xcode of its image `xcode-27`.

## Installing on a device

iOS only starts signed apps. There are three ways:

- **Free Apple account and a Mac:** open the project in Xcode, choose your account under
  Signing & Capabilities and run it on the connected device. If the identifier
  `io.github.mugglewue.openclonk` is taken, set another one with `OC_IOS_BUNDLE_ID`. The app stops
  working after 7 days and has to be installed again; players and saved games stay.
- **Apple Developer Program (paid):** GitHub signs each new version and sends it to TestFlight,
  see below. No Mac is needed.
- **Without a Mac:** GitHub builds an unsigned `OpenClonk.ipa` for every change (workflow
  "iOS", artifact `OpenClonk-iOS-unsigned`). It has to be signed with an own Apple account
  before it can be installed.

## TestFlight

The workflow "TestFlight" builds the app for every new version on `master` (`Version.txt`), and by
hand from the Actions page. `tools/ios/build.sh device --archive` builds it and `tools/ios/upload.sh`
signs and sends it. Apple keeps the certificate, so there is none to store or renew.

GitHub cancels a job when it finds no free machine with Xcode 27 within about 15 minutes. Run it again,
or start the workflow by hand with the runner `macos-26`. That build comes from Xcode 26 and lacks the
full screen on the iPhone Duo; Apple is to accept such builds until April 2027.

Set up once:

1. Create the identifier `io.github.mugglewue.openclonk` in the developer account and an app with it in
   App Store Connect. Another identifier goes into `OC_IOS_BUNDLE_ID`.
2. Create a team key for the App Store Connect API with the role **Admin**; other roles may not sign.
3. In the settings of the repository, create the environment `Apple Dev`, allow only the branch
   `master` to use it, and add these secrets: `APPLE_TEAM_ID`, `APPSTORE_KEY_ID`,
   `APPSTORE_ISSUER_ID` and `APPSTORE_KEY_P8` (the content of the `.p8` file).

Without the secrets, the workflow ends with a warning and sends nothing. After an upload, App Store
Connect needs some minutes; then testers get the version in the TestFlight app. A version there lasts 90 days.

Apple refuses apps that contain code for the camera, Bluetooth and similar without a reason in
`Info.plist`, even if it is never used. SDL is therefore built without camera, HIDAPI (Bluetooth) and
sensors; game controllers work through Apple's GameController. `tools/ios/build.sh` stops if such
code comes back.

## Testing

```sh
tools/ios/simulator_test.py --screenshots /tmp/screenshots
tools/ios/simulator_test.py --list
tools/ios/simulator_test.py --device "iPad mini (A17 Pro)"
```

This starts the app on an iPhone, the iPhone Duo and an iPad, visits another app and returns, and plays
the first tutorial. On the first device, it also checks that the app offers only Wi-Fi games and asks no
server for others. With `OC_INTERNET_GAMES`, it asks a server on the Mac over https instead, which the app
must refuse until the simulator trusts its certificate. `tools/ios/network_test.py` plays a network game between the Mac and an
iPhone and compares their state. GitHub does both for every change. The simulator does not show
how fast the game is on a device, and it has neither silent mode nor the question about
the local network. The iPhone Duo stays closed there: a script cannot unfold it.

## How it differs from Android

| | |
| --- | --- |
| Entry point | `src/game/ClonkMain.cpp`; SDL brings the app shell, system functions are in `src/platform/C4AppIOS.mm` |
| Game data | Read from the folder `game` of the app, not unpacked |
| Players, saved games, log | `Library/Application Support/OpenClonk` in the app's own storage, part of the device backup |
| Background | iOS ends apps that draw in the background, so the engine stops until the app is back |
| Sound | OpenAL Soft as a framework inside the app (its license, the LGPL, asks for it to be replaceable); follows the silent mode and pauses during calls |
| Player picture | `src/platform/C4ImagePickerIOS.mm`, without a permission |
| Output | The engine draws into a texture (`C4PictureBuffer`) and that one on the screen, so glass surfaces can read what is behind them on the graphics chip. Copying from the window made Apple's driver pass every pixel through the processor. For tests on a PC: `OPENCLONK_PICTURE_BUFFER=1` |
| Memory | On a low-memory warning and in the background the app frees copies of textures and buffers that can be made again (`C4Application::FreeMemory`), as iOS ends the largest apps first |
| Encryption | https requests go through `NSURLSession` (`src/platform/C4SystemHTTPIOS.mm`), see below |
| Exit | iOS apps do not quit themselves, so the home screen has no Exit |

## Only Wi-Fi games

For now, the app offers games in the local network only. Apple asks apps with content of strangers for a
filter, reporting and blocking, and apps that create accounts for a way to delete them
([App Review Guidelines](https://developer.apple.com/app-store/review/guidelines/), 1.2 and 5.1.1). Two options
in `CMakeLists.txt` are therefore off on iOS and on everywhere else:

- `OC_INTERNET_GAMES`: list of games on the internet, publishing own games, netpuncher
- `OC_ONLINE_SERVICES`: league, public chat and mods

Players find games through the Wi-Fi search or by entering the address of the host. League games that are
found that way cannot be joined.

The filter, reporting and blocking are there since 9.0.43 ([Safety in network games](../../README.md#safety-in-network-games)),
also for games in the local network. Before internet games come to iPhone and iPad, the operators of the servers at
openclonk.org have to agree, and for the league, players need a way to delete their account.

The code stays the same, so `-DOC_INTERNET_GAMES=ON` brings internet games back. Change `ios/PrivacyInfo.xcprivacy`,
App Privacy in App Store Connect and the privacy policy with it. To see the menus of the iPhone app on Linux,
build with both options off.

## No way to donations

Apple wants payments in apps to go through the App Store
([App Review Guidelines](https://developer.apple.com/app-store/review/guidelines/), 3.1.1). The project
does not ask for donations at the moment. In case its page on GitHub does so again, the app for iPhone and iPad
does not lead there, neither directly nor through a page that it opens:

- The Info page has a Support button (`IDS_URL_SUPPORT`) where the other systems have Homepage, which opens GitHub.
- The pages in `docs/website/` name the project on GitHub, but do not link to it. They do not mention donations.

Keep it that way when you add a link to the app or to one of these pages.

## Encryption and privacy

The app contains no encryption of its own. Apple wants papers for apps that bring some, such as OpenSSL,
also as a linked library, and more of them for France
([export compliance](https://developer.apple.com/documentation/security/complying-with-encryption-export-regulations)).
Encryption of the system needs none. Therefore:

- `C4HTTPClient` passes addresses with `https:` (list of games, league, mods; all off for now) to `NSURLSession`.
- curl is built without encryption and does the rest: hosts tell about their games by `http:`, at any IP
  address. `NSURLSession` would refuse that without an exception from Apple's App Transport Security.
- `ITSAppUsesNonExemptEncryption` in `ios/Info.plist.in` is false, so App Store Connect does not ask.
- `tools/ios/build.sh` stops if an encryption library gets into the app. Do not add one without changing
  that answer. Checksums (SHA, BLAKE2) are no encryption.

`ios/PrivacyInfo.xcprivacy` lists the data that the app sends to servers. Keep it, App Privacy in App Store
Connect and the [privacy policy](../website/privacy.md) the same.

As everywhere in Apple's apps, servers need a valid certificate and TLS 1.2 or newer with forward secrecy.

## Games in the same Wi-Fi

iOS allows broadcasts and multicasts only with the entitlement
`com.apple.developer.networking.multicast`, which Apple grants on request to members of the
paid program ([TN3179](https://developer.apple.com/documentation/technotes/tn3179-understanding-local-network-privacy)).
The app does without: it sends the search to every address of the network, one by one
(`C4Network2IODiscover`). All other devices understand it. In networks with more than 1022
addresses only the 254 nearest ones are asked. The system asks the player once for access to the
local network (`NSLocalNetworkUsageDescription`).
