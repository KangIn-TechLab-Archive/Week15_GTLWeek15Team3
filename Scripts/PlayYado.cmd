@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
set "MACAW_HUNTER_PREVIEW="
set "MACAW_HUNTER_TRACE="
if not "%~1"=="" if /i not "%~1"=="DevLevel" (
    echo Open other maps in the editor.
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
