# Tests for the launcher's Local co-op page (Squadala.exe, scripts\local-page.ps1): the kit's own setup rules asked for from the
# page, its Start, and that a start of the launcher never opens the setup window (local-setup.ps1).
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\release\tests\local_page_test.ps1
$ErrorActionPreference = 'Stop'
$script:failed = 0
function Check([bool]$Ok, [string]$What) { if ($Ok) { Write-Host "ok   $What" } else { Write-Host "FAIL $What"; $script:failed++ } }
$release = Split-Path -Parent $PSScriptRoot
$scripts = Join-Path $release 'kit\scripts'
$root = Join-Path ([System.IO.Path]::GetTempPath()) ('squadala-local-page-' + [Guid]::NewGuid().ToString('N').Substring(0, 8))
$top = Join-Path $root 'kit a'; $kit = Join-Path $top 'Squadala files'
$ini = Join-Path $kit 'coop-options.ini'
$keep = @{}; foreach ($n in 'SQUADALA_HOME', 'OOT_COOP_LAUNCHER_GAME', 'OOT_COOP_LAUNCHER_UNSEEN', 'OOT_COOP_LAUNCHER_SCALE', 'OOT_COOP_LOCAL_PLAYERS', 'OOT_COOP_LOCAL_LAUNCHER', 'OOT_COOP_LOCAL_SETUP') { $keep[$n] = [Environment]::GetEnvironmentVariable($n) }
$proc = $null
try {
    New-Item -ItemType Directory -Force -Path $kit, "$root\home" | Out-Null
    Copy-Item -LiteralPath $scripts -Destination $kit -Recurse
    foreach ($n in $keep.Keys) { [Environment]::SetEnvironmentVariable($n, $null) }
    $env:SQUADALA_HOME = "$root\home"
    . (Join-Path $kit 'scripts\kit-paths.ps1')
    . (Join-Path $kit 'scripts\local-coop.ps1')
    . (Join-Path $kit 'scripts\local-setup.ps1')
    . (Join-Path $kit 'scripts\local-page.ps1')
    $kit = Join-Path $top 'Squadala files'   # (its own -Kit is empty here)
    $mons = @(@{ Index = 1; Name = '\\.\DISPLAY1'; Id = ''; Rect = @(0, 0, 2560, 1440); Work = @(0, 0, 2560, 1400); Dpi = 96; Primary = $true },
        @{ Index = 2; Name = '\\.\DISPLAY2'; Id = ''; Rect = @(2560, 0, 4480, 1080); Work = @(2560, 0, 4480, 1040); Dpi = 96; Primary = $false })
    function Ask([string]$Json) { return (ConvertTo-KitLocalPageLine (Get-KitLocalPageAnswer $kit ($Json | ConvertFrom-Json) $mons) | ConvertFrom-Json) }

    # --- read: the saved setup and what is wrong with it now ---
    $script:KitLocalPadsFake = @()
    [System.IO.File]::WriteAllText($ini, "pvp = on`r`nlocal_players = 2`r`nlocal_layout = monitors`r`nlocal_monitors = \\.\DISPLAY2,\\.\DISPLAY9`r`nlocal_full = full,window`r`nlocal_pads = keyboard,1`r`n")
    $a = Ask '{"do":"read","wide":270,"high":102}'
    Check ($a.error -eq '' -and $a.choice.players -eq 2 -and $a.choice.layout -eq 'monitors' -and ($a.choice.full -join ',') -eq 'full,window,,' -and ($a.choice.pads -join ',') -eq 'keyboard,1,,') "read: the saved setup [$($a.choice | ConvertTo-Json -Compress)]"
    Check ($a.rows.Count -eq 4 -and $a.rows[0].monitorAt -eq 2 -and $a.rows[1].monitorAt -eq 0 -and $a.rows[1].padTexts[$a.rows[1].padAt] -eq 'Controller 1 (not plugged in now)') 'read: each row: its screen (0: not connected), its saved controller kept'
    Check (($a.problems -join '|') -match "Player 2's monitor is not connected" -and ($a.problems -join '|') -match 'Player 2 has no controller\.') "read: the start's own Problems, before the start [$($a.problems -join '|')]"
    $script:KitLocalPadsFake = @(@{ Key = 'aaaaaaaaaaaaaaaa'; Name = "Pad $([char]0xE9)"; A = $true })
    $line = ConvertTo-KitLocalPageLine (Get-KitLocalPageAnswer $kit ('{"do":"read","wide":270,"high":102}' | ConvertFrom-Json) $mons)
    $a = $line | ConvertFrom-Json
    Check ($line -notmatch '[^\x20-\x7e]' -and $a.held.Count -eq 1 -and $a.held[0] -eq 'aaaaaaaaaaaaaaaa' -and $a.rows[1].padTexts[$a.rows[1].padAt] -eq "Controller 1: Pad $([char]0xE9)") 'read: a plugged controller by name, held; one ASCII line'
    $script:KitLocalPadsFake = 'none'
    Check (-not (Ask '{"do":"read"}').listed) 'read: controllers that cannot be listed are said so'

    # --- plan writes nothing; save writes what the setup window's Start writes ---
    $was = [System.IO.File]::ReadAllText($ini)
    $choice = '{"players":3,"split":false,"layout":"side","share":"side","fit":"16:9","monitors":["\\\\.\\DISPLAY1","","",""],"monitorIds":["","","",""],"full":["","window","",""],"pads":["keyboard","aaaaaaaaaaaaaaaa","",""]}'
    $a = Ask ('{"do":"plan","wide":270,"high":102,"choice":' + $choice + '}')
    Check ($a.error -eq '' -and $a.places.Count -eq 3 -and [System.IO.File]::ReadAllText($ini) -ceq $was) 'plan: three places, nothing written'
    $a = Ask ('{"do":"save","choice":' + $choice + '}')
    $page = [System.IO.File]::ReadAllText($ini)
    [System.IO.File]::WriteAllText($ini, $was)
    $null = Save-KitLocalSetup $kit @{ Players = 3; Split = $false; Layout = 'side'; Share = 'side'; Fit = '16:9'; Monitors = @('\\.\DISPLAY1', '', ''); MonitorIds = @('', '', ''); Full = @('', 'window', ''); Pads = @('keyboard', 'aaaaaaaaaaaaaaaa', ''); Looks = @() }
    Check ($a.error -eq '' -and $page -ceq [System.IO.File]::ReadAllText($ini) -and $page -match '(?m)^local_players = 3\r?$' -and $page -match '(?m)^pvp = on') 'save: the same file as the setup window writes'

    # --- a start of the launcher: never the window ---
    $script:opened = 0
    function Show-KitLocalSetup { $script:opened++; return $null }
    function Test-KitLocalConsole { return $true }
    $script:KitLocalPadsFake = @()
    $env:OOT_COOP_LOCAL_PLAYERS = '2'
    $env:OOT_COOP_LOCAL_LAUNCHER = '1'
    $n = Read-KitLocalPlayers $kit -Monitors $mons 6>$null
    Check ($n -eq 2 -and $script:opened -eq 0 -and [System.IO.File]::ReadAllText("$kit\logs\local-coop.log") -match 'Player 2 has no controller') 'launcher start with a Problem: no window, 2 games, the Problem in the log'
    $env:OOT_COOP_LOCAL_PLAYERS = $null
    $said = "$(Show-KitLocalPlayersHint $kit 6>&1)"
    $n = @(foreach ($key in 'S', '3', 'L') { Read-KitLocalPlayers $kit 1 { $null } @($key) 0 $mons 6>$null })
    Check ($said -eq '' -and ($n -join ',') -eq '1,1,1' -and $script:opened -eq 0) "launcher Play: no key is offered, and S, 3 or L pressed in the start's window opens nothing [$said|$($n -join ',')]"
    $env:OOT_COOP_LOCAL_LAUNCHER = $null
    $null = Read-KitLocalPlayers $kit 1 { $null } @('S') 0 $mons 6>$null
    Check ($script:opened -eq 1) 'Start Squadala.bat without the launcher: S opens the window, as before'
    $script:opened = 0
    $env:OOT_COOP_LOCAL_PLAYERS = '2'
    $null = Read-KitLocalPlayers $kit -Monitors $mons 6>$null
    Check ($script:opened -eq 1) 'the .bat without the launcher: a Problem opens the window, as before'
    $env:OOT_COOP_LOCAL_PLAYERS = $null

    # --- Squadala.exe: the page's own save, and its Start pressed ---
    $exe = Join-Path $top 'Squadala.exe'
    & (Join-Path $release 'launcher\build-launcher.ps1') -Out $exe | Out-Null
    $env:OOT_COOP_LAUNCHER_GAME = '0'; $env:OOT_COOP_LAUNCHER_UNSEEN = '1'; $env:OOT_COOP_LAUNCHER_SCALE = '100'
    $p = Start-Process -FilePath $exe -ArgumentList '--set', 'local', '4' -PassThru -Wait -RedirectStandardOutput "$root\out.txt"
    Check ($p.ExitCode -eq 0 -and [System.IO.File]::ReadAllText($ini) -match '(?m)^local_players = 4\r?$' -and [System.IO.File]::ReadAllText($ini) -match '(?m)^local_layout = side\r?$') "Squadala.exe saves through the kit's script [$([System.IO.File]::ReadAllText("$root\out.txt").Trim())]"
    [System.IO.File]::WriteAllText((Join-Path $top 'Start Squadala Local Co-op.bat'), "@echo off`r`necho %~1 %~2 [%OOT_COOP_LOCAL_LAUNCHER%]> ""%~dp0started.txt""`r`nexit /b 0`r`n")
    Add-Type -Namespace LocalPageTest -Name Win -MemberDefinition @'
public delegate bool Each(System.IntPtr h, System.IntPtr l);
[System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool EnumWindows(Each e, System.IntPtr l);
[System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool EnumChildWindows(System.IntPtr p, Each e, System.IntPtr l);
[System.Runtime.InteropServices.DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(System.IntPtr h, out uint pid);
[System.Runtime.InteropServices.DllImport("user32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)] static extern int GetWindowTextW(System.IntPtr h, System.Text.StringBuilder s, int n);
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern bool IsWindowEnabled(System.IntPtr h);
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern bool PostMessageW(System.IntPtr h, uint m, System.IntPtr w, System.IntPtr l);
public static System.IntPtr Child(int pid, string text) {
    System.IntPtr hit = System.IntPtr.Zero;
    EnumWindows((h, l) => { uint o; GetWindowThreadProcessId(h, out o); if (o == pid) EnumChildWindows(h, (c, m) => { var s = new System.Text.StringBuilder(200); GetWindowTextW(c, s, 200); if (s.ToString() == text) hit = c; return true; }, System.IntPtr.Zero); return true; }, System.IntPtr.Zero);
    return hit;
}
'@
    $proc = Start-Process -FilePath $exe -ArgumentList '--local', '-NoUpdate' -PassThru
    $until = (Get-Date).AddSeconds(60); $h = [IntPtr]::Zero
    while ((Get-Date) -lt $until -and -not $proc.HasExited) { $h = [LocalPageTest.Win]::Child($proc.Id, '&Start local co-op'); if ($h -ne [IntPtr]::Zero -and [LocalPageTest.Win]::IsWindowEnabled($h)) { break }; Start-Sleep -Milliseconds 200 }
    if ($h -eq [IntPtr]::Zero) { Write-Host 'SKIP the page''s Start: Windows makes no window here' }
    else {
        Check (-not (Test-Path -LiteralPath "$top\started.txt")) '--local without a number opens the page and starts nothing by itself'
        $at = [IntPtr]((20 -shl 16) -bor 60)
        [void][LocalPageTest.Win]::PostMessageW($h, 0x201, [IntPtr]1, $at); [void][LocalPageTest.Win]::PostMessageW($h, 0x202, [IntPtr]::Zero, $at)
        $done = $proc.WaitForExit(30000)
        $said = if (Test-Path -LiteralPath "$top\started.txt") { [System.IO.File]::ReadAllText("$top\started.txt").Trim() } else { '(not started)' }
        Check ($done -and $said -eq '4 -NoUpdate [1]') "the page's Start saves and runs the start file with its players, marked as the launcher's [$said]"
        $left = @(Get-CimInstance Win32_Process -Filter "Name = 'powershell.exe'" | Where-Object { "$($_.CommandLine)".Contains($kit) })
        Check ($left.Count -eq 0) 'the page''s hidden PowerShell ended (the controllers are free for the games)'
    }
} finally {
    if ($proc -and -not $proc.HasExited) { Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue }
    foreach ($n in $keep.Keys) { [Environment]::SetEnvironmentVariable($n, $keep[$n]) }
    Remove-Item -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue
}
if ($script:failed) { Write-Host "$($script:failed) failed"; exit 1 }
Write-Host 'all passed'
