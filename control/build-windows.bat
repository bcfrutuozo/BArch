@echo off
rem Builds BArch Control on Windows: control\build\windows\dist\barch-control.exe, with Qt next to it.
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
tasklist /fi "imagename eq barch-lightsd.exe" | find /i "barch-lightsd.exe" >nul && set LIGHTS=1
if defined LIGHTS (taskkill /f /im barch-lightsd.exe >nul & ping -n 2 127.0.0.1 >nul)
copy /y build\windows\barch-control.exe build\windows\dist\ >nul || (echo error: close BArch Control first & exit /b 1)
copy /y build\windows\barch-gpu.exe build\windows\dist\ >nul || exit /b 1
copy /y build\windows\barch-lightsd.exe build\windows\dist\ >nul || (echo error: barch-lightsd.exe is in use & exit /b 1)
set REPORT=
tasklist /fi "imagename eq barch-reportd.exe" | find /i "barch-reportd.exe" >nul && set REPORT=1
if defined REPORT (taskkill /f /im barch-reportd.exe >nul & ping -n 2 127.0.0.1 >nul)
copy /y build\windows\barch-reportd.exe build\windows\dist\ >nul || (echo error: barch-reportd.exe is in use & exit /b 1)
set THEME=
tasklist /fi "imagename eq barch-theme.exe" | find /i "barch-theme.exe" >nul && set THEME=1
if defined THEME (taskkill /f /im barch-theme.exe >nul & ping -n 2 127.0.0.1 >nul)
copy /y build\windows\barch-theme.exe build\windows\dist\ >nul || (echo error: barch-theme.exe is in use & exit /b 1)
set CLAUDE=
tasklist /fi "imagename eq barch-claude.exe" | find /i "barch-claude.exe" >nul && set CLAUDE=1
if defined CLAUDE (taskkill /f /im barch-claude.exe >nul & ping -n 2 127.0.0.1 >nul)
copy /y build\windows\barch-claude.exe build\windows\dist\ >nul || (echo error: barch-claude.exe is in use & exit /b 1)
C:\Qt\6.10.3\msvc2022_64\bin\windeployqt.exe --release --no-translations --no-system-d3d-compiler --no-opengl-sw --qmldir qml --qmldir ..\quickshell\.config\quickshell\torrents --qmldir ..\quickshell\.config\quickshell\ui build\windows\dist\barch-control.exe || exit /b 1
rem barch-claude: the same Qt next to it, plus Widgets (its tray icon)
C:\Qt\6.10.3\msvc2022_64\bin\windeployqt.exe --release --no-translations --no-system-d3d-compiler --no-opengl-sw --qmldir qml\claude build\windows\dist\barch-claude.exe || exit /b 1
rem the Start menu entry for BArch Control (rewritten each build: follows the repo wherever it is)
powershell -NoProfile -Command "$s=(New-Object -ComObject WScript.Shell).CreateShortcut([Environment]::GetFolderPath('Programs')+'\BArch Control.lnk'); $s.TargetPath='%~dp0build\windows\dist\barch-control.exe'; $s.WorkingDirectory='%~dp0build\windows\dist'; $s.Description='BArch Control'; $s.Save()" || exit /b 1
if defined LIGHTS start "" build\windows\dist\barch-lightsd.exe
rem through Explorer: not elevated even when this is
if defined REPORT explorer.exe "%~dp0build\windows\dist\barch-reportd.exe"
if defined THEME explorer.exe "%~dp0build\windows\dist\barch-theme.exe"
if defined CLAUDE explorer.exe "%~dp0build\windows\dist\barch-claude.exe"
exit /b 0
