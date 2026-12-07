# Squadala on the player's Longshot 4 (design-longshot4-install, phase I1, Windows; reports/design-longshot4-install.md).
# Dot-source it (with longshot-find.ps1, coop-ini.ps1, kit-paths.ps1) and call Invoke-SquadalaV4Start, or the steps one by one (tests).
#
# The ONE mechanism (design section 2): Squadala is a version folder of its own, <Squadala home>\longshot-<tag>\ with
# OUR Longshot.exe (v4.0.0 + hookshot/patches-v4), its own profile (<home>\profile, seeded once from the player's), and
# the co-op module in <version>\squadala\ (the bridge loads it there: patch-v4 0027). It builds with
# LONGSHOT_CACHE = the player's own builder cache, so only our changed files are compiled again (p0: 147 s vs 664 s).
# Nothing under a Longshot folder is written (section 4.1); the cache is only named to the builder, never touched.
# I1: the program comes from the kit (longshot4\Longshot.exe + longshot4\squadala-program.json, make_kit_hookshot.ps1
# -Longshot4Program); I2 replaces that source with the release's delta / full download.

$script:SquadalaFreeBytes = 4GB   # program 0.16 + game ~1.5 + pack 1.7 GB (p1-longshot4.md:130), said before anything is written
# The puppet pack made beside the build (phase I6): puppet-pack.ps1's Squadala functions (dot-sourced: functions only).
$script:SquadalaPackScript = Join-Path $PSScriptRoot 'puppet-pack.ps1'
if (Test-Path -LiteralPath $script:SquadalaPackScript) { . $script:SquadalaPackScript }

# The program the kit carries and what it is made from: $null when this kit has no v4 program (the 0.13 start then).
#   { Exe; MadeFor ('v4.0.0', PIN-v4 tag); Bases (released SHA-256s of the Longshot it is made from, PIN-v4) }
function Get-SquadalaProgramSource([string]$Kit) {
    $dir = Join-Path $Kit 'longshot4'
    $exe = Join-Path $dir 'Longshot.exe'
    $info = Read-LongshotJson (Join-Path $dir 'squadala-program.json')
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf) -or -not $info -or -not $info.made_for) { return $null }
    return [pscustomobject]@{
        Exe = $exe; MadeFor = [string]$info.made_for
        Bases = @($info.bases | ForEach-Object { ([string]$_).ToLowerInvariant() })
    }
}

function Read-SquadalaInstallJson([string]$SqHome) { return (Read-LongshotJson (Join-Path $SqHome 'install.json')) }

# install.json: what was found and made (design section 3). Written whole, beside, then moved over the old one.
function Write-SquadalaInstallJson([string]$SqHome, [hashtable]$Values) {
    $path = Join-Path $SqHome 'install.json'
    $tmp = "$path.new"
    $json = ([pscustomobject]$Values | ConvertTo-Json -Depth 4)
    [System.IO.File]::WriteAllText($tmp, $json + "`n", (New-Object System.Text.UTF8Encoding($false)))
    Move-Item -LiteralPath $tmp -Destination $path -Force
}

function Get-SquadalaSha256([string]$Path) { return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant() }

# Our program into <home>\longshot-<tag>\Longshot.exe: written beside as Longshot.exe.new, checked, then moved over (a
# program that is whole stays until the new one is). Same bytes already there: nothing written. Returns its SHA-256.
function Install-SquadalaProgram([string]$From, [string]$VersionDir) {
    New-Item -ItemType Directory -Force -Path $VersionDir | Out-Null
    $to = Join-Path $VersionDir 'Longshot.exe'
    $want = Get-SquadalaSha256 $From
    if ((Test-Path -LiteralPath $to) -and (Get-Item -LiteralPath $to).Length -eq (Get-Item -LiteralPath $From).Length -and
        (Get-SquadalaSha256 $to) -eq $want) { return $want }
    $new = "$to.new"
    Copy-Item -LiteralPath $From -Destination $new -Force
    if ((Get-SquadalaSha256 $new) -ne $want) { Remove-Item -LiteralPath $new -Force; throw "The copy of Squadala's Longshot.exe is damaged ($new)." }
    Move-Item -LiteralPath $new -Destination $to -Force
    return $want
}

