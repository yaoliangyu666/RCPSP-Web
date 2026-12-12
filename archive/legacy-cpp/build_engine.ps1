param(
    [Parameter(Mandatory=$true)][string]$QtRoot,
    [Parameter(Mandatory=$true)][string]$OrToolsRoot,
    [string]$Generator = 'Visual Studio 17 2022'
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$cmake = (Get-Command cmake -ErrorAction Stop).Source
if (!(Test-Path -LiteralPath (Join-Path $QtRoot 'lib\cmake\Qt5\Qt5Config.cmake'))) { throw 'QtRoot must point to a Qt 5 MSVC x64 installation.' }
if (!(Test-Path -LiteralPath (Join-Path $OrToolsRoot 'lib\ortools_full.lib'))) { throw 'OrToolsRoot must contain lib\ortools_full.lib (original version: 9.7.2996).' }
& $cmake -S "$root\engine" -B "$root\engine\build" -G $Generator -A x64 "-DCMAKE_PREFIX_PATH=$QtRoot" "-DORTOOLS_ROOT=$OrToolsRoot"
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed.' }
& $cmake --build "$root\engine\build" --config Release --parallel 2
if ($LASTEXITCODE -ne 0) { throw 'C++ compilation failed. Inspect the first compiler error above.' }
& "$QtRoot\bin\windeployqt.exe" --release --no-translations --no-compiler-runtime "$root\engine\bin\rcpsp_engine.exe"
if ($LASTEXITCODE -ne 0) { throw 'Qt deployment failed.' }
# Ensure the platform used by the headless adapter is deployed.
New-Item -ItemType Directory -Force -Path "$root\engine\bin\platforms" | Out-Null
Copy-Item -LiteralPath "$QtRoot\plugins\platforms\qoffscreen.dll" -Destination "$root\engine\bin\platforms\qoffscreen.dll" -Force
Get-ChildItem -Path "$OrToolsRoot\bin\*.dll","$OrToolsRoot\lib\*.dll" -ErrorAction SilentlyContinue | Copy-Item -Destination "$root\engine\bin" -Force
Write-Host 'Build complete. Start server.py and refresh the browser. Run: python -m unittest discover -s tests -v'
