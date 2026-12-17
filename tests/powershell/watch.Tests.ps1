# Run the actual watch against a fake Steam folder, process and patch day. No game, Git or remote calls.
param([Parameter(Mandatory = $true)][string]$OutDir)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$base = Join-Path ([IO.Path]::GetFullPath($OutDir)) ("watcher's " + [Guid]::NewGuid().ToString('N'))
$tools = Join-Path $base tools
$game = Join-Path $base 'steamapps\common\Test Game'
$local = Join-Path $base 'CDAL'
$watch = Join-Path $tools 'patch-watch.ps1'
$state = Join-Path $local 'patch-watch.json'
$manifest = Join-Path $base 'steamapps\appmanifest_3321460.acf'
$ticket = Join-Path $local 'patch-pending-1.0.0.1.json'
New-Item -ItemType Directory -Force $tools, $local, (Join-Path $game bin64) | Out-Null
$exe = Join-Path $game 'bin64\CrimsonDesert.exe'
Set-Content -LiteralPath $exe -Value 'test'
(Get-Item -LiteralPath $exe).LastWriteTimeUtc = [DateTime]::UtcNow.AddMinutes(-8)
$stamp = (Get-Item -LiteralPath $exe).LastWriteTimeUtc.Ticks.ToString() + '-' + (Get-Item -LiteralPath $exe).Length

function Assert-Equal($actual, $expected) {
    if ($actual -cne $expected) { throw "Expected '$expected', got '$actual' near $($MyInvocation.ScriptLineNumber)" }
}
$real = Get-Content -LiteralPath (Join-Path $root 'tools\patch-watch.ps1') -Raw
if ($real -notmatch 'RepetitionInterval \(New-TimeSpan -Minutes 5\)') { throw 'Expected a five-minute schedule' }
# Keep prompt logic but replace its display, the version and the two-second delay.
$mock = @'
function Get-Process {}
function Start-Sleep {
    if ($env:CASE -eq 'changed') { Add-Content -LiteralPath $exe.FullName -Value 'changing' }
}
$version = '1.0.0.1'
'@
$real = $real.Replace('$vi = $exe.VersionInfo', $mock) -replace '(?m)^\$version = ".*$', ''
$real = $real -replace '(?s)Add-Type -AssemblyName System.Windows.Forms.+?finally \{ \$owner.Dispose\(\) \}', '$answer = "No"'
Set-Content -LiteralPath $watch -Value $real -Encoding UTF8
Set-Content -LiteralPath (Join-Path $tools 'patch-status.ps1') -Value @'
function Publish-PatchDayStatus { Add-Content -LiteralPath "$env:LOCALAPPDATA\published.txt" -Value "$args" }
'@
Set-Content -LiteralPath (Join-Path $tools 'patch-day.ps1') -Value @'
param($GameDir, [switch]$Check, [switch]$NoProgressWindow, [switch]$AutoMerge, [switch]$AutoRepairAI,
      [switch]$Resume, [string]$RunId)
$local = Join-Path $env:LOCALAPPDATA CDAL
Add-Content -LiteralPath "$local\calls" -Value "$Check/$Resume/$NoProgressWindow/$AutoMerge/$AutoRepairAI"
if ($Check) { if ($env:CASE -eq 'known') { exit 0 }; exit 3 }
if ($env:CASE -eq 'busy') { exit 4 }
if ($env:CASE -eq 'missing') { exit 0 }
if ($env:CASE -eq 'stale') { $RunId = 'wrong' }
if ($env:CASE -eq 'pending') {
    $worker = Start-Process powershell.exe -ArgumentList "-NoProfile -Command Start-Sleep -Seconds 5" -WindowStyle Hidden -PassThru
    Set-Content -LiteralPath "$local\worker" -Value $worker.Id
}
$pending = $env:CASE -eq 'pending'
$code = if ($env:CASE -eq 'error') { 7 } else { 0 }
$mode = if ($pending) { 'pr-open' } elseif ($code) { 'failed' } else { 'merged' }
if ($Resume -and $mode -eq 'merged') { Remove-Item -LiteralPath "$local\patch-pending-1.0.0.1.json" }
@{ run_id = $RunId; state = $mode; pending = $pending; build = '1.0.0.1'; exit_code = $code; detail = $env:CASE } |
    ConvertTo-Json | Set-Content -LiteralPath "$local\patch-day-result.json" -Encoding UTF8
exit $code
'@

function Invoke-TestTick($name, $expected = 0) {
    $env:CASE = $name
    $flags = @('-GameDir', $game)
    if ($name -ne 'skip') { $flags += @('-NoAsk', '-AutoRepairAI') }
    & powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $watch @flags | Out-Host
    Assert-Equal $LASTEXITCODE $expected
}
function Read-WatchState { Get-Content -LiteralPath $state -Raw | ConvertFrom-Json }
function Get-Calls { @(Get-Content -LiteralPath "$local\calls" -ErrorAction SilentlyContinue).Count }

