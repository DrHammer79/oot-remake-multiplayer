#!/bin/sh
# Squadala local co-op for Linux (2 to 4 players on this PC: a game window and a controller each). Start this file
# instead of start-squadala.sh: it does all start-squadala.sh does (update, build, checks), then opens one game per
# player; game 1 (keyboard and controller 1) hosts, the others (controllers 2-4) join it by themselves.
#   bash start-squadala-local-coop.sh        asks how many players (2, 3 or 4; no answer in 10 s: 2)
#   bash start-squadala-local-coop.sh 3      3 players, no question (any further options go on to start-squadala.sh)
# Steam Deck: in Desktop Mode (Game Mode shows one window at a time, so there it starts one game).
here=$(cd "$(dirname "$0")" && pwd)
if ! command -v bash >/dev/null 2>&1; then
    echo "Squadala needs bash (install it with your system's package manager)." >&2
    exit 1
fi
if [ ! -f "$here/start-squadala.sh" ]; then
    echo 'This kit is still inside its zip file, or its unzip did not finish. Unzip the whole zip again, then start start-squadala-local-coop.sh in the folder it made.' >&2
    exit 1
fi
case ${1-} in
    2 | 3 | 4) n=$1; shift ;;
    *) n= ;;
esac
if [ -z "$n" ]; then
    n=2
    if [ -t 0 ] && [ -t 1 ]; then
        a=$(bash -c 'read -r -t 10 -p "How many players on this PC? 2, 3 or 4 (Enter, or no answer in 10 s: 2) " a && printf %s "$a"' 2>/dev/tty) || a=
        case $a in 3 | 4) n=$a ;; esac
    fi
fi
OOT_COOP_LOCAL_PLAYERS=$n
export OOT_COOP_LOCAL_PLAYERS
exec sh "$here/start-squadala.sh" "$@"
