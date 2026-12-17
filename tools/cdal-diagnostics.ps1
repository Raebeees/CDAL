<#
.SYNOPSIS
    Collects everything needed for a CDAL bug report into one zip on the Desktop.

.DESCRIPTION
    Players run it by double-clicking "Collect report.cmd" in bin64\CDAL. It:
    1. finds the game (next to this script, through Steam, or by asking);
    2. reads the game version and fingerprint, the CDAL and BSX versions and the mods in bin64;
    3. copies the logs and settings of CDAL, BSX and the mods in bin64 (text files only), and the
       game's own logs from its 3 newest starts;
    4. lists the game runs CDAL kept (CDAL\runs\ and the current CDAL\session.json), picks one
       (the newest that went wrong, -Run, or the player's choice) and builds the summary from
       that run's own files: its session, notes, part of hooks.log, bsx.log and binaries;
    5. lists recent crashes of the game from the Windows event log and, only if the player
       agrees, copies the game's crash dumps from the last 7 days;
    6. replaces the Windows user name, PC name, Steam ids, e-mail addresses and anything that
       looks like a password, token or key (in other mods' settings too) with placeholders in
       every text it writes, and packs it all into a zip on the Desktop;
    7. opens the Bug report form with the versions and mod list filled in.

    It never copies saves, game archives or other game files. Outside the game folder it reads
    only the game's log folder, the crash dump folders and the Windows event log. Nothing is sent
    anywhere: the player attaches the zip themselves.

.EXAMPLE
    .\cdal-diagnostics.ps1                          # the usual case, with questions
.EXAMPLE
    .\cdal-diagnostics.ps1 -GameDir "D:\Steam\steamapps\common\Crimson Desert"
.EXAMPLE
    .\cdal-diagnostics.ps1 -NoPrompt -NoBrowser -OutDir C:\temp   # no questions (CI, scripts)
.EXAMPLE
    .\cdal-diagnostics.ps1 -Run 20261117-140309-4242   # the report about that run in CDAL\runs
#>
param(
    [string]$Run,               # the game run to report on: a folder name in CDAL\runs, or "current"; default: the newest that went wrong
    [string]$GameDir,           # folder that holds bin64\CrimsonDesert.exe; default: found automatically
    [string]$OutDir,            # where the zip goes; default: the Desktop
    [switch]$NoPrompt,          # ask nothing: no description, no crash dumps unless -IncludeDumps, no clipboard
    [switch]$NoBrowser,         # don't open the report form or Explorer
    [switch]$IncludeDumps,      # copy the game's crash dumps from the last 7 days without asking
    [switch]$NoDumps            # never copy crash dumps
)
$ErrorActionPreference = "Stop"
# No progress bars: Windows PowerShell draws them over the console text and leaves pieces of them behind.
$ProgressPreference = "SilentlyContinue"
$toolVersion = "1.3"
$repoUrl = "https://github.com/cdal-dev/CDAL"
$appId = 3321460
$exeName = "CrimsonDesert.exe"
$maxTextFile = 4MB           # bigger logs keep their first 256 KB and last 3.5 MB
$maxTextTotal = 60MB
$maxDumpTotal = 400MB
# cdal.dll SHA-256 of published releases, for installs without CDAL\release.txt (before 0.4.0).
$knownCdal = @{
    "7e10a06f84062ea5c4594112457b59145ae7850f5e1d65fb19b906e43af85160" = "v0.3.0"
    "9d983f03fc33d064ddf7f79fd68dba3789b446e602ddea06507be7ec614f73ce" = "v0.4.0"
}
# DLLs the game itself ships unsigned in bin64 (2.03.02). Signed DLLs (AMD, NVIDIA, Intel, Valve,
# Microsoft) are recognised by their signature. Anything else unsigned is listed as a mod.
$gameDlls = @("boost_system-vc140-mt-x64-1_68.dll", "boost_thread-vc140-mt-x64-1_68.dll", "cdt.dll", "cgraph.dll",
              "expat.dll", "gvc.dll", "hermessdkcorewrapper_release.dll", "libeay32.dll", "libpng18.dll", "librdkafka.dll",
              "librdkafkacpp.dll", "libzstd.dll", "ngfx_injection.dll", "pathplan.dll", "sentry.dll", "ssleay32.dll",
              "vicondatastreamsdk_cpp.dll", "xdot.dll", "zlib.dll")
# Files in bin64 that make Windows load a mod: ASI loaders, ReShade, and other proxy DLLs.
$proxyDlls = @("dinput8.dll", "winmm.dll", "version.dll", "winhttp.dll", "wininet.dll", "dsound.dll",
               "xinput1_3.dll", "xinput1_4.dll", "dxgi.dll", "d3d11.dll", "d3d12.dll", "opengl32.dll")
$textExtensions = @(".log", ".txt", ".ini", ".json", ".toml", ".cfg", ".yaml", ".yml", ".xml", ".csv", ".md")

function Step([int]$n, [string]$msg) { Write-Host ""; Write-Host "[$n/7] $msg" -ForegroundColor Cyan }
function Ok([string]$msg) { Write-Host "      OK    $msg" -ForegroundColor Green }
function Note([string]$msg) { Write-Host "      NOTE  $msg" -ForegroundColor Yellow }
function Info([string]$msg) { Write-Host "            $msg" }

function Pause-End {
    if (-not $NoPrompt) { Write-Host ""; Read-Host "Press Enter to close this window" | Out-Null }
}

function Ask-YesNo([string]$question, [bool]$default) {
    if ($NoPrompt) { return $default }
    $hint = if ($default) { "[Y/n]" } else { "[y/N]" }
    while ($true) {
        $a = (Read-Host "      $question $hint").Trim().ToLowerInvariant()
        if ($a -eq "") { return $default }
        if ($a -in @("y", "yes", "j", "ja")) { return $true }
        if ($a -in @("n", "no", "nej", "nein")) { return $false }
    }
}

# ---------------------------------------------------------------------------------------------
# Redaction: every text this script writes goes through Protect-Text.

$script:redactMap = @{}       # lower-case text -> placeholder
$script:redactWord = @{}      # names that must stand alone (user name, PC name), not paths
$script:redactRegex = $null
function Add-Redaction([string]$value, [string]$placeholder, [switch]$Word) {
    if ([string]::IsNullOrWhiteSpace($value) -or $value.Length -lt 3) { return }
    foreach ($v in @($value, $value.Replace("\", "/"), $value.Replace("\", "\\"))) {
        $script:redactMap[$v.ToLowerInvariant()] = $placeholder
        if ($Word) { $script:redactWord[$v.ToLowerInvariant()] = $true }
    }
    $script:redactRegex = $null
}

function Protect-Text([string]$text) {
    if (-not $text) { return $text }
    if ($script:redactMap.Count) {
        if (-not $script:redactRegex) {
            # One pass, longest first, so a placeholder is never redacted again and
            # C:\Users\name\AppData\Local wins over C:\Users\name.
            $alts = $script:redactMap.Keys | Sort-Object Length -Descending | ForEach-Object {
                if ($script:redactWord.ContainsKey($_)) { '(?<![A-Za-z0-9_])' + [regex]::Escape($_) + '(?![A-Za-z0-9_])' } else { [regex]::Escape($_) }
            }
            $script:redactRegex = New-Object regex (($alts -join "|"), "IgnoreCase")
        }
        $text = $script:redactRegex.Replace($text, [Text.RegularExpressions.MatchEvaluator] { param($m) $script:redactMap[$m.Value.ToLowerInvariant()] })
    }
    # Any other profile folder, e.g. a second account or a path written by another PC. Not a name that is
    # already a placeholder, also JSON-escaped (\u003cuser\u003e): the JSON text of diagnostics.json goes through
    # here again, and taking the u003c... after the escape's backslash left "\<user>", which isn't valid JSON.
    $text = [regex]::Replace($text, '(?i)([a-z]:[\\/]+(?:Users|Documents and Settings)[\\/]+)(?!<|u[0-9a-f]{4})[^\\/:*?"<>|\r\n]+', '$1<user>')
    $text = [regex]::Replace($text, '\b7656119\d{10}\b', '<steamid>')
    $text = [regex]::Replace($text, '(?i)((?:userdata|save)[\\/]+)\d{4,}(?=[\\/"\s]|$)', '$1<steamid>')
    $text = [regex]::Replace($text, '(?i)(SessionUid["'']?\s*[:=]\s*["'']?)[0-9A-Fa-f-]+', '$1<session>')
    $text = [regex]::Replace($text, '(?i)\b[a-z0-9._%+-]+@[a-z0-9.-]+\.[a-z]{2,}\b', '<email>')
    # Credentials in other mods' settings (.ini, .json, .toml, .yaml) and logs: the value after a key whose
    # name says it is secret, and tokens recognisable by their shape wherever they appear.
    $text = [regex]::Replace($text, $script:secretKey, '$1<secret>')
    $text = [regex]::Replace($text, $script:secretShape, '<secret>')
    return $text
}
# `key = value`, `key: value`, `"key": "value"`: the key names a password, secret, token, API or access key,
# cookie, credential, private key or webhook. Quoted values keep their quotes.
$script:secretKey = '(?im)(["'']?\b[\w.\-]*(?:pass(?:word|wd)|secret|token|api[_\-]?key|access[_\-]?key|auth[_\-]?key|client[_\-]?key|cookie|credential|private[_\-]?key|webhook)[\w.\-]*["'']?\s*[:=]\s*["'']?)(?!<secret>)[^"''\r\n,;}]+'
# Bearer headers, GitHub, OpenAI, Slack and AWS keys, Discord webhooks.
$script:secretShape = '(?i)(?:\bBearer\s+[A-Za-z0-9._~+/=\-]{16,}|\bgh[pousr]_[A-Za-z0-9]{20,}|\bgithub_pat_[A-Za-z0-9_]{20,}|\bsk-[A-Za-z0-9_\-]{20,}|\bxox[abprs]-[A-Za-z0-9\-]{10,}|\bAKIA[0-9A-Z]{16}\b|https://(?:\w+\.)?discord(?:app)?\.com/api/webhooks/\S+)'

function Write-TextFile([string]$path, [string]$text) {
    $dir = Split-Path -Parent $path
    if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
    [IO.File]::WriteAllText($path, (Protect-Text $text), (New-Object Text.UTF8Encoding $false))
}

# Reads a file the game may still have open. Long files keep their start and end.
function Read-Shared([string]$path) {
    $fs = [IO.File]::Open($path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete)
    try {
        $len = $fs.Length
        if ($len -le $maxTextFile) {
            $bytes = New-Object byte[] $len
            [void]$fs.Read($bytes, 0, $len)
            return Convert-Bytes $bytes
        }
        $head = New-Object byte[] 256KB
        [void]$fs.Read($head, 0, $head.Length)
        $tailLen = $maxTextFile - 256KB
        $tail = New-Object byte[] $tailLen
        [void]$fs.Seek($len - $tailLen, [IO.SeekOrigin]::Begin)
        [void]$fs.Read($tail, 0, $tailLen)
        return (Convert-Bytes $head) + "`n`n[... $([math]::Round(($len - $maxTextFile) / 1MB, 1)) MB cut by the CDAL report tool ...]`n`n" + (Convert-Bytes $tail)
    } finally { $fs.Dispose() }
}

function Convert-Bytes([byte[]]$bytes) {
    if ($bytes.Length -ge 2 -and $bytes[0] -eq 0xFF -and $bytes[1] -eq 0xFE) { return [Text.Encoding]::Unicode.GetString($bytes, 2, $bytes.Length - 2) }
    if ($bytes.Length -ge 2 -and $bytes[0] -eq 0xFE -and $bytes[1] -eq 0xFF) { return [Text.Encoding]::BigEndianUnicode.GetString($bytes, 2, $bytes.Length - 2) }
    # UTF-16 without a BOM: every other byte of ASCII text is zero.
    if ($bytes.Length -ge 8 -and $bytes[1] -eq 0 -and $bytes[3] -eq 0 -and $bytes[0] -ne 0) { return [Text.Encoding]::Unicode.GetString($bytes) }
    return [Text.Encoding]::UTF8.GetString($bytes)
}

function Get-Sha256([string]$path) {
    $fs = [IO.File]::Open($path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete)
    try {
        $sha = [Security.Cryptography.SHA256]::Create()
        return ([BitConverter]::ToString($sha.ComputeHash($fs)) -replace "-", "").ToLowerInvariant()
    } finally { $fs.Dispose() }
}

# PE header TimeDateStamp and SizeOfImage: how CDAL tells executables apart.
function Get-PeFingerprint([string]$path) {
    $fs = [IO.File]::Open($path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
    try {
        $buf = New-Object byte[] 4096
        $n = $fs.Read($buf, 0, $buf.Length)
        if ($n -lt 64 -or $buf[0] -ne 0x4D -or $buf[1] -ne 0x5A) { return $null }
        $pe = [BitConverter]::ToInt32($buf, 0x3C)
        if ($pe -lt 0 -or $pe + 24 + 60 -gt $n) { return $null }
        if ([BitConverter]::ToUInt32($buf, $pe) -ne 0x00004550) { return $null }
        return @{
            Timestamp   = [BitConverter]::ToUInt32($buf, $pe + 8)
            SizeOfImage = [BitConverter]::ToUInt32($buf, $pe + 24 + 56)
        }
    } finally { $fs.Dispose() }
}

function Hex([uint32]$v) { return "0x{0:X8}" -f $v }

# The 64-byte header of a CDAL\*.cdal database (docs/reference/FORMAT.md).
function Read-CdalHeader([string]$path) {
    $fs = [IO.File]::Open($path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
    try {
        $b = New-Object byte[] 64
        if ($fs.Read($b, 0, 64) -lt 64) { return $null }
        if ([Text.Encoding]::ASCII.GetString($b, 0, 4) -ne "CDAL") { return $null }
        $flags = [BitConverter]::ToUInt16($b, 6)
        return [pscustomobject]@{
            File        = Split-Path -Leaf $path
            Format      = [BitConverter]::ToUInt16($b, 4)
            HasValues   = [bool]($flags -band 1)
            Generated   = [bool]($flags -band 2)
            Timestamp   = [BitConverter]::ToUInt32($b, 8)
            SizeOfImage = [BitConverter]::ToUInt32($b, 12)
            Entries     = [BitConverter]::ToUInt32($b, 16)
            Build       = [Text.Encoding]::UTF8.GetString($b, 40, 24).TrimEnd([char]0)
        }
    } finally { $fs.Dispose() }
}

function Get-Signer([string]$path) {
    try {
        $s = Get-AuthenticodeSignature -LiteralPath $path
        if ($s.Status -eq "Valid" -and $s.SignerCertificate) {
            $cn = [regex]::Match($s.SignerCertificate.Subject, 'CN="?([^",]+)').Groups[1].Value
            return $cn
        }
    } catch { }
    return ""
}

function Get-VersionText([string]$path) {
    try {
        $v = [Diagnostics.FileVersionInfo]::GetVersionInfo($path)
        $parts = @()
        if ($v.FileVersion) { $parts += $v.FileVersion.Trim() }
        if ($v.ProductName) { $parts += $v.ProductName.Trim() }
        if ($v.CompanyName) { $parts += $v.CompanyName.Trim() }
        return ($parts -join " | ")
    } catch { return "" }
}

# ---------------------------------------------------------------------------------------------
# Game runs. cdal.dll keeps each finished run in CDAL\runs\<start>-<pid>\ at the next game start
# (docs/reference/FORMAT.md, "Run history"); the run in progress, or the last one when the game has
# not started since, is CDAL\session.json with the notes and hooks.log next to it.

$script:backupRoot = $null   # bin64\CDAL\backup\, set once the game is found
function Test-InBackup([string]$path) {
    return $script:backupRoot -and $path.StartsWith($script:backupRoot + "\", [StringComparison]::OrdinalIgnoreCase)
}

function Read-JsonFile([string]$path) {
    if (-not (Test-Path -LiteralPath $path)) { return $null }
    try { return (Read-Shared $path) | ConvertFrom-Json -ErrorAction Stop } catch { return $null }
}

# How a run ended, by the same rule cdal.dll writes into run.json: anything but a clean exit, or any
# note (crash, hang, exit), went wrong. A live session still "running" ended uncleanly unless the game runs.
function Get-RunEnd($session, [bool]$gameRunning) {
    $notes = @($session.notes | Where-Object { $_ })
    $ended = switch ("$($session.state)") {
        "exited" { if ($notes.Count) { "exited, with notes" } else { "exited" } }
        "running" { if ($gameRunning) { "still running" } else { "unclean exit (no clean exit was recorded)" } }
        "crashed" { "crashed" }
        "hung" { "hung" }
        default { "unknown" }
    }
    $failed = ($ended -notin @("exited", "still running")) -or $notes.Count -gt 0
    return [pscustomobject]@{ ended = $ended; failed = $failed }
}

function Get-Runs([string]$cdalDir, [bool]$gameRunning) {
    $list = @()
    foreach ($d in @(Get-ChildItem -LiteralPath (Join-Path $cdalDir "runs") -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^\d{8}-\d{6}-\d+$' })) {
        $s = Read-JsonFile (Join-Path $d.FullName "session.json")
        $r = Read-JsonFile (Join-Path $d.FullName "run.json")
        if (-not $s -and -not $r) { continue }
        $end = if ($r -and $r.ended) { [pscustomobject]@{ ended = "$($r.ended)"; failed = [bool]$r.failed } } else { Get-RunEnd $s $false }
        $started = if ($s -and $s.started) { "$($s.started)" } else { "$($r.started)" }
        # Evidence: a crash, a hang or a note of any kind, which says more than a run that only ended uncleanly.
        $noted = ($end.ended -in @("crashed", "hung")) -or @($s.notes | Where-Object { $_ }).Count -gt 0 -or @($r.notes | Where-Object { $_ }).Count -gt 0
        $list += [pscustomobject]@{ name = $d.Name; current = $false; folder = $d.FullName; session = $s; started = $started; ended = $end.ended; failed = $end.failed; noted = $noted }
    }
    $live = Read-JsonFile (Join-Path $cdalDir "session.json")
    if ($live -and $live.started) {
        $end = Get-RunEnd $live $gameRunning
        $noted = ($end.ended -in @("crashed", "hung")) -or @($live.notes | Where-Object { $_ }).Count -gt 0
        $list += [pscustomobject]@{ name = "current"; current = $true; folder = $cdalDir; session = $live; started = "$($live.started)"; ended = $end.ended; failed = $end.failed; noted = $noted }
    }
    return @($list | Sort-Object @{ Expression = { $_.started }; Descending = $true }, @{ Expression = { $_.current }; Descending = $true }, @{ Expression = { $_.name }; Descending = $true })
}

# The text files of a run, as name -> text. A kept run: everything in its folder. The current run: its
# session.json, the notes it names, its own part of hooks.log (from its "session start:" line, also when
# that is in hooks.old.log) and BSX\bsx.log.
function Get-RunFiles($run, [string]$cdalDir, [string]$bin64) {
    $files = [ordered]@{}
    if (-not $run.current) {
        foreach ($f in @(Get-ChildItem -LiteralPath $run.folder -File -ErrorAction SilentlyContinue | Where-Object { $_.Extension -in @(".json", ".log", ".txt") } | Sort-Object Name)) {
            try { $files[$f.Name] = Read-Shared $f.FullName } catch { }
        }
        return $files
    }
    $files["session.json"] = Read-Shared (Join-Path $cdalDir "session.json")
    foreach ($n in @($run.session.notes | Where-Object { $_ -and "$_" -notmatch '[\\/:]|\.\.' })) {
        $p = Join-Path $cdalDir "$n"
        if (Test-Path -LiteralPath $p) { try { $files["$n"] = Read-Shared $p } catch { } }
    }
    $tag = 'session start: [^\r\n]*, pid ' + [regex]::Escape("$($run.session.pid)") + '(?!\d)'
    $part = $null
    foreach ($name in @("hooks.log", "hooks.old.log")) {
        $p = Join-Path $cdalDir $name
        if (-not (Test-Path -LiteralPath $p)) { continue }
        $text = Read-Shared $p
        $m = @([regex]::Matches($text, "(?m)^[^\r\n]*$tag"))
        if ($m.Count) {
            $part = $text.Substring($m[-1].Index)
            if ($name -eq "hooks.old.log" -and (Test-Path -LiteralPath (Join-Path $cdalDir "hooks.log"))) { $part += Read-Shared (Join-Path $cdalDir "hooks.log") }
            break
        }
    }
    if ($null -ne $part) { $files["hooks.log"] = $part }
    foreach ($rel in @("BSX\bsx.log", "BSX\bsx.old.log", "BSX\loading-plugin.txt")) {
        $p = Join-Path $bin64 $rel
        $leaf = Split-Path -Leaf $rel
        if (Test-Path -LiteralPath $p) { try { $files[$leaf] = Read-Shared $p } catch { } }
    }
    return $files
}

# Three kinds of hook problem in a run's hooks.log, worded as cdal.dll writes them (src/cdal_hooks.cpp,
# src/cdal_c.cpp): an ID with no value on this build, a hook CDAL refused (a conflict with another mod
# or a place that can't be hooked), and code another mod hooked without CDAL.
# A DLL of Windows itself, never a mod: one that bin64 doesn't have and Windows' own folders do
# (win32u.dll, user32.dll). A cdal.dll before PF-027's fix named win32u.dll as an outside hook whenever a
# mod hooked a user32.dll export that jumps there. A proxy DLL in bin64 named like a Windows one
# (winmm.dll, the ASI loader) is in bin64, so it stays a mod.
function Test-WindowsDll([string]$file) {
    if (-not $file -or $file -match '[\\/:]' -or $file -notmatch '\.(dll|drv|sys)$') { return $false }
    if ($script:bin64Names -and $script:bin64Names.Contains($file.ToLowerInvariant())) { return $false }
    foreach ($d in @("System32", "SysWOW64")) {
        if (Test-Path -LiteralPath (Join-Path $env:windir "$d\$file")) { return $true }
    }
    return $file.ToLowerInvariant() -in @("win32u.dll", "ntdll.dll", "kernelbase.dll", "kernel32.dll", "user32.dll", "gdi32.dll", "gdi32full.dll")
}

function Get-HookProblems([string]$log, $session) {
    $lines = @(($log -split "`n") | ForEach-Object { $_.TrimEnd() } | Where-Object { $_ })
    $missing = @($lines | Where-Object { $_ -match 'refused [a-z ]+ on id \d+ for |: require failed on ' })
    $refused = @($lines | Where-Object { $_ -match 'refused (function hook|mid hook|patch) at ' })
    $outside = @($lines | Where-Object { $_ -match 'already hooked outside CDAL by |was overwritten by someone else' } |
        Where-Object { -not (Test-WindowsDll ([regex]::Match($_, 'outside CDAL by (.+?); chaining').Groups[1].Value)) })
    $outsideMods = @(@($session.foreign_hooks | Where-Object { $_ } | ForEach-Object { "$_" }) +
        @($outside | ForEach-Object { [regex]::Match($_, 'outside CDAL by (.+?); chaining').Groups[1].Value } | Where-Object { $_ }) |
        Where-Object { -not (Test-WindowsDll $_) } | Select-Object -Unique)
    return [ordered]@{
        missing_ids = @($missing | ForEach-Object { Protect-Text $_ })
        refused_hooks = @($refused | ForEach-Object {
            $kind = if ($_ -match 'overlaps the ') { "conflict" } else { "can't be hooked" }
            [ordered]@{ kind = $kind; line = (Protect-Text $_) } })
        outside_hooks = @($outside | ForEach-Object { Protect-Text $_ })
        outside_modules = @($outsideMods | ForEach-Object { Protect-Text $_ })
    }
}

# A note (crash-, hang-, exit-*.txt, or a kind added later): its kind, its first "<Kind>:" line, and the
# suspects it marks with "<<". A "<<" line of its own belongs to the line above it; a heading that says
# what '<<' marks ("('<<' marks a suspect):") is not one. A hang note's suspects are first the mods on the
# stuck thread's stack (its "Mods and other DLLs on the stuck thread's stack" lines), nearest first.
function Get-NoteSummary([string]$name, [string]$text) {
    $noteLines = @(($text -split "`n") | ForEach-Object { $_.TrimEnd() })
    $kind = if ($name -match '^([a-z]+)-') { $Matches[1] } else { "other" }
    $what = @($noteLines | Where-Object { $_ -match '^[A-Z][A-Za-z ]+: ' -and $_ -notmatch '^CDAL ' } | Select-Object -First 1)
    $suspects = New-Object System.Collections.Generic.List[string]
    if ($kind -eq "hang") {
        $inStack = $false
        foreach ($l in $noteLines) {
            $t = $l.Trim()
            if ($t -match "^Mods and other DLLs on the stuck thread's stack") { $inStack = $true; continue }
            if ($inStack -and -not $t) { break }
            # cdal.dll is there whenever a mid hook runs (its dispatcher): the mod's own lines say more.
            if ($inStack -and $t -ne "none" -and $t -notmatch '^cdal\.dll \(' -and $suspects.Count -lt 10) { $suspects.Add((Protect-Text "on the stuck thread: $t")) }
        }
    }
    $prev = ""
    foreach ($l in $noteLines) {
        $t = $l.Trim()
        if ($t -match '<<' -and $t -notmatch "'<<' marks" -and $suspects.Count -lt 10) {
            $suspects.Add((Protect-Text $(if ($t.StartsWith("<<") -and $prev) { "$prev $t" } else { $t })))
        }
        if ($t -and -not $t.StartsWith("<<")) { $prev = $t }
    }
    $sig = @($noteLines | Where-Object { $_ -match '^Signature:\s*(.+)$' } | Select-Object -First 1)
    $sigText = if ($sig.Count) { Protect-Text (($sig[0] -replace '^Signature:\s*', '').Trim()) } else { "" }
    return [ordered]@{ file = (Protect-Text $name); kind = $kind; what = $(if ($what.Count) { Protect-Text $what[0] } else { "" }); signature = $sigText; suspects = $suspects.ToArray() }
}

# ---------------------------------------------------------------------------------------------
# Finding the game

function Test-GameDir([string]$dir) {
    return $dir -and (Test-Path -LiteralPath (Join-Path $dir "bin64\$exeName"))
}

function Get-SteamLibraries {
    $steam = $null
    foreach ($key in @("HKCU:\Software\Valve\Steam", "HKLM:\SOFTWARE\WOW6432Node\Valve\Steam", "HKLM:\SOFTWARE\Valve\Steam")) {
        try {
            $p = Get-ItemProperty -Path $key -ErrorAction Stop
            if ($p.SteamPath) { $steam = $p.SteamPath; break }
            if ($p.InstallPath) { $steam = $p.InstallPath; break }
        } catch { }
    }
    $libs = @()
    if ($steam) {
        $libs += $steam
        # Steam account ids name the folders in userdata and in the game's save path: redact them.
        foreach ($u in Get-ChildItem -LiteralPath (Join-Path $steam "userdata") -Directory -ErrorAction SilentlyContinue) {
            if ($u.Name -match '^\d{4,}$') { Add-Redaction $u.Name "<steamid>" -Word }
        }
        $vdf = Join-Path $steam "steamapps\libraryfolders.vdf"
        if (Test-Path -LiteralPath $vdf) {
            foreach ($m in [regex]::Matches((Get-Content -LiteralPath $vdf -Raw), '"path"\s+"([^"]+)"')) {
                $libs += $m.Groups[1].Value.Replace("\\", "\")
            }
        }
    }
    return $libs | Select-Object -Unique
}

function Find-Game {
    if ($GameDir) {
        foreach ($d in @($GameDir, (Split-Path -Parent $GameDir))) { if (Test-GameDir $d) { return (Resolve-Path -LiteralPath $d).Path } }
        throw "There is no bin64\$exeName in '$GameDir'."
    }
    # Next to this script: bin64\CDAL\ (installed with CDAL), bin64\, or the game folder.
    $here = $PSScriptRoot
    foreach ($d in @((Split-Path -Parent (Split-Path -Parent $here)), (Split-Path -Parent $here), $here)) {
        if ($d -and (Test-GameDir $d)) { return $d }
    }
    try {
        $p = Get-Process -Name "CrimsonDesert" -ErrorAction Stop | Select-Object -First 1
        if ($p.Path) { $d = Split-Path -Parent (Split-Path -Parent $p.Path); if (Test-GameDir $d) { return $d } }
    } catch { }
    foreach ($lib in Get-SteamLibraries) {
        $manifest = Join-Path $lib "steamapps\appmanifest_$appId.acf"
        $name = "Crimson Desert"
        if (Test-Path -LiteralPath $manifest) {
            $m = [regex]::Match((Get-Content -LiteralPath $manifest -Raw), '"installdir"\s+"([^"]+)"')
            if ($m.Success) { $name = $m.Groups[1].Value }
        }
        $d = Join-Path $lib "steamapps\common\$name"
        if (Test-GameDir $d) { return $d }
    }
    try {
        $u = Get-ItemProperty "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Steam App $appId" -ErrorAction Stop
        if (Test-GameDir $u.InstallLocation) { return $u.InstallLocation }
    } catch { }
    if ($NoPrompt) { throw "Couldn't find Crimson Desert. Run again with -GameDir." }
    Note "Couldn't find Crimson Desert by itself. A folder picker opens now:"
    Info "choose the 'Crimson Desert' folder, the one that has the 'bin64' folder inside."
    Add-Type -AssemblyName System.Windows.Forms
    $dlg = New-Object System.Windows.Forms.FolderBrowserDialog
    $dlg.Description = "Choose the Crimson Desert folder (the one that has 'bin64' inside)"
    while ($dlg.ShowDialog() -eq [System.Windows.Forms.DialogResult]::OK) {
        foreach ($d in @($dlg.SelectedPath, (Split-Path -Parent $dlg.SelectedPath))) { if (Test-GameDir $d) { return $d } }
        Note "That folder has no bin64\$exeName. Try again, or press Cancel to stop."
    }
    throw "No game folder chosen."
}

# ---------------------------------------------------------------------------------------------

Write-Host ""
Write-Host "  CDAL report tool $toolVersion" -ForegroundColor White
Write-Host "  Collects the logs and versions a CDAL bug report needs into one zip on your Desktop."
Write-Host "  It copies no saves and no game files, and sends nothing: you attach the zip yourself."

try {
    $stamp = Get-Date -Format "yyyy-MM-dd-HHmm"
    if (-not $OutDir) { $OutDir = [Environment]::GetFolderPath("Desktop") }
    if (-not $OutDir -or -not (Test-Path -LiteralPath $OutDir)) { $OutDir = $env:USERPROFILE }
    $work = Join-Path ([IO.Path]::GetTempPath()) "CDAL-report-$stamp-$PID"
    $null = New-Item -ItemType Directory -Force -Path $work
    $summary = New-Object System.Collections.Generic.List[string]   # summary.md
    $problems = New-Object System.Collections.Generic.List[string]  # "Things to look at" in the summary
    $collected = New-Object System.Collections.Generic.List[string] # what's in the zip, shown at the end
    $facts = [ordered]@{ tool = $toolVersion; created = (Get-Date).ToString("yyyy-MM-dd HH:mm:ss zzz") }

    # ---- 1. Game -------------------------------------------------------------------------------
    Step 1 "Finding Crimson Desert"
    $game = Find-Game
    $bin64 = Join-Path $game "bin64"
    Add-Redaction $game "<game>"
    $null = Get-SteamLibraries   # also registers the Steam account ids for redaction
    Add-Redaction $env:USERPROFILE "<home>"
    Add-Redaction $env:LOCALAPPDATA "<localappdata>"
    Add-Redaction $env:APPDATA "<appdata>"
    Add-Redaction $env:USERNAME "<user>" -Word
    # A PC name that is a plain word (HOME, GAMING) also appears in mod settings as an ordinary word,
    # e.g. the Home key, so it is only replaced in network paths. Names like DESKTOP-4F2K9QX everywhere.
    if ($env:COMPUTERNAME -match '^[A-Za-z]+$') { Add-Redaction ("\\" + $env:COMPUTERNAME) "\\<pc>" }
    else { Add-Redaction $env:COMPUTERNAME "<pc>" -Word }
    if ($env:USERDOMAIN -ne $env:COMPUTERNAME -and $env:USERDOMAIN -notmatch '^[A-Za-z]+$') { Add-Redaction $env:USERDOMAIN "<domain>" -Word }
    Ok "found the game"
    Info (Protect-Text $game)
    $running = @(Get-Process -Name "CrimsonDesert" -ErrorAction SilentlyContinue).Count -gt 0
    if ($running) { Note "the game is running. That's fine: the logs are read as they are now." }

    # ---- 2. Game version -----------------------------------------------------------------------
    Step 2 "Reading the game version"
    $exe = Join-Path $bin64 $exeName
    $exeItem = Get-Item -LiteralPath $exe
    $fp = Get-PeFingerprint $exe
    $exeVersion = [Diagnostics.FileVersionInfo]::GetVersionInfo($exe).FileVersion
    if ($exeVersion) { $exeVersion = $exeVersion.Trim() } else { $exeVersion = "unknown" }
    Info "hashing $exeName ($([math]::Round($exeItem.Length / 1MB)) MB), a few seconds..."
    $exeSha = Get-Sha256 $exe
    $facts.game = [ordered]@{
        exe_version = $exeVersion; pe_timestamp = (Hex $fp.Timestamp); size_of_image = (Hex $fp.SizeOfImage)
        sha256 = $exeSha; size = $exeItem.Length; modified = $exeItem.LastWriteTime.ToString("yyyy-MM-dd HH:mm"); running = $running
    }
    try {
        $acf = Get-ChildItem -LiteralPath (Split-Path -Parent (Split-Path -Parent $game)) -Filter "appmanifest_$appId.acf" -ErrorAction Stop | Select-Object -First 1
        if ($acf) {
            $t = Get-Content -LiteralPath $acf.FullName -Raw
            $facts.game.steam_build_id = [regex]::Match($t, '"buildid"\s+"(\d+)"').Groups[1].Value
            $facts.game.steam_beta = [regex]::Match($t, '"BetaKey"\s+"([^"]*)"').Groups[1].Value
        }
    } catch { }
    Ok "exe $exeVersion  (fingerprint $(Hex $fp.Timestamp) / $(Hex $fp.SizeOfImage))"

    # ---- 3. CDAL and BSX -----------------------------------------------------------------------
    Step 3 "Checking CDAL and BSX"
    $cdalDir = Join-Path $bin64 "CDAL"
    $script:backupRoot = Join-Path $cdalDir "backup"
    $cdalDll = Join-Path $bin64 "cdal.dll"
    $cdal = [ordered]@{ installed = (Test-Path -LiteralPath $cdalDll) }
    if ($cdal.installed) {
        $cdal.sha256 = Get-Sha256 $cdalDll
        $cdal.modified = (Get-Item -LiteralPath $cdalDll).LastWriteTime.ToString("yyyy-MM-dd HH:mm")
        # CDAL 0.6.0 and later have a version resource; older ones are known by their hash
        $cdal.file_version = ([Diagnostics.FileVersionInfo]::GetVersionInfo($cdalDll).FileVersion -as [string])
        if ($cdal.file_version) { $cdal.file_version = $cdal.file_version.Trim() }
        $rel = Join-Path $cdalDir "release.txt"
        if (Test-Path -LiteralPath $rel) { $cdal.release = (Get-Content -LiteralPath $rel -TotalCount 1).Trim() }
        elseif ($knownCdal.ContainsKey($cdal.sha256)) { $cdal.release = $knownCdal[$cdal.sha256] }
        elseif ($cdal.file_version) { $cdal.release = "$($cdal.file_version) (sha256 $($cdal.sha256.Substring(0, 12)))" }
        else { $cdal.release = "unknown build (sha256 $($cdal.sha256.Substring(0, 12)))" }
        Ok "cdal.dll $($cdal.release)"
        if ($cdal.file_version -and (Test-Path -LiteralPath $rel) -and $cdal.release) {
            $relVer = if ($cdal.release -match '^v?(\d+\.\d+\.\d+)') { $Matches[1] } else { "" }
            $dllVer = if ($cdal.file_version -match '^(\d+\.\d+\.\d+)') { $Matches[1] } else { "" }
            if ($relVer -and $dllVer -and $relVer -ne $dllVer) {
                Note "cdal.dll ($($cdal.file_version)) does not match CDAL\release.txt ($($cdal.release))"
                $problems.Add("cdal.dll file version ($($cdal.file_version)) does not match CDAL\release.txt ($($cdal.release)): files from different CDAL releases may be mixed in bin64.")
            }
        }
    } else {
        Note "cdal.dll is not in bin64, so CDAL is not installed."
        $problems.Add("cdal.dll is not in bin64: CDAL is not installed.")
    }
    $disabledNotes = @()
    foreach ($offFile in @("crash-notes.off", "hang-notes.off", "frame-signal.off")) {
        if (Test-Path -LiteralPath (Join-Path $cdalDir $offFile)) { $disabledNotes += $offFile }
    }
    $cdal.notes_disabled = $disabledNotes
    if ($disabledNotes.Count) {
        Note "CDAL diagnostic notes switched off: $($disabledNotes -join ', ')"
        $problems.Add("CDAL diagnostic notes are switched off ($($disabledNotes -join ', ') in bin64\CDAL), so crashes or hangs of that kind leave no note.")
    }
    # CDAL\backup\<version>\ is the updater's copy of the release before (update-data.ps1): never loaded.
    $backupDir = Join-Path $cdalDir "backup"
    $cdal.backups = @(Get-ChildItem -LiteralPath $backupDir -Directory -ErrorAction SilentlyContinue | Sort-Object Name | ForEach-Object {
        [ordered]@{ release = $_.Name; files = @(Get-ChildItem -LiteralPath $_.FullName -File -Recurse -ErrorAction SilentlyContinue | ForEach-Object { $_.Name }) } })
    if ($cdal.backups.Count) { Info "CDAL\backup: the updater's copy of the release before ($(($cdal.backups | ForEach-Object { $_.release }) -join ', ')), not loaded" }
    $others = @(Get-ChildItem -LiteralPath $bin64 -Recurse -Filter "cdal.dll" -ErrorAction SilentlyContinue | Where-Object { $_.DirectoryName -ne $bin64 -and -not (Test-InBackup $_.FullName) })
    if ($others.Count) {
        $list = ($others | ForEach-Object { $_.FullName.Substring($bin64.Length + 1) }) -join ", "
        Note "more copies of cdal.dll: $list"
        $problems.Add("Extra copies of cdal.dll in bin64 subfolders ($list). There must be only one, bin64\cdal.dll.")
    }
    $cdal.extra_copies = @($others | ForEach-Object { $_.FullName.Substring($bin64.Length + 1) })

    $dbs = @()
    if (Test-Path -LiteralPath $cdalDir) {
        foreach ($f in Get-ChildItem -LiteralPath $cdalDir -Filter "*.cdal" -ErrorAction SilentlyContinue) {
            $h = Read-CdalHeader $f.FullName
            if ($h) { $dbs += $h } else { $problems.Add("CDAL\$($f.Name) is not a valid CDAL database.") }
        }
    }
    $match = $dbs | Where-Object { $_.HasValues -and $_.Timestamp -eq $fp.Timestamp -and $_.SizeOfImage -eq $fp.SizeOfImage } | Select-Object -First 1
    $cdal.databases = @($dbs | ForEach-Object { [ordered]@{ file = $_.File; build = $_.Build; has_values = $_.HasValues; runtime_generated = $_.Generated; pe_timestamp = (Hex $_.Timestamp); size_of_image = (Hex $_.SizeOfImage); entries = $_.Entries } })
    if ($match) {
        $cdal.data_for_this_exe = $match.Build
        Ok "CDAL data knows this game version ($($match.File), build $($match.Build))"
    } elseif ($cdal.installed) {
        $cdal.data_for_this_exe = $null
        Note "no CDAL data for this game version: CDAL mods scan for their addresses instead."
        $problems.Add("The CDAL data has no entry for this exe ($exeVersion, $(Hex $fp.Timestamp)/$(Hex $fp.SizeOfImage)). After a game patch that is expected until a CDAL-data zip for the new build is out; install it from $repoUrl/releases when it is.")
    }
    $facts.cdal = $cdal

    $bsxAsi = Get-ChildItem -LiteralPath $bin64 -Filter "BSX*.asi" -ErrorAction SilentlyContinue | Select-Object -First 1
    $bsxDir = Join-Path $bin64 "BSX"
    $bsx = [ordered]@{ installed = [bool]$bsxAsi; plugins = @() }
    if ($bsxAsi) {
        $bsx.asi = $bsxAsi.Name
        $bsx.sha256 = Get-Sha256 $bsxAsi.FullName
        $bsx.file_version = ([Diagnostics.FileVersionInfo]::GetVersionInfo($bsxAsi.FullName).FileVersion -as [string])
        if ($bsx.file_version) { $bsx.file_version = $bsx.file_version.Trim() }
        $plugins = Join-Path $bsxDir "plugins"
        if (Test-Path -LiteralPath $plugins) {
            $bsx.plugins = @(Get-ChildItem -LiteralPath $plugins -Filter "*.dll" -Recurse -ErrorAction SilentlyContinue | ForEach-Object {
                [ordered]@{ file = $_.FullName.Substring($plugins.Length + 1); size = $_.Length; sha256 = (Get-Sha256 $_.FullName); modified = $_.LastWriteTime.ToString("yyyy-MM-dd HH:mm") } })
        }
        Ok "BSX installed ($($bsxAsi.Name), $($bsx.plugins.Count) plugin(s))"
    } else {
        Info "BSX is not installed (that's fine, it's optional)"
    }
    $facts.bsx = $bsx

    # The game run this report is about: -Run, else the newest that crashed, hung or wrote a note, else
    # the newest that went wrong some other way (an unclean exit with no note: a kill, often the player's own),
    # else the newest.
    $runs = @(Get-Runs $cdalDir $running)
    $facts.runs = @($runs | ForEach-Object { [ordered]@{ name = $_.name; started = (Protect-Text $_.started); ended = (Protect-Text $_.ended); failed = $_.failed } })
    $chosen = $null
    if ($Run) {
        $chosen = $runs | Where-Object { $_.name -eq $Run } | Select-Object -First 1
        if (-not $chosen) { throw "There is no game run '$Run'. Runs CDAL kept: $(if ($runs.Count) { ($runs | ForEach-Object { $_.name }) -join ', ' } else { 'none' })." }
    } elseif ($runs.Count) {
        $default = [array]::IndexOf($runs, ($runs | Where-Object { $_.failed -and $_.noted } | Select-Object -First 1))
        if ($default -lt 0) { $default = [array]::IndexOf($runs, ($runs | Where-Object { $_.failed } | Select-Object -First 1)) }
        if ($default -lt 0) { $default = 0 }
        $chosen = $runs[$default]
        if ($runs.Count -gt 1) {
            Info "CDAL kept these game runs, newest first ('!' went wrong):"
            for ($i = 0; $i -lt $runs.Count; $i++) {
                Info ("  {0,2}. {1} {2,-22} {3}, started {4}" -f ($i + 1), $(if ($runs[$i].failed) { "!" } else { " " }), $runs[$i].name, $runs[$i].ended, (Protect-Text $runs[$i].started))
            }
            if (-not $NoPrompt) {
                while ($true) {
                    $a = (Read-Host "      Which run is the report about? [Enter = $($default + 1)]").Trim()
                    if ($a -eq "") { break }
                    $n = 0
                    if ([int]::TryParse($a, [ref]$n) -and $n -ge 1 -and $n -le $runs.Count) { $chosen = $runs[$n - 1]; break }
                }
            }
        }
    }
    if ($chosen) {
        Ok "the report is about the game run $($chosen.name): $($chosen.ended), started $(Protect-Text $chosen.started)"
    } elseif ($cdal.installed) {
        Info "CDAL kept no game run yet (no CDAL\session.json): no mod has used CDAL in the game since it was installed"
    }

    # ---- 4. Mods in bin64 ----------------------------------------------------------------------
    Step 4 "Listing the mods in bin64"
    $inventory = New-Object System.Collections.Generic.List[object]
    $mods = New-Object System.Collections.Generic.List[object]
    $loaders = New-Object System.Collections.Generic.List[string]
    $codeFiles = @(Get-ChildItem -LiteralPath $bin64 -Recurse -File -ErrorAction SilentlyContinue | Where-Object { $_.Extension -in @(".asi", ".dll") })
    Info "reading $($codeFiles.Count) .asi/.dll files..."
    foreach ($f in $codeFiles) {
        $rel = $f.FullName.Substring($bin64.Length + 1)
        $signer = if ($f.Extension -eq ".dll") { Get-Signer $f.FullName } else { "" }
        $inBackup = Test-InBackup $f.FullName
        $row = [ordered]@{
            file = $rel; size = $f.Length; modified = $f.LastWriteTime.ToString("yyyy-MM-dd HH:mm")
            sha256 = (Get-Sha256 $f.FullName); version = (Get-VersionText $f.FullName); signed_by = $signer; cdal_backup = $inBackup
        }
        $inventory.Add($row)
        if ($inBackup) { continue }   # the updater's backup is not loaded: never a mod or a loader
        $isRoot = -not $rel.Contains("\")
        $isProxy = $isRoot -and ($f.Name.ToLowerInvariant() -in $proxyDlls) -and ($signer -notmatch "Microsoft")
        if ($isProxy) { $loaders.Add($f.Name) }
        $isGame = $isRoot -and ($f.Name.ToLowerInvariant() -in $gameDlls)
        $row.game_file = $isGame
        # A mod: any .asi, a loader, or an unsigned DLL that the game doesn't ship.
        if ($f.Extension -eq ".asi" -or $isProxy -or (-not $signer -and -not $isGame -and $rel -notlike "CDAL\*" -and $rel -ne "cdal.dll")) { $mods.Add($row) }
    }
    $facts.mods = $mods.ToArray()
    $facts.asi_loaders = $loaders.ToArray()
    $script:bin64Names = New-Object 'System.Collections.Generic.HashSet[string]'
    foreach ($row in $inventory) { if (-not $row.cdal_backup) { $null = $script:bin64Names.Add((Split-Path -Leaf $row.file).ToLowerInvariant()) } }
    if ($loaders.Count) { Ok "ASI loader / proxy DLL: $($loaders -join ', ')" }
    elseif (@($mods | Where-Object { $_.file -like "*.asi" }).Count) {
        Note "there are .asi mods but no ASI loader (winmm.dll, dinput8.dll, ...), so they don't load."
        $problems.Add("There are .asi files in bin64 but no ASI loader such as winmm.dll or dinput8.dll, so no ASI mod loads.")
    }
    $backupCount = @($inventory | Where-Object { $_.cdal_backup }).Count
    Ok ("$($mods.Count) mod file(s) found; the other $($codeFiles.Count - $mods.Count - $backupCount) .asi/.dll file(s) in bin64 belong to the game or CDAL" +
        $(if ($backupCount) { ", and $backupCount are CDAL's backup of the release before" } else { "" }))
    foreach ($m in $mods) { Info $m.file }
    $nonStock = @(Get-ChildItem -LiteralPath $bin64 -Recurse -File -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -gt (Get-Date).AddDays(-2) -and $_.Extension -notin $textExtensions -and $_.Name.ToLowerInvariant() -notin $gameDlls })
    $facts.bin64_changed_last_48h = @($nonStock | ForEach-Object { $_.FullName.Substring($bin64.Length + 1) })

    # Mod manager state: names and dates only, nothing is copied from outside bin64.
    $dmm = [ordered]@{}
    $papgt = Join-Path $game "meta\0.papgt"
    if (Test-Path -LiteralPath $papgt) {
        $pi = Get-Item -LiteralPath $papgt
        $dmm.papgt = [ordered]@{ size = $pi.Length; modified = $pi.LastWriteTime.ToString("yyyy-MM-dd HH:mm"); sha256 = (Get-Sha256 $papgt) }
    }
    $dmm.game_folders = @(Get-ChildItem -LiteralPath $game -Directory -ErrorAction SilentlyContinue | ForEach-Object { $_.Name })
    $dmm.extra_folders = @($dmm.game_folders | Where-Object { $_ -notmatch '^\d{4}$' -and $_ -notin @("bin64", "meta", "_CommonRedist") })
    $facts.game_folder = $dmm
    if ($dmm.extra_folders.Count) { Info "mod folders in the game folder: $($dmm.extra_folders -join ', ')" }

    # ---- 5. Logs -------------------------------------------------------------------------------
    Step 5 "Copying logs and settings"
    $textTotal = 0
    # Not CDAL\runs\ (the chosen run goes into run\ below) and not CDAL\backup\. With a kept run chosen, not
    # the live session files either: everything about the run comes from its own folder.
    $runsRoot = Join-Path $cdalDir "runs"
    $liveRun = @("CDAL\hooks.log", "CDAL\hooks.old.log", "CDAL\session.json", "CDAL\session-prev.json", "BSX\bsx.log", "BSX\bsx.old.log", "BSX\loading-plugin.txt")
    $texts = @(Get-ChildItem -LiteralPath $bin64 -Recurse -File -ErrorAction SilentlyContinue | Where-Object {
        $rel = $_.FullName.Substring($bin64.Length + 1)
        $_.Extension -in $textExtensions -and -not (Test-InBackup $_.FullName) -and
        -not $_.FullName.StartsWith($runsRoot + "\", [StringComparison]::OrdinalIgnoreCase) -and
        -not ($chosen -and -not $chosen.current -and ($rel -in $liveRun -or $rel -match '^CDAL\\[a-z]+-\d{8}-\d{6}-\d+\.txt$'))
    })
    # Mods that write one log per run (e.g. <mod>-<pid>.log): keep the 8 newest per folder.
    $texts = $texts | Group-Object DirectoryName | ForEach-Object {
        $logs = @($_.Group | Where-Object { $_.Extension -eq ".log" } | Sort-Object LastWriteTime -Descending)
        @($_.Group | Where-Object { $_.Extension -ne ".log" }) + @($logs | Select-Object -First 8)
    }
    $texts = @($texts | Sort-Object { if ($_.FullName -like "*\CDAL\*" -or $_.FullName -like "*\BSX\*") { 0 } else { 1 } }, { - $_.LastWriteTime.Ticks })
    $skipped = New-Object System.Collections.Generic.List[string]
    foreach ($f in $texts) {
        $rel = $f.FullName.Substring($bin64.Length + 1)
        $size = [math]::Min($f.Length, $maxTextFile)
        if ($textTotal + $size -gt $maxTextTotal) { $skipped.Add($rel); continue }
        try {
            Write-TextFile (Join-Path $work "bin64\$rel") (Read-Shared $f.FullName)
            $textTotal += $size
            $collected.Add("bin64\$rel")
        } catch { $skipped.Add("$rel (couldn't read: $($_.Exception.Message))") }
    }
    # The game's own log, one per start (Launcher_<date>_<pid>.log): the 3 newest.
    $gameLogs = @(Get-ChildItem -LiteralPath (Join-Path $env:LOCALAPPDATA "Pearl Abyss\log") -Filter "Launcher_*.log" -File -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 3)
    foreach ($f in $gameLogs) {
        try {
            Write-TextFile (Join-Path $work "game-logs\$($f.Name)") (Read-Shared $f.FullName)
            $collected.Add("game-logs\$($f.Name)")
        } catch { $skipped.Add("game log $($f.Name) (couldn't read: $($_.Exception.Message))") }
    }
    if ($gameLogs.Count) { Ok "$($gameLogs.Count) game log(s) from the newest game starts" }
    if ($skipped.Count) { $facts.logs_left_out = $skipped.ToArray() }
    Ok "$($collected.Count) text file(s) from bin64 ($([math]::Round($textTotal / 1MB, 1)) MB)"
    foreach ($want in @("CDAL\hooks.log", "CDAL\cdal-report.json", "BSX\bsx.log", "BSX\bsx.old.log", "BSX\loading-plugin.txt", "BSX\cdal-report.json", "CDAL\cdal.log")) {
        if (Test-Path -LiteralPath (Join-Path $bin64 $want)) { Info "  $want" }
    }
    if (Test-Path -LiteralPath (Join-Path $bin64 "BSX\loading-plugin.txt")) {
        Note "BSX\loading-plugin.txt exists: BSX plugins are currently held off."
        $problems.Add("BSX\loading-plugin.txt is present (a previous crash while loading a BSX plugin left BSX plugins disabled until this file is removed).")
    }
    if ($cdal.installed -and -not (Test-Path -LiteralPath (Join-Path $cdalDir "hooks.log"))) {
        Note "there is no CDAL\hooks.log yet: no mod has hooked through CDAL since it was installed."
    }
    # The chosen game run: its own files go into run\<name>\ in the zip, and everything the summary says
    # about the run (hook problems, notes, features, binaries) comes from them.
    if ($chosen) {
        $files = Get-RunFiles $chosen $cdalDir $bin64
        foreach ($k in $files.Keys) {
            Write-TextFile (Join-Path $work "run\$($chosen.name)\$k") $files[$k]
            $collected.Add("run\$($chosen.name)\$k")
        }
        $session = $chosen.session
        $hookText = if ($files.Contains("hooks.log")) { $files["hooks.log"] } else { "" }
        $hp = Get-HookProblems $hookText $session
        $notes = @(foreach ($k in $files.Keys) { if ($k -match '^[a-z]+-\d{8}-\d{6}-\d+\.txt$') { Get-NoteSummary $k $files[$k] } })
        $binaries = $null
        if ($files.Contains("binaries.json")) { try { $binaries = $files["binaries.json"] | ConvertFrom-Json -ErrorAction Stop } catch { } }
        # What the run had against what bin64 has now (binaries.json is hashed at the next game start).
        $changed = @()
        # Modules the run named only in outside-hook lines may live anywhere (Windows, Steam's overlay).
        $outsideNamed = @([regex]::Matches($hookText, 'outside CDAL by (.+?); chaining') | ForEach-Object { $_.Groups[1].Value.ToLowerInvariant() })
        if ($binaries) {
            foreach ($b in @($binaries.files | Where-Object { $_ -and $_.sha256 })) {
                $now = @($inventory | Where-Object { -not $_.cdal_backup -and (Split-Path -Leaf $_.file) -eq $b.file })
                if (-not $now.Count -and ((Test-WindowsDll "$($b.file)") -or "$($b.file)".ToLowerInvariant() -in $outsideNamed)) { continue }  # never in bin64
                if (-not $now.Count) { $changed += "$($b.file) is not in bin64 any more" }
                elseif (-not ($now | Where-Object { $_.sha256 -eq $b.sha256 })) { $changed += "$($b.file) has changed (sha256 $($b.sha256.Substring(0, 12)) then, $($now[0].sha256.Substring(0, 12)) now)" }
                elseif ($b.changed_since_run) { $changed += "$($b.file) was replaced after the run started, so its hash may not be the one the run used" }
            }
        }
        $facts.run = [ordered]@{
            name = $chosen.name; started = (Protect-Text $chosen.started); ended = (Protect-Text $chosen.ended); failed = $chosen.failed
            files = @($files.Keys | ForEach-Object { Protect-Text "$_" })
            cdal = Protect-Text "$($session.cdal)"; c_api = Protect-Text "$($session.c_api)"; build = Protect-Text "$($session.build)"; build_matched = [bool]$session.build_matched
            state = Protect-Text "$($session.state)"; hooks = [int]$session.hooks; refused = [int]$session.refused
            modules = @($session.modules | Where-Object { $_ } | ForEach-Object {
                [ordered]@{ file = Protect-Text "$($_.file)"; owners = @($_.owners | ForEach-Object { Protect-Text "$_" }); hooks = [int]$_.hooks; refused = [int]$_.refused } })
            features_off = @($session.features | Where-Object { $_ -and $_.state -ne "on" } | ForEach-Object {
                Protect-Text ("$(if ($_.owner) { "$($_.owner) / " })$(if ($_.feature) { $_.feature } else { 'a require() outside a named feature' }) ($($_.module)): $($_.reason)") })
            hook_problems = $hp
            notes = $notes
            binaries = @(if ($binaries) { $binaries.files | Where-Object { $_ -and -not ("$($_.role)" -eq "module" -and (Test-WindowsDll "$($_.file)")) } | ForEach-Object {
                [ordered]@{ file = Protect-Text "$($_.file)"; role = Protect-Text "$($_.role)"; version = Protect-Text "$($_.version)"; sha256 = Protect-Text "$($_.sha256)"
                            found = ($_.found -ne $false); changed_since_run = [bool]$_.changed_since_run } } })
            binaries_changed = @($changed | ForEach-Object { Protect-Text $_ })
        }
        Info "  run\$($chosen.name): $(@($files.Keys) -join ', ')"

        if ($hp.missing_ids.Count) {
            $problems.Add("Missing IDs: $($hp.missing_ids.Count) time(s) a mod asked for an ID that has no value on this game build, so that part of the mod is off. Newest: $($hp.missing_ids[-1].Trim())")
        }
        if ($hp.refused_hooks.Count) {
            $conflicts = @($hp.refused_hooks | Where-Object { $_.kind -eq "conflict" }).Count
            $problems.Add("Refused hooks: CDAL refused $($hp.refused_hooks.Count) hook(s) or patch(es): $conflicts because another mod already hooks that place, $($hp.refused_hooks.Count - $conflicts) because the place can't be hooked. Newest: $($hp.refused_hooks[-1].line.Trim())")
        }
        if ($hp.outside_hooks.Count -or $hp.outside_modules.Count) {
            $problems.Add("Outside hooks: another mod hooked or patched game code without CDAL$(if ($hp.outside_modules.Count) { " ($($hp.outside_modules -join ', '))" }), and CDAL chained on top of it. That works, but CDAL can't order or check those hooks.")
        }
        foreach ($n in $notes) {
            $sigNote = if ($n.signature) { " Signature: $($n.signature)" } else { "" }
            $problems.Add("CDAL wrote $(if ($n.kind -match '^[aeiou]') { 'an' } else { 'a' }) $($n.kind) note, $($n.file)$(if ($n.what) { " ($($n.what))" }). " +
                $(if ($n.suspects.Count) { "Suspects: " + ($n.suspects -join " | ") } else { "It marks no suspect; see the note in run\$($chosen.name)." }) + $sigNote)
        }
        if ($chosen.failed -and -not $notes.Count) { $problems.Add("The game run $($chosen.name) went wrong ($($chosen.ended)), and CDAL wrote no note for it.") }
        foreach ($c in $changed) { $problems.Add("Since that run, $(Protect-Text $c).") }
    } elseif ($cdal.installed) {
        $hooksPath = Join-Path $cdalDir "hooks.log"
        $initFails = @()
        if (Test-Path -LiteralPath $hooksPath) {
            try {
                $hooksRaw = Read-Shared $hooksPath
                $initFails = @(($hooksRaw -split "`n") | ForEach-Object { $_.TrimEnd() } | Where-Object { $_ -match 'cdal_init failed' })
            } catch { }
        }
        if ($initFails.Count) {
            $cdal.init_failures = @($initFails | Select-Object -Last 5 | ForEach-Object { Protect-Text $_ })
            $problems.Add("CDAL failed to start in the game (no CDAL\session.json). Newest error in CDAL\hooks.log: $(Protect-Text $initFails[-1].Trim())")
        } elseif ($loaders.Count -eq 0) {
            if (-not @($mods | Where-Object { $_.file -like "*.asi" }).Count) {
                $problems.Add("cdal.dll is installed, but there is no CDAL\session.json and no ASI loader (winmm.dll, dinput8.dll, ...) in bin64: CDAL only loads when an ASI loader loads BSX.asi or a CDAL mod.")
            }
        } else {
            $problems.Add("cdal.dll has no recorded game session (no CDAL\session.json). Start the game once with at least one CDAL mod or BSX.asi installed; if you already did, check whether the ASI loader ($($loaders -join ', ')) is loading mods.")
        }
    }

    # ---- 6. Crashes ----------------------------------------------------------------------------
    Step 6 "Looking for recent crashes of the game"
    $crashes = @()
    $crashpadCrashes = @()
    try {
        $allEvents = @(Get-WinEvent -FilterHashtable @{ LogName = "Application"; ProviderName = @("Application Error", "Application Hang", "Windows Error Reporting"); StartTime = (Get-Date).AddDays(-14) } -ErrorAction Stop)
        foreach ($e in ($allEvents | Where-Object { $_.Message -match "(?i)CrimsonDesert\.exe" } | Select-Object -First 15)) {
            $crashes += [ordered]@{ time = $e.TimeCreated.ToString("yyyy-MM-dd HH:mm:ss"); source = $e.ProviderName; id = $e.Id; message = (Protect-Text $e.Message) }
        }
        $binPrefix = $bin64.TrimEnd('\', '/') + '\'
        foreach ($e in ($allEvents | Where-Object {
                $app = if ($_.Id -eq 1000 -and $_.Properties -and $_.Properties.Count -ge 11) { "$($_.Properties[0].Value)" } else { "" }
                $appPath = if ($_.Id -eq 1000 -and $_.Properties -and $_.Properties.Count -ge 11) { "$($_.Properties[10].Value)" } else { "" }
                $mod = if ($_.Id -eq 1000 -and $_.Properties -and $_.Properties.Count -ge 4) { "$($_.Properties[3].Value)" } else { "" }
                $msg = "$($_.Message)"
                if ($app -ine "crashpad_handler.exe" -and $msg -notmatch "(?i)crashpad_handler\.exe") { return $false }
                if ($appPath) { return $appPath.StartsWith($binPrefix, [StringComparison]::OrdinalIgnoreCase) }
                $modName = if ($mod) { $mod } else { [regex]::Match($msg, '(?im)^Faulting module name:\s*([^,\r\n]+)').Groups[1].Value.Trim() }
                return ($msg -match [regex]::Escape($binPrefix)) -or
                       ($modName -and ($modName -like "*.asi" -or ($script:bin64Names -and $script:bin64Names.Contains($modName.ToLowerInvariant()))))
            } | Select-Object -First 10)) {
            $modName = if ($e.Id -eq 1000 -and $e.Properties -and $e.Properties.Count -ge 4) { "$($e.Properties[3].Value)".Trim() }
                       else { [regex]::Match("$($e.Message)", '(?im)^Faulting module name:\s*([^,\r\n]+)').Groups[1].Value.Trim() }
            $cpEntry = [ordered]@{ time = $e.TimeCreated.ToString("yyyy-MM-dd HH:mm:ss"); source = $e.ProviderName; id = $e.Id; message = (Protect-Text $e.Message) }
            if ($modName) { $cpEntry.faulting_module = (Protect-Text $modName) }
            $crashpadCrashes += $cpEntry
        }
    } catch { }
    $facts.crash_events = $crashes
    $facts.crashpad_crash_events = $crashpadCrashes
    if ($crashes.Count) {
        Ok "$($crashes.Count) crash or hang event(s) in the last 14 days, newest $($crashes[0].time)"
        $faults = @($crashes | Where-Object { $_.source -eq "Application Error" } | ForEach-Object { [regex]::Match($_.message, '(?im)^Faulting module name: ([^,\r\n]+)').Groups[1].Value } | Where-Object { $_ })
        if ($faults.Count) { Info "crashed in: $(($faults | Select-Object -Unique) -join ', ')" }
    } else {
        Info "no crash events for $exeName in the last 14 days"
    }
    if ($crashpadCrashes.Count) {
        $cpFaults = @($crashpadCrashes | ForEach-Object { $_.faulting_module } | Where-Object { $_ -and -not (Test-WindowsDll $_) -and $_ -ine "crashpad_handler.exe" } | Select-Object -Unique)
        Info "$($crashpadCrashes.Count) crashpad_handler.exe event(s) in the last 14 days$(if ($cpFaults.Count) { '; faulting module(s): ' + ($cpFaults -join ', ') })"
        if ($cpFaults.Count) {
            $problems.Add("The game's crash reporter (crashpad_handler.exe) crashed in $($cpFaults -join ', ') (last 14 days). That mod likely runs in crashpad_handler.exe because it lacks a CrimsonDesert.exe process check (PF-028); the game itself is unaffected, but game crash reports may be lost.")
        }
    }

    # Only crash dump files (.dmp/.mdmp) of the game itself: Windows' CrashDumps folder and the game's
    # crash reporter database (Pearl Abyss\DumpCache, sentry/crashpad). Never anything under a save folder.
    $pa = Join-Path $env:LOCALAPPDATA "Pearl Abyss"
    $dumps = @()
    $wer = Join-Path $env:LOCALAPPDATA "CrashDumps"
    if (Test-Path -LiteralPath $wer) {
        $dumps += @(Get-ChildItem -LiteralPath $wer -File -ErrorAction SilentlyContinue | Where-Object { $_.Name -like "$exeName.*.dmp" })
    }
    foreach ($d in @((Join-Path $pa "DumpCache"), (Join-Path $pa "dump"))) {
        if (-not (Test-Path -LiteralPath $d)) { continue }
        $dumps += @(Get-ChildItem -LiteralPath $d -Recurse -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Extension -in @(".dmp", ".mdmp") -and $_.FullName -notmatch '(?i)[\\/]save[\\/]' })
    }
    $dumps = @($dumps | Where-Object { $_.LastWriteTime -gt (Get-Date).AddDays(-7) })
    $lastCrash = Join-Path $pa "DumpCache\last_crash"
    if (Test-Path -LiteralPath $lastCrash) {
        # A plain string: Get-Content's result carries PSDrive/PSProvider, which ConvertTo-Json expands to megabytes.
        $facts.crash_reporter_last_crash = [IO.File]::ReadAllText($lastCrash).Trim()
        Info "the game's crash reporter last recorded a crash at $($facts.crash_reporter_last_crash) (UTC)"
    }
    $dumps = @($dumps | Sort-Object LastWriteTime -Descending)
    $facts.crash_dumps_found = @($dumps | ForEach-Object { [ordered]@{ file = (Protect-Text $_.FullName); size = $_.Length; time = $_.LastWriteTime.ToString("yyyy-MM-dd HH:mm") } })
    $facts.crash_dumps_included = @()
    if ($dumps.Count) {
        $total = ($dumps | Measure-Object Length -Sum).Sum
        Ok "$($dumps.Count) crash dump(s) from the last 7 days ($([math]::Round($total / 1MB, 1)) MB)"
        Info "A crash dump shows the developer where the game crashed. It is a snapshot of the"
        Info "game's memory, so it can hold things like your character name or chat text."
        $take = $IncludeDumps -or (-not $NoDumps -and (Ask-YesNo "Add the crash dumps to the report?" $false))
        if ($take) {
            $sum = 0
            foreach ($d in $dumps) {
                if ($sum + $d.Length -gt $maxDumpTotal) { break }
                $dest = Join-Path $work ("crash-dumps\" + $d.LastWriteTime.ToString("yyyyMMdd-HHmmss") + "-" + $d.Name)
                $null = New-Item -ItemType Directory -Force -Path (Split-Path -Parent $dest)
                Copy-Item -LiteralPath $d.FullName -Destination $dest
                $sum += $d.Length
                $collected.Add("crash-dumps\" + (Split-Path -Leaf $dest))
                $facts.crash_dumps_included += $d.Name
            }
            Ok "added $($facts.crash_dumps_included.Count) crash dump(s)"
        } else {
            Info "crash dumps left out"
        }
    } else {
        Info "no crash dumps of the game from the last 7 days"
    }

    # ---- System --------------------------------------------------------------------------------
    $sys = [ordered]@{}
    try {
        $os = Get-CimInstance Win32_OperatingSystem
        $sys.windows = "$($os.Caption) $($os.Version) build $($os.BuildNumber)"
        $sys.ram_gb = [math]::Round($os.TotalVisibleMemorySize / 1MB)
        $sys.cpu = (Get-CimInstance Win32_Processor | Select-Object -First 1).Name.Trim()
        $sys.gpus = @(Get-CimInstance Win32_VideoController | ForEach-Object {
            $date = if ($_.DriverDate) { ", " + $_.DriverDate.ToString("yyyy-MM-dd") } else { "" }
            "$($_.Name) (driver $($_.DriverVersion)$date)" })
    } catch { $sys.error = $_.Exception.Message }
    $sys.powershell = $PSVersionTable.PSVersion.ToString()
    $facts.system = $sys

    # ---- 7. Summary, zip, report form ----------------------------------------------------------
    Step 7 "Writing the summary and packing the zip"
    $description = ""
    if (-not $NoPrompt) {
        Write-Host ""
        Info "In one or two sentences: what went wrong? (or just press Enter and write it on the website)"
        $description = (Read-Host "      ").Trim()
    }

    $gameLine = "exe $exeVersion"
    if ($match) { $gameLine += " (CDAL build $($match.Build))" }
    $gameLine += ", fingerprint $(Hex $fp.Timestamp)/$(Hex $fp.SizeOfImage)"
    if ($facts.game.steam_build_id) { $gameLine += ", Steam build $($facts.game.steam_build_id)" }
    if ($facts.game.steam_beta) { $gameLine += ", Steam beta '$($facts.game.steam_beta)'" }
    $cdalLine = if ($cdal.installed) { "$($cdal.release); data: " + (($dbs | Where-Object HasValues | ForEach-Object { $_.Build }) -join ", ") } else { "not installed" }
    if ($bsx.installed) { $cdalLine += "; BSX $($bsx.asi) $(if ($bsx.file_version) { "$($bsx.file_version) " })($($bsx.sha256.Substring(0, 12)))" }
    $modLines = @($mods | ForEach-Object { "$($_.file)  $($_.sha256.Substring(0, 12))  $($_.modified)" + $(if ($_.version) { "  [$($_.version)]" } else { "" }) })

    $summary.Add("# CDAL report $stamp")
    $summary.Add("")
    if ($description) { $summary.Add("**What happened:** $description"); $summary.Add("") }
    $summary.Add("- **Game:** $gameLine")
    $summary.Add("- **CDAL:** $cdalLine")
    if ($cdal.backups.Count) {
        $summary.Add("- **CDAL backup:** " + (($cdal.backups | ForEach-Object { "CDAL\backup\$($_.release) ($($_.files -join ', '))" }) -join "; ") +
            ", the updater's copy of the release before; not loaded, not counted as mods")
    }
    if ($facts.run) {
        $x = $facts.run
        $line = "$($x.name): $($x.ended), started $($x.started), cdal.dll $($x.cdal) on build $($x.build)" + $(if (-not $x.build_matched) { " (no exact database)" } else { "" })
        $line += ", $($x.hooks) hook(s) from $(@($x.modules | Where-Object { $_.hooks -gt 0 }).Count) module(s), $($x.refused) refused"
        if ($x.notes.Count) { $line += ", notes: " + (($x.notes | ForEach-Object { $_.file }) -join ", ") }
        $summary.Add("- **Game run in this report:** $line")
    }
    $summary.Add("- **Windows:** $($sys.windows), $($sys.ram_gb) GB RAM")
    $summary.Add("- **CPU:** $($sys.cpu)")
    foreach ($g in $sys.gpus) { $summary.Add("- **GPU:** $g") }
    $summary.Add("- **Game running while collecting:** $running")
    $summary.Add("")
    $summary.Add("## Things to look at")
    if ($problems.Count) { foreach ($p in $problems) { $summary.Add("- $p") } } else { $summary.Add("- Nothing obvious.") }
    $summary.Add("")
    if ($facts.run) {
        $x = $facts.run
        $summary.Add("## Hook problems in game run $($x.name)")
        $kinds = @(
            @{ title = "Missing IDs (no value on this game build)"; items = @($x.hook_problems.missing_ids) },
            @{ title = "Refused hooks (a conflict with another mod, or a place that can't be hooked)"; items = @($x.hook_problems.refused_hooks | ForEach-Object { "[$($_.kind)] $($_.line)" }) },
            @{ title = "Outside hooks (another mod hooked without CDAL)"; items = @(@($x.hook_problems.outside_modules | ForEach-Object { "module: $_" }) + @($x.hook_problems.outside_hooks)) })
        foreach ($kind in $kinds) {
            $summary.Add("- **$($kind.title):** $(if ($kind.items.Count) { $kind.items.Count } else { 'none' })")
            foreach ($i in @($kind.items | Select-Object -Last 10)) { $summary.Add("  - $($i.Trim())") }
        }
        if ($x.features_off.Count) {
            $summary.Add("- **Features that were off:**")
            foreach ($f in $x.features_off) { $summary.Add("  - $f") }
        }
        if ($x.binaries.Count) {
            $summary.Add("- **Code the run had** (binaries.json, hashed at the next game start):")
            foreach ($b in $x.binaries) {
                $parts = if (-not $b.found) { @("not found") } else {
                    @($(if ($b.version) { $b.version }), $(if ($b.sha256.Length -ge 12) { "sha256 " + $b.sha256.Substring(0, 12) }), $(if ($b.changed_since_run) { "replaced after the run started" })) | Where-Object { $_ } }
                $summary.Add("  - $($b.file) ($($b.role)): $($parts -join ', ')")
            }
        }
        $summary.Add("")
    }
    if ($runs.Count) {
        $summary.Add("## Game runs CDAL kept (newest first, ! went wrong)")
        foreach ($r in $runs) {
            $mark = if ($r.failed) { "! " } else { "" }
            $summary.Add("- $mark$($r.name): $($r.ended), started $($r.started)$(if ($chosen -and $r.name -eq $chosen.name) { '  <- this report' })")
        }
        $summary.Add("")
    }
    $summary.Add("## Mods in bin64 (file, sha256, modified, version)")
    $summary.Add('```')
    foreach ($l in $modLines) { $summary.Add($l) }
    $summary.Add('```')
    $summary.Add("")
    $summary.Add("## Crashes (last 14 days)")
    if ($facts.crash_reporter_last_crash) { $summary.Add("- The game's crash reporter last recorded a crash at $($facts.crash_reporter_last_crash) (UTC).") }
    if ($crashes.Count) { foreach ($c in $crashes) { $summary.Add("- $($c.time) $($c.source): " + (($c.message -split "`n")[0..2] -join " ").Trim()) } } else { $summary.Add("- none") }
    if ($crashpadCrashes.Count) {
        $summary.Add("- Crash reporter (crashpad_handler.exe) events:")
        foreach ($c in $crashpadCrashes) { $summary.Add("  - $($c.time) $($c.source): " + (($c.message -split "`n")[0..2] -join " ").Trim()) }
    }
    $summary.Add("")
    $summary.Add("## In this zip")
    $summary.Add("- summary.md (this file), diagnostics.json (everything above in detail), bin64-files.csv")
    foreach ($c in $collected) { $summary.Add("- $c") }
    $summary.Add("")
    $summary.Add("User names, the PC name, Steam ids and e-mail addresses were replaced with placeholders such as <user>. Crash dumps can't be cleaned that way.")
    $summaryText = $summary -join "`r`n"

    Write-TextFile (Join-Path $work "summary.md") $summaryText
    Write-TextFile (Join-Path $work "diagnostics.json") ($facts | ConvertTo-Json -Depth 6)
    Write-TextFile (Join-Path $work "bin64-files.csv") (($inventory | ForEach-Object { [pscustomobject]$_ } | ConvertTo-Csv -NoTypeInformation) -join "`r`n")

    $zip = Join-Path $OutDir "CDAL-report-$stamp.zip"
    if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
    Compress-Archive -Path (Join-Path $work "*") -DestinationPath $zip
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
    $zipMb = [math]::Round((Get-Item -LiteralPath $zip).Length / 1MB, 1)
    Ok "saved $zipMb MB"

    # Prefilled Bug report form. GitHub fills form fields from query parameters named after their ids.
    $modsField = ($modLines -join "`n")
    if ($loaders.Count -eq 0) { $modsField += "`n(no ASI loader found)" }
    if ($modsField.Length -gt 2500) { $modsField = $modsField.Substring(0, 2500) + "`n... (full list in the zip)" }
    $what = if ($description) { $description } else { "" }
    $logsField = "Report zip: CDAL-report-$stamp.zip (drag it into this box)`n`nThings to look at:`n" + (($problems | ForEach-Object { "- $_" }) -join "`n")
    if (-not $problems.Count) { $logsField += "- nothing obvious" }
    if ($logsField.Length -gt 4000) { $logsField = $logsField.Substring(0, 4000) + "`n... (all of it in summary.md in the zip)" }
    $query = @(
        "template=beta-report.yml",
        "title=" + [Uri]::EscapeDataString("[bug] " + $(if ($description) { $description.Substring(0, [math]::Min(60, $description.Length)) } else { "Report $stamp" })),
        "game=" + [Uri]::EscapeDataString((Protect-Text $gameLine)),
        "cdal=" + [Uri]::EscapeDataString((Protect-Text $cdalLine)),
        "mods=" + [Uri]::EscapeDataString((Protect-Text $modsField)),
        "what=" + [Uri]::EscapeDataString((Protect-Text $what)),
        "logs=" + [Uri]::EscapeDataString((Protect-Text $logsField))
    ) -join "&"
    $url = "$repoUrl/issues/new?$query"
    # Not with -NoPrompt: a script or CI job on someone's own PC must not overwrite their clipboard.
    $clipped = $false
    if (-not $NoPrompt) { try { Set-Clipboard -Value (Protect-Text $summaryText); $clipped = $true } catch { } }

    Write-Host ""
    Write-Host "  Done. Your report is ready:" -ForegroundColor Green
    Write-Host "    $zip" -ForegroundColor White
    Write-Host ""
    Write-Host "  What to do now:"
    if ($NoBrowser) {
        Write-Host "    1. Go to $repoUrl/issues/new/choose and pick 'Bug report'."
    } else {
        Write-Host "    1. Your browser opens the 'Bug report' form with the versions and mods filled in."
        Write-Host "       (If it doesn't, go to $repoUrl/issues/new/choose and pick 'Bug report'.)"
    }
    Write-Host "    2. Drag the zip (shown above) into the 'Logs' box of the form."
    Write-Host "    3. Fill in 'What happened' if it is empty, and press 'Create'."
    if ($clipped) { Write-Host "    Reporting on Discord instead? A summary is on your clipboard: paste it with Ctrl+V and attach the zip." }
    if ($problems.Count) {
        Write-Host ""
        Write-Host "  Things the tool noticed:" -ForegroundColor Yellow
        foreach ($p in $problems) { Write-Host "    - $p" -ForegroundColor Yellow }
    }

    if (-not $NoBrowser) {
        try { Start-Process explorer.exe -ArgumentList "/select,`"$zip`"" } catch { }
        if ($NoPrompt -or (Ask-YesNo "Open the report form in your browser now?" $true)) {
            try { Start-Process $url } catch { Note "couldn't open the browser: go to $repoUrl/issues/new/choose" }
        }
    }
    Pause-End
    exit 0
} catch {
    Write-Host ""
    Write-Host "  The report tool stopped: $(Protect-Text $_.Exception.Message)" -ForegroundColor Red
    Write-Host "  Please send a screenshot of this window to the CDAL maintainer." -ForegroundColor Red
    if ($_.InvocationInfo) { Write-Host "  (line $($_.InvocationInfo.ScriptLineNumber))" -ForegroundColor DarkGray }
    Pause-End
    exit 3
}
