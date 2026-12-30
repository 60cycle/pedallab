#!/bin/sh
# The README's terminal install for macOS and Linux: gets the latest release and installs every
# pedal. Run it again to update.
#
#   curl -fsSL https://raw.githubusercontent.com/60cycle/pedallab/main/tools/installer/get.sh | sh
#
# macOS: runs the .pkg (asks for the password). A file from curl is not quarantined, so macOS
# doesn't block it. Linux: unzips into ~/.vst3 and ~/.lv2, and the pedals' art, which both share,
# into ~/.local/share/pedallab (core/plugin/ArtFolder.h); no root.
set -eu

fail() { echo "PedalLab: $*" >&2; exit 1; }

# all in a function, so that a download cut short runs nothing
main() {
    repo=https://github.com/60cycle/pedallab
    system=$(uname -s)
    case $system in
        Darwin) file=macOS.pkg ;;
        Linux)
            [ "$(uname -m)" = x86_64 ] || fail "the Linux plugins are for x86-64 only"
            command -v unzip >/dev/null || fail "install unzip first, then run this again"
            file=Linux.zip ;;
        *) fail "no plugins for $system here: see $repo/releases" ;;
    esac

    # releases/latest leads to .../releases/tag/v1.2.3
    latest=$(curl -fsSL -o /dev/null -w '%{url_effective}' "$repo/releases/latest") || fail "can't reach $repo"
    case $latest in */tag/v*) version=${latest##*/tag/v} ;; *) fail "no release found at $repo/releases" ;; esac

    work=$(mktemp -d)
    trap 'rm -rf "$work"' EXIT
    echo "Downloading PedalLab $version"
    curl -fL --progress-bar -o "$work/$file" "$repo/releases/download/v$version/PedalLab-$version-$file" || fail "the download failed"

    if [ "$system" = Darwin ]; then
        echo "Installing: macOS asks for your password"
        sudo installer -pkg "$work/$file" -target /
    else
        unzip -q "$work/$file" -d "$work/out"
        shared=$HOME/.local/share/pedallab    # not XDG_DATA_HOME, which a DAW may not see as this shell does
        mkdir -p "$HOME/.vst3" "$HOME/.lv2" "$shared"
        for f in "$work"/out/*.vst3 "$work"/out/*.lv2; do
            to=$HOME/.${f##*.}/${f##*/}
            rm -rf "$to"    # so that no file of the old version stays
            cp -R "$f" "$to"
        done
        rm -rf "$shared/licenses" "$shared/art"
        cp -R "$work/out/licenses" "$work/out/README.md" "$shared/"
        # up to 0.2.1 the art was in the plugins
        if [ -d "$work/out/art" ]; then cp -R "$work/out/art" "$shared/"; fi
    fi
    echo "PedalLab $version is installed. Rescan the plugins in your DAW."
}

main
