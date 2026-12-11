#!/usr/bin/env bash
# local-coop.sh: local co-op on one Linux PC (2 to 4 players: a game window and a controller each), the Linux twin of
# the Windows kit's Start-KitLocalCoopV4 (scripts/local-coop.ps1; design reports/design-linux-local-coop.md, phase 1).
# Sourced by start.sh once every step of a solo start is done (update, build, pack, merges, tunic, Discord), when
# start-squadala-local-coop.sh (or OOT_COOP_LOCAL_PLAYERS=2..4, or start-squadala.sh --local N) asked for it:
#   local_coop_start N    starts N games of Squadala's program, one profile each, game 1 first (it hosts on
#                         127.0.0.1), games 2..N once game 1 runs (they join it from their coop.ini); waits for all.
# The same files as on Windows: profileB..D beside Squadala's profile (profile.json as player 1's with its own name,
# settings/ once, trust.json, a mirror of player 1's mods/), <profile>/squadala/coop.ini, coop-player.ini (controller N,
# no keyboard), coop-kit.txt, player-key.txt, and <module home>/local-players/instances.txt. Each game's window has its
# picture of its own shape (HOS_ASPECT + output_res); phase 2: scripts/local_place.py reads the monitors and the setup's
# layout (coop-options.ini local_layout, local_monitors, local_full, local_share, local_fit: the Windows kit's keys) and
# puts each window in its place (X11 or XWayland); without X, the screen's size from xrandr and the desktop places them.
# Nothing here runs on a solo start.
# Tests: tools/release/tests/linux_local_coop_test.sh (a fake program). Knobs for them: KIT_LOCAL_PROC (/proc),
# KIT_LOCAL_WAIT (s for game 1's game to show, 120), KIT_LOCAL_SETTLE (s it must still run, 10), KIT_LOCAL_SCREEN
# ("W H": the screen, no xrandr), KIT_LOCAL_POLL (s between looks at the games, 1).
# shellcheck shell=bash

# Every variable a game of the session starts with (Set-KitLocalEnvironment's run keys; Linux has no
# HOS_WINDOW_NOACTIVATE / HOS_COOP_WINDOW_RECT: host/posix/display_sdl.c reads neither; local_place.py places the
# windows instead, phase 2). OOT_COOP_RESTART_LOOP is never set for a local game: the menu's Restart restarts that game
# as before (Windows: known-issues 291). LONGSHOT_KEEP / _BASE: each game's own (local_coop_launch).
LOCAL_COOP_RUN_KEYS=(LICHII_COOP_PAD LICHII_COOP_KEYBOARD LICHII_COOP_COLOR OOT_COOP_LOCAL_HOST HOS_FULLSCREEN HOS_FPS_MAX
    HOS_ASPECT HOS_OUTPUT_RES HOS_WINDOW_SIZE HOS_FOV_DEFAULT LONGSHOT_SET OOT_COOP_RESTART_LOOP LONGSHOT_KEEP LONGSHOT_KEEP_BASE)
# The placer beside this file (design-linux-local-coop phase 2: layouts, a monitor per player, full screen per seat).
LOCAL_COOP_PLACE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" 2>/dev/null && pwd)/local_place.py
# The run value every session start sets (local-coop.ps1 KitSkipTitleOff, design-longshot4-ui 0028): the title waits.
LOCAL_COOP_SKIP_TITLE_OFF='system/skip-title:skip_title_screen=0'

# The players asked for: 2, 3 or 4 from OOT_COOP_LOCAL_PLAYERS; nothing (solo) for anything else.
local_coop_wanted() {
    case ${OOT_COOP_LOCAL_PLAYERS-} in 2 | 3 | 4) printf '%s\n' "$OOT_COOP_LOCAL_PLAYERS" ;; *) return 1 ;; esac
}

