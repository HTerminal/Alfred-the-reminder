@echo off
setlocal EnableExtensions
REM ============================================================
REM  Flash the Alfred ROOM SENSOR firmware (ESP-01S + DHT11) onto
REM  one ESP-01S after another.
REM  Usage:  flash_alfred_sensor.bat            (uses COM8)
REM          flash_alfred_sensor.bat  COM5
REM  It compiles the sketch once, then flashes; after each board
REM  you can plug in the next one and press a key to flash again.
REM  Each ESP-01S must be in programming mode (GPIO0 held LOW when
REM  it is plugged in - the switch / button on the USB programmer).
REM ============================================================

set "HERE=%~dp0"
set "SKETCH=%HERE%AlfredSensor"
set "BUILD=%TEMP%\alfredsensor_build"
set "FQBN=esp8266:esp8266:generic"
set "URL=https://arduino.esp8266.com/stable/package_esp8266com_index.json"

set "ACLI=%HERE%arduino-cli.exe"
if not exist "%ACLI%" set "ACLI=C:\Users\Admin\Desktop\treasure hun\tools\arduino-cli.exe"
if not exist "%ACLI%" set "ACLI=arduino-cli"

set "PORT=%~1"
if "%PORT%"=="" set "PORT=COM8"

echo ============================================================
echo   Alfred ROOM SENSOR firmware  (ESP-01S + DHT11)
echo   Port  : %PORT%
echo   Board : %FQBN%
echo ============================================================
echo.
echo Compiling...
"%ACLI%" compile --additional-urls "%URL%" --fqbn %FQBN% --output-dir "%BUILD%" "%SKETCH%"
if errorlevel 1 (
  echo.
  echo COMPILE FAILED. If the ESP8266 core is missing, run this once:
  echo   "%ACLI%" core install esp8266:esp8266 --additional-urls %URL%
  goto :end
)

set /a COUNT=0
:flash
echo.
echo Flashing the ESP-01S on %PORT% ...
"%ACLI%" upload --additional-urls "%URL%" --fqbn %FQBN% -p %PORT% --input-dir "%BUILD%" "%SKETCH%"
if errorlevel 1 (
  echo.
  echo FLASH FAILED. Check the port, and that the ESP-01S is in programming mode
  echo ^(GPIO0 held LOW while it is plugged in^).
) else (
  set /a COUNT+=1
  echo.
  echo DONE. Take it out of programming mode and put it on the DHT11 board.
)
echo.
echo Sensors flashed so far: %COUNT%
echo Plug in the next ESP-01S and press a key to flash it, or close this window to stop.
pause >nul
goto :flash

:end
echo.
pause
endlocal
