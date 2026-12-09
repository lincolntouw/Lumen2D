# Exporting games (.exe)

**Build > Build Game...** (Ctrl+Shift+B) or **Build > Build Demo...** (Ctrl+Alt+B).

The default output folder is `<project>/builds/<Game Name>` or `<Game Name> (Demo)`.

**Icon:** pick any image in the dialog's **Icon** row (or set **Icon** in the project's
properties). It becomes the `.exe`'s icon in Explorer and the game window's icon. Square images
of 256×256 or bigger look best; others are centred with transparent edges. An image from outside
the project is copied into `assets/` first, and the choice is saved as `"icon"` in `project.lumen`.
Explorer caches icons, so if an old build folder still shows the old icon, it usually updates
after a moment or after renaming the folder.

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

The build runs in the background, so you can keep working. The status bar shows what it's
doing (copying the player, copying game files, ...), how many files are done, and a **Cancel**
button (x). A cancelled build deletes its half-copied folder. The bar flashes green when the
build succeeds and red if it fails or is cancelled; failures are explained in Output. Closing
the editor during a build cancels it. Only one build runs at a time.

Code: `src/editor/build/GameBuilder.cpp` (the export) and `BuildTask.cpp` (worker thread +
progress bar).

## Safety

A rebuild **replaces** the output folder, but only if that folder has the `.lumen-build`
marker from a previous build (written as soon as a build starts, so even a failed build's
folder can be replaced next time). Lumen2D refuses to build into a non-empty folder it didn't create,
and into the project folder or one of its parents.

## Testing without exporting

- **F5 (Play)**: runs in the editor's Viewport.
- **Run > Run in Player Window (Demo Mode)** (Ctrl+Shift+F5): runs the real player exe on your
  project folder, with demo keybinds. This is the closest thing to an exported game.
- **Run > Run Last Build** (Ctrl+F5).

## Ideas for later

Packing `game/` into one archive, exe version info, and an installer.
