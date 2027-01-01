@echo off
rem Base or car radio: mic input
cd /d "%~dp0"
start "" data2g-gui-fm.exe --config "%~dp0profiles\vasi-mikrofono.conf"
