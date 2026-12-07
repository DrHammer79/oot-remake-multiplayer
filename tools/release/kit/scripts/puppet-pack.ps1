# Builds the puppet Link packs from this PC's own copy of the game into the kit's
# emulator (a LayeredFS mod in the emulator's load folder). Nothing from the game is in
# the kit: the packs are made here, from your game's .nup file (read directly, no keys
# needed) or a RomFS dump, and stay on this PC.
# Usage: make-puppet-pack.cmd                          finds the .nup or dump, else asks
#        make-puppet-pack.cmd -Romfs <.nup or folder>  no questions
#        puppet-pack.ps1 -Squadala [-Romfs <.nup>]       Longshot 4 kit: into the Squadala profile (section below)
param([string]$Romfs = '', [switch]$Squadala)

# ---- Squadala on Longshot 4 (design-longshot4-install phase I6): the pack made beside the game build ----------------
# Dot-sourced by longshot-install.ps1's start (Invoke-SquadalaV4Start); run with -Squadala by make-puppet-pack.cmd on a
# kit with Squadala's Longshot 4 program. The emulator flow below this section is unchanged.
# The pack is the Squadala profile's manual mod <profile>\mods\coop-puppet: v4 loads a profile's mods\<name> as
# local/<name>, on unless profile.json says "on": false (v4 profiles.md "mods"; p1-longshot4.md:84-86). It is made from
# the game file the build uses while the builder compiles (design-longshot4.md 4.3: both read the game file, neither
# reads the other's output), into <profile>\mods\_coop-puppet.new (Longshot skips mod folders starting with _). Only a
# WHOLE new pack replaces the one in place (a rename in the same folder), so a window closed during the ~20 min first
# voice make leaves the pack from before in play (design-fix-526 fault 3); the voices made so far stay in the voice
# cache's partial folder (voice_cache.Partial, row 526 phase 2) and the next start carries on from them.
# State, <Squadala home>\pack\: voice-cache\, variants\ (packs kept for other Character Select sets, Save-KitPuppetPack),
# make.txt (a make running: its Python's process id, its folder), make.out / make.err (the pack tool's lines).
function Get-SquadalaPackPaths([string]$SqHome, [string]$ProfileDir) {
    $st = Join-Path $SqHome 'pack'
    return [pscustomobject]@{
        Mod = (Join-Path $ProfileDir 'mods\coop-puppet'); New = (Join-Path $ProfileDir 'mods\_coop-puppet.new')
        State = $st; VoiceCache = (Join-Path $st 'voice-cache'); Variants = (Join-Path $st 'variants')
        Note = (Join-Path $st 'make.txt'); Out = (Join-Path $st 'make.out'); Err = (Join-Path $st 'make.err')
    }
}

function Read-SquadalaPackKeys([string]$Path) {
    $h = @{}
    if (Test-Path -LiteralPath $Path -PathType Leaf) {
        foreach ($l in Get-Content -LiteralPath $Path) { if ($l -match '^\s*([A-Za-z0-9_]+)=(.*)$') { $h[$Matches[1]] = $Matches[2].Trim() } }
    }
    return $h
}

