# One command to build Sublyte and run every check.
#
#   powershell -ExecutionPolicy Bypass -File bin\check.ps1 [-Samples] [-Icon] [-SkipPluginval]
#
#   -Samples        first rebuild assets\samples from build\samples-raw
#                   (tools\fetch-samples.ps1 downloads those once)
#   -Icon           first redraw assets\icon (tools\IconBuilder.cpp)
#   -SkipPluginval  for a quick loop; the full check includes it
#
# 1. configure + build (Release), 0 warnings     logs -> build\logs\
# 2. audio tests through the real VST3 (--test)   build\logs\test-results.txt
# 3. CPU benchmark                                build\logs\benchmark.txt
# 4. pluginval, strictness 10 (pinned version, downloaded once into build\tools)
# 5. UI snapshots                                 build\snapshots\
#
# Exit code = number of failed steps.

param([switch]$Samples, [switch]$Icon, [switch]$SkipPluginval)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'toolchain.ps1')
Set-Location $ProjectRoot

$pluginvalVersion = 'v1.0.4'
$logs     = Join-Path $ProjectRoot 'build\logs'
$vst3     = Join-Path $ProjectRoot 'build\Sublyte_artefacts\Release\VST3\Sublyte.vst3'
$testHost = Join-Path $ProjectRoot 'build\SublyteTestHost_artefacts\Release\SublyteTestHost.exe'
New-Item -ItemType Directory -Force $logs | Out-Null

$summary = New-Object System.Collections.Generic.List[string]
$failed = 0

function Add-Line ([string]$label, [bool]$ok, [string]$detail) {
    $script:summary.Add(('{0,-12} {1}  {2}' -f $label, $(if ($ok) { 'OK  ' } else { 'FAIL' }), $detail))
    if (-not $ok) { $script:failed++ }
}

# --- 1. build -------------------------------------------------------------------
Write-Host '== Building (Release)...'
$t = Get-Date
& $CMake -B build @Generator *> (Join-Path $logs 'configure.log')
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed: see build\logs\configure.log' }

if ($Samples) {
    Write-Host '== Rebuilding the sample set...'
    & $CMake --build build --config Release --target SampleBuilder *> (Join-Path $logs 'build-samplebuilder.log')
    if ($LASTEXITCODE -ne 0) { throw 'SampleBuilder did not build: see build\logs\build-samplebuilder.log' }
    $raw = Join-Path $ProjectRoot 'build\samples-raw'
    if (-not (Test-Path $raw)) { throw 'build\samples-raw is missing: run tools\fetch-samples.ps1 first' }
    & (Join-Path $ProjectRoot 'build\SampleBuilder_artefacts\Release\SampleBuilder.exe') $raw (Join-Path $ProjectRoot 'assets\samples') *> (Join-Path $logs 'samples.txt')
    $code = $LASTEXITCODE
    Add-Line 'Samples' ($code -eq 0) ((Get-Content (Join-Path $logs 'samples.txt') | Select-Object -Last 1).Trim())
    & $CMake -B build @Generator *> (Join-Path $logs 'configure.log')   # picks up new .ogg files
}

if ($Icon) {
    Write-Host '== Redrawing the icon...'
    & $CMake --build build --config Release --target IconBuilder *> (Join-Path $logs 'build-iconbuilder.log')
    if ($LASTEXITCODE -ne 0) { throw 'IconBuilder did not build: see build\logs\build-iconbuilder.log' }
    & (Join-Path $ProjectRoot 'build\IconBuilder_artefacts\Release\IconBuilder.exe') (Join-Path $ProjectRoot 'assets\icon') *> (Join-Path $logs 'icon.txt')
    $code = $LASTEXITCODE
    Add-Line 'Icon' ($code -eq 0) ((Get-Content (Join-Path $logs 'icon.txt') | Select-Object -Last 1).Trim())
    & $CMake -B build @Generator *> (Join-Path $logs 'configure.log')   # picks the icon up if it was missing
}

