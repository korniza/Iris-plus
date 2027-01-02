@echo off
rem Base or car radio: mic input
cd /d "%~dp0"
start "" qrq-delta.exe --config "%~dp0profiles\vasi-mikrofono.conf"
