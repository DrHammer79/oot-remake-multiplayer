#!/usr/bin/env bash
# flake.nix's two starts (nix run .  and  nix run .#local-coop) on a made-up kit: the right file, every argument, the
# folder, the exit code; and one plain line where there is no kit. Needs nix (.github/workflows/nix-flake.yml).
#   bash tools/release/tests/nix_start_test.sh
set -uo pipefail
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)
failed=0
check() { local what=$1; shift; if "$@"; then echo "ok   $what"; else echo "FAIL $what"; failed=$((failed + 1)); fi; }
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
kit="$tmp/my kit"
mkdir -p "$kit" "$tmp/empty"
printf '#!/bin/sh\necho "one|$PWD|$#|$1|$2|${SQUADALA_LAUNCH_PREFIX:+prefix}"\nexit 7\n' >"$kit/start-squadala.sh"
printf '#!/bin/sh\necho "local|$#|$1"\n' >"$kit/start-squadala-local-coop.sh"
out=$(cd "$kit" && nix run "path:$repo" -- --game 'a b.nup'); code=$?
check "nix run: start-squadala.sh of this folder, its arguments ($out)" test "$out" = "one|$kit|2|--game|a b.nup|prefix"
check "nix run: the start's exit code ($code)" test "$code" = 7
out=$(cd "$kit" && nix run "path:$repo#local-coop" -- 3)
check "nix run .#local-coop: start-squadala-local-coop.sh ($out)" test "$out" = 'local|1|3'
out=$(cd "$tmp/empty" && SQUADALA_KIT=$kit nix run "path:$repo")
check "SQUADALA_KIT names the kit ($out)" test "${out%%|*}" = one
out=$(cd "$tmp/empty" && nix run "path:$repo" 2>&1); code=$?
check 'no kit: says so and stops' bash -c '[ "$1" = 1 ] && [[ $2 == *"There is no Squadala kit in"* ]]' _ "$code" "$out"
((failed == 0)) && echo 'nix_start_test: all passed'
exit "$((failed > 0))"
