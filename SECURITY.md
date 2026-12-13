# Security

The mod is a DLL that SnowRunner loads, so a modified copy could run any code on your PC. Only download it from the
[releases page](https://github.com/MirceaStefoni/snowrunner-manual-gearbox/releases) of this repository. Each release
lists the SHA-256 hash of its zip. You can check a download in PowerShell:

```powershell
Get-FileHash .\ManualGearbox-1.0.0.zip -Algorithm SHA256
```

If you find a security problem in the mod, or a copy of it with changed files being shared somewhere, please report it
privately through [Report a vulnerability](https://github.com/MirceaStefoni/snowrunner-manual-gearbox/security/advisories/new)
instead of opening a public issue.
