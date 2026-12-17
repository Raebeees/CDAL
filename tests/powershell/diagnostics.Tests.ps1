# Tests new diagnostics behaviors in tools/cdal-diagnostics.ps1 against fake game folders.
param(
    [Parameter(Mandatory = $true)][string]$OutDir,
    [string]$CdalDll = ""
)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$collect = Join-Path $repo "tools\Collect report.cmd"
New-Item -ItemType Directory -Force $OutDir | Out-Null

function New-FakeGame([string]$name) {
    $game = Join-Path $OutDir $name
    if (Test-Path $game) { Remove-Item -Recurse -Force $game }
    $bin = Join-Path $game "bin64"
    New-Item -ItemType Directory -Force "$bin\CDAL" | Out-Null
    Copy-Item "C:\Windows\System32\notepad.exe" "$bin\CrimsonDesert.exe"
    if ($CdalDll -and (Test-Path -LiteralPath $CdalDll)) {
        Copy-Item -LiteralPath $CdalDll -Destination "$bin\cdal.dll"
    } else {
        Copy-Item "C:\Windows\System32\notepad.exe" "$bin\cdal.dll"
    }
    return $game
}

function Invoke-Report([string]$game, [string]$tag) {
    $out = Join-Path $OutDir "out-$tag"
    if (Test-Path $out) { Remove-Item -Recurse -Force $out }
    New-Item -ItemType Directory -Force $out | Out-Null
    & $collect -GameDir $game -OutDir $out -NoPrompt -NoBrowser -NoDumps | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Collect report failed on ${tag} with $LASTEXITCODE" }
    $zip = @(Get-ChildItem $out -Filter "CDAL-report-*.zip")
    if ($zip.Count -ne 1) { throw "Expected 1 zip for ${tag}, got $($zip.Count)" }
    $x = Join-Path $out "x"
    Expand-Archive $zip[0].FullName $x
    return [pscustomobject]@{
        Summary = Get-Content -Raw (Join-Path $x "summary.md")
        Json    = Get-Content -Raw (Join-Path $x "diagnostics.json") | ConvertFrom-Json
    }
}

# 1. Crash note Signature: extraction + release.txt mismatch (when real cdal.dll is passed) + disabled notes.
$g1 = New-FakeGame "sig"
Set-Content "$g1\bin64\winmm.dll" "asi loader stub"
Set-Content "$g1\bin64\CDAL\release.txt" "v0.0.1"
Set-Content "$g1\bin64\CDAL\crash-notes.off" ""
Set-Content "$g1\bin64\CDAL\hang-notes.off" ""
$sigLine = "Signature: build=1.0.0.3840 cdal=0.8.0/0123456789ab bsx=none exc=0xC0000005 at=Mod.asi+0x1234 pe=AABBCCDD:00010000"
Set-Content "$g1\bin64\CDAL\crash-20261128-230000-4242.txt" @(
    "CDAL crash note",
    "Crash: access violation (0xC0000005) at Mod.asi+0x1234",
    $sigLine,
    "Hooks and patches placed through CDAL ('<<' marks a suspect):",
    "  function hook exe+0x1000"
)
Set-Content "$g1\bin64\CDAL\session.json" ('{"cdal_session": 1, "cdal": "0.8.0", "c_api": 8, "hooks_api": 2, "build": "1.0.0.3840", "build_matched": false, "pid": 4242, ' +
    '"started": "2026-11-28 23:00:00", "updated": "2026-11-28 23:00:10", "state": "crashed", "hooks": 1, "refused": 0, ' +
    '"modules": [], "foreign_hooks": [], "notes": ["crash-20261128-230000-4242.txt"], "features": []}')
$r1 = Invoke-Report $g1 "sig"
if ($r1.Json.run.notes[0].signature -ne ($sigLine -replace '^Signature:\s*', '')) {
    throw "Expected extracted signature, got '$($r1.Json.run.notes[0].signature)'"
}
if ($r1.Summary -notmatch [regex]::Escape($sigLine)) { throw "summary.md missing crash Signature line" }
if (@($r1.Json.cdal.notes_disabled) -join "," -ne "crash-notes.off,hang-notes.off") {
    throw "Expected disabled notes in diagnostics.json, got '$($r1.Json.cdal.notes_disabled -join ',')'"
}
if ($r1.Summary -notmatch "CDAL diagnostic notes are switched off \(crash-notes\.off, hang-notes\.off") {
    throw "summary.md missing disabled notes warning"
}
if ($CdalDll -and (Test-Path -LiteralPath $CdalDll)) {
    if ($r1.Summary -notmatch "does not match CDAL\\release\.txt \(v0\.0\.1\)") {
        throw "summary.md missing release.txt version mismatch warning"
    }
}
Write-Host "PASS: signature extraction, disabled notes, and version mismatch check"

# 2. Early cdal_init failure logged in hooks.log when no session.json exists.
$g2 = New-FakeGame "initfail"
Set-Content "$g2\bin64\winmm.dll" "asi loader stub"
Set-Content "$g2\bin64\CDAL\hooks.log" "2026-11-28 23:00:00  cdal_init failed (cdal.dll 0.8.0, pid 99): no database found"
$r2 = Invoke-Report $g2 "initfail"
if (-not $r2.Json.cdal.init_failures -or $r2.Json.cdal.init_failures.Count -lt 1) {
    throw "Expected cdal.init_failures in diagnostics.json"
}
if ($r2.Summary -notmatch "CDAL failed to start in the game \(no CDAL\\session\.json\)") {
    throw "summary.md missing early cdal_init failed warning"
}
Write-Host "PASS: early cdal_init failure surfaced without session.json"

