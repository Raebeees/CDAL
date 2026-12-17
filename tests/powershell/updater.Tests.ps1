# Windows PowerShell 5.1. Runs the whole updater on fake game folders, offline: BSX when CDAL is current,
# uninstalling, and the progress lines. Each run is its own process, as players and CDAL Studio start it.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root = Join-Path ([IO.Path]::GetTempPath()) ("cdal updater test " + [guid]::NewGuid().ToString("N"))
$v = (Get-Item "$env:WINDIR\System32\notepad.exe").VersionInfo
$tag = "v$($v.FileMajorPart).$($v.FileMinorPart).$($v.FileBuildPart)"   # the fake cdal.dll is notepad, so this is its release

function Assert([bool]$ok, [string]$what) { if (-not $ok) { throw "FAILED: $what`n$script:text" } }
function Put([string]$path, [string]$text) {
    New-Item -ItemType Directory -Force (Split-Path -Parent $path) | Out-Null
    [IO.File]::WriteAllText($path, $text)
}
function New-Zip([string]$zip, $files) {
    $z = [IO.Compression.ZipFile]::Open($zip, 'Create')
    try {
        foreach ($n in $files.Keys) {
            $s = $z.CreateEntry($n).Open()
            try { $s.Write($files[$n], 0, $files[$n].Length) } finally { $s.Dispose() }
        }
    } finally { $z.Dispose() }
}
function Bytes([string]$s) { , [Text.Encoding]::ASCII.GetBytes($s) }

# A fake game with the newest CDAL and its data, and an updater that gets its releases from files in the folder.
function New-Game([string]$name, [switch]$NoVersionBsx) {
    $g = Join-Path $root $name
    New-Item -ItemType Directory -Force "$g\bin64\CDAL" | Out-Null
    & "$PSScriptRoot\updater-fixture.ps1" -GameDir $g | Out-Null
    Copy-Item "$env:WINDIR\System32\notepad.exe" "$g\bin64\cdal.dll"
    Put "$g\bin64\winmm.dll" 'the ASI loader'
    $asi = if ($NoVersionBsx) { Bytes 'BSX without a version' } else { [IO.File]::ReadAllBytes("$env:WINDIR\System32\notepad.exe") + (Bytes 'release') }
    New-Zip "$g\CDAL-BSX-$tag.zip" ([ordered]@{
        'BSX.asi' = $asi; 'BSX/bsx.ini' = (Bytes 'from the release'); 'BSX/bsx-approve.ps1' = (Bytes 'approve')
        'BSX/plugins/BSX.Lua.dll' = (Bytes 'new lua'); 'BSX/plugins/BSX.Overlay.dll' = (Bytes 'new overlay')
        'BSX/plugins/BSX.Overlay.dll.ini' = (Bytes "[Overlay]`r`nEnabled=0"); 'BSX/scripts/README.txt' = (Bytes 'readme') })
    New-Zip "$g\CDAL-$tag.zip" ([ordered]@{ 'cdal.dll' = [IO.File]::ReadAllBytes("$env:WINDIR\System32\notepad.exe"); 'CDAL/release.txt' = (Bytes $tag) })
    New-Zip "$g\CDAL-data-1.0.0.1.zip" ([ordered]@{ 'CDAL/cdal-signatures.cdal' = (Bytes 'data') })
    $mocks = {
        if ($env:CDAL_TEST_RUNNING) { function Get-Process([string]$Name) { [pscustomobject]@{ Path = $null } } }
        function Get-Token { return }
        function Get-DeliveryStatus { if ($env:CDAL_TEST_PENDING) { [pscustomobject]@{ build = $build; state = $env:CDAL_TEST_PENDING } } }
        function Get-Asset([string]$n) {
            $digest = (Get-FileHash -LiteralPath "$GameDir\$n" -Algorithm SHA256).Hash.ToLower()
            if ($env:CDAL_TEST_BADHASH) { $digest = '0' * 64 }
            [pscustomobject]@{ name = $n; url = $n; updated_at = '2026-01-01T00:00:00Z'; digest = "sha256:$digest" }
        }
        function Get-Api {
            [pscustomobject]@{ tag_name = 'data-1.0.0.1'; published_at = '2026-01-01'; body = ''; draft = $false; prerelease = $false
                               assets = @(Get-Asset 'CDAL-data-1.0.0.1.zip') }
            [pscustomobject]@{ tag_name = 'TAG'; published_at = '2026-01-01'; body = ''; draft = $false; prerelease = $false
                               html_url = 'release page'; assets = @((Get-Asset 'CDAL-TAG.zip'), (Get-Asset 'CDAL-BSX-TAG.zip')) }
        }
        function Save-Asset([string]$url, [string]$out) { Copy-Item -LiteralPath "$GameDir\$url" $out }
    }
    $file = "$g\update-data.ps1"
    $source = Get-Content -LiteralPath $file -Raw
    $anchor = '$script:auth = Get-Token'
    if (-not $source.Contains($anchor)) { throw 'Cannot inject offline fixture' }
    $source.Replace($anchor, $mocks.ToString().Replace('TAG', $tag) + [Environment]::NewLine + $anchor) | Set-Content -LiteralPath $file -Encoding UTF8
    Copy-Item -LiteralPath $file "$g\bin64\CDAL\update-data.ps1"
    return $g
}

