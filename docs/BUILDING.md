# Building Lumen2D from source

## Requirements

| Tool | Version | Notes |
|---|---|---|
| Windows | 10 / 11 x64 | |
| Visual Studio | 2022 or 2026 | Install the **Desktop development with C++** workload |
| CMake | 3.28+ | |
| Qt | 6.5+ (tested with 6.8.3) | The `msvc2022_64` build |
| Git | any | CMake uses it to download Luau and Box2D |

### Installing Qt without an account

```powershell
python -m pip install aqtinstall
python -m aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 --outputdir C:\Qt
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
