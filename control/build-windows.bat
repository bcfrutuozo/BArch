@echo off
rem Builds BArch Control, Files, Monitor and the Armory on Windows: barch-control.exe, barch-files.exe, barch-monitor.exe and barch-armory.exe in control\build\windows\dist, with Qt next to them.
rem The lights service is stopped while its file is replaced, and started again. Close the app first.
setlocal
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -property installationPath`) do set "VS=%%i"
if not defined VS (echo Visual Studio with C++ not found & exit /b 1)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cd /d "%~dp0"
cmake --preset windows || exit /b 1
cmake --build --preset windows || exit /b 1
if not exist build\windows\dist mkdir build\windows\dist
set LIGHTS=
tasklist /fi "imagename eq barch-lightsd.exe" | "%SystemRoot%\System32\find.exe" /i "barch-lightsd.exe" >nul && set LIGHTS=1
rem through its task when it has one: elevated, so taskkill alone would need this to be elevated too
if defined LIGHTS (schtasks /end /tn "BArch Lights" >nul 2>&1 & taskkill /f /im barch-lightsd.exe >nul 2>&1 & ping -n 2 127.0.0.1 >nul)
copy /y build\windows\barch-control.exe build\windows\dist\ >nul || (echo error: close BArch Control first & exit /b 1)
copy /y build\windows\barch-armory.exe build\windows\dist\ >nul || (echo error: close the Armory first & exit /b 1)
copy /y build\windows\barch-files.exe build\windows\dist\ >nul || (echo error: close BArch Files first & exit /b 1)
copy /y build\windows\barch-monitor.exe build\windows\dist\ >nul || (echo error: close BArch Monitor first & exit /b 1)
copy /y build\windows\barch-gpu.exe build\windows\dist\ >nul || exit /b 1
copy /y build\windows\barch-lightsd.exe build\windows\dist\ >nul || (echo error: barch-lightsd.exe is in use & exit /b 1)
rem PawnIO's signed modules, which barch-lightsd loads for the memory's lights and the processor's temperature (LGPL, not kept in the repo)
set MODULES=
for %%m in (SmbusPIIX4 AMDFamily17) do if not exist build\windows\dist\%%m.bin set MODULES=1
if defined MODULES powershell -NoProfile -Command "$ErrorActionPreference='Stop'; $z=Join-Path $env:TEMP 'pawnio-modules.zip'; Invoke-WebRequest -UseBasicParsing 'https://github.com/namazso/PawnIO.Modules/releases/download/0.2.12/release_0_2_12.zip' -OutFile $z; if ((Get-FileHash $z -Algorithm SHA256).Hash -ne '09698897CE19B92F1043A2E322CFCF0B1FE823E0B576971B178A65244FB0AF9D') { throw 'unexpected PawnIO modules archive' }; $d=Join-Path $env:TEMP 'pawnio-modules'; Expand-Archive $z $d -Force; foreach ($m in 'SmbusPIIX4.bin', 'AMDFamily17.bin') { Copy-Item (Join-Path $d $m) ('build\windows\dist\' + $m) }; Remove-Item $z, $d -Recurse -Force" || (echo error: could not fetch PawnIO's modules & exit /b 1)
set REPORT=
tasklist /fi "imagename eq barch-reportd.exe" | "%SystemRoot%\System32\find.exe" /i "barch-reportd.exe" >nul && set REPORT=1
if defined REPORT (taskkill /f /im barch-reportd.exe >nul & ping -n 2 127.0.0.1 >nul)
copy /y build\windows\barch-reportd.exe build\windows\dist\ >nul || (echo error: barch-reportd.exe is in use & exit /b 1)
set THEME=
tasklist /fi "imagename eq barch-theme.exe" | "%SystemRoot%\System32\find.exe" /i "barch-theme.exe" >nul && set THEME=1
if defined THEME (taskkill /f /im barch-theme.exe >nul & ping -n 2 127.0.0.1 >nul)
copy /y build\windows\barch-theme.exe build\windows\dist\ >nul || (echo error: barch-theme.exe is in use & exit /b 1)
set CLAUDE=
tasklist /fi "imagename eq barch-claude.exe" | "%SystemRoot%\System32\find.exe" /i "barch-claude.exe" >nul && set CLAUDE=1
if defined CLAUDE (taskkill /f /im barch-claude.exe >nul & ping -n 2 127.0.0.1 >nul)
copy /y build\windows\barch-claude.exe build\windows\dist\ >nul || (echo error: barch-claude.exe is in use & exit /b 1)
set INBOX=
tasklist /fi "imagename eq barch-inbox.exe" | "%SystemRoot%\System32\find.exe" /i "barch-inbox.exe" >nul && set INBOX=1
if defined INBOX (taskkill /f /im barch-inbox.exe >nul & ping -n 2 127.0.0.1 >nul)
copy /y build\windows\barch-inbox.exe build\windows\dist\ >nul || (echo error: barch-inbox.exe is in use & exit /b 1)
C:\Qt\6.10.3\msvc2022_64\bin\windeployqt.exe --release --no-translations --no-system-d3d-compiler --no-opengl-sw --qmldir qml --qmldir ..\quickshell\.config\quickshell\torrents --qmldir ..\quickshell\.config\quickshell\music --qmldir ..\quickshell\.config\quickshell\video --qmldir ..\quickshell\.config\quickshell\ui build\windows\dist\barch-control.exe || exit /b 1
C:\Qt\6.10.3\msvc2022_64\bin\windeployqt.exe --release --no-translations --no-system-d3d-compiler --no-opengl-sw --qmldir qml\armory --qmldir ..\quickshell\.config\quickshell\armory --qmldir ..\quickshell\.config\quickshell\ui build\windows\dist\barch-armory.exe || exit /b 1
C:\Qt\6.10.3\msvc2022_64\bin\windeployqt.exe --release --no-translations --no-system-d3d-compiler --no-opengl-sw --qmldir qml\files --qmldir ..\quickshell\.config\quickshell\ui build\windows\dist\barch-files.exe || exit /b 1
C:\Qt\6.10.3\msvc2022_64\bin\windeployqt.exe --release --no-translations --no-system-d3d-compiler --no-opengl-sw --qmldir qml\monitor --qmldir ..\quickshell\.config\quickshell\ui build\windows\dist\barch-monitor.exe || exit /b 1
rem barch-claude: the same Qt next to it, plus Widgets (its tray icon)
C:\Qt\6.10.3\msvc2022_64\bin\windeployqt.exe --release --no-translations --no-system-d3d-compiler --no-opengl-sw --qmldir qml\claude build\windows\dist\barch-claude.exe || exit /b 1
rem the lock screen's screensaver: on the screen now, it keeps its old file until the next build ("barch-saver --on" makes it Windows' screensaver)
copy /y build\windows\barch-saver.exe build\windows\dist\ >nul || exit /b 1
copy /y build\windows\barch-saver.exe build\windows\dist\barch-saver.scr >nul || echo warning: barch-saver.scr is in use and was not replaced
C:\Qt\6.10.3\msvc2022_64\bin\windeployqt.exe --release --no-translations --no-system-d3d-compiler --no-opengl-sw --qmldir qml\saver --qmldir ..\quickshell\.config\quickshell\lock build\windows\dist\barch-saver.exe || exit /b 1
rem SimulationCraft for the Armory (agent\wow_simc.py): its newest source, built only when it changed; the rest works without it
python -X utf8 ..\agent\wow_simc.py update || echo warning: SimulationCraft was not built, the Armory's Simulation tab stays off
rem the Start menu entries for BArch Control, Files, Monitor and the Armory (rewritten each build: follows the repo wherever it is)
powershell -NoProfile -Command "$s=(New-Object -ComObject WScript.Shell).CreateShortcut([Environment]::GetFolderPath('Programs')+'\BArch Control.lnk'); $s.TargetPath='%~dp0build\windows\dist\barch-control.exe'; $s.WorkingDirectory='%~dp0build\windows\dist'; $s.Description='BArch Control'; $s.Save()" || exit /b 1
powershell -NoProfile -Command "$s=(New-Object -ComObject WScript.Shell).CreateShortcut([Environment]::GetFolderPath('Programs')+'\WoW Armory.lnk'); $s.TargetPath='%~dp0build\windows\dist\barch-armory.exe'; $s.WorkingDirectory='%~dp0build\windows\dist'; $s.Description='WoW Armory'; $s.Save()" || exit /b 1
powershell -NoProfile -Command "$s=(New-Object -ComObject WScript.Shell).CreateShortcut([Environment]::GetFolderPath('Programs')+'\BArch Files.lnk'); $s.TargetPath='%~dp0build\windows\dist\barch-files.exe'; $s.WorkingDirectory='%~dp0build\windows\dist'; $s.Description='BArch Files'; $s.Save()" || exit /b 1
powershell -NoProfile -Command "$s=(New-Object -ComObject WScript.Shell).CreateShortcut([Environment]::GetFolderPath('Programs')+'\BArch Monitor.lnk'); $s.TargetPath='%~dp0build\windows\dist\barch-monitor.exe'; $s.WorkingDirectory='%~dp0build\windows\dist'; $s.Description='BArch Monitor'; $s.Save()" || exit /b 1
powershell -NoProfile -Command "$s=(New-Object -ComObject WScript.Shell).CreateShortcut([Environment]::GetFolderPath('Programs')+'\BArch Lock.lnk'); $s.TargetPath='%~dp0build\windows\dist\barch-saver.exe'; $s.Arguments='--lock'; $s.Hotkey='CTRL+ALT+L'; $s.WorkingDirectory='%~dp0build\windows\dist'; $s.Description='BArch Lock'; $s.Save()" || exit /b 1
if defined LIGHTS (schtasks /run /tn "BArch Lights" >nul 2>&1 || start "" build\windows\dist\barch-lightsd.exe)
rem through Explorer: not elevated even when this is
if defined REPORT explorer.exe "%~dp0build\windows\dist\barch-reportd.exe"
if defined THEME explorer.exe "%~dp0build\windows\dist\barch-theme.exe"
if defined CLAUDE explorer.exe "%~dp0build\windows\dist\barch-claude.exe"
if defined INBOX explorer.exe "%~dp0build\windows\dist\barch-inbox.exe"
exit /b 0
