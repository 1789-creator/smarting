@echo off
rem Double-click to keep the STM32 RTC synced with this PC's local time.
rem Pass a port name if auto-detect is not enough: sync_pc_time.cmd COM3
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0sync_pc_time.ps1" %*
pause
