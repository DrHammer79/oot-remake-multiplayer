#!/usr/bin/env bash
# Runs INSIDE flake.nix's environment (.github/workflows/nix-flake.yml: result/bin/squadala-env bash <this>): it has what
# the Linux kit's scripts, the programs the kit downloads and the game need. Downloads Longshot's compiler (the release
# in hookshot/PIN-v4, SHA-256 from its tools.lock). No game, no graphics card.
#   bash tools/release/tests/nix_env_test.sh [Squadala's Linux Longshot program]
set -uo pipefail
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)
program=${1-}
failed=0
check() { local what=$1; shift; if "$@"; then echo "ok   $what"; else echo "FAIL $what"; failed=$((failed + 1)); fi; }
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT

while read -r name attr; do
    [[ -z $name || $name == '#'* || $attr == - ]] && continue
    check "$name is the environment's own" test -x "/usr/bin/$name"
done <"$repo/tools/release/linux-programs.txt"
check 'a loader for common Linux programs' test -e /lib64/ld-linux-x86-64.so.2
check "python3 has the pack tool's packages" python3 -I -c 'import zstandard, numpy'
check 'the menu entries start in the environment (SQUADALA_LAUNCH_PREFIX)' test -n "${SQUADALA_LAUNCH_PREFIX-}"
for lib in libstdc++.so.6 libz.so.1 libvulkan.so.1 libEGL.so.1 libGL.so.1 libgbm.so.1 libX11.so.6 libX11-xcb.so.1 libXcursor.so.1 \
    libXext.so.6 libXfixes.so.3 libXi.so.6 libXrandr.so.2 libXss.so.1 libxkbcommon.so.0 libwayland-client.so.0 libwayland-cursor.so.0 \
    libwayland-egl.so.1 libdecor-0.so.0 libdbus-1.so.3 libudev.so.1 libasound.so.2 libpulse.so.0 libpipewire-0.3.so.0; do
    check "$lib loads" python3 -I -c 'import ctypes, sys; ctypes.CDLL(sys.argv[1])' "$lib"
done

# Longshot's own clang, as its builder downloads it: compiles a line of C++ in here.
pin() { sed -n "s/^$1=//p" "$repo/hookshot/PIN-v4" | tr -d '\r'; }
clang_runs() {
    local url sha
    curl -fsSL --retry 3 -o "$tmp/tools.lock" "$(pin repo)/raw/commit/$(pin commit)/tools.lock" || return 1
    read -r sha url < <(awk '$1 == "tool" && $2 == "llvm" && $4 == "linux-x64" { print $5, $NF }' "$tmp/tools.lock") || return 1
    curl -fsSL --retry 3 -o "$tmp/llvm" "$url" && sha256sum -c --quiet <<<"$sha  $tmp/llvm" || return 1
    mkdir "$tmp/tools" && bsdtar -xf "$tmp/llvm" -C "$tmp/tools" || return 1
    clang=$(find "$tmp/tools" -path '*/bin/*' \( -name clang++ -o -name clang \) | sort | tail -n 1)
    [[ -n $clang ]] && echo 'int f(int a) { return a + 1; }' >"$tmp/a.cpp" &&
        "$clang" -x c++ -O2 -c "$tmp/a.cpp" -o "$tmp/a.o" && [[ -s $tmp/a.o ]]
}
check "Longshot's downloaded clang compiles" clang_runs

if [[ -n $program ]]; then
    libs=$(ldd "$program" 2>&1); echo "$libs"
    check "Squadala's Longshot program: every library is there" bash -c '! grep -q "not found" <<<"$1"' _ "$libs"
    check "Squadala's Longshot program runs" "$program" --version
fi
((failed == 0)) && echo 'nix_env_test: all passed'
exit "$((failed > 0))"
