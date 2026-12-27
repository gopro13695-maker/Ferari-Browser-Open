# GitHub-hosted runner only: ensure the environment can execute the real WebView2 integration test.
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
if ($env:GITHUB_ACTIONS -cne 'true' -or $env:RUNNER_OS -cne 'Windows' -or $env:RUNNER_ENVIRONMENT -cne 'github-hosted') {
    throw 'This provisioning step is limited to disposable GitHub-hosted Windows CI.'
}
$root=Split-Path -Parent $PSScriptRoot
$sdkLine=(Get-Content -LiteralPath (Join-Path $root 'GLASS/CMakeLists.txt') | Where-Object { $_ -match '^set\(WV_VERSION\s+\d+\.\d+\.\d+\.\d+\)' })
if (@($sdkLine).Count -ne 1 -or $sdkLine -notmatch '^set\(WV_VERSION\s+(\d+\.\d+\.(\d+)\.\d+)\)') { throw 'Cannot determine pinned WebView2 SDK build' }
$minBuild=[int]$Matches[2]
$id='{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}'
$locations=@("HKLM:\SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients\$id", "HKCU:\Software\Microsoft\EdgeUpdate\Clients\$id")
function Get-RuntimeVersion {
    $found=@(foreach ($p in $locations) {
      $v=(Get-ItemProperty -LiteralPath $p -Name pv -ErrorAction SilentlyContinue)
      if ($v -and $v.pv -match '^\d+\.\d+\.\d+\.\d+$' -and ([version]$v.pv).Major -gt 0) { [version]$v.pv }
    })
    if ($found.Count -gt 0) { $found | Sort-Object -Descending | Select-Object -First 1 }
}
$v=Get-RuntimeVersion
Write-Host "Hosted runtime before test: $v; pinned SDK build component: $minBuild"
if (!$v -or $v.Build -lt $minBuild) {
    # Official Microsoft bootstrapper URL documented in MicrosoftEdge/WebView2Samples.
    # The rolling installer is not packaged in Ferari, and must be publisher-validated before execution.
    $installer=Join-Path $env:RUNNER_TEMP 'MicrosoftEdgeWebview2Setup.exe'
    Invoke-WebRequest -Uri 'https://go.microsoft.com/fwlink/p/?LinkId=2124703' -OutFile $installer
    $sig=Get-AuthenticodeSignature -LiteralPath $installer
    if ($sig.Status -ne 'Valid' -or !$sig.SignerCertificate -or $sig.SignerCertificate.Subject -notmatch '(?:^|,\s*)CN=Microsoft Corporation(?:,|$)') { throw 'Official Microsoft installer must have a valid matching publisher signature' }
    Write-Host "Verified Microsoft bootstrapper SHA256: $((Get-FileHash -LiteralPath $installer -Algorithm SHA256).Hash)"
    $p=Start-Process -FilePath $installer -ArgumentList '/silent','/install' -Wait -PassThru -WindowStyle Hidden
    if ($p.ExitCode -ne 0) { throw "WebView2 runtime bootstrapper exit code: $($p.ExitCode)" }
    for ($i=0; $i -lt 12; $i++) { $v=Get-RuntimeVersion; if ($v -and $v.Build -ge $minBuild) { break }; Start-Sleep -Seconds 5 }
}
if (!$v -or $v.Build -lt $minBuild) { throw 'Runner still lacks SDK-compatible stable Evergreen runtime; integration test cannot run securely.' }
foreach ($name in @('WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS','WEBVIEW2_USER_DATA_FOLDER','WEBVIEW2_BROWSER_EXECUTABLE_FOLDER','WEBVIEW2_PIPE_FOR_SCRIPT_DEBUGGER','WEBVIEW2_RELEASE_CHANNEL_PREFERENCE','WEBVIEW2_RELEASE_CHANNELS')) {
    if ([Environment]::GetEnvironmentVariable($name)) { throw "Hosted runtime environment override exists: $name (values not logged; app rejects overrides)." }
}
$env:FERARI_CI_RUNTIME_VERSION=$v.ToString()
Write-Host "SDK-compatible Evergreen runtime: $v"