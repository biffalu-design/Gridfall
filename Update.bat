@echo off
setlocal
cd /d "%~dp0"
title Gridfall update

rem ---- Gridfall one-click update -----------------------------------------
rem  1. Gets the latest code from GitHub
rem  2. Compiles it
rem  3. Opens the editor
rem If Unreal is installed somewhere unusual, set UE_ROOT before running.
rem -------------------------------------------------------------------------

tasklist /FI "IMAGENAME eq UnrealEditor.exe" 2>nul | find /I "UnrealEditor.exe" >nul
if not errorlevel 1 (
    echo The Unreal editor is still open. Close it, then run Update.bat again.
    pause
    exit /b 1
)

rem Find git: on the PATH, or the copy that ships with GitHub Desktop.
set "GIT="
where git >nul 2>nul
if not errorlevel 1 set "GIT=git"
if not defined GIT (
    for /d %%D in ("%LOCALAPPDATA%\GitHubDesktop\app-*") do (
        if exist "%%D\resources\app\git\cmd\git.exe" set "GIT=%%D\resources\app\git\cmd\git.exe"
    )
)

echo.
echo [1/3] Getting the latest code...
if defined GIT (
    "%GIT%" pull --ff-only
    if errorlevel 1 (
        echo.
        echo Could not get the latest code. Open GitHub Desktop to see what is blocking it,
        echo for example a changed file you can discard, then run Update.bat again.
        pause
        exit /b 1
    )
) else (
    echo Git was not found, so skipping this step. Pull in GitHub Desktop first.
)

if not defined UE_ROOT set "UE_ROOT=C:\Program Files\Epic Games\UE_5.9"
if not exist "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" (
    echo.
    echo Could not find Unreal Engine 5.9 at "%UE_ROOT%".
    echo Tell Claude where Unreal is installed.
    pause
    exit /b 1
)

echo.
echo [2/3] Compiling. This can take a few minutes...
call "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" GridfallEditor Win64 Development -Project="%~dp0Gridfall.uproject" -WaitMutex
if errorlevel 1 (
    echo.
    echo The build failed. Take a screenshot of the errors above and send it to Claude.
    pause
    exit /b 1
)

echo.
echo [3/3] Opening the editor...
start "" "%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0Gridfall.uproject"
exit /b 0
