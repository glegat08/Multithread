@echo off

set CONFIGURATION=Release
set THREADS=8
set BUDGET=1000
set MAX_MOVES=100
set GAMES=10
set SMT=0
set AUTO_KILL=1
set LOG=1
set DEBUG_WALL=0

rem referee copied next to the ai by the quoridor_ai build
cd /d "%~dp0x64\%CONFIGURATION%"

if not exist AuMoinsCaMarche.exe (
	echo AuMoinsCaMarche.exe missing: build quoridor_ai in %CONFIGURATION% first
	pause
	exit /b 1
)

".\Quoridor_Player.exe" ^
	--threads %THREADS% ^
	--budget %BUDGET% ^
	--maxMoves %MAX_MOVES% ^
	--games %GAMES% ^
	--smt %SMT% ^
	--autoKill %AUTO_KILL% ^
	--log %LOG% ^
	--debugWall %DEBUG_WALL% ^
	--player1 AuMoinsCaMarche ^
	--player2 AuMoinsCaMarche
