@echo off
rem Handheld: mic/speaker jack
cd /d "%~dp0"
start "" data2g-gui-fm.exe --config "%~dp0profiles\foritos.conf"
