# Windows: has the system itself run scripts/autosync.sh at the logoff, as a logoff script of the local Group Policy
# (gpedit.msc, User Configuration, Windows Settings, Scripts). A program that is already open cannot do it: from the
# moment Windows asks the programs to close, whatever they start dies (0xc0000142, "bash.exe - Application Error").
# Windows waits for a logoff script and only then ends the session.
#   powershell -ExecutionPolicy Bypass -File scripts\windows-logoff.ps1 [-Remove]          as Administrator; again changes nothing
# Other scripts and policies stay as they are; gpt.ini as it was is kept in ~/.local/state/barch/gpt.ini.before.
param([switch]$Remove)
$ErrorActionPreference = 'Stop'
if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole('Administrators')) { throw 'This needs an Administrator.' }

$git = (Get-ItemProperty 'HKLM:\SOFTWARE\GitForWindows').InstallPath
$bash = Join-Path $git 'bin\bash.exe'
$sync = (Join-Path $PSScriptRoot 'autosync.sh').Replace('\', '/')
$policy = Join-Path $env:SystemRoot 'System32\GroupPolicy'
$ini = Join-Path $policy 'User\Scripts\scripts.ini'
$gpt = Join-Path $policy 'gpt.ini'

# ---- scripts.ini: [Logoff] 0CmdLine=, 0Parameters=, 1CmdLine=...; ours goes last
$sections = [ordered]@{}
$name = ''
if (Test-Path $ini) {
    foreach ($line in Get-Content $ini -Force) {
        if ($line -match '^\s*\[(.+)\]\s*$') { $name = $Matches[1]; $sections[$name] = @() }
        elseif ($name -and $line -match '^(\d+)(CmdLine|Parameters)=(.*)$') { $sections[$name] += , @([int]$Matches[1], $Matches[2], $Matches[3]) }
    }
}
$others = @()
if ($sections.Contains('Logoff')) {
    foreach ($n in $sections['Logoff'] | ForEach-Object { $_[0] } | Sort-Object -Unique) {
        $c = ($sections['Logoff'] | Where-Object { $_[0] -eq $n -and $_[1] -eq 'CmdLine' } | Select-Object -First 1)
        $p = ($sections['Logoff'] | Where-Object { $_[0] -eq $n -and $_[1] -eq 'Parameters' } | Select-Object -First 1)
        $entry = [pscustomobject]@{ Command = if ($c) { $c[2] } else { '' }; Parameters = if ($p) { $p[2] } else { '' } }
        if ($entry.Parameters -notmatch 'autosync\.sh') { $others += $entry }
    }
}
$logoff = @($others)
if (-not $Remove) { $logoff += [pscustomobject]@{ Command = $bash; Parameters = "`"$sync`" logoff" } }

$text = @('')
foreach ($s in $sections.Keys) {
    if ($s -eq 'Logoff') { continue }
    $text += "[$s]"
    foreach ($e in $sections[$s]) { $text += "$($e[0])$($e[1])=$($e[2])" }
}
if ($logoff.Count) {
    $text += '[Logoff]'
    for ($i = 0; $i -lt $logoff.Count; $i++) { $text += "${i}CmdLine=$($logoff[$i].Command)"; $text += "${i}Parameters=$($logoff[$i].Parameters)" }
}
New-Item -ItemType Directory -Force (Split-Path $ini), (Join-Path $policy 'User\Scripts\Logoff'), (Join-Path $policy 'User\Scripts\Logon') | Out-Null
if (Test-Path $ini) { (Get-Item $ini -Force).Attributes = 'Normal' }
$text | Set-Content $ini -Encoding Unicode
(Get-Item $ini -Force).Attributes = 'Hidden'

# ---- gpt.ini: the scripts' extension on the user's side, and a new version or Windows does not look again
$extension = '[{42B5FAAE-6536-11D2-AE5A-0000F87571E3}{40B66650-4972-11D1-A7CA-0000F87571E3}]'
$lines = @(if (Test-Path $gpt) { Get-Content $gpt } else { '[General]' })
$state = Join-Path $env:USERPROFILE '.local\state\barch'
New-Item -ItemType Directory -Force $state | Out-Null
if ((Test-Path $gpt) -and -not (Test-Path "$state\gpt.ini.before")) { Copy-Item $gpt "$state\gpt.ini.before" }
$had = ($lines | Where-Object { $_ -match '^gPCUserExtensionNames=' }) -replace '^gPCUserExtensionNames=', ''
$groups = @([regex]::Matches("$had", '\[[^\]]*\]') | ForEach-Object Value | Where-Object { $_ -notlike '*{42B5FAAE-6536-11D2-AE5A-0000F87571E3}*' })
if (($text | Where-Object { $_ })) { $groups += $extension }
$version = [uint32](($lines | Where-Object { $_ -match '^Version=' }) -replace '^Version=', '' | Select-Object -First 1)
$version += 65536          # the user's half is the high one
$keep = $lines | Where-Object { $_ -and $_ -notmatch '^(Version|gPCUserExtensionNames)=' }
@($keep) + "gPCUserExtensionNames=$(($groups | Sort-Object) -join '')" + "Version=$version" | Set-Content $gpt -Encoding ASCII

gpupdate.exe /target:user /force | Out-Null
$found = Get-ChildItem -Recurse 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Group Policy\Scripts\Logoff' -ErrorAction SilentlyContinue |
    Where-Object { $_.GetValue('Parameters') -match 'autosync\.sh' }
if ($Remove) { if ($found) { throw 'Windows still has the logoff script.' }; 'The logoff script is gone.' }
elseif ($found) { "At the logoff Windows runs: $bash $($logoff[-1].Parameters)" }
else { throw 'Windows did not take the logoff script (gpresult /r, gpedit.msc).' }
