# install.sh for Windows: copies the collector to the NAS over the appdata share. The same files in the same
# places; the Unraid steps (root, the container) are the ones install.sh and README.md give.
#
#   .\install-windows.ps1 [-Firewalls] [-AppData \\nasfrutuozo\appdata] [-Stage \\nasfrutuozo\temporary\barch-collector-s6]
#
# -Firewalls also copies pfsense.json: only after the NAS's address is in each pfSense's REST API access list.
# Run install.sh's tests first on a machine with Python (scripts/check.sh does); there is none on this one.
param(
    [switch]$Firewalls,
    [string]$AppData = '\\nasfrutuozo\appdata',
    [string]$Stage = '\\nasfrutuozo\temporary\barch-collector-s6',
    [string]$Url = 'http://100.100.0.10:8341',
    [string]$ConfDir = (Join-Path $HOME '.config\barch')
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path (Split-Path $PSScriptRoot)
$utf8 = New-Object Text.UTF8Encoding $false
function Write-Text($path, $text) { [IO.File]::WriteAllText($path, ($text -replace "`r`n", "`n"), $utf8) }
function Copy-Text($from, $to) { Write-Text $to ([IO.File]::ReadAllText($from)) }          # LF, whatever git did here

if (-not (Test-Path -LiteralPath $AppData)) { throw "$AppData not found" }
$dst = Join-Path $AppData 'barch-collector'
$app = Join-Path $dst 'app'
New-Item -ItemType Directory -Force $app | Out-Null

# each folder is made whole next to the old one, then takes its place
$new = @{ barch_collector = Join-Path $app 'barch_collector.new'; agent = Join-Path $app 'agent.new' }
foreach ($d in $new.Values) {
    if (Test-Path -LiteralPath $d) { Remove-Item -LiteralPath $d -Recurse -Force }
    New-Item -ItemType Directory $d | Out-Null
}
Get-ChildItem (Join-Path $PSScriptRoot 'barch_collector') -Filter *.py | ForEach-Object { Copy-Text $_.FullName (Join-Path $new.barch_collector $_.Name) }
foreach ($f in 'nas.py', 'pfsense.py') { Copy-Text (Join-Path $repo "agent\$f") (Join-Path $new.agent $f) }
New-Item -ItemType Directory (Join-Path $new.agent 'certs') | Out-Null
Get-ChildItem (Join-Path $repo 'agent\certs') -File | ForEach-Object { Copy-Item -LiteralPath $_.FullName (Join-Path $new.agent 'certs') }
$stamp = Get-Date -Format yyyyMMddHHmmss
foreach ($name in 'barch_collector', 'agent') {
    $cur = Join-Path $app $name
    $old = Join-Path $app ".old-$name-$stamp"
    if (Test-Path -LiteralPath $cur) { Move-Item -LiteralPath $cur $old }
    Move-Item -LiteralPath $new[$name] $cur
    if (Test-Path -LiteralPath $old) {
        try { Remove-Item -LiteralPath $old -Recurse -Force } catch { "note: $old could not be removed from here; harmless" }
    }
}
"collector: app copied to $app"

$config = Join-Path $dst 'config.json'
if (-not (Test-Path -LiteralPath $config)) { Copy-Text (Join-Path $PSScriptRoot 'deploy\config.example.json') $config; 'collector: config.json created' }

$secrets = Join-Path $dst 'secrets.json'
$client = Join-Path $ConfDir 'collector.json'
$token = ''
if (-not (Test-Path -LiteralPath $secrets)) {
    $bytes = New-Object byte[] 32
    $rng = [Security.Cryptography.RandomNumberGenerator]::Create()
    $rng.GetBytes($bytes); $rng.Dispose()
    $token = [Convert]::ToBase64String($bytes).TrimEnd('=').Replace('+', '-').Replace('/', '_')
    Write-Text $secrets ((@{ token = $token } | ConvertTo-Json) + "`n")
    'collector: secrets.json created'
} else {
    try { $token = [string]([IO.File]::ReadAllText($secrets) | ConvertFrom-Json).token } catch { $token = '' }
}
if ($token) {
    New-Item -ItemType Directory -Force $ConfDir | Out-Null
    Write-Text $client ((@{ url = $Url; token = $token } | ConvertTo-Json) + "`n")
    "collector: $client knows the API (Linux needs the same file)"
} else {
    if (Test-Path -LiteralPath $client) { $token = [string]([IO.File]::ReadAllText($client) | ConvertFrom-Json).token }
    'collector: secrets.json is not readable from here (owned by the container user): collector.json left as it is'
}

$keys = @('nas.json')
if ($Firewalls) { $keys += 'pfsense.json' }
foreach ($f in $keys) {
    $from = Join-Path $ConfDir $f
    $to = Join-Path $dst $f
    if (-not (Test-Path -LiteralPath $from)) { "collector: no $from" }
    elseif ($f -eq 'nas.json' -and (Test-Path -LiteralPath $to)) { "collector: $f is already there" }
    else { try { Copy-Text $from $to; "collector: $f copied" } catch { "collector: $f belongs to the container: replace it as root" } }
}

foreach ($f in 'custom-cont-init.d\50-collector-packages', 'custom-services.d\collector') {
    $to = Join-Path $Stage $f
    New-Item -ItemType Directory -Force (Split-Path $to) | Out-Null
    Copy-Text (Join-Path $PSScriptRoot "deploy\$f") $to
}
"collector: s6 scripts staged in $Stage"

if ($token) {
    try {
        Invoke-RestMethod -Method Post -Uri "$Url/api/restart" -Headers @{ 'X-Barch-Token' = $token } -TimeoutSec 10 | Out-Null
        'collector: restarted with the new code'
    } catch { 'collector: not running yet: the container steps are the ones at the end of install.sh' }
}
