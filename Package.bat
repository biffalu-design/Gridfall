@echo off
setlocal
cd /d "%~dp0"
title Gridfall package

rem ---- Gridfall one-click Windows package --------------------------------
rem  Builds a stand-alone copy of the game you can run (or zip up and share)
rem  without the editor. Output: Package\Windows\Gridfall.exe
rem  Run Update.bat first, so the code and generated materials are current.
rem  "Package.bat shipping" makes a Shipping build (no console, no debug text).
rem -------------------------------------------------------------------------

set "CONFIG=Development"
if /i "%~1"=="shipping" set "CONFIG=Shipping"

tasklist /FI "IMAGENAME eq UnrealEditor.exe" 2>nul | find /I "UnrealEditor.exe" >nul
if not errorlevel 1 (
    echo The Unreal editor is still open. Close it, then run Package.bat again.
    pause
    exit /b 1
)

if not exist "Content\Gridfall\Generated" (
    echo.
    echo The generated materials are missing. Run Update.bat once first, then Package.bat again.
    pause
    exit /b 1
)

rem Find Unreal Engine 5.9: UE_ROOT if set, then the registry, then the Epic launcher's install list.
if defined UE_ROOT if not exist "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" set "UE_ROOT="
if not defined UE_ROOT (
    for /f "skip=2 tokens=2,*" %%A in ('reg query "HKLM\SOFTWARE\EpicGames\Unreal Engine\5.9" /v InstalledDirectory 2^>nul') do set "UE_ROOT=%%B"
)
if defined UE_ROOT if not exist "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" set "UE_ROOT="
if not defined UE_ROOT (
    for /f "usebackq delims=" %%P in (`powershell -NoProfile -Command "$f = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'; if (Test-Path $f) { (Get-Content $f -Raw | ConvertFrom-Json).InstallationList | Where-Object { $_.AppName -eq 'UE_5.9' } | Select-Object -First 1 -ExpandProperty InstallLocation }"`) do set "UE_ROOT=%%P"
)
if defined UE_ROOT if not exist "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" set "UE_ROOT="
rem Common install folders.
for %%R in ("%USERPROFILE%\Epic Games\UE_5.9" "%ProgramFiles%\Epic Games\UE_5.9" "D:\Epic Games\UE_5.9" "D:\Program Files\Epic Games\UE_5.9") do (
    if not defined UE_ROOT if exist "%%~R\Engine\Build\BatchFiles\Build.bat" set "UE_ROOT=%%~R"
)
if not defined UE_ROOT (
    echo.
    echo Could not find Unreal Engine 5.9 automatically.
    echo In the Epic Games Launcher, go to Unreal Engine, Library, click the arrow on the 5.9 tile,
    echo choose Options, and tell Claude the install folder shown there.
    pause
    exit /b 1
)
echo Using Unreal Engine at "%UE_ROOT%"

echo.
echo [1/2] Building, cooking and packaging (%CONFIG%). The first time can take 30+ minutes...
if exist "Package\Windows" rmdir /s /q "Package\Windows"
call "%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun -project="%CD%\Gridfall.uproject" -noP4 -platform=Win64 -clientconfig=%CONFIG% -build -cook -stage -pak -archive -archivedirectory="%CD%\Package" -utf8output -unattended
if errorlevel 1 (
    echo.
    echo Packaging failed. Send Claude a screenshot of the errors above, or the newest log in
    echo "%APPDATA%\Unreal Engine\AutomationTool\Logs".
    pause
    exit /b 1
)

rem The game reads its tuning from the Data CSVs at start-up, so they ship next to it.
echo.
echo [2/2] Copying the Data folder...
set "GAME_DIR=Package\Windows\Gridfall"
if not exist "%GAME_DIR%" (
    echo Could not find "%GAME_DIR%". Send Claude a screenshot of this window.
    pause
    exit /b 1
)
robocopy "Data" "%GAME_DIR%\Data" *.csv *.md /E /NFL /NDL /NJH /NJS /NP >nul
if errorlevel 8 (
    echo Copying the Data folder failed.
    pause
    exit /b 1
)

echo.
echo Done. The game is in "%CD%\Package\Windows". Double-click Gridfall.exe to play.
echo To share it, zip the whole Package\Windows folder.
pause
exit /b 0