# The Squadala profile (<home>\profile): made once from the player's profile $From ($null: none, a fresh profile).
# profile.json {v, name, game, upscalers, language, copy_of}; saves\, settings\, longshot_env.txt copied once; never
# mods\ or trust.json (design 7, Q2: the kit's own tested mods only). An existing Squadala profile is left as it is
# (its saves are the player's from then on; nothing is synced back). Returns $true when it was made now.
function New-SquadalaProfile([string]$Dir, [string]$From, [string]$Game, [string[]]$Upscalers) {
    $file = Join-Path $Dir 'profile.json'
    if (Test-Path -LiteralPath $file) { return $false }
    New-Item -ItemType Directory -Force -Path $Dir | Out-Null
    $theirs = if ($From) { Read-LongshotJson (Join-Path $From 'profile.json') } else { $null }
    $p = [ordered]@{ v = 1; name = 'Squadala' }
    if ($Game) { $p.game = $Game }
    $ups = if ($theirs -and $theirs.upscalers) { @($theirs.upscalers) } else { @($Upscalers | Where-Object { $_ }) }
    if ($ups.Count) { $p.upscalers = $ups }
    if ($theirs -and $theirs.language) { $p.language = [string]$theirs.language }
    if ($From) { $p.copy_of = (Split-Path -Leaf $From) }
    if ($From) {
        foreach ($sub in 'saves', 'settings') {
            $src = Join-Path $From $sub
            if (Test-Path -LiteralPath $src -PathType Container) { Copy-Item -LiteralPath $src -Destination (Join-Path $Dir $sub) -Recurse -Force }
        }
        $envFile = Join-Path $From 'longshot_env.txt'
        if (Test-Path -LiteralPath $envFile -PathType Leaf) { Copy-Item -LiteralPath $envFile -Destination (Join-Path $Dir 'longshot_env.txt') -Force }
    }
    # (written last: a profile.json means the copy is whole; a start cut off before it copies again)
    $tmp = "$file.new"
    [System.IO.File]::WriteAllText($tmp, (([pscustomobject]$p) | ConvertTo-Json -Depth 4) + "`n", (New-Object System.Text.UTF8Encoding($false)))
    Move-Item -LiteralPath $tmp -Destination $file -Force
    return $true
}

# The co-op module's one home, <version>\squadala\ (patch-v4 0027: two folders above the game program, whichever
# builds\<name>\ the builder plays): hookshot_coop.dll and the runtime DLLs the kit carries beside it, the window icon,
# coop.ini (made from the template when there is none) and coop-options.ini (the kit's, when there is none),
# coop-kit.txt (this kit's folder: the module's FindKit). Returns the folder.
function Install-SquadalaModule([string]$Kit, [string]$VersionDir) {
    $home_ = Join-Path $VersionDir 'squadala'
    New-Item -ItemType Directory -Force -Path $home_ | Out-Null
    $hs = Join-Path $Kit 'hookshot'
    $module = Join-Path $hs 'hookshot_coop.dll'
    if (-not (Test-Path -LiteralPath $module)) { throw "No hookshot\hookshot_coop.dll in this kit ($Kit): co-op cannot be put in." }
    Get-ChildItem -LiteralPath $hs -Filter '*.dll' -File | Copy-Item -Destination $home_ -Force
    $icon = Join-Path $Kit 'scripts\squadala-icon.png'
    if (Test-Path -LiteralPath $icon) { Copy-Item -LiteralPath $icon -Destination $home_ -Force }
    $ini = Join-Path $home_ 'coop.ini'
    $template = Join-Path $Kit 'scripts\coop.ini.template'
    if (-not (Test-Path -LiteralPath $ini) -and (Test-Path -LiteralPath $template)) { Write-CoopIni $template $ini '' '27510' '' }
    $options = Join-Path $home_ 'coop-options.ini'
    if (-not (Test-Path -LiteralPath $options)) {
        foreach ($o in @((Join-Path $Kit 'coop-options.ini'), (Join-Path $Kit 'scripts\coop-options.default.ini'))) {
            if (Test-Path -LiteralPath $o) { Copy-Item -LiteralPath $o -Destination $options; break }
        }
    }
    [System.IO.File]::WriteAllText((Join-Path $home_ 'coop-kit.txt'), "$Kit`n", (New-Object System.Text.UTF8Encoding($false)))
    return $home_
}

# One command line from arguments, each quoted as Windows' CommandLineToArgvW reads it (Start-Process in PowerShell
# 5.1 joins an array with spaces only: a path with a space would be two arguments).
function Join-SquadalaArgs([string[]]$Arguments) {
    return (($Arguments | ForEach-Object {
        if ($_ -and $_ -notmatch '[\s"]') { $_ } else { '"' + ($_ -replace '(\\*)"', '$1$1\"' -replace '(\\+)$', '$1$1') + '"' }
    }) -join ' ')
}