# Steam Deck's Game Mode (gamescope shows one app window at a time: N windows cannot be seen together).
local_coop_gamescope() { [[ ${XDG_CURRENT_DESKTOP-} == *[Gg]amescope* ]]; }

local_coop_log() {   # say and keep in data/logs/local-coop.log
    local l
    for l in "$@"; do
        say "$l"
        local_coop_keep "$l"
    done
    return 0
}
local_coop_keep() {   # keep in data/logs/local-coop.log only
    [[ -n ${LOGS-} && -d $LOGS ]] && printf '%s %s\n' "$(date '+%Y-%m-%d %H:%M:%S')" "$1" >>"$LOGS/local-coop.log" 2>/dev/null
    return 0
}

# --- ini files (the kit's coop-options.ini, a game's coop.ini and coop-player.ini) -----------------------------------
# local_ini_get FILE KEY: the value of the last active "key = value" line; fails when there is none.
local_ini_get() {
    [[ -f $1 ]] || return 1
    awk -v k="$2" '
        { sub(/\r$/, "") }
        /^[ \t]*[#;]/ { next }
        { i = index($0, "="); if (!i) next; n = substr($0, 1, i - 1); gsub(/^[ \t]+|[ \t]+$/, "", n)
          if (n == k) { v = substr($0, i + 1); gsub(/^[ \t]+|[ \t]+$/, "", v); got = 1 } }
        END { if (got) print v; exit !got }' "$1"
}
# local_ini_set FILE KEY VALUE: the key's first active line becomes key=value (later ones go), else it is added.
local_ini_set() {
    local f=$1 tmp=$1.tmp
    { [[ -f $f ]] && cat -- "$f"; true; } | awk -v k="$2" -v v="$3" '
        { line = $0; sub(/\r$/, "", line) }
        line !~ /^[ \t]*[#;]/ && index(line, "=") {
            n = substr(line, 1, index(line, "=") - 1); gsub(/^[ \t]+|[ \t]+$/, "", n)
            if (n == k) { if (!done) print k "=" v; done = 1; next }
        }
        { print line }
        END { if (!done) print k "=" v }' >"$tmp" && mv -f -- "$tmp" "$f"
}

# --- the session ------------------------------------------------------------------------------------------------------
# A UDP port on 127.0.0.1 nobody holds, from 27560 up (Get-KitLocalPort; a dedicated server may hold the kit's 27510).
local_coop_port() {
    "$1" -I -B -c 'import socket, sys
for p in range(27560, 27600):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.bind(("127.0.0.1", p)); print(p); sys.exit(0)
    except OSError:
        pass
    finally:
        s.close()
print(27560)' 2>/dev/null || echo 27560
}
local_coop_hex() { od -An -N"$1" -tx1 /dev/urandom | tr -d ' \n'; }   # $1 bytes as hex

# Player N's profile: profile (1), profileB, profileC, profileD beside it (kit-paths.ps1 Get-KitV4ProfileDir).
local_coop_profile_dir() {
    if (($2 <= 1)); then printf '%s\n' "$1"; else printf '%s/profile%b\n' "${1%/*}" "\\x$(printf %x $((64 + $2)))"; fi
}

# The co-op module's home: <version>/squadala (patch-v4 0027), the version folder from install.json, else the program's.
local_coop_module_home() {
    local v
    v=$(squadala_install_get version_dir 2>/dev/null) || v=
    [[ -n $v && -d $v ]] || v=${SQUADALA_PROGRAM%/*}
    printf '%s/squadala\n' "$v"
}

# local_coop_sign PATH: a mod's listing (each file's path, size and time): the same for a hard-linked or copied mirror.
local_coop_sign() {
    if [[ -d $1 ]]; then (cd -- "$1" && find . -type f -printf '%P|%s|%T@\n' | LC_ALL=C sort)
    elif [[ -e $1 ]]; then stat -c '|%s|%Y' -- "$1"
    fi
}

# local_coop_copy_mod FROM TO PLAYER LABEL: hard links to player 1's files (same disk: no space, no time), else a copy
# (reflinks where the disk has them) after a free-space check. Fails with LOCAL_COOP_WHY.
local_coop_copy_mod() {
    local need free
    LOCAL_COOP_WHY=''
    cp -al -- "$1" "$2" 2>/dev/null && return 0
    rm -rf -- "$2"
    need=$(du -sb -- "$1" 2>/dev/null | cut -f1) || need=0
    free=$(df -B1 --output=avail -- "${2%/*}" 2>/dev/null | tail -n 1 | tr -d ' ') || free=
    if [[ $free =~ ^[0-9]+$ ]] && ((${need:-0} + 67108864 > free)); then
        LOCAL_COOP_WHY="no room to copy it: $(((need + 1048575) / 1048576)) MB needed, $((free / 1048576)) MB free"
        return 1
    fi
    say "Local co-op: player $3: copying $4 ($(((need + 1048575) / 1048576)) MB)..."
    cp -a --reflink=auto -- "$1" "$2" 2>/dev/null && return 0
    LOCAL_COOP_WHY='the copy did not finish'
    return 1
}

# Player N's mods/ made player 1's (Sync-KitV4LocalMods): Longshot 4 never follows a link (api disk.rs: a symlink is
# EntryKind::Other), so every mod of player 1's (each folder and .lsmod in mods/ but _* ones, which Longshot skips) is
# mirrored at the same name; a mirror whose listing is player 1's stays; a mod player 1 no longer has goes; files at
# the top of mods/ (the module's own coop-mods.settings.json) are player N's own and stay.
local_coop_sync_mods() {
    local src=$1/mods dst=$2/mods p=$3 i name to tmp label
    local -A want=()
    [[ -d $src ]] || return 0
    mkdir -p -- "$dst" || return 1
    for i in "$src"/* "$src"/.[!.]*; do
        [[ -e $i ]] || continue
        name=${i##*/}
        [[ $name == _* ]] && continue
        [[ -d $i || $name == *.lsmod ]] && want[$name]=1
    done
    for i in "$dst"/* "$dst"/.[!.]*; do
        [[ -e $i || -L $i ]] || continue
        name=${i##*/}
        [[ -d $i || -L $i || $name == *.lsmod ]] || continue
        [[ -n ${want[$name]-} ]] && continue
        [[ $name == _* && $name != _squadala-sync-* ]] && continue
        rm -rf -- "$i"
    done
    while IFS= read -r name; do
        [[ -n $name ]] || continue
        to=$dst/$name
        if [[ -e $to && ! -L $to && "$(local_coop_sign "$src/$name")" == "$(local_coop_sign "$to")" ]]; then continue; fi
        label=$name
        [[ $name == coop-puppet ]] && label='the co-op pack'
        tmp=$dst/_squadala-sync-$name
        rm -rf -- "$tmp"
        if ! local_coop_copy_mod "$src/$name" "$tmp" "$p" "$label"; then
            rm -rf -- "$tmp" "$to"
            warn "Local co-op: player $p: $label is not in game $p ($LOCAL_COOP_WHY); game $p starts without it."
            continue
        fi
        rm -rf -- "$to"
        mv -- "$tmp" "$to"
    done < <(printf '%s\n' "${!want[@]}" | LC_ALL=C sort)
    return 0
}