# The pack tool's Python. Longshot 4 carries none (its builder needs no Python, v4 builder.md:9), so: the one in Squadala
# home (python\), else the 0.13 kit's (hookshot\tools\python: Longshot v3.2.0's, the pack's Python until 0.13), else
# that same Python downloaded once into Squadala home: the 'python' windows-x64 line of the tools.lock that
# hookshot\TOOLS.txt pins (SHA-256 checked; Longshot's servers, then the co-op mirror). '' when none (the line said).
# $script:SquadalaPackPython (tests): used as it is.
$script:SquadalaPackPython = ''
function Get-SquadalaPackPython([string]$Kit, [string]$SqHome) {
    if ($script:SquadalaPackPython) { return $script:SquadalaPackPython }
    foreach ($p in (Join-Path $SqHome 'python\python.exe'), (Join-Path $Kit 'hookshot\tools\python\python.exe')) {
        if (Test-Path -LiteralPath $p -PathType Leaf) { return $p }
    }
    $tp = Read-SquadalaPackKeys (Join-Path $Kit 'hookshot\TOOLS.txt')
    $pin = Read-SquadalaPackKeys (Join-Path $Kit 'hookshot\PIN')
    if (-not $tp.release -or -not $tp.lock_sha256 -or "$($pin.repo)" -notmatch '^https://') { return '' }
    $repo = $pin.repo.TrimEnd('/')
    $mirror = if ("$($tp.mirror)" -match '^https://') { $tp.mirror.TrimEnd('/') } else { '' }
    $dl = Join-Path $SqHome 'downloads'
    New-Item -ItemType Directory -Force -Path $dl | Out-Null
    Write-Host "  Getting the puppet pack's Python (once) ..."
    $lock = Join-Path $dl "tools-$($tp.release).lock"
    $why = Get-KitDownload @("$repo/releases/download/$($tp.release)/tools.lock") $lock $tp.lock_sha256 $(if ($mirror) { @("$mirror/tools.lock") } else { @() })
    if ($why) { Write-Host "  The puppet pack's Python could not be downloaded: $why" -ForegroundColor Yellow; return '' }
    foreach ($line in Get-Content -LiteralPath $lock) {
        $f = $line.Trim() -split '\s+'
        if ($f[0] -ne 'tool' -or $f.Count -lt 9 -or $f[1] -ne 'python' -or $f[3] -ne 'windows-x64') { continue }
        $sha = $f[4].ToLowerInvariant()
        $urls = @($f[8..($f.Count - 1)] | Where-Object { $_ -match '^https://' })
        $zip = Join-Path $dl "python-$($sha.Substring(0, 12)).zip"
        $why = Get-KitDownload $urls $zip $sha $(if ($mirror) { @("$mirror/$sha-python.zip") } else { @() })
        if ($why) { Write-Host "  The puppet pack's Python could not be downloaded: $why" -ForegroundColor Yellow; return '' }
        $to = Join-Path $SqHome 'python'
        $tmp = "$to.new"
        if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force }
        New-Item -ItemType Directory -Force -Path $tmp | Out-Null
        $tarArgs = @('-x', '-f', $zip, '-C', $tmp)
        $member = if ($f[7] -eq '-') { '' } else { $f[7].TrimEnd('/') }
        if ($member) { $tarArgs += @("--strip-components=$(@($member -split '/').Count)", "$member/") }
        & "$env:SystemRoot\System32\tar.exe" @tarArgs
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath (Join-Path $tmp 'python.exe'))) {
            Write-Host "  The puppet pack's Python could not be unpacked (tar $LASTEXITCODE). Is the disk full?" -ForegroundColor Yellow
            return ''
        }
        Move-Item -LiteralPath $tmp -Destination $to
        return (Join-Path $to 'python.exe')
    }
    return ''
}

# A make from before that did not end (the window closed, a kill): its Python stopped when it still runs (one make at a
# time: Start Squadala.bat's lock already keeps two starts apart), its half pack removed, its note gone. The pack in
# place was never touched. The line to show, or ''.
function Stop-SquadalaPackLeftover($Paths) {
    $line = ''
    if (Test-Path -LiteralPath $Paths.Note) {
        $id = 0
        [void][int]::TryParse("$(Get-Content -LiteralPath $Paths.Note -TotalCount 1)".Trim(), [ref]$id)
        if ($id -gt 0) {
            $p = Get-Process -Id $id -ErrorAction SilentlyContinue
            if ($p -and "$($p.ProcessName)" -like 'python*') { try { $p.Kill(); [void]$p.WaitForExit(5000) } catch { } }
        }
        Remove-Item -LiteralPath $Paths.Note -Force -ErrorAction SilentlyContinue
        $line = '  The puppet pack''s make was stopped last time: the pack from before stays in play, and the voices made so far are kept: the make carries on from them.'
    }
    if (Test-Path -LiteralPath $Paths.New) {
        if (Remove-KitFolderRetry $Paths.New 10) {
            # (a file held open: the half pack is moved out of the way, the make starts in a clean folder)
            try { Rename-Item -LiteralPath $Paths.New -NewName ('_coop-puppet.old-{0}' -f [DateTime]::UtcNow.Ticks) -ErrorAction Stop } catch { }
        }
    }
    return $line
}

# About how many minutes a make takes before the tool says (design-fix-526: 1 to 4 minutes; with Character Select's
# characters about 20 the first time, their voices made from the game; with voices in the cache they come back).
function Get-SquadalaPackEstimate([bool]$Characters, [bool]$VoicesKept) {
    if ($Characters -and -not $VoicesKept) { return 22 }
    return 4
}