$oldLocal = $env:LOCALAPPDATA
$oldCase = $env:CASE
$oldTemp = $env:TEMP
$oldIndex = $env:GIT_INDEX_FILE
try {
    $env:LOCALAPPDATA = $base
    $env:TEMP = $base
    $ready = '"StateFlags" "4" "installdir" "Test Game" "buildid" "12"'
    Set-Content -LiteralPath $manifest -Value ($ready -replace '"4"', '"16"')
    Invoke-TestTick 'installing'
    Assert-Equal (Get-Calls) 0
    Set-Content -LiteralPath $manifest -Value $ready
    Invoke-TestTick 'busy'
    Assert-Equal (Test-Path -LiteralPath $state) $false
    Invoke-TestTick 'pending'
    # A real asynchronous descendant is still sleeping after the direct child and watcher exit.
    $workerId = [int](Get-Content -LiteralPath "$local\worker")
    Assert-Equal ([Diagnostics.Process]::GetProcessById($workerId).HasExited) $false
    Assert-Equal (Read-WatchState).state 'pending'
    Assert-Equal (Read-WatchState).exe $null
    Assert-Equal (Get-Content -LiteralPath "$local\calls" -Tail 1) 'False/False/False/True/True'
    Assert-Equal (Test-Path -LiteralPath "$base\published.txt") $false
    # Migrate an old-style handled stamp if the saved result still describes an open PR.
    @{ exe = $stamp } | ConvertTo-Json | Set-Content -LiteralPath $state -Encoding UTF8
    Invoke-TestTick 'known'
    Assert-Equal (Read-WatchState).state 'known'
    Assert-Equal (Read-WatchState).exe $stamp
    $n = Get-Calls
    Invoke-TestTick 'unchanged'
    Assert-Equal (Get-Calls) $n
    Set-Content -LiteralPath $ticket -Value '{}'
    Invoke-TestTick 'merged'
    Assert-Equal (Read-WatchState).state 'merged'
    Assert-Equal (Get-Calls) ($n + 1)
    Assert-Equal (Get-Content -LiteralPath "$local\calls" -Tail 1) 'False/True/True/True/True'
    Remove-Item -LiteralPath $state
    Invoke-TestTick 'skip'
    Assert-Equal (Read-WatchState).state 'skipped'
    Assert-Equal (Read-WatchState).exe $stamp
    foreach ($case in 'error', 'missing', 'stale') {
        Remove-Item -LiteralPath $state
        $expected = if ($case -eq 'error') { 7 } else { 1 }
        Invoke-TestTick $case $expected
        Assert-Equal (Read-WatchState).failures 1
        $n = Get-Calls
        Invoke-TestTick 'backoff'
        Assert-Equal (Get-Calls) $n
    }
    Remove-Item -LiteralPath $state
    $n = Get-Calls
    Invoke-TestTick 'changed'
    Assert-Equal (Get-Calls) $n

    . (Join-Path $root 'tools\patch-status.ps1')
    Assert-Equal (Invoke-PatchStatusRemote $base powershell.exe '-NoProfile -NonInteractive -Command exit 7') 7
    $env:GIT_INDEX_FILE = 'caller-index'
    function git {
        $global:LASTEXITCODE = 0
        if ($args[2] -eq $bad) { $global:LASTEXITCODE = 1; return }
        if ($args[2] -eq 'commit-tree' -and $bad -eq 'empty') { return }
        return ('f' * 40)
    }
    $script:pushes = 0
    function Invoke-PatchStatusRemote { $script:pushes++; return 1 }
    foreach ($bad in 'hash-object', 'update-index', 'write-tree', 'commit-tree', 'empty', 'remote') {
        $why = Publish-PatchDayStatus $base '1.0.0.1' '123' 'running'
        if (-not $why) { throw "Missing $bad error" }
        Assert-Equal $env:GIT_INDEX_FILE 'caller-index'
        Assert-Equal (Test-Path -LiteralPath "$local\patch-day-status.txt") $false
        if ($bad -ne 'remote') { Assert-Equal $script:pushes 0 }
    }
    Assert-Equal $script:pushes 1
} finally {
    $env:LOCALAPPDATA = $oldLocal
    $env:TEMP = $oldTemp
    $env:CASE = $oldCase
    $env:GIT_INDEX_FILE = $oldIndex
}
Write-Host 'PASS: patch watch decisions, descendant lifetime, resume, backoff and failed status writes'
