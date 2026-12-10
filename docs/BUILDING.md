# Building Lumen2D from source

## Requirements

| Tool | Version | Notes |
|---|---|---|
| Windows | 10 / 11 x64 | |
| Visual Studio | 2022 or 2026 | Install the **Desktop development with C++** workload |
| CMake | 3.28+ | |
| Qt | 6.5+ (tested with 6.8.3) | The `msvc2022_64` build, with the **Qt Multimedia** add-on (sound) |
| Git | any | CMake uses it to download Luau and Box2D |

### Installing Qt without an account

```powershell
python -m pip install aqtinstall
python -m aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 -m qtmultimedia --outputdir C:\Qt
```

Already have Qt without Multimedia? Add just the module (about 38 MB, with the FFmpeg plugin
that plays `.ogg` / `.mp3`):

```powershell
python -m aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 -m qtmultimedia --noarchives --outputdir C:\Qt
```

If Qt is somewhere else, change `CMAKE_PREFIX_PATH` in `CMakePresets.json`, or create a
`CMakeUserPresets.json` (git-ignored) that overrides it.

## Build

From the `Lumen2D` folder:

```powershell
cmake --preset default            # configure (first time only; downloads Luau and Box2D)
cmake --build --preset debug      # or: --preset release
```

The output goes to `build\bin\<Config>\`:

```
build\bin\Debug\
  Lumen2DStudio.exe          <- the editor (run this)
  Qt6*.dll, platforms\ ...
  runtime\
    Lumen2DPlayer.exe        <- game runtime; copied into every exported game
    Qt6*.dll, platforms\ ...
```

The build runs `windeployqt` automatically, so both exes start without Qt on `PATH`.

## Running the tests

```powershell
tools\test.bat                 # builds Debug, then runs every test
tools\test.bat -R physics      # only tests whose name contains "physics"
tools\test.bat -V              # print every check, not just failures
```

or, after building, `ctest --test-dir build -C Debug --output-on-failure`. The tests are in
`tests/`, one QtTest program per area:

| Test | Checks |
|---|---|
| `test_script` | The Luau API: `Enum`, entity properties, `screenSpace`, hierarchy, the Command Bar |
| `test_physics` | Landing on platform edges/corners without sinking, running over tile seams without bumps |
| `test_scene` | Every entity property survives a `.scene` save + load; `project.lumen`; the property table |
| `test_editor` | Script editor keys (Alt+Up/Down, auto-close, box selection, ...), image tab, scene properties, templates, autocomplete data, type checker |
| `test_build` | Exporting a game: exe, icon, demo flag, progress, cancelling, the worker thread |

They run without opening windows (`QT_QPA_PLATFORM=offscreen`) and step games in fixed
1/60 s frames, so results are the same on every PC. A game in a test is a few lines of Luau
that `print("T name", ...)`; the test reads those lines back (`tests/TestUtil.h`). Turn the
tests off with `-DLUMEN_BUILD_TESTS=OFF`.

## Working in Visual Studio

Open `build\Lumen2D.slnx` (or `.sln`), right-click **Lumen2DStudio** and choose
**Set as Startup Project**, then press F5.

You can also open the `Lumen2D` folder directly with **File > Open > Folder**, since VS reads
`CMakePresets.json`.

## Upgrading Box2D

Change `LUMEN_BOX2D_TAG` in `cmake/Box2D.cmake` (tags: https://github.com/erincatto/box2d/tags),
then re-run `cmake --preset default`. Box2D's API changes between minor versions, so expect
to adjust `src/core/PhysicsWorld.cpp`, the only file that talks to it.

## Upgrading Luau

Change `LUMEN_LUAU_TAG` in `cmake/Luau.cmake` (tags are listed at
https://github.com/luau-lang/luau/tags), then re-run `cmake --preset default`.

## Release vs Debug exports

Games exported from a **Debug** editor ship Debug Qt DLLs, which are big and slow. Build the
**Release** config before sharing a game.