# 3. cdal.dll present with neither session.json nor ASI loader nor .asi mods.
$g3 = New-FakeGame "noloader"
$r3 = Invoke-Report $g3 "noloader"
if ($r3.Summary -notmatch "there is no CDAL\\session\.json and no ASI loader") {
    throw "summary.md missing no-ASI-loader explanation"
}
Write-Host "PASS: missing ASI loader / never loaded explanation"

# 4. PF-028: crashpad_handler.exe crash in a mod ASI is surfaced while unrelated apps' crashpad crashes are ignored.
$g4 = New-FakeGame "crashpad"
Set-Content "$g4\bin64\winmm.dll" "asi loader stub"
Set-Content "$g4\bin64\SuperAxiomForce.asi" "mod stub"
$mockDiag = Join-Path $OutDir "cdal-diagnostics-mock.ps1"
$diagSrc = Get-Content -LiteralPath (Join-Path $repo "tools\cdal-diagnostics.ps1") -Raw
$mockWinEvent = @'
function Get-WinEvent {
    param($FilterHashtable, $ErrorAction)
    $bin = Join-Path $GameDir "bin64"
    $gameCrashpad = Join-Path $bin "crashpad_handler.exe"
    return @(
        [pscustomobject]@{
            TimeCreated  = (Get-Date).AddMinutes(-5)
            ProviderName = "Application Error"
            Id           = 1000
            Properties   = @(
                [pscustomobject]@{ Value = "crashpad_handler.exe" },
                [pscustomobject]@{ Value = "0.0.0.0" },
                [pscustomobject]@{ Value = "0" },
                [pscustomobject]@{ Value = "SuperAxiomForce.asi" },
                [pscustomobject]@{ Value = "0.0.0.0" },
                [pscustomobject]@{ Value = "0" },
                [pscustomobject]@{ Value = "c0000005" },
                [pscustomobject]@{ Value = "00002253" },
                [pscustomobject]@{ Value = "1234" },
                [pscustomobject]@{ Value = "0" },
                [pscustomobject]@{ Value = $gameCrashpad }
            )
            Message      = "Faulting application name: crashpad_handler.exe`nFaulting module name: SuperAxiomForce.asi`nException code: 0xc0000005"
        },
        [pscustomobject]@{
            TimeCreated  = (Get-Date).AddMinutes(-4)
            ProviderName = "Application Error"
            Id           = 1000
            Properties   = @(
                [pscustomobject]@{ Value = "crashpad_handler.exe" },
                [pscustomobject]@{ Value = "0.0.0.0" },
                [pscustomobject]@{ Value = "0" },
                [pscustomobject]@{ Value = "other.dll" },
                [pscustomobject]@{ Value = "0.0.0.0" },
                [pscustomobject]@{ Value = "0" },
                [pscustomobject]@{ Value = "c0000005" },
                [pscustomobject]@{ Value = "00000010" },
                [pscustomobject]@{ Value = "5678" },
                [pscustomobject]@{ Value = "0" },
                [pscustomobject]@{ Value = "C:\Program Files\OtherApp\crashpad_handler.exe" }
            )
            Message      = "Faulting application name: crashpad_handler.exe`nFaulting module name: other.dll`nException code: 0xc0000005"
        }
    )
}
'@
$diagSrc = $diagSrc -replace '(?m)^(\$ErrorActionPreference = "Stop")', "`$1`r`n$mockWinEvent"
Set-Content -LiteralPath $mockDiag -Value $diagSrc -Encoding UTF8
$out4 = Join-Path $OutDir "out-crashpad"
if (Test-Path $out4) { Remove-Item -Recurse -Force $out4 }
New-Item -ItemType Directory -Force $out4 | Out-Null
& powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $mockDiag -GameDir $g4 -OutDir $out4 -NoPrompt -NoBrowser -NoDumps | Out-Null
if ($LASTEXITCODE -ne 0) { throw "Mocked cdal-diagnostics.ps1 failed with $LASTEXITCODE" }
$zip4 = @(Get-ChildItem $out4 -Filter "CDAL-report-*.zip")
if ($zip4.Count -ne 1) { throw "Expected 1 zip for crashpad test, got $($zip4.Count)" }
$x4 = Join-Path $out4 "x"
Expand-Archive $zip4[0].FullName $x4
$sum4 = Get-Content -Raw (Join-Path $x4 "summary.md")
$json4 = Get-Content -Raw (Join-Path $x4 "diagnostics.json") | ConvertFrom-Json
if (@($json4.crashpad_crash_events).Count -ne 1) {
    throw "Expected 1 crashpad_crash_events entry, got $(@($json4.crashpad_crash_events).Count)"
}
if ($json4.crashpad_crash_events[0].faulting_module -ne "SuperAxiomForce.asi") {
    throw "Expected faulting_module SuperAxiomForce.asi, got '$($json4.crashpad_crash_events[0].faulting_module)'"
}
if ($sum4 -notmatch "crashpad_handler\.exe\) crashed in SuperAxiomForce\.asi.*PF-028") {
    throw "summary.md missing PF-028 crashpad_handler.exe warning"
}
if ($sum4 -match "other\.dll") {
    throw "summary.md should ignore unrelated OtherApp crashpad_handler.exe crashes"
}
Write-Host "PASS: PF-028 crashpad_handler.exe crash detection and filtering"
