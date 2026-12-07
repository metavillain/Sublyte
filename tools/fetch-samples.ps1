# Downloads the raw recordings Sublyte's sample sounds are made from.
#
#   powershell -ExecutionPolicy Bypass -File tools\fetch-samples.ps1
#
# Sources, every one CC0 1.0 (public domain). Credit is given in README.md and
# the About box anyway:
#   - VSCO 2 Community Edition by Versilian Studios (Sam Gossner),
#     https://github.com/sgossner/VSCO-2-CE: solo violin, violin, viola and
#     cello sections, harp, upright piano.
#   - Versilian Community Sample Library (VCSL), https://github.com/sgossner/VCSL:
#     dan tranh, bowed psaltery.
#   - The sfzinstruments collection, https://github.com/sfzinstruments: the
#     Aliexpress erhu, the Karoryfer x bigcat cello (played by Kamila Borowiak),
#     Cithara Barbarica (a medieval lyre), the Hungarian zither.
#
# The raw files (~530 MB) land in build\samples-raw\ and are never committed.
# tools\SampleBuilder turns them into the small compressed set in assets\samples\,
# which IS committed, so a fresh clone builds without this download.
#
# Each source is pinned to one commit so the same files come down on every
# machine. Only one take per note is fetched. Files already present with the
# right size are skipped, so a re-run resumes.

param([string]$Out = (Join-Path (Split-Path $PSScriptRoot -Parent) 'build\samples-raw'))

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'   # Invoke-WebRequest is 10x slower with the progress bar

# dest: the folder under $Out the repo's paths land in ('' = $Out itself, kept
# for VSCO so the original layout does not move). pick: path prefix -> the
# regular expression a file name in it must match.
$sources = @(
    @{ repo = 'sgossner/VSCO-2-CE'; commit = '440300901dfe9275fd84e0b7763af1f8443ae62e'; dest = ''
       pick = [ordered]@{
           'Strings/Solo Violin/Arco Vib/'   = '\.wav$'
           'Strings/Violin Section/susVib/'  = '\.wav$'
           'Strings/Viola Section/susvib/'   = '\.wav$'
           'Strings/Cello Section/susvib/'   = '\.wav$'
           'Strings/Harp/'                   = '\.wav$'
           'Keys/Upright Piano/'             = '^Player_dyn[12]_.*\.wav$' } },
    @{ repo = 'sgossner/VCSL'; commit = 'c1ea7bcc3c7309650ab0da9d15c9cd1fbc4a4c7e'; dest = 'VCSL'
       pick = [ordered]@{
           'Chordophones/Zithers/Dan Tranh/Normal/'                  = '(?i)_mf_1\.wav$'
           'Chordophones/Zithers/Psaltery, Bowed and Plucked/LongBow/' = '\.wav$' } },
    @{ repo = 'sfzinstruments/aliexpress-erhu'; commit = '6615047b2fd06126877483e97b8bb4af9d00b080'; dest = 'erhu'
       pick = [ordered]@{ 'Samples/sus/' = '_rr1\.wav$' } },
    @{ repo = 'sfzinstruments/karoryfer-bigcat.cello'; commit = '6fd75fbfc1dbb3109bf26220ba1adea46188a18b'; dest = 'cello'
       pick = [ordered]@{ 'Samples/sus/' = '_mf_d\.wav$' } },
    @{ repo = 'sfzinstruments/cithara-barbarica'; commit = 'a47c10dc4a26538a8a56d31d3436488138292ca2'; dest = 'cithara'
       pick = [ordered]@{ 'Samples/finger/' = '_rr1\.wav$' } },
    @{ repo = 'sfzinstruments/hungarian_zither'; commit = '973d9445ba890661a4f4cd8e417d36134fb5f337'; dest = 'zither'
       pick = [ordered]@{ 'Samples/mel/' = '_rr1\.flac$' } })

$files = foreach ($s in $sources) {
    $tree = Invoke-RestMethod "https://api.github.com/repos/$($s.repo)/git/trees/$($s.commit)?recursive=1" `
                -Headers @{ 'User-Agent' = 'sublyte-build' }
    if ($tree.truncated) { throw "$($s.repo): the file list came back truncated" }
    foreach ($f in $tree.tree) {
        if ($f.type -ne 'blob') { continue }
        foreach ($prefix in $s.pick.Keys) {
            $name = $f.path.Substring([Math]::Min($prefix.Length, $f.path.Length))
            if ($f.path.StartsWith($prefix) -and $name -notmatch '/' -and $name -match $s.pick[$prefix]) {
                [pscustomobject]@{ source = $s; path = $f.path; size = $f.size }
            }
        }
    }
}

$total = ($files | Measure-Object size -Sum).Sum
Write-Host ('{0} files, {1:N0} MB -> {2}' -f $files.Count, ($total / 1MB), $Out)

$done = 0
foreach ($f in $files) {
    $dest = Join-Path (Join-Path $Out $f.source.dest) ($f.path -replace '/', '\')
    if ((Test-Path -LiteralPath $dest) -and (Get-Item -LiteralPath $dest).Length -eq $f.size) { $done++; continue }
    New-Item -ItemType Directory -Force (Split-Path $dest) | Out-Null
    # Escape each path segment: some file names contain '#' (sharps), which
    # EscapeUriString leaves alone and the server then reads as a fragment.
    $escaped = ($f.path -split '/' | ForEach-Object { [Uri]::EscapeDataString($_) }) -join '/'
    $url = "https://raw.githubusercontent.com/$($f.source.repo)/$($f.source.commit)/$escaped"
    Invoke-WebRequest $url -OutFile $dest -UseBasicParsing
    if ((Get-Item -LiteralPath $dest).Length -ne $f.size) { throw "Size mismatch: $($f.source.repo) $($f.path)" }
    $done++
    if ($done % 25 -eq 0) { Write-Host "  $done / $($files.Count)" }
}
Write-Host "Done: $done / $($files.Count) files in $Out"
