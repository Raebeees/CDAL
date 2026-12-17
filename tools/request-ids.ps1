<#
.SYNOPSIS
    Finds every game address your mod uses and turns them into a request for CDAL IDs, in one command.

.DESCRIPTION
    For ASI mod authors. Run it on the PC where you play Crimson Desert, with your mod's .asi (or .dll)
    file. It walks you through everything; the steps are:

    1. Finds the game through Steam and checks CDAL knows this game version.
    2. Sets up Python with the disassembler it needs (once, in its own folder; nothing global).
    3. Reads the byte patterns written in your mod's file and finds them in the game.
    4. Starts the game through Steam with only your mod and CDAL.Collector.asi, which records every
       place in the game's code your mod hooks or patches. You play until your mod has done everything
       it does, then close the game. Your other .asi mods are set aside during this run and put back
       afterwards, even if the run is interrupted (the next run puts them back first).
    5. Matches every address with CDAL's IDs: the ones CDAL has already, and the new ones, with a
       signature that matches exactly once, ready to add.
    6. Asks you for a few words on what each new address does, and files the request on GitHub
       (with the GitHub CLI, gh) or opens the filled-in issue form in your browser.

    What it sends: only what you see in the issue before you submit it, i.e. addresses, short byte
    patterns, and the names of your mod's files. Never game files, saves or anything else from your PC.

.EXAMPLE
    .\request-ids.ps1                                   # asks which files in bin64 are your mod
.EXAMPLE
    .\request-ids.ps1 -Mod MyMod.asi -Name "My Mod"     # a mod file in bin64, or a path anywhere
.EXAMPLE
    .\request-ids.ps1 -Mod MyMod.asi -NoGame            # patterns from the file only, no game start
#>
param(
    [string[]]$Mod,              # your mod's files: names in bin64, or paths (copied into bin64 for the run)
    [string]$Name,               # your mod's name as players know it (default: the first file's name)
    [string]$Author,             # your name or GitHub login, for the credit
    [string]$GameDir,            # the folder that holds bin64\CrimsonDesert.exe; default: found through Steam
    [switch]$NoGame,             # skip the in-game step; use only the patterns in your mod's files
    [string[]]$Collect,          # use these hooks-*.json from an earlier run instead of starting the game
    [switch]$KeepOtherMods,      # leave your other .asi mods in place for the in-game run
    [string]$Keep,               # these .asi in bin64 stay in place (comma-separated names, e.g. CrimsonFastLoad.asi)
    [int]$Minutes = 0,           # end the in-game run after this many minutes (default: when you close the game)
    [string]$CloseWhen,          # close the game as soon as this file exists (mod-lab's world script writes it when done)
    [switch]$QuitFromMenu,       # close the game from its own menu (lab-play.ps1) before a close request
    [switch]$ForceClose,         # end the game process at once when the run is over (the mod lab's default)
    [string]$Out,                # output folder (default: Documents\CDAL requests\<mod>-<date>)
    [switch]$NoIssue,            # stop after writing the files
    [switch]$NoQuestions         # don't ask for descriptions (for scripts)
)
$ErrorActionPreference = "Stop"
$appId = 3321460
$exeName = "CrimsonDesert.exe"
$repoSlug = "cdal-dev/CDAL"
$here = $PSScriptRoot
# Works from the SDK zip (tools\ and python\ side by side) and from a checkout of the repository.
$root = Split-Path -Parent $here
$python_dir = Join-Path $root "python"
$proxyDlls = @("dinput8.dll", "winmm.dll", "version.dll", "winhttp.dll", "wininet.dll", "dsound.dll",
               "xinput1_3.dll", "xinput1_4.dll", "dxgi.dll", "d3d11.dll", "d3d12.dll", "opengl32.dll")
$script:stepNo = 0
$steps = 6

