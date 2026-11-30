# EvilWithinFix

A fix for the Steam version of **The Evil Within** that adds ultrawide support, an FOV setting and lets you tone down the camera shake.

## Features

- **Ultrawide:** corrects the aspect ratio on screens wider than 16:9 and removes the black bars in cutscenes.
- **Camera sway:** scales or removes the camera sway while standing, walking and sprinting.
- **Scene shake:** scales or removes the extra handheld-camera shake the game adds in certain scenes.
- **FOV:** widens or narrows the field of view.
- **Borderless fullscreen:** alt-tab and switching monitors no longer minimize the game.
- **Tweaks:** developer console, intro video skip, 4x anisotropic filtering, vsync/framelock, post-processing toggle and mouse smoothing, all set from one ini instead of launch options.

The camera and FOV settings apply live: save the ini while the game runs and the change takes effect within a second.

## Installation

1. Download the latest release.
2. Extract `EvilWithinFix.asi`, `EvilWithinFix.ini` and `winmm.dll` into the game folder, next to `EvilWithin.exe`.
3. Adjust `EvilWithinFix.ini` to your liking.

### Linux / Steam Deck (Proton)

Also add this to the game's Steam launch options so Proton loads the included `winmm.dll`:

```
WINEDLLOVERRIDES="winmm=n,b" %command%
```

## Configuration

Every option in `EvilWithinFix.ini`, the defaults:

| Section | Option | Default | Effect |
| --- | --- | --- | --- |
| Display | `Borderless` | 1 | Borderless fullscreen window |
| Ultrawide | `Enabled` | 1 | Aspect ratio fix |
| Ultrawide | `Width` / `Height` | 0 | 0 = use the monitor's resolution |
| Ultrawide | `RemoveCutsceneBars` | 1 | No black bars in cutscenes |
| Camera | `CameraSway` | 0.5 | 1 = game default, 0 = off |
| Camera | `SceneShake` | 1 | 1 = game default, 0 = off |
| FOV | `Scale` | 1 | 1.2 = 20% wider |
| Tweaks | `Console` | 1 | Developer console on the Insert key |
| Tweaks | `SkipIntroVideo` | 1 | Skip the video before the main menu |
| Tweaks | `Anisotropy` | 4 | Engine maximum |
| Tweaks | `VSync` | 1 | 0 = vsync off and no 30/60 FPS framelock |
| Tweaks | `SkipGlare` | 1 | Post processing off, much more FPS |
| Tweaks | `MouseSmoothing` | 0 | Direct mouse input |
| Console | `ExtraArgs` | | Any other console commands, e.g. `+r_lensflare 0` |

Unlocking the framerate (`VSync=0`) can make enemy attacks drain health slightly faster.

## Troubleshooting

The fix writes `EvilWithinFix.log` next to the game exe. Each feature logs whether it was applied; a "not found" line means your game version differs from the one the fix was made for.

## Building

Requires [Zig](https://ziglang.org) (used as a cross-compiler) and the GitHub CLI to fetch the ASI loader:

```sh
./build.sh
```

The output lands in `dist/`.

## Credits

- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) by ThirteenAG, which loads the fix.
- [SUWSF](https://github.com/PhantomGamers/SUWSF) by PhantomGamers, whose aspect ratio patch the ultrawide fix is based on.
- [Steamless](https://github.com/atom0s/Steamless) by atom0s, used to analyse the game executable.
- The Steam community guide that documented the console commands in `[Tweaks]`.

## License

MIT, see [LICENSE](LICENSE).
