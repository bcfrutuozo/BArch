@echo off
rem Builds and runs BArch Control's tests on Windows (scripts/check.sh runs it there): nothing is installed or stopped.
setlocal
rem from Git Bash, %ProgramFiles(x86)% does not arrive (bash cannot pass a name with parentheses)
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" set "VSWHERE=C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -property installationPath`) do set "VS=%%i"
if not defined VS (echo Visual Studio with C++ not found & exit /b 1)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cd /d "%~dp0"
cmake --preset windows >nul || exit /b 1
cmake --build --preset windows --target test_psu test_corsair test_nzxt test_msi test_ene test_dashboard test_binds test_report test_perf test_notices test_schedule test_traykeep test_gpu test_palette test_scenepick test_sections test_winlook test_claude test_update test_inbox test_mousestate test_settingsync test_files test_monitor test_deep || exit /b 1
ctest --test-dir build\windows --output-on-failure || exit /b 1
