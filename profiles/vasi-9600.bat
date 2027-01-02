@echo off
rem Base or car radio: 9600/data port
cd /d "%~dp0"
start "" iris-plus.exe --config "%~dp0profiles\vasi-9600.conf"
