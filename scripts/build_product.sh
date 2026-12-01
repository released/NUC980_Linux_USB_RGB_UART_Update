#!/bin/sh
# Complete blank-NOR product build, followed by a verified NuWriter release set.
set -eu
project=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
br=${1:-"$HOME/workspace/NUC980/buildroot_2024"}
br=$(CDPATH= cd -- "$br" && pwd)
prefix="$br/output/host/bin/arm-nuvoton-linux-gnueabi-"
pkg_config="$br/output/host/bin/pkg-config"
for tool in "${prefix}gcc" "${prefix}strip" "$pkg_config"; do
    [ -x "$tool" ] || { printf 'Missing existing BSP tool: %s\n' "$tool" >&2; exit 1; }
done
mkdir -p "$project/build/linux"
export PKG_CONFIG_SYSROOT_DIR="$br/output/staging"
export PKG_CONFIG_LIBDIR="$br/output/staging/usr/lib/pkgconfig:$br/output/staging/usr/share/pkgconfig"
make -C "$project/LinuxHost" usb CROSS_COMPILE="$prefix" PKG_CONFIG="$pkg_config"
make -C "$project/linux/updater" CROSS_COMPILE="$prefix" OUTPUT="$project/build/linux/nu_uart_updated"
chmod +x "$project/scripts/post_build.sh"
"${prefix}strip" -o "$project/build/linux/m032_rgb_usb" "$project/LinuxHost/m032_rgb_usb"
"${prefix}strip" "$project/build/linux/nu_uart_updated"
python3 "$project/scripts/configure_bsp.py" "$br" "$project"
make -C "$br" olddefconfig
make -C "$br" linux-rebuild BR2_JLEVEL=4
make -C "$br" BR2_JLEVEL=4
release="$project/build/nuwriter-$(date +%Y%m%d-%H%M%S)"
python3 "$project/scripts/package_nuwriter.py" "$br" "$project" "$release"
if [ -d /mnt/hgfs/vm_share_folder ] && [ -w /mnt/hgfs/vm_share_folder ]; then
    destination="/mnt/hgfs/vm_share_folder/$(basename "$release")"
    mkdir "$destination"
    cp "$release"/* "$destination/"
    (cd "$destination" && sha256sum -c SHA256SUMS)
    printf '\nComplete NuWriter file set copied to:\n%s\n' "$destination"
fi
printf '\nPRODUCT BUILD OK. Blank Flash installation: %s/NuWriter-plan.md\n' "$release"
