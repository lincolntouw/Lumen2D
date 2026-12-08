# core/

Static library `lumen_core`, linked by **both** the editor and the player. Anything that
affects how a game *runs* belongs here, so F5 in the editor and the exported exe behave
identically.

- **Start here:** `GameSession` (owns everything for one play), `LuauRuntime.cpp` (the VM and
  task scheduler) and `api/` (the script API, one file per library: `World.cpp`, `Color.cpp`, ...).
- `PhysicsWorld` runs the physics on Box2D; `Physics` does overlap tests and queries. `Scene` reads/writes `.scene` files; `EntityPainter` draws entities for both the game and the
  editor's scene view.
- Script API docs: `../../docs/SCRIPTING_API.md`, types: `../editor/resources/api/lumen.d.luau`.
  Update both when you change bindings.
- Editor-only UI does **not** go here; put it in `../editor/`.

See `../../docs/ARCHITECTURE.md` for a file-by-file table.
