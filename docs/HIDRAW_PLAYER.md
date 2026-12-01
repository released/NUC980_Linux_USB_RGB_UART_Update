# Optional hidraw pattern player

The default USB control and UART update flow uses libusb. The separate player
uses hidraw and requires the corresponding Kernel support. Commands below run
from the project root.

`LinuxHost/m032_rgb_host` uses the standard Linux `hidraw` interface and has no
third-party runtime dependency. The target baseline is the official
[NUC980 Linux 6.6.y BSP](https://github.com/OpenNuvoton/NUC980-linux-6.6.y)
with Buildroot 2024; other Linux USB hosts with HID and hidraw enabled use the
same executable interface.

```sh
cd LinuxHost
make CROSS_COMPILE=arm-linux-
./m032_rgb_host config 10 grb 127
./m032_rgb_host play demo.rgbpat --loop --order grb --brightness 127
```

The exact `CROSS_COMPILE` prefix must match the toolchain supplied by the
selected BSP. For native development, omit `CROSS_COMPILE`. The player parses
the PC tool's `RGB_PATTERN_V1` file, sends `SET_CONFIG`, then schedules each
`SET_PIXELS` frame against `CLOCK_MONOTONIC`. This is host-side real-time
playback; the complete pattern is not stored in M032 SRAM.

The published M032 firmware reserves `GET_INFO` and has no `INFO` reply. The
optional player's `info` command therefore requires extended firmware and times
out with the published version; use `m032_rgb_usb custom check` for descriptor
identification. High-rate pattern playback is separate from the paced libusb
basic-control entry and needs its own device timing validation.

USB access requires the kernel HID/hidraw drivers and permission to open the
matching `/dev/hidrawN`. Product permissions use the actual mdev or udev configuration for VID
`0416`, PID `0125`. See
[LinuxHost README](../LinuxHost/README.md) for commands, build details and
deployment notes.

