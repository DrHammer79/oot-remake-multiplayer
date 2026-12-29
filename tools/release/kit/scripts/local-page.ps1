# The launcher's Local co-op page (Squadala.exe, launcher\Squadala.cs class LocalDesk): the setup window's rules without its
# window. Squadala.exe runs this hidden while that page is open and writes one JSON line per question to its input; the answer
# is one JSON line (ASCII, the rest as \uXXXX). Its input closed (the page left, the launcher gone): it ends and lets go of the
# controllers. Every rule is local-coop.ps1's and local-pads.ps1's own (the plan, the Problems, the saved keys); none is here.
#   {"do":"read"}                                  the saved setup, and how it stands now
#   {"do":"plan","choice":{...},"wide":W,"high":H} how that choice stands now (nothing is written); the picture in W x H
#   {"do":"save","choice":{...}}                   written to coop-options.ini as the setup window's Start does; error: why not
# Dot-sourced without -Kit (tests): the functions only.
param([string]$Kit = '')

# $Values as text, exactly $Count of them ('' where there is none).
function Get-KitLocalPageList($Values, [int]$Count) {
    $v = @($Values)
    return @(for ($i = 0; $i -lt $Count; $i++) { if ($v.Count -gt $i) { "$($v[$i])" } else { '' } })
}

# The page's choice (JSON) as Save-KitLocalSetup and Get-KitLocalSetupPlan take it: the setup window's own shape, only the
# players who play. Looks: none (each player keeps their name and tunic).
function ConvertFrom-KitLocalPageChoice([string]$Kit, $Json) {
    $n = [Math]::Min(4, [Math]::Max(2, [int]$Json.players))
    $v4 = Test-KitLocalV4 $Kit
    return @{ Players = $n; V4 = $v4; Split = ([bool]$Json.split -and -not $v4); Layout = "$($Json.layout)"; Share = "$($Json.share)"; Fit = "$($Json.fit)"; Looks = @()
        Monitors = @(Get-KitLocalPageList $Json.monitors $n); MonitorIds = @(Get-KitLocalPageList $Json.monitorIds $n)
        Full = @(Get-KitLocalPageList $Json.full $n); Pads = @(Get-KitLocalPageList $Json.pads $n) }
}

# One question's answer (a hashtable for ConvertTo-Json). $Monitors: tests, instead of Windows' list.
function Get-KitLocalPageAnswer([string]$Kit, $Ask, [object[]]$Monitors = $null) {
    $do = "$($Ask.do)"
    if ($do -eq 'save') { return @{ do = $do; error = "$(Save-KitLocalSetup $Kit (ConvertFrom-KitLocalPageChoice $Kit $Ask.choice))" } }
    if ($do -notin @('read', 'plan')) { return @{ do = $do; error = 'not a question of this page' } }
    if (-not $Monitors) { $Monitors = Get-KitLocalMonitors }
    $Monitors = @($Monitors)
    $c = if ($do -eq 'read') { Get-KitLocalSetupStart $Kit } else { ConvertFrom-KitLocalPageChoice $Kit $Ask.choice }
    $pads = Get-KitLocalPads $Kit
    $plan = (Get-KitLocalSetupPlan $Monitors $c -V4:$c.V4).Plan
    $wide = [Math]::Max(60, [int]$Ask.wide); $high = [Math]::Max(40, [int]$Ask.high)
    $pv = Get-KitLocalPreviewBoxes $Monitors $plan $wide $high 4
    $mon = @(Get-KitLocalPageList $c.Monitors 4); $ids = @(Get-KitLocalPageList $c.MonitorIds 4); $want = @(Get-KitLocalPageList $c.Pads 4)
    $rows = @(for ($p = 1; $p -le 4; $p++) {
        $m = if ($mon[$p - 1]) { Find-KitLocalMonitor $Monitors $mon[$p - 1] $ids[$p - 1] } else { $null }
        $it = Get-KitLocalPadItems $p $pads $want[$p - 1]
        @{ monitorAt = $(if ($m) { [int]$m.Index } else { 0 }); padTexts = @($it.Items); padValues = @($it.Values); padAt = [int]$it.Index }
    })
    return @{ do = $do; error = ''
        choice = @{ players = [int]$c.Players; split = [bool]$c.Split; layout = "$($c.Layout)"; share = "$($c.Share)"; fit = "$($c.Fit)"
            monitors = $mon; monitorIds = $ids; full = @(Get-KitLocalPageList $c.Full 4); pads = $want }
        layoutKeys = @($script:KitLocalLayoutWords.Keys); layoutTexts = @($script:KitLocalLayoutWords.Values)
        monitorNames = @($Monitors | ForEach-Object { if ($_.Name) { "$($_.Name)" } else { "$($_.Index)" } })
        monitorIds = @($Monitors | ForEach-Object { "$($_.Id)" })
        monitorTexts = @($Monitors | ForEach-Object { "Monitor $($_.Index) ($($_.Rect[2] - $_.Rect[0])x$($_.Rect[3] - $_.Rect[1]))" })
        rows = $rows
        listed = ($null -ne $pads)
        held = @(if ($null -ne $pads) { @($pads) | Where-Object { $_.A } | ForEach-Object { "$($_.Key)".ToLowerInvariant() } })
        problems = @(@($plan.Problems) + @(Get-KitLocalPadProblems ([int]$c.Players) @($want) $pads) | Where-Object { $_ } | ForEach-Object { "$_" -replace ' \S+ \(local_monitors\) is not', ' is not' })   # (the page's row shows which)
        notes = @(@($plan.Notes) | Where-Object { $_ })
        screens = @($pv.Monitors | ForEach-Object { @{ box = @($_.Box) } })
        places = @($pv.Players | ForEach-Object { @{ player = [int]$_.Player; box = @($_.Box); free = [bool]$_.Free; full = [bool]$_.Full } }) }
}

function ConvertTo-KitLocalPageLine($Answer) {
    return [regex]::Replace((ConvertTo-Json $Answer -Depth 6 -Compress), '[^\x20-\x7e]', { param($m) '\u{0:x4}' -f [int][char]$m.Value })
}

if ($Kit) {
    $ErrorActionPreference = 'Stop'
    try {
        . (Join-Path $PSScriptRoot 'kit-paths.ps1')
        . (Join-Path $PSScriptRoot 'local-coop.ps1')
        . (Join-Path $PSScriptRoot 'local-setup.ps1')   # (Get-KitLocalPreviewBoxes, the picture; its window is never opened here)
        while ($null -ne ($line = [Console]::In.ReadLine())) {
            $at = $line.IndexOf('{')   # (a byte order mark before the first line)
            if ($at -lt 0) { continue }
            $do = ''
            try {
                $ask = $line.Substring($at) | ConvertFrom-Json
                $do = "$($ask.do)"
                $out = Get-KitLocalPageAnswer $Kit $ask
            } catch { $out = @{ do = $do; error = "$($_.Exception.Message)" } }
            [Console]::Out.WriteLine((ConvertTo-KitLocalPageLine $out))
            [Console]::Out.Flush()
        }
    } catch {
        [Console]::Out.WriteLine((ConvertTo-KitLocalPageLine @{ do = ''; error = "$($_.Exception.Message)" }))
        exit 1
    } finally { if (Get-Command Close-KitLocalPadSdl -ErrorAction SilentlyContinue) { Close-KitLocalPadSdl } }
}
