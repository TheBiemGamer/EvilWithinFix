# EvilWithinFix

A fix for the Steam version of **The Evil Within**. It adds ultrawide support, borderless fullscreen and an FOV setting, and it reduces the camera sway.

![Gameplay at 3440x1440. Top: the game without the fix, a 16:9 image with black bars at the sides. Bottom: with EvilWithinFix, the full 21:9 width.](docs/gameplay-comparison.jpg)

## Features

- Correct ultrawide aspect ratio, without black bars in cutscenes
- Borderless fullscreen
- Adjustable FOV
- Less camera sway or none
- Adjustable mouse sensitivity while aiming
- A menu cursor that moves freely, instead of sticking to one axis
- Console, intro skip, anisotropic filtering, vsync and other engine settings

Camera, FOV and mouse settings apply while the game runs: save the ini and they're reloaded.

## TEW_Tweaks

[TEW_Tweaks](https://github.com/andrewRCr/tew-tweaks) by andrewRCr is made to run together with this fix. It gives you more stamina, as in the game's newer MS Store version, and stops enemy grabs from draining your health faster above 30 FPS. Without the black bars, it also moves the HUD to a natural height and lets the sniper scope fill the screen. This fix works with TEW_Tweaks 1.1 and newer.

Both mods can widen the field of view, and the two multiply. Set `fov` and `aim_fov` to 0 in `TEW_Tweaks.ini`, or keep `Scale` at 1 here.

## Installation

1. Download the zip from the [latest release](https://github.com/TheBiemGamer/EvilWithinFix/releases/latest).
2. Extract `EvilWithinFix.asi`, `dinput8.dll` and `EvilWithinFix.ini` into the game folder, next to `EvilWithin.exe`.
3. Change the settings in `EvilWithinFix.ini` if you want.

When you update from an older version, delete `winmm.dll` from the game folder first. Versions 1.3.0 and 1.3.1 were a single `winmm.dll`. If it stays, the game shows a message and this version stays off.

The fix works on Windows, and on Linux and Steam Deck with Proton. It is made for the current Steam version; versions from other stores are not tested.

### Linux / Steam Deck (Proton)

Also add this to the game's Steam launch options so Proton loads the included `dinput8.dll`:

```
WINEDLLOVERRIDES="dinput8=n,b" %command%
```

If the launch options still have a `winmm` line from an older version, replace it with this one.

## Configuration

All settings are in `EvilWithinFix.ini` in the game folder. Settings marked "applies live" change as soon as you save the file. The others apply the next time the game starts.

### Display

| Option | Default | What it does |
| --- | --- | --- |
| `[Display] Borderless` | `1` | Borderless fullscreen window on the primary monitor. With `0`, turn on Fullscreen in the game menu. |
| `[Ultrawide] Enabled` | `1` | Corrects the aspect ratio on screens wider than 16:9. |
| `[Ultrawide] Width`, `Height` | `0` | The resolution for the aspect ratio. `0` uses the monitor's resolution. |
| `[Ultrawide] RemoveCutsceneBars` | `1` | Removes the black bars at the top and bottom of cutscenes. |

### Camera and mouse (applies live)

| Option | Default | What it does |
| --- | --- | --- |
| `[Camera] CameraSway` | `0.5` | Camera sway while you stand, walk and run. `1` is the game's sway, `0` turns it off. |
| `[Camera] SceneShake` | `1` | Extra handheld-camera shake in some scenes. `1` is the game's shake, `0` turns it off. |
| `[FOV] Scale` | `1` | Field of view multiplier. `1.2` is 20% wider. |
| `[Mouse] AimSensitivity` | `0` | Mouse speed while aiming, compared to normal. `1` is the same speed. `0` keeps the game's slowdown to 0.35. Zoomed views stay slower in the same ratio. |
| `[Mouse] FixMenuCursor` | `1` | Lets the menu cursor move freely instead of sticking to one axis. |

![The same spot at FOV Scale 1.0 (top) and 1.2 (bottom).](docs/fov-comparison.jpg)

### Engine settings

The game saves these in its own config, so an empty value keeps the last saved setting.

| Option | Default | What it does |
| --- | --- | --- |
| `[Tweaks] Console` | `1` | Developer console, opened with the Insert key. |
| `[Tweaks] SkipIntroVideo` | `1` | Skips the video before the main menu. |
| `[Tweaks] Anisotropy` | `4` | Anisotropic texture filtering. `4` is the engine's maximum. |
| `[Tweaks] VSync` | `1` | `0` turns off vsync and the 30/60 FPS frame lock. Above 30 FPS, enemy grabs drain health faster; [TEW_Tweaks](#tew_tweaks) fixes that. |
| `[Tweaks] SkipGlare` | `1` | Turns off post-processing (glare, bloom), for higher FPS and a flatter image. |
| `[Console] ExtraArgs` | empty | Other console commands to run at startup, for example `+r_lensflare 0`. |

## Tested

Version 1.4 was tested on the last Steam update of the game (build 5566C3D1), on Linux with Proton-CachyOS 11.0 at 3440x1440, together with TEW_Tweaks 1.1.

Every fix went in and ran during play: the ultrawide image without black bars in cutscenes, borderless fullscreen, camera sway, scene shake, FOV, aim sensitivity, the menu cursor and the sniper scope. The console, intro skip and the other engine settings applied at startup. Changes to `CameraSway` and `FOV.Scale` in the ini applied while the game ran.

TEW_Tweaks ran next to it with its HUD raise, full-screen scope, stamina and grab fix on, its own FOV off and `Scale` at 1.2 in this fix.

It was not tested on Windows.

## Troubleshooting

The fix writes `EvilWithinFix.log` next to the game exe. The `Ready` line shows how many hooks went in. A line that starts with `ERROR` names a fix that does not work. A `WARN` line at the top means your game build is not the tested one. Add the log when you report a problem.

## Building

Building needs [Zig](https://ziglang.org) as the cross-compiler and Python 3, on Linux or Windows. The script downloads safetyhook, inipp and Ultimate ASI Loader at fixed versions and checks their hashes:

```sh
python3 build.py    # on Windows: py build.py
```

The files go to `dist/`, with the licenses of the included libraries in `THIRD-PARTY-NOTICES.txt`.

To run the tests:

```sh
python3 tests/run.py --game path/to/EvilWithin.exe    # on Windows: py tests\run.py ...
```

The tests are Windows programs, so on Linux they need Wine. `--game` takes a copy of the game exe with its code decrypted by [Steamless](https://github.com/atom0s/Steamless), and checks every hook against the real game. Without it, those checks are skipped. GitHub Actions runs the tests on Windows for every pull request, without the game.

## Credits

- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) by ThirteenAG, which loads the fix (included as `dinput8.dll`).
- [safetyhook](https://github.com/cursey/safetyhook) by cursey, used for the code hooks, with [Zydis](https://github.com/zyantific/zydis) by zyantific.
- [inipp](https://github.com/mcmtroffaes/inipp) by Matthias C. M. Troffaes, which reads the ini file.
- [SUWSF](https://github.com/PhantomGamers/SUWSF) by PhantomGamers and the [The Evil Within patch](https://github.com/santerus349/SUWSF-Patches/releases/tag/TEW) for it by santerus349, which the ultrawide fix is based on.
- [Steamless](https://github.com/atom0s/Steamless) by atom0s, used to analyze the game executable.
- The Steam community guide that documented the console commands in `[Tweaks]`.

## License

MIT, see [LICENSE](LICENSE).
