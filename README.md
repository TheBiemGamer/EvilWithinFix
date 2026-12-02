# EvilWithinFix

A fix for the Steam version of **The Evil Within**. It adds ultrawide support, borderless fullscreen and an FOV setting, and it reduces the camera sway.

![Gameplay at 3440x1440. Top: the game without the fix, a 16:9 image with black bars at the sides. Bottom: with EvilWithinFix, the full 21:9 width.](docs/gameplay-comparison.jpg)

## Features

- Correct ultrawide aspect ratio, without black bars in cutscenes
- Borderless fullscreen
- Adjustable FOV
- Adjustable mouse sensitivity while aiming
- A menu cursor that moves freely, instead of sticking to one axis
- Less camera sway, or none
- Console, intro skip, anisotropy, vsync and other tweaks from the ini

Camera, FOV and mouse changes apply while the game runs.

## Installation

1. Download the zip from the [latest release](https://github.com/TheBiemGamer/EvilWithinFix/releases/latest).
2. Extract `EvilWithinFix.asi`, `EvilWithinFix.ini` and `winmm.dll` into the game folder, next to `EvilWithin.exe`.
3. Change the settings in `EvilWithinFix.ini` if you want.

### Linux / Steam Deck (Proton)

Also add this to the game's Steam launch options so Proton loads the included `winmm.dll`:

```
WINEDLLOVERRIDES="winmm=n,b" %command%
```

## Configuration

The settings in `EvilWithinFix.ini` and their defaults:

| Section | Option | Default | Effect |
| --- | --- | --- | --- |
| Display | `Borderless` | 1 | Borderless fullscreen window |
| Ultrawide | `Enabled` | 1 | Corrects the aspect ratio |
| Ultrawide | `Width` / `Height` | 0 | 0 = the monitor's resolution |
| Ultrawide | `RemoveCutsceneBars` | 1 | No black bars in cutscenes |
| Camera | `CameraSway` | 0.5 | 1 = game default, 0 = off |
| Camera | `SceneShake` | 1 | 1 = game default, 0 = off |
| FOV | `Scale` | 1 | 1.2 = 20% wider |
| Mouse | `AimSensitivity` | 0 | Sensitivity while aiming, compared to normal: 1 = the same speed, 0 = game default (0.35) |
| Mouse | `FixMenuCursor` | 1 | Fixes the menu cursor sticking to one axis |
| Tweaks | `Console` | 1 | Developer console on the Insert key |
| Tweaks | `SkipIntroVideo` | 1 | Skip the video before the main menu |
| Tweaks | `Anisotropy` | 4 | 4x, the engine maximum |
| Tweaks | `VSync` | 1 | 0 = vsync off and no 30/60 FPS framelock |
| Tweaks | `SkipGlare` | 1 | Post processing off, higher FPS |
| Tweaks | `MouseSmoothing` | 0 | Direct mouse input |
| Console | `ExtraArgs` | | Any other console commands, e.g. `+r_lensflare 0` |

Unlocking the framerate (`VSync=0`) can make enemy attacks drain health slightly faster. [TEW_Tweaks](#other-mods) fixes this for enemy grabs.

The game saves the `[Tweaks]` values and the borderless window settings in its own config. An empty tweak keeps the last saved value. After `Borderless=0`, turn Fullscreen on in the game menu.

![The same spot at FOV Scale 1.0 (top) and 1.2 (bottom).](docs/fov-comparison.jpg)

## Other mods

[TEW_Tweaks](https://github.com/andrewRCr/tew-tweaks) by andrewRCr works alongside this fix. It adds more stamina, a grab health drain fix, more responsive shooting, a raised HUD and a full-screen sniper scope. Both mods were tested together with TEW_Tweaks 1.0 at 3440x1440, including its `toward_edge` and `fullscreen_scope` settings.

- Both mods can widen the field of view, and the two multiply. Set `fov` and `aim_fov` to 0 in `TEW_Tweaks.ini`, or keep `Scale` at 1 here.
- On Linux, Proton needs to load both DLLs:

```
WINEDLLOVERRIDES="winmm,dinput8=n,b" %command%
```

## Troubleshooting

The fix writes `EvilWithinFix.log` next to the game exe. Each feature logs whether it was applied. A "not found" line means the game version differs from the one the fix was made for.

## Building

Building needs [Zig](https://ziglang.org) as the cross-compiler, plus curl and unzip. The script downloads safetyhook, inipp and the ASI loader at fixed versions:

```sh
./build.sh
```

The files go to `dist/`, with the licenses of the included libraries in `THIRD-PARTY-NOTICES.txt`.

## Credits

- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) by ThirteenAG, which loads the fix.
- [safetyhook](https://github.com/cursey/safetyhook) by cursey, used for the code hooks, with [Zydis](https://github.com/zyantific/zydis) by zyantific.
- [inipp](https://github.com/mcmtroffaes/inipp) by Matthias C. M. Troffaes, which reads the ini file.
- [SUWSF](https://github.com/PhantomGamers/SUWSF) by PhantomGamers and the [The Evil Within patch](https://github.com/santerus349/SUWSF-Patches/releases/tag/TEW) for it by santerus349, which the ultrawide fix is based on.
- [Steamless](https://github.com/atom0s/Steamless) by atom0s, used to analyze the game executable.
- The Steam community guide that documented the console commands in `[Tweaks]`.

## License

MIT, see [LICENSE](LICENSE).
