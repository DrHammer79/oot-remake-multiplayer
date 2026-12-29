@echo off
rem Windows PowerShell 5.1 must not get a PowerShell 7 parent's module list: it then finds no Get-FileHash.
setlocal & set "PSModulePath="
rem Updates this co-op kit to the newest release (SETUP.md, "Updating"). Your saves, keys,
rem settings, puppet pack and coop-options.ini are kept. It sits in the kit folder or its Tools folder
rem (the kit folder holds "Start Squadala.bat"; Host.bat in an older emulator kit). This one file is all it needs: the PowerShell script that does the
rem work is the rest of this file, from the marker line below on (make_update_bat.ps1).
rem It is copied to a temp file and run from there, so it can replace this file.
rem Everything is on one line: cmd reads a .bat as it runs, and this one may be replaced. An update to the clean layout
rem moves an Update.bat at the top away (to previous\): "(goto)" ends this file without reading it again ("exit /b"
rem would, and says "The batch file cannot be found."), and "cmd /c exit 0" sets the exit code. A failed one ends the same
rem way with 1: "exit /b 1" in here left 0 to the program that ran this file (Squadala.exe). "&& ||" and not "if errorlevel 1":
rem a PowerShell that crashes or is ended may leave a code below 0, which that takes for a good end.
set "OOT_COOP_UPDATE_BAT=%~f0"
set "OOT_COOP_UPDATE_PS1=%TEMP%\oot-coop-update-%RANDOM%%RANDOM%.ps1"
powershell -NoProfile -ExecutionPolicy Bypass -Command "$t = [IO.File]::ReadAllText($env:OOT_COOP_UPDATE_BAT); $m = [char]35 + 'UPDATE-PS1' + [char]35; $i = $t.IndexOf($m); if ($i -lt 0) { Write-Host 'Update.bat is damaged: download it again.'; exit 1 }; [IO.File]::WriteAllText($env:OOT_COOP_UPDATE_PS1, $t.Substring($i))" && powershell -NoProfile -ExecutionPolicy Bypass -File "%OOT_COOP_UPDATE_PS1%" -Kit "%~dp0." %* && (del "%OOT_COOP_UPDATE_PS1%" 2>nul & (goto) 2>nul & cmd /c exit 0) || (del "%OOT_COOP_UPDATE_PS1%" 2>nul & pause & (goto) 2>nul & cmd /c exit 1)
