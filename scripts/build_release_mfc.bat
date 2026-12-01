@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build_mfc.ps1" -Configuration Release
exit /b %errorlevel%