# How long the build will take, in honest words (OWNER LOOK 4/6): a game folder built before -> seconds (the
# builder's fast check); a builder cache with files -> about 3 minutes (p0: 147 s on a stock-warmed cache); none ->
# about 10 minutes (a first build, 8-11 min).
# $Built: the builder's info says this profile's game folder is there (kit-paths.ps1 Get-KitV4Layout .Present).
function Get-SquadalaBuildWords([string]$VersionDir, [string]$Cache, [bool]$Built = $false) {
    if ($Built) { return 'Checking the game (seconds; longer if something changed).' }
    if ($Cache -and (Test-Path -LiteralPath (Join-Path $Cache 'work')) -and @(Get-ChildItem -LiteralPath (Join-Path $Cache 'work') -Force -ErrorAction SilentlyContinue).Count) {
        return 'Building the game from the files your PC already built: about 3 minutes. Longshot''s own window shows the progress.'
    }
    return 'Building the game for the first time on this PC: about 10 minutes. Longshot''s own window shows the progress.'
}

# The builder's lines about the shaders from the newest build log in the cache (N4: a shader preparation on a warm
# cache is logged, for a DESIGN QUESTION when its reason is not a changed translator). '' when none.
function Get-SquadalaShaderLines([string]$Cache) {
    $work = Join-Path $Cache 'work'
    if (-not (Test-Path -LiteralPath $work)) { return '' }
    $log = Get-ChildItem -LiteralPath $work -Filter 'build.log' -File -Recurse -Depth 1 -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1
    if (-not $log) { return '' }
    return ((Get-Content -LiteralPath $log.FullName -ErrorAction SilentlyContinue | Select-String -Pattern 'shader' | Select-Object -Last 5 | ForEach-Object { $_.Line }) -join "`n")
}

# Runs our program ($Exe) with $Arguments, LONGSHOT_CACHE = $Cache, and prints a line at least every 10 s while it
# runs (its own window shows the progress; design-fix-526 fault 2: a silent console looks stuck). Returns its exit code.
# $Beside: a puppet pack make running beside it (puppet-pack.ps1 Start-SquadalaPackMake, design-longshot4-install I6):
# its lines and its own line every 10 s go to the window too, so both are seen moving.
function Invoke-SquadalaBuilder([string]$Exe, [string[]]$Arguments, [string]$Cache, [string]$What, $Beside = $null) {
    $had = $env:LONGSHOT_CACHE
    $env:LONGSHOT_CACHE = $Cache
    try {
        $p = Start-Process -FilePath $Exe -ArgumentList (Join-SquadalaArgs $Arguments) -WorkingDirectory (Split-Path -Parent $Exe) -PassThru
        $t0 = [DateTime]::UtcNow
        $said = $t0
        while (-not $p.WaitForExit($(if ($Beside) { 1000 } else { 10000 }))) {
            if ($Beside) { [void](Update-SquadalaPackMake $Beside) }
            if (([DateTime]::UtcNow - $said).TotalSeconds -lt 9.5) { continue }
            $said = [DateTime]::UtcNow
            $s = [int]($said - $t0).TotalSeconds
            Write-Host ("  {0}... {1}:{2:00} so far" -f $What, [int][math]::Floor($s / 60), ($s % 60))
        }
        $p.WaitForExit()
        return $p.ExitCode
    } finally { $env:LONGSHOT_CACHE = $had }
}

# Where install.json, the finder and the question put the player's Longshot. $Remembered: install.json's folder.
# Asks once when none is found ("Where is your Longshot? (Enter = I don't have it)"); the answer is kept by the caller.
function Read-SquadalaLongshotFolder {
    if (Get-Command Clear-KitKeysAhead -ErrorAction SilentlyContinue) { [void](Clear-KitKeysAhead) }
    $line = Read-Host 'Where is your Longshot? Paste its folder (the one with Longshot.exe, or your Longshot launcher''s folder). (Enter = I don''t have it)'
    return ($line.Trim().Trim('"'))
}

