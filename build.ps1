$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'build_common.ps1')
$root = $PSScriptRoot
$zig = Find-Zig
$src = Join-Path $root 'src'
$build = Join-Path $root 'build'
$kernel = Join-Path $root 'kernel\tron.cl'
New-Item -ItemType Directory -Force $build | Out-Null

$ktext = [System.IO.File]::ReadAllText($kernel, [System.Text.Encoding]::UTF8)
$nl = [Environment]::NewLine
if ($ktext.Contains(')KVANITY_SRC"')) { throw 'kernel contains the raw string delimiter KVANITY_SRC' }
$hdr = '#pragma once' + $nl + 'static const char* TRON_KERNEL_SRC = R"KVANITY_SRC(' + $nl + $ktext + $nl + ')KVANITY_SRC";' + $nl
[System.IO.File]::WriteAllText((Join-Path $build 'kernel_embed.h'), $hdr, (New-Object System.Text.UTF8Encoding($false)))

$dirs = Get-BuildDirs -Root $root
$env:ZIG_GLOBAL_CACHE_DIR = $dirs.Global
$env:ZIG_LOCAL_CACHE_DIR  = $dirs.Local
Push-Location $root
try {
    $args = @('c++','-std=c++17','-O2','-D','TRON_EMBED_KERNEL','-I',$src,'-I',$build,
              (Join-Path $src 'main.cpp'), (Join-Path $src 'crypto.cpp'), (Join-Path $src 'ocl.cpp'),
              '-o', (Join-Path $build 'tron-vanity.exe'))
    & $zig @args
    if ($LASTEXITCODE -ne 0) { throw 'build failed' }
} finally { Pop-Location }
Write-Host "built: $build\tron-vanity.exe"
Write-Host "hint: copy build\tron-vanity.exe next to the .bat files (or use make_release.ps1) to run it."