# Player N's profile (Initialize-KitV4LocalProfile): profile.json written at every start from player 1's (the same game
# and mods list, its own name), settings/ copied once, trust.json as player 1's, mods/ mirrored; its own saves.
local_coop_profile() {   # MAIN DIR PLAYER PYTHON
    local main=$1 dir=$2 p=$3 py=$4
    mkdir -p -- "$dir" || return 1
    "$py" -I -B -c 'import json, sys
with open(sys.argv[1], encoding="utf-8") as f: d = json.load(f)
d["name"] = "Squadala player " + sys.argv[3]
with open(sys.argv[2] + ".new", "w", encoding="utf-8") as f: f.write(json.dumps(d, indent=2) + "\n")' \
        "$main/profile.json" "$dir/profile.json" "$p" && mv -f -- "$dir/profile.json.new" "$dir/profile.json" || {
        rm -f -- "$dir/profile.json.new"
        say "Local co-op: player $p's profile could not be made in $dir (player 1's profile.json: $main/profile.json)."
        return 1
    }
    [[ -d $main/settings && ! -e $dir/settings ]] && cp -a -- "$main/settings" "$dir/settings"
    if [[ -f $main/trust.json ]]; then cp -f -- "$main/trust.json" "$dir/trust.json"; else rm -f -- "$dir/trust.json"; fi
    # (a link would be "no mods" to the game but player 1's to our module: only the link goes)
    [[ -L $dir/mods ]] && rm -f -- "$dir/mods"
    local_coop_sync_mods "$main" "$dir" "$p" ||
        warn "Local co-op: player $p: player 1's mods were not copied; game $p starts without them."
    return 0
}

