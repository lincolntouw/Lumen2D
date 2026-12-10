# Architecture

```
Lumen2D/
├─ CMakeLists.txt          top-level build
├─ cmake/                  Luau download + Qt deployment helpers
├─ docs/                   you are here
├─ tests/                  automated tests (QtTest + CTest), see BUILDING.md
├─ tools/                  build.ps1 / test.bat (Build.bat wraps build.ps1)
└─ src/
   ├─ core/                shared library: used by the editor AND the player
   ├─ editor/              Lumen2D Studio: the lumen_editor library + main.cpp
   └─ player/              Lumen2DPlayer (the runtime exported games ship with)
```

## The one big idea

A game must behave **the same** when you press F5 in the editor and when it runs as an exported
`.exe`. So everything about *running* a game lives in `core/`, and both apps use it:

```
                ┌──────────── core ─────────────┐
 editor ──────▶ │ GameSession                   │ ◀────── player
 (Viewport tab) │  ├─ GameWorld   (entities)    │  (PlayerWindow)
                │  ├─ InputState  (keys/mouse)  │
                │  └─ LuauRuntime (scripts)     │
                │ GameView        (draws world) │
                └───────────────────────────────┘
```

## core/

| File | Responsibility |
|---|---|
| `Project` | Reads and writes `project.lumen` (see PROJECT_FORMAT.md) |
| `BuildInfo` | Reads and writes `build.json` inside exported games (demo flag, ...) |
| `GameWorld` | Plain data: entities and camera. No Luau or Qt widgets |
| `EntityProperties` | **One table of every plain entity property** (key, type, group, editor label, limits, saved / editor / live). Scripts (`api/Entity.cpp`), `.scene` files (`Scene.cpp`), the Live Explorer and the scene editor all read and write properties through it |
| `Scene` | Reads and writes `.scene` files (entities as JSON, children nested under their parent, plus `SceneJoint`s that point at entities by file order; see PROJECT_FORMAT.md). `spawnInto` spawns a scene into the game (new ids, parents and joints); used by `world.loadScene` and the start scene. Also the scene editor's model |
| `InputState` | Keys and mouse buttons held, what was pressed / released this frame (`wasKeyPressed`, cleared by `endFrame`), and a queue of `InputEvent`s that `GameView` adds (`pressKey`, `pressMouse`, `moveMouse`, `scroll`) and `GameSession` hands to `LuauRuntime::dispatchInput` at the start of each frame (`input.keyPressed`, ...) |
| `Audio` | `AudioMixer`, one per `GameSession`: decoding (`loadSound`: our own `decodeWav` for `.wav`, Qt Multimedia's `QAudioDecoder` (FFmpeg) on a worker thread for `.ogg` / `.mp3` / `.flac`; clips are 16-bit stereo, cached per path and shared), voices (volume, speed, pan, loop, position) and `render()`, which mixes them. An audio thread pulls from it through a `QAudioSink` (any platform), opened on the first `play`; with `LUMEN_NO_AUDIO=1` (the tests) there's no device and `GameSession` calls `advanceSilently(dt)` instead. `takeEnded` / `takeReleased` become `sound.ended` and dropped signals in `LuauRuntime::dispatchSoundEvents` |
| `GameSession` | One "play": owns world, input and runtime, and runs the frame loop at the project's frame rate (`scheduleFrame` aims a single-shot timer at each frame's deadline; `advance(dt)` is one frame; tests call it directly with `setManualStepping(true)`): input events (`dispatchInput`), `game.updated`, animations, then whole fixed 60 Hz physics steps for the time that has passed (`PhysicsStep`; the remainder waits), `PhysicsWorld::interpolate` (bodies drawn between their last two steps via `Entity::drawOffset`), touch events, `advanceSilently` / sound events, `InputState::endFrame`, then the camera. `applyForce` is collected per frame and spread over the steps (`applyPending`). Also keeps the game's windows (`GameWindowState`): `game.window` is the host window (the player's `PlayerWindow`; none in the editor) and `Window.new` windows are owned and closed on stop |
| `Physics` | Entity outlines (`shape`, `localOutline`: box, circle as a 32-gon, polygon hull) and overlap tests on them (separating axis), plus `query`: for `overlaps`, `overlapping`, `world.query` and `entity.touched`. Works on any entity |
| `PhysicsWorld` | **The only code that talks to Box2D.** Each frame it mirrors entity fields onto Box2D bodies (dynamic = `physics`, kinematic = `anchored`, static = `solid`), steps, and writes position/rotation/velocity/`onGround` back. Also shapes (circle / polygon), one-way platforms (in `preSolve`), sensors (and their Box2D sensor events for `onSensorEnter` / `onSensorExit`; a sensor always gets a static body), raycasts, forces, joints (`Joint.chain` is hinges between spawned links; `listJoints` for the Live Explorer), impact events (`onCollide`) and `move` (entity:move: a capsule fitted to the hitbox, Box2D's `b2World_CollideMover` + `b2SolvePlanes`, then a shape cast). Shapes are made from the hitbox (`physics::hitboxOutline`), offset in the body. Owned by `GameSession`, recreated every play |
| `LuauRuntime` | Luau VM, the watchdog and the `task` scheduler: every script, signal handler and task runs as a coroutine. It also keeps every **signal** (`newSignal`, `signalFor`, `connect`, `fire`, `addWaiter` for `signal:wait()`): a signal is an id with a list of handler refs. Engine signals are keyed by (`SignalOwner`, owner id, `SignalEvent`) and made the first time a script reads them (`entity.touched` ...); the `dispatch*` functions fire them (touches, collisions, sensors, input, windows, sounds). A destroyed entity's signals are dropped in `dispatchTouches`. The bindings themselves live in `api/` |
| `api/` | **The script API, one file per library**: `Globals` (`print`, `warn`, `require`), `Entity`, `Color`, `World`, `Input`, `Game`, `Camera`, `Task`, `Window`, `Widget` (Qt widgets made by `window:add`; `GameSession` owns and deletes them; the Qt connection behind `button.clicked` etc. is made with the signal), `Joint`, `Signal` (the `Signal` and `Connection` types: ids into `LuauRuntime`'s signals; `connectSignal` / `pushSignal` for other files), `Sound` (a `Sound` value owns an `AudioMixer` voice and releases it when garbage collected), `Fs` (the `fs` library; `checkPath` keeps every path inside `runtime->projectRoot()`), `Enum` (the `Enum` global; add an enum to `enumDefs()` and `EnumId`, then read/write it with `checkEnumItem` / `pushEnumItem`). Shared helpers (pushing entities and colours, reading arguments) are in `ApiCommon.h`. Each file has a `registerX(lua_State*)` that `LuauRuntime`'s constructor calls |
| `GameView` | Widget that draws a session's world and feeds it input. Also text selection in `textSelectable` entities, and the parent of `game.window:add` widgets |
| `EntityPainter` | Draws one entity (box or image, then its text: font family or a project font file loaded once with `QFontDatabase::addApplicationFont`, style, alignment, wrap, and `textScaled`'s fitted size, cached) and the background grid. Shared by `GameView` and the editor's scene view, so scenes look exactly like the game |
| `LogBus` | Global log signal. Everything that prints goes through here |
| `Icons` | Line icons in the lucide style, stored as small SVG snippets in `Icons.cpp` and tinted with the theme when drawn. `icons::get("save")`. To add one, paste the inner SVG of any 24x24 stroke icon into the table. In core so the player's Live Explorer has them too |
| `EntityClass` | An entity's class (`Entity`, `Folder`, `Sensor`): picked when it's made, changed with "Change Class", never a checkbox. Just the `folder` / `sensor` flags underneath. Also the tree icon for an entity (`entityIcon`) |
| `EntityPropertyRows` | **The Properties-panel rows for entities**, from the property table: the scene editor and the Live Explorer both use it, so they show the same rows and editors |
| `widgets/PropertiesPanel` | Grouped property rows (`widgets/PropertyRows.h`) with inline editors: text, numbers, drop-downs, colours, checkboxes, file paths. Studio's Properties dock (files via `setPathProvider(propertiesFor)`, scene entities via `showCustom`) and the Live Explorer (`updateValues()` refreshes values in place, no flicker) |
| `Theme` | Dark and light palettes plus the global stylesheet. **Every UI colour is defined here** (`darkColors` / `lightColors`) |
| `resources/` | Files compiled into both apps (e.g. tab close icons) |
| `widgets/OutputView` | Coloured log widget (editor Output panel, demo Ctrl+1). In the editor, `file.luau:12` in a message is a link (`locationClicked`) |
| `Particles` | `ParticleSystem`: bursts of dots / squares (`world.burst`), not entities. Lives in `GameWorld::particles`, moved by `GameSession::advance`, drawn by `GameView` after the world (and after the HUD for screen-space ones) |
| `widgets/LiveExplorer` | Live entity tree (plus a **Joints** item listing every joint) and editable properties. Spawned / destroyed entities only add / remove their rows (`updateTree`; a full `rebuildTree` when something is re-parented, the joints change or a filter is set), and only the rows on screen are refreshed, so thousands of entities stay cheap, with a pause button; the selected entity is outlined in the game (`GameSession::highlightedEntity`). Demo Ctrl+2, and docked in Studio while playing |
| `widgets/CommandBar` | One-line Luau prompt with history. Runs `GameSession::runCommand` → `LuauRuntime::runCommand`: each line runs in its own thread of one shared sandboxed environment (so globals carry over between lines), tried first as `return <line>` so expressions show their value. View → Command Bar in Studio, Ctrl+4 in demos |

## editor/

| File | Responsibility |
|---|---|
| `MainWindow` | Menus, toolbar, docks, project open/close, Play/Build commands |
| `LandingPage` | Start screen with New/Open and Recent Projects |
| `NewProjectDialog` | Template picker + name/location; copies `resources/templates/<id>/` (Basic = `default`, `platformer`, `empty`, and `featuredemo`, which editor.qrc pulls straight from `examples/FeatureDemo`). The list is `templates[]` in the .cpp |
| `ImageDocument` | The tab images open in: zoom/pan/fit/100%, checkerboard, pixel readout, rotate/flip with undo, saves over the file. SVG and animated GIF are view-only |
| `ExplorerPanel` | File tree of the project (rename, delete to Recycle Bin, drag to move) |
| `PropertyProviders` | Properties of the selected file, some editable (name, read-only, project settings, main script). **Add per-extension properties in `PropertyProviders.cpp`**. An editable row is `addEditable(name, value, kind, setter)`; a project file is `addPath(name, value, {"png"}, setter)`, which can be typed (with suggestions), picked by clicking the row's target button and then a file in the Explorer, or dropped from the Explorer |
| `CenterTabs` | Viewport tab plus one tab per open file. Ctrl+Tab / Ctrl+Shift+Tab switch in most-recently-used order through `TabSwitcher` (release Ctrl to pick, Esc cancels); Ctrl+PgUp/PgDn go in tab order |
| `EditorDocument` | Base class of every file tab that can be saved (`ScriptDocument`, `SceneDocument`): path, modified flag, load/save. Save, Save As, Close and rename work through it |
| `TabSwitcher` | The Ctrl+Tab popup |
| `scene/SceneDocument` | A `.scene` tab: toolbar (add box/text/image/folder/sensor/joint, group/ungroup, rotate, duplicate, delete, undo/redo, snap, grid), the entity tree (drag to re-parent) and canvas. Cut/copy/paste through the clipboard (`application/x-lumen2d-entities`). `propertyGroups()` feeds the Properties panel and edits every selected entity at once; every edit is undoable |
| `scene/SceneView` | The scene canvas: click / Ctrl+click / box select, drag (grid snap, Alt to disable; children follow), resize by the corners, rotate with the round handle, nudge with arrows, pan/zoom, drop images from the Explorer |
| `ViewportPanel` | The Viewport tab: a `GameView` and the editor's `GameSession` |
| `EditorSettings` | User preferences (theme, tabs vs spaces, font size, ...) saved with QSettings. Emits `changed()` |
| `SettingsDialog` | File > Settings (Ctrl+,) |
| `script/CodeEditor` | Split over three files: `CodeEditor.cpp` (setup, keys, indentation, autocomplete, type checking), `CodeEditorCursors.cpp` (multiple cursors, box selection, line moving), `CodeEditorBrackets.cpp` (auto-close, bracket matching), `CodeEditorColors.cpp` (colour swatches after lines, the Pick colour chip, Ctrl+Shift+C). Line numbers, auto-indent, Tab/Shift+Tab, comment toggling, error-line marker, autocomplete popup (kind badges + doc panel), hover tooltips, call tips, diagnostic squiggles, multiple cursors (Alt+Click, Ctrl+Alt+Up/Down, Ctrl+D, Ctrl+Shift+L; `m_extraCursors` next to the main `textCursor()`), box selection (Shift+Alt+drag/arrows: one cursor per line), Alt+Up/Down line moving, bracket-match highlight, auto-closing pairs (`EditorSettings::autoClose`) |
| `script/TypeChecker` | Real type checking and linting with **Luau.Analysis** (classic solver). Loads `lumen.d.luau`, follows `require` between project scripts (using unsaved editor text), and returns diagnostics. Mode from `EditorSettings::typeCheckMode`, overridden by `--!strict` etc. in a script |
| `script/ApiDatabase` | What autocomplete knows about the API. **Parsed at startup from `resources/api/lumen.d.luau`** (the Lumen2D API, also copied into new projects for luau-lsp) and `stdlib.d.luau` (Luau built-ins, editor only) |
| `script/ScriptAnalyzer` | Pattern-based type inference for one script: `local p = world.spawn()` makes `p` an Entity, plus annotations, `for` loops, local tables and `require`d modules. Also finds the call the cursor is in (call tips) |
| `script/LuauHighlighter` | Syntax colours |
| `script/FindBar` | Ctrl+F / Ctrl+H |
| `script/ScriptDocument` | Editor + find bar + load/save for one file |
| `build/GameBuilder` | Exports a game folder (see BUILDING_GAMES.md). Synchronous, with optional progress / cancel callbacks |
| `build/BuildTask` | Runs `GameBuilder` on a worker thread (`BuildTask`) and shows it in the status bar (`BuildProgressBar`: stage, animated bar, files, %, Cancel; flashes green/red at the end) |
| `build/BuildDialog` | The Build Game / Build Demo dialog |
| `RecentProjects` | Recent list (QSettings) |

## player/

| File | Responsibility |
|---|---|
| `main.cpp` | Finds `game/`, loads project + build info, writes `log.txt` |
| `PlayerWindow` | Window holding the `GameView` |
| `DebugTools` | Demo-build keybinds (Ctrl+1, Ctrl+2, ...) |

## Common changes: where to go

| I want to... | Edit |
|---|---|
| Add a script function | the library's file in `core/api/` (a new library: a new file plus a `registerX` call in `LuauRuntime.cpp` and a line in `core/CMakeLists.txt`), then `editor/resources/api/lumen.d.luau` (types + docs: autocomplete, hover and call tips pick it up automatically), `docs/SCRIPTING_API.md`, and for a new library the builtin list in `editor/script/LuauHighlighter.cpp` |
| Add a setting | `editor/EditorSettings.*` (field + load/save), `editor/SettingsDialog.cpp` (control), then react to `EditorSettings::changed` |
| Make a property editable | `editor/PropertyProviders.cpp`: use `addEditable(...)` with a setter lambda |
| Add an entity property | the field in `core/GameWorld.h` and one line in `core/EntityProperties.cpp` (scripts, scene files, scene editor and Live Explorer all pick it up), then `EntityPainter.cpp` if visual, `PhysicsWorld.cpp` (`Synced` + `update`) if physics uses it, and the docs + `lumen.d.luau`. `tests/test_scene.cpp` checks it saves and loads |
| Add a scene editor tool | `editor/scene/SceneDocument.cpp` (toolbar) and `SceneView.cpp` (mouse handling) |
| Add an icon | `core/Icons.cpp` (the SVG table) |
| Show more properties for a file type | `editor/PropertyProviders.cpp` (`providers()` map) |
| Add a menu item | `editor/MainWindow.cpp` (`createFileActions` / `createEditActions` / ... + `createMenus`) |
| Add a test | a slot in the matching `tests/test_*.cpp` (or a new file + a `lumen_add_test` line in `tests/CMakeLists.txt`); see BUILDING.md |
| Add a demo debug key | `player/DebugTools.cpp` + `docs/DEMO_BUILDS.md` |
| Change colours | `core/Theme.cpp` only (UI, code editor, syntax and Output colours for both themes) |
| Change or add a new-project template | `editor/resources/templates/<id>/` + `editor/resources/editor.qrc` + the `templates[]` list in `NewProjectDialog.cpp` |
| Change what gets exported | `editor/build/GameBuilder.cpp` |

## Conventions

- Namespace `lumen`. Includes from core are written as `#include "core/Foo.h"`.
- Each header starts with a short comment saying what the class is for.
- Script errors never crash: they're caught and sent to `LogBus` (Output panel / `log.txt`).
