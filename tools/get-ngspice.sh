#!/usr/bin/env bash
# Fetch ngspice from the distro archive and unpack it into .tools/ (no root needed).
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
dest="$here/.tools/ngspice"
[ -x "$dest/usr/bin/ngspice" ] && { echo "$dest/usr/bin/ngspice"; exit 0; }
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
(cd "$tmp" && apt-get download ngspice >/dev/null)
mkdir -p "$dest" && dpkg -x "$tmp"/ngspice_*.deb "$dest"
echo "$dest/usr/bin/ngspice"
