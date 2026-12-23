#!/usr/bin/env bash
# tools/release/linux-programs.txt (the programs flake.nix gives the Linux kit on NixOS) against the kit's scripts: every
# program a script looks for (command -v NAME, a "for x in NAMES" loop around command -v "$x", problem_report.py's
# which("NAME")) has a line there. Text only: no Nix, no network.
#   bash tools/release/tests/nix_programs_test.sh
set -euo pipefail
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)
kit=$repo/tools/release/kit/linux-longshot
list=$repo/tools/release/linux-programs.txt
failed=0
bad=$(awk '!/^#/ && NF && (NF != 2 || seen[$1]++)' "$list")
if [[ -z $bad ]]; then echo 'ok   the list: a program and an attribute a line, each program once'
else echo "FAIL the list has lines that are not '<program> <attribute>', or a program twice:"; echo "$bad"; failed=1; fi
wanted=$({
    find "$kit" -name '*.sh' -exec cat {} + | awk '
        { line = $0; sub(/^[ \t]*#.*/, "", line) }
        match(line, /for [a-z_]+ in [^;$]*; do/) {
            n = split(substr(line, RSTART, RLENGTH - 4), w, " "); var = w[2]; names = ""
            for (i = 4; i <= n; i++) { sub(/;$/, "", w[i]); names = names "\n" w[i] }
        }
        {
            while (match(line, /command -v "?[$]?[A-Za-z0-9_.-]+/)) {
                x = substr(line, RSTART + 11, RLENGTH - 11); line = substr(line, RSTART + RLENGTH); sub(/^"/, "", x)
                if (x ~ /^[$]/) { if (x == "$" var) print names } else print x
            }
        }'
    grep -ohE 'which\("[a-z0-9_.-]+"\)' "$kit/scripts/problem_report.py" | cut -d'"' -f2
} | grep -E '^[a-z]' | sort -u)
# (a scan that finds next to nothing is a broken scan: these three come from its three ways to find a name)
for p in flock sha256sum zenity; do
    grep -qx "$p" <<<"$wanted" || { echo "FAIL the scan of the scripts did not find $p"; failed=1; }
done
for p in $wanted; do
    [[ $p == python ]] && continue   # (tried only after python3)
    if grep -q "^$p " "$list"; then echo "ok   $p"
    else echo "FAIL a kit script looks for '$p': add '$p <nixpkgs attribute>' (or '$p -') to tools/release/linux-programs.txt"; failed=1; fi
done
((failed == 0)) && echo 'nix_programs_test: all passed'
exit "$failed"
