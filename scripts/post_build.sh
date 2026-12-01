#!/bin/sh
# Runs after the existing Nuvoton board hook; do not depend on an S?? scan in rcS.
set -eu
target=$1
project=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
install -d "$target/usr/lib/rgb-host" "$target/usr/sbin" "$target/usr/bin"
install -m 0755 "$project/build/linux/m032_rgb_usb" "$target/usr/lib/rgb-host/m032_rgb_usb"
install -m 0755 "$project/build/linux/nu_uart_updated" "$target/usr/sbin/nu_uart_updated"
install -m 0755 "$project/board/chili/nu-update-start" "$target/usr/sbin/nu-update-start"
install -m 0755 "$project/board/chili/m032_rgb_usb" "$target/usr/bin/m032_rgb_usb"
entry='::respawn:/usr/sbin/nu-update-start'
if grep -v '^[[:space:]]*#' "$target/etc/inittab" | grep -q 'ttyS4'; then
    echo 'UART4 already assigned in inittab; reserve ttyS4 for the updater.' >&2
    exit 1
fi
grep -Fqx "$entry" "$target/etc/inittab" || printf '\n# RGB host application update service\n%s\n' "$entry" >> "$target/etc/inittab"
