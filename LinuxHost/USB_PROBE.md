# M032 libusb descriptor probe

`m032_usb_probe` reads the custom M032 RGB USB interface through libusb-1.0.
It does not send RGB, effect, configuration, mode or ISP commands.

The program requires exactly one `0416:0125` device. It checks active
configuration 1, interface 0, alternate 0, HID class and the two 64-byte Interrupt
endpoints `0x81` / `0x02`. The report length comes from the HID descriptor.
The complete report descriptor must match the custom 27-byte descriptor before
the program reports success. The original vendor protocol is not accepted as a
custom protocol merely because it uses the same VID/PID.

## Why sysfs may return zero bytes

The USB interface can bind to `usbhid` while its HID child has no HID bus driver.
Without report parsing, the HID sysfs cache can return zero bytes. The libusb
probe reads the descriptor directly with standard USB `GET_DESCRIPTOR`; it
does not require `CONFIG_HIDRAW` or `CONFIG_HID_GENERIC`.

## Build

With the libusb-1.0 development headers and pkg-config on native Linux:

```sh
make probe
```

From the firmware source root on Ubuntu, with the existing NUC980 Buildroot:

```sh
probe_dir="$PWD/LinuxHost"
buildroot_dir="$HOME/workspace/NUC980/buildroot_2024"
PKG_CONFIG_SYSROOT_DIR="$buildroot_dir/output/staging" \
PKG_CONFIG_LIBDIR="$buildroot_dir/output/staging/usr/lib/pkgconfig:$buildroot_dir/output/staging/usr/share/pkgconfig" \
make -C "$probe_dir" probe \
    CROSS_COMPILE="$buildroot_dir/output/host/bin/arm-nuvoton-linux-gnueabi-" \
    PKG_CONFIG="$buildroot_dir/output/host/bin/pkg-config"
probe_build_rc=$?
printf 'probe make exit=%s\n' "$probe_build_rc"
```

Adjust the Buildroot path if it differs. The explicit pkg-config sysroot/library
directories select ARM libraries. A missing `libusb-1.0.pc`, header or compiler
stops the build; it does not fall back to the Ubuntu host library.

## Run on NUC980

Copy the ARM executable to the target, then run it as root from that directory:

```sh
./m032_usb_probe
probe_rc=$?
printf 'probe exit=%s\n' "$probe_rc"
```

- Exit 0: exact custom descriptor matched and normal resource cleanup succeeded.
- Exit 1: selection, descriptor, access, transfer or cleanup error. Preserve the
  operation name and libusb error; the program does not retry automatically.
- Exit 2: unsupported command-line arguments. `--help` prints usage.

The probe queries kernel-driver ownership, detaches interface 0 only when
necessary, claims it and reads the report descriptor through EP0. It releases
the claimed interface and attempts to reattach only a driver detached by this
process, including after API failures. Recovery errors return nonzero. Device
removal or forced process termination can prevent restoration.

Successful descriptor access does not verify LED commands or pattern playback.
The separate `m032_rgb_host` executable still uses the existing hidraw transport.
For libusb LED control of the custom or vendor firmware, use
`m032_rgb_usb` as described in [QUICKSTART.md](QUICKSTART.md).

## Tests

On native Linux with libusb headers available:

```sh
make test-probe
```

The test links mocked libusb functions instead of the real USB backend. It
checks request parameters, device selection, descriptor guards and cleanup
order without opening hardware. Target execution remains a separate check.
