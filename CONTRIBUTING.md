# Contributing

Bug reports and input test reports are the most useful help right now. Please use the issue forms and attach the log.

For code changes, open an issue first so we can agree on the change before you spend time on it. Then:

1. Fork the repository and make a branch.
2. Build with `.\build.ps1` (see the README for the toolchain).
3. Test in game, and in the gearbox lab if you changed the shift gate.
4. Open a pull request that says what you changed and how you tested it.

Code style: C++20, no comments in the code, names that explain themselves. Keep pull requests small and on one topic.
Don't add game files or anything extracted from them. The mod only patches the player's own installed files at run
time.
