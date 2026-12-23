@echo off
rem start-gm-client.cmd -- double-click launcher for the isolated GM client.
rem Runs gm-launcher.ps1 in this directory. See launcher.log for details.
setlocal
set "ROOT=%~dp0"
if not defined GM_NO_PAUSE (
  set "GM_NO_PAUSE="
)
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%ROOT%gm-launcher.ps1" %*
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" if not defined GM_NO_PAUSE pause
exit /b %RC%
