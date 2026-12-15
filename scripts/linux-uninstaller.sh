#!/bin/bash
# Uninstall a Quantum vKVM that was installed from source on Linux with
#
#     cmake --install <build dir> [--prefix <prefix>]
#
# Usage: scripts/linux-uninstaller.sh [prefix]
#
# prefix defaults to /usr/local, CMake's default install prefix. Pass the
# same prefix that was given to cmake --install, e.g. scripts/linux-uninstaller.sh /usr
#
# The files below are everything the project installs on Linux (see the
# install() rules in CMakeLists.txt and src/{gui,server,client}/CMakeLists.txt).
# Settings, certificates and trusted fingerprints in ~/.config/QuantumvKVM are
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
    "$prefix/bin/qvkvm"
    "$prefix/bin/qvkvms"
    "$prefix/bin/qvkvmc"
    "$prefix/share/man/man1/qvkvmc.1"
    "$prefix/share/man/man1/qvkvms.1"
    "$prefix/share/metainfo/io.github.hattdroid.qvkvm.appdata.xml"
    "$prefix/share/icons/hicolor/scalable/apps/io.github.hattdroid.qvkvm.svg"
    "$prefix/share/applications/io.github.hattdroid.qvkvm.desktop"
)

if pgrep -x 'qvkvm|qvkvms|qvkvmc' >/dev/null; then
    echo "Quantum vKVM is running. Quit it first." >&2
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
    echo "No source-installed Quantum vKVM files found under ${prefix:-/}."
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
