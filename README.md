# Manual Gearbox for SnowRunner

A mod that adds a manual H-pattern gearbox to SnowRunner. It works on every truck and every gearbox in the game, from
the 3-speed scouts to the 12-speed HIB Billert. Press F8 in a truck to switch between the game's automatic gearbox and
the manual one. In manual, the gearbox widget turns into a shift gate drawn with the game's own symbols.

<p align="center">
  <img src="docs/screenshots/manual-1st-gear.png" width="250" alt="Manual gearbox widget in 1st gear, footer MANUAL 1/4">
  <img src="docs/screenshots/manual-3rd-gear.png" width="250" alt="Manual gearbox widget in 3rd gear, footer MANUAL 3/4">
  <img src="docs/screenshots/manual-low-plus.png" width="250" alt="Manual gearbox widget in L+, footer MANUAL L+">
</p>

Download: [latest release](https://github.com/MirceaStefoni/snowrunner-manual-gearbox/releases/latest) (Windows, Steam
version of the game).

## What it does

- Every gearbox can be driven as a manual. When you get in a truck, the mod reads the fitted gearbox. The gate gets
  the right number of gears (3 to 12) and only the ranges that gearbox has: R, H, L, L+ and L-.
- The layout is a normal H pattern. Odd gears are at the top and even gears at the bottom, with neutral on the middle
  line. R sits at the bottom of the last column, H above 1st gear, and the low ranges on the left.
- To shift, hold Shift and move the mouse. A white knob follows the mouse, but it can only slide along the lines, like
  a real lever. It snaps into a gear when you get close and stays there until you pull away. If you let go of Shift
  halfway along a line, it springs to the nearest gear or to neutral.
- The widget uses the game's circles, lines and font. It also plays the ring animation the game shows when you press
  Shift in automatic. The footer reads `MANUAL 3/4`, `MANUAL L+` and so on.
- L, L+ and L- are 1st gear with a different engine power level, the same values the game uses: 45%, 100% and 20%.
  Every other gear uses the power level the game's automatic gearbox had when you pressed F8.
- It only selects gears. There is no clutch, stalling or grinding.

## Automatic stays the default

With the mod installed, the game starts the way it always does: every truck drives with the stock automatic gearbox
and the stock widget. The mod does nothing to the gearbox until you press F8.

| Automatic (default) | Manual (after F8) |
| --- | --- |
| <img src="docs/screenshots/automatic-low-plus.png" width="300" alt="The game's own automatic gearbox widget in LOW+"> | <img src="docs/screenshots/manual-low-plus.png" width="300" alt="The manual gearbox widget in L+"> |

- F8 switches the current truck to manual. You stay in the gear you were in, so the truck doesn't jerk.
- F8 again goes back to automatic. If you were in R or N, the game keeps that gear until you pick another one.
- The choice carries over when you switch trucks. Manual stays on until you press F8 again.
- While manual is on, the game's own gear controls are ignored, so the two can't fight over the gearbox. That includes
  its Shift + mouse selector.
- Set `StartInManual=1` in `ManualGearbox.ini` if you want manual every time the game starts.

The mod doesn't add anything to the garage, and it doesn't change your saves or the game's files. If a game update
changes something the mod depends on, the game keeps the stock automatic gearbox. The log then says what was missing.

## Install

