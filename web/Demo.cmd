@echo off
cd /d "%~dp0"
if exist "%LOCALAPPDATA%\Programs\Python\Python39-32\python.exe" (
 "%LOCALAPPDATA%\Programs\Python\Python39-32\python.exe" demo.py
) else (
 py -3 demo.py
)
if errorlevel 1 pause
