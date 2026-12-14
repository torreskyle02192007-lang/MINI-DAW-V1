$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root

python tools/check_source.py
if ($LASTEXITCODE -ne 0) { throw 'Source regression checks failed.' }

cmake -S . -B build -A x64 -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed.' }

cmake --build build --config Release --parallel 2
if ($LASTEXITCODE -ne 0) { throw 'MSVC build failed.' }

$Exe = Get-ChildItem -Path build -Filter '*.exe' -Recurse | Where-Object { $_.FullName -match '[\\/]Release[\\/]' } | Select-Object -First 1
if ($null -eq $Exe) { throw 'Build completed but no Release executable was found.' }
Write-Host "Build successful: $($Exe.FullName)"
