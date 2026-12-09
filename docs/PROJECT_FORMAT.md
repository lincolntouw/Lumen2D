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
`textScaled`, `textWrap`, `textXAlign`, `textYAlign`, `visible`, `z`, `solid`, `physics`, `anchored`, `gravityScale`, `mass`, `friction`, `bounciness`, `lockRotation`, `shape`, `points`, `oneWay`, `sensor`, `textSelectable`, `folder`, `tags`).
`tags` is a list of strings, e.g. `["enemy", "flying"]`.
`shape` is `"box"`, `"circle"` or `"polygon"`; `points` is a list of `[x, y]` pairs from 0 to 1
(`[[0.5, 0], [1, 1], [0, 1]]`). Properties left at their default are not
written. An entity's children are nested in its `children` array (any entity can have them;
`folder: true` marks one that only holds children). `world.loadScene` sets each child's
`parent`. Read and written by `src/core/Scene.cpp`.

## What's ignored

When exporting, everything is copied into the game **except** the top-level `builds/` folder
and anything starting with a dot (`.git`, `.vscode`, ...). The Explorer hides the same items.
