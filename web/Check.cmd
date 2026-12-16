@echo off
cd /d "%~dp0"
if not exist ".venv\Scripts\python.exe" (
 echo Run Connect.cmd once first to create the Python environment.
 pause
 exit /b 1
)
".venv\Scripts\python.exe" check_robot.py
pause
