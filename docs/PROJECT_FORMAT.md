# Project format

A project is just a folder:

```
My Game/
├─ project.lumen        project settings (JSON)
├─ scripts/
│  ├─ main.luau         entry point
│  └─ utils.luau
├─ scenes/              .scene files made in the scene editor (optional)
├─ assets/              images, sounds, ...
├─ types/
│  └─ lumen.d.luau      API type definitions (for VS Code + luau-lsp; Studio has its own copy)
├─ .vscode/settings.json  points luau-lsp at types/lumen.d.luau (hidden in the Explorer)
└─ builds/              exported games (hidden in the Explorer, not exported)
```

`types/` and `.vscode/` are only for editing in VS Code with the
[luau-lsp](https://marketplace.visualstudio.com/items?itemName=JohnnyMorganz.luau-lsp) extension.
They're safe to delete. Projects made with an older Studio won't have them: copy
`src/editor/resources/api/lumen.d.luau` from the engine if you want them.

Studio hides `types/` in its Explorer, opens `types/lumen.d.luau` read-only if you open it
another way, and rewrites it when you open the project with a Studio whose API has changed, so
VS Code always sees the current API. Don't edit it by hand: your changes would be replaced.

Any folder can be opened with **File > Open Folder**. Without a `project.lumen` the defaults
below are used.

## project.lumen

```json
{
    "lumen": 1,
    "name": "My Game",
    "main": "scripts/main.luau",
    "scene": "scenes/level.scene",
    "window": { "width": 960, "height": 540 },
    "background": "#1e1e24"
}
```

| Key | Default | Meaning |
|---|---|---|
| `lumen` | `1` | Format version, for future upgrades |
| `name` | folder name | Game name: window title and exported `.exe` name |
| `main` | `"scripts/main.luau"` | Script that runs when the game starts (relative path) |
| `scene` | none | Optional `.scene` file loaded before the main script runs |
| `icon` | none | Optional image (`.png`, `.jpg`, `.ico`, ...) used as the exported `.exe`'s icon and the game window's icon |
| `window.width` / `window.height` | `960` / `540` | Initial window size of the exported game |
| `background` | `"#1e1e24"` | Clear colour |
| `antialiasing` | `true` | Smooth shape edges and text. `false` draws crisp pixels (pixel art); only written when `false` |
| `destroyFallen` | `false` | Destroy physics / anchored bodies (and their children) whose top falls below `fallenHeight`, like Roblox's FallenPartsDestroyHeight. Only written when `true` |
| `frameRate` | `60` | Frames per second the game aims for (10 to 1000), or `0` for the monitor's refresh rate. Physics always steps at 60 Hz. Scripts: `game.setFrameRate`. Only written when not 60 |
| `ySort` | `false` | Top-down / 2.5D drawing: entities with the same `z` are drawn by their bottom edge, lower ones in front. Scripts: `world.setYSort`. Only written when `true` |
| `fallenHeight` | `5000` | The y (world pixels, down is positive) for `destroyFallen`. Scripts can change it with `world.setFallenHeight` |

Read and written by `src/core/Project.cpp`. If you add a key, update both.

## .scene files

Made with **File > New Scene** and edited in Studio's scene editor. Load one from a script with
`world.loadScene("scenes/level.scene")`, or set it as the start scene.

```json
{
    "lumen": 1,
    "entities": [
        { "name": "Floor", "x": 0, "y": 480, "w": 960, "h": 60, "color": "#3a4150" },
        { "name": "Coins", "folder": true, "children": [
            { "name": "Coin", "x": 300, "y": 200, "image": "assets/coin.png", "z": 2 }
        ] }
    ]
}
```

Each entity uses the same property names as `world.spawn` (`name`, `x`, `y`, `w`, `h`,
`rotation`, `color`, `image`, `text`, `font`, `textSize`, `textColor`, `bold`, `italic`, `underline`,
`textScaled`, `textWrap`, `textXAlign`, `textYAlign`, `visible`, `z`, `sheetColumns`, `sheetRows`, `frame`, `flipX`, `flipY`, `canQuery`, `solid`, `physics`, `anchored`, `gravityScale`, `mass`, `friction`, `bounciness`, `lockRotation`, `shape`, `points`, `oneWay`, `sensor`, `drag`, `hitboxX`, `hitboxY`, `hitboxW`, `hitboxH`, `textSelectable`, `folder`, `tags`).
`tags` is a list of strings, e.g. `["enemy", "flying"]`.
`shape` is `"box"`, `"circle"` or `"polygon"`; `points` is a list of `[x, y]` pairs from 0 to 1
(`[[0.5, 0], [1, 1], [0, 1]]`). Properties left at their default are not
written. An entity's children are nested in its `children` array (any entity can have them;
`folder: true` marks one that only holds children). `world.loadScene` sets each child's
`parent`. Read and written by `src/core/Scene.cpp`.

Joints placed in the scene editor are in a `joints` list next to `entities`:

```json
"joints": [
    { "name": "DoorHinge", "kind": "hinge", "a": 0, "ax": 0, "ay": -40, "motorSpeed": 90 },
    { "name": "Cord", "kind": "rope", "a": 2, "b": 1, "ax": 0, "ay": -10, "bx": 0, "by": 0 }
]
```

| Key | |
|---|---|
| `kind` | `"hinge"`, `"rope"`, `"spring"` or `"weld"` |
| `a`, `b` | the entities, by their position in the file (counting depth first: an entity, then its children, then the next one), from 0. No `b`: joined to the world |
| `ax`, `ay` | hinge / weld: the pivot; rope / spring: where it holds `a`. An offset from `a`'s centre |
| `bx`, `by` | rope / spring: where it holds `b`, as an offset from `b`'s centre, or a world point when there's no `b` |
| `length` | rope / spring; left out = the distance when the game starts |
| `stiffness`, `damping` | spring (default 4 and 0.3) |
| `motorSpeed`, `maxTorque` | hinge motor, degrees/second (written only when the motor is on) |
| `minAngle`, `maxAngle` | hinge limits, degrees (written only when limited) |
| `collide` | `true`: the two entities still bump into each other |

A joint whose entity has no body in the game (not `solid`, `physics` or `anchored`) isn't made;
a warning says so in Output.

## What's ignored

When exporting, everything is copied into the game **except** the top-level `builds/` folder
and anything starting with a dot (`.git`, `.vscode`, ...). The Explorer hides the same items.
