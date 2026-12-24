# The reports a player sends from the game's Report page (docs/problem-reports.md, "A report from the game"): the module writes
# one folder a report, <id>\ in kit-paths.ps1 Get-KitPlayerReportDirs (report.json, picture.png), and one marker line into
# the game's log. Here it becomes a masked zip (problem-report.txt + the picture), queued and sent as every problem
# report is (problem-send.ps1: the same gate, queue and upload), and result.txt in that folder tells the game's page how it
# went. Only a pressed Send makes such a folder, so it goes whatever the automatic reports' answer is; a dev or test kit
# (no release tag) keeps the zip in logs\problem-send\held instead.
#
# Functions only, no param block: problem-send.ps1 dot-sources it (-PlayerWatch, -SendPending, -AtStart), after log-mask.ps1,
# kit-paths.ps1 and problem-report.ps1. The Linux kit's twin is problem_report.py player_reports. The formats and their
# golden files: tests/fixtures/player-report. Tests: tools/release/tests/player_report_test.ps1.

$script:PlayerLogLines = 400
$script:PlayerLogCut = 300
$script:PlayerTextBytes = 96KB
$script:PlayerDayLimit = 10
# How far back from the marker lines are looked for, and the end of a log looked at first (characters / bytes).
$script:PlayerLogWindow = 8MB
# The marker line can reach the log's file a moment after report.json: so long the next look waits for it.
$script:PlayerMarkerWait = 9
$script:PlayerKinds = @('enemy', 'door', 'item', 'player', 'boss', 'menu', 'crash', 'other')

# The request folders of these games.
function Get-PlayerReportFolders([string[]]$GameDirs) {
    $seen = @{}
    foreach ($d in @($GameDirs | Where-Object { $_ })) {
        foreach ($at in @(Get-KitPlayerReportDirs $d)) {
            if ($seen.ContainsKey($at.ToLowerInvariant()) -or -not [System.IO.Directory]::Exists($at)) { continue }
            $seen[$at.ToLowerInvariant()] = $true
            foreach ($f in [System.IO.Directory]::GetDirectories($at)) { if ((Split-Path -Leaf $f) -cmatch '^[0-9a-f]{32}$') { $f } }
        }
    }
}

# Whether a start has something of the player's to send: a request with no result, or a queued zip of one.
function Test-PlayerReportWaiting([string]$Kit, [string[]]$GameDirs = $null) {
    if (@(Get-ChildItem -LiteralPath (Get-ProblemSendDir $Kit) -Filter '*.zip.player' -File -ErrorAction SilentlyContinue).Count) { return $true }
    if ($null -eq $GameDirs) { $GameDirs = @(Get-ProblemGameDirs $Kit) }
    foreach ($f in @(Get-PlayerReportFolders $GameDirs)) {
        if ((Test-Path -LiteralPath (Join-Path $f 'report.json')) -and -not (Test-Path -LiteralPath (Join-Path $f 'result.txt'))) { return $true }
    }
    $false
}

# The log of $Logs that holds report $Id's marker line: @{ File; Lines } with the lines before it (the last $PlayerLogWindow
# characters of them), or $null. Read shared, closed at once. The files games write now come first, and every file's end
# before any whole file: the marker is seconds old, except when the report is sent at a later start.
function Find-PlayerReportLog([string[]]$Logs, [string]$Id) {
    $mark = "coop: player report $Id "
    $all = @($Logs)
    [array]::Reverse($all)
    $now = '^((longshot|hookshot)_log\.txt|squadala-run\.log)$'
    $all = @($all | Where-Object { (Split-Path -Leaf $_) -match $now }) + @($all | Where-Object { (Split-Path -Leaf $_) -notmatch $now })
    foreach ($whole in $false, $true) {
        foreach ($log in $all) {
            try {
                $s = Open-ProblemLog $log
                try {
                    if ($whole) { if ($s.Length -le $script:PlayerLogWindow) { continue } }
                    elseif ($s.Length -gt $script:PlayerLogWindow) { $s.Position = $s.Length - $script:PlayerLogWindow }
                    $r = New-Object System.IO.StreamReader($s, (New-Object System.Text.UTF8Encoding $false), $true)
                    $buf = New-Object char[] $script:PlayerLogWindow
                    $have = ''
                    while (($n = $r.ReadBlock($buf, 0, $buf.Length)) -gt 0) {
                        $have += New-Object string($buf, 0, $n)
                        $i = $have.IndexOf($mark, [StringComparison]::Ordinal)
                        if ($i -ge 0) {
                            $before = $have.Substring(0, $i)
                            $before = $before.Substring(0, $before.LastIndexOf([char]10) + 1)
                            if ($before.Length -gt $script:PlayerLogWindow) { $before = $before.Substring($before.Length - $script:PlayerLogWindow) }
                            return @{ File = $log; Lines = @($before.Split([char]10) | ForEach-Object { $_.TrimEnd([char]13) } | Where-Object { $_ }) }
                        }
                        # (two blocks at most are held; the marker may lie across two)
                        if ($have.Length -gt $script:PlayerLogWindow) { $have = $have.Substring($have.Length - $script:PlayerLogWindow) }
                    }
                } finally { $s.Dispose() }
            } catch { }
        }
    }
    $null
}

