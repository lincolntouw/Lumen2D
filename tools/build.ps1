# Builds Lumen2D. Run it through Build.bat (double-click it, or: Build.bat release run).
#
#   Build.bat                 menu
#   Build.bat release         Release build
#   Build.bat debug           Debug build
#   Build.bat both            Debug and Release
#   Build.bat release run     build, then open Studio
#   Build.bat clean release   delete the build folder first (full rebuild)
param([Parameter(ValueFromRemainingArguments = $true)] [string[]] $Args_)

$ErrorActionPreference = "Stop"
$root  = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root "build"
$words = @(@($Args_) | Where-Object { $_ } | ForEach-Object { $_.ToLower() })
$interactive = $words.Count -eq 0

function Say($text, $color = "Gray") { Write-Host $text -ForegroundColor $color }

if ($interactive) {
    Say "Lumen2D build" Cyan
    Say "  1  Release   (what you normally use)"
    Say "  2  Debug"
    Say "  3  Both"
    Say "  4  Release, then open Studio"
    Say "  5  Clean rebuild (Release)"
    $choice = Read-Host "Choose [1]"
    switch ($choice) {
        "2" { $words = @("debug") }
        "3" { $words = @("both") }
        "4" { $words = @("release", "run") }
        "5" { $words = @("clean", "release") }
        default { $words = @("release") }
    }
}

$configs = @()
if ($words -contains "debug") { $configs += "Debug" }
if ($words -contains "release") { $configs += "Release" }
if ($words -contains "both") { $configs = @("Debug", "Release") }
if ($configs.Count -eq 0) { $configs = @("Release") }

function Finish($code) {
    if ($code -eq 0) { [Console]::Beep(880, 150) } else { [Console]::Beep(220, 400) }
    if ($interactive) { Read-Host "Press Enter to close" | Out-Null }
    exit $code
}

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    Say "CMake isn't installed or isn't on PATH. Get it from https://cmake.org/download/" Red
    Finish 1
}

# Don't fight another build of the same folder.
$busy = Get-CimInstance Win32_Process -Filter "Name='MSBuild.exe'" |
    Where-Object { $_.CommandLine -like "*$build*" }
if ($busy) { Say "Another build of this folder is running; waiting for it..." Yellow; $busy | ForEach-Object { Wait-Process -Id $_.ProcessId -ErrorAction SilentlyContinue } }

if ($words -contains "clean" -and (Test-Path $build)) {
    Say "Deleting the build folder (the first build after this takes a while)..." Yellow
    Remove-Item $build -Recurse -Force
}

# Configure once: only needed when there's no build folder yet.
if (-not (Test-Path (Join-Path $build "CMakeCache.txt"))) {
    $qt = Get-ChildItem C:\Qt -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '^6\.' } | Sort-Object { [version]$_.Name } -Descending |
        ForEach-Object { Join-Path $_.FullName "msvc2022_64" } | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $qt) { Say "Couldn't find Qt 6 (msvc2022_64) under C:\Qt." Red; Finish 1 }
    Say "Configuring with Qt at $qt ..." Cyan
    & cmake -S $root -B $build "-DCMAKE_PREFIX_PATH=$qt"
    if ($LASTEXITCODE -ne 0) { Say "Configure failed." Red; Finish 1 }
}

$started = Get-Date
foreach ($cfg in $configs) {
    $bin = Join-Path $build "bin\$cfg"
    if (Test-Path $bin) {
        # Remove leftovers from earlier runs, if nothing holds them any more.
        Get-ChildItem $bin -Recurse -Filter "*.exe.old*" | ForEach-Object { Remove-Item $_.FullName -Force -ErrorAction SilentlyContinue }
        # A running Studio/Player locks its exe; Windows still allows renaming it, so move it aside.
        $stamp = Get-Date -Format HHmmss
        foreach ($exe in Get-ChildItem $bin -Recurse -Filter "*.exe") {
            try { $f = [IO.File]::OpenWrite($exe.FullName); $f.Close() }
            catch { Rename-Item $exe.FullName "$($exe.Name).old$stamp"; Say "$($exe.Name) is running; the new one is built beside it (restart it to use it)." Yellow }
        }
    }
    Say "`nBuilding $cfg ..." Cyan
    $t = Get-Date
    & cmake --build $build --config $cfg --parallel -- /nologo /verbosity:minimal
    if ($LASTEXITCODE -ne 0) { Say "`n$cfg build FAILED (see the errors above)." Red; Finish 1 }
    Say ("{0} built in {1:n0} s -> {2}" -f $cfg, ((Get-Date) - $t).TotalSeconds, $bin) Green
}
if ($configs.Count -gt 1) { Say ("All done in {0:n0} s" -f ((Get-Date) - $started).TotalSeconds) Green }

if ($words -contains "run") {
    $studio = Join-Path $build "bin\$($configs[-1])\Lumen2DStudio.exe"
    Say "Opening $studio" Cyan
    Start-Process $studio
}
Finish 0
