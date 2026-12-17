# Tests PF-029 (mod-created folders in bin64) and PF-028 (crashpad_handler.exe WER detection)
# offline against fake game and library folders, using the real tools/request-ids.ps1 and tools/mod-lab.ps1 code.
param(
    [string]$OutDir = ""
)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$cleanupRoot = $false
if (-not $OutDir) {
    $OutDir = Join-Path $env:TEMP ("cdal-lab-cleanup-test-" + [Guid]::NewGuid().ToString("N"))
    $cleanupRoot = $true
}
$base = Join-Path ([IO.Path]::GetFullPath($OutDir)) ("run-" + [Guid]::NewGuid().ToString("N"))

function Assert-True([bool]$cond, [string]$msg) {
    if (-not $cond) { throw "Assertion failed: $msg" }
}

try {
    # --- 1. Unit test Set-AsideCreatedDirs from tools/request-ids.ps1 (PF-029) ------------------
    $ridPath = Join-Path $repo "tools\request-ids.ps1"
    $tokens = $null; $errors = $null
    $ast = [System.Management.Automation.Language.Parser]::ParseFile($ridPath, [ref]$tokens, [ref]$errors)
    Assert-True (-not $errors.Count) "tools/request-ids.ps1 had parse errors"
    $fnAst = $ast.Find({ param($n) $n -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq "Set-AsideCreatedDirs" }, $true)
    Assert-True ($null -ne $fnAst) "Set-AsideCreatedDirs function not found in tools/request-ids.ps1"

    $sayLog = New-Object System.Collections.Generic.List[string]
    function Say([string]$msg) { $sayLog.Add($msg) }
    function Warn([string]$msg) { $sayLog.Add("WARN: $msg") }
    . ([scriptblock]::Create($fnAst.Extent.Text))

    $bin1 = Join-Path $base "unit\bin64"
    $out1 = Join-Path $base "unit\out"
    New-Item -ItemType Directory -Force -Path $bin1, $out1, (Join-Path $bin1 "PreExistingDir"), (Join-Path $bin1 "CDAL") | Out-Null
    $beforeDirs = @("PreExistingDir")

    # Simulate two mod-created folders during a run, including spaces and brackets in the name.
    $modDirA = Join-Path $bin1 "KC - Gilded Compass"
    $modDirB = Join-Path $bin1 "[Bracket] Mod Folder"
    New-Item -ItemType Directory -Force -Path $modDirA, $modDirB | Out-Null
    Set-Content -LiteralPath (Join-Path $modDirA "Gilded Compass Core.asi") -Value "fake core"
    Set-Content -LiteralPath (Join-Path $modDirA "core.log") -Value "Gilded Compass core loaded"
    Set-Content -LiteralPath (Join-Path $modDirB "notes.txt") -Value "bracket folder log"

    $moved = @(Set-AsideCreatedDirs $bin1 $beforeDirs $out1)
    Assert-True ($moved.Count -eq 2) "Expected 2 moved folders, got $($moved.Count)"
    Assert-True (Test-Path -LiteralPath (Join-Path $bin1 "PreExistingDir")) "PreExistingDir must remain in bin64"
    Assert-True (Test-Path -LiteralPath (Join-Path $bin1 "CDAL")) "CDAL folder must remain in bin64"
    Assert-True (-not (Test-Path -LiteralPath $modDirA)) "KC - Gilded Compass must be removed from bin64"
    Assert-True (-not (Test-Path -LiteralPath $modDirB)) "[Bracket] Mod Folder must be removed from bin64"
    Assert-True (Test-Path -LiteralPath (Join-Path $out1 "bin64-created\KC - Gilded Compass\Gilded Compass Core.asi")) "Saved folder A contents missing"
    Assert-True (Test-Path -LiteralPath (Join-Path $out1 "bin64-created\KC - Gilded Compass\core.log")) "Saved folder A log missing"
    Assert-True (Test-Path -LiteralPath (Join-Path $out1 "bin64-created\[Bracket] Mod Folder\notes.txt")) "Saved folder B log missing"
    Write-Host "PASS: PF-029 request-ids.ps1 Set-AsideCreatedDirs cleans bin64 and preserves contents"

    # --- 2. End-to-end mocked mod-lab.ps1 run for PF-029 (log harvest) + PF-028 (crashpad) ------
    $labTools = Join-Path $base "tools"
    $gameDir  = Join-Path $base "game"
    $bin2     = Join-Path $gameDir "bin64"
    $libDir   = Join-Path $base "library"
    $modFile  = Join-Path $libDir "mods\4159\GildedCompass.asi"
    New-Item -ItemType Directory -Force -Path $labTools, $bin2, (Join-Path $bin2 "CDAL"), (Split-Path -Parent $modFile) | Out-Null
    Copy-Item "C:\Windows\System32\notepad.exe" (Join-Path $bin2 "CrimsonDesert.exe")
    Set-Content -LiteralPath $modFile -Value "fake mod"

    $index = @{
        mods = @{
            "4159" = @{
                name      = "Gilded Compass"
                author    = "TestAuthor"
                downloads = 100
                files     = @{
                    "9001" = @{
                        status   = "downloaded"
                        category = "MAIN"
                        version  = "1.2.2"
                        uploaded = 1700000000
                        code     = @(
                            @{ path = "mods/4159/GildedCompass.asi"; loader = $false; own = $false }
                        )
                    }
                }
            }
        }
    }
    $index | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $libDir "index.json") -Encoding UTF8

    # Fake request-ids.ps1 inside temp tools folder that simulates a mod creating bin64\KC - Gilded Compass
    # and runs the real Set-AsideCreatedDirs helper into -Out.
    $fakeRid = @"
