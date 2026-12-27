[CmdletBinding()]
param([Parameter(Mandatory = $true)][string]$BuildDir, [string]$SourceRoot, [switch]$Headless)
# Run against the *already built* production release, with headers from the same checkout.
# No CMake configure/build, visible GUI, live account/model, or external network.
# -Headless adds an ephemeral Chromium renderer with offline resource fixtures.
$ErrorActionPreference = 'Stop'
$build = (Resolve-Path -LiteralPath $BuildDir).Path
if (!$SourceRoot) {
    $entry = @(Get-Content -LiteralPath (Join-Path $build 'CMakeCache.txt') |
        Where-Object { $_.StartsWith('CMAKE_HOME_DIRECTORY:INTERNAL=') })
    if ($entry.Count -ne 1) { throw 'Cannot identify source headers for these release libraries. Use -SourceRoot.' }
    $SourceRoot = $entry[0].Substring('CMAKE_HOME_DIRECTORY:INTERNAL='.Length)
}
$src = (Resolve-Path -LiteralPath (Join-Path $SourceRoot 'src')).Path
$fixture = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot 'HellySprintAcceptance.cpp')).Path
$archives = @('glass_helly.lib', 'glass_data.lib', 'transport\lib\libcurl.lib') |
    ForEach-Object { (Resolve-Path -LiteralPath (Join-Path $build $_)).Path }
Write-Host ('glass_helly.lib SHA256: ' + (Get-FileHash -LiteralPath $archives[0] -Algorithm SHA256).Hash)
if (!(Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$vs) { throw 'Visual Studio x64 build tools required.' }
    $vcvars = (Resolve-Path -LiteralPath (Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat')).Path
    $env:VSCMD_SKIP_SENDTELEMETRY = '1'
    $lines = & $env:ComSpec /d /c ('call "' + $vcvars + '" >nul && set')
    if ($LASTEXITCODE -ne 0) { throw 'Visual Studio environment initialization failed.' }
    foreach ($line in $lines) {
        $i = $line.IndexOf('=')
        if ($i -gt 0) { [Environment]::SetEnvironmentVariable($line.Substring(0,$i), $line.Substring($i+1), 'Process') }
    }
}
$scratch = Join-Path ([IO.Path]::GetTempPath()) ('Glass-Helly-QA-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch | Out-Null
$obj = Join-Path $scratch 'acceptance.obj'
$exe = Join-Path $scratch 'acceptance.exe'
try {
    $syslibs = @('winsqlite3','ole32','normaliz','crypt32','secur32','iphlpapi','shell32','bcrypt','ws2_32','user32','gdi32','oleaut32','uuid','comdlg32','advapi32') |
        ForEach-Object { $_ + '.lib' }
    $flags = @('/nologo','/utf-8','/EHsc','/std:c++20','/MT','/O2','/DNDEBUG','/DWIN32','/D_WINDOWS',('/I'+$src),('/Fo'+$obj),('/Fe'+$exe),$fixture)
    & cl.exe @flags @archives @syslibs /link /incremental:no
    if ($LASTEXITCODE -ne 0) { throw "Compilation failed ($LASTEXITCODE)." }
    & $exe
    $code = $LASTEXITCODE
    if ($Headless) {
        & node.exe (Join-Path $PSScriptRoot 'HellySprintDOM.mjs') $exe
        if ($LASTEXITCODE -ne 0) { $code = $LASTEXITCODE }
    }
} finally {
    foreach ($file in @($obj,$exe)) { if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file } }
    if (!(Get-ChildItem -LiteralPath $scratch -Force)) { Remove-Item -LiteralPath $scratch }
}
exit $code
