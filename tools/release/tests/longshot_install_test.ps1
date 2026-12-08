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
using System.Text.RegularExpressions;
public static class FakeLongshot {
    public static int Main(string[] args) {
        string dir = AppDomain.CurrentDomain.BaseDirectory;
        string what = args.Length > 0 ? args[0] : "none";
        File.WriteAllText(Path.Combine(dir, what + ".txt"),
            string.Join("\n", args) + "\nCACHE=" + Environment.GetEnvironmentVariable("LONGSHOT_CACHE") + "\nKIT=" + Environment.GetEnvironmentVariable("OOT_COOP_KIT") + "\n");
        // (every command in order, with its argument count: design-v4-kit-mods P1 checks one argv entry per id)
        File.AppendAllText(Path.Combine(dir, "calls.log"), args.Length + ":" + string.Join("|", args) + "\n");
        string prof = null;
        for (int i = 0; i + 1 < args.Length; i++) if (args[i] == "--profile") prof = args[i + 1];
        if (what == "mod" && Array.IndexOf(args, "remove") >= 0) {
            // (mod --profile P --output json remove ID, design-v4-kit-mods P3: the entry and its folder go, as Longshot's
            // remove; an id with no entry answers not_found as remove_unlisted does for a local/ id)
            string rid = args[args.Length - 1];
            string rpj = Path.Combine(prof, "profile.json");
            string rt = File.ReadAllText(rpj);
            Regex entry = new Regex("\\{\"id\": \"" + Regex.Escape(rid) + "\"[^}]*\\}(, )?");
            if (!entry.IsMatch(rt)) {
                Console.WriteLine("{\"error\": {\"code\": \"not_found\", \"text\": \"" + rid + ": not installed\"}}");
                return 1;
            }
            // (the folder is the entry's "path" when it has one: a mod.toml id is not the folder's name)
            Match rpath = Regex.Match(entry.Match(rt).Value, "\"path\": \"mods/([^\"]*)\"");
            File.WriteAllText(rpj, entry.Replace(rt, "", 1));
            string rdir = Path.Combine(prof, "mods", rpath.Success ? rpath.Groups[1].Value : rid.Substring(rid.IndexOf('/') + 1));
            if (Directory.Exists(rdir)) Directory.Delete(rdir, true);
            Console.WriteLine("{\"ok\": true}");
            return 0;
        }
        if (what == "mod") {
            // (mod --profile P --output json enable ID: FAKE_ENABLE_FAIL's id answers needs_trust; any other is switched
            // on in profile.json as Longshot does: an off "copied" entry turns on, a missing one is added on)
            string id = args[args.Length - 1];
            if (id == Environment.GetEnvironmentVariable("FAKE_ENABLE_FAIL")) {
                Console.WriteLine("{\"error\": {\"code\": \"needs_trust\", \"text\": \"" + id + " asks for trust\"}}");
                return 1;
            }
            string pj = Path.Combine(prof, "profile.json");
            string t = File.ReadAllText(pj);
            // (the entry's other keys, such as "path", may stand between its id and its "on")
            Regex off = new Regex("(\"id\": \"" + Regex.Escape(id) + "\"[^}]*?)\"on\": false, \"copied\": true");
            if (off.IsMatch(t)) t = off.Replace(t, "$1\"on\": true", 1);
            else if (!t.Contains("\"id\": \"" + id + "\"")) t = t.Replace("\"mods\": [", "\"mods\": [{\"id\": \"" + id + "\", \"on\": true}" + (t.Contains("\"mods\": []") ? "" : ", "));
            File.WriteAllText(pj, t);
            Console.WriteLine("{\"ok\": true}");
            return 0;
        }
        if (what == "build") {
            // (FAKE_BUILD_MAKES: the pack's folder appears during the build and the build's record enters it off+copied)
            string makes = Environment.GetEnvironmentVariable("FAKE_BUILD_MAKES");
            if (!string.IsNullOrEmpty(makes) && !Directory.Exists(makes)) {
                Directory.CreateDirectory(makes);
                string pj = Path.Combine(prof, "profile.json");
                File.WriteAllText(pj, File.ReadAllText(pj).Replace("\"mods\": []", "\"mods\": [{\"id\": \"local/coop-puppet\", \"on\": false, \"copied\": true}]"));
            }
            // (FAKE_BUILD_TABLE: a size table that appears during the build, as the pack's when its make switches it in then)
            string table = Environment.GetEnvironmentVariable("FAKE_BUILD_TABLE");
            if (!string.IsNullOrEmpty(table)) { Directory.CreateDirectory(Path.GetDirectoryName(table)); File.WriteAllText(table, "t"); }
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

    # --- 16. design-v4-kit-mods P1: the kit's own mods switched on with Longshot's own `mod enable` ---
    $env:SQUADALA_LOCALAPPDATA = $lad
    $env:SQUADALA_HOME = Join-Path $root 'home4\Squadala'
    $p4 = Join-Path $env:SQUADALA_HOME 'profile'
    $v4dir = Join-Path $env:SQUADALA_HOME 'longshot-4.0.0'
    $calls = Join-Path $v4dir 'calls.log'
    $nupJ = $script:gameAnswer -replace '\\', '\\'
    function Set-P1Profile([string]$Mods, [switch]$Folder) {
        Write-File (Join-Path $p4 'profile.json') "{`"v`": 1, `"name`": `"Squadala`", `"game`": `"$nupJ`", `"mods_recorded`": 1, `"mods`": [$Mods]}"
        $d = Join-Path $p4 'mods\coop-puppet'
        Remove-Item -LiteralPath $d -Recurse -Force -ErrorAction SilentlyContinue
        if ($Folder) { Write-File (Join-Path $d 'coop_puppet.json') '{}' }
        Remove-Item -LiteralPath $calls -Force -ErrorAction SilentlyContinue
    }
    # (the start with its window lines: { Code; Text; Calls (commands in order, play waited for) })
    function Invoke-P1Start {
        $all = @(Invoke-SquadalaV4Start $kit $source 6>&1)
        $deadline = [DateTime]::UtcNow.AddSeconds(20)
        while (-not ((Read-Text $calls) -match '(?m)^\d+:play\|') -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 200 }
        return [pscustomobject]@{ Code = "$($all[-1])"; Text = (($all | ForEach-Object { "$_" }) -join "`n"); Calls = @((Read-Text $calls) -split "`n" | Where-Object { $_ } | ForEach-Object { ($_ -split '\|')[0] -replace '^\d+:', '' } | Where-Object { $_ -in 'mod', 'build', 'play' }) }
    }
    $enableLine = "7:mod|--profile|$p4|--output|json|enable|local/coop-puppet"
    # (a) owner3's profile: the pack in place, Longshot's record left it off + copied -> switched on before the build, one build
    Set-P1Profile '{"id": "local/coop-puppet", "path": "mods/coop-puppet", "on": false, "copied": true}' -Folder
    $r = Invoke-P1Start
    Check ($r.Code -eq '0' -and (($r.Calls -join ',') -eq 'mod,build,play')) "p1 copied+off: enable, then one build, then play [$($r.Calls -join ',')]"
    $firstMod = @((Read-Text $calls) -split "`n" | Where-Object { $_ -match '^\d+:mod\|' })[0]
    Check ($firstMod -eq $enableLine) "p1 enable: mod --profile <ours> --output json enable local/coop-puppet [$firstMod]"
    Check ($r.Text -match "co-op pack: switched on \(it was off in Longshot's list\)" -and (Get-SquadalaModEntry $p4 'coop-puppet').On) 'p1 copied+off: said, and on in profile.json'
    # (b) the next start: on already -> no enable, one build
    Remove-Item -LiteralPath $calls -Force
    $r = Invoke-P1Start
    Check ((($r.Calls -join ',') -eq 'build,play') -and -not ($r.Text -match 'switched on')) "p1 on: no enable, one build [$($r.Calls -join ',')]"
    # (c) the player switched it off (no "copied"): left off, said, never enabled
    Set-P1Profile '{"id": "local/coop-puppet", "path": "mods/coop-puppet", "on": false}' -Folder
    $r = Invoke-P1Start
    Check ((($r.Calls -join ',') -eq 'build,play') -and $r.Text -match 'co-op pack: left off' -and -not (Get-SquadalaModEntry $p4 'coop-puppet').On) "p1 player off: left off, said, one build [$($r.Calls -join ',')]"
    # (d) a first start: no pack before the build; it is switched in during it and recorded off -> enable + a second build
    Set-P1Profile ''
    $env:FAKE_BUILD_MAKES = Join-Path $p4 'mods\coop-puppet'
    $r = Invoke-P1Start
    $env:FAKE_BUILD_MAKES = ''
    Check ($r.Code -eq '0' -and (($r.Calls -join ',') -eq 'build,mod,build,play') -and $r.Text -match 'Putting the co-op pack into the game') "p1 switched in: enable after the build, a second build, play [$($r.Calls -join ',')]"
    # (e) needs_trust: one line with the hint, no second try this start, no second build, play still once
    Set-P1Profile '{"id": "local/coop-puppet", "path": "mods/coop-puppet", "on": false, "copied": true}' -Folder
    $env:FAKE_ENABLE_FAIL = 'local/coop-puppet'
    $r = Invoke-P1Start
    $env:FAKE_ENABLE_FAIL = ''
    Check ($r.Code -eq '0' -and (($r.Calls -join ',') -eq 'mod,build,play')) "p1 needs_trust: one try, one build, play [$($r.Calls -join ',')]"
    Check (@([regex]::Matches($r.Text, 'coop-puppet: not switched on \(needs_trust: local/coop-puppet asks for trust\)\. accept it in the Mods tab')).Count -eq 1) 'p1 needs_trust: one line with the hint'
    # (f) a folder name with a space is ONE argument; a failure of one id does not stop the other
    Set-P1Profile ''
    Write-File (Join-Path $p4 'mods\OoT Character Select\romfs\x.txt') 'x'
    Write-File (Join-Path $p4 'mods\coop-puppet\coop_puppet.json') '{}'
    $env:FAKE_ENABLE_FAIL = 'local/coop-puppet'
    $n = Enable-SquadalaMods (Join-Path $v4dir 'Longshot.exe') $p4 'c' @('coop-puppet', 'OoT Character Select', 'not-there') 6>$null
    $env:FAKE_ENABLE_FAIL = ''
    $cl = @((Read-Text $calls) -split "`n" | Where-Object { $_ })
    Check ($n -eq 1 -and $cl.Count -eq 2 -and $cl[1] -eq "7:mod|--profile|$p4|--output|json|enable|local/OoT Character Select") "p1 space id: one argument, the other id still on, an absent folder skipped [$($cl -join ' / ')]"
    Check ((Get-SquadalaModEntry $p4 'OoT Character Select').On -and $null -eq (Get-SquadalaModEntry $p4 'coop-puppet')) 'p1: the failed id is left as it was'
    # --- 17. design-v4-kit-mods P3: the randomizer on Longshot 4 (OOTRR into <home>\tools\ootrr, seeds in profile\mods) ---
    # (a stand-in ootrr.exe, compiled here: 'shuffle 1 1' ends with 0 as OOTRR's does; zipped as a release with its SHA-256)
    $oSrc = Join-Path $root 'fake-ootrr'
    $fakeOotrr = Join-Path $oSrc 'OOTRR-0.9.0-windows-x64-portable\ootrr.exe'
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $fakeOotrr), (Join-Path $kit 'hookshot\downloads') | Out-Null
    Add-Type -OutputType ConsoleApplication -OutputAssembly $fakeOotrr -TypeDefinition 'public static class FakeOotrr { public static int Main(string[] a) { if (a.Length == 3 && a[0] == "shuffle") { return 0; } if (a.Length >= 5 && a[0] == "build") { string d = System.IO.Path.Combine(a[3], a[4]); System.IO.Directory.CreateDirectory(d); System.IO.File.WriteAllText(System.IO.Path.Combine(d, "coop-seed.txt"), "built"); return 0; } return 2; } }'
    $oZip = Join-Path $kit 'hookshot\downloads\OOTRR-test.zip'
    & "$env:SystemRoot\System32\tar.exe" -a -c -f $oZip -C $oSrc 'OOTRR-0.9.0-windows-x64-portable'
    $oSha = (Get-FileHash -LiteralPath $oZip -Algorithm SHA256).Hash.ToLowerInvariant()
    Write-File (Join-Path $kit 'hookshot\OOTRR.txt') "release=v0.9.0`nurl=https://example.invalid/ootrr`nwindows=OOTRR-test.zip`nwindows_sha256=$oSha`n"
    $sqTools = Join-Path $env:SQUADALA_HOME 'tools'
    # (g) a whole start: OOTRR lands in <home>\tools\ootrr (the module's v4 place), says ok; the start's commands are unchanged
    Set-P1Profile '{"id": "local/coop-puppet", "path": "mods/coop-puppet", "on": true}' -Folder
    $r = Invoke-P1Start
    Check ($r.Code -eq '0' -and (($r.Calls -join ',') -eq 'build,play') -and (Test-Path -LiteralPath (Join-Path $sqTools 'ootrr\ootrr.exe')) -and
           (Read-Text (Join-Path $sqTools 'ootrr-setup.txt')).Trim() -eq 'ok v0.9.0' -and $r.Text -match 'randomizer: OOTRR v0\.9\.0 -> ') "p3 start: OOTRR in <home>\tools\ootrr, ok, one build [$($r.Calls -join ',')]"
    # (h) another OOTRR release than the one there: each seed this PC can make again goes with Longshot's mod remove (entry and
    # folder); one with no entry (not_found) is deleted by hand; a seed put in by hand and the pack stay
    $pm = Join-Path $p4 'mods'
    # (AB is an OOTRR 0.9.1 seed: its mod.toml names it local/randomizer-ab, and so does its entry; NE has no mod.toml)
    Set-P1Profile '{"id": "local/randomizer-ab", "path": "mods/randomizer-AB", "on": true}, {"id": "local/coop-puppet", "path": "mods/coop-puppet", "on": true}' -Folder
    foreach ($s in 'randomizer-AB', 'randomizer-NE') {
        Write-File (Join-Path $pm "$s\coop-seed.txt") 'x'
        Write-File (Join-Path $pm "$s\coop-rando.txt") 'default'
        Write-File (Join-Path $pm "oot-remake-randomizer\$s.ootrr") '{}'
    }
    Write-File (Join-Path $pm 'randomizer-AB\mod.toml') "id = `"local/randomizer-ab`"`nname = `"Randomizer AB`"`n"
    Write-File (Join-Path $pm 'randomizer-hand\coop-seed.txt') 'hand'
    Write-File (Join-Path $sqTools 'ootrr\coop-ootrr.txt') "v0.8.2 $oSha"
    $r = Invoke-P1Start
    $cl = @((Read-Text $calls) -split "`n" | Where-Object { $_ -match '^\d+:mod\|' })
    Check ($r.Code -eq '0' -and (($r.Calls -join ',') -eq 'mod,mod,build,play') -and $cl[0] -ceq "7:mod|--profile|$p4|--output|json|remove|local/randomizer-ab" -and
           $cl[1] -eq "7:mod|--profile|$p4|--output|json|remove|local/randomizer-NE") "p3 new OOTRR: mod remove per seed, then one build [$($cl -join ' / ')]"
    Check (-not (Test-Path -LiteralPath (Join-Path $pm 'randomizer-AB')) -and $null -eq (Get-SquadalaModEntry $p4 'randomizer-AB') -and
           -not (Test-Path -LiteralPath (Join-Path $pm 'randomizer-NE')) -and -not (Test-Path -LiteralPath (Join-Path $pm 'oot-remake-randomizer\randomizer-AB.ootrr')) -and
           (Test-Path -LiteralPath (Join-Path $pm 'randomizer-hand\coop-seed.txt')) -and (Get-SquadalaModEntry $p4 'coop-puppet').On) 'p3 new OOTRR: seeds and their entries gone, the seed files gone, a hand-put seed and the pack stay'
    Check (@([regex]::Matches($r.Text, 'seed randomizer-(AB|NE) removed for OOTRR v0\.9\.0')).Count -eq 2 -and (Read-Text (Join-Path $sqTools 'ootrr\coop-ootrr.txt')).Trim() -eq "v0.9.0 $oSha") 'p3 new OOTRR: said per seed, the new release in place'
    # (i) a remove Longshot refuses: one line with its words (the start goes on)
    Write-File (Join-Path $pm 'randomizer-ZZ\coop-seed.txt') 'x'; Write-File (Join-Path $pm 'randomizer-ZZ\coop-rando.txt') 'default'
    Write-File (Join-Path $pm 'oot-remake-randomizer\randomizer-ZZ.ootrr') '{}'
    $zl = @(Remove-KitRandoSeeds 'unused' 'v1' 'v0' $pm { param([string]$Name) "refused: $Name is busy" })
    Check ($zl.Count -eq 1 -and $zl[0] -match 'randomizer-ZZ could not be removed for OOTRR v1 \(refused: randomizer-ZZ is busy\)') "p3 remove refused: said with Longshot's words [$($zl -join ' | ')]"
    # (i2) the id every kit-side mod call asks with (Get-KitModId, as the module's IdOf): a mod.toml's top-level id when it
    # is one Longshot takes, else local/<folder>; an OOTRR 0.9.1 seed is enabled and found by its mod.toml id
    $idm = Join-Path $root 'modid'
    Write-File (Join-Path $idm 'plain\x.txt') 'x'
    Write-File (Join-Path $idm 'toml-a\mod.toml') "# a seed`r`nname = `"A`"`r`n  id = `"local/randomizer-ab`"  # its id`r`n"
    Write-File (Join-Path $idm 'toml-b\mod.toml') "id = 'local/lit.mod_1'`n"
    Write-File (Join-Path $idm 'toml-c\mod.toml') "id = `"local/Randomizer-AB`"`n"
    Write-File (Join-Path $idm 'toml-d\mod.toml') "name = `"D`"`n[mod]`nid = `"local/inner`"`n"
    Write-File (Join-Path $idm 'toml-e\mod.toml') "id = `"randomizer-ab`"`n"
    Write-File (Join-Path $idm 'toml-f\mod.toml') "id = `"local/a/b`"`n"
    Write-File (Join-Path $idm 'toml-g\mod.toml') "id = `"local/first`"`nid = `"local/second`"`n"
    $ids = @('plain', 'toml-a', 'toml-b', 'toml-c', 'toml-d', 'toml-e', 'toml-f', 'toml-g', 'none') | ForEach-Object { Get-KitModId $idm $_ }
    Check (($ids -join ',') -ceq 'local/plain,local/randomizer-ab,local/lit.mod_1,local/toml-c,local/toml-d,local/toml-e,local/toml-f,local/first,local/none') "mod id: mod.toml's id (basic/literal string, first stands), else local/<folder> (upper case, no '/', two '/', in a table) [$($ids -join ',')]"
    Set-P1Profile '{"id": "local/randomizer-ab", "path": "mods/randomizer-QQ", "on": false, "copied": true}'
    Write-File (Join-Path $pm 'randomizer-QQ\mod.toml') "id = `"local/randomizer-ab`"`n"
    Remove-Item -LiteralPath $calls -Force -ErrorAction SilentlyContinue
    $n = Enable-SquadalaMods (Join-Path $v4dir 'Longshot.exe') $p4 'c' @('randomizer-QQ') 6>$null
    $cl = @((Read-Text $calls) -split "`n" | Where-Object { $_ -match '^\d+:mod\|' })
    Check ($n -eq 1 -and $cl.Count -eq 1 -and $cl[0] -ceq "7:mod|--profile|$p4|--output|json|enable|local/randomizer-ab" -and (Get-SquadalaModEntry $p4 'randomizer-QQ').On) "mod id: enable asks with the seed's mod.toml id and finds its entry on [$($cl -join ' / ')]"
    Set-P1Profile '{"id": "local/randomizer-ab", "on": false}'
    Check ((Test-KitModListOff $pm 'randomizer-QQ') -and $null -ne (Get-SquadalaModEntry $p4 'randomizer-QQ')) 'mod id: an entry with only the mod.toml id (no path) is the seed''s, off'
    # (review CHANGES round 4: Longshot's rule, loader/mod.rs read_state, as the module's TomlRows: only the first entry with
    # the folder's exact id switches it; no such entry: a mod.toml folder is off (:1568), a plain one off once recorded (:1840))
    Set-P1Profile '{"id": "local/randomizer-QQ", "on": false}'
    Check ((Test-KitModListOff $pm 'randomizer-QQ') -and $null -eq (Get-SquadalaModEntry $p4 'randomizer-QQ')) 'mod id: a local/<folder> entry is not a mod.toml seed''s: no entry of its own -> off'
    Set-P1Profile '{"id": "local/randomizer-QQ", "path": "mods/randomizer-QQ", "on": true}'
    Check ((Test-KitModListOff $pm 'randomizer-QQ') -and $null -eq (Get-SquadalaModEntry $p4 'randomizer-QQ')) 'mod id: a stale local/<folder> entry with its path, on, is not the seed''s switch: off, no entry'
    Set-P1Profile '{"id": "local/randomizer-QQ", "path": "mods/randomizer-QQ", "on": false}, {"id": "local/randomizer-ab", "on": true}'
    Check (-not (Test-KitModListOff $pm 'randomizer-QQ') -and (Get-SquadalaModEntry $p4 'randomizer-QQ').On) 'mod id: the seed''s own id switches it on, not a stale entry before it'
    Set-P1Profile '{"id": "local/randomizer-ab", "on": true}, {"id": "local/randomizer-ab", "on": false}'
    Check (-not (Test-KitModListOff $pm 'randomizer-QQ')) 'mod id: an id twice: its first entry stands (mod.rs:1849)'
    Set-P1Profile '{"id": "local/Randomizer-ab", "on": true}'
    Check ((Test-KitModListOff $pm 'randomizer-QQ') -and $null -eq (Get-SquadalaModEntry $p4 'randomizer-QQ')) 'mod id: an id in another case is not the seed''s'
    $pj4 = Join-Path $p4 'profile.json'
    Write-File $pj4 '{"v": 1, "mods": []}'
    Check (Test-KitModListOff $pm 'randomizer-QQ') 'mod id: a mod.toml seed with no entry is off in a list not recorded too (mod.rs:1568)'
    Write-File $pj4 '{"v": 1, "mods": [{"id": 3}]}'
    Check (Test-KitModListOff $pm 'randomizer-QQ') 'mod id: a list that cannot be read leaves a mod.toml seed off'
    Remove-Item -LiteralPath (Join-Path $pm 'randomizer-QQ') -Recurse -Force
    # (a plain folder: its row is local/<folder>, on when the list does not name it until the list is recorded)
    Write-File (Join-Path $pm 'plain-PP\x.txt') 'x'
    Write-File $pj4 '{"v": 1, "mods": []}'
    Check (-not (Test-KitModListOff $pm 'plain-PP')) 'plain folder: no entry in a list not recorded -> on'
    Write-File $pj4 '{"v": 1, "mods": [{"id": 3}]}'
    Check (-not (Test-KitModListOff $pm 'plain-PP')) 'plain folder: a list that cannot be read -> on'
    Set-P1Profile ''
    Check (Test-KitModListOff $pm 'plain-PP') 'plain folder: no entry in a recorded list -> off (mod.rs:1840)'
    Write-File $pj4 '{"v": 1, "mods_recorded": false, "mods": []}'
    Check (Test-KitModListOff $pm 'plain-PP') 'plain folder: "mods_recorded" present (any value) is recorded'
    Write-File $pj4 '{"v": 1, "mods": [{"id": "local/plain-pp", "path": "mods/plain-PP", "on": false}, {"id": "local/other", "path": "mods/plain-PP", "on": false}]}'
    Check (-not (Test-KitModListOff $pm 'plain-PP') -and $null -eq (Get-SquadalaModEntry $p4 'plain-PP')) 'plain folder: entries under another id (another case, or only its path) are not its switch'
    Write-File $pj4 '{"v": 1, "mods_recorded": true, "mods": [{"id": "local/plain-PP", "on": true}]}'
    Check (-not (Test-KitModListOff $pm 'plain-PP') -and (Get-SquadalaModEntry $p4 'plain-PP').On) 'plain folder: its own local/<folder> entry switches it (no path needed)'
    Remove-Item -LiteralPath (Join-Path $pm 'plain-PP') -Recurse -Force
    # (j) review CHANGES 1: the seeds are compared with the size tables once the pack is in (its make switches it in after the
    # build began: FAKE_BUILD_TABLE puts its table in during the build) -> built again in this same start, before play
    Set-P1Profile '{"id": "local/randomizer-OR", "path": "mods/randomizer-OR", "on": true}, {"id": "local/coop-puppet", "path": "mods/coop-puppet", "on": true}' -Folder
    Remove-Item -LiteralPath (Join-Path $pm 'randomizer-ZZ') -Recurse -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath (Join-Path $pm 'oot-remake-randomizer\randomizer-ZZ.ootrr') -Force -ErrorAction SilentlyContinue
    Write-File (Join-Path $pm 'randomizer-OR\coop-seed.txt') 'x'; Write-File (Join-Path $pm 'randomizer-OR\coop-rando.txt') 'default'
    Write-File (Join-Path $pm 'oot-remake-randomizer\randomizer-OR.ootrr') '{}'
    (Get-Item -LiteralPath (Join-Path $pm 'randomizer-OR\coop-seed.txt')).LastWriteTimeUtc = [DateTime]::UtcNow.AddDays(-1)
    Check (@(Get-KitStaleRandoSeeds 'unused' $pm).Count -eq 0) 'p3 seed order: the seed is not stale before the build (no other size table yet)'
    $env:FAKE_BUILD_TABLE = Join-Path $pm 'coop-puppet\romfs\System\Resource\ResourceSizeTable.Product.rsizetable.zs'
    $r = Invoke-P1Start
    $env:FAKE_BUILD_TABLE = ''
    Check ($r.Code -eq '0' -and (($r.Calls -join ',') -eq 'build,play') -and $r.Text -match 'randomizer: seed randomizer-OR built again for the new puppet pack' -and
           (Test-Path -LiteralPath (Join-Path $pm 'randomizer-OR\coop-seed-tables.txt')) -and @(Get-KitStaleRandoSeeds 'unused' $pm).Count -eq 0) "p3 seed order: a pack table that came in during the build -> the seed built again this start, not stale after [$($r.Calls -join ',')] [$(($r.Text -split "`n" | Where-Object { $_ -match 'randomizer-OR' }) -join ' | ')]"
    Remove-Item -LiteralPath (Join-Path $kit 'hookshot\OOTRR.txt') -Force
} finally {
    $env:OOT_COOP_HS_CACHE = $had.V
    $env:SQUADALA_LOCALAPPDATA = $had.L; $env:SQUADALA_HOME = $had.H; $env:OOT_COOP_DESKTOP = $had.D; $env:LONGSHOT_CACHE = $had.C
    $env:FAKE_BUILD_EXIT = ''; $env:FAKE_BUILD_MAKES = ''; $env:FAKE_ENABLE_FAIL = ''; $env:FAKE_BUILD_TABLE = ''
    Start-Sleep -Milliseconds 300
    Remove-Item -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue
}
# --- I6: the puppet pack beside the build (puppet-pack.ps1, design-longshot4-install phase I6; design-fix-526) ---------
# (TEMP's long form: on a GitHub runner TEMP is 8.3 (C:\Users\RUNNER~1\...) while Get-ChildItem names folders long, so a
# folder the kit finds would not equal one joined here; GetFullPath expands the 8.3 parts of a folder that exists)
$packRoot = Join-Path ([System.IO.Path]::GetFullPath($env:TEMP)) "oot-i6-pack-$PID"
try {
    # The pack's line every 10 s says about how long is left.
    Check ((Get-SquadalaPackLine 65 0 0 22) -eq '  Puppet pack... 1:05 so far, about 21 min left') "i6 line: before any tool line, the estimate less the time so far [$(Get-SquadalaPackLine 65 0 0 22)]"
    Check ((Get-SquadalaPackLine 300 14 70 22) -match '5:00 so far, about 13 min left$') 'i6 line: the tool''s last "about 14 min left" less the minute since'
    Check ((Get-SquadalaPackLine 1500 0 0 22) -match 'longer than expected, still working$') 'i6 line: past the estimate it never says a negative time'
    Check ((Get-SquadalaPackEstimate $true $false) -eq 22 -and (Get-SquadalaPackEstimate $true $true) -eq 4 -and (Get-SquadalaPackEstimate $false $false) -eq 4) 'i6 estimate: 20+ min only for Character Select voices not yet kept'
    # Only whole lines are read while the tool writes; the rest at its end.
    New-Item -ItemType Directory -Force -Path $packRoot | Out-Null
    $lf = Join-Path $packRoot 'lines.txt'
    [System.IO.File]::WriteAllText($lf, ('one{0}{1}two{1}thr' -f [char]13, [char]10))
    $r1 = Read-SquadalaNewLines $lf 0
    $r2 = Read-SquadalaNewLines $lf $r1.Pos -All
    Check ((@($r1.Lines) -join '|') -eq 'one|two' -and (@($r2.Lines) -join '|') -eq 'thr') "i6 lines: whole lines while running, the last part at the end [$(@($r1.Lines) -join '|') / $(@($r2.Lines) -join '|')]"
    # The v4 profile's mods list switches the Character Select mod the pack looks at (kit-paths.ps1, as build.py).
    $prof = Join-Path $packRoot 'home\profile'
    $cs = Join-Path $prof 'mods\OoT CS'
    Write-File (Join-Path $cs 'characters.json') '{"format": 1, "mod": "OoT Character Select", "characters": []}'
    Write-File (Join-Path $prof 'profile.json') '{"v": 1, "name": "Squadala", "mods": [{"id": "local/OoT CS", "path": "mods/OoT CS", "on": false}]}'
    $man = Join-Path $prof 'mods\_coop-puppet.new\coop_puppet.json'
    Check ((Test-KitModListOff (Join-Path $prof 'mods') 'OoT CS') -and -not (Get-KitCharacterSelectSeen $man -Folder)) 'i6 v4 profile: Character Select switched off in profile.json -> not seen'
    Write-File (Join-Path $prof 'profile.json') '{"v": 1, "name": "Squadala", "mods": [{"id": "local/OoT CS", "path": "mods/OoT CS", "on": true}]}'
    Check (-not (Test-KitModListOff (Join-Path $prof 'mods') 'OoT CS') -and (Get-KitCharacterSelectSeen $man -Folder) -eq $cs) 'i6 v4 profile: switched on -> seen beside the pack''s make folder'
    Remove-Item -LiteralPath $cs -Recurse -Force

    # A make with a fake pack tool (needs a Python on this PC; the kit's own is Longshot's, puppet-pack.ps1 Get-SquadalaPackPython).
    $py = Get-Command python.exe -ErrorAction SilentlyContinue
    if ($py) { $ErrorActionPreference = 'Continue'; $one = "$(& $py.Source -c 'print(1)' 2>$null)"; $ErrorActionPreference = 'Stop'; if ($one.Trim() -ne '1') { $py = $null } }   # (not the Store's python.exe stub)
    if (-not $py) { Write-Host 'skip i6 make: no python.exe on this PC' } else {
        $script:SquadalaPackPython = $py.Source
        $pkit = Join-Path $packRoot 'kit'
        $sqh = Join-Path $packRoot 'home'
        # (the fake tool: one line, then FAKE_PACK_SLEEP s of silence; it keeps a partial count in the voice cache and
        # carries on from it, as voices.py with voice_cache.Partial does; writes the pack only at the end)
        Write-File (Join-Path $pkit 'tools\puppet_pack\build.py') @'
import json, os, sys, time
a = sys.argv
mod = a[a.index("--mod-dir") + 1]; vc = a[a.index("--voice-cache") + 1]
part = os.path.join(vc, ".partial-test", "done.txt")
os.makedirs(os.path.dirname(part), exist_ok=True)
done = int(open(part).read()) if os.path.isfile(part) else 0
if done:
    print(f"voices: {done} of 3 kept from the start that was stopped")
print(f"voices: {done} of 3 done (0 min, about 9 min left)")
open(part, "w").write(str(done + 1))
time.sleep(int(os.environ.get("FAKE_PACK_SLEEP", "0")))
os.makedirs(mod, exist_ok=True)
json.dump({"made": done + 1}, open(os.path.join(mod, "coop_puppet.json"), "w"))
sys.exit(int(os.environ.get("FAKE_PACK_EXIT", "0")))
'@
        $game = Join-Path $packRoot 'game.nup'
        Write-File $game 'nup'
        $pp = Get-SquadalaPackPaths $sqh $prof
        Write-File (Join-Path $pp.Mod 'coop_puppet.json') '{"old": 1}'
        # 1. Two makers, one Squadala home (CHANGES 1: another kit's start, make-puppet-pack): the first window's make runs
        # in its own PowerShell (the pack lock is a mutex: one per window, as in play); the second maker says so and goes on
        # without it, never stopping the first. Then the first window is closed mid-way: the old pack stays in play; the
        # next start gets the lock (abandoned), stops the leftover Python and carries on (not restarts).
        $env:FAKE_PACK_SLEEP = '60'
        $first = Join-Path $packRoot 'first-window.ps1'
        Write-File $first @'
param([string]$Scripts, [string]$Kit, [string]$Sq, [string]$Prof, [string]$Game, [string]$Py)
$ErrorActionPreference = 'Stop'
foreach ($f in 'coop-ini.ps1', 'kit-paths.ps1', 'longshot-find.ps1', 'longshot-install.ps1') { . (Join-Path $Scripts $f) }
$script:SquadalaPackPython = $Py
$m = Start-SquadalaPackMake $Kit $Sq $Prof $Game -Force
[void](Wait-SquadalaPackMake $m)
'@
        $win = Start-Process powershell.exe -ArgumentList (Join-SquadalaArgs @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $first, $scripts, $pkit, $sqh, $prof, $game, $py.Source)) -WindowStyle Hidden -PassThru
        $until = [DateTime]::UtcNow.AddSeconds(30)
        while (-not (Test-Path -LiteralPath $pp.Note) -and [DateTime]::UtcNow -lt $until) { Start-Sleep -Milliseconds 200 }
        Start-Sleep -Seconds 2
        $firstPy = 0; [void][int]::TryParse("$(Get-Content -LiteralPath $pp.Note -TotalCount 1 -ErrorAction SilentlyContinue)".Trim(), [ref]$firstPy)
        $out = @(& { $script:i6m2 = Start-SquadalaPackMake $pkit $sqh $prof $game -Force } 6>&1 | ForEach-Object { "$_" })
        Check ($firstPy -gt 0 -and $null -eq $script:i6m2 -and ($out -match 'being made in another window') -and -not ($out -match 'stopped last time')) "i6 lock: a second maker on the same Squadala home says the other window and goes on [$($out -join ' / ')]"
        Check ([bool](Get-Process -Id $firstPy -ErrorAction SilentlyContinue) -and (Read-Text $pp.Note) -match "^$firstPy") 'i6 lock: the first window''s make still runs (its Python not stopped), its note untouched'
        $win.Kill(); [void]$win.WaitForExit(5000)
        Check ((Read-Text (Join-Path $pp.Mod 'coop_puppet.json')) -eq '{"old": 1}' -and (Test-Path -LiteralPath $pp.Note)) 'i6 stop: the window closed mid-way -> the pack from before still in place, the make''s note left'
        $env:FAKE_PACK_SLEEP = '12'
        $out = @(& { $mm = Start-SquadalaPackMake $pkit $sqh $prof $game -Force; $script:i6ok = Wait-SquadalaPackMake $mm } 6>&1 | ForEach-Object { "$_" })
        Check (($out -match 'stopped last time') -and ($out -match 'voices: 1 of 3 kept from the start that was stopped')) "i6 resume: the next start says the stop and carries on from the kept voices [$($out -join ' / ')]"
        Check ([bool]($out -match '^  Puppet pack\.\.\. 0:1\d so far, about \d+ min left$')) 'i6 progress: 10 s without a tool line -> the pack''s line with the time left'
        Check ($script:i6ok -and (Read-Text (Join-Path $pp.Mod 'coop_puppet.json')) -eq '{"made": 2}' -and -not (Test-Path -LiteralPath $pp.New) -and -not (Test-Path -LiteralPath $pp.Note)) 'i6 done: the new pack in place, the make folder and note gone'
        # 2. A failed make: the pack before stays, the half one goes.
        $env:FAKE_PACK_SLEEP = '0'; $env:FAKE_PACK_EXIT = '3'
        $out = @(& { $mm = Start-SquadalaPackMake $pkit $sqh $prof $game -Force; $script:i6ok = Wait-SquadalaPackMake $mm } 6>&1 | ForEach-Object { "$_" })
        Check (-not $script:i6ok -and (Read-Text (Join-Path $pp.Mod 'coop_puppet.json')) -eq '{"made": 2}' -and -not (Test-Path -LiteralPath $pp.New) -and ($out -match 'could not be made \(code 3')) "i6 failed make: the pack before stays, the half one gone [$($out -join ' / ')]"
        # 3. Made while a game runs (another window's, it holds the pack's files): the new pack waits whole, the next start
        # puts it in.
        $env:FAKE_PACK_EXIT = '0'
        $realGame = ${function:Test-SquadalaGameRunning}
        function Test-SquadalaGameRunning { return $true }
        $out = @(& { $mm = Start-SquadalaPackMake $pkit $sqh $prof $game -Force; $script:i6ok = Wait-SquadalaPackMake $mm } 6>&1 | ForEach-Object { "$_" })
        ${function:Test-SquadalaGameRunning} = $realGame
        Check ($script:i6ok -and (Read-Text (Join-Path $pp.Mod 'coop_puppet.json')) -eq '{"made": 2}' -and (Read-Text (Join-Path $pp.New 'coop_puppet.json')) -eq '{"made": 4}' -and (Read-Text $pp.Note) -match '^ready') "i6 game running: the pack in place untouched, the new one waits whole [$($out -join ' / ')]"
        # Round 2 (re-review 0da3a2dfe CHANGES 1): nothing touches the pack in place while a Squadala game runs, and a ready
        # pack is never discarded. (a) The next start while that game still runs: the ready pack waits, no make over it.
        function Test-SquadalaGameRunning { return $true }
        $out = @(& { $script:i6m3 = Start-SquadalaPackMake $pkit $sqh $prof $game } 6>&1 | ForEach-Object { "$_" })
        ${function:Test-SquadalaGameRunning} = $realGame
        Check ($null -eq $script:i6m3 -and ($out -match 'waits; it goes in at the next start') -and (Read-Text (Join-Path $pp.Mod 'coop_puppet.json')) -eq '{"made": 2}' -and (Read-Text (Join-Path $pp.New 'coop_puppet.json')) -eq '{"made": 4}' -and (Read-Text $pp.Note) -match '^ready') "i6 round 2: a start while a game runs -> pack in place and the ready one untouched, note kept, no make [$($out -join ' / ')]"
        # (b) No game, but a file in the pack in place held open: the swap fails whole (renames only), nothing half-deleted,
        # the ready pack kept for the next start.
        $hold = [System.IO.File]::Open((Join-Path $pp.Mod 'coop_puppet.json'), 'Open', 'Read', 'Read')
        try { $line = Stop-SquadalaPackLeftover $pp $pkit } finally { $hold.Dispose() }
        Check ($line -match 'could not be put in place yet' -and (Read-Text (Join-Path $pp.Mod 'coop_puppet.json')) -eq '{"made": 2}' -and (Read-Text (Join-Path $pp.New 'coop_puppet.json')) -eq '{"made": 4}' -and (Read-Text $pp.Note) -match '^ready' -and -not (Test-Path -LiteralPath (Join-Path $prof 'mods\_coop-puppet.old'))) "i6 round 2: a held file -> the pack in place whole, the ready one kept [$line]"
        $line = Stop-SquadalaPackLeftover $pp $pkit
        Check ($line -match 'in place now' -and -not (Test-Path -LiteralPath (Join-Path $prof 'mods\_coop-puppet.old')) -and (Read-Text (Join-Path $pp.Mod 'coop_puppet.json')) -eq '{"made": 4}' -and -not (Test-Path -LiteralPath $pp.New) -and -not (Test-Path -LiteralPath $pp.Note)) "i6 game running: the next start puts the waiting pack in [$line]"
        # (c) A game running and a pack kept for these characters: no restore (it moves the pack in place), no make for it.
        $realKept = ${function:Get-KitPuppetPackKept}; $realRestore = ${function:Restore-KitPuppetPack}
        $script:i6restored = $false
        function Get-KitPuppetPackKept { return 'kept-for-these' }
        function Restore-KitPuppetPack { $script:i6restored = $true; return 'x' }
        function Test-SquadalaGameRunning { return $true }
        Write-File (Join-Path $pp.Mod 'coop_puppet.json') '{"old": 2}'   # (stale: Test-KitPuppetPackStale)
        try { $out = @(& { $script:i6m4 = Start-SquadalaPackMake $pkit $sqh $prof $game } 6>&1 | ForEach-Object { "$_" }) }
        finally { ${function:Test-SquadalaGameRunning} = $realGame; ${function:Get-KitPuppetPackKept} = $realKept; ${function:Restore-KitPuppetPack} = $realRestore }
        Check ($null -eq $script:i6m4 -and -not $script:i6restored -and ($out -match 'goes back in at the next start') -and (Read-Text (Join-Path $pp.Mod 'coop_puppet.json')) -eq '{"old": 2}' -and -not (Test-Path -LiteralPath $pp.New) -and -not (Test-Path -LiteralPath $pp.Note)) "i6 round 2: a game running -> no restore of the kept pack, no make [$($out -join ' / ')]"
        # (d) A make that ends with no game but a held file in the pack in place: the new pack is kept "ready", not lost.
        $hold = [System.IO.File]::Open((Join-Path $pp.Mod 'coop_puppet.json'), 'Open', 'Read', 'Read')
        try { $out = @(& { $mm = Start-SquadalaPackMake $pkit $sqh $prof $game -Force; $script:i6ok = Wait-SquadalaPackMake $mm } 6>&1 | ForEach-Object { "$_" }) } finally { $hold.Dispose() }
        Check (-not $script:i6ok -and ($out -match 'could not be put in place yet.*pack from before') -and (Read-Text (Join-Path $pp.Mod 'coop_puppet.json')) -eq '{"old": 2}' -and (Test-Path -LiteralPath (Join-Path $pp.New 'coop_puppet.json')) -and (Read-Text $pp.Note) -match '^ready') "i6 round 2: made, held file -> kept ready for the next start [$($out -join ' / ')]"
        $line = Stop-SquadalaPackLeftover $pp $pkit
        Check ($line -match 'in place now' -and (Read-Text (Join-Path $pp.Mod 'coop_puppet.json')) -match '^\{"made"' -and -not (Test-Path -LiteralPath $pp.New)) "i6 round 2: the next start puts it in [$line]"
        # 4. The lock is let go at every end: a maker in another window gets it now.
        $l2 = Start-Process powershell.exe -ArgumentList (Join-SquadalaArgs @('-NoProfile', '-Command', ". '$($scripts.Replace("'", "''"))\kit-paths.ps1'; . '$($scripts.Replace("'", "''"))\puppet-pack.ps1'; if (Enter-SquadalaPackLock '$($sqh.Replace("'", "''"))') { exit 0 } else { exit 5 }")) -WindowStyle Hidden -PassThru -Wait
        Check ($l2.ExitCode -eq 0) "i6 lock: let go after the make, another window gets it (exit $($l2.ExitCode))"
        $script:SquadalaPackPython = ''
    }

    # CHANGES 2: the pack's Python downloaded into a python\ that is there without python.exe (a half delete, an
    # antivirus quarantine) replaces that folder, not lands inside it; a failed unpack leaves no python.new.
    $dkit = Join-Path $packRoot 'dkit'
    $dsq = Join-Path $packRoot 'dhome'
    Write-File (Join-Path $dkit 'hookshot\TOOLS.txt') "release=tools-test`nlock_sha256=$('a' * 64)`n"
    Write-File (Join-Path $dkit 'hookshot\PIN') "repo=https://example.invalid/longshot`n"
    $zsrc = Join-Path $packRoot 'zsrc'
    Write-File (Join-Path $zsrc 'python.exe') 'fake python'
    $goodZip = Join-Path $packRoot 'good.zip'
    Compress-Archive -Path (Join-Path $zsrc 'python.exe') -DestinationPath $goodZip -Force
    $badZip = Join-Path $packRoot 'bad.zip'
    Write-File $badZip 'not a zip'
    $script:i6zip = $goodZip
    $realDl = ${function:Get-KitDownload}
    function Get-KitDownload($Urls, [string]$Out, [string]$Sha, $Mirrors) {
        if ($Out -like '*.lock') { Write-File $Out "tool python 3.12 windows-x64 $('b' * 64) x x - https://example.invalid/python.zip`n" }
        else { Copy-Item -LiteralPath $script:i6zip -Destination $Out -Force }
        return ''
    }
    try {
        $script:SquadalaPackPython = ''
        Write-File (Join-Path $dsq 'python\Lib\left.txt') 'left from a half delete'
        $got = Get-SquadalaPackPython $dkit $dsq 6>$null
        Check ($got -eq (Join-Path $dsq 'python\python.exe') -and (Test-Path -LiteralPath $got) -and -not (Test-Path -LiteralPath (Join-Path $dsq 'python\python.new')) -and -not (Test-Path -LiteralPath (Join-Path $dsq 'python.new')) -and -not (Test-Path -LiteralPath (Join-Path $dsq 'python.old')) -and -not (Test-Path -LiteralPath (Join-Path $dsq 'python\Lib\left.txt'))) "i6 python: a python\ without python.exe is replaced, not entered [$got]"
        Remove-Item -LiteralPath (Join-Path $dsq 'python\python.exe') -Force
        $script:i6zip = $badZip
        $ErrorActionPreference = 'Continue'
        $got = Get-SquadalaPackPython $dkit $dsq 6>$null 2>$null
        $ErrorActionPreference = 'Stop'
        Check ($got -eq '' -and -not (Test-Path -LiteralPath (Join-Path $dsq 'python.new')) -and (Test-Path -LiteralPath (Join-Path $dsq 'python'))) "i6 python: a failed unpack leaves no python.new and the folder there as it was [$got]"
    } finally { ${function:Get-KitDownload} = $realDl }

    # Move-KitFolder never moves into a folder that is there (Move-Item would nest it; the copy fallback's clean-up
    # would remove it).
    $mf = Join-Path $packRoot 'mf'
    Write-File (Join-Path $mf 'from\a.txt') 'from'
    Write-File (Join-Path $mf 'to\b.txt') 'to'
    Check (-not (Move-KitFolder (Join-Path $mf 'from') (Join-Path $mf 'to')) -and -not (Test-Path -LiteralPath (Join-Path $mf 'to\from')) -and (Read-Text (Join-Path $mf 'to\b.txt')) -eq 'to' -and (Test-Path -LiteralPath (Join-Path $mf 'from\a.txt'))) 'i6 Move-KitFolder: a folder there already -> $false, both untouched'
} finally {
    $env:FAKE_PACK_SLEEP = ''; $env:FAKE_PACK_EXIT = ''
    Remove-Item -LiteralPath $packRoot -Recurse -Force -ErrorAction SilentlyContinue
}
if ($failed) { Write-Host "$failed failed"; exit 1 }
Write-Host 'all passed'