1. Download `ManualGearbox-<version>.zip` from the
   [latest release](https://github.com/MirceaStefoni/snowrunner-manual-gearbox/releases/latest).
2. In Steam, right-click SnowRunner, then Manage > Browse local files.
3. Open the `Sources\Bin` folder, the one that contains `SnowRunner.exe`. On a default Steam install that is
   `C:\Program Files (x86)\Steam\steamapps\common\SnowRunner\Sources\Bin`.
4. Copy `dinput8.dll` and `ManualGearbox.ini` from the zip into that folder.
5. Start the game. The first start after installing, or after a game update, takes a few extra seconds while the mod
   prepares its HUD.
6. Get in a truck and press F8.

To uninstall, delete `dinput8.dll` and `ManualGearbox.ini` from `Sources\Bin`. You can also delete
`%LOCALAPPDATA%\SnowRunnerManualGearbox`, which only holds the log and the HUD cache.

Only download the mod from this repository's releases page. The zip contains a DLL that the game loads, so a copy from
anywhere else could contain anything.

Tested with the Steam version `1.907887.SNOW_DLC_19` on Windows 11.

## Controls

| Input | How to shift | Status |
| --- | --- | --- |
| Mouse | Hold Shift and move the mouse along the gate | ✅ Tested |
| Keyboard | Hold Shift and use the arrow keys. Shift + Page Up / Page Down steps one gear up or down | ⚠️ Not tested |
| Xbox-style controller | Hold LB and use the right stick. LB + D-pad up / down steps one gear up or down | ⚠️ Not tested |
| Wheel with H-shifter | Shifter positions 1-6 and R. Paddles step one gear. Hold the lever button and use the D-pad for H, L, L+ and L- | ⚠️ Not tested |

So far only the mouse has been tested in game. The code for the other inputs is there, and it uses the same gate and
gear logic, but nobody has driven with them yet. If you try one, please open an issue and say how it went.

Logitech G29, G920 and G923 are recognised automatically. For other wheels, set `Device` and the button numbers in the
`[Wheel]` section of `ManualGearbox.ini`. The log lists every connected controller with its name and GUID, so you can
copy them from there.

Moving the lever into a slot the fitted gearbox doesn't have does nothing. For example, H on a gearbox without a high
range.

## Settings

All settings are in `ManualGearbox.ini`, next to `dinput8.dll`. The file has comments for the less obvious values.

| Section | What you can change |
| --- | --- |
| `[General]` | `StartInManual=1` to start in manual, `ToggleKey` to use another key than F8 |
| `[Keyboard]` | The lever key (Shift), the movement keys and the step keys |
| `[Mouse]` | `Sensitivity` in percent, and `SnapRadius`: how close the knob has to get before it snaps into a gear |
| `[Controller]` | Lever button, step buttons, stick deadzone, which controller to use |
| `[Wheel]` | Device and button numbers |

Keys are Windows virtual-key codes and controller buttons are XInput masks. The ini lists the common ones.

## Troubleshooting

The log is at `%LOCALAPPDATA%\SnowRunnerManualGearbox\ManualGearbox.log`. Paste that path into the Explorer address bar
to open it.

| Problem | What to check |
| --- | --- |
| There is no log file | `dinput8.dll` is not in the same folder as `SnowRunner.exe`. |
| The log says "not supported yet" | A game update changed the gearbox code. The game keeps the stock gearbox. |
| The log says "Game HUD left unchanged" | A game update changed the HUD. The game keeps the stock widget. |
| The knob moves too fast or too slow | Change `Sensitivity` under `[Mouse]`. |
| Gears are hard to hit, or the knob snaps into the wrong one | Change `SnapRadius` under `[Mouse]`. |

When you open an issue, attach the log. It shows which game functions and HUD parts the mod found, the gearbox of the
truck you drove and every gear change.

## How it works

`dinput8.dll` is a proxy. SnowRunner loads it from its own folder instead of the Windows copy, and the proxy forwards
every DirectInput call to the real DLL in `System32`. On top of that it does four jobs.

It hooks the game's gearbox functions: shift, automatic mode, power level and current truck. They are found by byte
pattern after the game starts, because the exe is encrypted on disk and changes with every update. While manual is on,
the mod blocks the game's own shift calls and makes its own.

When the game opens `preload\paks\client\gfx.pak`, the mod hands it a cached copy instead. In that copy the HUD movie
has an extra ActionScript class that draws the manual gate inside the game's gearbox container. The original pak is
never written, and the cached copy is rebuilt when the game updates.

The HUD class and the DLL talk through small text files in `%LOCALAPPDATA%\SnowRunnerManualGearbox`. The HUD asks for
the state every 15 ms or so. It also tells the DLL which parts of the stock widget are visible, which is how the mod
knows whether the truck has H, L+ or L-.

Mouse movement is read from the game's own DirectInput mouse, so every count arrives no matter the frame rate.
Keyboard, XInput and DirectInput wheels are read on a background thread, which also moves the knob and changes gear
every 4 ms.

## Building from source

You need Windows x64, [MinGW-w64](https://winlibs.com/) GCC 13 or newer with CMake and Ninja, and Python 3.10 or newer.

```powershell
.\build.ps1
```

This builds `build\dinput8.dll` and `build\gearbox_lab.exe`, then packs `dist\ManualGearbox-<version>.zip`. The first
build downloads FFDec and a Java runtime into `.tools\` and checks them against pinned SHA-256 hashes. They are used to
compile the HUD code in `hud\ManualGearboxHud.as`.

| Path | Contents |
| --- | --- |
| `src/` | The DLL: proxy exports, game hooks, gearbox logic, shift gate, input, HUD patching |
| `hud/` | The ActionScript HUD widget and its layout numbers |
| `lab/` | Gearbox lab, a desktop tool for testing the shift gate without the game |
| `tools/` | HUD compiler wrapper and release packager |
| `vendor/` | MinHook and Miniz |

The gearbox lab (`build\gearbox_lab.exe`) runs the same gate code as the DLL, with the same raw mouse counts the
game sees. It can show all 20 gearbox layouts found in the game. Hold Shift or the left mouse button to shift. `-` and `+` change the
sensitivity, `[` and `]` the snap radius, Tab switches gearbox, and S saves the values to `ManualGearbox.ini`.

## Credits

The game function signatures and structure offsets come from two MIT-licensed projects:
[SMT](https://github.com/drafty46/SMT) by drafty46 and
[Snowrunner-Manual-Gearbox-Mod](https://github.com/Ferrster/Snowrunner-Manual-Gearbox-Mod) by Ferrster. The DLL uses
[MinHook](https://github.com/TsudaKageyu/minhook) and [Miniz](https://github.com/richgel999/miniz). Full license texts
are listed in [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).

## License

[MIT](LICENSE). The mod is provided as is, without warranty. SnowRunner is a trademark of its owners. This is an
unofficial fan project and is not affiliated with or endorsed by the game's developer or publisher.
