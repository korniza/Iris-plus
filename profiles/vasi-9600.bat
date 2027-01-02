@echo off
rem Base or car radio: 9600/data port
cd /d "%~dp0"
start "" qrq-delta.exe --config "%~dp0profiles\vasi-9600.conf"
