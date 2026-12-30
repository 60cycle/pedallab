#!/usr/bin/env bash
# The macOS installer: one .pkg with every lab's VST3 and Audio Unit, each one a choice, into the
# folders every host scans (/Library/Audio/Plug-Ins), and into /Library/Application Support/60 Cycle/PedalLab
# the art of each lab chosen, which its formats share (core/plugin/ArtFolder.h), and the licences.
# CI builds it from out/ (build.yml, "Installer"):
#
#   tools/installer/macos.sh <out folder> <version> <pkg>
#
# Unsigned: macOS refuses it once, then System Settings, Privacy & Security, "Open Anyway" lets
# it run. What it installs is not quarantined, so the plugins load with no further step.
# The package identifiers are how macOS upgrades an install: never change them.
set -euo pipefail

src=$(cd "${1:?usage: macos.sh <out folder> <version> <pkg>}" && pwd)
version=${2:?usage: macos.sh <out folder> <version> <pkg>}
pkg=${3:?usage: macos.sh <out folder> <version> <pkg>}
labs="WahLab FuzzLab PhaseLab CompLab SpringLab EchoLab"
shared="/Library/Application Support/60 Cycle/PedalLab"

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/pkgs"

# component <id> <install location> <file or bundle in out>...: one package of the installer
component() {
    local id=$1 location=$2 root=$work/root/$1
    shift 2
    mkdir -p "$root"
    for f in "$@"; do cp -R "$src/$f" "$root/"; done
    # Install each bundle where it belongs, never into a copy the user moved elsewhere
    # (pkgbuild's default: the installer looks for the bundle by its ID and replaces it there).
    pkgbuild --analyze --root "$root" "$work/$id.plist" >/dev/null
    local i=0
    while plutil -extract "$i.BundleIsRelocatable" raw "$work/$id.plist" >/dev/null 2>&1; do
        plutil -replace "$i.BundleIsRelocatable" -bool NO "$work/$id.plist"
        i=$((i + 1))
    done
    pkgbuild --quiet --root "$root" --component-plist "$work/$id.plist" --identifier "io.github.60cycle.pedallab.$id" \
        --version "$version" --install-location "$location" "$work/pkgs/$id.pkg"
}

# files <id> <install location> <file or folder in out>...: one without bundles
files() {
    local id=$1 location=$2 root=$work/root/$1
    shift 2
    mkdir -p "$root"
    for f in "$@"; do cp -R "$src/$f" "$root/"; done
    pkgbuild --quiet --root "$root" --identifier "io.github.60cycle.pedallab.$id" --version "$version" \
        --install-location "$location" "$work/pkgs/$id.pkg"
}

refs="" outline="" choices=""
for lab in $labs; do
    l=$(echo "$lab" | tr '[:upper:]' '[:lower:]')
    component "$l.vst3" /Library/Audio/Plug-Ins/VST3 "$lab.vst3"
    component "$l.component" /Library/Audio/Plug-Ins/Components "$lab.component"
    files "$l.art" "$shared/art" "art/$lab"
    for id in "$l.vst3" "$l.component" "$l.art"; do
        refs+="  <pkg-ref id=\"io.github.60cycle.pedallab.$id\" version=\"$version\" onConclusion=\"none\">$id.pkg</pkg-ref>"$'\n'
    done
    outline+="    <line choice=\"$l\"><line choice=\"$l.vst3\"/><line choice=\"$l.component\"/></line>
    <line choice=\"$l.art\"/>"$'\n'
    choices+="  <choice id=\"$l\" title=\"$lab\"/>
  <choice id=\"$l.vst3\" title=\"$lab VST3\" description=\"For most hosts: Ableton Live, Reaper, Cubase, Bitwig, Studio One.\">
    <pkg-ref id=\"io.github.60cycle.pedallab.$l.vst3\"/>
  </choice>
  <choice id=\"$l.component\" title=\"$lab Audio Unit\" description=\"For Logic Pro and GarageBand.\">
    <pkg-ref id=\"io.github.60cycle.pedallab.$l.component\"/>
  </choice>
  <choice id=\"$l.art\" title=\"$lab art\" visible=\"false\" selected=\"choices['$l.vst3'].selected || choices['$l.component'].selected\">
    <pkg-ref id=\"io.github.60cycle.pedallab.$l.art\"/>
  </choice>"$'\n'
done

# The licences and the README go with every install, so they are no choice
files licenses "$shared" licenses README.md
refs+="  <pkg-ref id=\"io.github.60cycle.pedallab.licenses\" version=\"$version\" onConclusion=\"none\">licenses.pkg</pkg-ref>"$'\n'
outline+="    <line choice=\"licenses\"/>"$'\n'
choices+="  <choice id=\"licenses\" title=\"Licences\" visible=\"false\" enabled=\"false\" selected=\"true\">
    <pkg-ref id=\"io.github.60cycle.pedallab.licenses\"/>
  </choice>"$'\n'

cat >"$work/distribution.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
  <title>PedalLab $version</title>
  <options customize="allow" require-scripts="false" hostArchitectures="arm64,x86_64"/>
  <domains enable_anywhere="false" enable_currentUserHome="false" enable_localSystem="true"/>
  <allowed-os-versions><os-version min="10.15"/></allowed-os-versions>
$refs  <choices-outline>
$outline  </choices-outline>
$choices</installer-gui-script>
EOF

productbuild --quiet --distribution "$work/distribution.xml" --package-path "$work/pkgs" "$pkg"
echo "$pkg: $(du -h "$pkg" | cut -f1)"
