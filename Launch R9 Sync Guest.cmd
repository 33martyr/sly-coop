@echo off
setlocal
where node.exe >nul 2>nul
if errorlevel 1 (echo Node.js is required for this local R9 Sync launcher. & pause & exit /b 1)
node.exe "%~dp0tools\launch-safehouse-v05469-sync.mjs" --role guest %*
set "nrstatus=%errorlevel%"
if not "%nrstatus%"=="0" pause
exit /b %nrstatus%