# Join codes and room names out of a text: the relay's (HPAJ-ZC7K), Steam's (S- and 13 letters), an invite or answer code
# (groups of five) and room "name". collect-logs leaves the relay's in; this report's third line says codes are masked.
function Protect-PlayerCodes([string]$Text) {
    $t = [regex]::Replace($Text, '(?i)(?<![\w-])[A-Z2-9]{5}(?:-[A-Z2-9]{5}){3,}(?:-[A-Z2-9]{1,5})?(?![\w-])', '<code>')
    $t = [regex]::Replace($t, '(?i)(?<![\w-])S-[0-9A-Z]{13}(?![\w-])', '<code>')
    $t = [regex]::Replace($t, '(?<![\w-])[A-HJ-NP-Z2-9]{4}-[A-HJ-NP-Z2-9]{4}(?![\w-])', '<code>')
    [regex]::Replace($t, '(\broom )"[^"]+"', '$1"<code>"')
}

# The lines a report takes of those before its marker: the last $PlayerLogLines with 'coop:' in them or a problem
# (Test-ProblemLine), masked as every log line, cut, and none that is not as the masking leaves it (the gate would hold
# the whole report for it).
function Get-PlayerReportLines([string[]]$Lines, $Mask, [string]$UserName, [string]$PcName, $Names) {
    $take = New-Object System.Collections.Generic.List[string]
    for ($i = @($Lines).Count - 1; $i -ge 0 -and $take.Count -lt $script:PlayerLogLines; $i--) {
        if ($Lines[$i].Contains('coop:') -or (Test-ProblemLine $Lines[$i])) { $take.Add($Lines[$i]) }
    }
    $take.Reverse()
    foreach ($l in $take) {
        $m = Protect-ProblemNames (Protect-LogText (Protect-PlayerCodes ($l -replace '[\x00-\x08\x0a-\x1f\x7f]', '')) $Mask $UserName $PcName) $Names
        if ($m.Length -gt $script:PlayerLogCut) { $m = $m.Substring(0, $script:PlayerLogCut) -replace '[\uD800-\uDBFF]$', '' }
        if ((Test-ProblemHasAddress $m) -or (Protect-LogText $m (New-MaskState) $UserName $PcName) -cne $m) { $m = '(a line with an address was left out)' }
        $m
    }
}

