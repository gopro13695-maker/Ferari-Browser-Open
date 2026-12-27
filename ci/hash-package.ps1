param([Parameter(Mandatory=$true)][string]$Directory)
$ErrorActionPreference='Stop'
$p=(Resolve-Path -LiteralPath $Directory).Path
$hashes=Get-ChildItem -LiteralPath $p -File -Recurse | Where-Object { $_.Name -ne 'SHA256.txt' } | Sort-Object FullName | ForEach-Object {
    $relative=$_.FullName.Substring($p.Length+1).Replace('\','/')
    ((Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()+'  '+$relative)
}
$hashes | Set-Content -LiteralPath (Join-Path $p 'SHA256.txt') -Encoding utf8