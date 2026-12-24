@echo off
rem Stellt die gesicherten Einstellungen wieder her und loescht die Dateien des Reskins.
rem Die letzte Zeile ist absichtlich eine einzige: Diese Datei loescht sich dabei selbst.
cd /d "%TEMP%"
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\nexus-reskin.ps1" -Action Uninstall & pause & exit /b
