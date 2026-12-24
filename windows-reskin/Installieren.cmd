@echo off
rem Startet die Installation fuer den angemeldeten Benutzer. Ohne Administratorrechte.
rem "ExecutionPolicy Bypass" gilt nur fuer diesen einen Aufruf und aendert keine Einstellung.
setlocal
echo.
echo   NEXUS fuer Windows
echo   [D] Dunkel   [H] Hell   [A] Abbrechen
echo.
choice /c DHA /n /m "  Auswahl: "
if errorlevel 3 exit /b
set "MODE=Dark"
if errorlevel 2 set "MODE=Light"
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\nexus-reskin.ps1" -Action Install -Mode %MODE%
echo.
pause