# Runs the updater; sets $script:text, $script:code and $script:events (the progress lines, parsed).
function Run([string]$g, [string[]]$more, [string]$Answer) {
    $file = "$g\bin64\CDAL\update-data.ps1"
    # With an answer it asks its questions as in a window; the empty line is for "Press Enter to close".
    $script:text = if ($Answer) { $Answer, '' | & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $file -GameDir $g -Progress @more | Out-String -Width 4000 }
                   else { & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $file -GameDir $g -NoPause -Progress @more | Out-String -Width 4000 }
    $script:code = $LASTEXITCODE
    $script:events = @([regex]::Matches($script:text, '(?m)^CDAL-PROGRESS (.+?)\r?$') | ForEach-Object { $_.Groups[1].Value | ConvertFrom-Json })
    $results = @($script:events | Where-Object { $_.event -eq 'result' })
    Assert ($results.Count -eq 1) "expected one result line, got $($results.Count)"
    Assert ($results[0].code -eq $script:code) "the result line says $($results[0].code), the exit code is $script:code"
    Assert ($script:events[-1].event -eq 'result') 'the result line is not the last progress line'
    $script:result = $results[0]
}
function Files([string]$g) {
    $b = (Get-Item -LiteralPath "$g\bin64").FullName
    @(Get-ChildItem -LiteralPath $b -Recurse -File | ForEach-Object { $_.FullName.Substring($b.Length + 1) } | Sort-Object)
}

