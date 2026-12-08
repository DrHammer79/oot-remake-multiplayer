# Upscalers (NVIDIA DLSS, AMD FSR 4, Intel XeSS) on a Longshot 4 kit (design-v4-dlss, phase P1; reports/design-v4-dlss.md).
# Dot-sourced (hookshot-build.ps1's v4 branch for "NVIDIA DLSS.bat", "AMD FSR 4.bat", "Intel XeSS.bat"; tests): functions only.
# Needs kit-paths.ps1, longshot-find.ps1 and longshot-install.ps1 dot-sourced first.
#
# The ONE mechanism (design section 2): Squadala's upscaler choice lives in player 1's Squadala profile.json (upscalers +
# licenses) and is written ONLY by Longshot 4's builder, through the launcher's own arguments
# "--upscaler <the whole list> --accept-licenses <vendor>", after the player typed yes to that vendor's license. Later builds
# pass no upscaler arguments, so the profile's choice is kept. Players 2-4 of local co-op copy player 1's profile.json at
# every local start (local-coop.ps1 Initialize-KitV4LocalProfile): they are followers, never written here.
# No SDK in the kit: the builder downloads the vendor's files itself (its cache's runtimes\), SHA-256 checked.

# The builder's own words and places at PIN-v4 (hookshot/PIN-v4 commit below, Longshot v4.1.0; runtimes.rs's consts and lines as v4.0.0's):
#   Repo/Pin/LicensePath: builder/crates/build-driver/src/runtimes.rs:46-50 (DLSS_REPO, FSR_REPO, XESS_REPO) and
#   :101-109 Vendor::license_url; What: :112-125 Vendor::notice; Placed: :280-315 (DLSS in the game's ngx\, dlss_dest;
#   AMD's and Intel's DLLs beside the game). kit_v4_upscalers_test.ps1 checks the pin against hookshot/PIN-v4 (and the
#   consts against runtimes.rs when a Longshot source is given), so a PIN-v4 refresh cannot leave stale words here.
$script:SquadalaUpscalersPin = '73526462ec8e38f7a9a5abdb7300331e9cf8d5dc'
$script:SquadalaUpscalers = [ordered]@{
    dlss = [pscustomobject]@{
        Name = 'dlss'; Label = 'NVIDIA DLSS'; Vendor = 'nvidia'; Company = 'NVIDIA'; Bat = 'NVIDIA DLSS.bat'; Off = '-NoDlss'
        Repo = 'NVIDIA/DLSS'; Pin = '9981c6350dc58c0ce21f024fd65e31e851c31689'; LicensePath = 'LICENSE.txt'
        What = 'NVIDIA DLSS needs NVIDIA''s DLSS SDK (v310.9.16), under the NVIDIA RTX SDKs license'
        Placed = 'ngx\nvngx_dlss.dll'; Card = 'NVIDIA RTX graphics cards'
    }
    fsr4 = [pscustomobject]@{
        Name = 'fsr4'; Label = 'AMD FSR 4'; Vendor = 'amd'; Company = 'AMD'; Bat = 'AMD FSR 4.bat'; Off = '-NoFsr4'
        Repo = 'GPUOpen-LibrariesAndSDKs/FidelityFX-SDK'; Pin = '7539ae8b6568ad29ed78a753404351daf3b5cca7'; LicensePath = 'Kits/FidelityFX/docs/license.md'
        What = 'AMD FSR 4 needs AMD''s FSR runtime for Vulkan (FSR SDK v2.4.0), under AMD''s FSR SDK license'
        Placed = 'amd_fidelityfx_upscaler_vk.dll'; Card = 'AMD Radeon graphics cards, RX 6000 and newer'
    }
    xess = [pscustomobject]@{
        Name = 'xess'; Label = 'Intel XeSS'; Vendor = 'intel'; Company = 'Intel'; Bat = 'Intel XeSS.bat'; Off = '-NoXess'
        Repo = 'intel/xess'; Pin = 'de0fb9c1c510661c571164e1418ceca8101dab69'; LicensePath = 'LICENSE.txt'
        What = 'Intel XeSS needs Intel''s XeSS library (2.0.2.68), under the Intel Simplified Software License'
        Placed = 'libxess.dll'; Card = 'most graphics cards'
    }
}

# The license page at the pinned commit (runtimes.rs Vendor::license_url).
function Get-SquadalaLicenseUrl($U) { return "https://github.com/$($U.Repo)/blob/$($U.Pin)/$($U.LicensePath)" }

# What the player accepts, in the builder's words (runtimes.rs Vendor::notice: the text its license_not_accepted refusal says).
function Get-SquadalaLicenseNotice($U) {
    return "$($U.What): $(Get-SquadalaLicenseUrl $U). The files are the vendor's, not Longshot's; they stay on this PC, in the builder's cache and the game folder. Never share a game folder built with them."
}

