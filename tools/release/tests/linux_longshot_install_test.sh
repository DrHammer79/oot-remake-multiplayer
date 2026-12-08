#!/usr/bin/env bash
# Tests for installing Squadala onto the player's Longshot 4 on Linux (tools/release/kit/linux-longshot/scripts/
# longshot-install.sh, and start.sh's way through it), on a fake Longshot, a fake kit and stand-in programs. No network,
# no game.
#   bash tools/release/tests/linux_longshot_install_test.sh
set -u
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
release=$(dirname "$here")
scripts=$release/kit/linux-longshot/scripts
tmp=$(mktemp -d "${TMPDIR:-/tmp}/oot-coop-install-test-XXXXXX")
trap '[ -n "${KEEP_TMP-}" ] || rm -rf "$tmp"' EXIT
root="$tmp/a player"   # (a space in the path)
kit="$root/kit"
export HOME="$root/home" KIT=$kit OOT_COOP_FETCH_LOCAL=1 KIT_FETCH_WAIT=0 OOT_COOP_TEST_FREE_KB=1
unset XDG_DATA_HOME XDG_CACHE_HOME SQUADALA_HOME
mkdir -p "$HOME" "$kit/scripts" "$kit/data/longshot" "$root/release"
. "$scripts/lib.sh"
. "$scripts/longshot-find.sh"
. "$scripts/longshot-install.sh"
failed=0
check() {  # check "what" command...
    local what=$1
    shift
    if "$@"; then echo "ok   $what"; else echo "FAIL $what"; failed=$((failed + 1)); fi
}
eq() { [[ $1 == "$2" ]] || { echo "     got:  $1"; echo "     want: $2"; return 1; }; }
has() { [[ $1 == *"$2"* ]] || { echo "     got: $1"; return 1; }; }
tree() { find "$1" -printf '%p|%y|%s|%T@\n' | LC_ALL=C sort; }

check 'JSON: a quote and a backslash come back as written' bash -c '
    . "$1/lib.sh"; t="a \"b\" c\\d"
    printf "{\"k\": \"%s\"}\n" "$(json_esc "$t")" >"$2"
    [[ $(json_flat_get "$(json_flat "$2")" k) == "$t" && $(json_str "$2" k) == "$t" ]]' _ "$scripts" "$tmp/esc.json"

# --- The player's Longshot: a launcher install with a played profile ------------------------------------------------
data=$HOME/.local/share/longshot
theirs=$data/versions/4.0.0
mkdir -p "$theirs" "$data/profiles/default/saves/save/acct" "$data/profiles/default/settings" "$data/profiles/default/mods"
cat >"$theirs/Longshot" <<'STUB'
#!/usr/bin/env bash
printf '{\n  "build": {\n    "folder": "/nowhere"\n  },\n  "platform": "linux-x64"\n}\n'
STUB
chmod +x "$theirs/Longshot"
base_sha=$(sha256_of "$theirs/Longshot")
printf '{"v":1,"version":"v4.0.0","platform":"linux-x64","full":{"name":"x","size":1,"sha256":"%s"},"program":"Longshot"}\n' \
    "$base_sha" >"$theirs/longshot_release.json"
game="$root/my games/oot.nup"
mkdir -p "$(dirname "$game")" && echo nup >"$game"
printf '{"v":1,"name":"p","last_played":"2026-12-01T00:00:00Z","language":"en","upscalers":["fsr3"],"game":"%s"}\n' \
    "$game" >"$data/profiles/default/profile.json"
echo theirs >"$data/profiles/default/saves/save/acct/slot_1"
echo s >"$data/profiles/default/settings/video.txt"
echo m >"$data/profiles/default/mods/a-mod.txt"

# --- Our release and kit --------------------------------------------------------------------------------------------
ours="$root/release/squadala-builder-1.0-linux-x64"
cat >"$ours" <<'STUB'
#!/usr/bin/env bash
dir=$(cd "$(dirname "$0")" && pwd)
printf '%s | cache=%s\n' "$*" "${LONGSHOT_CACHE-}" >>"$dir/calls.txt"
case $1 in
    info) [[ -n ${FAKE_FAIL_INFO-} ]] && exit 3; printf '{\n  "build": {\n    "folder": "%s/builds/sq"\n  },\n  "platform": "linux-x64"\n}\n' "$dir" ;;
    build) [[ -f $dir/fail-build ]] && exit 7; mkdir -p "$dir/builds/sq/logs" ;;
