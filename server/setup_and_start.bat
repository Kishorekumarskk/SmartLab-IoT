@echo off
REM setup_and_start.bat - installs Python + Flask once (if missing), then starts MQTT + the dashboard.
cd /d "%~dp0"
set "PY=%LOCALAPPDATA%\Programs\Python\Python312\python.exe"
if not exist "%PY%" (
  echo Installing Python 3.12 - this takes 1-3 minutes...
  winget install -e --id Python.Python.3.12 --scope user --accept-package-agreements --accept-source-agreements
)
if not exist "%PY%" (
  echo Python install did not finish. Install it from python.org, then run this again.
  pause
  exit /b 1
)
echo Installing Flask...
"%PY%" -m pip install --quiet --disable-pip-version-check flask
if not exist lab_inventory.db "%PY%" setup_db.py
start "Mosquitto MQTT broker" "C:\Program Files\mosquitto\mosquitto.exe" -c mosquitto.conf -v
start "" cmd /c "timeout /t 3 >NUL & start http://localhost:5000"
echo.
echo Dashboard: http://localhost:5000   (keep this window open)
"%PY%" server.py
pause
