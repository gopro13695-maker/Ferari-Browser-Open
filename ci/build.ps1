$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $root
# The CI helper selects VS x64 and explicitly enables public data policy, not Store-only runtime gating.
# Explicit build and test outputs are recorded; hosted runner images/toolchains are not immutable.
& python GLASS/tools/compile_tabler.py --check
if ($LASTEXITCODE -ne 0) { throw 'Tabler asset manifest validation failed' }
& (Join-Path $PSScriptRoot 'ensure-webview2.ps1')
& cmd.exe /d /c ci\build-native.cmd
if ($LASTEXITCODE -ne 0) {
    # Only the synthetic three-tab fixture log, on an ephemeral CI runner. No user profiles/logs.
    $latest=Get-ChildItem -LiteralPath $env:TEMP -Directory -Filter 'GLASS-PoC-*' -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^GLASS-PoC-\d+-\d+$' } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($latest) {
      $fixture=Join-Path $latest.FullName 'poc.log'
      if (Test-Path -LiteralPath $fixture -PathType Leaf) { Get-Content -LiteralPath $fixture | Where-Object { $_ -match '^(runtime=[0-9.]+ count=\d+|(?:PASS|FAIL) code=\d+ stage=\d+ hr=0x[0-9a-fA-F]+)$' } | ForEach-Object { Write-Host "Controlled fixture: $_" } }
    }
    throw 'Native configure/build/tests failed'
}
# Record the exact source and runner-observed tools for provenance. Never read private Git identity.
$commit = (& git rev-parse HEAD).Trim()
if ($LASTEXITCODE -ne 0 -or $commit -notmatch '^[a-fA-F0-9]{40}$') { throw 'Missing Git source commit' }
$build = Join-Path $root 'GLASS/out/release'
$exe = Join-Path $build 'Ferari Browser.exe'
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Expected binary missing' }
$v = (Get-Item -LiteralPath $exe).VersionInfo
if ($v.ProductName -ne 'Ferari Browser' -or $v.OriginalFilename -ne 'Ferari Browser.exe') { throw 'Unexpected executable metadata' }
$cache = Get-Content -LiteralPath (Join-Path $build 'CMakeCache.txt')
$cmake = @($cache | Where-Object { $_ -match '^CMAKE_CACHE_(MAJOR|MINOR|PATCH)_VERSION:' })
$msvc = Get-Content -LiteralPath (Get-ChildItem -LiteralPath (Join-Path $build 'CMakeFiles') -Recurse -Filter 'CMakeCXXCompiler.cmake' -File | Select-Object -First 1 -ExpandProperty FullName) | Where-Object { $_ -match '^set\(CMAKE_CXX_COMPILER_VERSION ' }
$dist = Join-Path $root 'dist/unsigned'
if (Test-Path -LiteralPath $dist) { throw 'Build distribution directory must not pre-exist' }
New-Item -ItemType Directory -Force -Path (Join-Path $dist 'licenses') | Out-Null
$required = @('Curl-LICENSE.txt','JSON-LICENSE.txt','Tabler-LICENSE.txt','WebView2-LICENSE.txt','WebView2-NOTICE.txt')
Copy-Item -LiteralPath $exe -Destination $dist
foreach ($name in $required) { Copy-Item -LiteralPath (Join-Path $build $name) -Destination (Join-Path $dist 'licenses') }
Copy-Item -LiteralPath (Join-Path $root 'LICENSE') -Destination (Join-Path $dist 'LICENSE')
Copy-Item -LiteralPath (Join-Path $root 'THIRD-PARTY.md') -Destination (Join-Path $dist 'THIRD-PARTY.md')
@('Ferari Browser unsigned CI artifact', "Source commit: $commit", "Product version: $($v.ProductVersion)", "Runner OS: $env:RUNNER_OS", "Runner image: $env:ImageOS $env:ImageVersion", "WebView2 runtime: $env:FERARI_CI_RUNTIME_VERSION", "CMake version: $($cmake -join '; ')", "CXX version: $($msvc -join '; ')") | Set-Content -LiteralPath (Join-Path $dist 'BUILD-INFO.txt') -Encoding utf8
# Outputs are intentionally allowlisted; no test executables, build cache or private data enter releases.
& (Join-Path $PSScriptRoot 'hash-package.ps1') -Directory $dist