esac
exit 0
STUB
write_list() {  # the release's list for the program at $ours
    printf '{\n "decode": ["-d", "--long=31"],\n "longshot": {"commit": "c", "tag": "v4.0.0"},\n "platforms": {"linux-x64": {"deltas": {%s}, "full": {"name": "%s", "sha256": "%s", "size": %s}, "program": "Longshot"}},\n "url": "%s/",\n "v": 1,\n "version": "1.0"\n}\n' \
        "${1-}" "${ours##*/}" "$(sha256_of "$ours")" "$(stat -c %s "$ours")" "$root/release" >"$kit/scripts/squadala-builders.json"
}
# (their program is a base of the list either way; with no zstd on this PC the whole file is downloaded)
delta=$(printf '"%s": {"base": "v4.0.0", "name": "d.zst", "sha256": "%s", "size": 1}' "$base_sha" "$base_sha")
if command -v zstd >/dev/null 2>&1; then
    zstd -q -f --long=31 --patch-from="$theirs/Longshot" "$ours" -o "$root/release/d.zst"
    delta=$(printf '"%s": {"base": "v4.0.0", "name": "d.zst", "sha256": "%s", "size": %s}' \
        "$base_sha" "$(sha256_of "$root/release/d.zst")" "$(stat -c %s "$root/release/d.zst")")
