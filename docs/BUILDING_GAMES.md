# Exporting games (.exe)

**Build > Build Game...** (Ctrl+Shift+B) or **Build > Build Demo...** (Ctrl+Alt+B).

The default output folder is `<project>/builds/<Game Name>` or `<Game Name> (Demo)`.

## What you get

```
builds/My Game/
├─ My Game.exe          <- double-click to play
├─ Qt6Core.dll, Qt6Gui.dll, Qt6Widgets.dll, platforms/, styles/ ...
├─ vcruntime140.dll, msvcp140.dll ...   (so it runs without installing anything)
├─ game/                <- a copy of your project
│  ├─ project.lumen
│  ├─ build.json        <- { "demo": false, "engineVersion": ..., "builtAt": ... }
│  ├─ scripts/ ...
│  └─ assets/ ...
├─ log.txt              <- created when the game runs: print/warn/errors
└─ .lumen-build         <- marker, see below
```

Zip the whole folder to share it.

## How it works

`My Game.exe` is a renamed copy of `Lumen2DPlayer.exe` from the editor's `runtime/` folder. On
start it loads `game/project.lumen` and runs the main script, using the same `core` code as the
editor's Play.

Code: `src/editor/build/GameBuilder.cpp`.

## Safety

A rebuild **replaces** the output folder, but only if that folder has the `.lumen-build`
marker from a previous build. Lumen2D refuses to build into a non-empty folder it didn't create,
and into the project folder or one of its parents.

## Testing without exporting

- **F5 (Play)**: runs in the editor's Viewport.
- **Run > Run in Player Window (Demo Mode)** (Ctrl+Shift+F5): runs the real player exe on your
  project folder, with demo keybinds. This is the closest thing to an exported game.
- **Run > Run Last Build** (Ctrl+F5).

## Ideas for later

Packing `game/` into one archive, a custom exe icon and version info, an installer, and
building on a background thread so big projects don't block the editor.
