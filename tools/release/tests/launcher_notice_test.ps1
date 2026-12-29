# Tests for Squadala.exe's "a new version is out" box (design-launcher-update-popup-0153 phase 2: tools/release/launcher/
# Squadala.cs class Notice and its page) with the kit's own updater.
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\release\tests\launcher_notice_test.ps1
# Two small fake releases in a temp folder with the real launcher, update.ps1 and Update.bat; no network, no game, no real
# kit, desktop or settings. Every window opens off screen and never takes the focus (OOT_COOP_LAUNCHER_UNSEEN).
# Exits 1 when a check fails.
$ErrorActionPreference = 'Stop'
$release = Split-Path -Parent $PSScriptRoot
$scripts = Join-Path $release 'kit\scripts'
$ps = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
$failed = 0
function Check([bool]$Ok, [string]$What) {
    if ($Ok) { Write-Host "ok   $What" } else { Write-Host "FAIL $What"; $script:failed++ }
}
function Write-File([string]$Path, [string]$Text) {
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Path) | Out-Null
    [System.IO.File]::WriteAllText($Path, $Text)
}
function Read-File([string]$Path) { if (Test-Path -LiteralPath $Path -PathType Leaf) { [System.IO.File]::ReadAllText($Path) } else { '<none>' } }
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ('squadala notice test ' + [Guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Path $tmp | Out-Null
$envWas = @{}
$envNow = @{ SQUADALA_HOME = "$tmp\home"; OOT_COOP_SHORTCUT_DIRS = "$tmp\links"; OOT_COOP_STEAM_DIR = "$tmp\no steam"; OOT_COOP_DESKTOP = "$tmp\links"
    OOT_COOP_LAUNCHER_UNSEEN = '1'; OOT_COOP_LAUNCHER_GAME = '0'; OOT_COOP_LAUNCHER_GAME_AFTER = '0'; OOT_COOP_LAUNCHER_SCALE = '100'; OOT_COOP_LAUNCHER_PLAIN = $null
    OOT_COOP_UPDATE_API = $null; OOT_COOP_VERIFY_NO_AUTH_CHECK = '1'; OOT_COOP_UPDATE_LATER = $null }
foreach ($n in $envNow.Keys) { $envWas[$n] = [Environment]::GetEnvironmentVariable($n); [Environment]::SetEnvironmentVariable($n, $envNow[$n]) }
New-Item -ItemType Directory -Force -Path "$tmp\home", "$tmp\links", "$tmp\shots", "$tmp\assets" | Out-Null

# --- Two releases: v0.15.3 (the kit) and v0.15.4, each with its own Squadala.exe.
$H = 'Squadala files'
& (Join-Path $release 'make_update_bat.ps1') -Out "$tmp\Update.bat" | Out-Null
function New-Release([string]$Tag, [string]$Protocol) {
    $k = "$tmp\src\Squadala-$Tag"
    $own = @("$H\scripts\start.ps1", "$H\scripts\update.ps1", "$H\scripts\kit-layout.ps1", "$H\hookshot\PIN", "$H\hookshot\hookshot_coop.dll",
        'Tools\Update.bat', 'Start Squadala.bat', 'Start Squadala Local Co-op.bat', 'collect-logs.cmd', 'Squadala.exe')
    foreach ($rel in $own) { Write-File "$k\$rel" "$Tag $rel" }
    Copy-Item -LiteralPath "$tmp\Update.bat" -Destination "$k\Tools\Update.bat" -Force
    foreach ($f in 'update.ps1', 'kit-layout.ps1') { Copy-Item -LiteralPath "$scripts\$f" -Destination "$k\$H\scripts\$f" -Force }
    foreach ($n in 'Start Squadala.bat', 'Start Squadala Local Co-op.bat') { Write-File "$k\$n" "@echo [%OOT_COOP_UPDATE_LATER%] %*> ""%~dp0$H\played.txt""`r`n" }
    Write-File "$k\$H\coop-options.ini" "auto_update = ask`r`n"
    Write-File "$k\$H\VERSION.txt" "kit: Squadala-$Tag-windows (release $Tag)`r`nprotocol: $Protocol`r`n"
    [System.IO.File]::WriteAllLines("$k\$H\MANIFEST.txt", [string[]](@("$H\MANIFEST.txt", "$H\VERSION.txt") + $own))
    & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $release 'launcher\build-launcher.ps1') -Out "$k\Squadala.exe" -Release $Tag | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'Squadala.exe did not build' }
    return $k
}
function Write-List([string]$Name, [string[]]$Tags, [string]$Notice) {
    $l = @(foreach ($t in $Tags) {
        $zip = "$tmp\assets\Squadala-$t-windows.zip"
        @{ tag_name = $t; draft = $false; html_url = 'local'; body = "## $t`r`n$Notice`r`n"; assets = @(
            @{ name = "Squadala-$t-windows.zip"; browser_download_url = $zip; size = 1 },
            @{ name = "Squadala-$t-windows.sha256"; browser_download_url = "$tmp\assets\Squadala-$t-windows.sha256"; size = 80 }) }
    })
    [System.IO.File]::WriteAllText("$tmp\$Name.json", (ConvertTo-Json -Depth 5 $l))
    return "$tmp\$Name.json"
}
# The launcher run to its end: @(exit code, what it printed). Everything it starts inherits this test's own environment.
function Invoke-Exe([string]$Arguments) {
    $si = New-Object System.Diagnostics.ProcessStartInfo "$kit\Squadala.exe", $Arguments
    $si.UseShellExecute = $false; $si.RedirectStandardOutput = $true; $si.CreateNoWindow = $true
    $p = [System.Diagnostics.Process]::Start($si)
    $o = $p.StandardOutput.ReadToEndAsync()
    if (-not $p.WaitForExit(60000)) { $p.Kill(); [void]$p.WaitForExit(5000); return @(-99, 'did not end') }
    return @($p.ExitCode, $o.Result.Trim())
}
# A window that stays open: its lines until $Want comes (or $Seconds are over), whether it still runs; then it is ended.
function Invoke-Window([string]$Arguments, [string]$Want, [int]$Seconds = 60) {
    $si = New-Object System.Diagnostics.ProcessStartInfo "$kit\Squadala.exe", $Arguments
    $si.UseShellExecute = $false; $si.RedirectStandardOutput = $true; $si.CreateNoWindow = $true
    $p = [System.Diagnostics.Process]::Start($si)
    $lines = @(); $until = (Get-Date).AddSeconds($Seconds); $next = $p.StandardOutput.ReadLineAsync()
    while ((Get-Date) -lt $until) {
        if (-not $next.Wait(500)) { continue }
        if ($null -eq $next.Result) { break }
        $lines += $next.Result
        if ($Want -and $next.Result -match $Want) { break }
        $next = $p.StandardOutput.ReadLineAsync()
    }
    if ($Want) { Start-Sleep -Milliseconds 700 } else { [void]$p.WaitForExit(5000) }
    $alive = -not $p.HasExited
    if ($alive) { $p.Kill(); [void]$p.WaitForExit(5000) }
    return @{ Text = ($lines -join ' | '); Alive = $alive }
}
function Get-Shows { $r = Invoke-Exe '--notice'; if ($r[1] -match '(?m)^shows=(\S+)') { return $Matches[1] }; return "? $($r[1])" }
function Set-Later([string]$Tag, [double]$HoursAgo) {
    $f = "$kit\$H\launcher-ok.txt"
    $keep = @(if (Test-Path -LiteralPath $f) { [System.IO.File]::ReadAllLines($f) | Where-Object { $_ -notlike 'later:*' } })
    [System.IO.File]::WriteAllLines($f, [string[]]($keep + $(if ($Tag) { "later: $Tag $([DateTime]::UtcNow.AddHours(-$HoursAgo).ToString('yyyy-MM-ddTHH:mm:ssZ'))" } else { @() })))
}
$script:kits = 0
function New-TestKit { $script:kits++; $d = "$tmp\kit $script:kits"; Copy-Item -LiteralPath $k3 -Destination $d -Recurse; return $d }

