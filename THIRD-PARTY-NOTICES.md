# Third-party notices

## Linked into dinput8.dll

| Component | Version | License | File |
| --- | --- | --- | --- |
| [MinHook](https://github.com/TsudaKageyu/minhook) | 1.3.4 | BSD 2-Clause (includes Hacker Disassembler Engine notice) | `vendor/minhook/LICENSE.txt` |
| [Miniz](https://github.com/richgel999/miniz) | 3.1.2 | MIT | `vendor/miniz/LICENSE` |
| GCC runtime (libgcc, libstdc++) | 15.2 | GPL 3 with the GCC Runtime Library Exception | `licenses/GCC-COPYING3`, `licenses/GCC-COPYING.RUNTIME` |
| MinGW-w64 runtime and winpthreads | | MinGW-w64 and MIT/BSD notices | `licenses/MinGW-w64-COPYING`, `licenses/Winpthreads-COPYING` |

## Research credits

The game function signatures and structure offsets come from these MIT-licensed projects:

- [SMT](https://github.com/drafty46/SMT) by drafty46: `licenses/SMT-LICENSE.txt`
- [Snowrunner-Manual-Gearbox-Mod](https://github.com/Ferrster/Snowrunner-Manual-Gearbox-Mod) by Ferrster: `licenses/Ferrster-LICENSE.txt`

## Build tools (not redistributed)

- [JPEXS Free Flash Decompiler](https://github.com/jindrapetrik/jpexs-decompiler) 26.3.0 compiles `hud/ManualGearboxHud.as` at build time.
- [Eclipse Temurin](https://adoptium.net/) JRE 17 runs it.

## SnowRunner

SnowRunner and its assets belong to their owners. This project ships none of them: the mod reads the player's own installed
HUD at run time and adds its own compiled code to a private copy in `%LOCALAPPDATA%`.
