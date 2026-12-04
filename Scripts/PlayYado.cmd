@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
set "MACAW_REPLAY="
set "MACAW_HUNTER_PREVIEW="
set "MACAW_HUNTER_TRACE="
set "MACAW_SCENE=Maps/DevLevel.masset"
if /i "%~1"=="Field" set "MACAW_SCENE=Maps/Field.masset"
if /i "%~1"=="BossArena" set "MACAW_SCENE=Maps/BossArena.masset"
if not "%~1"=="" if /i not "%~1"=="Field" if /i not "%~1"=="DevLevel" if /i not "%~1"=="BossArena" (
    echo Usage: PlayYado.cmd [DevLevel^|Field^|BossArena]
    exit /b 1
)
if not defined MACAW_HUNTER_CACHE set "MACAW_HUNTER_CACHE=LocalHunter"
if not exist "GTLWeek15Team3Game\Content\%MACAW_HUNTER_CACHE%\Hunter.masset" (
    echo Run python Scripts\HunterAssets.py from the project root first.
    exit /b 1
)
echo J combo / H thrust / K spirit / L sheathe / U foresight / I dodge
echo LMB combo / RMB thrust / MB4 spirit / Space dodge / V jump
echo MB4 + Space sheathe / MB4 + RMB foresight / LMB + RMB fade
echo Draw J or K when ready. O quick sheath level / P inspect / B re-equip.
"Binaries\Release\GameRuntime\MacawGame.exe" --project "GTLWeek15Team3Game\GTLWeek15Team3Game.mproject"
exit /b %errorlevel%