& $CMake --build build --config Release --parallel *> (Join-Path $logs 'build.log')
if ($LASTEXITCODE -ne 0) {
    Select-String -Path (Join-Path $logs 'build.log') -Pattern ': error' | Select-Object -First 20 | ForEach-Object { $_.Line }
    throw 'Build failed: see build\logs\build.log'
}
$warnings = @(Select-String -Path (Join-Path $logs 'build.log') -Pattern ': warning [A-Z]+\d+' | ForEach-Object { $_.Line } | Sort-Object -Unique)
Add-Line 'Build' ($warnings.Count -eq 0) ('{0}s, {1} warning(s)' -f [int]((Get-Date) - $t).TotalSeconds, $warnings.Count)
$warnings | Select-Object -First 10 | ForEach-Object { Write-Host "   $_" }

# --- 2-3. test host -------------------------------------------------------------
function Invoke-TestHost ([string]$label, [string]$logName, [string[]]$hostArgs) {
    Write-Host "== $label..."
    $log = Join-Path $logs $logName
    & $testHost @hostArgs *> $log
    $code = $LASTEXITCODE
    Get-Content $log | Where-Object { $_ -match 'FAIL' } | ForEach-Object { Write-Host "   $_" }
    $line = Get-Content $log | Where-Object { $_.Trim() } | Select-Object -Last 1
    Add-Line $label ($code -eq 0) $line.Trim()
}

Invoke-TestHost 'Audio tests' 'test-results.txt' @('--test', $vst3)
Invoke-TestHost 'Benchmark'   'benchmark.txt'    @('--bench')

# --- 4. pluginval ---------------------------------------------------------------
if (-not $SkipPluginval) {
    Write-Host "== pluginval $pluginvalVersion (strictness 10)..."
    $pvDir = Join-Path $ProjectRoot "build\tools\pluginval-$pluginvalVersion"
    $pv = Join-Path $pvDir 'pluginval.exe'
    if (-not (Test-Path $pv)) {
        New-Item -ItemType Directory -Force $pvDir | Out-Null
        $zip = Join-Path $pvDir 'pluginval_Windows.zip'
        Invoke-WebRequest "https://github.com/Tracktion/pluginval/releases/download/$pluginvalVersion/pluginval_Windows.zip" -OutFile $zip
        Expand-Archive $zip -DestinationPath $pvDir -Force
        Remove-Item -LiteralPath $zip
    }
    # CLAUDE.md invariant 4: the plugin under test keeps its MIDI assignments
    # in a folder of its own, not in the user's settings
    $env:SUBLYTE_SETTINGS_DIR = Join-Path $ProjectRoot 'build\pluginval-settings'
    $p = Start-Process -FilePath $pv -NoNewWindow -Wait -PassThru `
            -ArgumentList '--strictness-level', '10', '--timeout-ms', '600000', '--validate', "`"$vst3`"" `
            -RedirectStandardOutput (Join-Path $logs 'pluginval.txt')
    Remove-Item Env:\SUBLYTE_SETTINGS_DIR
    $tail = Get-Content (Join-Path $logs 'pluginval.txt') | Where-Object { $_ -match 'SUCCESS|FAIL|\*\*\*' } | Select-Object -Last 1
    Add-Line 'pluginval' ($p.ExitCode -eq 0) "strictness 10  $tail"
}

# --- 5. snapshots ---------------------------------------------------------------
Write-Host '== UI snapshots...'
$snaps = Join-Path $ProjectRoot 'build\snapshots'
& $testHost --snapshot $snaps *> (Join-Path $logs 'snapshots.txt')
Add-Line 'Snapshots' ($LASTEXITCODE -eq 0) ('build\snapshots\ ({0} images)' -f @(Get-ChildItem $snaps -Filter '*.png').Count)

# --- summary --------------------------------------------------------------------
$size = (Get-Item (Join-Path $vst3 'Contents\x86_64-win\Sublyte.vst3')).Length
$summary.Add(('{0,-12} {1:N1} MB' -f 'Plugin size', ($size / 1MB)))
Write-Host ''
$summary | ForEach-Object { Write-Host "  $_" }
exit $failed
