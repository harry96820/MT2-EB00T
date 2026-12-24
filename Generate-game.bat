@echo off
setlocal
echo ============================================
echo   OpenWMMT-PSP Local Data Generator
echo   (Zero game data is included in this repo)
echo ============================================
echo.
set /p SRC="Drag your extracted WMMT1 folder (or assets folder) here and press Enter: "
set SRC=%SRC:"=%

if not exist "%SRC%" (
    echo [ERROR] Folder not found: "%SRC%"
    pause
    exit /b 1
)

mkdir "output\PSP\GAME\OpenWMMT\data\cars" 2>nul
mkdir "output\PSP\GAME\OpenWMMT\data\tracks" 2>nul

echo [1/2] Scanning game folder into manifest.json...
python tools\inspect_chihiro.py "%SRC%" --out "output\manifest.json"

echo [2/2] Converting any .obj or .glb car meshes found inside "%SRC%"...
for %%F in ("%SRC%\s30.glb" "%SRC%\s30.obj") do if exist "%%~F" python tools\bzm_format.py "%%~F" "output\PSP\GAME\OpenWMMT\data\cars\s30.bzm" --color 45,118,225
for %%F in ("%SRC%\fd3s.glb" "%SRC%\fd3s.obj") do if exist "%%~F" python tools\bzm_format.py "%%~F" "output\PSP\GAME\OpenWMMT\data\cars\fd3s.bzm" --color 220,54,54
for %%F in ("%SRC%\bnr32.glb" "%SRC%\bnr32.obj") do if exist "%%~F" python tools\bzm_format.py "%%~F" "output\PSP\GAME\OpenWMMT\data\cars\bnr32.bzm" --color 62,68,82
for %%F in ("%SRC%\z33.glb" "%SRC%\z33.obj") do if exist "%%~F" python tools\bzm_format.py "%%~F" "output\PSP\GAME\OpenWMMT\data\cars\z33.bzm" --color 24,28,36
for %%F in ("%SRC%\traffic.glb" "%SRC%\traffic.obj") do if exist "%%~F" python tools\bzm_format.py "%%~F" "output\PSP\GAME\OpenWMMT\data\cars\traffic.bzm" --color 185,190,200

echo.
echo Done! Copy EBOOT.PBP (from GitHub Releases/Actions) into:
echo   output\PSP\GAME\OpenWMMT\
echo Then drop PSP\GAME\OpenWMMT\ onto your PSP Memory Stick or PPSSPP folder.
pause