# problem-report.txt of a request ($Report: report.json read), without its picture's own check. Every value of the file is
# made to its form here (a number, a word of a list, a short plain name), then masked like the rest.
function Get-PlayerReportText($Report, [string]$Version, [string]$Picture, $Log, [string]$UserName, [string]$PcName, $Names) {
    $mask = New-MaskState
    $word = { param($v, $most)
        $t = ("$v" -replace "[^\w .:'()+-]", '').Trim()
        if ($t.Length -gt $most) { $t = $t.Substring(0, $most).Trim() }
        $t = Protect-LogText $t $mask $UserName $PcName
        if (-not $t -or (Test-ProblemHasAddress $t)) { '?' } else { $t } }
    $num = { param($v) if ("$v" -match '^-?\d{1,9}$') { "$v" } elseif ("$v" -match '^-?\d{1,9}\.\d+$') { "$([int][math]::Truncate([double]::Parse("$v", [Globalization.CultureInfo]::InvariantCulture)))" } else { '?' } }
    $yes = { param($v) if ($v -eq $true) { 'yes' } else { 'no' } }
    $of = { param($v, $list, $else) if ("$v" -cin $list) { "$v" } else { $else } }
    $gap = ' ' * 6
    $pos = @($Report.pos)
    $where = if ($pos.Count -eq 3) { ($pos | ForEach-Object { & $num $_ }) -join ' ' } else { '?' }
    $kit = "$(Protect-LogText "$Version".Trim() $mask $UserName $PcName)"
    $lines = New-Object System.Collections.Generic.List[string]
    $lines.Add($script:PlayerHeader + $Report.id)
    $lines.Add("Kit at send: $(if ($kit) { $kit } else { '?' })${gap}Module: $(& $word $Report.module 40) (protocol $(& $num $Report.protocol))")
    $lines.Add('Addresses, names, codes and passwords are masked (as collect-logs masks them). Sent by the kit.')
    $about = if ("$($Report.about)" -cmatch '^[0-9a-f]{32}$') { "$($Report.about)" } else { '-' }
    $lines.Add("Kind: $(& $of $Report.kind $script:PlayerKinds 'other')${gap}Picture: $Picture${gap}About: $about")
    $lines.Add("Where: $(& $word $Report.scene 64), room $(& $num $Report.room), at $where, $(& $of $Report.age @('child', 'adult') '?'), form $(& $word $Report.form 40), paused $(& $yes $Report.paused)")
    $lines.Add("Session: $(& $of $Report.role @('solo', 'host', 'guest') '?'), $(& $num $Report.players) players, slot $(& $num $Report.slot), seed $(& $yes $Report.seed)")
    $said = @(Protect-ProblemNoteText (Protect-PlayerCodes "$($Report.text)") $Names $UserName $PcName | ForEach-Object { $_ -replace '^Note: ', 'Said: ' } |
        ForEach-Object { if ((Protect-LogText $_ (New-MaskState) $UserName $PcName) -cne $_ -or (Test-ProblemHasAddress $_)) { 'Said: (a part with an address was left out)' } else { $_ } })
    if ($said.Count) { $lines.AddRange([string[]]$said) } else { $lines.Add('Said: (nothing typed)') }
    if ($Log) {
        $got = @(Get-PlayerReportLines $Log.Lines $mask $UserName $PcName $Names)
        # (the whole text at most $PlayerTextBytes: the oldest log lines go first)
        $utf8 = New-Object System.Text.UTF8Encoding $false
        $left = $script:PlayerTextBytes - 80
        foreach ($l in $lines) { $left -= $utf8.GetByteCount($l) + 2 }
        $from = $got.Count
        while ($from -gt 0 -and ($left -= $utf8.GetByteCount($got[$from - 1]) + 2) -ge 0) { $from-- }
        $got = @($got | Select-Object -Skip $from)
        $lines.Add("Log: the last $($got.Count) lines before the report (masked):")
        if ($got.Count) { $lines.AddRange([string[]]$got) }
    } else { $lines.Add('Log: not found') }
    ($lines -join "`r`n") + "`r`n"
}

