#!/usr/bin/env bash
# Tests for the Linux kit's local co-op (tools/release/kit/linux-longshot/scripts/local-coop.sh, design
# reports/design-linux-local-coop.md phase 1): the ini helpers, profile names, the run-value list, each window's shape,
# player N's profile and mods mirror and own files, and whole starts with a fake Squadala program (a script that notes
# how it was started and runs a "longshot-game" child: a copy of bash that sleeps). Linux only (/proc, cp -al, find -printf).
#   bash tools/release/tests/linux_local_coop_test.sh
set -u
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
src=$(dirname "$here")/kit/linux-longshot
failed=0
check() {  # check "what" command...
    local what=$1
    shift
    if "$@"; then echo "ok   $what"; else echo "FAIL $what"; failed=$((failed + 1)); fi
}
[[ $(uname -s) == Linux ]] || { echo 'skip: Linux only'; exit 0; }
command -v python3 >/dev/null 2>&1 || { echo 'no python3'; exit 1; }
tmp=$(mktemp -d "${TMPDIR:-/tmp}/oot-coop-local-test-XXXXXX")
trap '[ -n "${KEEP_TMP-}" ] || rm -rf "$tmp"' EXIT

# A kit's data folder and Squadala's home as longshot-install.sh leaves them, and the fake program.
export KIT=$tmp/kit SQUADALA_HOME=$tmp/sq
mkdir -p "$KIT/data/logs" "$SQUADALA_HOME/profile/mods/coop-puppet/sub" "$SQUADALA_HOME/profile/settings" \
    "$SQUADALA_HOME/longshot-4.0.0" "$tmp/game" "$tmp/fake"
