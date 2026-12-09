$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'build_common.ps1')
$root = $PSScriptRoot
$zig = Find-Zig
$src = Join-Path $root 'src'
$out = Join-Path $root 'build'
New-Item -ItemType Directory -Force $out | Out-Null
$dirs = Get-BuildDirs -Root $root
$env:ZIG_GLOBAL_CACHE_DIR = $dirs.Global
$env:ZIG_LOCAL_CACHE_DIR  = $dirs.Local
$args = @('c++','-std=c++17','-O2','-I',$src,(Join-Path $src 'selftest.cpp'),(Join-Path $src 'crypto.cpp'),'-o',(Join-Path $out 'selftest.exe'))
& $zig @args
if ($LASTEXITCODE -ne 0) { throw 'selftest build failed' }
Set-Location $out
.\selftest.exe