# profile.json's upscalers (names as the builder writes them: dlss, fsr4, xess). Read only.
function Get-SquadalaUpscalers([string]$ProfileDir) {
    $pj = Read-LongshotJson (Join-Path $ProfileDir 'profile.json')
    if (-not $pj -or -not $pj.upscalers) { return @() }
    return @($pj.upscalers | ForEach-Object { ([string]$_).ToLowerInvariant() } | Where-Object { $_ } | Select-Object -Unique)
}

# True when profile.json holds the vendor's license for this builder's pin (play.rs Profile.licenses: {"nvidia": "<pin>"}).
function Test-SquadalaLicenseHeld([string]$ProfileDir, [string]$Name) {
    $u = $script:SquadalaUpscalers[$Name]
    $pj = Read-LongshotJson (Join-Path $ProfileDir 'profile.json')
    if (-not $u -or -not $pj -or -not $pj.licenses) { return $false }
    $p = $pj.licenses.PSObject.Properties[$u.Vendor]
    return [bool]($p -and [string]$p.Value -eq $u.Pin)
}

# The builder arguments that make the profile's list (profile minus $Remove, plus $Add) and accept each added vendor's
# license not held at its pin. --upscaler REPLACES the profile's list (play.rs:326-327), so the whole list is passed;
# licenses are ADDED (play.rs:277-286). Empty when nothing changes.
function Get-SquadalaUpscalerArgs([string]$ProfileDir, [string[]]$Add = @(), [string[]]$Remove = @()) {
    $cur = @(Get-SquadalaUpscalers $ProfileDir)
    $new = @($cur | Where-Object { $Remove -notcontains $_ })
    foreach ($a in $Add) { if ($new -notcontains $a) { $new += $a } }
    $licenses = @($Add | Where-Object { -not (Test-SquadalaLicenseHeld $ProfileDir $_) } | ForEach-Object { $script:SquadalaUpscalers[$_].Vendor })
    $same = ($new.Count -eq $cur.Count) -and -not @($new | Where-Object { $cur -notcontains $_ })
    if ($same -and -not $licenses) { return @() }
    $out = @('--upscaler', $(if ($new) { $new -join ',' } else { 'none' }))
    foreach ($v in $licenses) { $out += @('--accept-licenses', $v) }
    return $out
}

# The license question, once per run (design 4.2): the builder's notice, then "Type yes". A start nobody can type into
# never asks and never accepts. Tests: $script:SquadalaLicenseAnswer, a scriptblock returning the typed line.
$script:SquadalaLicenseAnswer = $null
function Read-SquadalaLicenseYes([string]$Name) {
    $u = $script:SquadalaUpscalers[$Name]
    Write-Host ''
    Write-Host "$($u.Label) ($($u.Card)): Squadala's builder downloads $($u.Company)'s files, under $($u.Company)'s own license:" -ForegroundColor Yellow
    Write-Host "  $(Get-SquadalaLicenseNotice $u)"
    $line = ''
    if ($script:SquadalaLicenseAnswer) { $line = [string](& $script:SquadalaLicenseAnswer $Name) }
    else {
        $can = [Environment]::UserInteractive
        try { if ([Console]::IsInputRedirected) { $can = $false } } catch { }
        if (-not $can) { Write-Host '  (no one can type an answer here: not accepted)'; return $false }
        if (Get-Command Clear-KitKeysAhead -ErrorAction SilentlyContinue) { [void](Clear-KitKeysAhead) }
        $line = [string](Read-Host "  Type yes to accept $($u.Company)'s license and build with $($u.Label) (Enter = no)")
    }
    return ($line.Trim() -match '^(?i)(y|yes|j|ja)$')
}

# True when the game folder of $Layout holds the vendor's file the builder places (runtimes.rs place lists).
function Test-SquadalaUpscalerBuilt($Layout, [string]$Name) {
    $u = $script:SquadalaUpscalers[$Name]
    if (-not $u -or -not $Layout -or -not $Layout.GameDir) { return $false }
    return (Test-Path -LiteralPath (Join-Path $Layout.GameDir $u.Placed) -PathType Leaf)
}

# The newest build log in the cache (as Get-SquadalaShaderLines picks it). $null when none.
function Get-SquadalaNewestBuildLog([string]$Cache) {
    $work = Join-Path $Cache 'work'
    if (-not $Cache -or -not (Test-Path -LiteralPath $work)) { return $null }
    return (Get-ChildItem -LiteralPath $work -Filter 'build.log' -File -Recurse -Depth 1 -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1)
}