# The game file when there is no Longshot profile to take it from: the 0.13 kit's remembered file
# (hookshot\game-files.txt), else asked once.
function Get-SquadalaGameFile([string]$Kit) {
    $note = Join-Path $Kit 'hookshot\game-files.txt'
    if (Test-Path -LiteralPath $note) {
        foreach ($l in Get-Content -LiteralPath $note) {
            $f = $l.Trim().Trim('"')
            if ($f -and $f -like '*.nup' -and (Test-Path -LiteralPath $f -PathType Leaf)) { return $f }
        }
    }
    if (Get-Command Clear-KitKeysAhead -ErrorAction SilentlyContinue) { [void](Clear-KitKeysAhead) }
    $line = Read-Host 'Drag your game file (the .nup) into this window, then press Enter'
    return ($line.Trim().Trim('"'))
}

# The desktop shortcut "Squadala": runs this kit's Start Squadala.bat, never Longshot.exe (only the script sets
# LONGSHOT_CACHE and --profile; the program alone would play its default profile on its default cache).
function Set-SquadalaShortcut([string]$Kit) {
    try {
        $desk = if ($env:OOT_COOP_DESKTOP) { $env:OOT_COOP_DESKTOP } else { [Environment]::GetFolderPath('Desktop') }
        $s = (New-Object -ComObject WScript.Shell).CreateShortcut((Join-Path $desk 'Squadala.lnk'))
        $bat = Join-Path $Kit 'Start Squadala.bat'
        if ($s.TargetPath -ine $bat) {
            $s.TargetPath = $bat; $s.WorkingDirectory = $Kit
            $ico = Join-Path $Kit 'scripts\squadala.ico'
            if (Test-Path -LiteralPath $ico) { $s.IconLocation = $ico }
            $s.Save()
        }
    } catch { }
}