function Say([string]$msg) { Write-Host $msg }
function Step([string]$msg) {
    $script:stepNo++
    Write-Host ""
    Write-Host "Step $($script:stepNo) of ${steps}: $msg" -ForegroundColor Cyan
}
function Warn([string]$msg) { Write-Host "  ! $msg" -ForegroundColor Yellow }
function Stop-With([string]$msg) {
    Write-Host ""
    Write-Host "Stopped: $msg" -ForegroundColor Red
    exit 1
}
function Ask([string]$question, [string]$default = "") {
    if ($NoQuestions) { return $default }
    $suffix = ""
    if ($default) { $suffix = " [$default]" }
    $a = Read-Host "  $question$suffix"
    if (-not $a) { return $default }
    return $a.Trim()
}

function Find-GameDir {
    $steam = (Get-ItemProperty "HKCU:\Software\Valve\Steam" -ErrorAction SilentlyContinue).SteamPath
    if (-not $steam) { return $null }
    $libs = @($steam)
    $vdf = Join-Path $steam "steamapps\libraryfolders.vdf"
    if (Test-Path $vdf) {
        $libs += Select-String -Path $vdf -Pattern '"path"\s+"([^"]+)"' |
            ForEach-Object { $_.Matches[0].Groups[1].Value -replace '\\\\', '\' }
    }
    foreach ($lib in $libs) {
        $acf = Join-Path $lib "steamapps\appmanifest_$appId.acf"
        if (Test-Path $acf) {
            $m = Select-String -Path $acf -Pattern '"installdir"\s+"([^"]+)"' | Select-Object -First 1
            if ($m) { return Join-Path $lib ("steamapps\common\" + $m.Matches[0].Groups[1].Value) }
        }
    }
    return $null
}

function Test-Microsoft([string]$path) {
    $sig = Get-AuthenticodeSignature $path
    return ($sig.Status -eq "Valid" -and $sig.SignerCertificate.Subject -match "O=Microsoft Corporation")
}

# --- The in-game run changes bin64; a journal lets any later run undo it ---------------------------------
function Get-Journal([string]$bin) { Join-Path $bin "CDAL-request-run.json" }

function Restore-Bin64([string]$bin) {
    $journal = Get-Journal $bin
    if (-not (Test-Path $journal)) { return }
    $binRoot = [IO.Path]::GetFullPath($bin).TrimEnd('\', '/') + '\'
    $inBin = { param([string]$p) $p -and [IO.Path]::GetFullPath($p).StartsWith($binRoot, [StringComparison]::OrdinalIgnoreCase) }
    # ForEach-Object unrolls the array: Windows PowerShell 5.1's ConvertFrom-Json emits it as one object.
    $entries = @(Get-Content $journal -Raw | ConvertFrom-Json | ForEach-Object { $_ })
    foreach ($e in $entries) {
        foreach ($p in @($e.path, $e.from, $e.to)) {
            if ($p -and -not (& $inBin $p)) {
                Stop-With "Journal entry '$p' lies outside '$binRoot'; inspect $journal before continuing."
            }
        }
    }
    # Newest change first: a file of the mod's that replaced one in bin64 goes before the original comes back.
    [array]::Reverse($entries)
    $matched = 0
    foreach ($e in $entries) {
        if ($e.action -eq "moved" -and (Test-Path $e.to)) {
            if (Test-Path $e.from) { Stop-With "Both $($e.from) and $($e.to) exist. Keep the right one, then delete $journal." }
            Move-Item $e.to $e.from
            $matched++
        } elseif ($e.action -eq "added" -and (Test-Path $e.path)) {
            Remove-Item $e.path -Force
            $matched++
        }
    }
    if ($entries.Count -gt 0 -and $matched -eq 0) {
        Say "  No journaled paths matched in $bin; keeping $journal so set-aside files are not stranded."
        return
    }
    Remove-Item $journal
    $aside = Join-Path $bin "_cdal_request_aside"
    if ((Test-Path $aside) -and -not (Get-ChildItem $aside)) { Remove-Item $aside }
    Say "  bin64 is back as it was ($($entries.Count) changes undone)."
}

function Write-Journal([string]$bin, $entries) {
    ConvertTo-Json -InputObject @($entries) | Set-Content (Get-Journal $bin) -Encoding UTF8
}

function Set-AsideCreatedDirs([string]$bin, [string[]]$beforeDirs, [string]$outDir) {
    $existing = @($beforeDirs | Where-Object { $_ })
    $keep = @("CDAL", "_cdal_request_aside", "_cdal_lab_aside")
    $created = @(Get-ChildItem -LiteralPath $bin -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -notin $existing -and $_.Name -notin $keep })
    if (-not $created.Count) { return @() }
    $destRoot = Join-Path $outDir "bin64-created"
    New-Item -ItemType Directory -Force -Path $destRoot | Out-Null
    $moved = @()
    foreach ($dir in $created) {
        $dest = Join-Path $destRoot $dir.Name
        if (Test-Path -LiteralPath $dest) {
            $n = 2
            while (Test-Path -LiteralPath ("$dest-$n")) { $n++ }
            $dest = "$dest-$n"
        }
        try {
            $srcRoot = [IO.Path]::GetPathRoot([IO.Path]::GetFullPath($dir.FullName))
            $dstRoot = [IO.Path]::GetPathRoot([IO.Path]::GetFullPath($dest))
            if ($srcRoot -ieq $dstRoot) {
                Move-Item -LiteralPath $dir.FullName -Destination $dest
            } else {
                Copy-Item -LiteralPath $dir.FullName -Destination $dest -Recurse -Force
                Remove-Item -LiteralPath $dir.FullName -Recurse -Force
            }
            Say "  Set aside folder $($dir.Name) created in bin64 during the run (saved in $dest)."
            $moved += $dir.Name
        } catch {
            Warn "Could not set aside folder $($dir.Name) created in bin64: $($_.Exception.Message)"
        }
    }
    return $moved
}

function Stop-Game([System.Diagnostics.Process]$p) {
    if ($p.HasExited) { return }
    if ($ForceClose) { Stop-Process -Id $p.Id -Force; $p.WaitForExit(15000) | Out-Null; Say "  The game was force-closed."; Start-Sleep -Seconds 3; return }
    # The game ignores a close request while in the world and then needs a kill, which can leave Steam's cloud
    # sync waiting ("Unable to sync") and blocking the next start. Quitting from its own menu avoids both.
    # A game that isn't answering can't be quit from its menu, and bringing its window forward can block: skip it then,
    # and give the menu quit at most 150 s.
    $p.Refresh()
    if ($QuitFromMenu -and -not $p.Responding) { Say "  The game isn't responding: no quit from its menu." }
    elseif ($QuitFromMenu) {
        $q = Get-Date
        $play = Start-Process powershell -PassThru -WindowStyle Hidden -ArgumentList @("-NoProfile", "-ExecutionPolicy", "Bypass",
            "-File", "`"$(Join-Path $PSScriptRoot 'lab-play.ps1')`"", "-GamePid", $p.Id, "-QuitOnly",
            "-Out", "`"$(Join-Path $env:TEMP 'cdal-lab-quit')`"")
        if (-not $play.WaitForExit(150000)) { Stop-Process -Id $play.Id -Force -ErrorAction SilentlyContinue; Say "  The quit from the game's menu took over 150 s: stopped it." }
        if ($p.WaitForExit(5000)) { Say "  The game closed $([int]((Get-Date) - $q).TotalSeconds) s after a quit from its menu."; Start-Sleep -Seconds 3; return }
    }
    $asked = Get-Date
    $p.CloseMainWindow() | Out-Null
    # mod-lab reads these two lines: a killed game can't record a clean exit in CDAL\session.json
    if ($p.WaitForExit(30000)) { Say "  The game closed $([int]((Get-Date) - $asked).TotalSeconds) s after the close request." }
    else { Say "  The game didn't close within 30 s of the close request: stopped it."; Stop-Process -Id $p.Id -Force; $p.WaitForExit(15000) | Out-Null }
    Start-Sleep -Seconds 3
}

# --- Python, with capstone in a private virtual environment ----------------------------------------------
function Find-Python {
    foreach ($c in @("py", "python")) {
        $cmd = Get-Command $c -ErrorAction SilentlyContinue
        if (-not $cmd) { continue }
        $ErrorActionPreference = "Continue"
        $v = & $c -c "import sys; print(sys.version_info >= (3, 10))" 2>$null
        if ($v -eq "True") { return $c }
    }
    return $null
}

function Get-Venv {
    $venv = Join-Path $env:LOCALAPPDATA "CDAL\request-venv"
    $py = Join-Path $venv "Scripts\python.exe"
    if (-not (Test-Path $py)) {
        $base = Find-Python
        if (-not $base) {
            Stop-With ("Python 3.10 or newer is needed. Install it from https://www.python.org/downloads/ " +
                       "(tick 'Add python.exe to PATH'), open a new PowerShell window, and run this again.")
        }
        Say "  Setting up Python in $venv (once)..."
        & $base -m venv $venv
        if ($LASTEXITCODE) { Stop-With "Could not create a Python environment in $venv." }
    }
    $ErrorActionPreference = "Continue"
    # Checks without importing, so a first run shows no red ImportError from Windows PowerShell 5.1.
    $probe = "import importlib.util as u, sys; sys.exit(0 if all(u.find_spec(m) for m in ('capstone',)) else 1)"
    & $py -c $probe
    if ($LASTEXITCODE) {
        Say "  Installing the capstone disassembler into that environment (once)..."
        & $py -m pip install --quiet --disable-pip-version-check capstone 2>&1 | Out-Host
        & $py -c $probe
        if ($LASTEXITCODE) { Warn "capstone did not install, so new addresses get no signature. The request still works; a maintainer writes them." }
    }
    return $py
}

function Cdal {
    $ErrorActionPreference = "Continue"
    $old = $env:PYTHONPATH
    $env:PYTHONPATH = $python_dir
    try { & $script:py -m cdal_tools @args | Out-Host; return $LASTEXITCODE }
    finally { $env:PYTHONPATH = $old }
}

# ==========================================================================================================
Write-Host "CDAL ID request" -ForegroundColor Cyan
Write-Host "Finds the game addresses your mod uses and asks for CDAL IDs for the ones CDAL doesn't have."

Step "Finding the game"
if (-not $GameDir) { $GameDir = Find-GameDir }
if (-not $GameDir) { Stop-With "Crimson Desert was not found in your Steam libraries. Run again with -GameDir `"<folder with bin64>`"." }
$bin = Join-Path $GameDir "bin64"
$exe = Join-Path $bin $exeName
if (-not (Test-Path $exe)) { Stop-With "$exe does not exist. Check -GameDir." }
Say "  Game: $exe"
Restore-Bin64 $bin  # an interrupted earlier run
if (-not (Test-Path (Join-Path $python_dir "cdal_tools"))) {
    Stop-With "cdal_tools was not found next to this script ($python_dir). Run it from the unzipped CDAL SDK."
}

Step "Setting up Python"
$script:py = Get-Venv
$old = $env:PYTHONPATH
$env:PYTHONPATH = $python_dir
$ErrorActionPreference = "Continue"
& $script:py -m cdal_tools lookup $exe *> $null
$code = $LASTEXITCODE
$ErrorActionPreference = "Stop"
$env:PYTHONPATH = $old
if ($code -eq 3) {
    Warn "CDAL doesn't know this game version yet (a new patch?). Addresses are still found; they are for this exact exe."
} elseif ($code -ne 0) {
    Stop-With "cdal_tools failed (exit $code)."
}

Step "Choosing your mod's files"
$files = @()
if (-not $Mod) {
    $candidates = @(Get-ChildItem $bin -File | Where-Object {
        ($_.Extension -in ".asi", ".dll") -and $_.Name -notin $proxyDlls -and $_.Name -ne "cdal.dll" -and
        $_.Name -notlike "CDAL.*" -and -not (Test-Microsoft $_.FullName)
    })
    if (-not $candidates) { Stop-With "No .asi or .dll mods in $bin. Pass your mod's file with -Mod <path>." }
    for ($i = 0; $i -lt $candidates.Count; $i++) { Say ("  {0,2}. {1}" -f ($i + 1), $candidates[$i].Name) }
    $pick = Ask "Type the number(s) of your mod's file(s), separated by spaces"
    foreach ($n in ($pick -split '[\s,]+' | Where-Object { $_ })) {
        $k = 0
        if (-not [int]::TryParse($n, [ref]$k) -or $k -lt 1 -or $k -gt $candidates.Count) { Stop-With "'$n' is not a number from the list." }
        $files += $candidates[$k - 1].FullName
    }
} else {
    # With `powershell -File`, -Mod takes one string: accept "a.asi,b.asi" as well as an array.
    # "@file" names a text file with one mod file per line (a long list doesn't fit on a command line)
    $Mod = @($Mod | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim() } |
        ForEach-Object { if ($_.StartsWith('@')) { Get-Content $_.Substring(1) } else { $_ } })
    foreach ($m in @($Mod | ForEach-Object { $_.Trim() } | Where-Object { $_ })) {
        $p = $m
        if (-not (Test-Path $p)) { $p = Join-Path $bin $m }
        if (-not (Test-Path $p)) { Stop-With "Cannot find $m (looked as given and in bin64)." }
        $files += (Resolve-Path $p).Path
    }
}
if (-not $files) { Stop-With "No files chosen." }
foreach ($f in $files) { Say "  Mod file: $f" }
if (-not $Name) { $Name = Ask "Your mod's name, as players know it" ([IO.Path]::GetFileNameWithoutExtension($files[0])) }
if (-not $Author) { $Author = Ask "Your name or GitHub login, for the credit (optional)" }
if (-not $Out) {
    $docs = [Environment]::GetFolderPath("MyDocuments")
    $safe = ($Name -replace '[^\w\-. ]', '_').Trim()
    $Out = Join-Path $docs ("CDAL requests\{0}-{1}" -f $safe, (Get-Date -Format "yyyyMMdd-HHmm"))
}
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path

Step "Recording what your mod changes in the game"
$collected = @()
if ($Collect) {
    $collected = @($Collect | ForEach-Object { (Resolve-Path $_).Path })
    Say "  Using $($collected.Count) earlier recording(s)."
} elseif ($NoGame) {
    Say "  Skipped (-NoGame): only the patterns written in your mod's files are used."
} else {
    $collector = @((Join-Path $here "CDAL.Collector.asi"), (Join-Path $root "build\Release\CDAL.Collector.asi"),
                   (Join-Path $root "build\CDAL.Collector.asi")) | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $collector) { Stop-With "CDAL.Collector.asi was not found next to this script. Use the CDAL SDK zip, or run with -NoGame." }
    $loader = $proxyDlls | Where-Object { (Test-Path (Join-Path $bin $_)) -and -not (Test-Microsoft (Join-Path $bin $_)) }
    if (-not $loader) {
        Stop-With ("No ASI loader in bin64. Install Ultimate ASI Loader (winmm.dll from " +
                   "https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases) into $bin, or run with -NoGame.")
    }
    if (Get-Process -Name "CrimsonDesert" -ErrorAction SilentlyContinue) {
        Stop-With "The game is running. Close it, then run this again."
    }
    $journal = @()
    $plan = @()
    $started = Get-Date
    $before = @(Get-ChildItem $bin -File | ForEach-Object { $_.Name })
    $beforeDirs = @(Get-ChildItem -LiteralPath $bin -Directory | ForEach-Object { $_.Name })
    try {
        # Put the collector and your files in, and the other .asi mods aside. Journal first, then move.
        $aside = Join-Path $bin "_cdal_request_aside"
        $target = Join-Path $bin "CDAL.Collector.asi"
        $plan += [pscustomobject]@{ action = "added"; path = $target; source = $collector }
        foreach ($f in $files) {
            if ((Split-Path -Parent $f) -eq $bin) { continue }
            # A mod from elsewhere comes in with its settings and data files: those named like it
            # (MyMod.ini, MyMod_names.tsv, MyMod.config.json), if it has any.
            $stem = [IO.Path]::GetFileNameWithoutExtension($f)
            $extra = @(Get-ChildItem (Split-Path -Parent $f) -File | Where-Object {
                ($_.BaseName -eq $stem -or $_.Name.StartsWith("$stem.", "OrdinalIgnoreCase") -or
                 $_.Name.StartsWith("${stem}_", "OrdinalIgnoreCase")) -and
                $_.Extension -in ".ini", ".json", ".toml", ".cfg", ".tsv", ".csv", ".txt", ".xml", ".yaml", ".yml" } |
                ForEach-Object { $_.FullName })
            foreach ($x in @($f) + $extra) {
                $to = Join-Path $bin (Split-Path -Leaf $x)
                # A file of the same name already there (an installed copy of the mod, or a game DLL the mod replaces)
                # is set aside for the run and put back afterwards.
                if (Test-Path $to) { $plan += [pscustomobject]@{ action = "moved"; from = $to; to = (Join-Path $aside (Split-Path -Leaf $x)) } }
                $plan += [pscustomobject]@{ action = "added"; path = $to; source = $x }
            }
        }
        $mine = @($files | ForEach-Object { Split-Path -Leaf $_ }) + @("CDAL.Collector.asi") +
                @($Keep -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ })
        if (-not $KeepOtherMods) {
            foreach ($a in Get-ChildItem $bin -File -Filter *.asi) {
                if ($a.Name -in $mine) { continue }
                $plan += [pscustomobject]@{ action = "moved"; from = $a.FullName; to = (Join-Path $aside $a.Name) }
            }
        }
        $replaced = @($plan | Where-Object { $_.action -eq "moved" } | ForEach-Object { $_.from })
        foreach ($e in $plan) {
            if ($e.action -eq "added" -and (Test-Path $e.path) -and $e.path -notin $replaced) { Stop-With "$($e.path) is already there; remove it first." }
            if ($e.action -eq "moved" -and (Test-Path $e.to)) { Stop-With "$($e.to) is already there; remove it first." }
        }
        $journal = @($plan | ForEach-Object {
            if ($_.action -eq "added") { [pscustomobject]@{ action = "added"; path = $_.path } }
            else { [pscustomobject]@{ action = "moved"; from = $_.from; to = $_.to } } })
        Write-Journal $bin $journal
        foreach ($e in $plan) {
            if ($e.action -eq "added") { Copy-Item $e.source $e.path }
            else { New-Item -ItemType Directory -Force $aside | Out-Null; Move-Item $e.from $e.to }
        }
        $movedNames = @($plan | Where-Object { $_.action -eq "moved" } | ForEach-Object { Split-Path -Leaf $_.from })
        if ($movedNames) { Say ("  Set aside for this run: " + ($movedNames -join ", ")) }

        $collectDir = Join-Path $bin "CDAL\collect"
        $started = Get-Date
        Say "  Starting the game through Steam..."
        Start-Process "steam://rungameid/$appId"
        $proc = $null
        for ($i = 0; $i -lt 180 -and -not $proc; $i++) {
            Start-Sleep -Seconds 1
            $proc = Get-Process -Name "CrimsonDesert" -ErrorAction SilentlyContinue | Select-Object -First 1
        }
        if (-not $proc) { Stop-With "The game did not start within 3 minutes. Check Steam, then run this again." }
        Write-Host ""
        Write-Host "  The game is running with your mod and the collector. Now:" -ForegroundColor Green
        Write-Host "    1. Load a save (or start a new game) and get into the world."
        Write-Host "    2. Use every feature of your mod at least once, so every hook it places gets placed."
        Write-Host "    3. Close the game the normal way. (Or press Enter here to close it for you.)"
        Write-Host ""
        $deadline = $null
        if ($Minutes -gt 0) { $deadline = (Get-Date).AddMinutes($Minutes) }
        $last = -1
        while (-not $proc.HasExited) {
            Start-Sleep -Milliseconds 500
            $enter = $false
            try { $enter = [Console]::KeyAvailable -and [Console]::ReadKey($true).Key -eq "Enter" } catch { }
            if ($enter) { Say "  Closing the game..."; Stop-Game $proc; break }
            if ($deadline -and (Get-Date) -gt $deadline) { Say "  $Minutes minutes are up; closing the game..."; Stop-Game $proc; break }
            if ($CloseWhen -and (Test-Path $CloseWhen)) { Say "  The run is done; closing the game..."; Stop-Game $proc; break }
            $latest = Get-ChildItem $collectDir -Filter "hooks-*.json" -ErrorAction SilentlyContinue |
                Where-Object { $_.LastWriteTime -ge $started } | Sort-Object LastWriteTime | Select-Object -Last 1
            if ($latest) {
                try {
                    $doc = Get-Content $latest.FullName -Raw | ConvertFrom-Json
                    $names = @($files | ForEach-Object { Split-Path -Leaf $_ })
                    $n = @($doc.sites | Where-Object { $_.owner -in $names -or @($_.cdal_owners | Where-Object { $_ -in $names }).Count }).Count
                    if ($n -ne $last) { Say "  Found so far: $n place(s) that lead into your mod."; $last = $n }
                } catch { }
            }
        }
        $proc.WaitForExit() | Out-Null
        Start-Sleep -Seconds 3
        $collected = @(Get-ChildItem $collectDir -Filter "hooks-*.json" -ErrorAction SilentlyContinue |
            Where-Object { $_.LastWriteTime -ge $started } | ForEach-Object { $_.FullName })
        if (-not $collected) { Warn "The collector wrote nothing (see $collectDir\collect.log). Continuing with the patterns only." }
        foreach ($c in $collected) { Copy-Item $c $Out }
    } finally {
        Restore-Bin64 $bin
        # Files the mods brought in for this run wrote next to themselves (logs and the like) go too.
        foreach ($e in @($plan | Where-Object { $_.action -eq "added" -and $_.path -like "*.asi" })) {
            $stem = [IO.Path]::GetFileNameWithoutExtension($e.path)
            foreach ($left in @(Get-ChildItem $bin -File -Filter "$stem.*" -ErrorAction SilentlyContinue |
                    Where-Object { $_.Name -notin $before })) {
                Remove-Item $left.FullName -Force
                Say "  Removed $($left.Name), which $stem wrote during the run."
            }
        }
        # Folders a mod created inside bin64 during the run (PF-029) are set aside into the run's output folder.
        Set-AsideCreatedDirs $bin $beforeDirs $Out | Out-Null
    }
}

Step "Matching with CDAL's IDs"
$cliArgs = @("request", "--image", $exe, "--name", $Name, "-o", $Out)
if ($Author) { $cliArgs += @("--author", $Author) }
foreach ($f in $files) { $cliArgs += @("--mod", $f) }
foreach ($c in $collected) { $cliArgs += @("--collect", $c) }
# Many mod files don't fit on one command line: then the arguments go in a file, one per line
if (($cliArgs -join " ").Length -gt 6000) {
    $argFile = Join-Path $Out "request-args.txt"
    [IO.File]::WriteAllLines($argFile, [string[]]$cliArgs)
    $cliArgs = @("@$argFile")
}
$code = Cdal @cliArgs
if ($code) { Stop-With "cdal request failed (exit $code)." }
$reqPath = Join-Path $Out "request.json"
$req = Get-Content $reqPath -Raw | ConvertFrom-Json
$new = @($req.sites | Where-Object { $_.proposal })
if (-not $new) {
    Write-Host ""
    Write-Host "Every address your mod uses is in CDAL already. Nothing to request." -ForegroundColor Green
    Write-Host "The table of which CDAL ID covers what is in $(Join-Path $Out 'request.md')."
    exit 0
}

Step "Describing the new addresses and filing the request"
if (-not $NoQuestions) {
    Say "  In a few words, what does the game do at each new address, and what does your mod do with it?"
    Say "  (For example: 'applies fall damage; I scale it'. Press Enter to skip one.)"
    $notes = @{}
    foreach ($s in $new) {
        Say ""
        Say "  $($s.rva)  $($s.proposal.kind): $($s.detail)"
        $d = Ask "What is it?"
        if ($d) { $notes[$s.rva] = @{ description = $d } }
    }
    if ($notes.Count) {
        $describe = Join-Path $Out "descriptions.json"
        [IO.File]::WriteAllText($describe, ($notes | ConvertTo-Json -Depth 4), (New-Object Text.UTF8Encoding $false))
        $code = Cdal request --render $reqPath --describe $describe -o $Out
        if ($code) { Stop-With "cdal request failed (exit $code)." }
    }
}
$fields = Get-Content (Join-Path $Out "issue-fields.json") -Raw | ConvertFrom-Json
$issueMd = Join-Path $Out "issue.md"
$requestMd = Join-Path $Out "request.md"
Say ""
Say "  Files: $Out"
if ($NoIssue) { Say "  Not filing (-NoIssue). Send request.md to the CDAL maintainers, or attach it to an issue."; exit 0 }

$filed = $false
if (Get-Command gh -ErrorAction SilentlyContinue) {
    $ErrorActionPreference = "Continue"
    gh auth status 2>$null | Out-Null
    if ($LASTEXITCODE -eq 0) {
        $yes = Ask "File the issue on GitHub now with your gh login? (Y/n)" "Y"
        if ($yes -match '^[Yy]') {
            $url = gh issue create --repo $repoSlug --title $fields.title --body-file $issueMd --label "id request" 2>&1
            if ($LASTEXITCODE) { $url = gh issue create --repo $repoSlug --title $fields.title --body-file $issueMd 2>&1 }
            if ($LASTEXITCODE -eq 0) { Write-Host "  Filed: $url" -ForegroundColor Green; $filed = $true }
            else { Warn "gh could not file it: $url" }
        }
    }
    $ErrorActionPreference = "Stop"
}
if (-not $filed) {
    # The issue form, filled in through the URL; the long tool output goes through the clipboard.
    $q = "template=request-id.yml&title=" + [uri]::EscapeDataString($fields.title)
    foreach ($k in @("what", "kind", "game", "pattern", "rva", "mod")) {
        if ($fields.$k) { $q += "&$k=" + [uri]::EscapeDataString($fields.$k) }
    }
    $url = "https://github.com/$repoSlug/issues/new?$q"
    Get-Content $requestMd -Raw | Set-Clipboard
    Write-Host ""
    Write-Host "  Your browser opens the 'Request an ID' form, already filled in. Then:" -ForegroundColor Green
    Write-Host "    1. Click into the last box, 'Output of the ID request tool', and press Ctrl+V."
    Write-Host "       (The tool's full output is on your clipboard.)"
    Write-Host "    2. Check the text and press 'Submit new issue'."
    Write-Host "  If GitHub shows a 404 page, you don't have access to the CDAL repository yet: send"
    Write-Host "  $requestMd to the CDAL maintainers instead."
    Start-Process $url
}
Write-Host ""
Write-Host "Done." -ForegroundColor Green
