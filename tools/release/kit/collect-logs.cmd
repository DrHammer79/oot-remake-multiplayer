@echo off
rem Windows PowerShell 5.1 must not get a PowerShell 7 parent's module list: it then finds no Get-FileHash.
setlocal & set "PSModulePath="
rem Zips the emulator log, coop.ini, the server logs and VERSION.txt into
rem coop-logs-<date>.zip in this folder. Addresses and names are masked in it;
rem attach it to /bugreport on the Squadala! Discord, not to a public issue.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\collect-logs.ps1" %*
pause
