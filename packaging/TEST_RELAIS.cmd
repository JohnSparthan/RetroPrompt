@echo off
setlocal
cd /d "%~dp0"
echo [1/2] Checking graphics / Verification graphique (Tk, BMP, JPEG, PNG)...
"runtime\bin\RetroPrompt_Relay.exe" -E -s -B app\check_runtime.py
set "rc=%errorlevel%"
if not "%rc%"=="0" goto failed
echo [2/2] Testing relay / Test du relais (TLS, R10, SQLite, backup)...
"runtime\bin\RetroPrompt_Relay.exe" -E -s -B app\relay.py --data-dir donnees --self-test
set "rc=%errorlevel%"
if not "%rc%"=="0" goto failed
echo OK - Both stages passed / Les deux etapes ont reussi.
goto done
:failed
echo ERROR / ECHEC - Code %rc%.
:done
pause
exit /b %rc%