# The pack's line when the window had none from it for 10 s (design-fix-526 fault 2; Owner check I6: it moves at
# least every 10 s and says about how long is left). Left: the pack tool's last "about N min left" (voices.py) less the
# minutes since it; before any: the estimate less the time so far.
function Get-SquadalaPackLine([int]$Seconds, [int]$LeftMin, [int]$SinceLeftSec, [int]$EstimateMin) {
    $so = '{0}:{1:00}' -f [int][math]::Floor($Seconds / 60), ($Seconds % 60)
    $left = if ($LeftMin -gt 0) { $LeftMin - [int][math]::Floor($SinceLeftSec / 60) } else { $EstimateMin - [int][math]::Floor($Seconds / 60) }
    $tail = if ($left -ge 2) { "about $left min left" } elseif ($left -eq 1) { 'about 1 min left' } else { 'longer than expected, still working' }
    return "  Puppet pack... $so so far, $tail"
}

# The whole lines added to $Path since byte $Pos; a line still being written waits for the next call unless $All (the
# writer has ended). @{Lines; Pos}.
function Read-SquadalaNewLines([string]$Path, [long]$Pos, [switch]$All) {
    $r = @{ Lines = @(); Pos = $Pos }
    if (-not (Test-Path -LiteralPath $Path)) { return $r }
    $fs = $null
    try {
        $fs = [System.IO.File]::Open($Path, 'Open', 'Read', 'ReadWrite, Delete')
        if ($fs.Length -le $Pos) { return $r }
        [void]$fs.Seek($Pos, 'Begin')
        $buf = New-Object byte[] ([int]($fs.Length - $Pos))
        $n = $fs.Read($buf, 0, $buf.Length)
        $cut = if ($n -gt 0) { [Array]::LastIndexOf($buf, [byte]10, $n - 1) } else { -1 }
        if ($All) { $cut = $n }
        if ($cut -le 0) { if ($cut -eq 0) { $r.Pos = $Pos + 1 }; return $r }
        $text = [System.Text.Encoding]::UTF8.GetString($buf, 0, $cut)
        $r.Lines = @($text -split '\n' | ForEach-Object { $_.TrimEnd([char]13) } | Where-Object { $_ -ne '' -or -not $All })
        $r.Pos = $Pos + [math]::Min($n, $cut + 1)
    } catch { } finally { if ($fs) { $fs.Dispose() } }
    return $r
}