# Player N's own files for this session (Write-KitLocalPlayer -V4) in <profileN>/squadala: coop.ini (the session; the
# name kept, else "Player N"; color/look_ lines kept), coop-player.ini (controller N and no keyboard unless the player
# chose another there), coop-kit.txt, player-key.txt (made once).
local_coop_player_files() {   # DIR PLAYER PORT PASSWORD
    local sq=$1/squadala p=$2 name look
    mkdir -p -- "$sq" || return 1
    name=$(local_ini_get "$sq/coop.ini" name 2>/dev/null) || name=
    [[ -n $name ]] || name="Player $p"
    look=$(grep -E '^[[:space:]]*(color|look_[a-z_]+)[[:space:]]*=' -- "$sq/coop.ini" 2>/dev/null | tr -d '\r') || look=
    {
        echo "# Local co-op (start-squadala-local-coop.sh, scripts/local-coop.sh): player $p of this PC, written at each start."
        echo 'server = 127.0.0.1'
        echo "port = $3"
        echo "name = $name"
        echo "password = $4"
        if [[ -n $look ]]; then printf '%s\n' "$look"; fi
    } >"$sq/coop.ini.tmp" && mv -f -- "$sq/coop.ini.tmp" "$sq/coop.ini" || return 1
    if [[ ! -f $sq/coop-player.ini ]]; then
        printf '%s\n' "# This player's own co-op settings (controller, keyboard, look) on a PC where several games share one kit." \
            "# Everything else is in the kit's coop-options.ini. Written by the game." >"$sq/coop-player.ini"
    fi
    local_ini_get "$sq/coop-player.ini" LICHII_COOP_PAD >/dev/null || local_ini_set "$sq/coop-player.ini" LICHII_COOP_PAD "$p"
    local_ini_get "$sq/coop-player.ini" LICHII_COOP_KEYBOARD >/dev/null || local_ini_set "$sq/coop-player.ini" LICHII_COOP_KEYBOARD off
    printf '%s\n' "$(cd -- "$DATA" && pwd)" >"$sq/coop-kit.txt"
    [[ -n $(head -n 1 -- "$sq/player-key.txt" 2>/dev/null | tr -d '[:space:]') ]] || local_coop_hex 16 >"$sq/player-key.txt"
    return 0
}

