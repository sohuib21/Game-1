@echo off
rem Double-click to play, two players on one keyboard.
rem Player 1: WASD, mouse, Space jump, left Shift walk, E wave.   Player 2: arrows, Enter jump, right Shift walk, right Ctrl wave.
rem Tab changes heroes, 1 = one player, 2 = two players, F1 shows the keys, Alt+F4 to leave. A gamepad is player 2.
start "" "D:\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0game\TwoHeroes.uproject" -game -windowed -ResX=1600 -ResY=900