# Starts the make when one is needed, beside whatever runs next (the builder). Returns the make for
# Update-/Wait-SquadalaPackMake, or $null when there is nothing to wait for (the line why was said). $Force: made even
# when the pack in place is up to date (make-puppet-pack.cmd).
function Start-SquadalaPackMake([string]$Kit, [string]$SqHome, [string]$ProfileDir, [string]$Game, [switch]$Force) {
    $p = Get-SquadalaPackPaths $SqHome $ProfileDir
    $toolDir = Join-Path $Kit 'tools\puppet_pack'
    $tool = Join-Path $toolDir 'build.py'
    if (-not (Test-Path -LiteralPath $tool)) { Write-Host "  No puppet pack: this kit has no pack tool ($tool)." -ForegroundColor Yellow; return $null }
    New-Item -ItemType Directory -Force -Path $p.State | Out-Null
    $stopped = Stop-SquadalaPackLeftover $p
    if ($stopped) { Write-Host $stopped }
    $manifest = Join-Path $p.Mod 'coop_puppet.json'
    if (-not $Force -and -not (Test-KitPuppetPackStale $manifest $toolDir)) {
        Write-Host '  puppet pack: up to date (made again only when the pack tool, the Character Select characters or a pack file change)'
        return $null
    }
    if (-not $Force) {
        $back = Restore-KitPuppetPack $Kit $p.Mod $toolDir $p.Variants
        if ($back) { Write-Host $back; return $null }
    }
    if (-not $Game -or -not (Test-Path -LiteralPath $Game)) {
        Write-Host '  No puppet pack this time (no game file to make it from): the other players show as names only.' -ForegroundColor Yellow
        return $null
    }
    $python = Get-SquadalaPackPython $Kit $SqHome
    if (-not $python) {
        Write-Host '  No puppet pack this time (no Python for the pack tool): the other players show as names only. The next start tries again.' -ForegroundColor Yellow
        return $null
    }
    # (the voices the 0.13 kit made are kept: its cache moves to Squadala home once, row 490's ~20 min not paid again)
    $oldCache = Join-Path $Kit 'hookshot\voice-cache'
    if (-not (Test-Path -LiteralPath $p.VoiceCache) -and (Test-Path -LiteralPath $oldCache)) { [void](Move-KitFolder $oldCache $p.VoiceCache) }
    $kept = [bool](Get-ChildItem -LiteralPath $p.VoiceCache -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -notlike '.partial-*' } | Select-Object -First 1)
    $cs = Get-KitCharacterSelectSeen (Join-Path $p.New 'coop_puppet.json')
    $estimate = Get-SquadalaPackEstimate ([bool]$cs) $kept
    $why = if (Test-Path -LiteralPath $manifest) { Get-PuppetPackHint $manifest $toolDir } else { 'Puppet pack: none yet.' }
    if ($why) { Write-Host "  $((($why -split '\. ')[0]).TrimEnd('.'))." }
    $words = if ($estimate -gt 4) { 'about 20 minutes this first time: the Character Select characters'' voices are made from your game, then kept' } else { '1 to 4 minutes' }
    Write-Host "  Making the puppet pack beside the game build (how you see the other players; $words). Its lines count up below. Closing the window is safe: the next start carries on."
    $packArgs = @('-X', 'utf8') + @(Get-KitPackArgs $tool $Game $p.New $p.VoiceCache) + @(Get-KitFormsPackArgs (Join-Path $Kit 'hookshot'))
    foreach ($f in $p.Out, $p.Err) { Remove-Item -LiteralPath $f -Force -ErrorAction SilentlyContinue }
    # (-NoNewWindow: the make belongs to this window, so closing it stops the make too; the next start carries on)
    $proc = Start-Process -FilePath $python -ArgumentList (Join-SquadalaArgs $packArgs) -WorkingDirectory $p.State -NoNewWindow -PassThru -RedirectStandardOutput $p.Out -RedirectStandardError $p.Err
    [void]$proc.Handle   # (keeps ExitCode readable after the exit)
    [System.IO.File]::WriteAllText($p.Note, ('{0}{2}{1}{2}' -f $proc.Id, $p.New, [char]10))
    $now = [DateTime]::UtcNow
    return [pscustomobject]@{
        Proc = $proc; Paths = $p; Kit = $Kit; ToolDir = $toolDir; Start = $now; SaidAt = $now; EstimateMin = $estimate
        LeftMin = 0; LeftAt = $now; OutPos = [long]0; ErrPos = [long]0; Done = $false; Ok = $false
    }
}

# One look at a make: its new lines to the window, the pack's line when it said nothing for 10 s, and at its end
# Complete-SquadalaPackMake. Call it about once a second. $true while it runs.
function Update-SquadalaPackMake($M) {
    if (-not $M -or $M.Done) { return $false }
    $ended = [bool]$M.Proc.HasExited
    $now = [DateTime]::UtcNow
    foreach ($s in @(@('Out', 'OutPos'), @('Err', 'ErrPos'))) {
        $r = Read-SquadalaNewLines $M.Paths.($s[0]) $M.($s[1]) -All:$ended
        $M.($s[1]) = $r.Pos
        foreach ($l in $r.Lines) {
            if ($l -match 'about (\d+) min left') { $M.LeftMin = [int]$Matches[1]; $M.LeftAt = $now }
            Write-Host "    $l"
            $M.SaidAt = $now
        }
    }
    if ($ended) { Complete-SquadalaPackMake $M; return $false }
    if (($now - $M.SaidAt).TotalSeconds -ge 10) {
        Write-Host (Get-SquadalaPackLine ([int]($now - $M.Start).TotalSeconds) $M.LeftMin ([int]($now - $M.LeftAt).TotalSeconds) $M.EstimateMin)
        $M.SaidAt = $now
    }
    return $true
}