fi
write_list "$delta"
cp "$scripts"/*.sh "$scripts/problem_report.py" "$kit/scripts/"
cp "$release/kit/coop.ini.template" "$kit/scripts/"
cp "$release/kit/coop-options.ini" "$kit/data/"
echo module >"$kit/data/longshot/hookshot_coop.so"
echo tag=x >"$kit/data/longshot/PIN"
echo 1.0 >"$kit/VERSION.txt"

sq=$HOME/.local/share/squadala
ver=$sq/longshot-4.0.0
inst() { squadala_install "$kit" "$@" </dev/null 2>&1; }
before=$(tree "$data")

# --- First install --------------------------------------------------------------------------------------------------
check 'a list with a Linux program is read' squadala_builders "$kit/scripts/squadala-builders.json"
out=$(inst); code=$?
check 'install succeeds' eq "$code" 0
((code == 0)) || printf '%s\n' "$out"
check 'it says their Longshot is not changed' has "$out" 'Your Longshot is not changed.'
check 'our program is the released file' eq "$(sha256_of "$ver/Longshot")" "$(sha256_of "$ours")"
! command -v zstd >/dev/null 2>&1 || check 'made from their program by the delta' has "$out" 'made from your Longshot v4.0.0'
check 'the module, its coop.ini and the kit pointer' bash -c '
    [[ -f $1/hookshot_coop.so && -f $1/coop-options.ini && $(cat "$1/coop-kit.txt") == "$2/data" ]] &&
    grep -qx "# server =.*" "$1/coop.ini"' _ "$ver/squadala" "$kit"
check 'the build runs with their cache and our profile' has "$(cat "$ver/calls.txt")" \
    "build --profile $sq/profile --game $game --output user | cache=$HOME/.cache/longshot/longshot-builder"
check 'their saves and settings copied once, no mods' bash -c '
    [[ $(cat "$1/saves/save/acct/slot_1") == theirs && -f $1/settings/video.txt && ! -e $1/mods ]]' _ "$sq/profile"
check 'our profile: their language and upscaler' eq \
    "$(json_flat_get "$(json_flat "$sq/profile/profile.json")" language) $(json_flat_get "$(json_flat "$sq/profile/profile.json")" upscalers/0)" 'en fsr3'
check 'install.json names the game folder' eq "$(squadala_install_get game_dir)" "$ver/builds/sq"
check 'nothing written under their Longshot' eq "$(tree "$data")" "$before"

# --- The next start, then an update whose build fails ---------------------------------------------------------------
echo mine >"$sq/profile/saves/save/acct/slot_1"
out=$(inst); code=$?
check 'second start: succeeds, no update said, no download' bash -c '[[ $1 == 0 && $2 != *Updating* && $2 != *Downloading* ]]' _ "$code" "$out"
check 'second start: the Squadala save is kept' eq "$(cat "$sq/profile/saves/save/acct/slot_1")" mine
old_sha=$(sha256_of "$ver/Longshot")
echo '# newer' >>"$ours"
write_list
touch "$ver/fail-build"
out=$(inst); code=$?
check 'a failed build fails the install and keeps the program before' bash -c '[[ $1 == 1 && $2 == *"did not finish (code 7)"* ]]' _ "$code" "$out"
check 'the program before is kept' eq "$(sha256_of "$ver/Longshot.previous")" "$old_sha"
rm "$ver/fail-build"
out=$(inst --repair); code=$?
check 'the retry builds, removes it and checks the game folder' bash -c '[[ $1 == 0 && ! -e $2/Longshot.previous ]] && grep -q "^verify --profile .* --repair" "$2/calls.txt"' _ "$code" "$ver"

# --- A shader preparation that stopped: tried once more per failed key (squadala_shader_retry; Windows: Get-SquadalaShaderRetry) ---
gd=$ver/builds/sq
note=$gd/cache/longshot_prepare_failed_key.txt
mkdir -p "$gd/cache"
out=$(inst); code=$?
check 'shaders: nothing stopped, nothing said, no key kept' bash -c '[[ $1 == 0 && $2 != *shaders:* && $2 != *"shader preparation"* ]]' _ "$code" "$out"
echo 'key-one' >"$note"; : >"$gd/cache/longshot_prepare_skipped"
out=$(SQUADALA_RESTART=1 inst); code=$?
check 'shaders: on a restart from the game the note is kept and the next start is promised' bash -c '[[ $1 == 0 && $2 == *"not on a restart"* && -f $3 ]]' _ "$code" "$out" "$note"
out=$(inst); code=$?
check 'shaders: one retry: said before, the note removed, the key kept, said after (the stand-in build leaves the mark)' bash -c '[[ $1 == 0 && $2 == *"stopped (nothing moved"* && $2 == *"Preparing the shaders once more"* && $2 == *"stopped again"* && ! -f $3 ]]' _ "$code" "$out" "$note"
check 'shaders: the key is in install.json' eq "$(squadala_install_get shader_retry)" key-one
check 'shaders: the other install.json keys are still there' bash -c '[[ -n $1 && -n $2 ]]' _ "$(squadala_install_get game_dir)" "$(squadala_install_get program_sha256)"
echo 'key-one' >"$note"
out=$(inst); code=$?
check 'shaders: the same key again: said, left, not removed (no loop), the start goes on' bash -c '[[ $1 == 0 && $2 == *"not again"* && $2 != *"Preparing the shaders once more"* && -f $3 ]]' _ "$code" "$out" "$note"
echo 'key-two' >"$note"
out=$(inst); code=$?
check 'shaders: a new key is tried once' bash -c '[[ $1 == 0 && $2 == *"Preparing the shaders once more"* && ! -f $3 ]]' _ "$code" "$out" "$note"
check 'shaders: the new key is kept' eq "$(squadala_install_get shader_retry)" key-two
rm -f "$gd/cache/longshot_prepare_skipped"
echo 'key-three' >"$note"
out=$(inst); code=$?
check 'shaders: a run that gets to its end (no mark, no note after the build): prepared again' bash -c '[[ $1 == 0 && $2 == *"prepared again"* ]]' _ "$code" "$out"
rm -f "$note"; : >"$gd/cache/longshot_prepare_skipped"
out=$(inst); code=$?
check 'shaders: a mark with no note: the builder prepares in this build, nothing removed' bash -c '[[ $1 == 0 && $2 == *"Longshot prepares them again"* && -f $3 ]]' _ "$code" "$out" "$gd/cache/longshot_prepare_skipped"
rm -f "$gd/cache/longshot_prepare_skipped"
echo 'key-four' >"$note"; touch "$ver/fail-build"
out=$(inst); code=$?
check 'shaders: a build that fails after the retry: said it is tried at the next start, the install fails as before' bash -c '[[ $1 == 1 && $2 == *"tried once more at the next start"* ]]' _ "$code" "$out"
rm -f "$ver/fail-build" "$note"

# --- Saves: a 0.13 game in the kit comes first (a second PC user: a fresh Squadala home) ----------------------------
mkdir -p "$kit/data/game/user/save/acct" "$kit/data/game/user/save/acct-coop"
echo v3 >"$kit/data/game/user/save/acct/slot_1"
echo guest >"$kit/data/game/user/save/acct-coop/slot_1"
export SQUADALA_HOME="$root/second home"
out=$(inst); code=$?
check 'the 0.13 saves are taken before Longshot'\''s, not the guest folder' bash -c '
    [[ $1 == 0 && $(cat "$2/saves/save/acct/slot_1") == v3 && ! -e $2/saves/save/acct-coop ]]' _ "$code" "$SQUADALA_HOME/profile"
export SQUADALA_HOME="$root/third home"
out=$(FAKE_FAIL_INFO=1 inst); code=$?
check 'a program that does not say its game folder after the build: said, the start goes on' bash -c '[[ $1 == 0 && $2 == *"did not say where it built the game"* ]]' _ "$code" "$out"
out=$(inst); code=$?
check 'the next start gets the folder' eq "$(squadala_install_get game_dir)" "$SQUADALA_HOME/longshot-4.0.0/builds/sq"
unset SQUADALA_HOME

# --- The profile's game file gone (moved, or a reinstall that kept the profile): said, the next source asked (the kit's
# game-files.txt here; a terminal asks), the new place stored in the profile, the next start takes it ---
moved="$root/moved games/oot.nup"
mkdir -p "$(dirname "$moved")" && echo nup >"$moved"
mv "$game" "$game.gone"
printf '%s\n' "$moved" >"$kit/data/game-files.txt"
out=$(inst); code=$?
check 'dead game path: said, built from the new file' bash -c '[[ $1 == 0 && $2 == *"is not at $3 any more"* && $(grep "^build " "$5" | tail -n1) == *"--game $4 --output"* ]]' _ "$code" "$out" "$game" "$moved" "$ver/calls.txt"
((code == 0)) || printf '%s\n' "$out"
check 'dead game path: the new place stored in the profile' eq "$(json_str "$sq/profile/profile.json" game)" "$moved"
check 'dead game path: the rest of the profile kept' eq "$(json_flat_get "$(json_flat "$sq/profile/profile.json")" language) $(json_flat_get "$(json_flat "$sq/profile/profile.json")" name)" 'en Squadala'
rm "$kit/data/game-files.txt"
out=$(inst); code=$?
check 'dead game path: the next start takes the stored file and says nothing of it' bash -c '[[ $1 == 0 && $2 != *"any more"* && $(grep "^build " "$4" | tail -n1) == *"--game $3 --output"* ]]' _ "$code" "$out" "$moved" "$ver/calls.txt"
mv "$game.gone" "$game"
mkdir -p "$tmp/pg" && printf '{\n  "v": 1,\n  "mods": [{"id": "x"}]\n}\n' >"$tmp/pg/profile.json"
squadala_set_profile_game "$tmp/pg" '/a "b"/g.nup'
check 'set game: put first when the profile had none, every other byte kept' eq "$(cat "$tmp/pg/profile.json")" "$(printf '{"game": "/a \\"b\\"/g.nup", \n  "v": 1,\n  "mods": [{"id": "x"}]\n}')"

# --- The kit's own zstd ----------------------------------------------------------------------------------------------
printf '#!/bin/sh\n' >"$kit/scripts/zstd"
check 'the kit'\''s zstd comes before the system'\''s, also when the unzip dropped its executable bit' eq "$(KIT=$kit squadala_zstd)" "$kit/scripts/zstd"
rm "$kit/scripts/zstd"

# --- A list with no Linux program ------------------------------------------------------------------------------------
printf '{"v": 1, "platforms": {"windows-x64": {"full": {"sha256": "x"}}}}\n' >"$tmp/win.json"
check 'a list without linux-x64 is not for this kit' bash -c '. "$1/lib.sh"; . "$1/longshot-install.sh"; ! squadala_builders "$2"' _ "$scripts" "$tmp/win.json"

# --- start.sh and the log zip (Linux only: start.sh refuses anything else) ------------------------------------------
if [[ $(uname -s) == Linux && $(id -u) != 0 ]]; then
    : >"$ver/calls.txt"
    OOT_COOP_NO_SHORTCUT=1 OOT_COOP_PROBLEM_ADDRESS_LOOKUP=off bash "$kit/scripts/start.sh" --no-update </dev/null >"$tmp/start.out" 2>&1
    code=$?
    check 'start.sh: builds, then plays our profile' bash -c '[[ $1 == 0 ]] && grep -q "^play --profile .*/squadala/profile --output user" "$2"' _ "$code" "$ver/calls.txt"
    ((code == 0)) || cat "$tmp/start.out"
    echo 'coop: a line' >"$ver/builds/sq/logs/longshot_log.txt"
    mkdir -p "$kit/data/game" && echo 'coop: another game' >"$kit/data/game/longshot_log.txt"
    bash "$kit/scripts/collect-logs.sh" </dev/null >"$tmp/logs.out" 2>&1
    zip=$(ls "$kit"/coop-logs-*.zip 2>/dev/null | head -n1)
    list=$(python3 -c 'import sys, zipfile; print("\n".join(zipfile.ZipFile(sys.argv[1]).namelist()))' "$zip")
    check 'the log zip has Squadala'\''s game log and coop.ini' bash -c 'grep -qx game/logs/longshot_log.txt <<<"$1" && grep -qx game/coop.ini <<<"$1"' _ "$list"
    check 'the log zip also has the other game folder'\''s log' grep -qx game/other-2/longshot_log.txt <<<"$list"
    check 'problem reports find the same game folder (lib.sh'\''s squadala_home)' eq "$(python3 -c '
import sys; sys.path.insert(0, sys.argv[1] + "/scripts"); import problem_report as pr
print(pr.Kit(__import__("pathlib").Path(sys.argv[1])).squadala_game())' "$kit")" "$ver/builds/sq"
fi

((failed == 0)) || { echo "$failed failed"; exit 1; }
echo 'All passed.'