try {
    # --- BSX when CDAL is already the newest release
    $g = New-Game 'bsx'
    $b = "$g\bin64"
    Run $g
    Assert ($code -eq 0 -and $result.status -eq 'done' -and "$($result.changed)" -eq 'data') 'the first run installs only the data'
    Run $g @('-Yes')
    Assert (-not (Test-Path "$b\BSX.asi") -and $result.status -eq 'up-to-date') '-Yes without -AddBsx must not add BSX'
    Run $g @('-AddBsx')
    Assert (-not (Test-Path "$b\BSX.asi") -and $text -match 'Add -Yes') '-AddBsx without a window or -Yes must not install'
    Assert ($code -eq 0 -and $result.status -eq 'update-waiting' -and $result.reason -eq 'needs-yes') 'a BSX that needs -Yes must not be reported as up to date'
    Run $g @('-AddBsx') -Answer 'n'
    Assert (-not (Test-Path "$b\BSX.asi") -and $result.status -eq 'cancelled' -and $result.reason -eq 'bsx') 'a declined BSX must be reported as cancelled'
    $env:CDAL_TEST_RUNNING = '1'
    Run $g @('-Yes', '-AddBsx')
    $env:CDAL_TEST_RUNNING = $null
    Assert ($code -eq 3 -and $result.reason -eq 'game-running' -and -not (Test-Path "$b\BSX.asi")) 'a running game must stop the BSX install'
    Assert ($events.step -notcontains 'download') 'a running game must stop the BSX install before the download'
    Run $g @('-Yes', '-AddBsx')
    Assert ($code -eq 0 -and "$($result.changed)" -eq 'bsx' -and $result.installed -eq $tag -and $result.newest -eq $tag) '-Yes -AddBsx installs BSX'
    Assert ((Get-Content "$b\BSX\plugins\BSX.Overlay.dll.ini" -Raw) -match 'Enabled=0') 'the overlay must stay off'
    Assert (($events.step -join ',') -eq 'check,download,install,') "unexpected steps: $($events.step -join ',')"
    Run $g @('-Yes', '-AddBsx')
    Assert ($result.status -eq 'up-to-date' -and $text -notmatch 'Downloading') 'a second run must not download BSX again'
    Write-Host 'PASS: BSX installs when CDAL is current, only when asked, and only once'

    # An older BSX is updated and backed up. The player's settings, approvals, scripts and plugins stay.
    Put "$b\BSX\plugins\BSX.Lua.dll" 'old lua'
    Put "$b\BSX\bsx.ini" 'mine'
    Put "$b\BSX\plugins\BSX.Lua.dll.ini" 'approvals'
    Put "$b\BSX\plugins\BSX.Overlay.dll.ini" 'Enabled=1'
    Run $g @('-Check')
    Assert ((Get-Content "$b\BSX\plugins\BSX.Lua.dll" -Raw) -eq 'old lua') '-Check must not change BSX'
    $env:CDAL_NO_NOTIFICATIONS = '1'
    Run $g @('-Quiet')
    Assert ((Get-Content "$b\BSX\plugins\BSX.Lua.dll" -Raw) -eq 'old lua') 'the automatic update must not change BSX'
    $env:CDAL_TEST_BADHASH = '1'
    Run $g @('-Yes')
    $env:CDAL_TEST_BADHASH = $null
    Assert ($code -eq 3 -and $result.reason -eq 'bad-download' -and (Get-Content "$b\BSX\plugins\BSX.Lua.dll" -Raw) -eq 'old lua') 'a bad download must change nothing'
    Run $g @('-Yes')
    Assert ((Get-Content "$b\BSX\plugins\BSX.Lua.dll" -Raw) -eq 'new lua') 'an older BSX is updated'
    Assert ((Get-Content "$b\CDAL\backup\$tag-bsx\BSX\plugins\BSX.Lua.dll" -Raw) -eq 'old lua') 'the older BSX is backed up'
    foreach ($f in @{ 'bsx.ini' = 'mine'; 'plugins\BSX.Lua.dll.ini' = 'approvals'; 'plugins\BSX.Overlay.dll.ini' = 'Enabled=1' }.GetEnumerator()) {
        Assert ((Get-Content "$b\BSX\$($f.Key)" -Raw) -eq $f.Value) "the update changed the player's $($f.Key)"
    }
    # A plugin DLL the player removed on purpose stays away, until BSX is asked for again.
    Remove-Item "$b\BSX\plugins\BSX.Overlay.dll"
    Run $g @('-Yes')
    Assert (-not (Test-Path "$b\BSX\plugins\BSX.Overlay.dll")) 'a plain update must not bring back a removed plugin'
    Run $g @('-Yes', '-AddBsx')
    Assert (Test-Path "$b\BSX\plugins\BSX.Overlay.dll") '-AddBsx brings back a missing plugin'
    Write-Host 'PASS: BSX updates with a backup and keeps the player''s settings'

    $g2 = New-Game 'newer'
    Add-Type -TypeDefinition '[assembly: System.Reflection.AssemblyFileVersion("99.1.0.0")] public class CdalNewerBsx { }' -OutputAssembly "$g2\newer.dll" -OutputType Library
    Copy-Item "$g2\newer.dll" "$g2\bin64\BSX.asi"
    $mine = (Get-FileHash "$g2\bin64\BSX.asi").Hash
    Run $g2 @('-Yes', '-AddBsx')
    Assert ((Get-FileHash "$g2\bin64\BSX.asi").Hash -eq $mine -and $text -match '99\.1\.0 is newer' -and $text -match 'so it stays') 'a newer BSX must not be replaced'
    # A BSX without a version is not "0.0.0": it can't be newer or older, only different.
    Put "$g2\bin64\BSX.asi" 'a BSX without a version'
    Run $g2 @() -Answer 'n'
    Assert ($text -notmatch '0\.0\.0' -and $text -match 'different from the ones' -and $result.status -eq 'cancelled') 'an unversioned BSX must not be shown as 0.0.0'
    Run $g2 @('-Yes')
    Assert ("$($result.changed)" -match 'bsx' -and (Get-Item "$g2\bin64\BSX.asi").Length -gt 1000) 'an unversioned BSX is updated'
    $g3 = New-Game 'unversioned release' -NoVersionBsx
    Copy-Item "$g2\newer.dll" "$g3\bin64\BSX.asi"
    Run $g3 @('-Yes')
    Assert ($text -notmatch 'is newer' -and (Get-Content "$g3\bin64\BSX.asi" -Raw) -eq 'BSX without a version') 'a version must not count as newer than no version'
    Write-Host 'PASS: a BSX newer than the release stays, and a missing version is not 0.0.0'

    # --- cdal.dll is gone (an antivirus took it), release.txt is not
    $g = New-Game 'missing dll'
    $b = "$g\bin64"
    Run $g @('-Yes', '-AddBsx')
    Remove-Item "$b\cdal.dll"
    Put "$b\CDAL\release.txt" $tag
    Put "$b\BSX\bsx.ini" 'mine'
    Run $g
    Assert ($result.status -eq 'update-waiting' -and $result.reason -eq 'release' -and -not $result.installed) 'a missing cdal.dll must not be reported as installed'
    Run $g @('-Yes')
    Assert ((Test-Path "$b\cdal.dll") -and $result.changed -contains 'cdal' -and $result.installed -eq $tag) 'a missing cdal.dll is restored'
    Assert ((Get-Content "$b\BSX\bsx.ini" -Raw) -eq 'mine') 'restoring cdal.dll must keep bsx.ini'
    Write-Host 'PASS: a missing cdal.dll is restored'

    # --- patch day: the data isn't out, CDAL and BSX still install
    foreach ($state in 'checking', 'publishing') {
        $g = New-Game "pending $state"
        $b = "$g\bin64"
        Remove-Item "$b\cdal.dll"
        $env:CDAL_TEST_PENDING = $state
        try {
            foreach ($only in '-Check', '-Quiet') {
                Run $g @($only, '-Yes', '-AddBsx')
                Assert ($code -eq 0 -and $result.status -eq 'waiting' -and -not (Test-Path "$b\cdal.dll")) "$only must install nothing while the data is $state"
            }
            Run $g @('-Yes', '-AddBsx')
            Assert ($code -eq 0 -and $result.status -eq 'done' -and $result.reason -eq "data-$state" -and $result.data_pending -eq $state) "a fresh install while the data is $state"
            Assert ((Test-Path "$b\cdal.dll") -and (Test-Path "$b\BSX.asi")) "CDAL and BSX must install while the data is $state"
            Assert (-not (Test-Path "$b\CDAL\data-release.json") -and $events.detail -notcontains 'CDAL-data-1.0.0.1.zip') "unverified data must be skipped while it is $state"
            Run $g @('-Yes', '-AddBsx')
            Assert ($result.status -eq 'waiting' -and $result.reason -eq "data-$state" -and -not $result.changed) "nothing left to do but wait while the data is $state"
        } finally { $env:CDAL_TEST_PENDING = $null }
        Run $g
        Assert ("$($result.changed)" -eq 'data') 'the data installs once it is out'
    }
    Write-Host 'PASS: CDAL and BSX install on patch day, and unverified data does not'

    # --- uninstalling
    # What changed between two lists of files.
    function Gone($before, $after) { @(Compare-Object $before $after | Where-Object SideIndicator -eq '<=' | ForEach-Object InputObject | Sort-Object) }
    $others = [ordered]@{
        'winmm.dll' = 'the ASI loader'; 'OtherMod.asi' = 'x'; 'OtherMod.ini' = 'x'
        'BSX\plugins\SomeMod.dll' = 'x'; 'BSX\plugins\SomeMod.dll.ini' = 'x'; 'BSX\plugins\SomeMod\data.json' = 'x'
        'BSX\cosave\1\slot1\mod--data.bin' = 'x'; 'BSX\licenses\SomeMod.txt' = 'x'
        'CDAL\packs\SomeMod\pack.json' = 'x'; 'CDAL\backup\mods\SomeMod-1.asi' = 'x'; 'CDAL\notes by me.txt' = 'x'
    }
    $mineToo = [ordered]@{
        'BSX\bsx.ini' = 'mine'; 'BSX\plugins\BSX.Lua.dll.ini' = 'approvals'; 'BSX\plugins\BSX.Overlay.dll.ini' = 'x'
        'BSX\plugins\BSX.Overlay.hud.ini' = 'x'; 'BSX\scripts\my_mod\main.lua' = 'x'; 'BSX\scripts\my_mod\data\save.json' = 'x'
        'BSX\lua_overrides.ini' = 'x'; 'BSX\scripts_disabled\off_mod\main.lua' = 'x'; 'CDAL\crash-notes.off' = ''
    }
    $logs = 'CDAL\hooks.log', 'CDAL\hooks.old.log', 'CDAL\session.json', 'CDAL\crash-20260101-000000-1.txt', 'CDAL\runs\a\run.json',
            'CDAL\cache\scan-1.txt', 'CDAL\backup\v0.9.1\cdal.dll', 'CDAL\Update CDAL.cmd', 'BSX\bsx.log', 'BSX\cdal-report.json'
    function Fill([string]$g) {
        Run $g @('-Yes', '-AddBsx')
        foreach ($f in $others.Keys) { Put "$g\bin64\$f" $others[$f] }
        foreach ($f in $mineToo.Keys) { Put "$g\bin64\$f" $mineToo[$f] }
        foreach ($f in $logs) { Put "$g\bin64\$f" 'x' }
    }
    # Only BSX goes; CDAL, its data, logs and backups stay as they are.
    $g = New-Game 'uninstall bsx'
    Fill $g
    $all = Files $g
    Run $g @('-UninstallBsx')
    Assert ($code -eq 3 -and $result.reason -eq 'needs-yes' -and -not (Compare-Object $all (Files $g))) 'uninstalling BSX needs -Yes without a window'
    Run $g @('-UninstallBsx', '-UninstallCdal', '-Yes')
    Assert ($code -eq 3 -and $result.reason -eq 'bad-options' -and -not (Compare-Object $all (Files $g))) 'both uninstalls together must do nothing'
    $lock = [IO.File]::Open("$g\bin64\BSX\plugins\BSX.Lua.dll", 'Open', 'Read', 'None')
    try { Run $g @('-UninstallBsx', '-Yes') } finally { $lock.Dispose() }
    Assert ($code -eq 3 -and $result.reason -eq 'remove-failed' -and -not (Compare-Object $all (Files $g))) 'a stopped BSX uninstall must put every file back'
    Run $g @('-UninstallBsx', '-Yes')
    Assert ($code -eq 0 -and $result.status -eq 'done' -and "$($result.changed)" -eq 'uninstall-bsx') 'uninstall BSX'
    $bsxFiles = @($all | Where-Object { $_ -like 'BSX*' -and $others.Keys -notcontains $_ -and $mineToo.Keys -notcontains $_ }) + 'CDAL\bsx-release.json' | Sort-Object
    $left = Files $g
    Assert (-not (Compare-Object $bsxFiles (Gone $all $left)) -and $left -contains 'cdal.dll' -and -not (Test-Path "$g\bin64\BSX.asi")) "wrong files after removing BSX: $(Gone $all $left | Out-String)"
    Assert ($result.kept -contains 'BSX\scripts' -and -not ($result.kept -like 'CDAL*')) 'the result names what was kept of BSX'
    Run $g @('-Yes')
    Assert (-not (Test-Path "$g\bin64\BSX.asi")) 'an update must not bring BSX back'
    Run $g @('-UninstallBsx', '-Yes', '-DeleteUserFiles')
    $mineBsx = @($mineToo.Keys | Where-Object { $_ -like 'BSX*' } | Sort-Object)
    Assert (-not (Compare-Object $mineBsx (Gone $left (Files $g)))) "wrong files after removing BSX with its settings: $(Gone $left (Files $g) | Out-String)"
    Run $g @('-UninstallBsx', '-Yes')
    Assert ($code -eq 0 -and $result.status -eq 'up-to-date') 'removing BSX twice'
    Run $g @('-Yes', '-AddBsx')
    Assert (Test-Path "$g\bin64\BSX.asi") 'BSX can be installed again'
    Write-Host 'PASS: removing only BSX leaves CDAL, other mods and, by default, scripts and settings'

    $g = New-Game 'uninstall'
    $b = "$g\bin64"
    $gameExe = @(Files $g | Where-Object { $_ -like 'CDALTest*.exe' })[0]
    Fill $g
    $all = Files $g
    Run $g @('-UninstallCdal')
    Assert ($code -eq 3 -and $result.reason -eq 'needs-yes' -and -not (Compare-Object $all (Files $g))) 'uninstalling needs -Yes without a window'
    Run $g @('-DeleteUserFiles')
    Assert ($code -eq 3 -and $result.reason -eq 'bad-options' -and -not (Compare-Object $all (Files $g))) '-DeleteUserFiles alone must do nothing'
    # One file in use: everything goes back.
    $lock = [IO.File]::Open("$b\cdal.dll", 'Open', 'Read', 'None')
    try { Run $g @('-UninstallCdal', '-Yes') } finally { $lock.Dispose() }
    Assert ($code -eq 3 -and $result.reason -eq 'remove-failed') 'a locked file must stop the uninstall'
    Assert (-not (Compare-Object $all (Files $g))) 'a stopped uninstall must put every file back'
    # A folder that is really a link is never followed.
    Put "$g\elsewhere\keep.txt" 'x'
    New-Item -ItemType Junction -Path "$b\CDAL\runs\link" -Value "$g\elsewhere" | Out-Null
    Run $g @('-UninstallCdal', '-Yes')
    Assert ($code -eq 3 -and $result.reason -eq 'linked-folder' -and (Test-Path "$g\elsewhere\keep.txt") -and (Test-Path "$b\cdal.dll")) 'a linked folder must stop the uninstall'
    [IO.Directory]::Delete("$b\CDAL\runs\link")
    # Links in folders the uninstall leaves alone don't stop it, and nothing behind them is touched, not even empty folders.
    New-Item -ItemType Directory -Force "$g\elsewhere\empty" | Out-Null
    $links = 'CDAL\packs\link', 'BSX\cosave\link', 'BSX\plugins\SomeMod\link', 'BSX\scripts\link', 'CDAL\backup\mods\link'
    foreach ($l in $links) { New-Item -ItemType Junction -Path "$b\$l" -Value "$g\elsewhere" | Out-Null }
    Run $g @('-UninstallCdal', '-Yes', '-DeleteUserFiles')
    Assert ($code -eq 3 -and $result.reason -eq 'linked-folder' -and $text -match 'scripts\\link' -and (Test-Path "$b\cdal.dll")) 'a link in the scripts stops only an uninstall that deletes them'
    Write-Host 'PASS: a refused or failed uninstall changes nothing'

    Run $g @('-UninstallCdal', '-Yes')
    Assert ($code -eq 0 -and $result.status -eq 'done' -and "$($result.changed)" -eq 'uninstall') 'uninstall'
    foreach ($l in $links) {
        Assert ((Get-Item "$b\$l" -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) "the uninstall removed the link $l"
        [IO.Directory]::Delete("$b\$l")
    }
    Assert ((Test-Path "$g\elsewhere\keep.txt") -and (Test-Path "$g\elsewhere\empty")) 'the uninstall changed a folder behind a link'
    $want = @($others.Keys) + @($mineToo.Keys) + $gameExe | Sort-Object
    $diff = Compare-Object $want (Files $g)
    Assert (-not $diff) "wrong files after the uninstall: $($diff | Out-String)"
    Assert ($result.kept -contains 'BSX\scripts' -and $result.kept -contains 'CDAL\packs') 'the result names what was kept'
    Copy-Item "$g\update-data.ps1" "$b\CDAL\update-data.ps1"
    Run $g @('-UninstallCdal', '-Yes', '-DeleteUserFiles')
    $diff = Compare-Object (@($others.Keys) + $gameExe | Sort-Object) (Files $g)
    Assert (-not $diff) "wrong files after -DeleteUserFiles: $($diff | Out-String)"
    Write-Host 'PASS: uninstalling leaves the loader, other mods, packs and per-save data, and by default scripts and settings'

    # Only CDAL's own files there: both folders go, also when the .cmd in that folder started it.
    $g = New-Game 'clean'
    $b = "$g\bin64"
    Run $g @('-Yes', '-AddBsx')
    Copy-Item "$PSScriptRoot\..\..\tools\Update CDAL.cmd" "$b\CDAL\"
    Push-Location $b   # as QUICKSTART.md says
    try { $script:text = (& ".\CDAL\Update CDAL.cmd" -GameDir $g -UninstallCdal -DeleteUserFiles -Yes -NoPause | Out-String); $rc = $LASTEXITCODE } finally { Pop-Location }
    Assert ($rc -eq 0 -and $text -match 'removed\.' -and $text -notmatch 'cannot find') "uninstalling from Update CDAL.cmd exited with $rc"
    foreach ($i in 1..60) { if (-not (Test-Path "$b\CDAL")) { break }; Start-Sleep -Milliseconds 500 }
    Assert (-not (Test-Path "$b\CDAL") -and -not (Test-Path "$b\BSX") -and (Test-Path "$b\winmm.dll")) "left behind: $((Files $g) -join ', ')"
    Write-Host 'PASS: nothing of CDAL is left when nothing else used its folders'

    # The automatic update's task: a real one, under the fixture's own name. The folder is short, because a task's
    # command is limited. One game folder's path starts with the other's, and has a space, as "Crimson Desert" does.
    $short = Join-Path ([IO.Path]::GetTempPath()) ('ct' + [guid]::NewGuid().ToString('N').Substring(0, 6))
    $long = $root
    $task = $null
    try {
        $root = $short
        $g = New-Game 'a b'
        $other = New-Game 'a'
        $file = "$g\bin64\CDAL\update-data.ps1"
        $pattern = '\$taskName = "(CDALTest[0-9a-f]+)"'
        $task = [regex]::Match((Get-Content $file -Raw), $pattern).Groups[1].Value
        Assert ([bool]$task) 'the fixture must use its own task name'
        $file2 = "$other\bin64\CDAL\update-data.ps1"
        [regex]::Replace((Get-Content $file2 -Raw), $pattern, "`$`$taskName = `"$task`"") | Set-Content $file2 -Encoding UTF8
        $there = { $ErrorActionPreference = 'Continue'; & schtasks.exe /Query /TN $task 2>$null | Out-Null; $LASTEXITCODE -eq 0 }
        Run $g @('-Install')
        Assert ($result.reason -eq 'auto-update-on' -and (& $there)) 'turning the automatic update on in a folder with a space'
        $xml = [Net.WebUtility]::HtmlDecode((& schtasks.exe /Query /TN $task /XML | Out-String))
        Assert ($xml.Contains("-File `"$file`" -Quiet -GameDir `"$g`"")) "the task must keep the quotes around its paths: $xml"
        Run $other @('-UninstallCdal', '-Yes')
        Assert ($result.status -eq 'done' -and (& $there)) 'uninstalling must leave another game folder''s task'
        # The folder given with a backslash at its end still names the same task.
        $cwd = [Environment]::CurrentDirectory
        Push-Location
        try { $script:text = (& $file -GameDir "$g\" -NoPause -UninstallCdal -Yes 6>&1 | Out-String) } finally { Pop-Location; [Environment]::CurrentDirectory = $cwd }
        Assert ($LASTEXITCODE -eq 0 -and -not (& $there)) 'uninstalling must remove its own task'
    } finally {
        $root = $long
        if ($task) { & { $ErrorActionPreference = 'Continue'; & schtasks.exe /Delete /TN $task /F 2>$null | Out-Null } }
        Remove-Item -LiteralPath $short -Recurse -Force -ErrorAction SilentlyContinue
    }
    Write-Host 'PASS: automatic updates turn on in a folder with a space, and uninstalling removes only its own task'

    # A path with letters outside ASCII survives the progress lines.
    $g = New-Game ('J' + [char]0xE4 + 'ger ' + [char]0x30B2)
    Remove-Item -LiteralPath "$g\bin64\cdal.dll"
    $lockPath = "$g\bin64\CDAL\update-data.ps1"
    $lock = [IO.File]::Open($lockPath, 'Open', 'Read', 'Read')   # readable, so it runs, but it can't be moved
    try { Run $g @('-UninstallCdal', '-Yes') } finally { $lock.Dispose() }
    Assert ($code -eq 3 -and $result.reason -eq 'remove-failed' -and (Test-Path -LiteralPath $lockPath)) 'a file in use in a folder with special letters'
    Assert (-not [regex]::IsMatch(($text -split "`n" | Where-Object { $_ -like 'CDAL-PROGRESS*' }) -join '', '[^\x20-\x7e\r]')) 'progress lines must be ASCII'
    Write-Host 'PASS: progress lines'
} finally {
    foreach ($n in 'CDAL_TEST_RUNNING', 'CDAL_TEST_BADHASH', 'CDAL_TEST_PENDING', 'CDAL_NO_NOTIFICATIONS') { [Environment]::SetEnvironmentVariable($n, $null) }
    Remove-Item -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue
}
exit 0   # the last run above ends with an expected 3
