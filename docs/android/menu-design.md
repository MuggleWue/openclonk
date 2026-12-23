# Android menu design integration

The authoritative rules for all OpenClonk menus are in the shared [menu design guidelines](../menu-design.md). This page only records what is specific to Android.

- All menus are drawn by the engine. The app shell has a single native screen, the loading screen of `StartActivity`, which is shown while the game data is unpacked after an installation or update. It uses the start background and logo that `tools/android/pack_game_data.py` copies into the assets, and the same surface with a progress bar as the loading screen of the engine. Views cannot blur the image behind them, so the surface has a stronger tint.
- Both activities use `sensorLandscape`: the device can be turned round, but not to portrait.
- The size of the interface follows the display density (`C4Window::GetDisplayScale`). Android reports windows in pixels, so `GetPixelDensity` is not usable for this.
- The back button closes the topmost menu. Without an open menu it opens the player menu (`C4TouchGestures::HandleBackButton`).
- Test phone layouts on a desktop with `OPENCLONK_TOUCH=1 OPENCLONK_DISPLAY_SCALE=2.6` and a window of 2400x1080.

## Crash logging

`CrashLog.kt` complements the native crash handler in `ClonkMain.cpp`. Uncaught Android exceptions are appended with timestamp, thread and stack trace to the active log shown in Settings > Log. The previous system handler is always chained and writes are serialized.