# The make's end: a whole new pack (exit 0 and its coop_puppet.json) takes the place of the one before (that one kept
# in variants\ for its Character Select set, Save-KitPuppetPack); anything else leaves the pack before in place and
# removes the half one. Sets $M.Ok; the make's note goes.
function Complete-SquadalaPackMake($M) {
    $p = $M.Paths
    $code = $null
    try { $code = $M.Proc.ExitCode } catch { }
    $M.Done = $true
    if ($code -eq 0 -and (Test-Path -LiteralPath (Join-Path $p.New 'coop_puppet.json'))) {
        if (Test-Path -LiteralPath $p.Mod) {
            [void](Save-KitPuppetPack $M.Kit $p.Mod 2 $p.Variants)
            if (Test-Path -LiteralPath $p.Mod) { [void](Remove-KitFolderRetry $p.Mod 10) }
        }
        if (-not (Test-Path -LiteralPath $p.Mod)) {
            try { Rename-Item -LiteralPath $p.New -NewName (Split-Path -Leaf $p.Mod) -ErrorAction Stop; $M.Ok = $true } catch { }
        }
        if ($M.Ok) { Write-Host '  Puppet pack: made.' -ForegroundColor Green }
        else { Write-Host "  The puppet pack was made but could not be put in place (a file in $($p.Mod) is held open): this start plays without it." -ForegroundColor Yellow }
    } else {
        [void](Remove-KitFolderRetry $p.New 10)
        $had = Test-Path -LiteralPath (Join-Path $p.Mod 'coop_puppet.json')
        $how = if ($had) { 'the one from before stays, so the game starts with it' } else { 'the game starts, and the other players show as names only until it is made' }
        Write-Host "  The puppet pack could not be made (code $code; the lines above say why): $how. Every start tries again." -ForegroundColor Yellow
    }
    Remove-Item -LiteralPath $p.Note -Force -ErrorAction SilentlyContinue
}

# Waits for a make to end, its lines and the pack's line every 10 s on the way. $true when a new pack is in place.
function Wait-SquadalaPackMake($M) {
    if (-not $M) { return $false }
    while (Update-SquadalaPackMake $M) { Start-Sleep -Milliseconds 1000 }
    return [bool]$M.Ok
}

# Dot-sourced (longshot-install.ps1, tests): the functions only.
if ($MyInvocation.InvocationName -eq '.') { return }

# make-puppet-pack.cmd on a kit with Squadala's Longshot 4 program: the pack made again now into the Squadala profile.
if ($Squadala) {
    $ErrorActionPreference = 'Stop'
    $given = $Romfs   # (longshot-install.ps1 dot-sources this file again: its param block sets $Romfs anew)
    $kit = Split-Path -Parent $PSScriptRoot
    foreach ($f in 'coop-ini.ps1', 'kit-paths.ps1', 'longshot-find.ps1', 'longshot-install.ps1') { . (Join-Path $PSScriptRoot $f) }
    $sq = Get-SquadalaHome
    $profileDir = Join-Path $sq 'profile'
    $pj = Read-LongshotJson (Join-Path $profileDir 'profile.json')
    if (-not $pj) { Write-Host 'Squadala is not set up yet: start "Start Squadala.bat" (it makes the puppet pack too).'; exit 1 }
    if (Get-Process longshot-game -ErrorAction SilentlyContinue) { Write-Host 'Squadala is running: close the game first (it reads the pack when it starts).'; exit 1 }
    $game = if ($given) { $given } else { [string]$pj.game }
    $m = Start-SquadalaPackMake $kit $sq $profileDir $game -Force
    if ($m -and (Wait-SquadalaPackMake $m)) { Write-Host ''; Write-Host 'Done: the puppet pack is made. Start "Start Squadala.bat" to play.' -ForegroundColor Green; exit 0 }
    exit 1
}

# ---- The emulator kit (make-puppet-pack.cmd without Squadala's Longshot 4 program) ----------------------------------
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'kit-paths.ps1')
$kit = Split-Path -Parent $PSScriptRoot
$user = Join-Path $kit 'emulator\user'
$tool = Join-Path $kit 'tools\puppet_pack\build.py'
if (-not (Test-Path $tool)) { Write-Host "Not found: $tool"; exit 1 }

# A copied kit must write into its own load folder, not the first copy's.
$fixed = Repair-KitPaths $user
if ($fixed) { Write-Host "This kit was copied: pointed $($fixed -join ', ') at $user" }

