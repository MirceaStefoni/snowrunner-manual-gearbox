import argparse
import re
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

LICENSES = {
    "LICENSE": "LICENSE.txt",
    "THIRD-PARTY-NOTICES.md": "licenses/THIRD-PARTY-NOTICES.md",
    "vendor/minhook/LICENSE.txt": "licenses/MinHook-LICENSE.txt",
    "vendor/miniz/LICENSE": "licenses/Miniz-LICENSE.txt",
    "licenses/SMT-LICENSE.txt": "licenses/SMT-LICENSE.txt",
    "licenses/Ferrster-LICENSE.txt": "licenses/Ferrster-LICENSE.txt",
    "licenses/GCC-COPYING.RUNTIME": "licenses/GCC-COPYING.RUNTIME.txt",
    "licenses/GCC-COPYING3": "licenses/GCC-COPYING3.txt",
    "licenses/MinGW-w64-COPYING": "licenses/MinGW-w64-COPYING.txt",
    "licenses/Winpthreads-COPYING": "licenses/Winpthreads-COPYING.txt",
}

INSTALL = """Manual Gearbox for SnowRunner {version}

Install
1. Open the SnowRunner folder. In Steam: right-click SnowRunner > Manage > Browse local files.
2. Open Sources\\Bin, the folder that contains SnowRunner.exe.
   Default Steam path: C:\\Program Files (x86)\\Steam\\steamapps\\common\\SnowRunner\\Sources\\Bin
3. Copy dinput8.dll and ManualGearbox.ini into that folder.
4. Start the game. The first start after installing or after a game update takes a few extra seconds.

Drive
Trucks start with the stock automatic gearbox. Press F8 in a truck to switch to manual, and F8 again to go back.
In manual, hold Shift and move the mouse. The knob slides along the gate lines and snaps into the gears.
Set StartInManual=1 in ManualGearbox.ini to start in manual every time.
Sensitivity and SnapRadius under [Mouse] change how the knob feels.
Only mouse shifting has been tested. Keyboard, controller and wheel are in, but not tested yet.

Uninstall
Delete dinput8.dll and ManualGearbox.ini from Sources\\Bin.
You can also delete %LOCALAPPDATA%\\SnowRunnerManualGearbox (log and HUD cache).

Log
%LOCALAPPDATA%\\SnowRunnerManualGearbox\\ManualGearbox.log

Project page and bug reports: https://github.com/MirceaStefoni/snowrunner-manual-gearbox
"""


def version() -> str:
    text = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    match = re.search(r"project\(\s*ManualGearbox\s+VERSION\s+([0-9.]+)", text)
    if not match:
        raise SystemExit("Version not found in CMakeLists.txt")
    return match.group(1)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", default=str(ROOT / "build"))
    parser.add_argument("--out", default=str(ROOT / "dist"))
    args = parser.parse_args()

    current = version()
    dll = Path(args.build) / "dinput8.dll"
    if not dll.is_file():
        raise SystemExit(f"Missing {dll}; build first")
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    target = out / f"ManualGearbox-{current}.zip"

    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        archive.write(dll, "dinput8.dll")
        archive.write(ROOT / "ManualGearbox.ini", "ManualGearbox.ini")
        archive.writestr("INSTALL.txt", INSTALL.format(version=current).replace("\n", "\r\n"))
        for source, name in LICENSES.items():
            archive.write(ROOT / source, name)
    print(f"{target} ({target.stat().st_size // 1024} KB)")


if __name__ == "__main__":
    main()