# The whole start (OWNER LOOK 1-7): find, say, install (nothing old removed before the new is whole), build on the
# player's cache, play. Returns the exit code for start.ps1.
function Invoke-SquadalaV4Start([string]$Kit, $Source) {
    $sq = Get-SquadalaHome
    $was = Read-SquadalaInstallJson $sq
    $remembered = if ($was -and $was.longshot_from) { [string]$was.longshot_from } else { '' }
    $installs = @(Find-LongshotInstalls $remembered)
    $asked = ''
    if (-not $installs -and -not ($was -and $was.longshot_none)) {
        $asked = Read-SquadalaLongshotFolder
        if ($asked) {
            $installs = @(Find-LongshotIn $asked 'asked' (Get-LongshotLocalAppData))
            if (-not $installs) { Write-Host "No Longshot.exe in $asked. Squadala goes on with its own copy." -ForegroundColor Yellow }
        }
    }
    $base = Select-LongshotBase $installs $Source.Bases
    $tag = $Source.MadeFor.TrimStart('v')
    if ($base -and (Test-LongshotKnown $base $Source.Bases)) {
        Write-Host "Found your Longshot $($base.Tag.TrimStart('v')). Squadala will be added next to it. Your Longshot is not changed."
    } elseif ($base) {
        $theirs = if ($base.Tag) { $base.Tag.TrimStart('v') } else { 'of an unknown version' }
        Write-Host "Your Longshot is $theirs. Squadala is made for Longshot $tag, so it uses its own copy. Your Longshot stays as it is."
    } else {
        Write-Host 'No Longshot found: Squadala brings what it needs.'
    }
    # (4 GB free before anything is written)
    New-Item -ItemType Directory -Force -Path $sq | Out-Null
    $drive = [System.IO.Path]::GetPathRoot([System.IO.Path]::GetFullPath($sq))
    try {
        $free = (New-Object System.IO.DriveInfo($drive)).AvailableFreeSpace
        if ($free -lt $script:SquadalaFreeBytes) {
            Write-Host ("Squadala needs about 4 GB free on {0} (it has {1:N1} GB). Free some space, then start Squadala again." -f $drive, ($free / 1GB)) -ForegroundColor Yellow
            return 1
        }
    } catch { }

    $versionDir = Join-Path $sq "longshot-$tag"
    Write-Host $(if ($base) { 'Making Squadala from your Longshot...' } else { 'Setting up Squadala...' }) -NoNewline
    $sha = Install-SquadalaProgram $Source.Exe $versionDir
    Write-Host ' done'
    [void](Install-SquadalaModule $Kit $versionDir)
    $profileDir = Join-Path $sq 'profile'
    $game = ''
    $pj = Read-LongshotJson (Join-Path $profileDir 'profile.json')
    if ($pj -and $pj.game) { $game = [string]$pj.game }
    elseif ($base -and $base.Game -and (Test-Path -LiteralPath $base.Game)) { $game = $base.Game }
    else { $game = Get-SquadalaGameFile $Kit }
    if (-not $game -or -not (Test-Path -LiteralPath $game)) {
        Write-Host 'Squadala needs your game file (the .nup) to build the game. Start Squadala again and drag it into the window.' -ForegroundColor Yellow
        return 1
    }
    $made = New-SquadalaProfile $profileDir $(if ($base) { $base.Profile } else { '' }) $game $(if ($base) { $base.Upscalers } else { @() })
    if ($made -and $base -and $base.Profile) { Write-Host "Your Longshot saves and settings were copied once (from $($base.Profile)). Squadala keeps its own from now on." }
    $cache = if ($base) { $base.Cache } else { Join-Path (Get-LongshotLocalAppData) 'Longshot\cache\longshot-builder' }
    $from = if ($base) { $base.Version } elseif ($asked) { $asked } else { '' }
    Write-SquadalaInstallJson $sq @{
        v = 1; kit = $Kit; version_dir = $versionDir; program_sha256 = $sha; made_for = $Source.MadeFor; base = 'kit'
        longshot_from = $from; longshot_none = (-not $base); longshot_tag = $(if ($base) { $base.Tag } else { '' })
        longshot_sha256 = $(if ($base) { $base.Sha256 } else { '' }); cache = $cache
        profile_from = $(if ($base) { $base.Profile } else { '' }); game = $game
    }
    Set-SquadalaShortcut $Kit

    $exe = Join-Path $versionDir 'Longshot.exe'
    $v4 = Get-KitV4Install $sq
    $built = $false
    if ($v4) { $l = Get-KitV4Layout $v4 $profileDir -Fresh; $built = [bool]($l -and $l.Present) }
    Write-Host (Get-SquadalaBuildWords $versionDir $cache $built)
    $env:OOT_COOP_KIT = $Kit
    # (Original game: profile.json in step before the builder reads it for the build and its stamp; kit-paths.ps1)
    $orig = Sync-KitV4OriginalGame $profileDir (Join-Path $versionDir 'squadala')
    if ($orig) { Write-Host $orig }
    # The puppet pack beside the build (design-longshot4-install I6; puppet-pack.ps1): made from the same game file into
    # the profile's mods\_coop-puppet.new while the builder compiles; the game is started only once it is in place.
    $pack = $null
    if (Get-Command Start-SquadalaPackMake -ErrorAction SilentlyContinue) {
        try { $pack = Start-SquadalaPackMake $Kit $sq $profileDir $game }
        catch { Write-Host "  The puppet pack could not be started: $($_.Exception.Message)" -ForegroundColor Yellow }
    }
    $code = Invoke-SquadalaBuilder $exe @('build', '--profile', $profileDir, '--game', $game, '--output', 'user') $cache 'Building' $pack
    if ($pack -and -not $pack.Done) {
        if ($code -eq 0) { Write-Host '  The game is built; the puppet pack is still being made (the game starts when it is done).' }
        [void](Wait-SquadalaPackMake $pack)
    }
    $shaders = Get-SquadalaShaderLines $cache
    if ($shaders) { Write-Host "  (the builder on the shaders: $($shaders -replace "`n", ' | '))" }
    if ($code -eq 123) { Write-Host 'Squadala is already running (or building in another window).' -ForegroundColor Yellow; return 1 }
    if ($code -ne 0) { Write-Host "The game build did not finish (code $code). Longshot's window said why; its log is build.log in $cache\work." -ForegroundColor Yellow; return 1 }
    # (the places after the build: asked again, kit-paths.ps1 Get-KitV4Layout -Fresh; every game's stderr in its profile's run log)
    $v4 = Get-KitV4Install $sq
    $players = 0
    if ("$env:OOT_COOP_LOCAL_PLAYERS" -match '^[2-4]$') { $players = [int]$env:OOT_COOP_LOCAL_PLAYERS }
    if ($players -ge 2) {
        . (Join-Path $PSScriptRoot 'local-coop.ps1')
        $games = @(Start-KitLocalCoopV4 $Kit $v4 $players)
        return $(if ($games.Count) { 0 } else { 1 })
    }
    Write-Host 'Starting Squadala. Host and Join are in the game''s menu.'
    [void](Start-KitV4Play (Get-KitV4Layout $v4 $profileDir -Fresh))
    return 0
}
