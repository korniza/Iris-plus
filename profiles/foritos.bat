@echo off
rem Handheld: mic/speaker jack
cd /d "%~dp0"
start "" iris-plus.exe --config "%~dp0profiles\foritos.conf"
