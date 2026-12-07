# Downloads the raw recordings Sublyte's sample sounds are made from.
#
#   powershell -ExecutionPolicy Bypass -File tools\fetch-samples.ps1
#
# Source: VSCO 2 Community Edition by Versilian Studios (Sam Gossner),
# https://github.com/sgossner/VSCO-2-CE, CC0 1.0 (public domain). Credit is
# asked for and given in README.md and the About box.
#
# The raw WAVs (~440 MB) land in build\samples-raw\ and are never committed.
# tools\SampleBuilder turns them into the small compressed set in assets\samples\,
# which IS committed, so a fresh clone builds without this download.
#
# Pinned to one commit so the same files come down on every machine. Files
# already present with the right size are skipped, so a re-run resumes.

param([string]$Out = (Join-Path (Split-Path $PSScriptRoot -Parent) 'build\samples-raw'))

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'   # Invoke-WebRequest is 10x slower with the progress bar

$commit = '440300901dfe9275fd84e0b7763af1f8443ae62e'
$folders = @(
    'Strings/Solo Violin/Arco Vib/',
    'Strings/Violin Section/susVib/',
    'Strings/Viola Section/susvib/',
    'Strings/Cello Section/susvib/',
    'Strings/Harp/',
    'Keys/Upright Piano/Player_dyn1_',
    'Keys/Upright Piano/Player_dyn2_')

$tree = Invoke-RestMethod "https://api.github.com/repos/sgossner/VSCO-2-CE/git/trees/${commit}?recursive=1" `
            -Headers @{ 'User-Agent' = 'sublyte-build' }
$files = $tree.tree | Where-Object {
    $p = $_.path
    $_.type -eq 'blob' -and $p -like '*.wav' -and ($folders | Where-Object { $p.StartsWith($_) })
}

$total = ($files | Measure-Object size -Sum).Sum
Write-Host ('{0} files, {1:N0} MB -> {2}' -f $files.Count, ($total / 1MB), $Out)

$done = 0
foreach ($f in $files) {
    $dest = Join-Path $Out ($f.path -replace '/', '\')
    if ((Test-Path -LiteralPath $dest) -and (Get-Item -LiteralPath $dest).Length -eq $f.size) { $done++; continue }
    New-Item -ItemType Directory -Force (Split-Path $dest) | Out-Null
    # Escape each path segment: some file names contain '#' (sharps), which
    # EscapeUriString leaves alone and the server then reads as a fragment.
    $escaped = ($f.path -split '/' | ForEach-Object { [Uri]::EscapeDataString($_) }) -join '/'
    $url = "https://raw.githubusercontent.com/sgossner/VSCO-2-CE/$commit/$escaped"
    Invoke-WebRequest $url -OutFile $dest -UseBasicParsing
    if ((Get-Item -LiteralPath $dest).Length -ne $f.size) { throw "Size mismatch: $($f.path)" }
    $done++
    if ($done % 25 -eq 0) { Write-Host "  $done / $($files.Count)" }
}
Write-Host "Done: $done / $($files.Count) files in $Out"
