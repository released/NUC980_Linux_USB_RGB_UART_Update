#!/bin/sh
# Convenience build for the existing Chili BSP; the application itself is portable.
set -eu

source_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
buildroot_dir=${1:-"$HOME/workspace/NUC980/buildroot_2024"}
buildroot_dir=$(CDPATH= cd -- "$buildroot_dir" && pwd)
compiler_prefix="$buildroot_dir/output/host/bin/arm-nuvoton-linux-gnueabi-"
pkg_config="$buildroot_dir/output/host/bin/pkg-config"
sysroot="$buildroot_dir/output/staging"

for tool in "${compiler_prefix}gcc" "${compiler_prefix}readelf" "$pkg_config"; do
    if [ ! -x "$tool" ]; then
        printf 'Required BSP tool missing: %s\n' "$tool" >&2
        exit 1
    fi
done
export PKG_CONFIG_SYSROOT_DIR="$sysroot"
export PKG_CONFIG_LIBDIR="$sysroot/usr/lib/pkgconfig:$sysroot/usr/share/pkgconfig"
"$pkg_config" --exists libusb-1.0
make -C "$source_dir" usb CROSS_COMPILE="$compiler_prefix" PKG_CONFIG="$pkg_config"
file "$source_dir/m032_rgb_usb"
"${compiler_prefix}readelf" -h "$source_dir/m032_rgb_usb"
"${compiler_prefix}readelf" -d "$source_dir/m032_rgb_usb"

# Retain a versioned delivery; never overwrite an existing shared executable.
share=/mnt/hgfs/vm_share_folder
if [ -d "$share" ] && [ -w "$share" ]; then
    delivery="$share/m032-rgb-usb-nuc980-$(date +%Y%m%d-%H%M%S)"
    mkdir -- "$delivery"
    cp -- "$source_dir/m032_rgb_usb" "$delivery/m032_rgb_usb"
    cp -- "$source_dir/QUICKSTART.md" "$delivery/QUICKSTART.md"
    (cd -- "$delivery" && sha256sum m032_rgb_usb > SHA256SUMS)
    printf '\nBUILD OK. Windows shared-folder delivery:\n%s\n' "$delivery"
else
    printf '\nBUILD OK. Executable:\n%s/m032_rgb_usb\nShared folder not writable; executable retained.\n' "$source_dir"
fi
