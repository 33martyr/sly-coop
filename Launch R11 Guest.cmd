@echo off
setlocal
where node.exe >nul 2>nul
if errorlevel 1 (echo Node.js is required for this local R11 launcher. & pause & exit /b 1)
node.exe "%~dp0tools\r11-unified-v05469\launch-r11.mjs" --role guest %*
set "r11status=%errorlevel%"
if not "%r11status%"=="0" pause
exit /b %r11status%
