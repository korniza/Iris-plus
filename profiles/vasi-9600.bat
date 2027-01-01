@echo off
rem Base or car radio: 9600/data port
cd /d "%~dp0"
start "" data2g-gui-fm.exe --config "%~dp0profiles\vasi-9600.conf"
