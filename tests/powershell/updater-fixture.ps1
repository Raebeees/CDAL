# Give the fake game its own process name. On a shared runner the real
# game's path may be unreadable, and the updater must refuse that case.
param([Parameter(Mandatory = $true)][string]$GameDir)
$ErrorActionPreference = 'Stop'
$tools = Join-Path $PSScriptRoot '..\..\tools'
$name = 'CDALTest' + [guid]::NewGuid().ToString('N')
$exe = Join-Path $GameDir "bin64\$name.exe"
Copy-Item -LiteralPath "$env:WINDIR\System32\notepad.exe" -Destination $exe
Copy-Item -LiteralPath "$tools\Update CDAL.cmd" -Destination $GameDir
# Only substitute the executable and process names in the temporary copy.
# Both the data install and the release install still check running processes.
$source = Get-Content -LiteralPath "$tools\update-data.ps1" -Raw
$source = $source.Replace('"CrimsonDesert.exe"', ('"{0}.exe"' -f $name))
$source = $source.Replace('"CrimsonDesert"', ('"{0}"' -f $name))
# Its own task name too: uninstalling must never touch this PC's real automatic update.
$source = $source.Replace('"CDAL data update"', ('"{0}"' -f $name))
Set-Content -LiteralPath "$GameDir\update-data.ps1" -Value $source -Encoding UTF8
$exe
