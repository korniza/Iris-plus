@echo off
rem Base or car radio: mic input
cd /d "%~dp0"
start "" iris-plus.exe --config "%~dp0profiles\vasi-mikrofono.conf"