# Python: the one in the kit, else the PC's own.
$python = $null
$bundled = Join-Path $kit 'python\python.exe'
if (Test-Path $bundled) { $python = @($bundled) }
elseif (Get-Command py.exe -ErrorAction SilentlyContinue) { $python = @('py.exe', '-3') }
elseif (Get-Command python.exe -ErrorAction SilentlyContinue) { $python = @('python.exe') }
if (-not $python) {
    Write-Host 'No Python found. Install Python 3 from python.org, then in a Command Prompt:'
    Write-Host '  py -m pip install zstandard numpy   (numpy: the character voices; without it they are silent)'
    exit 1
}
$exe = $python[0]; $pre = @($python | Select-Object -Skip 1)
# Windows PowerShell stops on a native program's error output under 'Stop'; this one
# is expected (no zstandard), so let it through.
$ErrorActionPreference = 'Continue'
& $exe @pre -c 'import zstandard' 2>$null
$ErrorActionPreference = 'Stop'
if ($LASTEXITCODE -ne 0) {
    Write-Host 'Python is missing the zstandard package. In a Command Prompt:'
    Write-Host "  $($python -join ' ') -m pip install zstandard"
    exit 1
}
# numpy only makes the character voices from your game's own clips (docs/puppet.md); the pack itself needs only
# zstandard (as in 0.11.12). Without numpy, try pip once (short time limit: an offline PC must not wait); else the
# pack is made anyway and those characters are silent (build.py: voices.silent(), never Link's clips, never a stop).
$ErrorActionPreference = 'Continue'
& $exe @pre -c 'import numpy' 2>$null
if ($LASTEXITCODE -ne 0) {
    Write-Host 'Python is missing the numpy package (it makes the character voices). Trying pip ...'
    & $exe @pre -m pip install --user --disable-pip-version-check --retries 1 --timeout 15 numpy *>$null
    & $exe @pre -c 'import numpy' 2>$null
    if ($LASTEXITCODE -ne 0) {
        Write-Host 'numpy could not be installed: the pack is made, and Character Select''s characters are silent.'
        Write-Host "  For their voices, in a Command Prompt: $($python -join ' ') -m pip install numpy, then run make-puppet-pack.cmd again."
    }
}
$ErrorActionPreference = 'Stop'

# The game check: finds the game's .nup in the emulator's game list folders, else the
# emulator's RomFS dump, and says, one line per problem, what is wrong and what to do.
$check = Join-Path $kit 'tools\puppet_pack\dumpcheck.py'
function Test-Dump([string[]]$More) {
    $out = & $exe @pre -I $check --user-dir $user @More
    $code = $LASTEXITCODE
    $found = $null
    foreach ($line in $out) {
        if ($line -like 'romfs=*') { $found = $line.Substring(6) } else { Write-Host $line }
    }
    return @{ Code = $code; Romfs = $found }
}

if (-not $Romfs) {
    $r = Test-Dump @()
    if ($r.Code -eq 0) {
        $Romfs = $r.Romfs
        Write-Host "Found the game files: $Romfs"
    } else {
        Write-Host ''
        Write-Host "Type (or drag in here) your game's .nup file, or the folder of a RomFS dump (the one that holds Pack, Model, AS, RSDB and System); press Enter to stop."
        $answer = Read-Host 'Game .nup or romfs folder'
        if (-not $answer) { exit 1 }
        $Romfs = $answer.Trim().Trim('"')
    }
}
$r = Test-Dump @('--romfs', $Romfs)
if ($r.Code -ne 0) { Write-Host 'Fix it as above, then run make-puppet-pack.cmd again.'; exit 1 }
$Romfs = $r.Romfs

# The longest file it writes; Python (and the emulator) cannot use paths past 259
# characters unless Windows long paths are on.
$loadDir = Get-KitLoadDir $user
$longest = Join-Path $loadDir '0400486024DEC000\coop-puppet\romfs\System\Resource\ResourceSizeTable.Product.111.Nin_Ounce_NVN2.rsizetable.zs.tmp'
if ($longest.Length -gt 259) {
    Write-Host "The kit folder is too deep for Windows ($($longest.Length) characters in the longest path, 259 at most)."
    Write-Host 'Move the kit to a shorter folder, for example C:\Squadala, and run this again.'
    exit 1
}

Write-Host "Building the puppet packs into $loadDir ..."
# --enemy-forms: enemy forms are on from 0.13.2 (kit-paths.ps1 Get-KitPackArgs has it too).
# --voice-cache (row 490): the Character Select voices made once are kept in hookshot\voice-cache (no MANIFEST names it,
# so an update keeps it) and put back instead of made again.
& $exe @pre -I $tool --romfs $Romfs --user-dir $user --enemy-forms --voice-cache (Join-Path $kit 'hookshot\voice-cache')
if ($LASTEXITCODE -ne 0) { Write-Host "The pack build failed ($LASTEXITCODE)."; exit 1 }
Write-Host 'Done. Start Host.bat or Join.bat; the emulator log shows "LayeredFS patches applied" when it loads the game.'
