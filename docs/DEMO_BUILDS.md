# Demo builds

A demo build is a normal export with `"demo": true` in `game/build.json`. The player then:

- adds `[DEMO BUILD]` to the window title and a small watermark,
- enables the debug keybinds below.

Release builds have none of this.

## Debug keybinds

| Keys | Action |
|---|---|
| **F1** | Show the list of debug keys |
| **Ctrl+1** | Pop out the **Output** window (print / warn / errors since startup) |
| **Ctrl+2** | **Live Explorer**: every entity (as a tree) and its live properties, which you can edit; pause the game from it |
| **Ctrl+3** | FPS / entity count / time overlay, plus **physics outlines**: collision boxes (green solid, purple anchored, orange moving, grey asleep, dashed = not solid), velocity lines, an on-ground dot, joints, contact points with their normals (red) and the raycasts scripts made that frame (pink: solid up to the hit, with its normal; dashed if it missed). Also in Studio: View > Physics Outlines |
| **Ctrl+4** | **Command Bar**: type one line of Luau and press Enter to run it in the game (`world.find("Player").x = 100`, `print(#world.all())`). Expressions show their value; Up/Down recalls earlier lines |
| **Ctrl+P** | Pause / resume |
| **Ctrl+R** | Restart the game |

The keys work even while a debug window has focus.

## Forcing demo mode

`Lumen2DPlayer.exe <project folder> --demo` or `"My Game.exe" --demo`. The editor's
**Run > Run in Player Window (Demo Mode)** does this for you.

## Adding a keybind

1. In `src/player/DebugTools.cpp`, add `bind("Ctrl+4", &DebugTools::myThing);` in the
   constructor and implement `myThing` (declare it in `DebugTools.h`).
2. Add it to the `kHelp` text in the same file.
3. Add it to the table above, and to the hint in `src/editor/build/BuildDialog.cpp`.
