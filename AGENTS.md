# Repository agent entry point

## Platforms

OpenClonk is an app for Android, iPhone/iPad and SailfishOS only. There is no game for Windows, Linux, macOS or browsers, and no editor. On Linux, the client, the headless server and the tests can still be built, but only for development: they are never packaged or published. On macOS, only the tools and the headless server build (needed for the iOS builds and tests).

## Engine building, debugging, and verification

- **Fast worktree setup**: run `python3 tools/worktree_setup.py` to configure `build/` with Ninja + scoped `ccache` + `build/planet` symlink, then build with `ninja -C build openclonk openclonk-server c4script`.
- **Live session controller (`tools/oc_ctl.py` / `--control-socket`, default for UI, gameplay, hot-reload & live editing)**: runs in a hidden 1× background window (`--mode hidden`, never disturbs other work) or a visible window (`--mode visible`). Chain calls (`&&` or `batch`) in one shell command to avoid extra round-trips:
  ```sh
  python3 tools/oc_ctl.py start --replace --mode hidden --paused path/to/Scenario.ocs  # or --mode visible / --startup options
  python3 tools/oc_ctl.py batch '[{"cmd":"context"},{"cmd":"defs","filter":"wind"},{"cmd":"materials","solid_only":true}]'
  python3 tools/oc_ctl.py eval "FrameCounter()" && python3 tools/oc_ctl.py step 20  # multi-statement eval needs explicit 'return'
  python3 tools/oc_ctl.py reload Clonk --kind def  # or --kind file|scenario
  python3 tools/oc_ctl.py gui && python3 tools/oc_ctl.py click --label "Graphics"  # C4GUI dialogs & in-game script menus; also: type, key --state down|up, camera
  python3 tools/oc_ctl.py screen shot.png && python3 tools/oc_ctl.py stop
  ```
  Every command renews the session lease. A watchdog cleans up a session after 3600 seconds without commands, even if the agent session disappeared; `--idle-timeout=0` disables idle termination. `start`, `list` and `gc` also remove exited or invalid leftovers. Always run `stop` when the work is done.
- **One-shot runner (`tools/oc_run.py`, for headless sync checks & scripted batch captures)**: handles isolated `UserDataPath`, dummy `.ocp` player, timeouts, and merged stdout/`OpenClonk.log` error checking (`--actions` uses `r<N>` render / `f<N>` game frames with `screen:`, `world:`, `key:`, `click:`, `resize:`, `script:`, `quit`; add `--quit-on-gameover` to exit cleanly on `GameOver()`):
  ```sh
  python3 tools/oc_run.py --mode headless --unthrottled --seed 42 --frames 400 planet/Tests.ocf/ProfileSlice.ocs
  python3 tools/oc_run.py --mode gui --unthrottled --seed 1 --actions "f120:world:map.png;f120:screen:hud.png;f125:quit" path/to/Scenario.ocs
  ```
- **3D mesh roundtrip (`tools/mesh/`)**: unpack `.ocd` Ogre `.mesh`/`.skeleton` to `.blend` and export back via glTF 2.0 (preserving `Scene.material`, normals, and linear action keyframes) using Blender 4.5+:
  ```sh
  blender --background --factory-startup --python tools/mesh/ogre_to_blend.py -- --ocd planet/Objects.ocd/Structures.ocd/Windmill.ocd --out /tmp/windmill.blend
  python3 tools/mesh/export_asset.py /tmp/windmill.blend --out-dir planet/Objects.ocd/Structures.ocd/Windmill.ocd --skeleton-name Windmill.skeleton
  python3 tools/mesh/bake_and_export.py /tmp/cabin.blend --out-dir planet/Objects.ocd/Structures.ocd/WoodenCabin.ocd --collection 01_Remodel_Work --skeleton-name WoodenCabin.skeleton  # multi-object Diffuse+AO bake -> export_asset.py
  ```
- **CI regression suites**: `python3 tools/ci_scenarios.py build`, `python3 tools/ci_savegame.py build`, `python3 tools/ci_replay.py build`, `python3 tools/ci_network.py build`, and `ctest --test-dir build --output-on-failure`.

## Native scenario authoring

For OpenClonk scenarios (`.ocs`), maps, materials, C4Script, and custom objects (`.ocd`), start at [tools/scenario-authoring/AGENTS.md](tools/scenario-authoring/AGENTS.md) and read only the task routes you need.

## Menu design

For changes to menus, dialogs, context menus, ingame menus or native menu shells, follow [docs/menu-design.md](docs/menu-design.md). The shared Liquid Glass-inspired rules apply on Android, iOS/iPadOS and SailfishOS; keep the persistent HUD as a separate content layer. Also check the Android integration notes in [docs/android/menu-design.md](docs/android/menu-design.md), app translations, README/help text and the release notes/version whenever the visible behavior changes.
