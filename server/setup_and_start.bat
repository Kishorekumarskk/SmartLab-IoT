@echo off
REM setup_and_start.bat - finds (or installs) Python + Flask once, then starts the SmartLab dashboard.
REM Double-click this file. Keep the black window open while you use SmartLab.
cd /d "%~dp0"
title SmartLab server - keep this window open

set "PY="
for %%V in (312 313 311 310) do (
  if not defined PY if exist "%LOCALAPPDATA%\Programs\Python\Python%%V\python.exe" set "PY=%LOCALAPPDATA%\Programs\Python\Python%%V\python.exe"
)
for %%V in (312 313 311 310) do (
  if not defined PY if exist "%ProgramFiles%\Python%%V\python.exe" set "PY=%ProgramFiles%\Python%%V\python.exe"
)
if not defined PY (
  echo Python not found. Installing Python 3.12 - this takes 1-3 minutes and needs internet...
  winget install -e --id Python.Python.3.12 --scope user --accept-package-agreements --accept-source-agreements
  if exist "%LOCALAPPDATA%\Programs\Python\Python312\python.exe" set "PY=%LOCALAPPDATA%\Programs\Python\Python312\python.exe"
)
if not defined PY (
  echo.
  echo Python could not be installed automatically.
  echo Please install Python 3.12 from https://www.python.org/downloads/
  echo During install tick "Add python.exe to PATH", then double-click this file again.
  pause
  exit /b 1
)
echo Using Python: %PY%

echo Checking Flask - first time this downloads it, needs internet...
"%PY%" -m pip install --quiet --disable-pip-version-check flask
"%PY%" -c "import flask" 2>NUL
if errorlevel 1 (
  echo.
  echo Flask is not installed. Connect this laptop to the internet once and run this file again.
  pause
  exit /b 1
)

if not exist lab_inventory.db (
  echo Creating a new empty database lab_inventory.db ...
  "%PY%" setup_db.py
)

if exist "C:\Program Files\mosquitto\mosquitto.exe" start "Mosquitto MQTT broker" "C:\Program Files\mosquitto\mosquitto.exe" -c mosquitto.conf -v

start "" cmd /c "timeout /t 3 >NUL & start http://localhost:5000"
echo.
echo ============================================================
echo  SmartLab dashboard:  http://localhost:5000
echo  Keep this window open. Close it to stop the server.
echo ============================================================
echo.
"%PY%" server.py
pause
