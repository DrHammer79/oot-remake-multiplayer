# Tests for Squadala on the player's Longshot 4 (design-longshot4-install phase I1): the finder
# (tools/release/kit/scripts/longshot-find.ps1) and the install (longshot-install.ps1), on fake Longshot trees:
# a launcher install with and without launcher-instance.json (a moved cache), a portable launcher, a standalone folder
# with its own cache, none, two versions, an unknown version; the profile picked by last_played; nothing written under
# any Longshot folder; and a whole start with a fake Longshot.exe that writes down its arguments and LONGSHOT_CACHE.
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\release\tests\longshot_install_test.ps1
# Exits 1 when a check fails.
$ErrorActionPreference = 'Stop'
$release = Split-Path -Parent $PSScriptRoot
$scripts = Join-Path $release 'kit\scripts'
. (Join-Path $scripts 'coop-ini.ps1')
. (Join-Path $scripts 'kit-paths.ps1')   # (the v4 layout set, as start.ps1 has it)
. (Join-Path $scripts 'longshot-find.ps1')
. (Join-Path $scripts 'longshot-install.ps1')

$failed = 0
function Check([bool]$Ok, [string]$What) {
    if ($Ok) { Write-Host "ok   $What" } else { Write-Host "FAIL $What"; $script:failed++ }
}
$utf8 = New-Object System.Text.UTF8Encoding($false)
function Write-File([string]$Path, [string]$Text) {
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Path) | Out-Null
    [System.IO.File]::WriteAllText($Path, $Text, $utf8)
}
function Read-Text([string]$Path) { if (Test-Path -LiteralPath $Path) { [System.IO.File]::ReadAllText($Path) } else { '<none>' } }
$baseSha = '24645e9f4042b2c970f933a55752fd1adc5db5710a0fe7b1a602d991777f23ac'   # (hookshot/PIN-v4's builder)
# A version folder: Longshot.exe (any bytes), longshot_release.json, optional launcher-instance.json.
function New-Version([string]$Dir, [string]$Tag, [string]$Sha, $Instance = $null) {
    Write-File (Join-Path $Dir 'Longshot.exe') "stock $Tag"
    if ($Tag) {
        Write-File (Join-Path $Dir 'longshot_release.json') ("{`"v`":1,`"version`":`"$Tag`",`"channel`":`"stable`",`"platform`":`"windows-x64`"," +
            "`"full`":{`"name`":`"longshot-builder-$Tag-windows-x64.exe`",`"size`":159682863,`"sha256`":`"$Sha`"},`"program`":`"Longshot.exe`",`"stamps`":{}}")
    }
    if ($Instance) { Write-File (Join-Path $Dir 'launcher-instance.json') ($Instance | ConvertTo-Json) }
}
function New-Profile([string]$Dir, [string]$Game, [string]$LastPlayed, [string[]]$Upscalers = @()) {
    $p = [ordered]@{ v = 1; name = (Split-Path -Leaf $Dir) }
    if ($LastPlayed) { $p.last_played = $LastPlayed }
    if ($Game) { $p.game = $Game }
    if ($Upscalers) { $p.upscalers = $Upscalers }
    $p.language = 'en'
    $p.licenses = @{ nvidia = 'x' }
    Write-File (Join-Path $Dir 'profile.json') (([pscustomobject]$p) | ConvertTo-Json)
    Write-File (Join-Path $Dir 'saves\save\slot_01.bin') "save of $Dir"
    Write-File (Join-Path $Dir 'settings\settings.ini') "res=4k"
    Write-File (Join-Path $Dir 'mods\their-mod\mod.json') '{}'
    Write-File (Join-Path $Dir 'trust.json') '{}'
    Write-File (Join-Path $Dir 'longshot_env.txt') 'HOS_X=1'
}
# Every file under $Dir with its size and write time, and every folder (not its time: NTFS updates a folder's time
# lazily, after writes made long before): the read-only proof.
function Get-TreeState([string]$Dir) {
    if (-not (Test-Path -LiteralPath $Dir)) { return '' }
    return ((Get-ChildItem -LiteralPath $Dir -Recurse -Force | Sort-Object FullName | ForEach-Object {
        if ($_.PSIsContainer) { "$($_.FullName)|d" } else { "$($_.FullName)|$($_.Length)|$($_.LastWriteTimeUtc.Ticks)" } }) -join "`n")
}

$root = Join-Path ([System.IO.Path]::GetTempPath()) ("squadala-l4-" + [guid]::NewGuid().ToString('N').Substring(0, 8))
$had = @{ L = $env:SQUADALA_LOCALAPPDATA; H = $env:SQUADALA_HOME; D = $env:OOT_COOP_DESKTOP; C = $env:LONGSHOT_CACHE; V = $env:OOT_COOP_HS_CACHE }
try {
    # --- 1. Launcher install, no launcher-instance.json: default cache, data\profiles, newest last_played ---
    $lad = Join-Path $root 'lad1'
    $env:SQUADALA_LOCALAPPDATA = $lad
    $v400 = Join-Path $lad 'Longshot\data\versions\4.0.0'
    New-Version $v400 'v4.0.0' $baseSha
    $profs = Join-Path $lad 'Longshot\data\profiles'
    New-Profile (Join-Path $profs 'default') 'D:\games\oot.nup' '2026-11-01T10:00:00.0000000Z' @('dlss')
    New-Profile (Join-Path $profs 'p-0a1b2c3d') 'game.nup' '2026-11-24T21:04:00.0000000Z' @('fsr4')
    New-Profile (Join-Path $profs 'p-never') 'E:\never.nup' ''
    $all = @(Find-LongshotInstalls)
    Check ($all.Count -eq 1 -and $all[0].Tag -eq 'v4.0.0' -and $all[0].Sha256 -eq $baseSha) 'launcher: the one version found, its tag and released SHA-256'
    Check ($all[0].Cache -eq (Join-Path $lad 'Longshot\cache\longshot-builder')) 'launcher, no instance file: %LOCALAPPDATA%\Longshot\cache\longshot-builder'
    Check ($all[0].Profile -eq (Join-Path $profs 'p-0a1b2c3d')) 'several profiles: the newest last_played'
    Check ($all[0].Game -eq (Join-Path (Join-Path $profs 'p-0a1b2c3d') 'game.nup')) 'a relative game path is the profile folder''s'
    Check (Test-LongshotKnown $all[0] @($baseSha)) 'v4.0.0 with PIN-v4''s SHA-256 is a known base'

    # --- 2. Moved cache and data folder (Settings > Game): launcher-instance.json is the truth ---
    $moved = Join-Path $root 'moved'
    New-Profile (Join-Path $moved 'profiles\default') 'F:\oot.nup' '2026-12-01T00:00:00Z'
    New-Version $v400 'v4.0.0' $baseSha ([ordered]@{ format = 1; profiles = (Join-Path $moved 'profiles'); cache = (Join-Path $moved 'cache\longshot-builder'); upscalers = @('xess') })
    $one = @(Find-LongshotInstalls)[0]
    Check ($one.Cache -eq (Join-Path $moved 'cache\longshot-builder')) 'moved cache: launcher-instance.json''s cache as written'
    Check ($one.Profile -eq (Join-Path $moved 'profiles\default') -and $one.Game -eq 'F:\oot.nup') 'moved data: the profiles folder launcher-instance.json names'
    Check (($one.Upscalers -join ',') -eq 'xess') 'the installation''s upscalers read'
    Remove-Item -LiteralPath (Join-Path $v400 'launcher-instance.json')

    # --- 3. Two versions: the known base wins over a newer unknown one; with no known base, the newest ---
    New-Version (Join-Path $lad 'Longshot\data\versions\4.1.0') 'v4.1.0' ('ab' * 32)
    $two = @(Find-LongshotInstalls)
    Check ($two.Count -eq 2) 'two versions found'
    Check ((Select-LongshotBase $two @($baseSha)).Tag -eq 'v4.0.0') 'two versions: the one Squadala is made from (base SHA-256)'
    Check ((Select-LongshotBase $two @('cd' * 32)).Tag -eq 'v4.1.0') 'no known base: the newest (its cache, profile, game still used)'
    Check (-not (Test-LongshotKnown (Select-LongshotBase $two @('cd' * 32)) @('cd' * 32))) 'unknown version: not a base'
    Remove-Item -LiteralPath (Join-Path $lad 'Longshot\data\versions\4.1.0') -Recurse

    # --- 4. Unknown tag / no record (a hand-copied program) ---
    $plain = Join-Path $root 'plain\Longshot'
    New-Version $plain '' ''
    $p = Read-LongshotInstall $plain 'asked' $lad
    Check ($p -and $p.Tag -eq '' -and $p.Sha256 -eq '' -and -not (Test-LongshotKnown $p @($baseSha))) 'no longshot_release.json: found, unknown version'

    # --- 5. Standalone / RecompLauncher folder with its own populated cache\ ---
    $sa = Join-Path $root 'Standalone Longshot'
    New-Version $sa 'v4.0.0' $baseSha
    Write-File (Join-Path $sa 'cache\stores\x.bin') 'x'
    New-Profile (Join-Path $sa 'profile') 'C:\g\oot.nup' ''
    $s = @(Find-LongshotIn $sa 'asked' $lad)
    Check ($s.Count -eq 1 -and $s[0].Cache -eq (Join-Path $sa 'cache')) 'standalone with a populated cache\: that cache'
    Check ($s[0].Profile -eq (Join-Path $sa 'profile')) 'standalone: its portable profile\'
    Remove-Item -LiteralPath (Join-Path $sa 'cache') -Recurse
    Check ((Read-LongshotInstall $sa 'asked' $lad).Cache -eq (Join-Path $lad 'Longshot\cache\longshot-builder')) 'standalone, no cache\: the per-user default'

    # --- 6. Portable launcher (Longshot\data beside the launcher, not at the default place): found from its folder ---
    $port = Join-Path $root 'USB\MyLauncher'
    New-Version (Join-Path $port 'Longshot\data\versions\4.0.0') 'v4.0.0' $baseSha
    New-Profile (Join-Path $port 'Longshot\data\profiles\default') 'G:\oot.nup' ''
    $pp = @(Find-LongshotIn $port 'asked' $lad)
    Check ($pp.Count -eq 1 -and $pp[0].Cache -eq (Join-Path $port 'Longshot\cache\longshot-builder')) 'portable launcher: the sibling Longshot\cache\longshot-builder'
    Check ($pp[0].Profile -eq (Join-Path $port 'Longshot\data\profiles\default')) 'portable launcher: its data\profiles'

    # --- 7. None: nothing found ---
    $env:SQUADALA_LOCALAPPDATA = Join-Path $root 'empty'
    Check (@(Find-LongshotInstalls).Count -eq 0 -and $null -eq (Select-LongshotBase @() @($baseSha))) 'no Longshot: none found, no base'
    Check (@(Find-LongshotInstalls $sa).Count -eq 1) 'install.json''s remembered folder is looked at first'
    $env:SQUADALA_LOCALAPPDATA = $lad

    # --- 8. The profile: made once, upscalers kept, saves/settings/env copied, not mods/trust ---
    $sqp = Join-Path $root 'sq-profile-test\profile'
    $from = Join-Path $profs 'p-0a1b2c3d'
    Check (New-SquadalaProfile $sqp $from 'D:\oot.nup' @()) 'profile made'
    $j = Get-Content -Raw -LiteralPath (Join-Path $sqp 'profile.json') | ConvertFrom-Json
    Check ($j.v -eq 1 -and $j.name -eq 'Squadala' -and $j.game -eq 'D:\oot.nup' -and (@($j.upscalers) -join ',') -eq 'fsr4' -and $j.language -eq 'en' -and $j.copy_of -eq 'p-0a1b2c3d') 'profile.json {v, name, game, upscalers (theirs), language, copy_of}'
    Check ((Read-Text (Join-Path $sqp 'saves\save\slot_01.bin')) -eq "save of $from" -and (Test-Path (Join-Path $sqp 'settings\settings.ini')) -and (Test-Path (Join-Path $sqp 'longshot_env.txt'))) 'saves, settings, longshot_env.txt copied'
    Check (-not (Test-Path (Join-Path $sqp 'mods')) -and -not (Test-Path (Join-Path $sqp 'trust.json'))) 'their mods and trust.json are not copied (Q2)'
    Write-File (Join-Path $sqp 'saves\save\slot_01.bin') 'played in Squadala'
    Check (-not (New-SquadalaProfile $sqp $from 'D:\other.nup' @()) -and (Read-Text (Join-Path $sqp 'saves\save\slot_01.bin')) -eq 'played in Squadala') 'an existing Squadala profile is never copied over again'
    $fresh = Join-Path $root 'sq-profile-test\fresh'
    [void](New-SquadalaProfile $fresh '' 'D:\oot.nup' @('dlss'))
    $j = Get-Content -Raw -LiteralPath (Join-Path $fresh 'profile.json') | ConvertFrom-Json
    Check ((@($j.upscalers) -join ',') -eq 'dlss' -and -not $j.copy_of) 'no Longshot profile: the installation''s upscalers, no copy_of'

    # --- 9. Program: written beside then moved; the same bytes are not written again ---
    $src = Join-Path $root 'kit-src\Longshot.exe'
    Write-File $src 'our program v1'
    $vd = Join-Path $root 'prog\longshot-4.0.0'
    $sha1 = Install-SquadalaProgram $src $vd
    Check ($sha1 -eq (Get-SquadalaSha256 $src) -and -not (Test-Path (Join-Path $vd 'Longshot.exe.new'))) 'program copied, checked, no .new left'
    $t1 = (Get-Item (Join-Path $vd 'Longshot.exe')).LastWriteTimeUtc
    Start-Sleep -Milliseconds 50
    [void](Install-SquadalaProgram $src $vd)
    Check ((Get-Item (Join-Path $vd 'Longshot.exe')).LastWriteTimeUtc -eq $t1) 'the same program is not written again'
    Write-File $src 'our program v2'
    [void](Install-SquadalaProgram $src $vd)
    Check ((Read-Text (Join-Path $vd 'Longshot.exe')) -eq 'our program v2') 'a new program replaces the old one'

    # --- 10. Arguments quoted as Windows reads them ---
    Check ((Join-SquadalaArgs @('build', '--profile', 'C:\A B\profile', '--game', 'C:\x\a.nup')) -eq 'build --profile "C:\A B\profile" --game C:\x\a.nup') 'a path with a space is one argument'
    Check ((Join-SquadalaArgs @('C:\A B\')) -eq '"C:\A B\\"') 'a trailing backslash before the closing quote is doubled'
    Check ((Join-SquadalaArgs @('')) -eq '""') 'an empty argument stays'

    # --- 11. The kit's program source (I1) ---
    $kit = Join-Path $root 'Squadala Kit'
    Check ($null -eq (Get-SquadalaProgramSource $kit)) 'a kit without longshot4\ starts as before (0.13)'
    # A fake Longshot.exe: writes its arguments and LONGSHOT_CACHE beside itself, one file per command.
    $fakeExe = Join-Path $root 'fake\Longshot.exe'
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $fakeExe) | Out-Null
    Add-Type -OutputType ConsoleApplication -OutputAssembly $fakeExe -TypeDefinition @'
using System;
using System.IO;
public static class FakeLongshot {
    public static int Main(string[] args) {
        string dir = AppDomain.CurrentDomain.BaseDirectory;
        string what = args.Length > 0 ? args[0] : "none";
        File.WriteAllText(Path.Combine(dir, what + ".txt"),
            string.Join("\n", args) + "\nCACHE=" + Environment.GetEnvironmentVariable("LONGSHOT_CACHE") + "\nKIT=" + Environment.GetEnvironmentVariable("OOT_COOP_KIT") + "\n");
        if (what == "build") {
            string exit = Environment.GetEnvironmentVariable("FAKE_BUILD_EXIT");
            return string.IsNullOrEmpty(exit) ? 0 : int.Parse(exit);
        }
        return 0;
    }
}
'@
    New-Item -ItemType Directory -Force -Path (Join-Path $kit 'longshot4'), (Join-Path $kit 'hookshot'), (Join-Path $kit 'scripts') | Out-Null
    Copy-Item -LiteralPath $fakeExe -Destination (Join-Path $kit 'longshot4\Longshot.exe')
    Write-File (Join-Path $kit 'longshot4\squadala-program.json') "{`"made_for`":`"v4.0.0`",`"bases`":[`"$($baseSha.ToUpperInvariant())`"]}"
    Write-File (Join-Path $kit 'hookshot\hookshot_coop.dll') 'module'
    Write-File (Join-Path $kit 'hookshot\msvcp140.dll') 'runtime'
    Copy-Item -LiteralPath (Join-Path $release 'kit\coop.ini.template') -Destination (Join-Path $kit 'scripts\coop.ini.template')
    Write-File (Join-Path $kit 'coop-options.ini') '# options'
    $source = Get-SquadalaProgramSource $kit
    Check ($source -and $source.MadeFor -eq 'v4.0.0' -and $source.Bases -contains $baseSha) 'kit source: made_for and bases (lower case) read'

    # --- 12. A whole start on the launcher install (section 1 tree): read-only, own folder, built on their cache ---
    $env:OOT_COOP_HS_CACHE = Join-Path $root 'hs-cache'   # (never this PC's own: checked untouched in 15)
    $env:SQUADALA_HOME = Join-Path $root 'home\Squadala'
    $env:OOT_COOP_DESKTOP = Join-Path $root 'desk'
    New-Item -ItemType Directory -Force -Path $env:OOT_COOP_DESKTOP | Out-Null
    $env:LONGSHOT_CACHE = 'before'
    function Read-SquadalaLongshotFolder { $script:askedLongshot++; return '' }
    function Get-SquadalaGameFile([string]$Kit) { $script:askedGame++; return $script:gameAnswer }
    $script:askedLongshot = 0; $script:askedGame = 0
    Write-File (Join-Path $profs 'p-0a1b2c3d\game.nup') 'nup'   # (the player's game file, where their profile names it)
    $before = Get-TreeState (Join-Path $lad 'Longshot')
    $code = Invoke-SquadalaV4Start $kit $source
    $vdir = Join-Path $env:SQUADALA_HOME 'longshot-4.0.0'
    Check ($code -eq 0) 'start: exit 0'
    $after = Get-TreeState (Join-Path $lad 'Longshot')
    Check ($after -eq $before) 'start: nothing under the Longshot folder written'
    if ($after -ne $before) { Compare-Object ($before -split "`n") ($after -split "`n") | ForEach-Object { Write-Host "  $($_.SideIndicator) $($_.InputObject)" } }
    Check ((Get-SquadalaSha256 (Join-Path $vdir 'Longshot.exe')) -eq (Get-SquadalaSha256 $fakeExe)) 'start: our program in <home>\longshot-4.0.0\'
    $sqd = Join-Path $vdir 'squadala'
    Check ((Test-Path (Join-Path $sqd 'hookshot_coop.dll')) -and (Test-Path (Join-Path $sqd 'msvcp140.dll')) -and (Test-Path (Join-Path $sqd 'coop.ini')) -and (Test-Path (Join-Path $sqd 'coop-options.ini'))) 'start: module, its DLLs, coop.ini, coop-options.ini in <version>\squadala\'
    Check ((Read-Text (Join-Path $sqd 'coop-kit.txt')).Trim() -eq $kit) 'start: coop-kit.txt names the kit'
    $b = (Read-Text (Join-Path $vdir 'build.txt')) -split "`n"
    $prof = Join-Path $env:SQUADALA_HOME 'profile'
    $theirGame = Join-Path (Join-Path $profs 'p-0a1b2c3d') 'game.nup'
    Check (($b[0..6] -join '|') -eq "build|--profile|$prof|--game|$theirGame|--output|user") 'start: build --profile <ours> --game <their game file> --output user'
    Check ($b -contains "CACHE=$(Join-Path $lad 'Longshot\cache\longshot-builder')") 'start: LONGSHOT_CACHE = their builder cache'
    Check ($b -contains "KIT=$kit") 'start: OOT_COOP_KIT = the kit'
    $deadline = [DateTime]::UtcNow.AddSeconds(20)
    while (-not (Test-Path (Join-Path $vdir 'play.txt')) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 200 }
    $pl = (Read-Text (Join-Path $vdir 'play.txt')) -split "`n"
    Check (($pl[0..4] -join '|') -eq "play|--profile|$prof|--output|user" -and ($pl -contains "CACHE=$(Join-Path $lad 'Longshot\cache\longshot-builder')")) 'start: play --profile <ours> on their cache'
    Check ($env:LONGSHOT_CACHE -eq 'before') 'start: LONGSHOT_CACHE of this window put back'
    $ij = Get-Content -Raw -LiteralPath (Join-Path $env:SQUADALA_HOME 'install.json') | ConvertFrom-Json
    Check ($ij.longshot_from -eq $v400 -and $ij.longshot_sha256 -eq $baseSha -and $ij.cache -eq (Join-Path $lad 'Longshot\cache\longshot-builder') -and $ij.program_sha256 -eq (Get-SquadalaSha256 $fakeExe) -and $ij.profile_from -eq (Join-Path $profs 'p-0a1b2c3d')) 'start: install.json keeps what was found and made'
    Check ($script:askedLongshot -eq 0 -and $script:askedGame -eq 0) 'start: nothing asked when Longshot is found'
    $lnk = (New-Object -ComObject WScript.Shell).CreateShortcut((Join-Path $env:OOT_COOP_DESKTOP 'Squadala.lnk'))
    Check ($lnk.TargetPath -eq (Join-Path $kit 'Start Squadala.bat')) 'start: the desktop shortcut runs Start Squadala.bat, not Longshot.exe'

    # --- 13. A failed build, a running game (123), too little space ---
    $env:FAKE_BUILD_EXIT = '121'
    Check ((Invoke-SquadalaV4Start $kit $source) -eq 1) 'start: a failed build is said, exit 1'
    $env:FAKE_BUILD_EXIT = '123'
    Check ((Invoke-SquadalaV4Start $kit $source) -eq 1) 'start: the profile held (123): "already running", exit 1'
    $env:FAKE_BUILD_EXIT = ''
    $script:SquadalaFreeBytes = [long]::MaxValue
    $t = (Get-Item (Join-Path $vdir 'Longshot.exe')).LastWriteTimeUtc
    Check ((Invoke-SquadalaV4Start $kit $source) -eq 1) 'start: not enough space: said, exit 1'
    $script:SquadalaFreeBytes = 4GB

    # --- 14. No Longshot at all: asked once, the game file asked, the per-user default cache, not asked again ---
    $env:SQUADALA_LOCALAPPDATA = Join-Path $root 'nolongshot'
    $env:SQUADALA_HOME = Join-Path $root 'home2\Squadala'
    $script:askedLongshot = 0; $script:askedGame = 0
    $script:gameAnswer = Join-Path $root 'my game.nup'
    Write-File $script:gameAnswer 'nup'
    Check ((Invoke-SquadalaV4Start $kit $source) -eq 0) 'no Longshot: start exit 0'
    $vdir2 = Join-Path $env:SQUADALA_HOME 'longshot-4.0.0'
    $b = (Read-Text (Join-Path $vdir2 'build.txt')) -split "`n"
    Check ($b[4] -eq $script:gameAnswer -and ($b -contains "CACHE=$(Join-Path $env:SQUADALA_LOCALAPPDATA 'Longshot\cache\longshot-builder')")) 'no Longshot: the game file asked, the per-user default cache (a later Longshot starts warm)'
    Check ($script:askedLongshot -eq 1 -and $script:askedGame -eq 1) 'no Longshot: "Where is your Longshot?" asked once'
    Check ((Invoke-SquadalaV4Start $kit $source) -eq 0 -and $script:askedLongshot -eq 1 -and $script:askedGame -eq 1) 'no Longshot: the next start asks nothing (install.json, the profile''s game)'

    # --- 15. Phase I4: update, keep the old program until built, fast check, repair, 0.13 saves, hs-cache, uninstall ---
    $env:SQUADALA_LOCALAPPDATA = $lad
    $env:SQUADALA_HOME = Join-Path $root 'home3\Squadala'
    $script:shaCalls = 0
    function Get-SquadalaSha256([string]$Path) { if ($Path -like '*Longshot.exe*') { $script:shaCalls++ }; return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant() }
    Write-File (Join-Path $kit 'VERSION.txt') 'Squadala! v0.14.0'
    # (0.13 kit game with save slots: copied first, once)
    $acct = '5a3c9e1f0b7d24680000000000000001'
    Write-File (Join-Path $kit 'hookshot\game\image.bin') 'image'
    Write-File (Join-Path $kit "hookshot\game\user\save\$acct\slot_00") 'v3 slot 0'
    Write-File (Join-Path $kit "hookshot\game\user\save\$acct\account.sav") 'v3 account'
    Write-File (Join-Path $kit "hookshot\game\user\save\$acct-coop\slot_00") 'guest'
    Write-File (Join-Path $env:OOT_COOP_HS_CACHE 'aaaaaaaaaaaaaaaaaaaa\game\x.bin') ('x' * 2048)
    Check ((Invoke-SquadalaV4Start $kit $source) -eq 0) 'I4: first start from a 0.13 kit: exit 0'
    $p3 = Join-Path $env:SQUADALA_HOME 'profile'
    $v3 = Join-Path $env:SQUADALA_HOME 'longshot-4.0.0'
    Check ((Read-Text (Join-Path $p3 "saves\save\$acct\slot_00")) -eq 'v3 slot 0' -and (Read-Text (Join-Path $p3 "saves\save\$acct\account.sav")) -eq 'v3 account') 'I4: the 0.13 kit game''s slots copied into saves\save\<account>'
    Check (-not (Test-Path (Join-Path $p3 'saves\save\slot_01.bin')) -and -not (Test-Path (Join-Path $p3 "saves\save\$acct-coop"))) 'I4: the 0.13 saves come first: no Longshot profile saves, no guest folder'
    Check ((Test-Path (Join-Path $p3 'settings\settings.ini'))) 'I4: the Longshot settings still copied'
    $ij = Get-Content -Raw (Join-Path $env:SQUADALA_HOME 'install.json') | ConvertFrom-Json
    Check ($ij.kit_version -eq '0.14.0' -and $ij.module_sha256 -and $ij.program_size -gt 0 -and $ij.source_time -gt 0) 'I4: install.json keeps kit version, module, program size/time'
    Write-File (Join-Path $kit "hookshot\game\user\save\$acct\slot_00") 'v3 slot 0 played again'
    $script:shaCalls = 0
    $t0 = (Get-Item (Join-Path $v3 'Longshot.exe')).LastWriteTimeUtc
    Check ((Invoke-SquadalaV4Start $kit $source) -eq 0) 'I4: a start with nothing changed: exit 0'
    Check ($script:shaCalls -eq 0) "I4: fast check: no program hashed when size + time match install.json ($script:shaCalls)"
    Check ((Read-Text (Join-Path $p3 "saves\save\$acct\slot_00")) -eq 'v3 slot 0') 'I4: 0.13 saves copied once only'
    Check ((Read-Text (Join-Path $env:OOT_COOP_HS_CACHE 'aaaaaaaaaaaaaaaaaaaa\game\x.bin')) -eq ('x' * 2048) -and -not ((Get-Content -Raw (Join-Path $env:SQUADALA_HOME 'install.json') | ConvertFrom-Json).PSObject.Properties.Name -contains 'v3_cache_removed')) 'I4: hs-cache (hs.py''s, test lanes) untouched after a good v4 start'
    # (a newer kit, module only: seconds, the program not written)
    $kit2 = Join-Path $root 'Squadala Kit 2'
    Copy-Item -LiteralPath $kit -Destination $kit2 -Recurse
    Write-File (Join-Path $kit2 'VERSION.txt') 'Squadala! v0.14.1'
    Write-File (Join-Path $kit2 'hookshot\hookshot_coop.dll') 'module 2'
    $src2 = Get-SquadalaProgramSource $kit2
    $w = Get-SquadalaUpdateWords $ij (Get-SquadalaKitStamp $kit2) $false
    Check ($w -match 'Updating Squadala \(0\.14\.0 -> 0\.14\.1\): co-op files only, seconds') "I4: module-only update words ($w)"
    Check ((Invoke-SquadalaV4Start $kit2 $src2) -eq 0) 'I4: module-only update: exit 0'
    Check ((Get-Item (Join-Path $v3 'Longshot.exe')).LastWriteTimeUtc -eq $t0 -and -not (Test-Path (Join-Path $v3 'Longshot.exe.previous'))) 'I4: module-only update: the program is not written again'
    Check ((Read-Text (Join-Path $v3 'squadala\hookshot_coop.dll')) -eq 'module 2' -and (Get-Content -Raw (Join-Path $env:SQUADALA_HOME 'install.json') | ConvertFrom-Json).kit_version -eq '0.14.1') 'I4: module-only update: the new module in the module home, install.json says 0.14.1'
    # (a new program: the old one kept until the new game is built)
    $kit3 = Join-Path $root 'Squadala Kit 3'
    Copy-Item -LiteralPath $kit2 -Destination $kit3 -Recurse
    $bytes = [System.IO.File]::ReadAllBytes((Join-Path $kit3 'longshot4\Longshot.exe')) + [byte[]](1, 2, 3)
    [System.IO.File]::WriteAllBytes((Join-Path $kit3 'longshot4\Longshot.exe'), $bytes)
    $src3 = Get-SquadalaProgramSource $kit3
    $oldSha = Get-SquadalaSha256 (Join-Path $v3 'Longshot.exe')
    $env:FAKE_BUILD_EXIT = '121'
    Check ((Invoke-SquadalaV4Start $kit3 $src3) -eq 1) 'I4: program update, build fails: exit 1'
    Check ((Get-SquadalaSha256 (Join-Path $v3 'Longshot.exe.previous')) -eq $oldSha -and (Get-SquadalaSha256 (Join-Path $v3 'Longshot.exe')) -eq (Get-SquadalaSha256 $src3.Exe)) 'I4: program update: the old program kept as Longshot.exe.previous until built'
    # (a second program update before a good build: the .previous, the last program built with, is kept; hashed once each)
    $kit4 = Join-Path $root 'Squadala Kit 4'
    Copy-Item -LiteralPath $kit3 -Destination $kit4 -Recurse
    $b4 = [System.IO.File]::ReadAllBytes((Join-Path $kit4 'longshot4\Longshot.exe')); $b4[$b4.Length - 1] = [byte](($b4[$b4.Length - 1] + 1) % 256)
    [System.IO.File]::WriteAllBytes((Join-Path $kit4 'longshot4\Longshot.exe'), $b4)
    $src4 = Get-SquadalaProgramSource $kit4
    $script:shaCalls = 0
    Check ((Invoke-SquadalaV4Start $kit4 $src4) -eq 1) 'I4: second program update, build fails again: exit 1'
    Check ($script:shaCalls -eq 3) "I4: changed program of the same size: kit, installed and copy hashed once each ($script:shaCalls)"
    Check ((Get-SquadalaSha256 (Join-Path $v3 'Longshot.exe.previous')) -eq $oldSha -and (Get-SquadalaSha256 (Join-Path $v3 'Longshot.exe')) -eq (Get-SquadalaSha256 $src4.Exe)) 'I4: second update before a good build: the first .previous (last built with) kept'
    $env:FAKE_BUILD_EXIT = ''
    Check ((Invoke-SquadalaV4Start $kit3 $src3) -eq 0 -and -not (Test-Path (Join-Path $v3 'Longshot.exe.previous'))) 'I4: program update: built, the old program removed'
    # (repair: the program written again, then verify --profile --repair)
    Remove-Item -LiteralPath (Join-Path $v3 'verify.txt') -ErrorAction SilentlyContinue
    Check ((Invoke-SquadalaV4Start $kit3 $src3 -Repair) -eq 0) 'I4: -Repair: exit 0'
    $vf = (Read-Text (Join-Path $v3 'verify.txt')) -split "`n"
    Check (($vf[0..5] -join '|') -eq "verify|--profile|$p3|--repair|--output|user") 'I4: -Repair runs verify --profile <ours> --repair'
    $until = [DateTime]::UtcNow.AddSeconds(15)
    while ($true) {   # (the fake game the last start played may still hold the program for a moment)
        try { [System.IO.File]::WriteAllText((Join-Path $v3 'Longshot.exe'), 'damaged'); break } catch { if ([DateTime]::UtcNow -gt $until) { throw }; Start-Sleep -Milliseconds 200 }
    }
    $said = @(Invoke-SquadalaV4Start $kit3 $src3 -Repair 6>&1)
    Check (("$($said[-1])" -eq '0') -and (Get-SquadalaSha256 (Join-Path $v3 'Longshot.exe')) -eq (Get-SquadalaSha256 $src3.Exe)) 'I4: -Repair: a damaged program is written again from the kit'
    Check (-not ($said | Where-Object { "$_" -match 'Updating Squadala' }) -and ($said | Where-Object { "$_" -match '^Repair: ' })) 'I4: -Repair of a damaged program (same kit): says Repair, not "Updating Squadala"'
    # (uninstall: keeps the saves when asked, never the Longshot folder)
    . (Join-Path $scripts 'uninstall.ps1') -NoRun
    Write-File (Join-Path $env:SQUADALA_HOME 'profileB\saves\save\b.bin') 'b'
    Write-File (Join-Path $env:SQUADALA_HOME 'profileB\settings\settings.toml') 's'
    $lbefore = Get-TreeState (Join-Path $lad 'Longshot')
    $until = [DateTime]::UtcNow.AddSeconds(15)
    while ((Get-SquadalaRunning $env:SQUADALA_HOME) -and [DateTime]::UtcNow -lt $until) { Start-Sleep -Milliseconds 200 }   # (the fake game ends)
    $say = @(Invoke-SquadalaUninstall $env:SQUADALA_HOME 'keep' $env:OOT_COOP_DESKTOP)
    $left = @(Get-ChildItem -LiteralPath $env:SQUADALA_HOME -Recurse -Directory | ForEach-Object { $_.FullName.Substring($env:SQUADALA_HOME.Length + 1) } | Where-Object { $_ -notlike 'profile*\saves\*' })
    Check ((($left | Sort-Object) -join ',') -eq 'profile,profile\saves,profileB,profileB\saves') "I4: uninstall keep: only the profiles' saves left ($($left -join ','))"
    Check ((Read-Text (Join-Path $p3 "saves\save\$acct\slot_00")) -eq 'v3 slot 0' -and -not (Test-Path (Join-Path $env:SQUADALA_HOME 'install.json'))) 'I4: uninstall keep: the saves are whole, install.json gone'
    Check (-not (Test-Path (Join-Path $env:OOT_COOP_DESKTOP 'Squadala.lnk')) -and (Get-TreeState (Join-Path $lad 'Longshot')) -eq $lbefore) 'I4: uninstall: the shortcut gone, the Longshot folder untouched'
    Check (($say -join ' ') -match 'saves are kept') 'I4: uninstall keep: said where the saves are'
    $script:askedLongshot = 0
    Check ((Invoke-SquadalaV4Start $kit3 $src3) -eq 0 -and (Read-Text (Join-Path $p3 "saves\save\$acct\slot_00")) -eq 'v3 slot 0' -and $script:SquadalaSavesFrom -eq 'kept') 'I4: a reinstall uses the kept saves'
    $until = [DateTime]::UtcNow.AddSeconds(15)
    while ((Get-SquadalaRunning $env:SQUADALA_HOME) -and [DateTime]::UtcNow -lt $until) { Start-Sleep -Milliseconds 200 }
    [void](Invoke-SquadalaUninstall $env:SQUADALA_HOME 'delete' $env:OOT_COOP_DESKTOP)
    Check (-not (Test-Path $env:SQUADALA_HOME)) 'I4: uninstall delete: the Squadala folder is gone'
    Check ((@(Invoke-SquadalaUninstall $env:SQUADALA_HOME 'keep' '') -join ' ') -match 'not installed') 'I4: uninstall with nothing installed says so'
} finally {
    $env:OOT_COOP_HS_CACHE = $had.V
    $env:SQUADALA_LOCALAPPDATA = $had.L; $env:SQUADALA_HOME = $had.H; $env:OOT_COOP_DESKTOP = $had.D; $env:LONGSHOT_CACHE = $had.C
    $env:FAKE_BUILD_EXIT = ''
    Start-Sleep -Milliseconds 300
    Remove-Item -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue
}
if ($failed) { Write-Host "$failed failed"; exit 1 }
Write-Host 'all passed'