# The zip of one request folder: @{ Zip } once made as $OutZip, @{ Why } when the request cannot be one, @{ Wait = $true } when
# the log's marker is not there yet and the request is only seconds old (never with -NoWait).
function New-PlayerReportZip([string]$Folder, [string]$OutZip, [string]$Version = '', [string[]]$Logs = @(),
                             [string]$UserName = $env:USERNAME, [string]$PcName = $env:COMPUTERNAME, [switch]$NoWait) {
    $id = Split-Path -Leaf $Folder
    $json = Get-Item -LiteralPath (Join-Path $Folder 'report.json') -ErrorAction SilentlyContinue
    if (-not $json -or $json.Length -gt 64KB) { return @{ Why = 'report not readable' } }
    try { $report = [System.IO.File]::ReadAllText($json.FullName, [System.Text.Encoding]::UTF8) | ConvertFrom-Json } catch { return @{ Why = 'report not readable' } }
    if (-not $report -or "$($report.v)" -ne '1' -or "$($report.id)" -cne $id) { return @{ Why = 'report not readable' } }
    $log = Find-PlayerReportLog $Logs $id
    if (-not $log -and -not $NoWait -and ([DateTime]::UtcNow - $json.LastWriteTimeUtc).TotalSeconds -lt $script:PlayerMarkerWait) { return @{ Wait = $true } }
    $names = New-Object 'System.Collections.Generic.HashSet[string]'
    if ($log) {
        Get-ProblemLogNames @($log.File) $names
        # (this player's own name, as the module wrote it into coop.ini: coop_pause_files.cpp)
        foreach ($l in $log.Lines) {
            if ($l.Contains('coop: name: ') -and $l -match 'coop: name: [^:]+: now (.+?)(?: \(coop\.ini could not|$)' -and $Matches[1].Trim().Length -ge 2) { [void]$names.Add($Matches[1].Trim()) }
        }
    }
    $picture = 'no'
    $from = Join-Path $Folder 'picture.png'
    $bytes = $null
    if ($report.picture -eq $true) {
        $picture = 'no (not taken)'
        try {
            if ((Get-Item -LiteralPath $from -ErrorAction Stop).Length -le $script:PlayerPictureBytes) {
                $bytes = [System.IO.File]::ReadAllBytes($from)
                if (Test-ProblemPicture $bytes) { $bytes = $null } else { $picture = 'yes' }
            }
        } catch { $bytes = $null }
    }
    $stage = Join-Path ([System.IO.Path]::GetTempPath()) ('coop-player-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $stage -Force | Out-Null
    try {
        $dir = Split-Path -Parent $OutZip
        if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
        $utf8 = New-Object System.Text.UTF8Encoding $false
        $text = Get-PlayerReportText $report $Version $picture $log $UserName $PcName $names
        [System.IO.File]::WriteAllText((Join-Path $stage 'problem-report.txt'), $text, $utf8)
        if ($bytes) { [System.IO.File]::WriteAllBytes((Join-Path $stage 'picture.png'), $bytes) }
        Write-LogZip $stage $OutZip
        if ($bytes -and (Get-Item -LiteralPath $OutZip).Length -gt $script:PlayerZipBytes) {   # (the words and the log still go)
            Remove-Item -LiteralPath (Join-Path $stage 'picture.png') -Force
            $text = $text.Replace('Picture: yes', 'Picture: no (too large)')
            [System.IO.File]::WriteAllText((Join-Path $stage 'problem-report.txt'), $text, $utf8)
            Write-LogZip $stage $OutZip
        }
        @{ Zip = $OutZip }
    } finally { Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue }
}

# Counts one more report of today in logs\problem-send\player-day.txt; $false when today's $PlayerDayLimit are used up.
function Add-PlayerReportDay([string]$Kit, [string]$Today = (Get-Date -Format 'yyyy-MM-dd')) {
    $file = Join-Path (Get-ProblemSendDir $Kit) 'player-day.txt'
    $n = 0
    if ("$(Get-Content -LiteralPath $file -TotalCount 1 -ErrorAction SilentlyContinue)" -match ('^' + $Today + ' (\d{1,4})$')) { $n = [int]$Matches[1] }
    if ($n -ge $script:PlayerDayLimit) { return $false }
    $dir = Split-Path -Parent $file
    if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
    [System.IO.File]::WriteAllText($file, "$Today $($n + 1)`n")
    $true
}

# This install's random id (problem-send.json), made for a player who never turned sending on; the answer stays as it is.
function Set-PlayerReportInstall([string]$Kit) {
    $lock = Enter-ProblemSendLock 10
    try {
        $sf = Get-ProblemSendStateFile $Kit
        $s = Read-ProblemSendState $sf
        if (-not $s.install) { $s.install = New-ProblemSendId; Write-ProblemSendState $sf $s }
        $s
    } finally { Exit-ProblemSendLock $lock }
}

# Old request folders: 24 h after their result (one kept for no network: once its zip has left the queue), and one that
# never got its report.json (the game ended while writing it) after 24 h.
function Remove-PlayerReportFolders([string]$Kit, [string[]]$Folders) {
    foreach ($f in $Folders) {
        try {
            $result = Join-Path $f 'result.txt'
            $done = Test-Path -LiteralPath $result
            if (-not $done -and (Test-Path -LiteralPath (Join-Path $f 'report.json'))) { continue }
            $at = if ($done) { (Get-Item -LiteralPath $result).LastWriteTimeUtc } else { (Get-Item -LiteralPath $f).LastWriteTimeUtc }
            if (([DateTime]::UtcNow - $at).TotalHours -lt 24) { continue }
            if (@(Get-ChildItem -LiteralPath (Get-ProblemSendDir $Kit) -Filter "*-$(Split-Path -Leaf $f).zip" -File -ErrorAction SilentlyContinue).Count) { continue }
            Remove-Item -LiteralPath $f -Recurse -Force
        } catch { }
    }
}

# One look: every request with no result becomes a queued zip and is sent, its result written. -Pending (the game closed, a
# start): also what was kept for no network, and nothing is waited for longer. Nothing new: one folder listing. Returns what
# Send-ProblemQueue does. $Logs, $Send, $Url: tests.
function Invoke-PlayerReports([string]$Kit, [string]$Version = '', [string[]]$GameDirs = $null, [switch]$Pending, [string[]]$Logs = $null,
                              [scriptblock]$Send = $null, [string]$Url = $null, [string]$UserName = $env:USERNAME, [string]$PcName = $env:COMPUTERNAME) {
    if ($null -eq $GameDirs) { $GameDirs = @(Get-ProblemGameDirs $Kit) }
    $fresh = { param($f) (Test-Path -LiteralPath (Join-Path $f 'report.json')) -and -not (Test-Path -LiteralPath (Join-Path $f 'result.txt')) }
    $folders = @(Get-PlayerReportFolders $GameDirs)
    $new = @($folders | Where-Object { & $fresh $_ })
    $dir = Get-ProblemSendDir $Kit
    $kept = $Pending -and @(Get-ChildItem -LiteralPath $dir -Filter '*.zip.player' -File -ErrorAction SilentlyContinue).Count
    if ($Pending) { Remove-PlayerReportFolders $Kit $folders }
    if (-not $new.Count -and -not $kept) { return @() }
    # (one at a time: local co-op's games share a folder and each has its own window like this one)
    $lock = Enter-ProblemSendLock $(if ($Pending) { 30 } else { 0 }) 'player'
    if (-not $lock) { return @() }
    try {
        $test = -not (Test-ProblemReleaseVersion $Version) -and -not "$env:OOT_COOP_PROBLEM_SEND_URL".Trim() -and -not $Send
        $queued = @()
        foreach ($f in @($new | Sort-Object { (Get-Item -LiteralPath (Join-Path $_ 'report.json') -ErrorAction SilentlyContinue).LastWriteTimeUtc })) {
            if (-not (& $fresh $f)) { continue }   # (another window's, just now)
            $id = Split-Path -Leaf $f
            if (@(Get-ChildItem -LiteralPath $dir -Filter "*-$id.zip" -File -ErrorAction SilentlyContinue).Count) { $queued += $f; continue }   # (this window ended before it was sent)
            Get-ChildItem -LiteralPath $dir -Filter "*-$id.zip.player" -File -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue   # (or before its zip was there)
            try {
                if ($null -eq $Logs) { $Logs = @(Get-ProblemLogs $Kit -All) }
                $name = (Get-Date -Format 'yyyyMMdd-HHmmss') + "-$id.zip"
                $part = Join-Path $dir "$name.part"
                $made = New-PlayerReportZip $f $part $Version $Logs $UserName $PcName -NoWait:$Pending
                if ($made.Wait) { continue }
                if ($made.Why) { Write-PlayerReportResult $f "held $($made.Why)"; continue }
                if (-not (Add-PlayerReportDay $Kit)) { Remove-Item -LiteralPath $part -Force; Write-PlayerReportResult $f 'limit'; continue }
                if ($test) {
                    $held = Join-Path $dir 'held'
                    if (-not (Test-Path -LiteralPath $held)) { New-Item -ItemType Directory -Path $held -Force | Out-Null }
                    Move-Item -LiteralPath $part -Destination (Join-Path $held $name) -Force
                    Get-ChildItem -LiteralPath $held -Filter '*.zip' -File | Sort-Object Name -Descending | Select-Object -Skip $script:SendKept | Remove-Item -Force
                    Write-PlayerReportResult $f 'kept dev'
                    continue
                }
                [System.IO.File]::WriteAllText((Join-Path $dir "$name.player"), "$f`n", (New-Object System.Text.UTF8Encoding $false))
                Move-Item -LiteralPath $part -Destination (Join-Path $dir $name) -Force
                $queued += $f
            } catch { Write-PlayerReportResult $f 'held the kit could not make the zip' }
        }
        if ($test -or (-not $queued.Count -and -not $kept)) { return @() }
        $state = Set-PlayerReportInstall $Kit
        if (-not $Url) {
            # (a start looks the address up only for a player who sends automatic reports)
            if ($state.send -ne 'on' -and -not "$env:OOT_COOP_PROBLEM_SEND_URL".Trim()) { [void](Update-ProblemSendAddress $Kit -Send 'on') }
            $Url = Get-ProblemSendUrl $Kit
        }
        $r = @(Send-ProblemQueue $Kit $Url $Send 15 -PlayerOnly)
        foreach ($f in $queued) { if (& $fresh $f) { Write-PlayerReportResult $f 'kept offline' } }   # (behind one that found no network)
        $r
    } finally { Exit-ProblemSendLock $lock }
}
