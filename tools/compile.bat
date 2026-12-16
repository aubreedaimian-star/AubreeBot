@echo off
rem ===========================================================================
rem  Compile CompanionRobot firmware with arduino-cli (the one bundled with Arduino IDE 2 works).
rem  Writes the full log to logs\compile.txt; the last lines show Flash/RAM use.
rem  Usage:  tools\compile.bat            compile only
rem          tools\compile.bat COM5       compile and upload to COM5
rem ===========================================================================
setlocal
cd /d "%~dp0.."
set "FQBN=esp32:esp32:esp32s3:CDCOnBoot=cdc,PSRAM=disabled,FlashSize=4M,PartitionScheme=huge_app"
set "CLI=arduino-cli"
where arduino-cli >nul 2>nul || set "CLI=%LOCALAPPDATA%\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
if not exist "%CLI%" if not "%CLI%"=="arduino-cli" (
  echo arduino-cli not found. Install Arduino IDE 2 or put arduino-cli on PATH.
  exit /b 1
)
set "CFG="
if exist "%USERPROFILE%\.arduinoIDE\arduino-cli.yaml" set "CFG=--config-file "%USERPROFILE%\.arduinoIDE\arduino-cli.yaml""
if not exist logs mkdir logs
if not exist firmware\CompanionRobot\secrets.h (
  echo NOTE: firmware\CompanionRobot\secrets.h not found - building with empty secrets ^(offline mode^).
  echo       Copy secrets.example.h to secrets.h and fill it in for Wi-Fi.
)
echo Checking libraries (Adafruit SSD1306 + Adafruit GFX)...
"%CLI%" %CFG% lib install "Adafruit SSD1306" "Adafruit GFX Library" >nul
echo Compiling %FQBN% ...
"%CLI%" %CFG% compile --fqbn %FQBN% --warnings default --export-binaries firmware\CompanionRobot > logs\compile.txt 2>&1
set ERR=%ERRORLEVEL%
type logs\compile.txt | findstr /i /c:"Sketch uses" /c:"Global variables" /c:"error"
if not "%ERR%"=="0" (
  echo COMPILE FAILED - see logs\compile.txt
  exit /b %ERR%
)
echo Compile OK - full log in logs\compile.txt
if "%~1"=="" exit /b 0
echo Uploading to %1 ...
"%CLI%" %CFG% upload -p %1 --fqbn %FQBN% firmware\CompanionRobot
exit /b %ERRORLEVEL%
