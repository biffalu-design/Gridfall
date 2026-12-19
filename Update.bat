@echo off
setlocal

rem Run from a temporary copy, because pulling may replace this very file mid-run.
if /i not "%~1"=="--from-temp" (
    copy /y "%~f0" "%TEMP%\gridfall_update.bat" >nul
    call "%TEMP%\gridfall_update.bat" --from-temp "%~dp0"
    exit /b
)
cd /d "%~2"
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

rem Check the Data CSVs for broken rows (uses the Python that ships with Unreal). Never blocks the update.
set "UE_PYTHON=%UE_ROOT%\Engine\Binaries\ThirdParty\Python3\Win64\python.exe"
if exist "%UE_PYTHON%" (
    echo.
    echo [1b] Checking the Data CSVs...
    "%UE_PYTHON%" "%CD%\Tools\CheckData.py"
    if errorlevel 1 (
        echo.
        echo Fix the rows above in Excel, or send Claude a screenshot. Press a key to carry on with the update anyway.
        pause
    )
)

echo.
echo [2/3] Compiling. This can take a few minutes...
call "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" GridfallEditor Win64 Development -Project="%CD%\Gridfall.uproject" -WaitMutex
if errorlevel 1 (
    echo.
    echo The build failed. Take a screenshot of the errors above and send it to Claude.
    pause
    exit /b 1
)

rem Create editor assets (materials) when Tools\AssetsVersion.txt changes.
set "WANT_ASSETS="
set "HAVE_ASSETS="
if exist "Tools\AssetsVersion.txt" set /p WANT_ASSETS=<"Tools\AssetsVersion.txt"
if exist "Saved\GridfallAssets.version" set /p HAVE_ASSETS=<"Saved\GridfallAssets.version"
if not "%WANT_ASSETS%"=="%HAVE_ASSETS%" (
    echo.
    echo [2b] Creating materials. This runs only when they change...
    "%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Gridfall.uproject" -run=pythonscript -script="%CD%\Tools\CreateAssets.py" -AllowCommandletRendering -unattended -nop4 -nosplash
    set "ASSETS_RAN=1"
)
set "HAVE_ASSETS="
if exist "Saved\GridfallAssets.version" set /p HAVE_ASSETS=<"Saved\GridfallAssets.version"
if defined ASSETS_RAN if not "%WANT_ASSETS%"=="%HAVE_ASSETS%" (
    echo.
    echo Creating materials failed. The game still works with plain colors.
    echo Send Claude the file Saved\Logs\Gridfall.log or a screenshot of the messages above.
    pause
)

rem Import new or changed FBX files from the Models folder (only when something there changed).
set "WANT_MODELS=none"
set "HAVE_MODELS="
if exist "Models" for /f "usebackq delims=" %%H in (`powershell -NoProfile -Command "$f = Get-ChildItem -Path 'Models' -Recurse -File -Filter '*.fbx' | Sort-Object FullName | ForEach-Object { $_.FullName + ':' + $_.Length + ':' + $_.LastWriteTimeUtc.Ticks }; if ($f) { [BitConverter]::ToString([Security.Cryptography.SHA1]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes(($f -join ';')))) } else { 'none' }"`) do set "WANT_MODELS=%%H"
if exist "Saved\GridfallModels.version" set /p HAVE_MODELS=<"Saved\GridfallModels.version"
if not "%WANT_MODELS%"=="none" if not "%WANT_MODELS%"=="%HAVE_MODELS%" (
    echo.
    echo [2c] Importing new or changed models. This runs only when they change...
    "%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Gridfall.uproject" -run=pythonscript -script="%CD%\Tools\ImportModels.py" -AllowCommandletRendering -unattended -nop4 -nosplash
    if exist "Saved\GridfallModels.failed" (
        echo.
        echo Importing models failed. Units keep their placeholder models.
        echo Send Claude a screenshot of the messages above.
        pause
    ) else (
        if not exist "Saved" mkdir "Saved"
        >"Saved\GridfallModels.version" echo %WANT_MODELS%
    )
)

echo.
echo [3/3] Opening the editor...
start "" "%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe" "%CD%\Gridfall.uproject"
exit /b 0