try {
    $k3 = New-Release 'v0.15.3' '33'
    $k4 = New-Release 'v0.15.4' '34'
    $zip = "$tmp\assets\Squadala-v0.15.4-windows.zip"
    & "$env:SystemRoot\System32\tar.exe" -a -c -f $zip -C "$tmp\src" 'Squadala-v0.15.4'
    if ($LASTEXITCODE -ne 0) { throw 'tar failed' }
    Write-File "$tmp\assets\Squadala-v0.15.4-windows.sha256" ((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() + "  Squadala-v0.15.4-windows.zip`n")
    $line = '<!-- squadala-notice protocol=34; new=Bosses keep their health. -->'
    $l4 = Write-List 'four' @('v0.15.4') $line
    $l5 = Write-List 'five' @('v0.15.4', 'v0.15.5') $line
    $l3 = Write-List 'three' @('v0.15.3') $line
    $none = "$tmp\missing.json"

    # --- What the window would show (--notice: asked the same way).
    $kit = New-TestKit
    $env:OOT_COOP_UPDATE_API = $l4
    $r = Invoke-Exe '--notice'
    Check ($r[0] -eq 0 -and $r[1] -match '(?m)^shows=box' -and $r[1] -match 'text=A new Squadala is out: v0\.15\.4\r?\n' -and $r[1] -match 'text=You have v0\.15\.3\.' -and $r[1] -match 'text=New: Bosses keep their health\.' -and
        $r[1] -match 'text=It does not play with v0\.15\.3: everyone in your game needs to update\.') "newer: the box, what is new, and that it does not play together [$($r[1] -replace '\r?\n', ' | ')]"
    Write-File "$kit\$H\VERSION.txt" "kit: Squadala-v0.15.3-windows (release v0.15.3)`r`nprotocol: 34`r`n"
    $r = Invoke-Exe '--notice'
    Check ($r[1] -match 'text=It also plays with v0\.15\.3, so your friends can update later\.') 'same protocol: it also plays with this version'
    $env:OOT_COOP_UPDATE_API = Write-List 'plain' @('v0.15.4') ''
    $r = Invoke-Exe '--notice'
    Check ($r[1] -match '(?m)^shows=box' -and $r[1] -match 'text=Everyone in a game should have the same version\.' -and $r[1] -notmatch 'text=New:') 'a release that does not say: no "New" row, the neutral words'
    $env:OOT_COOP_UPDATE_API = $l4
    $s = @(foreach ($c in @(@('v0.15.4', 23), @('v0.15.4', 25), @('v0.15.3', 1), @('v0.15.4', -48), @('v0.15.4', 0))) { Set-Later $c[0] $c[1]; Get-Shows }) -join ' '
    Check ($s -ceq 'mark box box box mark') "Later: 23 hours ago only the mark; 25 hours ago, for another version, or a time to come: the box; just now the mark [$s]"
    Set-Later 'v0.15.4' 1; $env:OOT_COOP_UPDATE_API = $l5
    Check ((Get-Shows) -ceq 'box') 'Later for v0.15.4: v0.15.5 is told at once'
    Set-Later '' 0; $env:OOT_COOP_UPDATE_API = $l4
    Write-File "$kit\$H\coop-options.ini" "auto_update = no`r`n"; $a = Get-Shows
    Write-File "$kit\$H\coop-options.ini" "auto_update = yes`r`n"; $b = Get-Shows
    Write-File "$kit\$H\coop-options.ini" "auto_update = ask`r`n"
    Check ("$a $b" -ceq 'mark box') "auto_update = no: only the mark; yes: the box [$a $b]"
    $env:OOT_COOP_UPDATE_API = $l3; $a = Get-Shows; $env:OOT_COOP_UPDATE_API = $none; $b = Get-Shows
    Check ("$a $b" -ceq 'nothing nothing') "nothing newer, or no answer: nothing is shown [$a $b]"
    Write-File "$kit\update-in-progress.txt" 'Update.bat was updating this kit from v0.15.2 to v0.15.3. Run it again.'
    $r = Invoke-Exe '--notice'
    Check ($r[1] -match '(?m)^state=unfinished' -and $r[1] -match '(?m)^shows=box' -and $r[1] -match 'text=The last update did not finish' -and $r[1] -match 'text=Press Finish it before you play\.') "an update that did not finish: its own words [$($r[1] -replace '\r?\n', ' | ')]"
    Remove-Item -LiteralPath "$kit\update-in-progress.txt"
    $env:OOT_COOP_UPDATE_API = $l4

    # --- The pictures: every state at each scale and in high contrast, nothing cut, no row over the buttons.
    Add-Type -AssemblyName System.Drawing
    $pages = 'notice', 'noticeplays', 'noticeunknown', 'noticelong', 'noticegame', 'noticeunfinished', 'noticefailed', 'noticefolder', 'noticeupdating', 'noticeupdated', 'noticemark', 'noticeplay'
    $bad = @(); $noDesk = ''
    foreach ($scale in 100, 125, 150, 175, 200) {
        $env:OOT_COOP_LAUNCHER_SCALE = "$scale"
        foreach ($plain in '', '1') {
            if ($plain -and $scale -notin 100, 200) { continue }
            $env:OOT_COOP_LAUNCHER_PLAIN = $plain
            foreach ($pg in $pages) {
                $png = "$tmp\shots\$pg-$scale$plain.png"
                $r = Invoke-Exe "--shot $pg ""$png"""
                if ($r[0] -eq 4) { $noDesk = $r[1]; continue }
                $size = ''
                if (Test-Path -LiteralPath $png) { $img = [System.Drawing.Image]::FromFile($png); $size = "$($img.Width)x$($img.Height)"; $img.Dispose() }
                if ($r[0] -ne 0 -or $size -ne "$(960 * $scale / 100)x$(600 * $scale / 100)") { $bad += "$pg $scale%${plain}: $($r[0]) $size $($r[1] -replace '\r?\n', ' | ')" }
            }
        }
    }
    $env:OOT_COOP_LAUNCHER_SCALE = '100'; $env:OOT_COOP_LAUNCHER_PLAIN = $null
    Check ($bad.Count -eq 0) "pictures: every state of the box fits at 100 to 200% and in high contrast [$($bad -join '; ')]"
    if ($noDesk) { Write-Host "SKIP the rest needs a desktop: $noDesk" }
    else {
        $r = Invoke-Exe '--order'
        Check ($r[1] -match '(?m)^notice: .*\[Kit and help: a new version is out\] .*\[Update\] \[Later\]\r?$' -and $r[1] -match '(?m)^play: .*\[Kit and help\] ') 'keyboard: the box is Update, then Later; nothing under it is reached'

        # --- The window itself.
        $r = Invoke-Exe '--notice-page early'
        Check ($r[1] -match 'shows=box card=Update to v0\.15\.4 page=8' -and $r[1] -match 'early: page=8 started=False' -and (Read-File "$kit\$H\launcher-ok.txt") -notmatch 'later:') "a press in the first moment does nothing [$($r[1] -replace '\r?\n', ' | ')]"
        $env:OOT_COOP_LAUNCHER_GAME = '1'
        $r = Invoke-Exe '--notice-page update'
        $env:OOT_COOP_LAUNCHER_GAME = '0'
        Check ($r[1] -match 'note=A game is running\. Save and close it, then press Update\.' -and (Read-File "$kit\$H\VERSION.txt") -match 'v0\.15\.3') "a game runs: Update is off and says why [$($r[1] -replace '\r?\n', ' | ')]"
        $r = Invoke-Exe '--notice-page later'
        $ok = Read-File "$kit\$H\launcher-ok.txt"
        Check ($r[1] -match 'later: page=0' -and $ok -match '(?m)^later: v0\.15\.4 \d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ\r?$' -and $ok -match '(?m)^pc: [0-9a-f]{16}\r?$') "Later: back to Play, kept in launcher-ok.txt beside this PC's line [$($r[1] -replace '\r?\n', ' | ')]"
        $r = Invoke-Exe '--notice-page show'
        Check ($r[1] -match 'shows=mark card=Update to v0\.15\.4 page=0') "opened again after Later: only the mark and the card [$($r[1])]"
        Set-Later '' 0
        [void](Invoke-Window '--notice-page play' '')
        $a = Read-File "$kit\$H\played.txt"
        Remove-Item -LiteralPath "$kit\$H\played.txt" -Force -ErrorAction SilentlyContinue
        [void](Invoke-Window '--play -x' '')
        $b = Read-File "$kit\$H\played.txt"
        Check ($a -match '^\[v0\.15\.4\]' -and $b -match '^\[\] -x') "Play after Later tells the start which version; --play never does [$($a.Trim()) | $($b.Trim())]"
        Set-Later '' 0

        # Never asked: --play, and the window right after an update; a script that hangs is ended.
        $real = Read-File "$kit\$H\scripts\update.ps1"
        Write-File "$kit\$H\scripts\update.ps1" "Add-Content -LiteralPath '$tmp\asked.txt' -Value 'asked'; Start-Sleep -Seconds 60"
        [void](Invoke-Window '--play' '')
        $w = Invoke-Window '--updated' 'Updated to'
        Check (-not (Test-Path -LiteralPath "$tmp\asked.txt") -and $w.Alive -and $w.Text -ceq 'Updated to v0.15.3. The next Play may take a few minutes to get the game ready.') "--play and --updated ask nothing; --updated says the version and stays [$($w.Text)]"
        $sw = [Diagnostics.Stopwatch]::StartNew(); $a = Get-Shows; $sec = $sw.Elapsed.TotalSeconds
        Check ($a -ceq 'nothing' -and $sec -gt 14 -and $sec -lt 25 -and (Test-Path -LiteralPath "$tmp\asked.txt")) ("a check that hangs is ended after 15 s: nothing shown [{0:N1} s]" -f $sec)
        Write-File "$kit\$H\scripts\update.ps1" $real

        # The Update now card.
        $bat = "@echo %*> ""%~dp0..\$H\updated.txt""`r`n@exit /b "
        Write-File "$kit\Tools\Update.bat" ($bat + '0')
        $env:OOT_COOP_UPDATE_API = $l3
        $w = Invoke-Window '--notice-page card' 'newest version'
        Check ($w.Alive -and $w.Text -match 'You have the newest version \(v0\.15\.3\)\.$' -and -not (Test-Path -LiteralPath "$kit\$H\updated.txt")) "card, nothing newer: says so, nothing is started [$($w.Text)]"
        Write-File "$kit\$H\stay-on-version.txt" "stay=v0.15.3`r`nleft=v0.15.4`r`n"
        $env:OOT_COOP_UPDATE_API = $l4
        $a = Get-Shows; $r = Invoke-Exe '--notice-page card'
        Check ($a -ceq 'nothing' -and $r[1] -match 'shows=nothing' -and $r[1] -match 'shows=box card=Update to v0\.15\.4') "gone back on purpose: not told by itself, the card offers it [$a; $($r[1] -replace '\r?\n', ' | ')]"
        Remove-Item -LiteralPath "$kit\$H\stay-on-version.txt"
        $env:OOT_COOP_UPDATE_API = $none
        $w = Invoke-Window '--notice-page card' 'You still have'
        Check ($w.Alive -and (Test-Path -LiteralPath "$kit\$H\updated.txt") -and (Read-File "$kit\$H\updated.txt") -notmatch '-Yes') "card, no answer: Tools\Update.bat runs as before, and asks itself [$($w.Text)] [$((Read-File "$kit\$H\updated.txt").Trim())]"

        # Update that ends without a new version: the window stays and says how it went.
        $env:OOT_COOP_UPDATE_API = $l4
        $w = Invoke-Window '--notice-page update' 'newest version'
        Check ($w.Alive -and $w.Text -match 'You have the newest version \(v0\.15\.3\)\.$' -and (Read-File "$kit\$H\updated.txt") -match '^-Yes') "Update that finds nothing newer: says so, the window stays [$($w.Text)]"
        Write-File "$kit\Tools\Update.bat" ($bat + '1')
        $w = Invoke-Window '--notice-page update' 'did not finish'
        Check ($w.Alive -and $w.Text -match 'The update did not finish\. Press Update to try again, or see "Updating by hand" in the setup guide\.$') "Update that fails: the window stays and says so [$($w.Text)]"

        # A folder Windows does not let this program change: said, and nothing is started.
        Remove-Item -LiteralPath "$kit\$H\updated.txt" -Force
        $dir = "$kit\$H"; $acl = Get-Acl -LiteralPath $dir
        $rule = New-Object System.Security.AccessControl.FileSystemAccessRule ([System.Security.Principal.WindowsIdentity]::GetCurrent().User), 'CreateFiles', 'None', 'None', 'Deny'
        $acl.AddAccessRule($rule); Set-Acl -LiteralPath $dir -AclObject $acl
        try { $r = Invoke-Exe '--notice-page update' }
        finally { [void]$acl.RemoveAccessRule($rule); Set-Acl -LiteralPath $dir -AclObject $acl }
        Check ($r[1] -match 'note=Windows does not let Squadala change its folder\.' -and -not (Test-Path -LiteralPath "$kit\$H\updated.txt")) "a protected folder: said, nothing is started [$($r[1] -replace '\r?\n', ' | ')]"

        # --- The real thing: the real Update.bat replaces the running Squadala.exe; the new one opens and says so.
        $kit = New-TestKit
        Write-File "$kit\$H\saves.txt" 'mine'
        $newExe = "$kit\Squadala.exe"
        $si = New-Object System.Diagnostics.ProcessStartInfo $newExe, '--notice-page update'
        $si.UseShellExecute = $false; $si.RedirectStandardOutput = $true; $si.CreateNoWindow = $true
        $p = [System.Diagnostics.Process]::Start($si)
        $o = $p.StandardOutput.ReadToEndAsync()
        $ended = $p.WaitForExit(120000)
        $again = $null
        foreach ($i in 1..40) {
            $again = Get-CimInstance Win32_Process -Filter "Name = 'Squadala.exe'" | Where-Object { $_.ExecutablePath -ieq $newExe -and $_.ProcessId -ne $p.Id }
            if ($again) { break }; Start-Sleep -Milliseconds 250
        }
        Check ($ended -and $p.ExitCode -eq 0 -and (Read-File "$kit\$H\VERSION.txt") -match 'v0\.15\.4' -and [Diagnostics.FileVersionInfo]::GetVersionInfo($newExe).FileVersion -eq '0.15.4.0') "a real update: the kit and the running Squadala.exe are v0.15.4, the old window closed [ended $ended]"
        Check ($again -and $again.CommandLine -match '--updated' -and (Read-File "$kit\$H\saves.txt") -eq 'mine') "a real update: the new Squadala.exe opens by itself with --updated; the player's file stays [$($again.CommandLine -replace '^.*Squadala\.exe"?\s*', '')]"
        foreach ($x in @($p.Id) + @($again | ForEach-Object { $_.ProcessId })) { Stop-Process -Id $x -Force -ErrorAction SilentlyContinue }
        $w = Invoke-Window '--updated' 'Updated to'
        Check ($w.Text -match '^Updated to v0\.15\.4\.') "a real update: its first words [$($w.Text)]"
    }
} finally {
    foreach ($p in @(Get-Process -Name Squadala -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($tmp, [StringComparison]::OrdinalIgnoreCase) })) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
    foreach ($n in $envWas.Keys) { [Environment]::SetEnvironmentVariable($n, $envWas[$n]) }
    foreach ($i in 1..10) { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue; if (-not (Test-Path -LiteralPath $tmp)) { break }; Start-Sleep -Milliseconds 500 }
}
if ($failed) { Write-Host "$failed failed"; exit 1 }
Write-Host 'all passed'
exit 0
