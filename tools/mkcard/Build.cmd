@echo off
cd /d "%~dp0" || exit /b 1
py -3 -m venv .venv || goto failed
.venv\Scripts\python.exe -m pip install -r requirements.txt || goto failed
.venv\Scripts\python.exe -B card.py %* || goto failed
exit /b 0
:failed
pause
exit /b 1
