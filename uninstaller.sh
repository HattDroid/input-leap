#!/bin/bash
# Uninstall an Input Leap that was installed from source on Linux with
#
#     cmake --install <build dir> [--prefix <prefix>]
#
# Usage: ./uninstaller.sh [prefix]
#
# prefix defaults to /usr/local, CMake's default install prefix. Pass the
# same prefix that was given to cmake --install, e.g. ./uninstaller.sh /usr
#
# The files below are everything the project installs on Linux (see the
# install() rules in CMakeLists.txt and src/{gui,server,client}/CMakeLists.txt).
# Settings, certificates and trusted fingerprints in ~/.config/InputLeap are
# not touched. Files owned by a distribution package are skipped: remove
# those with the package manager instead.

set -u

prefix="${1:-/usr/local}"
case "$prefix" in
    /*) ;;
    *) echo "The prefix must be an absolute path, e.g. /usr or /usr/local." >&2
       exit 1 ;;
esac
prefix="${prefix%/}"

files=(
    "$prefix/bin/input-leap"
    "$prefix/bin/input-leaps"
    "$prefix/bin/input-leapc"
    "$prefix/share/man/man1/input-leapc.1"
    "$prefix/share/man/man1/input-leaps.1"
    "$prefix/share/metainfo/io.github.input_leap.input-leap.appdata.xml"
    "$prefix/share/icons/hicolor/scalable/apps/io.github.input_leap.input-leap.svg"
    "$prefix/share/applications/io.github.input_leap.input-leap.desktop"
)

if pgrep -x 'input-leap|input-leaps|input-leapc' >/dev/null; then
    echo "Input Leap is running. Quit it first." >&2
    exit 1
fi

owned_by_package() {
    command -v dpkg >/dev/null && dpkg -S "$1" >/dev/null 2>&1 && return 0
    command -v rpm >/dev/null && rpm -qf "$1" >/dev/null 2>&1 && return 0
    return 1
}

found=()
for f in "${files[@]}"; do
    # -L also catches broken symlinks; removing a symlink never touches
    # the file it points to
    [ -e "$f" ] || [ -L "$f" ] || continue
    if [ ! -L "$f" ] && [ ! -f "$f" ]; then
        echo "skipping $f: not a regular file"
        continue
    fi
    if owned_by_package "$f"; then
        echo "skipping $f: owned by a package, remove it with the package manager"
        continue
    fi
    found+=("$f")
done

if [ ${#found[@]} -eq 0 ]; then
    echo "No source-installed Input Leap files found under ${prefix:-/}."
    exit 0
fi

echo "Will remove:"
printf '  %s\n' "${found[@]}"
read -r -p "Proceed? [y/N] " answer
[ "$answer" = y ] || [ "$answer" = Y ] || exit 0

if [ -w "$(dirname "${found[0]}")" ]; then
    rm -v -- "${found[@]}"
else
    sudo rm -v -- "${found[@]}"
fi