# The kit's lines for what the newest build.log says about the upscalers $Names (one place for these words: the .bat path
# now, the start path in phase P2). The text form of build.log has no error codes (build-core report.rs renders an
# Error as "error: <text>"), so the builder's own sentences are matched:
#   download_failed (runtimes.rs:531-542): "<url of the vendor's repo> could not be downloaded"
#   license_not_accepted (runtimes.rs:447-457): "... Accept the license to build with it (--accept-licenses <vendor>)"
#   upscaler_dropped (build.rs:503-514): "<name> is left out of this update"
function Get-SquadalaUpscalerFailLine([string]$Cache, [string[]]$Names) {
    $log = Get-SquadalaNewestBuildLog $Cache
    if (-not $log) { return '' }
    $text = @(Get-Content -LiteralPath $log.FullName -ErrorAction SilentlyContinue)
    $out = @()
    foreach ($n in $Names) {
        $u = $script:SquadalaUpscalers[$n]
        if (-not $u) { continue }
        $repo = "/$($u.Repo)/"
        if ($text | Where-Object { $_.Contains('could not be downloaded') -and $_.Contains($repo) }) {
            $out += "$($u.Label) needs the internet once to download $($u.Company)'s files. Try again online, or run ""$($u.Bat)"" $($u.Off) to build without it."
        } elseif ($text | Where-Object { $_.Contains('Accept the license') -and $_.Contains("--accept-licenses $($u.Vendor))") }) {
            $out += "$($u.Label): its license is not accepted for this version. Run ""$($u.Bat)"" to accept it, or ""$($u.Bat)"" $($u.Off)."
        } elseif ($text | Where-Object { $_.Contains("$n is left out of this update") }) {
            $out += "$($u.Label) was left out: $($u.Company)'s files changed. ""$($u.Bat)"" adds it back (asks for the license again)."
        }
    }
    return ($out -join [Environment]::NewLine)
}

# The .bat's v4 action (design section 3): $Name on (asks the license, one build) or -Off (one build without it), on player 1's
# profile only. Returns the exit code for the .bat.
function Set-SquadalaUpscaler([string]$Kit, [string]$Name, [switch]$Off) {
    $u = $script:SquadalaUpscalers[$Name]
    $inst = Get-KitV4Install
    $prof = if ($inst) { Get-KitV4ProfileDir $inst 1 } else { '' }
    if (-not $inst -or -not (Test-Path -LiteralPath (Join-Path $prof 'profile.json'))) {
        Write-Host "Squadala is not set up on this PC yet: run ""Start Squadala.bat"" once first, then ""$($u.Bat)"" again." -ForegroundColor Yellow
        return 1
    }
    $layouts = @(Get-KitV4Layouts $inst)
    foreach ($l in $layouts) {
        if ($l -and @(Get-KitV4RunningGames $l.GameDir).Count) {
            Write-Host "Squadala's game is running: close it first, then run ""$($u.Bat)"" again." -ForegroundColor Yellow
            return 1
        }
    }
    $p1 = $layouts | Where-Object { $_ -and $_.Profile -eq $prof } | Select-Object -First 1
    $has = (Get-SquadalaUpscalers $prof) -contains $Name
    if ($Off) {
        if (-not $has) { Write-Host "$($u.Label) is not in Squadala's game: nothing to change."; return 0 }
        $a = @(Get-SquadalaUpscalerArgs $prof @() @($Name))
        Write-Host "$($u.Label): building the game again without it (a few minutes)."
    } else {
        if ($has -and (Test-SquadalaLicenseHeld $prof $Name) -and (Test-SquadalaUpscalerBuilt $p1 $Name)) {
            Write-Host "$($u.Label) is in the game already: Graphics, Upscaler: $($u.Label)."
            return 0
        }
        if (-not (Read-SquadalaLicenseYes $Name)) {
            Write-Host "$($u.Company)'s license not accepted: nothing changed (the game stays as it is, without $($u.Label))."
            return 1
        }
        $a = @(Get-SquadalaUpscalerArgs $prof @($Name) @())
        if (-not $a) { $a = @('--accept-licenses', $u.Vendor) }   # (in the list, license held, file missing: the build puts it back)
        Write-Host "$($u.Label): building the game again with it (about 3 minutes; $($u.Company)'s files are downloaded once)."
    }
    $code = Invoke-SquadalaBuilder $inst.Program (@('build', '--profile', $prof) + $a + @('--output', 'user')) $inst.Cache $u.Label
    if ($code -eq 123) { Write-Host 'Squadala is already running (or building in another window): close it, then run this again.' -ForegroundColor Yellow; return 1 }
    $why = Get-SquadalaUpscalerFailLine $inst.Cache @($Name)
    if ($code -ne 0) {
        Write-Host "The game build did not finish (code $code). Longshot's window said why; its log is build.log in $($inst.Cache)\work." -ForegroundColor Yellow
        if ($why) { Write-Host $why -ForegroundColor Yellow }
        return 1
    }
    $others = @($layouts | Where-Object { $_ -and $_.Profile -ne $prof }).Count
    $follow = if ($others) { ' Local co-op players 2-4 get the same game at their next start.' } else { '' }
    if ($Off) { Write-Host "$($u.Label) is out of the game.$follow"; return 0 }
    $now = Get-KitV4Layout $inst $prof -Fresh
    if (Test-SquadalaUpscalerBuilt $now $Name) {
        Write-Host "$($u.Label) is in the game: Graphics, Upscaler: $($u.Label).$follow" -ForegroundColor Green
        return 0
    }
    Write-Host "The game was built, but without $($u.Label) ($($u.Placed) is not in its folder)." -ForegroundColor Yellow
    if ($why) { Write-Host $why -ForegroundColor Yellow }
    return 1
}