# --- each game's picture ----------------------------------------------------------------------------------------------
# The screen's size: "W H" of the primary output (xrandr --current), else nothing (no X, no xrandr: Wayland alone).
local_coop_screen() {
    if [[ -n ${KIT_LOCAL_SCREEN-} ]]; then printf '%s\n' "$KIT_LOCAL_SCREEN"; return 0; fi
    [[ -n ${DISPLAY-} ]] && command -v xrandr >/dev/null 2>&1 || return 1
    # (xrandr read whole first and awk reads to the end: an awk that quits early under start.sh's pipefail kills a long
    # xrandr with SIGPIPE, and the pipe's code 141 threw the size away)
    local out
    out=$(xrandr --current 2>/dev/null) || return 1
    awk '
        !found && / connected/ { for (i = 1; i <= NF; i++) if ($i ~ /^[0-9]+x[0-9]+\+/) { split($i, a, /[x+]/)
            if ($0 ~ / primary /) { primary = a[1] " " a[2]; found = 1 } else if (!first) first = a[1] " " a[2]; break } }
        END { if (found) print primary; else if (first) print first; exit !(found || first) }' <<<"$out"
}

# local_coop_shape W H COUNT PLAYER: the switches for one game's window (Get-KitLocalShapeEnv over the tile of
# Get-KitLocalRects 'tile': 2 side by side, each the whole height; 3-4 in quarters), as KEY=VALUE lines: HOS_ASPECT,
# HOS_OUTPUT_RES + OUTPUT_SET (system/graphics:output_res, the picture's pixels: a multiple of 8 each way, at most 5120 x
# 2880's), HOS_WINDOW_SIZE (the window at that size). The client is the tile without a title bar and a panel's share
# (80 px: the window manager's frames are not known before phase 2 places the windows). None under 320 x 360.
local_coop_shape() {
    awk -v W="$1" -v H="$2" -v n="$3" -v p="$4" 'BEGIN {
        cols = 2; rows = (n <= 2) ? 1 : 2
        w = int(W / cols); h = int(H / rows) - 80
        if (w < 320 || h < 360) exit
        k = 1.0; if (w * h > 5120 * 2880) k = sqrt(5120 * 2880 / (w * h))
        ow = int(w * k / 8) * 8; oh = int(h * k / 8) * 8
        print "HOS_ASPECT=" w ":" h
        if (ow >= 320 && oh >= 360) { print "HOS_OUTPUT_RES=" ow "x" oh; print "OUTPUT_SET=system/graphics:output_res=" ow "x" oh }
        print "HOS_WINDOW_SIZE=" w "x" h
    }'
}

