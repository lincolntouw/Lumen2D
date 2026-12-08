# player/

**Lumen2DPlayer**, the runtime that exported games run on. It's built into
`bin/<Config>/runtime/` with its Qt DLLs. The editor copies that folder and renames the exe
when you export a game.

- `main.cpp`: finds the game folder (`<exe>/game` or the first command-line argument), reads
  `project.lumen` + `build.json`, and logs to `log.txt`.
- `PlayerWindow`: just a `GameView` filling the window.
- `DebugTools`: demo-build keybinds (see `../../docs/DEMO_BUILDS.md`).

Keep this app tiny: game behaviour belongs in `../core/`.
