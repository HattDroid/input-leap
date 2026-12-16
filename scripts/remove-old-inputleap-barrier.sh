#!/usr/bin/env bash
# Removes what InputLeap and Barrier left on this Linux machine. Quantum vKVM is not touched.
# Run as your normal user (it asks for sudo only to remove packages or system files):
#   bash scripts/remove-old-inputleap-barrier.sh           (only lists)
#   bash scripts/remove-old-inputleap-barrier.sh --apply   (deletes)
set -u
apply=0
[ "${1:-}" = "--apply" ] && apply=1
if [ "$(id -u)" = 0 ]; then
    echo "Run this as your normal user, not with sudo: the settings are in your home folder." >&2
    exit 1
fi
mode="FOUND (run with --apply to delete)"
[ $apply = 1 ] && mode="DELETING"
report() { echo "$mode : $1"; }

# 1. running programs
for p in input-leap input-leaps input-leapc barrier barriers barrierc; do
    if pgrep -x "$p" >/dev/null; then
        report "process $p"
        [ $apply = 1 ] && pkill -x "$p"
    fi
done

# 2. packages
for pkg in input-leap barrier; do
    if command -v dpkg-query >/dev/null &&
       dpkg-query -W -f='${Status}' "$pkg" 2>/dev/null | grep -q "install ok installed"; then
        report "package $pkg"
        [ $apply = 1 ] && sudo apt-get purge -y "$pkg"
    elif command -v rpm >/dev/null && rpm -q "$pkg" >/dev/null 2>&1; then
        # Fedora, openSUSE
        report "package $pkg"
        if [ $apply = 1 ]; then
            if command -v dnf >/dev/null; then
                sudo dnf remove -y "$pkg"
            elif command -v zypper >/dev/null; then
                sudo zypper -n remove "$pkg"
            else
                sudo rpm -e "$pkg"
            fi
        fi
    fi
done
if command -v flatpak >/dev/null; then
    for app in io.github.input_leap.input-leap com.github.debauchee.barrier; do
        if flatpak info "$app" >/dev/null 2>&1; then
            report "flatpak $app"
            [ $apply = 1 ] && flatpak uninstall -y --delete-data "$app"
        fi
    done
fi
if command -v snap >/dev/null; then
    for app in input-leap barrier; do
        if snap list "$app" >/dev/null 2>&1; then
            report "snap $app"
            [ $apply = 1 ] && sudo snap remove --purge "$app"
        fi
    done
fi

# 3. programs installed by hand (make install), outside any package
for f in /usr/local/bin/input-leap /usr/local/bin/input-leaps /usr/local/bin/input-leapc \
         /usr/local/bin/barrier /usr/local/bin/barriers /usr/local/bin/barrierc \
         /usr/local/share/applications/io.github.input_leap.input-leap.desktop \
         /usr/local/share/applications/barrier.desktop \
         /usr/local/share/icons/hicolor/scalable/apps/io.github.input_leap.input-leap.svg \
         /usr/local/share/icons/hicolor/scalable/apps/barrier.svg \
         /usr/local/share/metainfo/io.github.input_leap.input-leap.appdata.xml \
         /usr/local/share/man/man1/input-leaps.1 /usr/local/share/man/man1/input-leapc.1 \
         /usr/local/share/man/man1/barriers.1 /usr/local/share/man/man1/barrierc.1; do
    if [ -e "$f" ]; then
        report "file $f"
        [ $apply = 1 ] && sudo rm -f "$f"
    fi
done

# 4. settings, certificates and logs in your home folder
config="${XDG_CONFIG_HOME:-$HOME/.config}"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
for d in "$config/InputLeap" "$config/barrier" "$config/Debauchee" \
         "$data/InputLeap" "$data/barrier" \
         "$HOME/.var/app/io.github.input_leap.input-leap" "$HOME/.var/app/com.github.debauchee.barrier"; do
    if [ -e "$d" ]; then
        report "folder $d"
        [ $apply = 1 ] && rm -rf -- "$d"
    fi
done

# 5. autostart entries
for f in "$config"/autostart/*; do
    [ -f "$f" ] || continue
    if grep -qiE '^Exec=.*(input-leap|barrier)' "$f"; then
        report "autostart $f"
        [ $apply = 1 ] && rm -f -- "$f"
    fi
done

echo "Done."
