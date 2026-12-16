@echo off
cd /d "%~dp0"
set "APP_PY=%~dp0.venv\Scripts\python.exe"
if not exist "%APP_PY%" (
 echo Install web requirements in .venv first.
 pause
 exit /b 1
)
"%APP_PY%" live_monitor.py
if errorlevel 1 pause