# local_coop_set_add LIST ENTRY: a comma list of mod:key=value run values with ENTRY in it (its mod:key's other entry goes).
local_coop_set_add() {
    local out=() e key=${2%%=*}
    local IFS=,
    for e in $1; do
        e=${e# }
        [[ -n $e && ${e%%=*} != "$key" ]] && out+=("$e")
    done
    out+=("$2")
    printf '%s\n' "${out[*]}"
}

# --- the games --------------------------------------------------------------------------------------------------------
# The game process a builder (play) started: the builder itself once it became the game, else its child, whose
# program is longshot-game. Prints its pid; fails when there is none (yet).
local_coop_game_pid() {
    local proc=${KIT_LOCAL_PROC:-/proc} d pid exe st ppid
    for d in "$proc"/[0-9]*; do
        pid=${d##*/}
        exe=$(readlink -- "$d/exe" 2>/dev/null) || continue
        [[ ${exe##*/} == longshot-game* ]] || continue
        if [[ $pid != "$1" ]]; then
            st=$(cat -- "$d/stat" 2>/dev/null) || continue
            st=${st##*) }
            read -r _ ppid _ <<<"$st"
            [[ $ppid == "$1" ]] || continue
        fi
        printf '%s\n' "$pid"
        return 0
    done
    return 1
}

# Row 508: game 1 (the host, builder BUILDER) is up for the others to join: its game shows within KIT_LOCAL_WAIT s and
# still runs KIT_LOCAL_SETTLE s later (a game that dies at its start does so within seconds).
local_coop_wait_host() {
    local b=$1 g= t=0 wait=${KIT_LOCAL_WAIT:-120} settle=${KIT_LOCAL_SETTLE:-10}
    while ((t < wait)); do
        g=$(local_coop_game_pid "$b") && break
        kill -0 "$b" 2>/dev/null || return 1
        sleep 1; t=$((t + 1))
    done
    [[ -n $g ]] || return 1
    for ((t = 0; t < settle; t++)); do
        sleep 1
        kill -0 "$g" 2>/dev/null || return 1
    done
    kill -0 "$g" 2>/dev/null
}

# local_coop_launch PLAYER PROFILE LOG PORT PASSWORD FPS SHAPE-LINES [PLACED]: starts one game in the background (its
# builder's pid in LOCAL_COOP_PID). Each game: Squadala's program, play --profile <its profile> with the run values as
# --set (play --set replaces LONGSHOT_SET: the list's entries go in too), its output into LOG. The same list is
# LONGSHOT_KEEP, with LONGSHOT_KEEP_BASE from the profile's settings.toml (kit-paths.ps1 Start-KitV4Play, patch-v4 0032,
# fix-v4-restart-runset): the builder drops LONGSHOT_SET when Longshot restarts the game itself, the kept entries
# bring the seat back with its window size, camera and cap (a change the player saves in the game wins). PLACED=1: the
# window is placed by local_place.py, which X does (SDL_VIDEODRIVER=x11: an X11 session or XWayland; on Wayland a
# client has no place of its own). Games 2..N have no voice chat (LICHII_COOP_VOICE=off: one PC, one microphone,
# design-voice-linux phase 2: voice is game 1's).
local_coop_launch() {
    local p=$1 prof=$2 log=$3 port=$4 pw=$5 fps=$6 shape=$7 placed=${8-} list l k title
    local -a args=(play --profile "$prof")
    list=$(local_coop_set_add "$LOCAL_COOP_BASE_SET" "$LOCAL_COOP_SKIP_TITLE_OFF")
    l=$(sed -n 's/^OUTPUT_SET=//p' <<<"$shape")
    [[ -n $l ]] && list=$(local_coop_set_add "$list" "$l")
    list=$(local_coop_set_add "$list" 'system/graphics:fullscreen=0')
    if ((p > 1)); then
        list=$(local_coop_set_add "$list" 'system/controls:mouse_camera=2')   # (2 = Off: the keyboard and mouse are game 1's)
        ((fps == 30)) && list=$(local_coop_set_add "$list" 'system/graphics:frame_rate_cap=-1')
        ((fps == 60)) && list=$(local_coop_set_add "$list" 'system/graphics:frame_rate_cap=0')
    fi
    local IFS=,
    for l in $list; do [[ -n $l ]] && args+=(--set "$l"); done
    unset IFS
    local base=
    [[ -n ${LOCAL_COOP_PY-} && -f $LOCAL_COOP_PLACE ]] &&
        base=$("$LOCAL_COOP_PY" -I -B "$LOCAL_COOP_PLACE" keep-base --settings "$prof/settings/settings.toml" --entries "$list" 2>/dev/null)
    args+=(--output user)
    [[ -f $log ]] && mv -f -- "$log" "${log%.log}.1.log" 2>/dev/null
    title="$LOCAL_COOP_TITLE - player $p"
    (
        for k in "${LOCAL_COOP_RUN_KEYS[@]}"; do unset "$k"; done
        while IFS='=' read -r k l; do
            case $k in HOS_ASPECT | HOS_OUTPUT_RES | HOS_WINDOW_SIZE) export "$k=$l" ;; esac
        done <<<"$shape"
        export HOS_WINDOW_TITLE=$title LONGSHOT_CACHE=$SQUADALA_CACHE LONGSHOT_KEEP=$list LONGSHOT_KEEP_BASE=$base
        [[ $placed == 1 ]] && export SDL_VIDEODRIVER=x11
        ((p > 1)) && export LICHII_COOP_VOICE=off
        if ((p == 1)); then
            export OOT_COOP_LOCAL_HOST="$port:$pw" LICHII_COOP_PAD=1 LICHII_COOP_KEYBOARD=focus HOS_FULLSCREEN=0
            ((fps > 0)) && export HOS_FPS_MAX=$fps
            [[ -n $LOCAL_COOP_P1_COLOR ]] && export LICHII_COOP_COLOR=$LOCAL_COOP_P1_COLOR
        fi
        cd -- "${SQUADALA_PROGRAM%/*}" || exit 1
        exec "$SQUADALA_PROGRAM" "${args[@]}" </dev/null >"$log" 2>&1 9>&-
    ) &
    LOCAL_COOP_PID=$!
}

# local_coop_start N: the whole start (Start-KitLocalCoopV4). Its exit code: game 1's (any number, 2 too). When it could
# not start local co-op and the solo game should open instead, it says why and sets LOCAL_COOP_SOLO=1 (out of band:
# no exit code of game 1 can be mistaken for it).
local_coop_start() {
    local n=$1 py main dir port pw fps screen p shape code=0 alive t line pcode=3 x11=
    local -a dirs=() logs=() pids=() closed=() shapes=() placed=()
    LOCAL_COOP_SOLO=
    py=$(command -v python3 || true)
    if [[ -z $py ]]; then
        warn 'Local co-op needs Python 3 (python3) on this PC: this start opens one game.'
        LOCAL_COOP_SOLO=1
        return 1
    fi
    LOCAL_COOP_PY=$py
    main=$SQUADALA_PROFILE
    port=$(local_coop_port "$py")
    pw=$(local_coop_hex 12)
    fps=$(local_ini_get "$DATA/coop-options.ini" local_fps 2>/dev/null) || fps=0
    [[ $fps == 30 || $fps == 60 ]] || fps=0
    LOCAL_COOP_BASE_SET=${LONGSHOT_SET-}
    LOCAL_COOP_P1_COLOR=${LICHII_COOP_COLOR-}
    LOCAL_COOP_TITLE=${HOS_WINDOW_TITLE:-Squadala!}
    : >"$LOGS/local-coop.log" 2>/dev/null || true
    dirs[1]=$main
    for ((p = 2; p <= n; p++)); do
        dir=$(local_coop_profile_dir "$main" "$p")
        local_coop_profile "$main" "$dir" "$p" "$py" && local_coop_player_files "$dir" "$p" "$port" "$pw" || {
            local_coop_log "Local co-op: player $p's files could not be written in $dir: no game was started."
            return 1
        }
        dirs[p]=$dir
    done
    # (game 1's module counts the session's games from it: the Local co-op page's count; collect-logs)
    dir=$(local_coop_module_home)
    if mkdir -p -- "$dir/local-players" 2>/dev/null; then
        for ((p = 2; p <= n; p++)); do echo "$p=${dirs[p]}"; done >"$dir/local-players/instances.txt"
    else
        local_coop_log "Local co-op: instances.txt not written in $dir/local-players."
    fi
    local_coop_log "Local co-op: $n games on this PC. Game 1 (keyboard and controller 1) hosts; games 2-$n (controllers 2-$n) join it." \
        '  In each game, load your save or press Continue as usual. Closing game 1 ends the session.'
    # (phase 2: the monitors and the setup's layout, local_place.py plan; exit 3 = no X to ask: as phase 1, its line says why)
    local planf=$LOGS/local-place-plan.json framef=$LOGS/local-place-frame.txt
    if [[ -f $LOCAL_COOP_PLACE ]]; then
        pcode=
        while IFS= read -r line; do
            case $line in
                say:*) local_coop_log "${line#say:}" ;;
                log:*) local_coop_keep "${line#log:}" ;;
                env:*) line=${line#env:}; p=${line%%:*}; shapes[p]+="${line#*:}"$'\n' ;;
                place:*) placed[${line#place:}]=1 ;;
                x11) x11=1 ;;
                code:*) pcode=${line#code:} ;;
            esac
        done < <("$py" -I -B "$LOCAL_COOP_PLACE" plan --data "$DATA" --players "$n" --frame "$framef" --out "$planf" 2>&1; echo "code:$?")
    else
        local_coop_log 'Local co-op: scripts/local_place.py is not in this kit: the windows are where your desktop puts them.'
    fi
    if [[ $pcode != 0 ]]; then
        shapes=() placed=() x11=
        screen=$(local_coop_screen) || screen=
        if [[ -n $screen ]]; then
            local_coop_log "Local co-op: screen ${screen/ /x}: each window opens at its part of it; your desktop places them (move them where you want)."
            for ((p = 1; p <= n; p++)); do shapes[p]=$(local_coop_shape ${screen% *} ${screen#* } "$n" "$p"); done
        elif [[ $pcode != 3 ]]; then   # (3: local_place.py said why)
            local_coop_log 'Local co-op: the screen size is not known (no xrandr): each game opens at its own size; your desktop places the windows.'
        fi
    elif [[ -n $x11 ]]; then
        local_coop_log 'Local co-op: each window goes to its place once it shows (asked and got: data/logs/local-coop.log).'
    fi
    for ((p = 1; p <= n; p++)); do
        logs[p]=$LOGS/game-output-player$p.log
        local_coop_launch "$p" "${dirs[p]}" "${logs[p]}" "$port" "$pw" "$fps" "${shapes[p]-}" "${placed[p]-}"
        pids[p]=$LOCAL_COOP_PID
        if [[ -n $x11 && ${placed[p]-} == 1 ]]; then   # (beside the seat's builder until it ends: Longshot's own restart too)
            "$py" -I -B "$LOCAL_COOP_PLACE" place --plan "$planf" --player "$p" --pid "${pids[p]}" --log "$LOGS/local-coop.log" \
                --frame "$framef" </dev/null >/dev/null 2>&1 9>&- &
        fi
        ((p > 1)) && { local_coop_log "Local co-op: game $p started (its log: ${logs[p]})."; continue; }
        local_coop_log "Local co-op: game 1 started; waiting for it before games 2-$n ..."
        if ! local_coop_wait_host "${pids[1]}"; then
            local_coop_log "Local co-op: game 1 did not start, or closed at once. Its log: ${logs[1]}. Run bash start-squadala.sh --logs and send the zip." \
                'Local co-op: no other game was started (they would join game 1, which closed).'
            kill "${pids[1]}" 2>/dev/null
            wait "${pids[1]}" 2>/dev/null
            return 1
        fi
    done
    # (each game's close said once, with its log; the others keep playing)
    alive=$n
    while ((alive > 0)); do
        for ((p = 1; p <= n; p++)); do
            [[ -n ${closed[p]-} ]] && continue
            kill -0 "${pids[p]}" 2>/dev/null && continue
            t=0
            wait "${pids[p]}" 2>/dev/null || t=$?
            closed[p]=1; alive=$((alive - 1))
            ((p == 1)) && code=$t
            if ((p == 1)); then
                local_coop_log "Local co-op: game 1 closed (code $t): the session ended. Its log: ${logs[1]}."
            elif ((t != 0)); then
                local_coop_log "Local co-op: game $p closed (code $t). Its log: ${logs[p]}."
            else
                local_coop_log "Local co-op: game $p closed."
            fi
        done
        ((alive > 0)) && sleep "${KIT_LOCAL_POLL:-1}"
    done
    return "$code"
}

# As a program (bash local-coop.sh --help): what it is. Phase 4 adds --add (the game's "Start missing games").
if [[ ${BASH_SOURCE[0]} == "$0" ]]; then
    sed -n '2,13p' "$0" | sed 's/^# \{0,1\}//'
    exit 0
fi