# A copy of bash, not of sleep: uutils coreutils (Ubuntu 25.10+, the ubuntu-26.04 runner) is one multi-call program that
# picks its tool by its own name, so a sleep copied as longshot-game exits at once ("function/utility not found").
cp "$(command -v bash)" "$tmp/game/longshot-game"
printf '{"name": "Squadala", "game": "/games/oot.nup", "mods": ["coop-puppet"]}\n' >"$SQUADALA_HOME/profile/profile.json"
printf '{"ok": 1}\n' >"$SQUADALA_HOME/profile/trust.json"
printf 'a = 1\n' >"$SQUADALA_HOME/profile/settings/settings.toml"
printf 'pack' >"$SQUADALA_HOME/profile/mods/coop-puppet/sub/model.bin"
printf 'seed' >"$SQUADALA_HOME/profile/mods/seed.lsmod"
mkdir -p "$SQUADALA_HOME/profile/mods/_coop-puppet.new"
printf '{}' >"$SQUADALA_HOME/profile/mods/coop-mods.settings.json"
prog=$SQUADALA_HOME/longshot-4.0.0/squadala-longshot
cat >"$prog" <<'EOF'
#!/usr/bin/env bash
args=("$@") prof=
for ((i = 0; i < ${#args[@]}; i++)); do [[ ${args[i]} == --profile ]] && prof=${args[i + 1]}; done
out=$FAKE_DIR/${prof##*/}
printf '%s\n' "${args[@]}" >"$out.args"
for k in OOT_COOP_LOCAL_HOST LICHII_COOP_PAD LICHII_COOP_KEYBOARD LICHII_COOP_COLOR HOS_FULLSCREEN HOS_FPS_MAX HOS_ASPECT \
    HOS_OUTPUT_RES HOS_WINDOW_SIZE HOS_WINDOW_TITLE LONGSHOT_SET LONGSHOT_CACHE OOT_COOP_RESTART_LOOP OOT_COOP_KIT_START \
    SDL_VIDEODRIVER LICHII_COOP_VOICE LONGSHOT_KEEP LONGSHOT_KEEP_BASE; do
    [[ -n ${!k+x} ]] && printf '%s=%s\n' "$k" "${!k}"
done >"$out.env"
pwd >"$out.cwd"
date +%s.%N >>"$FAKE_DIR/order"; echo "${prof##*/}" >>"$FAKE_DIR/order"
echo "the game of ${prof##*/}"
[[ ${FAKE_DIE-} == "${prof##*/}" ]] && exit 3
"$FAKE_GAME" -c 'sleep "$1"; exit 0' longshot-game "${FAKE_SECONDS:-3}" &  # exit 0: bash stays the game, no exec
wait $!
[[ ${FAKE_EXIT-} == "${prof##*/}:"* ]] && exit "${FAKE_EXIT#*:}"
exit 0
EOF
chmod +x "$prog"
export SQUADALA_PROGRAM=$prog SQUADALA_PROFILE=$SQUADALA_HOME/profile SQUADALA_CACHE=$tmp/cache
export FAKE_DIR=$tmp/fake FAKE_GAME=$tmp/game/longshot-game
export KIT_LOCAL_WAIT=15 KIT_LOCAL_SETTLE=1 KIT_LOCAL_POLL=0.2 KIT_LOCAL_SCREEN='1920 1080'
unset DISPLAY WAYLAND_DISPLAY XDG_CURRENT_DESKTOP OOT_COOP_LOCAL_PLAYERS KIT_LOCAL_MONITORS SDL_VIDEODRIVER LICHII_COOP_VOICE LONGSHOT_KEEP LONGSHOT_KEEP_BASE
lc() {  # lc 'commands': in a shell with lib.sh and local-coop.sh loaded
    bash -c '. "$1/scripts/lib.sh"; . "$1/scripts/local-coop.sh"; eval "$2"' _ "$src" "$1"
}

# --- pieces -----------------------------------------------------------------------------------------------------------
check 'local_coop_wanted: 2-4 only (unset, 1, 5, x: solo)' lc '
    [ "$(OOT_COOP_LOCAL_PLAYERS=3 local_coop_wanted)" = 3 ] && ! local_coop_wanted && ! OOT_COOP_LOCAL_PLAYERS=1 local_coop_wanted &&
    ! OOT_COOP_LOCAL_PLAYERS=5 local_coop_wanted && ! OOT_COOP_LOCAL_PLAYERS=x local_coop_wanted'
check 'gamescope: Steam Deck Game Mode is seen, a desktop is not' lc '
    XDG_CURRENT_DESKTOP=gamescope local_coop_gamescope && ! XDG_CURRENT_DESKTOP=KDE local_coop_gamescope'
check 'profiles: 1 = profile, 2-4 = profileB..D beside it' lc '
    [ "$(local_coop_profile_dir /h/profile 1)" = /h/profile ] && [ "$(local_coop_profile_dir /h/profile 2)" = /h/profileB ] &&
    [ "$(local_coop_profile_dir /h/profile 4)" = /h/profileD ]'
printf '# c\r\nname = Old\r\n; port = 1\r\nport = 27510\r\nport=27511\r\n' >"$tmp/a.ini"
check 'ini: last active value, comments and CRLF skipped; set replaces the first and drops the rest, or adds' lc "
    [ \"\$(local_ini_get '$tmp/a.ini' port)\" = 27511 ] && [ \"\$(local_ini_get '$tmp/a.ini' name)\" = Old ] &&
    ! local_ini_get '$tmp/a.ini' none && local_ini_set '$tmp/a.ini' port 5 && local_ini_set '$tmp/a.ini' new x &&
    [ \"\$(grep -c '^port' '$tmp/a.ini')\" = 1 ] && grep -qx 'port=5' '$tmp/a.ini' && grep -qx 'new=x' '$tmp/a.ini' &&
    grep -qx '; port = 1' '$tmp/a.ini'"
check 'run values: an entry replaces its mod:key, others stay' lc '
    [ "$(local_coop_set_add "a/b:x=1,system/graphics:output_res=1x1" system/graphics:output_res=8x8)" = "a/b:x=1,system/graphics:output_res=8x8" ] &&
    [ "$(local_coop_set_add "" a:b=1)" = a:b=1 ]'
check 'shape: 2 players on 1920x1080 = halves (960 x 1000 with the title bar), the picture at that size' lc '
    s=$(local_coop_shape 1920 1080 2 1)
    grep -qx HOS_ASPECT=960:1000 <<<"$s" && grep -qx HOS_OUTPUT_RES=960x1000 <<<"$s" && grep -qx HOS_WINDOW_SIZE=960x1000 <<<"$s" &&
    grep -qx OUTPUT_SET=system/graphics:output_res=960x1000 <<<"$s"'
check 'shape: 4 players = quarters; Steam Deck 1280x800 two = 640x720; too small = none' lc '
    grep -qx HOS_OUTPUT_RES=960x456 <<<"$(local_coop_shape 1920 1080 4 4)" &&
    grep -qx HOS_ASPECT=960:460 <<<"$(local_coop_shape 1920 1080 4 4)" &&
    grep -qx HOS_WINDOW_SIZE=640x720 <<<"$(local_coop_shape 1280 800 2 2)" && [ -z "$(local_coop_shape 1280 800 4 1)" ]'
# A long xrandr (several outputs, hundreds of modes: more than one pipe write) under start.sh's set -euo pipefail.
mkdir -p "$tmp/xr"
{ echo '#!/usr/bin/env bash'; echo 'echo "Screen 0: minimum 8 x 8, current 4480 x 1440, maximum 32767 x 32767"'
  echo 'echo "DP-1 connected 1920x1080+0+0 (normal left inverted right x axis y axis) 527mm x 296mm"'
  echo 'for ((i = 0; i < 400; i++)); do echo "   $((800 + i))x600     60.00 +  59.94    50.00    30.00    29.97    25.00    24.00  "; done'
  echo 'echo "HDMI-1 connected primary 2560x1440+1920+0 (normal left inverted right x axis y axis) 597mm x 336mm"'
  echo 'for ((i = 0; i < 400; i++)); do echo "   $((800 + i))x700     60.00 +  59.94  "; done'
  echo 'echo "DP-2 disconnected (normal left inverted right x axis y axis)"'; } >"$tmp/xr/xrandr"
chmod +x "$tmp/xr/xrandr"
check 'screen: a long xrandr under set -euo pipefail: the primary output (not the first), no SIGPIPE loss' lc '
    set -euo pipefail; unset KIT_LOCAL_SCREEN; DISPLAY=:0 PATH='"$tmp/xr"':$PATH; s=$(local_coop_screen); [[ $s == "2560 1440" ]]'
sed -i 's/ primary / /' "$tmp/xr/xrandr"
check 'screen: no primary output: the first connected one' lc '
    set -euo pipefail; unset KIT_LOCAL_SCREEN; DISPLAY=:0 PATH='"$tmp/xr"':$PATH; s=$(local_coop_screen); [[ $s == "1920 1080" ]]'
check 'screen: none without X or xrandr (each game its own size)' lc 'unset KIT_LOCAL_SCREEN DISPLAY; ! local_coop_screen'

# --- player 2's profile, mods and files ---------------------------------------------------------------------------------
pB=$SQUADALA_HOME/profileB
mkdir -p "$pB/mods/old-mod" "$pB/squadala"
printf 'name = Zelda\ncolor = 255,0,0\nport = 1\n' >"$pB/squadala/coop.ini"
printf 'LICHII_COOP_PAD=3\n' >"$pB/squadala/coop-player.ini"
check 'profile 2: made (profile.json named, settings, trust, mods mirrored as hard links)' lc '
    local_coop_profile "$SQUADALA_PROFILE" "$SQUADALA_HOME/profileB" 2 python3 &&
    local_coop_player_files "$SQUADALA_HOME/profileB" 2 27561 pw &&
    grep -q "\"name\": \"Squadala player 2\"" "$SQUADALA_HOME/profileB/profile.json" &&
    grep -q oot.nup "$SQUADALA_HOME/profileB/profile.json" && [ -f "$SQUADALA_HOME/profileB/settings/settings.toml" ] &&
    [ -f "$SQUADALA_HOME/profileB/trust.json" ] &&
    [ "$(stat -c %i "$SQUADALA_HOME/profileB/mods/coop-puppet/sub/model.bin")" = "$(stat -c %i "$SQUADALA_PROFILE/mods/coop-puppet/sub/model.bin")" ] &&
    [ -f "$SQUADALA_HOME/profileB/mods/seed.lsmod" ]'
check 'profile 2: _ folders and top files not mirrored, a mod player 1 has not is gone, no sync leftovers' bash -c '
    [ ! -e "$1/mods/_coop-puppet.new" ] && [ ! -e "$1/mods/coop-mods.settings.json" ] && [ ! -e "$1/mods/old-mod" ] &&
    ! ls -d "$1"/mods/_squadala-sync-* 2>/dev/null' _ "$pB"
check 'player 2 files: coop.ini = the session with the name and colour kept; its pad kept; keyboard off; kit; key' bash -c '
    grep -qx "server = 127.0.0.1" "$1/coop.ini" && grep -qx "port = 27561" "$1/coop.ini" && grep -qx "password = pw" "$1/coop.ini" &&
    grep -qx "name = Zelda" "$1/coop.ini" && grep -qx "color = 255,0,0" "$1/coop.ini" && [ "$(grep -c ^port "$1/coop.ini")" = 1 ] &&
    grep -qx LICHII_COOP_PAD=3 "$1/coop-player.ini" && grep -qx LICHII_COOP_KEYBOARD=off "$1/coop-player.ini" &&
    [ "$(cat "$1/coop-kit.txt")" = "$2" ] && [ "$(wc -c <"$1/player-key.txt")" -ge 32 ]' _ "$pB/squadala" "$KIT/data"
key=$(cat "$pB/squadala/player-key.txt")
ino=$(stat -c %i "$pB/mods/coop-puppet/sub/model.bin")
sleep 1.1; printf 'pack2' >"$SQUADALA_HOME/profile/mods/coop-puppet/sub/new.bin"
check 'profile 2 again: the key stays; a changed pack is mirrored again; the same one is left' lc '
    local_coop_profile "$SQUADALA_PROFILE" "$SQUADALA_HOME/profileB" 2 python3 &&
    local_coop_player_files "$SQUADALA_HOME/profileB" 2 27562 pw2 && [ -f "$SQUADALA_HOME/profileB/mods/coop-puppet/sub/new.bin" ]' &&
    check 'profile 2 again: player-key.txt kept' [ "$(cat "$pB/squadala/player-key.txt")" = "$key" ]
check 'a new player gets pad N' lc 'local_coop_player_files "$SQUADALA_HOME/profileC" 3 1 p && grep -qx LICHII_COOP_PAD=3 "$SQUADALA_HOME/profileC/squadala/coop-player.ini"'

# --- whole starts with the fake program -------------------------------------------------------------------------------
start() {  # start N [VAR=VALUE ...]: local_coop_start N; its output in $tmp/out, its code in $tmp/code
    rm -f "$FAKE_DIR"/*
    local n=$1; shift
    env "$@" bash -c '. "$1/scripts/lib.sh"; . "$1/scripts/local-coop.sh"; local_coop_start "$2"; echo $? >"$3/code"' \
        _ "$src" "$n" "$tmp" >"$tmp/out" 2>&1
}
start 3 LONGSHOT_SET='a/b:x=1,system/graphics:output_res=1x1' OOT_COOP_RESTART_LOOP=1 HOS_WINDOW_TITLE='Squadala! v9' LICHII_COOP_PAD=7
check 'start 3: code 0, three games, game 1 first' bash -c '[ "$(cat "$1/code")" = 0 ] && [ "$(sed -n 2p "$2/order")" = profile ] &&
    [ "$(grep -c profile "$2/order")" = 3 ] && [ "$(awk "NR==1" "$2/order")" \< "$(awk "NR==3" "$2/order")" ]' _ "$tmp" "$FAKE_DIR" ||
    { cat "$tmp/out"; }
check 'start 3: game 1 hosts on 127.0.0.1 (port:password), pad 1 + keyboard, windowed, no restart loop' bash -c '
    port=$(sed -n "s/^port = //p" "$2/profileB/squadala/coop.ini"); pw=$(sed -n "s/^password = //p" "$2/profileB/squadala/coop.ini")
    grep -qx "OOT_COOP_LOCAL_HOST=$port:$pw" "$1/profile.env" && grep -qx LICHII_COOP_PAD=1 "$1/profile.env" &&
    grep -qx LICHII_COOP_KEYBOARD=focus "$1/profile.env" && grep -qx HOS_FULLSCREEN=0 "$1/profile.env" &&
    ! grep -q OOT_COOP_RESTART_LOOP "$1/profile.env" && ! grep -q LONGSHOT_SET "$1/profile.env" &&
    [ "$port" -ge 27560 ] && [ ${#pw} -eq 24 ] && grep -qx "port = $port" "$2/profileC/squadala/coop.ini"' _ "$FAKE_DIR" "$SQUADALA_HOME"
check 'start 3: games 2-3 have no host, pad or keyboard switch (their coop-player.ini), titles per player' bash -c '
    for p in profileB profileC; do ! grep -qE "OOT_COOP_LOCAL_HOST|LICHII_COOP_PAD|LICHII_COOP_KEYBOARD|OOT_COOP_RESTART_LOOP" "$1/$p.env" || exit 1; done
    grep -qx "HOS_WINDOW_TITLE=Squadala! v9 - player 1" "$1/profile.env" && grep -qx "HOS_WINDOW_TITLE=Squadala! v9 - player 3" "$1/profileC.env"' _ "$FAKE_DIR"
check 'start 3: run values as --set (the list kept, its output_res the quarter, title waits, windowed; mouse camera off from game 2)' bash -c '
    a=$(tr "\n" " " <"$1/profile.args"); b=$(tr "\n" " " <"$1/profileB.args")
    [[ $a == "play --profile $2/profile "* && $a == *"--set a/b:x=1 "* && $a == *"--set system/graphics:output_res=960x456 "* &&
       $a != *output_res=1x1* && $a == *"--set system/skip-title:skip_title_screen=0 "* && $a == *"--set system/graphics:fullscreen=0 "* &&
       $a == *"--output user "* && $a != *mouse_camera* && $b == *"--set system/controls:mouse_camera=2 "* && $b != *frame_rate_cap* ]]' _ "$FAKE_DIR" "$SQUADALA_HOME"
check 'start 3: shape switches, the cache, the program folder; the game logs in data/logs' bash -c '
    grep -qx HOS_ASPECT=960:460 "$1/profileC.env" && grep -qx HOS_WINDOW_SIZE=960x460 "$1/profileC.env" &&
    grep -qx "LONGSHOT_CACHE=$3" "$1/profileB.env" && [ "$(cat "$1/profileB.cwd")" = "$2" ] &&
    grep -q "the game of profileB" "$4/game-output-player2.log"' _ "$FAKE_DIR" "${prog%/*}" "$SQUADALA_CACHE" "$KIT/data/logs"
check 'start 3: voice off in games 2-3 only; LONGSHOT_KEEP = each game'"'"'s --set list, LONGSHOT_KEEP_BASE from its settings.toml' bash -c '
    ! grep -q LICHII_COOP_VOICE "$1/profile.env" && grep -qx LICHII_COOP_VOICE=off "$1/profileB.env" && grep -qx LICHII_COOP_VOICE=off "$1/profileC.env" &&
    for p in profile profileB profileC; do
        k=$(sed -n "s/^LONGSHOT_KEEP=//p" "$1/$p.env"); s=$(sed -n "/^--set$/{n;p}" "$1/$p.args" | paste -sd, -)
        [[ -n $k && $k == "$s" ]] || exit 1
    done
    grep -q "^LONGSHOT_KEEP=.*system/controls:mouse_camera=2" "$1/profileB.env" &&
    k=$(sed -n "s/^LONGSHOT_KEEP=//p" "$1/profile.env" | sed "s/=[^,]*//g"); b=$(sed -n "s/^LONGSHOT_KEEP_BASE=//p" "$1/profile.env")
    [[ $b == *"a/b:x=,"* && $b == *"system/graphics:output_res=,"* && "$(sed "s/=[^,]*//g" <<<"$b")" == "$k" ]]' _ "$FAKE_DIR"
check 'start 3 without X: no SDL_VIDEODRIVER (nothing placed), the reason said once, the phase 1 sizes' bash -c '
    ! grep -q SDL_VIDEODRIVER "$1"/profile*.env && [ "$(grep -c "no X display (DISPLAY is not set)" "$2/out")" = 1 ] &&
    grep -q "screen 1920x1080: each window opens at its part" "$2/out"' _ "$FAKE_DIR" "$tmp"
check 'start 3: instances.txt in the module home lists players 2-3' bash -c '
    [ "$(cat "$1/squadala/local-players/instances.txt")" = "$(printf "2=%s\n3=%s" "$2/profileB" "$2/profileC")" ]' _ "${prog%/*}" "$SQUADALA_HOME"
check 'start 3: each close said; local-coop.log kept' bash -c 'grep -q "game 1 closed (code 0): the session ended" "$1/out" &&
    grep -q "game 3 closed" "$1/out" && grep -q "3 games on this PC" "$2/local-coop.log"' _ "$tmp" "$KIT/data/logs"
start 2 FAKE_DIE=profile
check 'game 1 dies at its start: code 1, no other game started, its log named' bash -c '[ "$(cat "$1/code")" = 1 ] && [ ! -e "$2/profileB.args" ] &&
    grep -q "no other game was started" "$1/out" && grep -q "game-output-player1.log" "$1/out"' _ "$tmp" "$FAKE_DIR"
printf 'local_fps = 30\n' >"$KIT/data/coop-options.ini"
start 2 KIT_LOCAL_SCREEN= FAKE_DIE=profileB LICHII_COOP_COLOR=1,2,3
check 'local_fps 30: game 1 HOS_FPS_MAX=30, game 2 frame_rate_cap=-1; its colour to game 1 only; no screen: no shape' bash -c '
    grep -qx HOS_FPS_MAX=30 "$1/profile.env" && grep -qx -- "system/graphics:frame_rate_cap=-1" "$1/profileB.args" &&
    grep -qx LICHII_COOP_COLOR=1,2,3 "$1/profile.env" && ! grep -q LICHII_COOP_COLOR "$1/profileB.env" &&
    ! grep -q HOS_ASPECT "$1/profile.env" && ! grep -q output_res "$1/profile.args"' _ "$FAKE_DIR"
check 'a game 2 that closes at once: its code and log said, game 1 plays on (code 0)' bash -c '[ "$(cat "$1/code")" = 0 ] &&
    grep -q "game 2 closed (code 3). Its log: .*game-output-player2.log" "$1/out"' _ "$tmp"

start 2 FAKE_EXIT=profile:2
check 'game 1 ends with its own code 2: code 2, game 2 had started, the session end said' bash -c '[ "$(cat "$1/code")" = 2 ] &&
    grep -q "game 1 closed (code 2): the session ended" "$1/out" && [ -e "$2/profileB.args" ]' _ "$tmp" "$FAKE_DIR"
check 'game 1 code 2: LOCAL_COOP_SOLO stays empty (start.sh opens no extra solo game)' lc '
    export FAKE_EXIT=profile:2; LOCAL_COOP_SOLO=x; c=0; local_coop_start 2 >/dev/null 2>&1 || c=$?; ((c == 2)) && [[ -z $LOCAL_COOP_SOLO ]]'
check 'no python3: LOCAL_COOP_SOLO=1, no game started, the reason said' lc '
    command() { [[ ${2-} == python3 ]] && return 1; builtin command "$@"; }
    rm -f "$FAKE_DIR"/*; local_coop_start 2 >"$FAKE_DIR/out" 2>&1 || true; grep -q "needs Python 3" "$FAKE_DIR/out" &&
    [[ $LOCAL_COOP_SOLO == 1 ]] && [[ ! -e $FAKE_DIR/profile.args ]]'
# --- phase 2: layouts and monitors (a fake monitor list: KIT_LOCAL_MONITORS; no X, so no placer runs) -------------------
two='[{"name":"DP-1","x":0,"y":0,"w":1920,"h":1080,"primary":true,"work":[0,0,1920,1040]},{"name":"HDMI-1","x":1920,"y":0,"w":2560,"h":1440}]'
one='[{"name":"eDP-1","x":0,"y":0,"w":1920,"h":1080,"primary":true,"work":[0,0,1920,1040]}]'
printf 'local_layout = monitors\n' >"$KIT/data/coop-options.ini"
start 2 KIT_LOCAL_MONITORS="$two"
check 'monitors, 2 monitors: each game placed (SDL_VIDEODRIVER=x11), full screen picture of its monitor, the plan said and logged' bash -c '
    [ "$(cat "$2/code")" = 0 ] && grep -qx SDL_VIDEODRIVER=x11 "$1/profile.env" && grep -qx SDL_VIDEODRIVER=x11 "$1/profileB.env" &&
    grep -qx HOS_ASPECT=1920:1080 "$1/profile.env" && grep -qx HOS_ASPECT=2560:1440 "$1/profileB.env" &&
    grep -qx -- "system/graphics:output_res=2560x1440" "$1/profileB.args" && grep -qx HOS_WINDOW_SIZE=2544x1401 "$1/profileB.env" &&
    grep -q "player 2: monitor 2 (2560x1440, HDMI-1), full screen" "$2/out" && grep -q "Local co-op layout: monitors, 2 monitor(s)" "$3/local-coop.log" &&
    [ -f "$3/local-place-plan.json" ]' _ "$FAKE_DIR" "$tmp" "$KIT/data/logs" || cat "$tmp/out"
printf 'local_layout = quarters\n' >"$KIT/data/coop-options.ini"
start 4 KIT_LOCAL_MONITORS="$one"
check 'quarters, 1 monitor, 4 players: four quarters of the work area (less the frame), all placed' bash -c '
    for p in profile profileB profileC profileD; do grep -qx SDL_VIDEODRIVER=x11 "$1/$p.env" && grep -qx HOS_ASPECT=944:481 "$1/$p.env" || exit 1; done
    grep -q "player 4: monitor 1 (1920x1080, eDP-1), at 960,520 960x520" "$2/out"' _ "$FAKE_DIR" "$tmp"
printf 'local_layout = monitors\nlocal_monitors = DP-9, HDMI-1\nlocal_full = window\n' >"$KIT/data/coop-options.ini"
start 2 KIT_LOCAL_MONITORS="$two"
check 'a monitor unplugged since the setup: said as a Problem, player 1 on another; local_full window: a window filling it' bash -c '
    grep -q "Problem: Player 1'"'"'s monitor DP-9 (local_monitors) is not connected" "$1/out" &&
    grep -q "player 1: monitor 1 (1920x1080, DP-1), at 0,0 1920x1040" "$1/out" && grep -q "player 2: monitor 2 (2560x1440, HDMI-1), full screen" "$1/out"' _ "$tmp"
printf 'local_layout = free\n' >"$KIT/data/coop-options.ini"
start 2 KIT_LOCAL_MONITORS="$one"
check 'free: nothing placed, no shape, no SDL_VIDEODRIVER; F11 said' bash -c '
    ! grep -qE "SDL_VIDEODRIVER|HOS_ASPECT" "$1"/profile*.env && grep -q F11 "$2/out"' _ "$FAKE_DIR" "$tmp"
rm -f "$KIT/data/coop-options.ini"
start 2 KIT_LOCAL_SCREEN= WAYLAND_DISPLAY=wayland-0
check 'a Wayland session without X: one line says so (no "no xrandr" line), nothing placed, the games start' bash -c '
    [ "$(cat "$1/code")" = 0 ] && [ "$(grep -c "Wayland session without X" "$1/out")" = 1 ] && ! grep -q "no xrandr" "$1/out" &&
    ! grep -q SDL_VIDEODRIVER "$2/profileB.env"' _ "$tmp" "$FAKE_DIR"
check 'solo / Host / Join: loading local-coop.sh sets no new variable; start.sh never calls local_place.py' bash -c '
    env -i PATH="$PATH" bash -c ". \"\$1/scripts/lib.sh\" >/dev/null 2>&1; . \"\$1/scripts/local-coop.sh\"; [ -z \"\$(declare -p SDL_VIDEODRIVER LICHII_COOP_VOICE LONGSHOT_KEEP LONGSHOT_KEEP_BASE 2>/dev/null)\" ]" _ "$1" &&
    ! grep -q local_place "$1/scripts/start.sh" && [ "$(grep -cE "LOCAL_COOP_PLACE\" (plan|place) " "$1/scripts/local-coop.sh")" = 2 ]' _ "$src"
check 'python test: local_place_test.py passes (the plan math = the Windows rows)' python3 -I -B "$here/local_place_test.py"
check 'start.sh: the solo fall-back follows LOCAL_COOP_SOLO, not an exit code' bash -c '
    grep -qF "if [[ -z \$LOCAL_COOP_SOLO ]]; then" "$1" && ! grep -q "code != 2" "$1"' _ "$src/scripts/start.sh"

# --- the start files --------------------------------------------------------------------------------------------------
mkdir -p "$tmp/top"
cp "$src/start-squadala-local-coop.sh" "$tmp/top/"
printf '#!/bin/sh\necho "players=$OOT_COOP_LOCAL_PLAYERS args=$*"\n' >"$tmp/top/start-squadala.sh"
check 'start-squadala-local-coop.sh 3 --no-update: 3 players, the rest goes on' bash -c '[ "$(sh "$1/start-squadala-local-coop.sh" 3 --no-update </dev/null)" = "players=3 args=--no-update" ]' _ "$tmp/top"
check 'start-squadala-local-coop.sh without a terminal: 2 players, no question' bash -c '[ "$(sh "$1/start-squadala-local-coop.sh" </dev/null)" = "players=2 args=" ]' _ "$tmp/top"
check 'start.sh: local co-op only when asked (local_coop_wanted), Game Mode said, exported KIT_START; solo unchanged after it' bash -c '
    grep -q "if local_n=\$(local_coop_wanted); then" "$1" && grep -q "local_coop_gamescope" "$1" &&
    grep -q "export OOT_COOP_RESTART_LOOP=1" "$1" && grep -q "kit_run_game \"\$SQUADALA_PROGRAM\" play --profile \"\$SQUADALA_PROFILE\" --output user" "$1"' _ "$src/scripts/start.sh"

echo
if ((failed)); then echo "$failed FAILED"; exit 1; fi
echo 'all passed'
