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
    OOT_COOP_LAUNCHER_ASKS = $null; OOT_COOP_UPDATE_API = $null; OOT_COOP_VERIFY_NO_AUTH_CHECK = '1'; OOT_COOP_UPDATE_LATER = $null }
foreach ($n in $envNow.Keys) { $envWas[$n] = [Environment]::GetEnvironmentVariable($n); [Environment]::SetEnvironmentVariable($n, $envNow[$n]) }
New-Item -ItemType Directory -Force -Path "$tmp\home", "$tmp\links", "$tmp\shots", "$tmp\assets" | Out-Null

# --- Two releases: v0.15.3 (the kit) and v0.15.4, each with its own Squadala.exe.
$H = 'Squadala files'
& (Join-Path $release 'make_update_bat.ps1') -Out "$tmp\Update.bat" | Out-Null
function New-Release([string]$Tag, [string]$Protocol) {
    $k = "$tmp\src\Squadala-$Tag"
    $own = @("$H\scripts\start.ps1", "$H\scripts\update.ps1", "$H\scripts\kit-layout.ps1", "$H\scripts\longshot-install.ps1", "$H\longshot4\Longshot.exe", "$H\hookshot\hookshot_coop.dll",
        'Tools\Update.bat', 'Start Squadala.bat', 'Start Squadala Local Co-op.bat', 'collect-logs.cmd', 'Squadala.exe')
    foreach ($rel in $own) { Write-File "$k\$rel" "$Tag $rel" }
    Copy-Item -LiteralPath "$tmp\Update.bat" -Destination "$k\Tools\Update.bat" -Force
    foreach ($f in 'update.ps1', 'kit-layout.ps1') { Copy-Item -LiteralPath "$scripts\$f" -Destination "$k\$H\scripts\$f" -Force }
    foreach ($n in 'Start Squadala.bat', 'Start Squadala Local Co-op.bat') { Write-File "$k\$n" "@echo [%OOT_COOP_UPDATE_LATER%] %*> ""%~dp0$H\played.txt""`r`n" }
    Write-File "$k\$H\longshot4\squadala-program.json" '{"made_for":"v4.3.1","bases":[]}'
    Write-File "$k\$H\coop-options.ini" "auto_update = ask`r`n"
    Write-File "$k\$H\VERSION.txt" "kit: Squadala-$Tag-windows (release $Tag)`r`nprotocol: $Protocol`r`n"
    [System.IO.File]::WriteAllLines("$k\$H\MANIFEST.txt", [string[]](@("$H\MANIFEST.txt", "$H\VERSION.txt", "$H\longshot4\squadala-program.json") + $own))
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
# A program whose start hangs, as with an antivirus that holds it: Windows gives this test the file first (an oplock), and
# whoever starts it waits until the hold is disposed.
Add-Type -TypeDefinition @'
using System; using System.IO; using System.Runtime.InteropServices; using Microsoft.Win32.SafeHandles;
public static class NoticeHold {
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] static extern SafeFileHandle CreateFileW(string f, uint access, uint share, IntPtr sec, uint how, uint flags, IntPtr t);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool DeviceIoControl(SafeFileHandle h, uint code, IntPtr i, uint il, IntPtr o, uint ol, out uint got, IntPtr overlapped);
    public static SafeFileHandle On(string f) {
        SafeFileHandle h = CreateFileW(f, 0x80000000, 7, IntPtr.Zero, 3, 0x40000000, IntPtr.Zero);
        IntPtr o = Marshal.AllocHGlobal(64);
        for (int i = 0; i < 64; i++) Marshal.WriteByte(o, i, 0);
        uint got;
        if (h.IsInvalid || DeviceIoControl(h, 0x00090008, IntPtr.Zero, 0, IntPtr.Zero, 0, out got, o) || Marshal.GetLastWin32Error() != 997) throw new IOException("no hold");
        return h;
    }
    // Kit.Starting around Kit.OnThread and Kit.StartAside: as it returns (nothing started yet), after the start, and for an ask that starts nothing.
    public static string Counts(Type kit) {
        var starting = kit.GetProperty("Starting"); var run = kit.GetMethod("OnThread"); var aside = kit.GetMethod("StartAside");
        string said = "";
        foreach (bool starts in new bool[] { true, false }) {
            var go = new System.Threading.ManualResetEvent(false); var started = new System.Threading.ManualResetEvent(false); var end = new System.Threading.ManualResetEvent(false);
            bool one = starts;
            System.Threading.ThreadStart ask = delegate {
                go.WaitOne();
                if (one) {
                    var si = new System.Diagnostics.ProcessStartInfo(Environment.SystemDirectory + "\\where.exe", "/?"); si.UseShellExecute = false; si.CreateNoWindow = true; si.RedirectStandardOutput = true;
                    using (var p = (System.Diagnostics.Process)aside.Invoke(null, new object[] { si })) { p.StandardOutput.ReadToEnd(); p.WaitForExit(); }
                    started.Set(); end.WaitOne();
                }
            };
            run.Invoke(null, new object[] { ask });
            said += starting.GetValue(null, null) + " ";
            go.Set();
            if (one) started.WaitOne(20000);
            else for (int i = 0; i < 100 && (bool)starting.GetValue(null, null); i++) System.Threading.Thread.Sleep(50);
            said += starting.GetValue(null, null) + " ";
            end.Set();
        }
        return said.Trim();
    }
}
'@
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
    $pages = 'notice', 'noticeplays', 'noticeunknown', 'noticelong', 'noticegame', 'noticestart', 'noticeunfinished', 'noticefailed', 'noticefolder', 'noticeupdating', 'noticeupdated', 'noticemark', 'noticeplay'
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
        Check ($r[1] -match 'about=A new Squadala is out: v0\.15\.4\. You have v0\.15\.3\. New: Bosses keep their health\. It also plays with v0\.15\.3, .* A game is running\.') 'a screen reader gets the whole box, with why Update is off'
        $m = New-Object System.Threading.Mutex $false, 'Local\Squadala-launcher-start'
        try { $r = Invoke-Exe '--notice-page update' } finally { $m.Dispose() }
        Check ($r[1] -match 'note=Squadala is starting or updating\. Try again in a moment\.') "another window starts or updates: said as that, not as a game [$($r[1] -replace '\r?\n', ' | ')]"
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

        # The start of the check itself hangs: Play and closing do not wait for it, and the card goes on to Tools\Update.bat.
        $bat = "@echo %*> ""%~dp0..\$H\updated.txt""`r`n@exit /b "
        Write-File "$kit\Tools\Update.bat" ($bat + '0')
        Copy-Item -LiteralPath "$env:SystemRoot\System32\where.exe" -Destination "$tmp\asks.exe"
        Write-File "$kit\$H\scripts\local-page.ps1" 'exit 0'
        $env:OOT_COOP_LAUNCHER_ASKS = "$tmp\asks.exe"
        foreach ($c in @(@('held', 'Play'), @('heldclose', 'closing'), @('heldpages', 'opening Local co-op, Randomizer and Join'))) {
            Remove-Item -LiteralPath "$kit\$H\played.txt" -Force -ErrorAction SilentlyContinue
            $si = New-Object System.Diagnostics.ProcessStartInfo "$kit\Squadala.exe", "--notice-page $($c[0])"
            $si.UseShellExecute = $false; $si.RedirectStandardOutput = $true; $si.CreateNoWindow = $true
            $hold = [NoticeHold]::On("$tmp\asks.exe")
            try {
                $p = [System.Diagnostics.Process]::Start($si)
                $next = $p.StandardOutput.ReadLineAsync()
                $said = if ($next.Wait(12000)) { "$($next.Result)" } else { 'nothing in 12 s' }
                if ($c[0] -eq 'heldpages') { $slow = $said; $next = $p.StandardOutput.ReadLineAsync(); $said = if ($next.Wait(12000)) { "$($next.Result)" } else { 'nothing in 12 s' }; if ($slow -notlike 'Windows is slow to start programs now.*') { $said = "$slow | $said" } }
                foreach ($i in 1..20) { if ($c[0] -ne 'held' -or (Test-Path -LiteralPath "$kit\$H\played.txt")) { break }; Start-Sleep -Milliseconds 250 }
                $played = Test-Path -LiteralPath "$kit\$H\played.txt"
            } finally { $hold.Dispose() }
            # (Windows lets a program go only when the start it is in is let go: its window is closed by then)
            $ended = $p.WaitForExit(15000)
            if (-not $ended) { $p.Kill(); [void]$p.WaitForExit(5000) }
            $ms = if ($said -match '^held: asking=True started=(\w+) ms=(\d+)$') { [int]$Matches[2] } else { -1 }
            Check ($ended -and $ms -ge 0 -and $ms -lt $(if ($c[0] -eq 'heldpages') { 3000 } else { 1500 }) -and $played -eq ($c[0] -eq 'held')) "the check's start hangs: $($c[1]) goes on at once [$said; ended $ended]"
        }
        $hold = [NoticeHold]::On("$tmp\asks.exe")
        try { $w = Invoke-Window '--notice-page card' 'You still have' } finally { $hold.Dispose() }
        Check ($w.Alive -and $w.Text -match 'You still have v0\.15\.3\.$' -and (Test-Path -LiteralPath "$kit\$H\updated.txt")) "the check's start hangs: the card gives up by itself and runs Tools\Update.bat [$($w.Text)]"
        Remove-Item -LiteralPath "$kit\$H\updated.txt" -Force -ErrorAction SilentlyContinue
        # Two pages while a start hangs. Randomizer, opened then: read once the hold is gone. Join, when the hold is on its own
        # program: Refresh is back by itself, and Play then gives the game the same Windows error mode as any other Play.
        $env:OOT_COOP_UPDATE_API = $l3
        $said = @()
        function Invoke-Held([string]$What, [string]$File, [bool]$LetGo) {
            $si = New-Object System.Diagnostics.ProcessStartInfo "$kit\Squadala.exe", "--notice-page $What"
            $si.UseShellExecute = $false; $si.RedirectStandardOutput = $true; $si.CreateNoWindow = $true
            $hold = [NoticeHold]::On($File); $p = $null; $out = @()
            try {
                $p = [System.Diagnostics.Process]::Start($si)
                foreach ($i in 1, 2) {
                    $next = $p.StandardOutput.ReadLineAsync()
                    $out += if ($next.Wait(25000)) { "$($next.Result)" } else { 'nothing in 25 s'; break }
                    if ($LetGo) { $hold.Dispose() }
                }
                if (-not $LetGo) { foreach ($i in 1..40) { if (Test-Path -LiteralPath "$kit\$H\played.txt") { break }; Start-Sleep -Milliseconds 250 } }
            } finally { $hold.Dispose(); if ($p -and -not $p.WaitForExit(15000)) { $p.Kill(); [void]$p.WaitForExit(5000) } }
            return $out -join ' | '
        }
        $a = Invoke-Held 'heldseed' "$tmp\asks.exe" $true
        Check ($a -ceq 'opened: starting=True | seed: read=True') "Randomizer opened while a start hangs: read once it is let go [$a]"
        $env:OOT_COOP_LAUNCHER_ASKS = $null
        Add-Type -OutputType ConsoleApplication -OutputAssembly "$kit\$H\mode.exe" -TypeDefinition 'using System; using System.Runtime.InteropServices; static class M { [DllImport("kernel32.dll")] static extern uint GetErrorMode(); static void Main() { Console.WriteLine("mode " + GetErrorMode().ToString("x")); } }'
        $start = Read-File "$kit\Start Squadala.bat"
        Write-File "$kit\Start Squadala.bat" "@""%~dp0$H\mode.exe""> ""%~dp0$H\mode.txt""`r`n@move /y ""%~dp0$H\mode.txt"" ""%~dp0$H\played.txt"" >nul`r`n"
        New-Item -ItemType Directory -Force -Path "$kit\$H\server" | Out-Null
        Copy-Item -LiteralPath "$env:SystemRoot\System32\where.exe" -Destination "$kit\$H\server\coop_server.exe"
        Remove-Item -LiteralPath "$kit\$H\played.txt" -Force -ErrorAction SilentlyContinue
        [void](Invoke-Window '--play' ''); $plain = (Read-File "$kit\$H\played.txt").Trim()
        Remove-Item -LiteralPath "$kit\$H\played.txt" -Force -ErrorAction SilentlyContinue
        $a = Invoke-Held 'heldrooms' "$kit\$H\server\coop_server.exe" $false; $b = (Read-File "$kit\$H\played.txt").Trim()
        Check ($a -ceq 'opened: asking=True | rooms: asking=False starting=True Refresh') "Join, its program's start hangs: Refresh is back by itself [$a]"
        Check ($plain -match '^mode [0-9a-f]+$' -and $b -ceq $plain) "Play while that start hangs: the game gets the usual Windows error mode [$b, as a rule $plain]"
        Remove-Item -LiteralPath "$kit\$H\server", "$kit\$H\mode.exe", "$kit\$H\played.txt" -Recurse -Force -ErrorAction SilentlyContinue
        Write-File "$kit\Start Squadala.bat" $start
        $a = [NoticeHold]::Counts([System.Reflection.Assembly]::Load([System.IO.File]::ReadAllBytes("$kit\Squadala.exe")).GetType('Squadala.Kit'))
        Check ($a -ceq 'True False True False') "a start on another thread counts from the ask on, until it is done or was none [$a]"

        # The Update now card.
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
        $w = Invoke-Window '--notice-page update' 'did not finish|newest version'
        Check ($w.Alive -and $w.Text -match 'The update did not finish\.' -and (Read-File "$kit\$H\updated.txt") -match '^-Yes') "Update that ends 0 and changed nothing, with v0.15.4 out: not told as the newest version [$($w.Text)]"
        # Half installed: the new VERSION.txt, and the updater's own marker still there.
        $half = "@echo kit: Squadala-v0.15.4-windows (release v0.15.4)> ""%~dp0..\$H\VERSION.txt""`r`n"
        $was = Read-File "$kit\$H\VERSION.txt"
        Write-File "$kit\Tools\Update.bat" ($half + "@echo Update.bat was updating this kit> ""%~dp0..\update-in-progress.txt""`r`n@exit /b 0`r`n")
        $w = Invoke-Window '--notice-page update' 'did not finish|Updated to'
        Check ($w.Alive -and $w.Text -match 'The update did not finish\.' -and $w.Text -notmatch 'Updated to') "Update that ends 0 with update-in-progress.txt left: not told as done [$($w.Text)]"
        $w = Invoke-Window '--updated' 'Updated to' 8
        Check ($w.Alive -and $w.Text -notmatch 'Updated to') "--updated with update-in-progress.txt left: does not say Updated [$($w.Text)]"
        Write-File "$kit\Tools\Update.bat" "@exit /b 0`r`n"
        $w = Invoke-Window '--notice-page update' 'did not finish\. |Updated to'
        Check ($w.Alive -and $w.Text -match 'The update did not finish\. Press Finish it to try again' -and $w.Text -notmatch 'Updated to') "Finish it that ends 0 and leaves the marker: not told as done [$($w.Text)]"
        Remove-Item -LiteralPath "$kit\update-in-progress.txt" -Force
        Write-File "$kit\$H\VERSION.txt" $was
        # An antivirus took the new Squadala.exe.
        Write-File "$kit\Tools\Update.bat" ($half + "@move /y ""%~dp0..\Squadala.exe"" ""%~dp0..\taken.exe"" >nul`r`n@exit /b 0`r`n")
        $w = Invoke-Window '--notice-page update' 'did not open'
        Check ($w.Alive -and $w.Text -match 'Updated to v0\.15\.4, but Windows did not open Squadala\.exe\. Double-click "Start Squadala\.bat"\.$') "updated, and Squadala.exe is gone: says what to open [$($w.Text)]"
        Move-Item -LiteralPath "$kit\taken.exe" -Destination "$kit\Squadala.exe" -Force
        Write-File "$kit\$H\VERSION.txt" $was
        # A going back that was finished is no update.
        Write-File "$kit\$H\stay-on-version.txt" "stay=v0.15.3`r`nleft=v0.15.4`r`n"
        $w = Invoke-Window '--updated' 'v0\.15\.3'
        Check ($w.Text -match '^Squadala is now v0\.15\.3\.') "gone back: not called an update [$($w.Text)]"
        Remove-Item -LiteralPath "$kit\$H\stay-on-version.txt"
        # The real first lines of Update.bat over a script that fails, crashes or ends well: what the window's cmd gets.
        $head = [System.IO.File]::ReadAllText("$release\kit\update-bat-head.cmd").Replace("`r`n", "`n").TrimEnd("`n")
        Write-File "$tmp\codes\Revert.bat" ([System.IO.File]::ReadAllText("$release\kit\Tools\Revert.bat").Replace("`r`n", "`n").Replace("`n", "`r`n"))
        $codes = @(foreach ($bat1 in 'Update.bat', 'Revert.bat') { foreach ($end in '[Environment]::Exit(-5)', 'exit 1', 'exit 0') {
            Write-File "$tmp\codes\Update.bat" "$head`n#UPDATE-PS1#`nparam([string]`$Kit, [switch]`$Yes, [switch]`$Revert)`n$end`n".Replace("`n", "`r`n")
            $si = New-Object System.Diagnostics.ProcessStartInfo "$env:SystemRoot\System32\cmd.exe", "/d /c """"$tmp\codes\$bat1"" -Yes"""
            $si.UseShellExecute = $false; $si.RedirectStandardInput = $true; $si.RedirectStandardOutput = $true; $si.CreateNoWindow = $true
            $p = [System.Diagnostics.Process]::Start($si); $p.StandardInput.Close(); [void]$p.StandardOutput.ReadToEnd(); $p.WaitForExit(); $p.ExitCode
        } }) -join ' '
        Check ($codes -ceq '1 1 0 1 1 0') "Update.bat and Revert.bat: a code below 0 and a failure end 1, a good end 0 [$codes]"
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
