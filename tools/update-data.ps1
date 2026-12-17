<#
.SYNOPSIS
    Installs CDAL's newest data for the installed game version, after a game patch.

.DESCRIPTION
    Players run it by double-clicking "Update CDAL.cmd" in bin64\CDAL. It:
    1. finds the game (next to this script, or through Steam) and reads CrimsonDesert.exe's version;
    2. asks GitHub for CDAL's data release for that version (data-<version>), or the newest one if
       the version is unlisted. A version on the Hub waits for its own verified release. The data
       covers the newest game version and the two before it, and
       the databases of older versions are removed from bin64\CDAL (except the running game's own);
    3. stops if that data is already installed;
    4. downloads CDAL-data-<version>.zip, checks its SHA-256 against the one GitHub lists for it,
       checks that it holds only CDAL's data files, and copies them into bin64\CDAL;
    5. says whether a newer CDAL release (cdal.dll) is out, and asks whether to install it. Only on Y
       does it install that release's CDAL-<version>.zip, and CDAL-BSX-<version>.zip as well when BSX is
       installed, both checked against their SHA-256 on GitHub. The old files go to bin64\CDAL\backup\<version>.
       It keeps your bsx.ini and the newer CDAL data. The automatic update (-Quiet) never installs
       program files: it only shows a notification. It goes by the version of cdal.dll itself; with no
       cdal.dll in bin64 it offers to install the newest release from nothing (-AddBsx adds BSX too);
    6. when CDAL is already the newest release, checks BSX against that release's CDAL-BSX-<version>.zip and
       offers to update it, or to install it with -AddBsx. A BSX.asi newer than the release is left alone.

    -UninstallCdal removes CDAL and BSX: only files CDAL, BSX and this tool put there, by name. It always leaves
    the ASI loader, other mods, their BSX plugins, site packs (CDAL\packs), mod backups (CDAL\backup\mods) and
    per-save data (BSX\cosave). Your BSX scripts and settings stay too, unless you add -DeleteUserFiles.
    -UninstallBsx removes only BSX, in the same way: CDAL, its data and automatic updates stay.

    The public Hub lists delivery for each shipped build. New releases use both the ZIP and
    catalog SHA-256 values to identify a verified upload. A delayed or unreadable status
    leaves the data alone until the next check. CDAL and BSX themselves can still be installed.

    "Keep CDAL updated.cmd" (-Install) turns on automatic updates: a task for this Windows user (no
    administrator rights) runs this script with -Quiet every two hours while you're signed in. It shows
    a Windows notification only when it installed new data, or once per game version when CDAL has no
    data for it yet. It never runs an update while the game is running. -Uninstall turns it off.

    Only bin64\CDAL is changed, unless you answer Y to a new CDAL release. It sends nothing but the
    requests for releases, the public delivery status and the zips.
    An optional GitHub CLI sign-in (gh auth login) or -Token is used if present to avoid anonymous GitHub API rate limits.

.EXAMPLE
    .\update-data.ps1                    # the usual case
.EXAMPLE
    .\update-data.ps1 -Check             # only say whether an update is waiting (exit 3 if one is)
.EXAMPLE
    .\update-data.ps1 -Yes               # also install a newer CDAL release without asking
.EXAMPLE
    .\update-data.ps1 -Yes -AddBsx       # install CDAL and BSX from the newest release when they aren't installed
.EXAMPLE
    .\update-data.ps1 -Install           # turn on automatic updates (-Uninstall turns them off)
.EXAMPLE
    .\update-data.ps1 -UninstallCdal     # remove CDAL and BSX, after a question (-Yes skips it)
    .\update-data.ps1 -UninstallBsx      # remove only BSX and keep CDAL
.EXAMPLE
    .\update-data.ps1 -GameDir "D:\Steam\steamapps\common\Crimson Desert"
#>
param(
    [string]$GameDir,                # folder that holds bin64\CrimsonDesert.exe; default: found automatically
    [string]$Repo = "cdal-dev/CDAL", # where the releases are
    [string]$Token,                  # a GitHub token; default: GH_TOKEN, GITHUB_TOKEN, or `gh auth token`
    [switch]$Check,                  # only say whether an update is waiting: exit 3 if one is, 0 if not
    [switch]$Force,                  # install even if this data is already installed
    [switch]$NoPause,                # don't wait for Enter at the end (scripts, CI)
    [switch]$Quiet,                  # the automatic update: no window text, a log and Windows notifications instead
    [switch]$Install,                # turn on automatic updates (a task for this Windows user)
    [switch]$Uninstall,              # turn automatic updates off
    [switch]$Toggle,                 # "Keep CDAL updated.cmd": turn them on, or offer to turn them off when on
    [switch]$Yes,                    # install a newer CDAL release (or CDAL itself when it isn't installed) without asking
    [switch]$AddBsx,                 # also install BSX when it isn't installed (with -Yes: without asking)
    [switch]$UninstallCdal,          # remove CDAL and BSX; scripts, settings, other mods and the ASI loader stay
    [switch]$UninstallBsx,           # remove only BSX; CDAL, its data and automatic updates stay too
    [switch]$DeleteUserFiles,        # with either: also delete BSX\scripts and the BSX settings (-UninstallCdal: CDAL's too)
    [switch]$Progress                # also print "CDAL-PROGRESS {json}" lines for a program that runs this tool
)
$ErrorActionPreference = "Stop"
$appId = 3321460
$exeName = "CrimsonDesert.exe"
# The files a data zip may hold, all under CDAL/: databases, the Lua ID table, licence texts.
$allowed = @(".cdal", ".lua", ".md", ".txt", "")

$taskName = "CDAL data update"
if ($Quiet) { $NoPause = $true }
# The automatic update keeps its log and the notifications it already showed next to this script (bin64\CDAL).
$script:logFile = $null
$noticeFile = Join-Path $PSScriptRoot "auto-update.json"
if ($Quiet) {
    $script:logFile = Join-Path $PSScriptRoot "auto-update.log"
    # Keep the log small: start over past 256 KB.
    if ((Test-Path -LiteralPath $script:logFile) -and (Get-Item -LiteralPath $script:logFile).Length -gt 256KB) {
        Remove-Item -LiteralPath $script:logFile -Force -ErrorAction SilentlyContinue
    }
}
function Say([string]$msg, [string]$color = "Gray") {
    if (-not $Quiet) { Write-Host $msg -ForegroundColor $color; return }
    if ($script:logFile -and $msg) {
        try { Add-Content -LiteralPath $script:logFile -Encoding UTF8 -Value "$((Get-Date).ToString('yyyy-MM-dd HH:mm:ss'))  $msg" } catch { }
    }
}
# One line of JSON per step, for a program that runs this tool (CDAL Studio). The format is in MAINTAINING.md
# ("Progress lines of the updater"). ASCII only, so the console's code page can't change a path.
$script:changed = @()
$script:have = $null
$script:newest = $null
$script:kept = @()
$script:pending = ""      # the delivery state of data that isn't out yet
$script:bsxSkipped = ""   # why BSX was left as it is: "needs-yes" or "cancelled"
function Send-Progress($data) {
    if (-not $Progress) { return }
    $json = ConvertTo-Json -InputObject $data -Compress -Depth 4
    $json = [regex]::Replace($json, '[^\x20-\x7e]', { param($m) '\u{0:x4}' -f [int][char]$m.Value })
    [Console]::Out.WriteLine("CDAL-PROGRESS $json")
}
function Send-Step([string]$step, [string]$detail = "") {
    Send-Progress ([ordered]@{ v = 1; event = "step"; step = $step; detail = $detail })
}
function Send-Result([int]$code, [string]$status, [string]$reason = "", [string]$message = "") {
    Send-Progress ([ordered]@{ v = 1; event = "result"; code = $code; status = $status; reason = $reason; message = $message
                               changed = @($script:changed); installed = $script:have; newest = $script:newest; kept = @($script:kept); data_pending = $script:pending })
}
function Wait-Close { if (-not $NoPause) { Say ""; [void](Read-Host "Press Enter to close") } }
function Stop-Tool([string]$msg, [string]$reason = "stopped") {
    Say ""; Say $msg Yellow
    Send-Result 3 "stopped" $reason $msg
    # The automatic update can't ask anyone, so it says it once with a notification (for example: GitHub API rate limit or no internet).
    Show-Once "stop:$msg" "CDAL couldn't update by itself" $msg
    Wait-Close; exit 3
}

# A Windows notification (the automatic update only). Best effort: without one, the log still has it.
function Show-Notice([string]$title, [string]$text) {
    if (-not $Quiet) { return }
    Say "Notification: $title. $text"
    if ($env:CDAL_NO_NOTIFICATIONS) { return }  # the CI test runs on a maintainer PC
    try {
        $null = [Windows.UI.Notifications.ToastNotificationManager, Windows.UI.Notifications, ContentType = WindowsRuntime]
        $xml = [Windows.UI.Notifications.ToastNotificationManager]::GetTemplateContent([Windows.UI.Notifications.ToastTemplateType]::ToastText02)
        $t = $xml.GetElementsByTagName("text")
        [void]$t.Item(0).AppendChild($xml.CreateTextNode($title))
        [void]$t.Item(1).AppendChild($xml.CreateTextNode($text))
        $app = "{1AC14E77-02E7-4E5D-B744-2EB1AE5198B7}\WindowsPowerShell\v1.0\powershell.exe"
        [Windows.UI.Notifications.ToastNotificationManager]::CreateToastNotifier($app).Show([Windows.UI.Notifications.ToastNotification]::new($xml))
    } catch { Say "  (Windows didn't show the notification: $($_.Exception.Message))" }
}

# A notification the automatic update shows only once for each key, not every two hours.
function Show-Once([string]$key, [string]$title, [string]$text) {
    if (-not $Quiet) { return }
    $seen = @()
    if (Test-Path -LiteralPath $noticeFile) { try { $seen = @((Get-Content -LiteralPath $noticeFile -Raw | ConvertFrom-Json).shown) } catch { } }
    if ($seen -contains $key) { Say "Already shown: $title"; return }
    Show-Notice $title $text
    $seen = @(@($seen) + $key | Select-Object -Last 30)
    try { @{ shown = $seen } | ConvertTo-Json | Set-Content -LiteralPath $noticeFile -Encoding UTF8 } catch { }
}

function Test-AutoUpdate {
    $ErrorActionPreference = "Continue"
    & schtasks.exe /Query /TN $taskName 2>$null | Out-Null
    return $LASTEXITCODE -eq 0
}

# Read one public file without a token or a game version in the URL. No private PR data.
function ConvertFrom-DeliveryJson([string]$text) {
    # Windows PowerShell 5.1 emits a JSON array as one object. Return its individual rows.
    $rows = $text | ConvertFrom-Json
    foreach ($row in $rows) {
        if ($row.build -is [string]) { $row }
    }
}

function Get-DeliveryStatus {
    if ($Repo -ne 'cdal-dev/CDAL') { return }
    try {
        $request = [Net.HttpWebRequest]::Create("https://cdal-dev.github.io/status/delivery.json")
        $request.UserAgent = "CDAL-update-data"
        $request.Timeout = 10000
        $request.ReadWriteTimeout = 10000
        $response = $request.GetResponse()
        try {
            $text = (New-Object IO.StreamReader($response.GetResponseStream())).ReadToEnd()
            return ConvertFrom-DeliveryJson $text
        } finally { $response.Close() }
    } catch { return }
}

function Get-PatchState([string]$b, $records, $release) {
    $rows = @($records | Where-Object { $_.build -eq $b })
    if ($rows.Count -ne 1) { return "unknown" }
    $row = $rows[0]
    if ($row.state -in @("checking", "publishing", "failed")) { return $row.state }
    if ($row.state -ne "available" -or $row.revision -isnot [string] -or
        $row.zip_sha256 -isnot [string] -or $row.catalog_sha256 -isnot [string] -or
        $row.revision -notmatch '^[0-9a-f]{40}$' -or
        $row.zip_sha256 -notmatch '^[0-9a-f]{64}$' -or $row.catalog_sha256 -notmatch '^[0-9a-f]{64}$' -or
        $release.tag_name -ne "data-$b") { return "unknown" }
    $zip = @($release.assets | Where-Object { $_.name -eq "CDAL-data-$b.zip" })
    $catalog = @($release.assets | Where-Object { $_.name -eq "ids.json.gz" })
    if ($zip.Count -ne 1 -or $catalog.Count -ne 1 -or
        $zip[0].digest -ne "sha256:$($row.zip_sha256)" -or
        $catalog[0].digest -ne "sha256:$($row.catalog_sha256)") { return "unknown" }
    return "available"
}

# Says that the data for $target isn't out yet. A check or the automatic update ends here. Otherwise only the data is
# skipped: cdal.dll and BSX come from their own release, so a new player can install them on patch day too.
function Skip-PendingData([string]$target, [string]$delivery) {
    $message = switch ($delivery) {
        "checking" { "CDAL data is being checked for game version $target." }
        "failed" { "CDAL download verification failed for game version $target." }
        "publishing" { "CDAL data is being published for game version $target." }
        default { "CDAL download status unknown for game version $target." }
    }
    $script:pending = $delivery
    $script:pendingText = $message
    Say "$message The data was left as it is. Try again later." Yellow
    Show-Once "build:${target}:$delivery" "CDAL: game version $target" "$message Try again later."
    if (-not $Quiet -and -not $Check) { return }
    Send-Result 0 "waiting" "data-$delivery" $message
    Wait-Close
    exit 0
}

function Test-GameDir([string]$d) { $d -and (Test-Path -LiteralPath (Join-Path $d "bin64\$exeName")) }

function Find-Game {
    if ($GameDir) {
        foreach ($d in @($GameDir, (Split-Path -Parent $GameDir))) { if (Test-GameDir $d) { return $d } }
        throw "There is no bin64\$exeName in '$GameDir'."
    }
    # Next to this script: bin64\CDAL\ (installed with CDAL), bin64\, or the game folder.
    $here = $PSScriptRoot
    foreach ($d in @((Split-Path -Parent (Split-Path -Parent $here)), (Split-Path -Parent $here), $here)) {
        if (Test-GameDir $d) { return $d }
    }
    $steam = (Get-ItemProperty "HKCU:\Software\Valve\Steam" -ErrorAction SilentlyContinue).SteamPath
    if ($steam) {
        $libs = @($steam)
        $vdf = Join-Path $steam "steamapps\libraryfolders.vdf"
        if (Test-Path -LiteralPath $vdf) {
            foreach ($m in [regex]::Matches((Get-Content -LiteralPath $vdf -Raw), '"path"\s+"([^"]+)"')) { $libs += $m.Groups[1].Value.Replace("\\", "\") }
        }
        foreach ($lib in $libs) {
            $acf = Join-Path $lib "steamapps\appmanifest_$appId.acf"
            if (-not (Test-Path -LiteralPath $acf)) { continue }
            $m = [regex]::Match((Get-Content -LiteralPath $acf -Raw), '"installdir"\s+"([^"]+)"')
            if ($m.Success -and (Test-GameDir (Join-Path $lib "steamapps\common\$($m.Groups[1].Value)"))) {
                return Join-Path $lib "steamapps\common\$($m.Groups[1].Value)"
            }
        }
    }
    throw "Couldn't find Crimson Desert. Run again with -GameDir `"<the folder that has bin64 inside>`"."
}

function Get-Token {
    if ($Token) { return $Token }
    foreach ($v in @($env:GH_TOKEN, $env:GITHUB_TOKEN)) { if ($v) { return $v } }
    if (Get-Command gh -ErrorAction SilentlyContinue) {
        $ErrorActionPreference = "Continue"
        $t = & gh auth token 2>$null
        if ($LASTEXITCODE -eq 0 -and $t) { return "$t".Trim() }
    }
    return $null
}

function New-Request([string]$url, [string]$accept) {
    $r = [Net.HttpWebRequest]::Create($url)
    $r.UserAgent = "CDAL-update-data"
    $r.Accept = $accept
    $r.AllowAutoRedirect = $false
    if ($script:auth) { $r.Headers["Authorization"] = "Bearer $script:auth" }
    return $r
}

function Get-Api([string]$path) {
    # GET https://api.github.com/<path> as parsed JSON; $null for 401/403/404 (no access, or no such thing).
    try {
        $resp = (New-Request "https://api.github.com/$path" "application/vnd.github+json").GetResponse()
    } catch [Net.WebException] {
        if ($_.Exception.Response -and [int]$_.Exception.Response.StatusCode -in @(401, 403, 404)) { return $null }
        throw "GitHub didn't answer ($($_.Exception.Message)). Check the internet connection and try again."
    }
    try { $text = (New-Object IO.StreamReader($resp.GetResponseStream())).ReadToEnd() } finally { $resp.Close() }
    return $text | ConvertFrom-Json
}

function Save-Asset([string]$url, [string]$out) {
    # A release asset through the API (which also works for private repositories): GitHub answers
    # with a redirect to the file's storage, which must be fetched without the token.
    $resp = (New-Request $url "application/octet-stream").GetResponse()
    $code = [int]$resp.StatusCode
    $loc = $resp.Headers["Location"]
    if ($code -ge 300 -and $code -lt 400 -and $loc) {
        $resp.Close()
        $r = [Net.HttpWebRequest]::Create($loc)
        $r.UserAgent = "CDAL-update-data"
        $resp = $r.GetResponse()
    }
    try {
        $f = [IO.File]::Create($out)
        try { $resp.GetResponseStream().CopyTo($f) } finally { $f.Close() }
    } finally { $resp.Close() }
}

# Only a game started from this folder holds its files open. One whose path Windows won't show counts too, to be safe.
function Test-GameRunning {
    $exePath = (Get-Item -LiteralPath (Join-Path $bin $exeName)).FullName
    return [bool](Get-Process -Name "CrimsonDesert" -ErrorAction SilentlyContinue | Where-Object { -not $_.Path -or $_.Path -ieq $exePath })
}

# The process that started this one: its name and ID, or $null.
function Get-ParentProcess {
    $id = (Get-CimInstance Win32_Process -Filter "ProcessId=$PID" -ErrorAction SilentlyContinue).ParentProcessId
    if ($id) { return Get-CimInstance Win32_Process -Filter "ProcessId=$id" -ErrorAction SilentlyContinue }
}

function Test-Link([string]$path) {
    return [bool]((Get-Item -LiteralPath $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)
}

# Stops when $rel or a folder above it, up to bin64, is a link: it could lead outside the game folder.
function Assert-NoLink([string]$rel) {
    $path = $bin
    foreach ($part in $rel.Split("\")) {
        $path = Join-Path $path $part
        if ((Test-Path -LiteralPath $path) -and (Test-Link $path)) {
            Stop-Tool "$path is a link to another folder. Nothing was removed; remove the link yourself, then run this again." "linked-folder"
        }
    }
}

# Every file below bin64\$rel. Get-ChildItem -Recurse in Windows PowerShell 5.1 follows links, so this looks at each
# folder before it goes in. The folders it went through are added to $script:ownFolders.
function Get-FilesBelow([string]$rel) {
    Assert-NoLink $rel
    $script:ownFolders += $rel
    foreach ($child in @(Get-ChildItem -LiteralPath (Join-Path $bin $rel) -Force)) {
        if ($child.PSIsContainer) { Get-FilesBelow "$rel\$($child.Name)" } else { "$rel\$($child.Name)" }
    }
}

# The files CDAL, BSX and this tool write, relative to bin64. Anything else in these folders belongs to the player
# or to another mod, so it is never removed, and folders that hold only such files are never looked into.
# With $bsxOnly, only what belongs to BSX.
function Get-InstalledFiles([bool]$userFiles, [bool]$bsxOnly) {
    $cdalFiles = @('cdal-*.cdal', 'ids.lua', 'release.txt', 'LICENSE', 'LICENSE-MIT-LEGACY.txt', 'THIRD_PARTY_NOTICES.md',
                   'Update CDAL.cmd', 'Keep CDAL updated.cmd', 'Collect report.cmd', '*.cmd.new', 'update-data.ps1', 'cdal-diagnostics.ps1',
                   'data-release.json', 'bsx-release.json', 'auto-update.json', 'auto-update.log', 'hooks.log', 'hooks.old.log',
                   'session.json', 'session-prev.json', 'crash-*.txt', 'hang-*.txt', 'exit-*.txt')
    $bsxFiles = @('Approve BSX scripts.cmd', 'Approve BSX scripts.cmd.new', 'bsx-approve.ps1', 'LICENSE', 'THIRD_PARTY_NOTICES.md',
                  'bsx.log', 'bsx.old.log', 'cdal-report.json', 'loading-plugin.txt')
    $pluginFiles = @('BSX.Lua.dll', 'BSX.Overlay.dll')
    $whole = @('CDAL\runs', 'CDAL\cache')
    if ($userFiles) {
        $cdalFiles += 'crash-notes.off', 'hang-notes.off', 'frame-signal.off'
        $bsxFiles += 'bsx.ini', 'lua_overrides.ini'
        $pluginFiles += 'BSX.Lua.dll.ini', 'BSX.Overlay.dll.ini', 'BSX.Overlay.hud.ini'
        $whole += 'BSX\scripts', 'BSX\scripts_disabled'   # CDAL Studio moves a script there to switch it off
    }
    $named = [ordered]@{
        'CDAL' = $cdalFiles
        'BSX' = $bsxFiles
        'BSX\licenses' = @('fidelityfx-LICENSE.txt', 'imgui-LICENSE.txt', 'reshade-LICENSE.md')
        'BSX\plugins' = $pluginFiles
    }
    $script:ownFolders = @()
    $top = @('cdal.dll', 'BSX.asi')
    if ($bsxOnly) {
        $top = @('BSX.asi', 'CDAL\bsx-release.json')
        $named.Remove('CDAL')
        $whole = @($whole | Where-Object { $_ -like 'BSX\*' })
    }
    $found = @($top | Where-Object { Test-Path -LiteralPath (Join-Path $bin $_) })
    foreach ($rel in $named.Keys) {
        if (-not (Test-Path -LiteralPath (Join-Path $bin $rel))) { continue }
        Assert-NoLink $rel
        $script:ownFolders += $rel
        foreach ($f in @(Get-ChildItem -LiteralPath (Join-Path $bin $rel) -File -Force)) {
            $name = $f.Name
            if (@($named[$rel] | Where-Object { $name -like $_ }).Count) { $found += "$rel\$name" }
        }
    }
    # This tool's own copies of older releases. CDAL\backup\mods holds mods CDAL Studio replaced, and stays.
    if (-not $bsxOnly -and (Test-Path -LiteralPath (Join-Path $bin 'CDAL\backup'))) {
        Assert-NoLink 'CDAL\backup'
        $script:ownFolders += 'CDAL\backup'
        foreach ($d in @(Get-ChildItem -LiteralPath (Join-Path $bin 'CDAL\backup') -Directory -Force)) {
            if ($d.Name -match '^(none|v\d+\.\d+\.\d+(-bsx)?)$') { $whole += "CDAL\backup\$($d.Name)" }
        }
    }
    foreach ($rel in $whole) { if (Test-Path -LiteralPath (Join-Path $bin $rel)) { $found += @(Get-FilesBelow $rel) } }
    # The release's readme in the scripts folder. A player's linked scripts folder is left alone.
    $scripts = Join-Path $bin 'BSX\scripts'
    if (-not $userFiles -and (Test-Path -LiteralPath $scripts) -and -not (Test-Link $scripts)) {
        $script:ownFolders += 'BSX\scripts'
        if (Test-Path -LiteralPath (Join-Path $scripts 'README.txt')) { $found += 'BSX\scripts\README.txt' }
    }
    return @($found | Sort-Object)
}

# Removes the folders Get-InstalledFiles went through, and the ones CDAL and BSX make for others, when they are empty.
function Remove-EmptyFolders {
    foreach ($rel in @($script:ownFolders + @('CDAL\packs', 'BSX\cosave') | Select-Object -Unique | Sort-Object { $_.Length } -Descending)) {
        $dir = Join-Path $bin $rel
        if (-not (Test-Path -LiteralPath $dir) -or (Test-Link $dir)) { continue }
        if (-not @(Get-ChildItem -LiteralPath $dir -Force).Count) { Remove-Item -LiteralPath $dir -Force -ErrorAction SilentlyContinue }
    }
}

# The automatic update's task, only when it runs this game folder's updater. Another game folder's task stays.
function Remove-OwnTask {
    if (-not (Test-AutoUpdate)) { return }
    $ErrorActionPreference = "Continue"
    $xml = [Net.WebUtility]::HtmlDecode((& schtasks.exe /Query /TN $taskName /XML 2>$null | Out-String))
    # The whole path: in quotes, or without them, as older versions of this tool wrote a path that has no space.
    $dir = (Get-Item -LiteralPath $game).FullName.TrimEnd('\')
    $own = @("$dir\bin64\CDAL\update-data.ps1", $dir) | Where-Object {
        $path = [regex]::Escape($_)
        $xml -match "`"$path\\?`"" -or $xml -match "(?<!`")$path\\?(\s|<)"
    }
    if ($own) { & schtasks.exe /Delete /TN $taskName /F 2>$null | Out-Null }
    if (-not (Test-AutoUpdate)) { Say "Automatic updates are off." }
    elseif ($own) { Say "Windows didn't remove the task '$taskName'. Remove it in Task Scheduler (Task Scheduler Library)." Yellow }
    else { Say "The task '$taskName' doesn't name this game folder, so it was left alone." }
}

function Uninstall-Release {
    $files = @(Get-InstalledFiles ([bool]$DeleteUserFiles) ([bool]$UninstallBsx))
    if (-not $files) {
        Say "$(if ($UninstallBsx) { "BSX isn't" } else { "CDAL and BSX aren't" }) installed in $bin. Nothing to remove." Green
        if (-not $UninstallBsx) { Remove-OwnTask }
        return
    }
    if (Test-GameRunning) { Stop-Tool "Close the game first, then run this again." "game-running" }
    $what = if ($UninstallBsx) { 'BSX' } elseif ($files -contains 'BSX.asi') { 'CDAL and BSX' } else { 'CDAL' }
    Say "This removes $what from $bin ($($files.Count) files)." White
    if ($UninstallBsx) { Say "BSX plugins and Lua scripts stop loading. CDAL and the mods that need only CDAL keep working." }
    Say "Mods that need $(if ($what -eq 'CDAL and BSX') { 'them' } else { $what }) stop loading. Your ASI loader, other mods and per-save data stay."
    if ($DeleteUserFiles) { Say "It also deletes your BSX scripts and settings." Yellow }
    else { Say "Your BSX scripts and settings stay too." }
    if (-not $Yes) {
        if ($NoPause) { Stop-Tool "Add -Yes to uninstall without a question. Nothing was removed." "needs-yes" }
        Say ""
        if ((Read-Host "Uninstall now? Type Y and press Enter (anything else cancels)") -notmatch '^\s*y') {
            Say "Cancelled. Nothing was removed."
            $script:cancelled = $true
            return
        }
    }
    Send-Step "remove"
    # cmd.exe reads a running batch file as it goes, so the .cmd that started this is removed after its window closes.
    $parent = Get-ParentProcess
    $late = @()
    if ($parent -and $parent.Name -ieq "cmd.exe") { $late = @($files | Where-Object { $_ -like 'CDAL\*.cmd' }) }
    # Move everything aside first: when one file can't be moved, the others go back and nothing is half removed.
    $aside = Join-Path $bin ("CDAL-removed-" + [guid]::NewGuid().ToString("N"))
    $moved = @()
    # The folder can't be removed while it is this process's current folder.
    Set-Location -LiteralPath $bin
    [Environment]::CurrentDirectory = $bin
    try {
        New-Item -ItemType Directory $aside | Out-Null
        foreach ($rel in @($files | Where-Object { $late -notcontains $_ })) {
            $to = Join-Path $aside $rel
            New-Item -ItemType Directory -Force (Split-Path -Parent $to) | Out-Null
            [IO.File]::Move((Join-Path $bin $rel), $to)
            $moved += $rel
        }
    } catch {
        $why = $_.Exception.GetBaseException().Message
        $lost = @()
        foreach ($rel in $moved) {
            try { [IO.File]::Move((Join-Path $aside $rel), (Join-Path $bin $rel)) } catch { $lost += $rel }
        }
        if ($lost) { Stop-Tool "Couldn't remove everything ($why), and $($lost.Count) files couldn't be put back. They are in $aside." "remove-failed" }
        Remove-Item -LiteralPath $aside -Recurse -Force -ErrorAction SilentlyContinue
        Stop-Tool "Couldn't remove a file ($why). Everything was put back; close the game and any program using bin64, then run this again." "remove-failed"
    }
    Remove-Item -LiteralPath $aside -Recurse -Force -ErrorAction SilentlyContinue
    if (Test-Path -LiteralPath $aside) { Say "Windows kept some removed files in $aside. You can delete that folder." Yellow }
    if (-not $UninstallBsx) { Remove-OwnTask }
    Remove-EmptyFolders
    if ($late) {
        $q = { param($s) "'" + $s.Replace("'", "''") + "'" }
        $cmds = ($late | ForEach-Object { & $q (Join-Path $bin $_) }) -join ", "
        $dir = & $q $cdalDir
        $then = "Wait-Process -Id $($parent.ProcessId) -ErrorAction SilentlyContinue; Remove-Item -LiteralPath $cmds -Force -ErrorAction SilentlyContinue; " +
                "if (-not @(Get-ChildItem -LiteralPath $dir -Force -ErrorAction SilentlyContinue).Count) { Remove-Item -LiteralPath $dir -Force -ErrorAction SilentlyContinue }"
        Start-Process powershell.exe -WindowStyle Hidden -WorkingDirectory $env:WINDIR -ArgumentList @("-NoProfile", "-Command", $then)
    }
    $script:changed += $(if ($UninstallBsx) { "uninstall-bsx" } else { "uninstall" })
    $script:kept = @(foreach ($top in @('CDAL', 'BSX' | Where-Object { $_ -eq 'BSX' -or -not $UninstallBsx })) {
        Get-ChildItem -LiteralPath (Join-Path $bin $top) -Force -ErrorAction SilentlyContinue | ForEach-Object { "$top\$($_.Name)" } | Where-Object { $late -notcontains $_ }
    })
    Say ""
    Say "$what removed." Green
    if ($script:kept) { Say "Left in bin64: $($script:kept -join ', ')." }
}

# ---------------------------------------------------------------------------------------------

[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
# The automatic update has no window: an error (no internet, for example) goes to its log, and the next check tries again.
trap { Send-Result 1 "failed" "error" "$_"; if ($Quiet) { Say "Stopped: $_"; exit 1 }; break }
Add-Type -AssemblyName System.IO.Compression.FileSystem

if ($Toggle) {
    if (Test-AutoUpdate) {
        Say ""
        Say "  Automatic CDAL updates are on." White
        Say "  Every two hours while you're signed in, CDAL checks for new data for your game version and installs it."
        Say ""
        if ((Read-Host "Turn them off? Type Y and press Enter (anything else keeps them on)") -match '^\s*y') { $Uninstall = $true }
        else { Say "They stay on."; Send-Result 0 "up-to-date"; Wait-Close; exit 0 }
    } else { $Install = $true }
}
if ($Uninstall) {
    $ErrorActionPreference = "Continue"
    & schtasks.exe /Delete /TN $taskName /F 2>$null | Out-Null
    $ErrorActionPreference = "Stop"
    if (Test-AutoUpdate) { Stop-Tool "Windows didn't remove the task '$taskName'. Remove it in Task Scheduler (Task Scheduler Library)." }
    Say ""
    Say "Automatic CDAL updates are off. Run 'Update CDAL.cmd' yourself after a game patch." Green
    Send-Result 0 "done" "auto-update-off"
    Wait-Close
    exit 0
}
if ($Install) {
    $game = (Get-Item -LiteralPath (Find-Game)).FullName.TrimEnd('\')   # a backslash before the closing quote would escape it
    $self = Join-Path (Join-Path $game "bin64\CDAL") "update-data.ps1"
    if (-not (Test-Path -LiteralPath $self)) { $self = $PSCommandPath }
    $run = "powershell.exe -NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File `"$self`" -Quiet"
    if ($GameDir) { $run += " -GameDir `"$game`"" }
    if ($run.Length -gt 261) { Stop-Tool "The game's folder path is too long for a Windows task ($($run.Length) characters, 261 at most). Run 'Update CDAL.cmd' yourself after a game patch." }
    $start = (Get-Date).AddMinutes(2).ToString("HH:mm")
    $ErrorActionPreference = "Continue"
    # Windows PowerShell 5.1 drops quotes inside an argument unless they are escaped, and the game's folder has a space.
    $out = & schtasks.exe /Create /TN $taskName /TR $run.Replace('"', '\"') /SC HOURLY /MO 2 /ST $start /F 2>&1
    $rc = $LASTEXITCODE
    $ErrorActionPreference = "Stop"
    if ($rc) { Stop-Tool "Windows didn't create the task: $out" }
    Say ""
    Say "Automatic CDAL updates are on." Green
    Say "Every two hours while you're signed in, CDAL checks for new data for your game version and installs it,"
    Say "but never while the game is running. You get a Windows notification when it installed something, or when"
    Say "the game updated and CDAL has no data for it yet. The log is bin64\CDAL\auto-update.log."
    Say "To turn them off, double-click 'Keep CDAL updated.cmd' in bin64\CDAL again."
    Send-Result 0 "done" "auto-update-on"
    Wait-Close
    exit 0
}

if ($UninstallCdal -or $UninstallBsx) {
    if ($UninstallCdal -and $UninstallBsx) { Stop-Tool "Use -UninstallCdal or -UninstallBsx, not both: -UninstallCdal removes BSX too." "bad-options" }
    if ($Quiet -or $Check -or $AddBsx -or $Force) { Stop-Tool "-UninstallCdal and -UninstallBsx can't be combined with -Quiet, -Check, -AddBsx or -Force." "bad-options" }
    $game = Find-Game
    $bin = (Get-Item -LiteralPath (Join-Path $game "bin64")).FullName
    $cdalDir = Join-Path $bin "CDAL"
    $script:cancelled = $false
    Say ""
    Uninstall-Release
    Send-Result 0 $(if ($script:cancelled) { "cancelled" } elseif ($script:changed) { "done" } else { "up-to-date" })
    Wait-Close
    exit 0
}
if ($DeleteUserFiles) { Stop-Tool "-DeleteUserFiles works only with -UninstallCdal or -UninstallBsx. Nothing was changed." "bad-options" }

Say ""
Say "  CDAL data update" White
Say "  Installs the addresses CDAL needs for your game version into bin64\CDAL. Nothing else changes."
Say ""

$game = Find-Game
$bin = Join-Path $game "bin64"
$cdalDir = Join-Path $bin "CDAL"
$vi = (Get-Item -LiteralPath (Join-Path $bin $exeName)).VersionInfo
$build = "$($vi.FileMajorPart).$($vi.FileMinorPart).$($vi.FileBuildPart).$($vi.FilePrivatePart)"
Say "Game: $game (exe $build)"
Send-Step "check" $build
if (-not (Test-Path -LiteralPath (Join-Path $bin "cdal.dll"))) {
    Say "cdal.dll isn't installed in bin64. After the data, this tool offers to install the newest CDAL release." Yellow
}

$script:auth = Get-Token
$releases = Get-Api "repos/$Repo/releases?per_page=100"
if ($null -eq $releases) {
    if ($script:auth) { Stop-Tool "GitHub refused access to $Repo. Check your GitHub sign-in or token, or try again later." }
    Stop-Tool ("GitHub didn't return the CDAL releases (it may have rate-limited this IP, or $Repo is unreachable). " +
               "Try again later, or install the GitHub CLI (https://cli.github.com) and run 'gh auth login' once.")
}
$data = @($releases | Where-Object { -not $_.draft -and $_.tag_name -like "data-*" } | Sort-Object { [datetime]$_.published_at } -Descending)
$records = @(Get-DeliveryStatus)
$rel = $data | Where-Object { $_.tag_name -eq "data-$build" } | Select-Object -First 1
$covered = [bool]$rel
# Another tag can carry the same database. A listed build must wait for its own release,
# even if the public receipt still says available after the tag disappeared.
if (-not $rel -and $records.build -contains $build) {
    Skip-PendingData $build (Get-PatchState $build $records $null)
}
if (-not $data -and -not $script:pending) { Stop-Tool "There are no CDAL data releases yet." }
if (-not $rel) { $rel = $data | Select-Object -First 1 }
$target = if ($rel) { $rel.tag_name.Substring(5) }
# Tags outside the three refreshed releases retain their original data and GitHub SHA-256 check.
$shipped = @($data | Where-Object { $_.tag_name -match '^data-([0-9]+\.){3}[0-9]+$' } |
             Sort-Object { [version]$_.tag_name.Substring(5) } -Descending | Select-Object -First 3)
$managed = $Repo -eq "cdal-dev/CDAL" -and $shipped.tag_name -contains $rel.tag_name -and
           ($rel.body -like "*<!-- CDAL:delivery-v1 -->*" -or $records.build -contains $target)
$delivery = Get-PatchState $target $records $rel
if ($managed -and $delivery -ne "available" -and -not $script:pending) {
    Skip-PendingData $target $delivery
}
$asset = @($rel.assets | Where-Object { $_.name -eq "CDAL-data-$target.zip" })[0]
if (-not $asset -and -not $script:pending) { Stop-Tool "Release $($rel.tag_name) has no CDAL-data zip." }

$stateFile = Join-Path $cdalDir "data-release.json"
$state = $null
if (Test-Path -LiteralPath $stateFile) { try { $state = Get-Content -LiteralPath $stateFile -Raw | ConvertFrom-Json } catch { } }
$current = $state -and $state.tag -eq $rel.tag_name -and $state.asset_updated -eq $asset.updated_at -and
           "sha256:$($state.sha256)" -eq $asset.digest

if (-not $covered -and -not $script:pending) {
    Say ""
    $text = "CDAL download status unknown for game version $build."
    Say $text Yellow
    Say "This version is unlisted. Using $($rel.tag_name) for signature scanning." Yellow
    Say "Discord #updates links the GitHub release. Try again later for your version." Yellow
    Show-Once "build:${build}:unknown" "CDAL: game version $build" "$text Try again later."
}
if ($script:pending) {
    # Skipped above; the rest of the run is about CDAL and BSX themselves.
} elseif ($current -and -not $Force) {
    Say ""
    Say "Up to date: $($rel.tag_name) from $(([datetime]$asset.updated_at).ToString('yyyy-MM-dd')) is installed." Green
} elseif ($Check) {
    Say ""
    Say "An update is waiting: $($rel.tag_name) from $(([datetime]$asset.updated_at).ToString('yyyy-MM-dd'))." Green
    Send-Result 3 "update-waiting" "data"
    Wait-Close
    exit 3
} else {
    if (Test-GameRunning) {
        if ($Quiet) { Say "The game is running; trying again next time."; Send-Result 0 "waiting" "game-running"; exit 0 }
        Stop-Tool "Close the game first, then run this again." "game-running"
    }
    if (-not ("$($asset.digest)" -match '^sha256:([0-9a-f]{64})$')) { Stop-Tool "GitHub lists no SHA-256 for $($asset.name), so it can't be checked. Nothing was installed." }
    $sha = $Matches[1]
    $tmp = Join-Path ([IO.Path]::GetTempPath()) ("cdal-data-" + [guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory -Force $tmp | Out-Null
    try {
        $zip = Join-Path $tmp $asset.name
        Say "Downloading $($asset.name) from $($rel.tag_name)..."
        Send-Step "download" $asset.name
        Save-Asset $asset.url $zip
        if ((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLower() -ne $sha) {
            Stop-Tool "The download doesn't match its SHA-256 on GitHub. Nothing was installed; try again later." "bad-download"
        }
        $z = [IO.Compression.ZipFile]::OpenRead($zip)
        try {
            $files = @($z.Entries | Where-Object { $_.Name })
            foreach ($e in $files) {
                $n = $e.FullName.Replace("\", "/")
                if (-not $n.StartsWith("CDAL/") -or $n.Contains("..") -or $n.Substring(5).Contains("/") -or
                    [IO.Path]::GetExtension($n).ToLower() -notin $allowed) {
                    Stop-Tool "The zip holds a file that isn't CDAL data ($n). Nothing was installed."
                }
            }
            if (-not ($files | Where-Object { $_.Name -like "*.cdal" })) { Stop-Tool "The zip holds no CDAL databases. Nothing was installed." }
            $stage = Join-Path $tmp "stage"
            $rollback = Join-Path $tmp "rollback"
            New-Item -ItemType Directory -Force $stage, $rollback, $cdalDir | Out-Null
            foreach ($e in $files) {
                [IO.Compression.ZipFileExtensions]::ExtractToFile($e, (Join-Path $stage $e.Name), $true)
            }
            $applied = @()
            Send-Step "install" "data"
            try {
                foreach ($e in $files) {
                    $dest = Join-Path $cdalDir $e.Name
                    $rb = Join-Path $rollback $e.Name
                    if (Test-Path -LiteralPath $dest) { Copy-Item -LiteralPath $dest -Destination $rb -Force }
                    Copy-Item -LiteralPath (Join-Path $stage $e.Name) -Destination $dest -Force
                    $applied += $e.Name
                }
            } catch {
                foreach ($name in $applied) {
                    $dest = Join-Path $cdalDir $name
                    $rb = Join-Path $rollback $name
                    if (Test-Path -LiteralPath $rb) { Copy-Item -LiteralPath $rb -Destination $dest -Force -ErrorAction SilentlyContinue }
                    else { Remove-Item -LiteralPath $dest -Force -ErrorAction SilentlyContinue }
                }
                throw
            }
            $names = @($files | ForEach-Object { $_.Name })
        } finally { $z.Dispose() }
        # Databases of game versions the data no longer carries (it holds the newest and the two before it).
        # Kept: the running game's own file, and files cdal.dll wrote itself (header flag bit 1).
        foreach ($old in @(Get-ChildItem -LiteralPath $cdalDir -File -Filter "cdal-*.cdal")) {
            if ($old.Name -notmatch '^cdal-\d+(\.\d+){3}\.cdal$' -or $names -contains $old.Name -or $old.Name -eq "cdal-$build.cdal") { continue }
            $head = New-Object byte[] 8
            $fs = [IO.File]::OpenRead($old.FullName)
            try { $n = $fs.Read($head, 0, 8) } finally { $fs.Close() }
            if ($n -lt 8 -or [Text.Encoding]::ASCII.GetString($head, 0, 4) -ne "CDAL" -or ($head[6] -band 2)) { continue }
            Remove-Item -LiteralPath $old.FullName -Force
            Say "Removed $($old.Name): CDAL's data no longer covers that game version."
        }
        @{ tag = $rel.tag_name; asset_updated = $asset.updated_at; sha256 = $sha
           installed = (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ") } |
            ConvertTo-Json | Set-Content -LiteralPath $stateFile -Encoding UTF8
        Say ""
        Say "Installed $($files.Count) files from $($rel.tag_name) into $cdalDir." Green
        $script:changed += "data"
        if ($covered) { Say "CDAL now knows game version $build. Start the game as usual." Green }
        if ($covered) { Show-Notice "CDAL updated" "CDAL's data for game version $build is installed. Start the game as usual." }
    } finally { Remove-Item -Recurse -Force -LiteralPath $tmp -ErrorAction SilentlyContinue }
}

# A release zip from GitHub, checked against its SHA-256 there; every entry must pass $ok (a script block
# that gets the entry's path with forward slashes). Stops the tool when anything doesn't match.
function Get-CheckedZip($asset, [string]$dir, [scriptblock]$ok) {
    if (-not ("$($asset.digest)" -match '^sha256:([0-9a-f]{64})$')) { Stop-Tool "GitHub lists no SHA-256 for $($asset.name), so it can't be checked. Nothing was installed." }
    $sha = $Matches[1]
    $zip = Join-Path $dir $asset.name
    Say "Downloading $($asset.name)..."
    Send-Step "download" $asset.name
    Save-Asset $asset.url $zip
    if ((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLower() -ne $sha) {
        Stop-Tool "$($asset.name) doesn't match its SHA-256 on GitHub. Nothing was installed; try again later." "bad-download"
    }
    $z = [IO.Compression.ZipFile]::OpenRead($zip)
    try {
        foreach ($e in @($z.Entries | Where-Object { $_.Name })) {
            $n = $e.FullName.Replace("\", "/")
            if ($n.Contains("..") -or $n.StartsWith("/") -or $n.Contains(":") -or -not (& $ok $n)) {
                Stop-Tool "$($asset.name) holds a file this tool doesn't install ($n). Nothing was installed."
            }
        }
    } finally { $z.Dispose() }
    return $zip
}

# Which BSX files this tool last installed or confirmed, with their SHA-256. With it, a run that finds nothing
# to do doesn't download the BSX zip again.
$bsxStateFile = Join-Path $cdalDir "bsx-release.json"
$bsxBinaries = @("BSX.asi", "BSX\plugins\BSX.Lua.dll", "BSX\plugins\BSX.Overlay.dll")
function Save-BsxState([string]$tag, $hashes) {
    try { [ordered]@{ tag = $tag; files = $hashes } | ConvertTo-Json | Set-Content -LiteralPath $bsxStateFile -Encoding UTF8 } catch { }
}

# $true when the installed BSX files are those of $hashes (path -> SHA-256). A plugin DLL the player removed is
# only missed with -AddBsx.
function Test-BsxFiles($hashes) {
    foreach ($rel in $bsxBinaries) {
        if (-not $hashes[$rel]) { if ($rel -eq "BSX.asi") { return $false }; continue }
        $path = Join-Path $bin $rel
        if (-not (Test-Path -LiteralPath $path)) { if ($AddBsx -or $rel -eq "BSX.asi") { return $false }; continue }
        if ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $hashes[$rel]) { return $false }
    }
    return $true
}

# A file's version as three numbers; $null when there is no file or it has no version.
function Get-FileVersion3([string]$path) {
    if (-not (Test-Path -LiteralPath $path)) { return $null }
    $v = (Get-Item -LiteralPath $path).VersionInfo
    if (-not ($v.FileMajorPart -or $v.FileMinorPart -or $v.FileBuildPart)) { return $null }
    return [version]"$($v.FileMajorPart).$($v.FileMinorPart).$($v.FileBuildPart)"
}

# CDAL is the newest release already: bring BSX to the same release. Does nothing without BSX, unless -AddBsx.
function Update-Bsx($lib) {
    if ($Quiet -or $Check) { return }
    $asi = Join-Path $bin "BSX.asi"
    if (-not $AddBsx -and -not (Test-Path -LiteralPath $asi)) { return }
    if ((Test-Path -LiteralPath $asi) -and (Test-Path -LiteralPath $bsxStateFile)) {
        $known = @{}
        $saved = $null
        try {
            $saved = Get-Content -LiteralPath $bsxStateFile -Raw | ConvertFrom-Json
            foreach ($f in $saved.files.PSObject.Properties) { $known[$f.Name] = $f.Value }
        } catch { $saved = $null }
        if ($saved -and $saved.tag -eq $lib.tag_name -and (Test-BsxFiles $known)) { Say "BSX is the one from CDAL $($lib.tag_name)." Green; return }
    }
    # Without a window to ask in and without -Yes there is nothing to do, so don't download either.
    if ($NoPause -and -not $Yes) {
        Say "BSX wasn't checked. Add -Yes to install or update it without a question."
        $script:bsxSkipped = "needs-yes"
        return
    }
    if (-not (Test-Path -LiteralPath $asi) -and (Test-GameRunning)) { Stop-Tool "Close the game first, then run this again." "game-running" }
    Install-Release $lib "$($lib.tag_name)-bsx" -BsxOnly
}

# Installs a new CDAL release into bin64, after the player said yes. Program files that are replaced go to
# CDAL\backup\<old version> first. Kept: the player's bsx.ini, and the CDAL data when a data release is installed
# (data releases are refreshed after every database change, so they are at least as new as a release's data).
# With -BsxOnly it installs just the BSX zip, and only when the installed BSX differs; it asks then, unless -Yes.
# A .cmd that changed is put in place only after this window closes: cmd.exe reads a running batch file as it goes.
function Install-Release($lib, [string]$have, [switch]$BsxOnly) {
    $tag = $lib.tag_name
    $core = @($lib.assets | Where-Object { $_.name -eq "CDAL-$tag.zip" })[0]
    if (-not $core -and -not $BsxOnly) { Stop-Tool "Release $tag has no CDAL-$tag.zip. Install it by hand: $($lib.html_url)" }
    $withBsx = $BsxOnly -or $AddBsx -or (Test-Path -LiteralPath (Join-Path $bin "BSX.asi"))
    $bsx = $null
    if ($withBsx) {
        $bsx = @($lib.assets | Where-Object { $_.name -eq "CDAL-BSX-$tag.zip" })[0]
        if (-not $bsx) { Stop-Tool "Release $tag has no CDAL-BSX-$tag.zip, and BSX.asi must come from the same release as cdal.dll. Nothing was installed." }
    }
    if (-not $BsxOnly -and (Test-GameRunning)) { Stop-Tool "Close the game first, then run this again." "game-running" }
    $keepData = Test-Path -LiteralPath $stateFile
    $tmp = Join-Path ([IO.Path]::GetTempPath()) ("cdal-release-" + [guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory -Force $tmp | Out-Null
    try {
        $zips = @()
        if (-not $BsxOnly) {
            $zips += Get-CheckedZip $core $tmp {
                param($n)
                $n -eq "cdal.dll" -or ($n -match '^CDAL/[^/]+$' -and [IO.Path]::GetExtension($n).ToLower() -in @(".cdal", ".lua", ".md", ".txt", ".cmd", ".ps1", ""))
            }
        }
        if ($bsx) {
            $zips += Get-CheckedZip $bsx $tmp {
                param($n)
                $n -eq "BSX.asi" -or $n -eq "BSX/plugins/BSX.Lua.dll" -or $n -eq "BSX/plugins/BSX.Overlay.dll" -or
                $n -eq "BSX/plugins/BSX.Overlay.dll.ini" -or
                ($n -match '^BSX/(scripts/|licenses/)?[^/]+$' -and [IO.Path]::GetExtension($n).ToLower() -in @(".ini", ".md", ".txt", ".cmd", ".ps1", ""))
            }
        }
        $backup = Join-Path $cdalDir "backup\$have"
        $stage = Join-Path $tmp "stage"
        New-Item -ItemType Directory -Force $stage | Out-Null
        $plan = @()
        foreach ($zip in $zips) {
            $z = [IO.Compression.ZipFile]::OpenRead($zip)
            try {
                foreach ($e in @($z.Entries | Where-Object { $_.Name })) {
                    $n = $e.FullName.Replace("\", "/")
                    $ext = [IO.Path]::GetExtension($n).ToLower()
                    $rel = $n.Replace("/", "\")
                    $dest = Join-Path $bin $rel
                    if ($keepData -and $n -match '^CDAL/' -and $ext -in @(".cdal", ".lua")) { continue }
                    if (($n -eq "BSX/bsx.ini" -or $n -eq "BSX/plugins/BSX.Overlay.dll.ini") -and (Test-Path -LiteralPath $dest)) { continue }
                    $staged = Join-Path $stage $rel
                    New-Item -ItemType Directory -Force (Split-Path -Parent $staged) | Out-Null
                    [IO.Compression.ZipFileExtensions]::ExtractToFile($e, $staged, $true)
                    $plan += [pscustomobject]@{ Rel = $rel; Ext = $ext; Dest = $dest; Staged = $staged }
                }
            } finally { $z.Dispose() }
        }
        $bsxHashes = [ordered]@{}
        foreach ($item in @($plan | Where-Object { $bsxBinaries -contains $_.Rel })) {
            $bsxHashes[$item.Rel] = (Get-FileHash -LiteralPath $item.Staged -Algorithm SHA256).Hash
        }
        if ($BsxOnly) {
            $asi = Join-Path $bin "BSX.asi"
            $mine = Get-FileVersion3 $asi
            $theirs = Get-FileVersion3 (Join-Path $stage "BSX.asi")
            if ($mine -and $theirs -and $mine -gt $theirs) { Say "BSX $mine is newer than the one in CDAL $tag ($theirs), so it stays." Green; return }
            if (Test-BsxFiles $bsxHashes) { Save-BsxState $tag $bsxHashes; Say "BSX is the one from CDAL $tag." Green; return }
            if (-not $Yes) {
                Say ""
                $update = Test-Path -LiteralPath $asi
                if ($mine -and $theirs -and $mine -ne $theirs) { Say "Your BSX is $mine. CDAL $tag comes with $theirs." Cyan }
                elseif ($update) { Say "Some of your BSX files are different from the ones in CDAL $tag." Cyan }
                $ask = if ($update) { "Update BSX now?" } else { "Install BSX now?" }
                if ((Read-Host "$ask Type Y and press Enter (anything else skips it)") -notmatch '^\s*y') {
                    Say "Skipped. Run this again when you want it."
                    $script:bsxSkipped = "cancelled"
                    return
                }
            }
            if (Test-GameRunning) { Stop-Tool "Close the game first, then run this again." "game-running" }
        }
        $later = @()
        $applied = @()
        Send-Step "install" $(if ($BsxOnly) { "bsx" } elseif ($bsx) { "cdal+bsx" } else { "cdal" })
        try {
            foreach ($item in $plan) {
                New-Item -ItemType Directory -Force (Split-Path -Parent $item.Dest) | Out-Null
                $hadDest = Test-Path -LiteralPath $item.Dest
                if ($hadDest -and $item.Ext -in @(".dll", ".asi", ".cmd", ".ps1", ".ini")) {
                    $bkDest = Join-Path $backup $item.Rel
                    New-Item -ItemType Directory -Force (Split-Path -Parent $bkDest) | Out-Null
                    Copy-Item -LiteralPath $item.Dest -Destination $bkDest -Force
                }
                if ($item.Ext -eq ".cmd" -and $hadDest) {
                    Copy-Item -LiteralPath $item.Staged -Destination "$($item.Dest).new" -Force
                    if ((Get-FileHash -LiteralPath "$($item.Dest).new").Hash -eq (Get-FileHash -LiteralPath $item.Dest).Hash) { Remove-Item -LiteralPath "$($item.Dest).new" }
                    else { $later += $item.Dest }
                    continue
                }
                Copy-Item -LiteralPath $item.Staged -Destination $item.Dest -Force
                $applied += [pscustomobject]@{ Rel = $item.Rel; Dest = $item.Dest; HadDest = $hadDest }
            }
        } catch {
            foreach ($f in $later) { Remove-Item -LiteralPath "$f.new" -Force -ErrorAction SilentlyContinue }
            for ($idx = $applied.Count - 1; $idx -ge 0; $idx--) {
                $done = $applied[$idx]
                $bkDest = Join-Path $backup $done.Rel
                if ($done.HadDest -and (Test-Path -LiteralPath $bkDest)) {
                    Copy-Item -LiteralPath $bkDest -Destination $done.Dest -Force -ErrorAction SilentlyContinue
                } elseif (-not $done.HadDest) {
                    Remove-Item -LiteralPath $done.Dest -Force -ErrorAction SilentlyContinue
                }
            }
            throw
        }
        if ($later) {
            # Wait for the window that runs this (cmd.exe, or a PowerShell that started it) to close, then swap
            # the new .cmd files in. Started by another program (the Command Center agent, which keeps running),
            # no batch file is being read, so they are swapped in now.
            $started = Get-ParentProcess
            $parent = $started.ProcessId
            $parentName = $started.Name
            if ($parent -and $parentName -and $parentName -notin @("cmd.exe", "powershell.exe", "pwsh.exe")) {
                foreach ($f in $later) { Move-Item -Force -LiteralPath "$f.new" -Destination $f }
            } else {
                $moves = ($later | ForEach-Object { "Move-Item -Force -LiteralPath '$($_.Replace("'", "''")).new' -Destination '$($_.Replace("'", "''"))'" }) -join "; "
                $wait = if ($parent) { "Wait-Process -Id $parent -ErrorAction SilentlyContinue; " } else { "Start-Sleep 5; " }
                Start-Process powershell.exe -WindowStyle Hidden -ArgumentList @("-NoProfile", "-Command", "$wait$moves")
            }
        }
    } finally { Remove-Item -Recurse -Force -LiteralPath $tmp -ErrorAction SilentlyContinue }
    Say ""
    if ($bsx) { Save-BsxState $tag $bsxHashes; $script:changed += "bsx" }
    if ($BsxOnly) { Say "Installed the BSX of CDAL $tag into $bin." Green }
    else {
        $script:changed += "cdal"
        $script:have = $tag
        Say "Installed CDAL $tag$(if ($bsx) { ' and its BSX' }) into $bin." Green
    }
    if (Test-Path -LiteralPath $backup) { Say "The old program files are in $backup, if you need to go back." }
    if ($keepData -and -not $BsxOnly) { Say "Your CDAL data stays as it is (it's the newest)." }
    Say "Start the game as usual."
}

# The library itself: the automatic update only says so; a person is asked before anything is installed.
# The installed version is the one of cdal.dll itself, which is what the game loads. CDAL\release.txt (written by the
# release zip) is used only when the dll is there but its version can't be read: a release.txt that is missing, or that a copied CDAL
# folder changed, would otherwise hide a newer release.
$have = $null
$relTxt = Join-Path $cdalDir "release.txt"
$relHave = $null
if (Test-Path -LiteralPath $relTxt) { $relHave = "$(Get-Content -LiteralPath $relTxt -Raw)".Trim() }
$dllPath = Join-Path $bin "cdal.dll"
if (Test-Path -LiteralPath $dllPath) {
    $dv = (Get-Item -LiteralPath $dllPath).VersionInfo
    if ($dv.FileMajorPart -or $dv.FileMinorPart -or $dv.FileBuildPart) { $have = "v$($dv.FileMajorPart).$($dv.FileMinorPart).$($dv.FileBuildPart)" }
}
# Without cdal.dll (an antivirus took it, or it was deleted) CDAL isn't installed, whatever release.txt says.
if (-not $have -and (Test-Path -LiteralPath $dllPath)) { $have = $relHave }
elseif ($have -and $relHave -and $relHave -ne $have) { Say "cdal.dll is $have, but CDAL\release.txt says $relHave; going by cdal.dll." }
$lib = @($releases | Where-Object { -not $_.draft -and -not $_.prerelease -and $_.tag_name -match '^v\d+\.\d+\.\d+$' } |
         Sort-Object { [version]$_.tag_name.Substring(1) } -Descending)[0]
$script:newest = if ($lib) { $lib.tag_name } else { $null }
# The last line for a program that runs this tool. A release that is out but not installed is reported as waiting.
function Send-FinalResult {
    $waiting = $lib -and $script:have -ne $lib.tag_name -and
               ($script:have -notmatch '^v\d+\.\d+\.\d+$' -or [version]$lib.tag_name.Substring(1) -gt [version]$script:have.Substring(1))
    $why = if ($script:pending) { "data-$script:pending" } else { "" }
    if ($waiting) { Send-Result 0 "update-waiting" "release" }
    elseif ($script:bsxSkipped -eq "needs-yes") { Send-Result 0 "update-waiting" "needs-yes" }
    elseif ($script:bsxSkipped) { Send-Result 0 "cancelled" "bsx" }
    elseif ($script:changed) { Send-Result 0 "done" $why $script:pendingText }
    elseif ($script:pending) { Send-Result 0 "waiting" $why $script:pendingText }
    else { Send-Result 0 "up-to-date" }
}
if ($lib -and -not (Test-Path -LiteralPath $dllPath)) {
    # Not installed (no cdal.dll): the same install as an update, from nothing. release.txt only names the backup.
    $before = if ($relHave -match '^v\d+\.\d+\.\d+$') { $relHave } else { "none" }
    Say ""
    Say "CDAL isn't installed in bin64 (no cdal.dll). The newest release is $($lib.tag_name): $($lib.html_url)" Cyan
    if ($Quiet -or $Check) { }
    elseif ($Yes) { Install-Release $lib $before }
    elseif (-not $NoPause) {
        Say ""
        if ((Read-Host "Install CDAL $($lib.tag_name) now? Type Y and press Enter (anything else skips it)") -match '^\s*y') {
            Install-Release $lib $before
        } else { Say "Skipped. Run this again when you want it." }
    }
    Send-FinalResult
    Wait-Close
    exit 0
}
if ($lib -and $have -match '^v\d+\.\d+\.\d+$' -and [version]$lib.tag_name.Substring(1) -le [version]$have.Substring(1)) {
    Say "CDAL $have is installed, the newest release." Green
    # BSX.asi must come from the same release as cdal.dll, so a cdal.dll newer than any release keeps its BSX.
    if ($have -eq $lib.tag_name -and (Test-Path -LiteralPath $dllPath)) { Update-Bsx $lib }
} elseif ($lib -and (Test-Path -LiteralPath $dllPath) -and $have -notmatch '^v\d+\.\d+\.\d+$') {
    Say "Couldn't tell which CDAL is installed (cdal.dll has no version, and there is no CDAL\release.txt). The newest release is $($lib.tag_name): $($lib.html_url)" Yellow
}
if ($lib -and $have -match '^v\d+\.\d+\.\d+$' -and [version]$lib.tag_name.Substring(1) -gt [version]$have.Substring(1)) {
    Say ""
    Say "CDAL $($lib.tag_name) is out (you have $have). It updates cdal.dll$(if (Test-Path -LiteralPath (Join-Path $bin 'BSX.asi')) { ' and BSX' })." Cyan
    Say "What's new: $($lib.html_url)"
    Show-Once "lib:$($lib.tag_name)" "CDAL $($lib.tag_name) is out" "Run 'Update CDAL.cmd' in bin64\CDAL to install it. Nothing is installed without your OK."
    if ($Quiet -or $Check) { }
    elseif ($Yes) { Install-Release $lib $have }
    elseif (-not $NoPause) {
        Say ""
        if ((Read-Host "Install CDAL $($lib.tag_name) now? Type Y and press Enter (anything else skips it)") -match '^\s*y') {
            Install-Release $lib $have
        } else { Say "Skipped. Run this again when you want it." }
    }
}
Send-FinalResult
Wait-Close
exit 0
