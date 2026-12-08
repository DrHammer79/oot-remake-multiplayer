# Tests for the kit layout library (tools/release/kit/scripts/kit-layout.ps1; design reports/design-kit-cleanup.md K1).
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\release\tests\kit_layout_test.ps1
# Fake old kits, one per tag v0.10.1..v0.13.7 (tests\fixtures\old-kit-tops.txt: the names each tag's kit builder put at
# its top) plus a kit updated 3 times (backup-*\, previous\, release zips, a stray older launcher, unknown files, a
# fake save in emulator\user\, the folder still named Squadala-v0.13.5): the plan, the move, a stop after EVERY step
# then a second run (= the same tree as an unbroken move), an error half way (= put back), Undo (= the old tree, the
# new version kept in previous\<new>\) and forward -> undo -> forward (= one forward). No game, no network.
# Exits 1 when a check fails.
$ErrorActionPreference = 'Stop'
$release = Split-Path -Parent $PSScriptRoot
. (Join-Path $release 'kit\scripts\kit-layout.ps1')

$failed = 0
function Check([bool]$Ok, [string]$What) {
    if ($Ok) { Write-Host "ok   $What" } else { Write-Host "FAIL $What"; $script:failed++ }
}

$root = Join-Path ([System.IO.Path]::GetTempPath()) ("kit layout test " + [guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Path $root | Out-Null

# --- The fixture: [tag] sections of top names (a folder ends in \), and [runtime].
$tops = [ordered]@{}
$section = ''
foreach ($line in [System.IO.File]::ReadAllLines((Join-Path $PSScriptRoot 'fixtures\old-kit-tops.txt'))) {
    if (-not $line -or $line.StartsWith('#')) { continue }
    if ($line -match '^\[(.+)\]$') { $section = $Matches[1]; $tops[$section] = New-Object System.Collections.Generic.List[string]; continue }
    $tops[$section].Add($line)
}
Check ($tops.Count -ge 24) "fixture has every tag v0.10.1..v0.13.7 and [runtime] ($($tops.Count) sections)"
# Every top file an old kit shipped is in the library's list (else it would stay at the top as "not Squadala's").
$missing = @()
foreach ($t in @($tops.Keys | Where-Object { $_ -ne 'runtime' })) {
    foreach ($n in $tops[$t]) {
        if ($n.EndsWith('\')) {
            $d = $n.TrimEnd('\')
            if ($KitOldDirs -notcontains $d -and $KitLayoutPlayerItems -notcontains $d) { $missing += "$t $n" }
        } elseif ($KitOldTopFiles -notcontains $n -and $KitLayoutPlayerItems -notcontains $n) { $missing += "$t $n" }
    }
}
foreach ($n in $tops['runtime']) {
    $d = $n.TrimEnd('\')
    if ($KitOldDirs -notcontains $d -and $KitLayoutPlayerItems -notcontains $d -and $KitOldTopFiles -notcontains $d -and
        $d -ne 'update-in-progress.txt' -and $d -notmatch $KitLayoutPlayerPattern.Replace('.+', '.*')) { $missing += "runtime $n" }
}
Check (-not $missing.Count) "every fixture name is known to kit-layout.ps1 $($missing -join '; ')"

# --- Fakes
function Write-Fake([string]$Path, [string]$Text) {
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Path) | Out-Null
    [System.IO.File]::WriteAllText($Path, $Text)
}
# An old kit of $Tag at $Top: every fixture name (a folder gets two own files, plus a non-MANIFEST built file in
# hookshot\ and tools\), VERSION.txt and a MANIFEST.txt of its own files (not logs\, not coop-options.ini, as
# make_kit*.ps1 writes it), the player's items, and two items that are not Squadala's.
function New-OldKit([string]$Top, [string]$Tag, [switch]$Updated3x) {
    $own = New-Object System.Collections.Generic.List[string]
    foreach ($n in $tops[$Tag]) {
        if ($n -in 'VERSION.txt', 'MANIFEST.txt', 'coop-options.ini', 'logs\') { continue }
        if ($n.EndsWith('\')) {
            $d = $n.TrimEnd('\')
            if ($d -eq 'emulator') { continue }
            foreach ($f in 'a.txt', 'sub\b.txt') { $own.Add("$d\$f") }
        } else { $own.Add($n) }
    }
    if ($own -notcontains 'scripts\start.ps1') { $own.Add('scripts\start.ps1') }
    foreach ($rel in $own) { Write-Fake (Join-Path $Top $rel) "$Tag $rel" }
    Write-Fake (Join-Path $Top 'VERSION.txt') "kit: Squadala-$Tag-windows (release $Tag)"
    [System.IO.File]::WriteAllLines((Join-Path $Top 'MANIFEST.txt'), [string[]](@("# Files of Squadala-$Tag-windows, for Update.bat. Do not edit.", 'MANIFEST.txt', 'VERSION.txt') + $own))
    Write-Fake (Join-Path $Top 'hookshot\built\game.bin') 'built from the player''s game'
    Write-Fake (Join-Path $Top 'tools\puppet_pack\__pycache__\x.pyc') 'cache'
    Write-Fake (Join-Path $Top 'coop-options.ini') "name = dauro ($Tag)"
    Write-Fake (Join-Path $Top 'logs\start.log') 'a log'
    Write-Fake (Join-Path $Top 'emulator\user\nand\save.bin') "save $Tag"
    Write-Fake (Join-Path $Top 'my notes.txt') 'the player''s'
    Write-Fake (Join-Path $Top 'My Mods\mod.txt') 'the player''s mod'
    if ($Updated3x) {
        foreach ($v in 'v0.13.4', 'v0.13.5') { Write-Fake (Join-Path $Top "backup-$v\scripts\start.ps1") "$v start" }
        foreach ($v in 'v0.13.5', 'v0.13.6') {
            Write-Fake (Join-Path $Top "previous\$v\scripts\start.ps1") "$v start"
            Write-Fake (Join-Path $Top "previous\$v\VERSION.txt") "kit: Squadala-$v-windows (release $v)"
        }
        Write-Fake (Join-Path $Top 'stay-on-version.txt') 'stay=v0.13.6'
        Write-Fake (Join-Path $Top 'debug-log.txt') 'debug'
        Write-Fake (Join-Path $Top 'oot-coop-v0.11.2-windows.zip') 'zip'
        Write-Fake (Join-Path $Top 'Squadala-v0.13.6-windows.zip') 'zip'
        Write-Fake (Join-Path $Top 'Squadala-v0.13.6-windows.zip.sha256') 'sum'
        Write-Fake (Join-Path $Top 'Update (1).bat') 'a downloaded Update.bat'
        Write-Fake (Join-Path $Top 'Host.bat') 'v0.10.1 Host.bat an older updater left'
    }
}
# The new version's files as the updater (K3 steps 1-2) or a zip unzipped over the folder writes them: home and Tools\.
# -Launchers: the top launchers too (K3 step 3, or the zip).
$NewOwn = @('Squadala files\scripts\start.ps1', 'Squadala files\scripts\update.ps1', 'Squadala files\scripts\kit-layout.ps1',
    'Squadala files\hookshot\hookshot_coop.dll', 'Squadala files\tools\puppet_pack\pack.py', 'Tools\Update.bat', 'Tools\Revert.bat',
    'Tools\README.txt', 'Tools\NVIDIA DLSS.bat')
$NewTop = @('Start Squadala.bat', 'Start Squadala Local Co-op.bat', 'collect-logs.cmd')
function Write-NewKit([string]$Top, [switch]$Launchers, [switch]$NoHome) {
    if (-not $NoHome) {
        foreach ($rel in $NewOwn) { Write-Fake (Join-Path $Top $rel) "v0.14.0 $rel" }
        Write-Fake (Join-Path $Top 'Squadala files\VERSION.txt') 'kit: Squadala-v0.14.0-windows (release v0.14.0)'
        [System.IO.File]::WriteAllLines((Join-Path $Top 'Squadala files\MANIFEST.txt'), [string[]](@('# Files of Squadala-v0.14.0-windows', 'Squadala files\MANIFEST.txt', 'Squadala files\VERSION.txt') + $NewOwn + $NewTop))
    }
    if ($Launchers) { foreach ($n in $NewTop) { Write-Fake (Join-Path $Top $n) "@call ""%~dp0Squadala files\scripts\start.ps1"" ($n v0.14.0)" } }
}

# A folder as text: every folder and file (relative path, file content hash), sorted; $Skip: relative paths left out.
function Get-Tree([string]$Dir, [string[]]$Skip = @()) {
    $base = [System.IO.Path]::GetFullPath($Dir).TrimEnd('\') + '\'
    $sha = [System.Security.Cryptography.SHA256]::Create()
    $out = foreach ($i in @(Get-ChildItem -LiteralPath $Dir -Recurse -Force)) {
        $rel = $i.FullName.Substring($base.Length)
        if (@($Skip | Where-Object { $rel -ieq $_ -or $rel.StartsWith("$_\", [StringComparison]::OrdinalIgnoreCase) }).Count) { continue }
        if ($i.PSIsContainer) { "D $rel" } else { "F $rel " + [BitConverter]::ToString($sha.ComputeHash([System.IO.File]::ReadAllBytes($i.FullName))) }
    }
    return ((@($out) | Sort-Object) -join ([string][char]10))
}
function Copy-Dir([string]$From, [string]$To) {
    if (Test-Path -LiteralPath $To) { Remove-Item -LiteralPath $To -Recurse -Force }
    Copy-Item -LiteralPath $From -Destination $To -Recurse
}
function Get-Top([string]$Top) { return ((@(Get-ChildItem -LiteralPath $Top -Force | ForEach-Object { $_.Name }) | Sort-Object) -join '|') }
$CleanTop = ((@('collect-logs.cmd', 'My Mods', 'my notes.txt', 'Squadala files', 'Start Squadala Local Co-op.bat', 'Start Squadala.bat', 'Tools') | Sort-Object) -join '|')

# --- Resolve-KitTop and Get-KitLayout
$rt = Join-Path $root 'resolve'
Write-NewKit $rt -Launchers
Check ((Resolve-KitTop $rt) -eq $rt) 'Resolve-KitTop: the top of a clean kit'
Check ((Resolve-KitTop (Join-Path $rt 'Tools')) -eq $rt) 'Resolve-KitTop: Tools\ -> the top'
Check ((Resolve-KitTop (Join-Path $rt 'Squadala files')) -eq $rt) 'Resolve-KitTop: home -> the top'
Check ((Resolve-KitTop "$rt\Tools\") -eq $rt) 'Resolve-KitTop: Tools\ with a trailing \ (%~dp0.)'
Check ((Get-KitLayout $rt) -eq 'clean') 'Get-KitLayout: clean'
$ot = Join-Path $root 'Squadala-v0.13.5'
New-OldKit $ot 'v0.13.7'
Check ((Resolve-KitTop $ot) -eq $ot) 'Resolve-KitTop: an old kit is its own top'
Check ((Get-KitLayout $ot) -eq 'old') 'Get-KitLayout: old'
Write-NewKit $ot
Check ((Get-KitLayout $ot) -eq 'mixed') 'Get-KitLayout: mixed (new files written over an old kit)'
Check ((Get-KitLayout (Join-Path $root 'nothing-here')) -eq 'none' -or -not (Test-Path (Join-Path $root 'nothing-here'))) 'Get-KitLayout: none'
Remove-Item -LiteralPath $ot -Recurse -Force

# --- Every tag: plan, move, stop + resume, error put back, undo, forward -> undo -> forward
$tags = @($tops.Keys | Where-Object { $_ -ne 'runtime' })
$cases = @($tags | ForEach-Object { @{ Tag = $_; U3 = $false } }) + @(@{ Tag = 'v0.13.7'; U3 = $true })
if ($env:KIT_LAYOUT_TAGS) { $cases = @($cases | Where-Object { ($env:KIT_LAYOUT_TAGS -split ',') -contains $_.Tag }) }   # (a quick run of some tags)
$rand = New-Object System.Random 1407
foreach ($c in $cases) {
    $tag = $c.Tag
    $name = if ($c.U3) { "$tag updated 3x" } else { $tag }
    $orig = Join-Path $root "orig $name"
    New-OldKit $orig $tag -Updated3x:$c.U3
    $origTree = Get-Tree $orig
    $manifest = @([System.IO.File]::ReadAllLines((Join-Path $orig 'MANIFEST.txt')) | Where-Object { $_ -and -not $_.StartsWith('#') })
    $before = Join-Path $root "before $name"
    Copy-Dir $orig $before
    Write-NewKit $before
    $beforeTree = Get-Tree $before

    # Plan
    $plan = Get-KitLayoutPlan $before
    Check ($plan.Old -eq $tag) "$name plan: old version $tag"
    $unk = (@($plan.Unknown) | Sort-Object) -join '|'
    Check ($unk -eq ((@('my notes.txt', 'My Mods') | Sort-Object) -join '|')) "$name plan: only the player's own items are left at the top ($unk)"
    $lastTwo = @($plan.Steps | Select-Object -Last 2 | ForEach-Object { $_[1] })
    Check (($lastTwo -join '|') -eq 'Revert.bat|Update.bat' -or ($lastTwo[-1] -eq 'Update.bat' -and $tops[$tag] -notcontains 'Revert.bat')) "$name plan: the old Update.bat (and Revert.bat) move last"

    # Unbroken move (new launchers written after it: K3 step 3 with the old ones kept for Revert)
    $one = Join-Path $root "one $name"
    Copy-Dir $before $one
    $r = Invoke-KitLayoutMove $one
    Write-NewKit $one -Launchers -NoHome
    $oneTree = Get-Tree $one
    Check ($r.Moved -gt 0 -and $r.Text.Count -ge 1) "$name move: $($r.Moved) steps, the player is told once"
    Check ((Get-Top $one) -eq $CleanTop) "$name move: the top is clean ($(Get-Top $one))"
    Check ((Get-KitLayout $one) -eq 'clean') "$name move: Get-KitLayout says clean"
    $h = Join-Path $one 'Squadala files'
    $keptOk = $true
    foreach ($rel in $manifest) { if (-not (Test-Path -LiteralPath (Join-Path $h "previous\$tag\$rel"))) { $keptOk = $false; Write-Host "  missing previous\$tag\$rel" } }
    Check $keptOk "$name move: every old MANIFEST file is in previous\$tag\ (Revert material)"
    $same = ([System.IO.File]::ReadAllText((Join-Path $h 'coop-options.ini')) -eq "name = dauro ($tag)") -and
        ([System.IO.File]::ReadAllText((Join-Path $h 'emulator\user\nand\save.bin')) -eq "save $tag") -and
        (Test-Path -LiteralPath (Join-Path $h 'logs\start.log')) -and (Test-Path -LiteralPath (Join-Path $h 'hookshot\built\game.bin')) -and
        (Test-Path -LiteralPath (Join-Path $h 'tools\puppet_pack\__pycache__\x.pyc'))
    Check $same "$name move: settings, save, logs and built files are in Squadala files, unchanged"
    Check ([System.IO.File]::ReadAllText((Join-Path $h 'scripts\start.ps1')) -eq 'v0.14.0 Squadala files\scripts\start.ps1') "$name move: the new kit's scripts\start.ps1 is untouched"
    if ($c.U3) {
        $u3 = (Test-Path -LiteralPath (Join-Path $h 'backup-v0.13.4\scripts\start.ps1')) -and (Test-Path -LiteralPath (Join-Path $h 'previous\v0.13.6\VERSION.txt')) -and
            (Test-Path -LiteralPath (Join-Path $h 'leftovers\v0.13.7\Squadala-v0.13.6-windows.zip.sha256')) -and
            (Test-Path -LiteralPath (Join-Path $h 'leftovers\v0.13.7\Update (1).bat')) -and (Test-Path -LiteralPath (Join-Path $h 'previous\v0.13.7\Host.bat')) -and
            (Test-Path -LiteralPath (Join-Path $h 'stay-on-version.txt'))
        Check $u3 "$name move: backup-*\, previous\, stay file in home; downloads in leftovers\v0.13.7\; the stray Host.bat in previous\v0.13.7\"
    }
    Check ((Invoke-KitLayoutMove $one).Moved -eq 0) "$name move: a second run does nothing"

    # A stop after every step (the 3x kit, v0.10.1, v0.11.3) or after a random one, then a second run. In the updater's
    # order (R2 item 2): the new launchers are written before the move, so Start Squadala.bat is there at every step.
    $beforeL = Join-Path $root "beforeL $name"
    Copy-Dir $before $beforeL
    Write-NewKit $beforeL -Launchers -NoHome
    $oneL = Join-Path $root "oneL $name"
    Copy-Dir $beforeL $oneL
    [void](Invoke-KitLayoutMove $oneL)
    $oneLTree = Get-Tree $oneL
    Check ((Get-Top $oneL) -eq $CleanTop) "$name move with the launchers written first: the top is clean"
    $n = @((Read-KitLayoutJournal $oneL).Steps).Count
    $stops = if ($c.U3 -or $tag -in 'v0.10.1', 'v0.11.3') { 1..$n } else { @($rand.Next(1, $n + 1)) }
    $stopBad = @()
    foreach ($k in $stops) {
        $s = Join-Path $root "stop $name"
        Copy-Dir $beforeL $s
        try { [void](Invoke-KitLayoutMove $s -StopAfter $k); $stopBad += "$k(no stop)" } catch [KitLayoutStop] { }
        $runs = (Test-Path -LiteralPath (Join-Path $s 'Start Squadala.bat')) -and
            ((Test-Path -LiteralPath (Join-Path $s 'Update.bat')) -or (Test-Path -LiteralPath (Join-Path $s 'Tools\Update.bat')))
        if (-not $runs) { $stopBad += "$k(no launcher or Update.bat)" }
        [void](Invoke-KitLayoutMove $s)
        if ((Get-Tree $s) -ne $oneLTree) { $stopBad += "$k(tree)" }
    }
    Check (-not $stopBad.Count) "$name stop after step(s) $(if ($stops.Count -gt 1) { "1..$n" } else { $stops[0] }): a launcher and an Update.bat at every step; the second run ends as one unbroken move $($stopBad -join ' ')"

    # An error half way: every step put back
    $e = Join-Path $root "error $name"
    Copy-Dir $before $e
    Write-Fake (Join-Path $e "Squadala files\previous\$tag\MANIFEST.txt") 'in the way'
    $eTree = Get-Tree $e
    $threw = $false
    try { [void](Invoke-KitLayoutMove $e) } catch { $threw = $true }
    Check ($threw -and (Get-Tree $e) -eq $eTree) "$name error half way: it throws and the folder is as before"

    # Undo (Revert to the old layout): the old tree back; the new version in previous\v0.14.0\
    $u = Join-Path $root "undo $name"
    Copy-Dir $one $u
    Check (Undo-KitLayoutMove $u) "$name undo: runs"
    $pn = Join-Path $u 'previous\v0.14.0'
    $origPrev = Test-Path -LiteralPath (Join-Path $orig 'previous')
    $skipPrev = if ($origPrev) { @('previous\v0.14.0') } else { @('previous') }
    $restored = (Get-Tree $u $skipPrev) -eq $origTree
    Check $restored "$name undo: the old kit's tree is back, byte for byte (but previous\v0.14.0\)"
    if (-not $restored) { Compare-Object ((Get-Tree $orig) -split ([string][char]10)) ((Get-Tree $u $skipPrev) -split ([string][char]10)) | Select-Object -First 12 | ForEach-Object { Write-Host "  $($_.SideIndicator) $($_.InputObject)" } }
    $kept = (Test-Path -LiteralPath (Join-Path $pn 'Tools\Update.bat')) -and (Test-Path -LiteralPath (Join-Path $pn 'Squadala files\scripts\start.ps1')) -and
        (Test-Path -LiteralPath (Join-Path $pn 'Start Squadala.bat')) -and (Test-Path -LiteralPath (Join-Path $pn 'layout-move.txt')) -and
        -not (@(Get-ChildItem -LiteralPath $u -Force | Where-Object { $_.Name -ceq 'Tools' }).Count) -and -not (Test-Path -LiteralPath (Join-Path $u 'Squadala files'))
    # (Old kits have tools\ at the top: on Windows the same folder as Tools\, so the check is on the exact name.)
    Check $kept "$name undo: v0.14.0 files and the journal in previous\v0.14.0\; Tools\ and Squadala files\ gone (empty)"

    # Forward again (the updater puts v0.14.0's files back from previous\v0.14.0\, launchers after the move)
    $ff = Join-Path $root "fwd $name"
    Copy-Dir $u $ff
    $pf = Join-Path $ff 'previous\v0.14.0'
    foreach ($rel in @(Get-KitLayoutFiles $pf '.')) {
        if ($rel -eq 'layout-move.txt' -or $NewTop -contains $rel) { continue }
        $to = Join-Path $ff $rel
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $to) | Out-Null
        Move-Item -LiteralPath (Join-Path $pf $rel) -Destination $to
    }
    foreach ($d in @(Get-ChildItem -LiteralPath $pf -Directory -Force)) { Remove-KitLayoutEmpty $d.FullName }
    [void](Invoke-KitLayoutMove $ff)
    foreach ($nm in $NewTop) { Move-Item -LiteralPath (Join-Path $ff "Squadala files\previous\v0.14.0\$nm") -Destination (Join-Path $ff $nm) -Force }
    # (The journal's text differs: after the undo previous\ is at the top (previous\v0.14.0\), so it is moved, not made.)
    $jf = Join-Path $ff 'Squadala files\layout-move.txt'
    $again = ((Get-Tree $ff @('Squadala files\previous\v0.14.0', 'Squadala files\layout-move.txt')) -eq (Get-Tree $one @('Squadala files\layout-move.txt'))) -and
        (Test-Path -LiteralPath $jf -PathType Leaf) -and ([System.IO.File]::ReadAllLines($jf)[-1] -eq 'done')
    Check $again "$name forward -> undo -> forward: the same tree as one forward (but previous\v0.14.0\; the journal ends 'done')"
    if (-not $env:KIT_LAYOUT_KEEP) { foreach ($d in $orig, $before, $beforeL, $oneL, $one, $e, $u, $ff, (Join-Path $root "stop $name")) { if (Test-Path -LiteralPath $d) { Remove-Item -LiteralPath $d -Recurse -Force } } }
}

# --- A zip unzipped over an old folder (new launchers already at the top): tidied at the start, nothing lost
$z = Join-Path $root 'Squadala-v0.13.5'
New-OldKit $z 'v0.13.5'
Write-NewKit $z -Launchers
$r = Invoke-KitLayoutMove $z
Check ((Get-Top $z) -eq $CleanTop -and $r.Unknown.Count -eq 2) 'zip over an old folder: the top is clean, the 2 unknown items named'
Check ([System.IO.File]::ReadAllText((Join-Path $z 'Start Squadala.bat')) -match 'Squadala files') 'zip over an old folder: the new Start Squadala.bat stays'

# --- No MANIFEST.txt (damaged): own top files by the list, the rest of each folder into home (the new file wins)
$m = Join-Path $root 'no manifest'
New-OldKit $m 'v0.13.7'
Remove-Item -LiteralPath (Join-Path $m 'MANIFEST.txt')
Write-NewKit $m -Launchers
[void](Invoke-KitLayoutMove $m)
Check ((Get-Top $m) -eq $CleanTop) 'no MANIFEST.txt: the top is clean'
Check ([System.IO.File]::ReadAllText((Join-Path $m 'Squadala files\scripts\start.ps1')) -eq 'v0.14.0 Squadala files\scripts\start.ps1' -and
    (Test-Path -LiteralPath (Join-Path $m 'Squadala files\leftovers\v0.13.7\scripts\start.ps1'))) 'no MANIFEST.txt: the new scripts\start.ps1 wins; the old one is in leftovers\'

# --- A player file in both places: the newer wins, the older goes to leftovers\
$p = Join-Path $root 'both'
New-OldKit $p 'v0.13.7'
Write-NewKit $p -Launchers
Write-Fake (Join-Path $p 'Squadala files\coop-options.ini') 'name = newer'
(Get-Item -LiteralPath (Join-Path $p 'coop-options.ini')).LastWriteTimeUtc = (Get-Date).ToUniversalTime().AddDays(-1)
[void](Invoke-KitLayoutMove $p)
Check ([System.IO.File]::ReadAllText((Join-Path $p 'Squadala files\coop-options.ini')) -eq 'name = newer' -and
    [System.IO.File]::ReadAllText((Join-Path $p 'Squadala files\leftovers\v0.13.7\coop-options.ini')) -eq 'name = dauro (v0.13.7)') 'a player file in both: the newer stays, the older in leftovers\v0.13.7\'

# --- update-in-progress.txt is the updater's: never moved
$q = Join-Path $root 'marker'
New-OldKit $q 'v0.13.7'
Write-NewKit $q -Launchers
Write-Fake (Join-Path $q 'update-in-progress.txt') 'from v0.13.7 to v0.14.0'
[void](Invoke-KitLayoutMove $q)
Check (Test-Path -LiteralPath (Join-Path $q 'update-in-progress.txt')) 'update-in-progress.txt stays at the top (the updater removes it)'

if ($env:KIT_LAYOUT_KEEP) { Write-Host "kept: $root" } else { Remove-Item -LiteralPath $root -Recurse -Force }
if ($failed) { Write-Host "$failed check(s) failed"; exit 1 }
Write-Host 'all kit layout checks passed'
