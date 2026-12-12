# Manual Gearbox for SnowRunner

Drive any truck in SnowRunner with a manual H-pattern gearbox. Every gearbox you own works as a manual: the mod reads the
fitted gearbox from the game, so the number of gears and the ranges it has (R, H, L, L+, L−) always match the truck.
Nothing new appears in the garage and your saves are untouched.

The gearbox widget keeps the game's own look, using the same symbols, lines, font and footer, laid out as a shift gate:

<p align="center"><img src="docs/hud-concept.png" alt="Manual gearbox HUD concept: L with + and − on the left, H above first gear, odd gears up, even gears down, R at the bottom of the last column, footer MANUAL 1/5" width="420"></p>

- Odd gears up, even gears down, neutral on the middle rail.
- Reverse at the bottom of the last column.
- High (H) above first gear.
- Low (L) on the left, with L+ above it and L− below when the gearbox has them.
- The footer shows `MANUAL <gear>/<gears>`.

## Download

Get `ManualGearbox-<version>.zip` from the [latest release](https://github.com/MirceaStefoni/snowrunner-manual-gearbox/releases/latest).

## Install

1. In Steam, right-click **SnowRunner** > **Manage** > **Browse local files**.
2. Open `Sources\Bin`, the folder that contains `SnowRunner.exe`.
3. Copy `dinput8.dll` and `ManualGearbox.ini` from the zip into that folder.
4. Start the game. The first start after installing, or after a game update, takes a few extra seconds while the mod prepares
   its HUD.
5. Get in a truck and press **F8** to switch to the manual gearbox.

To uninstall, delete `dinput8.dll` and `ManualGearbox.ini` from `Sources\Bin`. You can also delete
`%LOCALAPPDATA%\SnowRunnerManualGearbox`, which only holds the log and the HUD cache.

Tested with the Steam version `1.907887.SNOW_DLC_19` on Windows 11.

## Controls

| Input | How to shift | Status |
| --- | --- | --- |
| Mouse | Hold **Shift** and move the mouse to push the lever through the gate | Tested |
| Keyboard | Hold **Shift** and use the **arrow keys**. **Shift + Page Up / Page Down** steps one gear up or down | Not tested |
| Xbox-style controller | Hold **LB** and use the **right stick**. **LB + D-pad up / down** steps one gear up or down | Not tested |
| Wheel with H-shifter | Use the shifter positions 1–6 and R. The paddles step one gear up or down. Hold the lever button and use the D-pad for H, L, L+ and L− | Not tested |

Trucks start with the game's stock automatic gearbox. Press **F8** to switch to manual, and F8 again to go back. To start in
manual every time, set `StartInManual=1` in `ManualGearbox.ini`.

Logitech G29, G920 and G923 are recognised automatically. For any other wheel, set `Device` and the button numbers in the
`[Wheel]` section of `ManualGearbox.ini`. The log lists every connected controller with its name and GUID.

The game's own gearbox controls are ignored while the manual gearbox is on. Moving the lever into a gate the fitted gearbox
doesn't have (for example H on a gearbox without high range) does nothing.

## Settings

All settings live in `ManualGearbox.ini` next to `dinput8.dll`:

- **[General]**: `StartInManual=1` starts in manual instead of automatic. `ToggleKey` changes the F8 toggle.
- **[Keyboard]**: the lever key, the movement keys and the step keys.
- **[Mouse]**: `Sensitivity` in percent. Raise it if the lever feels slow, lower it if it jumps past gears.
- **[Controller]**: the lever button, step buttons, deadzone and which controller to use.
- **[Wheel]**: the device and its button numbers.

Key codes are Windows virtual-key codes, and controller buttons are XInput masks. The ini file lists the common values.

## Game updates

The mod finds what it needs at run time instead of relying on one exact game build:

- It looks up the game's gearbox functions by byte pattern after the game starts.
- It adds its HUD code to whatever HUD the installed game ships.

If an update changes something the mod depends on, the game runs normally with the stock automatic gearbox. The log then
says which part was not found. Please open an issue with the log attached.

## Troubleshooting

The log is at `%LOCALAPPDATA%\SnowRunnerManualGearbox\ManualGearbox.log`. Paste that path into the Explorer address bar to
open it.

| Problem | What to check |
| --- | --- |
| No log file | `dinput8.dll` is not in the same folder as `SnowRunner.exe`. |
| Log says *not supported yet* | A game update changed the gearbox code. The game keeps the stock gearbox. |
| Log says *Game HUD left unchanged* | A game update changed the HUD. The game keeps the stock widget. |
| The lever moves too fast or too slow | Change `Sensitivity` under `[Mouse]`. |

## Building from source

You need Windows x64, [MinGW-w64](https://winlibs.com/) GCC 13 or newer with CMake and Ninja, and Python 3.10 or newer.

```powershell
.\build.ps1
```

The script builds `build\dinput8.dll` and packs `dist\ManualGearbox-<version>.zip`. The first build downloads FFDec and a Java
runtime into `.tools\`, checking them against pinned SHA-256 hashes, to compile the HUD code in `hud\ManualGearboxHud.as`.

| Path | Contents |
| --- | --- |
| `src/` | The DLL: proxy exports, game hooks, gearbox logic, shift gate, input, HUD patching |
| `hud/` | The ActionScript HUD widget and its layout numbers |
| `tools/` | HUD compiler wrapper and release packager |
| `vendor/` | MinHook and Miniz |

## How it works

`dinput8.dll` is a proxy: SnowRunner loads it from its own folder, and it passes every DirectInput call on to the real
Windows DLL. The proxy also does four things:

- **Gear changes.** It hooks the game's gearbox functions (shift, automatic, power coefficient, current vehicle) and drives
  them from the shift gate.
- **HUD.** When the game opens `gfx.pak`, it hands the game a cached copy whose HUD movie also contains the manual gearbox
  widget. The original file is never written.
- **HUD link.** The widget and the DLL talk through a small state file in `%LOCALAPPDATA%\SnowRunnerManualGearbox`.
- **Input.** Keyboard, raw mouse, XInput and DirectInput are read on a background thread. Gear changes run on the game's own
  thread.

## Credits

- [SMT](https://github.com/drafty46/SMT) by drafty46 and
  [Snowrunner-Manual-Gearbox-Mod](https://github.com/Ferrster/Snowrunner-Manual-Gearbox-Mod) by Ferrster, both MIT, for the
  game function signatures and structures.
- [MinHook](https://github.com/TsudaKageyu/minhook) and [Miniz](https://github.com/richgel999/miniz).

See [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).

## License

[MIT](LICENSE). SnowRunner is a trademark of its owners. This is an unofficial fan mod and is not affiliated with or endorsed
by them.
