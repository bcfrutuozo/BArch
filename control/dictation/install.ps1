# Builds Dictation, installs it in C:\Program Files\Dictation and starts it elevated at every logon, with no UAC prompt
# (scheduled task "Dictation"). Run it as administrator; again after changing the code. Needs the .NET SDK (10 or later).
# It is in Program Files because it runs elevated: anything in a folder the user can write to could be replaced.
# The first run downloads whisper.cpp (CUDA) and the model, both checked against the hashes below.
$ErrorActionPreference = 'Stop'
$whisperUrl = 'https://github.com/ggml-org/whisper.cpp/releases/download/b5907/whisper-bin-win-cuda-12.4.0-x64.zip'   # 1.9.6
$whisperSha = '34f872ce724ca1ff0a4afca481853e5ee74250f8cb22153e499f953562846039'
$modelName = 'ggml-large-v3-turbo-q5_0.bin'
$modelUrl = "https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/$modelName"
$modelSha = '394221709cd5ad1f40c46e6031ca61bce88931e6e088c188294c6d5a55ffa7e2'

# downloads to $file only what has that hash
function Get-Checked($url, $sha, $file) {
    $part = "$file.part"
    & "$env:SystemRoot\System32\curl.exe" -fL --retry 3 -o $part $url
    if ($LASTEXITCODE -ne 0) { throw "download failed: $url" }
    if ((Get-FileHash $part -Algorithm SHA256).Hash -ne $sha) { Remove-Item $part; throw "wrong hash: $url" }
    Move-Item $part $file -Force
}

# the server and the libraries it loads, out of the release's zip; $dir appears only when complete
function Expand-Whisper($zip, $dir) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $new = "$dir.new"
    if (Test-Path $new) { Remove-Item $new -Recurse -Force }
    New-Item -ItemType Directory -Force $new | Out-Null
    $z = [IO.Compression.ZipFile]::OpenRead($zip)
    try {
        foreach ($e in $z.Entries) {
            if ($e.Name -match '^(whisper-server\.exe|whisper-cli\.exe|whisper\.dll|ggml.*\.dll|cu(blas|blasLt|dart)64_.*\.dll|nv(blas|rtc).*\.dll)$') {
                [IO.Compression.ZipFileExtensions]::ExtractToFile($e, (Join-Path $new $e.Name))
            }
        }
    }
    finally { $z.Dispose() }
    if (-not (Test-Path (Join-Path $new 'whisper-server.exe'))) { throw 'whisper-server.exe is not in the zip' }
    if (Test-Path $dir) { Remove-Item $dir -Recurse -Force }
    Move-Item $new $dir
}

$target = Join-Path $env:ProgramFiles 'Dictation'
$data = Join-Path $env:LOCALAPPDATA 'Dictation'
$user = [Security.Principal.WindowsIdentity]::GetCurrent()
if (-not ([Security.Principal.WindowsPrincipal]$user).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { throw 'Run as administrator.' }

# its own folder: the running app may be holding bin
$built = Join-Path $PSScriptRoot 'obj\install'
& dotnet build (Join-Path $PSScriptRoot 'Dictation.csproj') -c Release -r win-x64 --self-contained false -v quiet -nologo -o $built
if ($LASTEXITCODE -ne 0) { throw 'build failed' }

# what is missing comes down before the running app stops; the zip goes straight to the protected folder
New-Item -ItemType Directory -Force $target, (Join-Path $data 'models') | Out-Null
$whisper = Join-Path $target 'whisper'
if (-not (Test-Path (Join-Path $whisper 'whisper-server.exe'))) {
    $zip = Join-Path $target 'whisper.zip'
    Get-Checked $whisperUrl $whisperSha $zip
    Expand-Whisper $zip $whisper
    Remove-Item $zip
}
$model = Join-Path $data "models\$modelName"
if (-not (Test-Path $model)) { Get-Checked $modelUrl $modelSha $model }

Get-Process Dictation, whisper-server -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep 2
Copy-Item (Join-Path $built '*') $target -Recurse -Force
# owned by Administrators, with only what Program Files grants (an owner could always change the permissions)
& icacls.exe $target /setowner '*S-1-5-32-544' /T /C /Q | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'icacls /setowner failed' }
& icacls.exe $target /reset /T /C /Q | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'icacls /reset failed' }

$action = New-ScheduledTaskAction -Execute (Join-Path $target 'Dictation.exe') -WorkingDirectory $target
$trigger = New-ScheduledTaskTrigger -AtLogOn -User $user.Name
$principal = New-ScheduledTaskPrincipal -UserId $user.Name -LogonType Interactive -RunLevel Highest
# priority 4: a task's default, 7, is below normal
$settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit ([TimeSpan]::Zero) -MultipleInstances IgnoreNew -Priority 4
Register-ScheduledTask -TaskName 'Dictation' -Action $action -Trigger $trigger -Principal $principal -Settings $settings -Force | Out-Null
Remove-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name Dictation -ErrorAction SilentlyContinue
Start-ScheduledTask -TaskName 'Dictation'
