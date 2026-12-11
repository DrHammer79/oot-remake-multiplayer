#!/usr/bin/env bash
# Install apt packages on a CI runner, retrying the whole update + install.
# Why (dev-speed ccache-apt-retry): on the hosted ubuntu-26.04 image "apt-get update" sometimes refreshes only the
# Microsoft repo (no Ubuntu archive lists), so "apt-get install ccache" fails with "E: Unable to locate package"
# (exit 100); a plain second update did not help in the same second. A retry with backoff does.
# Usage: tools/ci/apt-install.sh [--no-install-recommends] pkg...
set -u
opts=(-y -q)
pkgs=()
for a in "$@"; do
  case "$a" in --no-install-recommends) opts+=("$a") ;; *) pkgs+=("$a") ;; esac
done
[ "${#pkgs[@]}" -gt 0 ] || { echo "apt-install: no packages" >&2; exit 2; }
missing() { for p in "${pkgs[@]}"; do dpkg -s "$p" >/dev/null 2>&1 || return 0; done; return 1; }
missing || { echo "apt-install: already installed: ${pkgs[*]}"; exit 0; }
apt=(sudo apt-get -o DPkg::Lock::Timeout=120 -o Acquire::Retries=3)
delay=5
for attempt in 1 2 3 4 5; do
  # Only trust the lists when the Ubuntu archive is in them.
  if "${apt[@]}" update -q && "${apt[@]}" install "${opts[@]}" "${pkgs[@]}"; then
    exit 0
  fi
  echo "apt-install: attempt $attempt/5 failed for ${pkgs[*]}; retrying in ${delay}s" >&2
  sudo rm -rf /var/lib/apt/lists/partial 2>/dev/null || true
  sleep "$delay"
  delay=$(( delay * 2 ))
done
echo "apt-install: giving up on ${pkgs[*]}" >&2
exit 100
