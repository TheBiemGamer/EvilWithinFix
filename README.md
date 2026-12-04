<div align="center">

# EvilWithinFix

Ultrawide and quality-of-life fixes for the Steam version of **The Evil Within**.

[![Latest release](https://img.shields.io/github/v/release/TheBiemGamer/EvilWithinFix)](https://github.com/TheBiemGamer/EvilWithinFix/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/TheBiemGamer/EvilWithinFix/total)](https://github.com/TheBiemGamer/EvilWithinFix/releases)
[![License: MIT](https://img.shields.io/github/license/TheBiemGamer/EvilWithinFix)](LICENSE)

</div>

![Gameplay at 3440x1440. Top: the game without the fix, a 16:9 image with black bars at the sides. Bottom: with EvilWithinFix, the full 21:9 width.](docs/gameplay-comparison.jpg)

## Features

- **Ultrawide:** the full width of 21:9 and wider screens, in gameplay and cutscenes, without black bars.
- **Borderless fullscreen** on your primary monitor.
- **Less camera sway** while walking and running, or none at all.
- **FOV setting** that applies live while you play.
- **Mouse fixes:** an aim speed setting, and a menu cursor that moves freely.
- **Fast startup** (optional): from the logo screen straight to the menu.
- **Works with [TEW_Tweaks](#works-with-tew_tweaks):** both mods run side by side.

## Install

1. Download the zip from the [latest release](https://github.com/TheBiemGamer/EvilWithinFix/releases/latest).
2. Extract `EvilWithinFix.asi`, `dinput8.dll` and `EvilWithinFix.ini` into the game folder, next to `EvilWithin.exe`.
3. On Linux or Steam Deck, add this to the game's launch options in Steam:

   ```
   WINEDLLOVERRIDES="dinput8=n,b" %command%
   ```

> [!IMPORTANT]
> Updating from 1.3 or older? Delete the old `winmm.dll` from the game folder and replace any `winmm` launch option with the one above.

## Works with TEW_Tweaks

[TEW_Tweaks](https://github.com/andrewRCr/tew-tweaks) by andrewRCr runs together with this fix. It gives more stamina, as in the game's newer MS Store version, and stops enemy grabs from draining health faster above 30 FPS. Without the black bars, it also moves the HUD to a natural height and lets the sniper scope fill the screen. Use version 1.1 or newer; both mods share the same `dinput8.dll`.

> [!TIP]
> Both mods can widen the field of view, and the two multiply. Set `fov` and `aim_fov` to `0` under `[fov]` in `TEW_Tweaks.ini`, or keep `[FOV] Scale` at `1` here.

## Configuration

All settings are in `EvilWithinFix.ini`. Camera, FOV and mouse settings apply as soon as you save the file; the others apply the next time the game starts.

### Display

| Option | Default | What it does |
| --- | --- | --- |
| `[Display] Borderless` | `1` | Borderless fullscreen window on the primary monitor. With `0`, turn on Fullscreen in the game menu. |
| `[Ultrawide] Enabled` | `1` | Corrects the aspect ratio on screens wider than 16:9. |
| `[Ultrawide] Width`, `Height` | `0` | The resolution for the aspect ratio. With either at `0`, the fix uses the main monitor's resolution. |
| `[Ultrawide] RemoveCutsceneBars` | `1` | Removes the black bars in cutscenes. Needs `Enabled` at `1`. The bars come back for the binoculars and sniper scope, which need them. |

### Camera and mouse

| Option | Default | What it does |
| --- | --- | --- |
| `[Camera] CameraSway` | `0.5` | Camera sway while you stand, walk and run. `1` is the game's sway, `0` turns it off. |
| `[Camera] SceneShake` | `1` | Handheld-camera shake in some scenes. `1` is the game's shake, `0` turns it off. |
| `[FOV] Scale` | `1` | Field of view multiplier. `1` is the game's view; `1.2` is wider. |
| `[Mouse] AimSensitivity` | `0` | Mouse speed while aiming, compared to normal. `1` is the same speed; `0` keeps the game's own aim speed, 0.35 × normal. Zoomed views stay slower in the same ratio. |
| `[Mouse] FixMenuCursor` | `1` | Lets the menu cursor move freely instead of sticking to one axis. |

![The same spot at FOV Scale 1.0 (top) and 1.2 (bottom).](docs/fov-comparison.jpg)

### Engine settings

These apply when the game starts. The game saves the other settings in this table in its own config, so an empty value keeps the last saved setting.

| Option | Default | What it does |
| --- | --- | --- |
| `[Tweaks] FastStartup` | `0` | Goes from the logo screen straight to the menu, and skips the photosensitivity warning, "press any key" and the "Loading Profile Data" dialog. |
| `[Tweaks] Console` | `1` | Developer console, opened with <kbd>Insert</kbd>. |
| `[Tweaks] SkipIntroVideo` | `1` | Skips the video before the main menu. |
| `[Tweaks] Anisotropy` | `4` | Anisotropic filtering. `4` is the engine's maximum. |
| `[Tweaks] VSync` | `1` | `0` turns off vsync and the 30/60 FPS frame lock. Above 30 FPS, enemy grabs drain health faster; [TEW_Tweaks](#works-with-tew_tweaks) fixes that. |
| `[Tweaks] SkipGlare` | `0` | `1` turns off glare and bloom, for higher FPS and a flatter image. |
| `[Console] ExtraArgs` | empty | Extra console commands for startup, such as `+r_lensflare 0`. They run last, so they win over the settings above. |

## Troubleshooting

The fix writes `EvilWithinFix.log` next to the game exe, unless `[General] Log` is `0`. Add the log when you [report a problem](https://github.com/TheBiemGamer/EvilWithinFix/issues).

- **No log, with `Log` on:** the fix did not load, or could not write the log. Check that the three files sit next to `EvilWithin.exe`, and on Linux, check the launch option.
- **`ERROR` line:** names a fix that did not go in.
- **`Ready` line:** when both numbers match, such as `Ready: 10 of 10 hooks`, all expected hooks went in.
- **`WARN` line about an untested game build:** some fixes may not work on your game build.

## Tested

Version 1.5 was tested in play on the last Steam update (build 5566C3D1), on Linux with Proton-CachyOS 11.0 at 3440x1440, together with TEW_Tweaks 1.1. It was not played on Windows or on versions from other stores.

## Building

<details>
<summary>Build and test from source</summary>

Building needs [Zig](https://ziglang.org) and Python 3, on Linux or Windows. The script downloads safetyhook, inipp and Ultimate ASI Loader at fixed versions and checks their hashes. The files go to `dist/`.

```sh
python3 build.py        # on Windows: py build.py
python3 tests/run.py    # on Windows: py tests\run.py
```

The tests are Windows programs, so on Linux they need Wine. Add `--game` with a copy of `EvilWithin.exe` decrypted by [Steamless](https://github.com/atom0s/Steamless) to check where each hook installs in the real game.

To make a release, run `python3 release.py 1.5.0`. It writes a notes template on the first run, then uploads a draft release to GitHub.

</details>

## Credits

- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) by ThirteenAG loads the fix (included as `dinput8.dll`).
- [safetyhook](https://github.com/cursey/safetyhook) by cursey, with [Zydis](https://github.com/zyantific/zydis) by zyantific, makes the code hooks.
- [inipp](https://github.com/mcmtroffaes/inipp) by Matthias C. M. Troffaes reads the ini file.
- The ultrawide fix is based on [SUWSF](https://github.com/PhantomGamers/SUWSF) by PhantomGamers and its [The Evil Within patch](https://github.com/santerus349/SUWSF-Patches/releases/tag/TEW) by santerus349.
- [Steamless](https://github.com/atom0s/Steamless) by atom0s helped analyze the game exe.
- A Steam community guide documented the console commands in `[Tweaks]`.

MIT license, see [LICENSE](LICENSE).
