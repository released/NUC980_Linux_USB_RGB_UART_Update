# M032 RGB Linux HID Host

For portable Linux/libusb control of either firmware, start with
[QUICKSTART.md](QUICKSTART.md). `make usb` builds `m032_rgb_usb`; it does not
require hidraw and does not depend on NUC980-specific APIs.

| Executable | Transport | Purpose |
|---|---|---|
| `m032_rgb_usb` | libusb-1.0 | Custom/vendor descriptor checks, static color, built-in effects and off |
| `m032_usb_probe` | libusb-1.0 | Read and validate the custom descriptor, including driver ownership handling |
| `m032_rgb_host` | hidraw | Existing LED control and pattern playback CLI |

The descriptor-only libusb entry is [USB_PROBE.md](USB_PROBE.md). Build it with
`make probe`; the requirements and commands below apply to `m032_rgb_host`.

`m032_rgb_host` controls the M032 RGB LED firmware from a Linux USB host. It is
intended for the official NUC980 Linux 6.6.y BSP with Buildroot 2024, but uses
only standard Linux `hidraw` and POSIX APIs.

## Linux requirements

Enable the NUC980 USB host controller and these Linux facilities:

- USB EHCI/OHCI host support for the selected NUC980 BSP
- `CONFIG_HID`
- `CONFIG_HID_GENERIC`
- `CONFIG_USB_HID`
- `CONFIG_HIDRAW`
- `/dev` management through devtmpfs, mdev, or udev

The application scans `/dev/hidraw0` through `/dev/hidraw255` and verifies VID
`0416` and PID `0125` with `HIDIOCGRAWINFO`. `--device` selects and validates a
specific hidraw path.

## Build

Native Linux build:

```sh
make
make test
```

NUC980 cross build using the toolchain prefix from the selected latest BSP:

```sh
make CROSS_COMPILE=arm-linux-
```

The exact prefix is supplied by the BSP toolchain and may differ. Copy only the
resulting `m032_rgb_host` executable to the target root filesystem.

Official BSP references:

- [NUC980 Linux 6.6.y](https://github.com/OpenNuvoton/NUC980-linux-6.6.y)
- [OpenNuvoton MPU family resources](https://github.com/OpenNuvoton/MPU-Family#nuc980)

## Usage

```sh
./m032_rgb_host config 10 grb 127
./m032_rgb_host static 255 80 0
./m032_rgb_host effect 1 255 80 0 128 127 0
./m032_rgb_host play demo.rgbpat --loop --order grb --brightness 127
./m032_rgb_host stop
```

Effect values are `0=Static`, `1=Breathing`, `2=Blink`, `3=Gradient`, and
`4=Flow`. Direction is `0=Forward` or nonzero=`Reverse`.

The published M032 firmware reserves `GET_INFO` without a response. The optional
`info` subcommand requires extended firmware; use the descriptor-only
`m032_rgb_usb custom check` with the published version. The basic libusb control
path adds report pacing for the published single-buffer receiver. The hidraw
pattern player remains a separate timing-sensitive path.

Pattern playback accepts the `RGB_PATTERN_V1` text files exported by Simple RGB
LED Tool. Linux schedules each frame with `CLOCK_MONOTONIC` absolute deadlines
and sends it through `SET_PIXELS`; M032 does not store the complete pattern.
Files with more than 10 LEDs are rejected because the current M032 firmware
supports 1 through 10 physical LEDs.

Pressing `Ctrl+C` during playback sends `STOP` before exit when the USB device is
still available. A cable removal or host crash cannot send this final command,
so the LEDs retain the last latched frame.

## hidraw permission

During bring-up, run as root or add a device-manager rule for VID/PID
`0416:0125`. For systems using udev, an example rule is:

```text
SUBSYSTEM=="hidraw", ATTRS{idVendor}=="0416", ATTRS{idProduct}=="0125", MODE="0660", GROUP="rgbled"
```

BusyBox/mdev systems should apply an equivalent owner/mode rule instead of
making every hidraw device world-writable.
