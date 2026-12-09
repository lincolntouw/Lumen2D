# Roadmap / ideas

Rough ideas, not promises. Pick whatever is most fun.

## Engine / scripting
- [x] `task.wait` / `spawn` / `delay` / `defer` / `cancel` (coroutine scheduler in `LuauRuntime`)
- [x] Collisions: `entity:overlaps(other)`, `world.query`, `onTouch`/`onTouchEnd`
- [x] Physics on Box2D (`core/PhysicsWorld.cpp`): rotation, stacking, `mass`, `friction`,
      `bounciness`, `anchored` platforms, forces/impulses, `onCollide`
- [x] Joints: hinge (with motor and limits), rope, spring, weld
- [ ] Physics: circle and polygon shapes, one-way platforms, sensors, raycasts
- [x] `Window` type: `game.window` and empty extra windows via `Window.new`
- [ ] Qt widgets (buttons, labels, lists) inside `Window`s
- [ ] Sound: `audio.play("assets/jump.wav")` (Qt Multimedia)
- [ ] Input events: `input.onKeyPressed(fn)` in addition to polling
- [ ] Sprite sheets and animation
- [x] Type definitions file (`types/lumen.d.luau`) so luau-lsp can autocomplete the API
- [x] `Color` type (`fromRGB`, `fromHSV`, `fromHex`, `toHex`, `lerp`, ...)
- [x] Text options: font (system or a project .ttf), size, scaled, colour, bold/italic/underline, alignment
- [x] `screenSpace` entities for HUDs (ignore the camera), `input.mouseScreenPosition()`
- [x] `Enum` type: `Enum.XAlignment`, `Enum.YAlignment` (more enums as properties need them)
- [ ] Tweens: `entity:tween({ x = 300, rotation = 90 }, 0.5, "outBack")` for smooth moves without onUpdate code
- [ ] Particle bursts: `world.burst({ x = 100, y = 50, count = 30, color = "gold" })` for coins, hits, confetti
- [ ] `camera.fade("black", 0.4)` / `camera.flash("white", 0.1)` for scene transitions and damage
- [ ] `random.new(seed)`: repeatable random numbers (same level every time from the same seed)

## Editor
- [x] **Scenes**: `.scene` files edited visually (select, drag, resize, undo) with properties
      in the Properties panel; `world.loadScene` and a start scene
- [x] Scenes: multi-select, copy/paste, rotate handle, entity groups/parenting
- [x] Editable properties (file name, read-only, project settings, main script)
- [x] Settings dialog (theme, tabs/spaces, font size, autocomplete, ...)
- [x] Basic autocomplete (keywords, API, members, words in the script)
- [x] Smarter autocomplete: signatures, docs, hover, call tips, simple type inference (`ScriptAnalyzer`)
- [x] Real type checking and diagnostics (squiggles) via Luau.Analysis, mode in Settings
- [ ] Problems panel listing the diagnostics of every script
- [ ] Use the type checker for autocomplete too (`Luau::autocomplete`)
- [x] Live Explorer docked in the editor while playing, with editable properties
- [x] Click an error in Output to jump to that line
- [x] Command Bar: run one line of Luau in the running game (View menu; Ctrl+4 in demos)
- [x] Autocomplete, type checking and Luau highlighting only for `.luau`/`.lua` files; other files open as plain text
- [x] `types/` hidden in the Explorer and kept up to date with the engine's API
- [x] Ctrl+Tab switching in most-recently-used order
- [x] Icons throughout the UI
- [ ] Toolbox panel for assets with previews
- [x] Image viewer: zoom (in/out/fit/100%), pan, rotate 90° left/right and flip with undo, saved back to the file
- [x] Starter templates in New Project: Basic, Platformer, Feature Demo, Empty
- [x] Scene view: F frames the selection (Shift+F everything), cursor world coordinates in the corner
- [x] Script editor: Alt+Up/Down moves lines, Shift+Alt box selection, bracket matching, auto-closing brackets and quotes
- [x] Physics outlines overlay (demo Ctrl+3, Studio View menu)
- [ ] Advanced docking (Qt Advanced Docking System) if `QDockWidget` feels limiting
- [ ] Colour swatches in the script editor next to `"#ff8800"` and `Color.fromRGB(...)`, click to pick
- [ ] Rainbow brackets (each nesting level its own colour), as a setting
- [ ] "Play from here": start the game with the camera where the scene view is looking
- [ ] F12 in a running game saves a screenshot to the project's `screenshots/` folder
- [ ] A tiny confetti burst on the first successful build of a project

## Builds
- [ ] Pack `game/` into one archive
- [x] Custom exe icon (any image; also the window icon)
- [ ] Exe version info (company, version, description in the file's Properties)
- [x] Build in a background thread with a progress bar (status bar: stage, files, %, Cancel)
- [ ] "Zip it" button after a build, for sending the game to a friend
- [ ] Remember build times and show "usually takes ~4 s" in the progress bar

## Quality
- [x] Automated tests (`tests/`, CTest + QtTest): script API, physics regressions, scene files, editor, exporting
- [x] One table for entity properties (`core/EntityProperties.cpp`) shared by scripts, scenes and both explorers
- [ ] Generate the Entity part of `lumen.d.luau` from the property table, so docs can't drift
- [ ] Run the tests on every push (GitHub Actions, Windows runner)