param(
    [string[]]`$Mod, [string]`$Name, [string]`$Author, [switch]`$NoIssue, [switch]`$NoQuestions,
    [int]`$Minutes, [string]`$Out, [string]`$GameDir, [string]`$Keep, [string]`$CloseWhen,
    [switch]`$QuitFromMenu, [switch]`$ForceClose
)
`$ErrorActionPreference = "Stop"
function Say([string]`$m) { Write-Host `$m }
function Warn([string]`$m) { Write-Host "WARN: `$m" }
$($fnAst.Extent.Text)
`$bin = Join-Path `$GameDir "bin64"
`$beforeDirs = @(Get-ChildItem -LiteralPath `$bin -Directory | ForEach-Object { `$_.Name })
`$created = Join-Path `$bin "KC - Gilded Compass"
New-Item -ItemType Directory -Force -Path `$created | Out-Null
Set-Content -LiteralPath (Join-Path `$created "Gilded Compass Core.asi") -Value "runtime core"
Set-Content -LiteralPath (Join-Path `$created "core.log") -Value "Gilded Compass core loaded from the KC - Gilded Compass folder"
Set-AsideCreatedDirs `$bin `$beforeDirs `$Out | Out-Null
'{"build": "1.0.0.4014", "sites": []}' | Set-Content -LiteralPath (Join-Path `$Out "request.json") -Encoding UTF8
'{"seconds": 12, "sites": []}' | Set-Content -LiteralPath (Join-Path `$Out "hooks-1.json") -Encoding UTF8
exit 0
"@
    Set-Content -LiteralPath (Join-Path $labTools "request-ids.ps1") -Value $fakeRid -Encoding UTF8

    # Copy real tools/mod-lab.ps1 and inject only a mocked Get-WinEvent for PF-028 verification.
    $modLabSrc = Get-Content -LiteralPath (Join-Path $repo "tools\mod-lab.ps1") -Raw
    $mockWinEvent = @'
function Get-WinEvent {
    param($FilterHashtable, $ErrorAction)
    $gameCp = Join-Path $bin "crashpad_handler.exe"
    return @(
        [pscustomobject]@{
            TimeCreated  = Get-Date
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
                [pscustomobject]@{ Value = "111" },
                [pscustomobject]@{ Value = "0" },
                [pscustomobject]@{ Value = $gameCp }
            )
            Message      = "Faulting application name: crashpad_handler.exe`nFaulting module name: SuperAxiomForce.asi"
        },
        [pscustomobject]@{
            TimeCreated  = Get-Date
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
                [pscustomobject]@{ Value = "222" },
                [pscustomobject]@{ Value = "0" },
                [pscustomobject]@{ Value = "C:\OtherApp\crashpad_handler.exe" }
            )
            Message      = "Faulting application name: crashpad_handler.exe`nFaulting module name: other.dll"
        }
    )
}
'@
    $modLabSrc = $modLabSrc -replace '(?m)^(\$ErrorActionPreference = "Stop")', "`$1`r`n$mockWinEvent"
    $mockModLab = Join-Path $labTools "mod-lab.ps1"
    Set-Content -LiteralPath $mockModLab -Value $modLabSrc -Encoding UTF8

    & powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $mockModLab `
        -Library $libDir -GameDir $gameDir -Mod 4159 -MenuOnly -NoFastLoad -NoMenus -Minutes 1 | Out-Host
    Assert-True ($LASTEXITCODE -eq 0) "Mocked mod-lab.ps1 exited with $LASTEXITCODE"

    $destRun = Join-Path $libDir "lab\4159-9001-nofastload"
    Assert-True (-not (Test-Path -LiteralPath (Join-Path $bin2 "KC - Gilded Compass"))) "bin64 must not retain KC - Gilded Compass"
    Assert-True (-not (Test-Path -LiteralPath (Join-Path $destRun "bin64-created"))) "bin64-created should be removed after harvesting logs"
    $harvested = Join-Path $destRun "modlogs\KC - Gilded Compass_core.log"
    Assert-True (Test-Path -LiteralPath $harvested) "Expected harvested log at $harvested"
    $logBody = Get-Content -LiteralPath $harvested -Raw
    Assert-True ($logBody -match "Gilded Compass core loaded") "Unexpected harvested log contents: $logBody"

    $runJson = Get-Content -LiteralPath (Join-Path $destRun "run.json") -Raw | ConvertFrom-Json
    Assert-True ($runJson.notes -match "set aside folder\(s\) created in bin64 during the run: KC - Gilded Compass") "run.json notes missing PF-029 note: $($runJson.notes)"
    Assert-True ($runJson.notes -match "crashpad_handler\.exe crashed during this run in SuperAxiomForce\.asi.*PF-028") "run.json notes missing PF-028 note: $($runJson.notes)"
    Assert-True (@($runJson.crashpad_crashes).Count -eq 1) "Expected 1 crashpad_crashes entry, got $(@($runJson.crashpad_crashes).Count)"
    Assert-True ($runJson.crashpad_crashes[0].module -eq "SuperAxiomForce.asi") "Expected SuperAxiomForce.asi, got $($runJson.crashpad_crashes[0].module)"
    Assert-True ($runJson.crashpad_crashes[0].code -eq "0xc0000005") "Expected 0xc0000005, got $($runJson.crashpad_crashes[0].code)"
    Assert-True ($runJson.crashpad_crashes[0].offset -eq "0x00002253") "Expected 0x00002253, got $($runJson.crashpad_crashes[0].offset)"
    Write-Host "PASS: PF-029 mod-lab log harvest + PF-028 crashpad_handler.exe detection"
} finally {
    if ($cleanupRoot -and (Test-Path -LiteralPath $OutDir)) {
        Remove-Item -LiteralPath $OutDir -Recurse -Force -ErrorAction SilentlyContinue
    }
}
