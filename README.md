# Lumen2D

A small 2D game engine with a Studio-style editor, built on **Qt 6 Widgets** and **Luau**, with **Box2D** physics.

```
┌ File  Edit  View  Build  Run  Help ─────────────────────────────────┐
│ ▶ Play  ■ Stop │ Build Game  Build Demo │ New Script                  │
├──────────────────────────────────────────────┬──────────────────────┤
│ [Viewport] [main.luau] [utils.luau]          │ Explorer             │
│                                              │  ▸ assets            │
│        2D game preview / script editor       │  ▾ scripts           │
│                                              │     main.luau        │
│                                              ├──────────────────────┤
│                                              │ Properties           │
├──────────────────────────────────────────────┤  Name   main.luau    │
│ Output                                       │  Lines  48           │
└──────────────────────────────────────────────┴──────────────────────┘
```

## What's in it

| Part | What it does |
|---|---|
| **Lumen2D Studio** (editor) | Landing page, Explorer, editable Properties, script editor with Luau highlighting and autocomplete, live Viewport (F5 to play), Output, Build menu, dark/light theme (File > Settings) |
| **Lumen2D Player** (runtime) | The exe that exported games run on. Demo builds add debug keybinds (Ctrl+1 Output, Ctrl+2 Live Explorer, ...) |
| **core** library | Shared by both: world, Luau runtime, renderer, so a game runs the same in the editor and once exported |

## Quick start

1. Build it (see [docs/BUILDING.md](docs/BUILDING.md)):
   ```powershell
   cmake --preset default
   cmake --build --preset debug
   ```
2. Run `build\bin\Debug\Lumen2DStudio.exe`.
3. Click **New Project**, press **F5**, then move the box with the arrow keys or WASD.
4. Choose **Build > Build Game...** to get a standalone `.exe`.

To see everything the engine can do, open [examples/FeatureDemo](examples/FeatureDemo) with **File > Open Folder** and press **F5**: a small platformer that uses every API feature.

## Documentation

| Doc | For |
|---|---|
| [docs/BUILDING.md](docs/BUILDING.md) | Compiling the engine from source |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | How the code is organised and where to change things |
| [docs/SCRIPTING_API.md](docs/SCRIPTING_API.md) | The Luau API for game scripts (`world`, `input`, `game`, ...) |
| [docs/PROJECT_FORMAT.md](docs/PROJECT_FORMAT.md) | What a project folder and `project.lumen` look like |
| [docs/BUILDING_GAMES.md](docs/BUILDING_GAMES.md) | Exporting games as `.exe` files |
| [docs/DEMO_BUILDS.md](docs/DEMO_BUILDS.md) | Demo builds and their debug keybinds |
| [docs/ROADMAP.md](docs/ROADMAP.md) | Ideas for what to build next |

Each `src/*` folder also has a short `README.md`.
