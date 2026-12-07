# Builds the Windows download: dist\Sublyte-<version>-Windows.zip
#
#   powershell -ExecutionPolicy Bypass -File bin\package.ps1
#
# Needs a Release build first. Takes the source snapshot from git HEAD (the
# AGPL asks that the source comes with the program). CI runs this on a tag.

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root

$version = ([regex]::Match((Get-Content CMakeLists.txt -Raw), 'project\(Sublyte VERSION ([0-9.]+)')).Groups[1].Value
if (-not $version) { throw 'No version found in CMakeLists.txt' }
$name = "Sublyte-$version-Windows"
$dist = Join-Path $root 'dist'
$pkg  = Join-Path $dist $name
$rel  = Join-Path $root 'build\Sublyte_artefacts\Release'

if (-not (Test-Path "$rel\VST3\Sublyte.vst3")) { throw 'Build Release first (VST3 not found).' }
if (Test-Path $pkg) { Remove-Item -LiteralPath $pkg -Recurse -Force }
if (Test-Path "$dist\$name.zip") { Remove-Item -LiteralPath "$dist\$name.zip" -Force }
New-Item -ItemType Directory -Force $pkg, "$pkg\Source" | Out-Null

function Write-Text ([string]$path, [string]$text) {
    # CRLF and no byte-order mark, so Notepad and cmd are both happy
    [IO.File]::WriteAllText($path, ($text -replace "`r?`n", "`r`n"), (New-Object Text.UTF8Encoding $false))
}

# --- the app, the plugin, licences, source ----------------------------------
Copy-Item -Recurse "$rel\VST3\Sublyte.vst3" $pkg
Copy-Item "$rel\Standalone\Sublyte.exe" $pkg
Copy-Item LICENSE "$pkg\LICENSE.txt"
Write-Text "$pkg\CREDITS.txt" (Get-Content (Join-Path $PSScriptRoot 'package-credits.txt') -Raw).Replace('{{VERSION}}', $version)
git archive --format=zip -o "$pkg\Source\Sublyte-$version-source.zip" HEAD
if ($LASTEXITCODE -ne 0) { throw 'git archive failed' }

# --- installer: the plugin where every DAW finds it ---------------------------
Write-Text "$pkg\install.ps1" @'
# Installs Sublyte.vst3 (from this folder) where every DAW can find it.
$ErrorActionPreference = 'Stop'
$src = Join-Path $PSScriptRoot 'Sublyte.vst3'
$binary = 'Contents\x86_64-win\Sublyte.vst3'

$userDir = Join-Path $env:LOCALAPPDATA 'Programs\Common\VST3'
New-Item -ItemType Directory -Force $userDir | Out-Null
if (Test-Path "$userDir\Sublyte.vst3") { Remove-Item -Recurse -Force "$userDir\Sublyte.vst3" }
Copy-Item -Recurse -Force $src "$userDir\"
Get-ChildItem -Recurse "$userDir\Sublyte.vst3" -File | Unblock-File
Write-Host "Installed for you:      $userDir\Sublyte.vst3"

$sysDir = 'C:\Program Files\Common Files\VST3'
$cmd = "New-Item -ItemType Directory -Force '$sysDir' | Out-Null; " +
       "if (Test-Path '$sysDir\Sublyte.vst3') { Remove-Item -Recurse -Force '$sysDir\Sublyte.vst3' }; " +
       "Copy-Item -Recurse -Force '$src' '$sysDir\'; " +
       "Get-ChildItem -Recurse '$sysDir\Sublyte.vst3' -File | Unblock-File"
try {
    Start-Process powershell -Verb RunAs -ArgumentList '-NoProfile', '-Command', $cmd -Wait
    $installed = Join-Path "$sysDir\Sublyte.vst3" $binary
    if ((Test-Path $installed) -and (Get-FileHash $installed).Hash -eq (Get-FileHash (Join-Path $src $binary)).Hash) {
        Write-Host "Installed system-wide: $sysDir\Sublyte.vst3"
    } else {
        Write-Host 'The system-wide copy did not complete: run "Install Sublyte.bat" again.'
    }
} catch {
    Write-Host 'System-wide install skipped (permission not given). Most DAWs still find the personal copy.'
}
Write-Host "`nDone. Open your music software, re-scan plugins, and add 'Sublyte' as an instrument."
'@

Write-Text "$pkg\Install Sublyte.bat" @'
@echo off
title Install Sublyte
echo Installing the Sublyte plugin... (Windows will ask for permission: click Yes)
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1"
echo.
pause
'@

# --- read me --------------------------------------------------------------------
Write-Text "$pkg\READ ME FIRST.txt" @"
Sublyte $version - a calm loop synth for jamming
================================================

Needs: Windows 10 or 11 (64-bit). On a Mac? Get the macOS zip from the same page.

TIP BEFORE YOU START: right-click the .zip > Properties > tick "Unblock" > OK,
then extract it. That avoids most Windows security pop-ups.


1) JUST PLAY - no music software needed
---------------------------------------
- Double-click Sublyte.exe.
- If Windows says "Windows protected your PC": click "More info" > "Run anyway".
  (Windows says that about any app that isn't from a big company.)
- Click "Options" (top-left of the window) to pick your speakers or headphones,
  and to turn on a MIDI keyboard if you have one.
- Pick a mood, press Roll, press Play, and play along.


2) USE IT IN MUSIC SOFTWARE (REAPER, Ableton, FL Studio, Cakewalk, Bitwig ...)
------------------------------------------------------------------------------
- Double-click "Install Sublyte.bat" and click Yes when Windows asks.
- Open your music software, re-scan plugins, and add "Sublyte" as an instrument.
- Sublyte plays when your DAW plays, at your DAW's tempo.


3) PLAYING ALONG
----------------
- Each chord card shows its notes; the notes of the scale are listed under the loop.
- The next chord glows just before it arrives.
- Roll changes the chords and the sounds. Click a padlock to keep the chords, or
  one layer's sound, while you roll the rest. Back undoes a roll.
- Click any chord to change it. Variation sets how much each pass changes.
- Fine-tune on any layer shapes its sound; hover over anything and the bar at the
  bottom says what it does.
- Instruments (top right) lists every instrument with an on / off switch. Off,
  the dice never roll it and the layer menus leave it out.


Sublyte is free software (GNU AGPLv3, see LICENSE.txt); its source code is in
the Source folder. Recordings: Versilian Studios and the sfzinstruments
collection, public domain (see CREDITS.txt).
"@

# --- zip -------------------------------------------------------------------------
# Entry names are written with "/" by hand: under PowerShell 5.1 both
# Compress-Archive and ZipFile.CreateFromDirectory write "\", which unzip
# tools outside Windows turn into odd file names.
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$zip = [IO.Compression.ZipFile]::Open("$dist\$name.zip", [IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($file in Get-ChildItem -LiteralPath $pkg -Recurse -File) {
        $entry = $name + '/' + $file.FullName.Substring($pkg.Length + 1).Replace('\', '/')
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $file.FullName, $entry, [IO.Compression.CompressionLevel]::Optimal)
    }
} finally { $zip.Dispose() }
$size = (Get-Item "$dist\$name.zip").Length / 1MB
Write-Host ('Created dist\{0}.zip ({1:N1} MB)' -f $name, $size)
