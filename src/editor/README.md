# editor/

**Lumen2D Studio**, the editor app (`Lumen2DStudio.exe`).

- `MainWindow.cpp` wires everything together: menus (`createActions` / `createMenus`), docks,
  and project open/close.
- Panels: `ExplorerPanel`, `PropertiesPanel` (+ `PropertyProviders` for per-file-type
  properties), `CenterTabs` (Viewport tab + file tabs, Ctrl+Tab via `TabSwitcher`), `ViewportPanel`.
- `scene/`: the scene editor (`SceneDocument` = a `.scene` tab, `SceneView` = its canvas).
  File tabs that can be saved derive from `EditorDocument`.
- `script/`: the code editor (line numbers, highlighting, find/replace) and code intelligence:
  `ApiDatabase` (reads `resources/api/*.d.luau`) + `ScriptAnalyzer` (infers types in a script)
  feed the autocomplete popup, hover tooltips and call tips in `CodeEditor`; `TypeChecker`
  (Luau.Analysis) produces the error/warning squiggles.
- `Icons.cpp`: every icon, as lucide-style SVG snippets tinted with the theme.
- `build/`: exporting games (`GameBuilder`) and the Build dialog.
- `resources/`: files compiled into the exe, including the **new project template** and
  `api/lumen.d.luau` (API types + docs, also copied into new projects as `types/lumen.d.luau`).
  List new files in `editor.qrc`.

See `../../docs/ARCHITECTURE.md` for "where do I change X?".
