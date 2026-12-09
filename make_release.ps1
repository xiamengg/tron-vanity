$ErrorActionPreference='Stop'
$root = $PSScriptRoot

# 1) build
& (Join-Path $root 'build.ps1')
$exe = Join-Path $root 'build\tron-vanity.exe'
if (-not (Test-Path $exe)) { throw "build output not found: $exe" }

# 2) prepare clean release dir
$relRoot = Join-Path $root 'release'
$pkg = Join-Path $relRoot 'tron-vanity-windows'
if (Test-Path $relRoot) { Remove-Item $relRoot -Recurse -Force }
New-Item -ItemType Directory -Force $pkg | Out-Null

Copy-Item $exe (Join-Path $pkg 'tron-vanity.exe')
Copy-Item (Join-Path $root 'README.md') $pkg
Copy-Item (Join-Path $root 'LICENSE') $pkg
Copy-Item (Join-Path $root 'NOTICE.md') $pkg
Copy-Item (Join-Path $root 'address.txt') $pkg
Copy-Item (Join-Path $root 'diy.txt') $pkg
Copy-Item (Join-Path $root 'verify.mjs') $pkg
Copy-Item (Join-Path $root 'verify_all.mjs') $pkg
Copy-Item (Join-Path $root 'package.json') $pkg
Copy-Item (Join-Path $root 'tron-vanity.ini') $pkg
Copy-Item (Join-Path $root 'match.txt.example') $pkg
Copy-Item (Join-Path $root 'docs\快速开始.md') (Join-Path $pkg '快速开始.md')

$bats = Get-ChildItem $root -File -Filter '*.bat'
foreach ($b in $bats) { Copy-Item $b.FullName $pkg }

# optional: bundle node_modules for offline verification
if (Test-Path (Join-Path $root 'node_modules')) {
    Copy-Item (Join-Path $root 'node_modules') (Join-Path $pkg 'node_modules') -Recurse
    Write-Host 'bundled node_modules for offline verification'
} else {
    Write-Warning 'node_modules not found. Run "npm install" first if you want the release to verify offline (otherwise users can npm install).'
}

# 3) safety check: never ship results / cache / state
$forbidden = Get-ChildItem $pkg -Recurse -File | Where-Object {
    $_.Name -match '地址\.txt$' -or $_.Name -match '^found\.txt$' -or $_.Name -match '^运行状态\.txt$' -or $_.Name -match '^precomp\.bin$' -or $_.Name -match '\.old_'
}
if ($forbidden) {
    $names = ($forbidden | ForEach-Object { $_.FullName }) -join ', '
    throw "release contains forbidden files (private keys / cache): $names"
}

# 4) SHA256SUMS for top-level files
$sums = @()
Get-ChildItem $pkg -File | Sort-Object Name | ForEach-Object {
    $h = (Get-FileHash $_.FullName -Algorithm SHA256).Hash
    $sums += ($h + '  ' + $_.Name)
}
[IO.File]::WriteAllLines((Join-Path $pkg 'SHA256SUMS.txt'), $sums, (New-Object Text.UTF8Encoding($false)))

# 5) zip
$zip = Join-Path $relRoot 'tron-vanity-windows.zip'
Compress-Archive -Path $pkg -DestinationPath $zip -Force

Write-Host "release dir : $pkg"
Write-Host "release zip : $zip"
Write-Host ("zip sha256  : " + (Get-FileHash $zip -Algorithm SHA256).Hash)
Write-Host 'done. Do NOT add release/ to git (it is in .gitignore).'
