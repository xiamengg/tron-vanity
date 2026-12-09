$ErrorActionPreference='Stop'

function Find-Zig {
    if ($env:ZIG -and (Test-Path $env:ZIG)) { return (Resolve-Path $env:ZIG).Path }
    $cmd = Get-Command zig -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $cand = Join-Path (Split-Path -Parent $PSScriptRoot) 'toolchain\zig\zig.exe'
    if (Test-Path $cand) { return $cand }
    throw "Zig not found. Install Zig 0.14.x and add it to PATH, or set the ZIG environment variable to zig.exe."
}

function Get-BuildDirs {
    param([string]$Root)
    $zigGlobal = Join-Path $env:TEMP 'tron-vanity-zig-global'
    $zigLocal  = Join-Path $env:TEMP 'tron-vanity-zig-local'
    New-Item -ItemType Directory -Force $zigGlobal | Out-Null
    New-Item -ItemType Directory -Force $zigLocal | Out-Null
    return @{ Global = $zigGlobal; Local = $zigLocal }
}
