# EvilWithinFix

A fix for the Steam version of **The Evil Within**. It adds ultrawide support, borderless fullscreen and an FOV setting, and it reduces the camera sway.

## Features

- Corrects the aspect ratio on screens wider than 16:9 and removes the black bars in cutscenes.
- Runs the game in a borderless window instead of exclusive fullscreen.
- Scales or removes the camera sway while standing, walking and sprinting.
- Scales or removes an extra handheld-camera shake that the game turns on in some scenes.
- Widens or narrows the field of view.
- Sets the developer console, intro video skip, anisotropic filtering, vsync, post processing and mouse smoothing from the ini instead of launch options.

The camera and FOV settings apply while the game runs. Save the ini and the change takes effect within a second.

## Installation

1. Download the latest release.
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
| Tweaks | `Console` | 1 | Developer console on the Insert key |
| Tweaks | `SkipIntroVideo` | 1 | Skip the video before the main menu |
| Tweaks | `Anisotropy` | 4 | 4x, the engine maximum |
| Tweaks | `VSync` | 1 | 0 = vsync off and no 30/60 FPS framelock |
| Tweaks | `SkipGlare` | 1 | Post processing off, higher FPS |
| Tweaks | `MouseSmoothing` | 0 | Direct mouse input |
| Console | `ExtraArgs` | | Any other console commands, e.g. `+r_lensflare 0` |

Unlocking the framerate (`VSync=0`) can make enemy attacks drain health slightly faster.

## Troubleshooting

The fix writes `EvilWithinFix.log` next to the game exe. Each feature logs whether it was applied. A "not found" line means the game version differs from the one the fix was made for.

## Building

Building needs [Zig](https://ziglang.org) as the cross-compiler and the GitHub CLI to download the ASI loader:

```sh
./build.sh
```

The files go to `dist/`.

## Credits

- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) by ThirteenAG, which loads the fix.
- [SUWSF](https://github.com/PhantomGamers/SUWSF) by PhantomGamers, whose aspect ratio patch the ultrawide fix is based on.
- [Steamless](https://github.com/atom0s/Steamless) by atom0s, used to analyze the game executable.
- The Steam community guide that documented the console commands in `[Tweaks]`.

## License

MIT, see [LICENSE](LICENSE).
