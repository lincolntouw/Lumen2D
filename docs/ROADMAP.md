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
- [x] Ctrl+Tab switching in most-recently-used order
- [x] Icons throughout the UI
- [ ] Toolbox panel for assets with previews
- [ ] Advanced docking (Qt Advanced Docking System) if `QDockWidget` feels limiting

## Builds
- [ ] Pack `game/` into one archive
- [ ] Custom exe icon and version info
- [ ] Build in a background thread with a progress bar
