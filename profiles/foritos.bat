@echo off
rem Handheld: mic/speaker jack
cd /d "%~dp0"
start "" qrq-delta.exe --config "%~dp0profiles\foritos.conf"
