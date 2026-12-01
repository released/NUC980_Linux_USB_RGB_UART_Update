# Linux USB RGB test

`m032_rgb_usb` uses libusb-1.0 to control either the custom M032 RGB firmware or
EC_M032_SPI_WS2812B_LED_Strip_V1.00. NUC980 Chili is a test host; the application
contains no NUC980 register access or BSP calls. Other Linux SoCs use their own
toolchain, sysroot and matching libusb runtime.

The two firmwares share VID/PID `0416:0125` but use different wire protocols.
An explicit `custom` or `vendor` selection and an exact report-descriptor check
precede every LED operation. A protocol mismatch sends no LED command.

The [command reference (繁體中文)](../docs/INSTALLATION.md#rgb-command-list)
includes color examples, separate vendor mode values and the Linux source map for RD.

## Build on Ubuntu with the existing NUC980 BSP

From the extracted source directory containing `LinuxHost/`:

```sh
sh LinuxHost/build_nuc980_usb.sh "$HOME/workspace/NUC980/buildroot_2024"
```

- The helper uses the existing ARM compiler and ARM libusb from Buildroot staging.
- Successful compilation is followed by ELF header and dependency listings.
- If the VMware shared folder is writable, a new timestamped delivery directory
  contains `m032_rgb_usb`, `SHA256SUMS` and this guide. Existing deliveries remain.
- A missing compiler, pkg-config or libusb package stops the build. Preserve the
  first error. This step builds only the application; it does not rebuild Linux
  or write a board.

## Build on other Linux hosts

Native build with libusb-1.0 development files and pkg-config installed:

```sh
make -C LinuxHost usb
make -C LinuxHost test-usb
```

Cross builds use `make -C LinuxHost usb CROSS_COMPILE=<toolchain-prefix>` with
pkg-config configured for the target sysroot. CPU architecture, ABI, C runtime,
dynamic loader and libusb must match the destination. One compiled executable
does not run on every Linux CPU architecture.

## Run on the Linux target

Transfer the executable and `SHA256SUMS` into the same directory on the target.
For this test, a temporary directory on the RAM root is sufficient; copying it
there is not a persistent installation. The existing Kernel and libusb can be
used without a NuWriter image update. USB access requires suitable permissions;
the Chili bring-up shell runs as root.

From the directory containing both files, verify the transfer:

```sh
sha256sum -c SHA256SUMS
chmod +x ./m032_rgb_usb
```

Expected checksum output is `m032_rgb_usb: OK`. Stop on a mismatch. A FAT USB
drive can be mounted with `noexec`; copy the executable to the target's Linux
filesystem before running if needed.

For Chili, retain the confirmed J4 short, use the USB Host connection and connect
the M032 application USB connector. SPI MOSI PA.0 drives the first LED stripe.
Only one matching M032 should be attached. A PC HID tool cannot simultaneously
use the same USB device port as the Linux host.

### Custom firmware

The custom backend targets the published
[M032 RGB firmware](https://github.com/released/M031BSP_RGBLED_SPI_PDMA_USB)
without an MCU protocol extension. `GET_INFO` remains reserved in that firmware;
the libusb `check` operation reads USB descriptors instead.

Run the descriptor check first:

```sh
./m032_rgb_usb custom check
echo $?
```

Expected: custom descriptor matched and exit 0. This checks direct libusb access,
including controlled detach/claim/release/reattach; it does not light LEDs and
does not require HIDRAW or HID_GENERIC. A descriptor mismatch means the selected
firmware contract differs; changing the protocol option is not a substitute for
confirming the flashed firmware.

For a six-LED WS2812 strip, send a dim red static effect:

```sh
./m032_rgb_usb custom static 6 grb 255 0 0 32
echo $?
```

Expected: two 64-byte OUT transfers, `SET_CONFIG` followed by Static
`SET_EFFECT`, exit 0 and six red LEDs. `32` is global brightness, range 0..255.
Use the actual connected count (1..10); select `rgb` for LTST-E563CEGBW.
MCU UART should show the two validated commands on PB.13. A completed USB OUT
transfer alone does not confirm firmware execution or correct LED wiring.

The host waits 100 ms after each custom report, including the final report, to
avoid bursting configuration/effect writes into the firmware's single pending
OUT buffer. This interval allows foreground processing and UART logging; it is
not a device acknowledgement or a measured worst-case timing guarantee. Use one
control process and inspect MCU UART/LED behavior before issuing the next command.

After static output is confirmed, breathing and off can be tested separately:

```sh
./m032_rgb_usb custom effect 6 grb 1 255 0 0 128 32 0
./m032_rgb_usb custom off
```

The effect command is `COUNT ORDER EFFECT R G B SPEED BRIGHTNESS DIRECTION`.
Run and observe one command before the next. Effects are 0 Static, 1 Breathing,
2 Blink, 3 Gradient and 4 Flow. Direction is 0 Forward or 1 Reverse. Speed is
1..255. Global brightness is 0..255.

### Official vendor firmware

Use this branch only after the vendor application has been programmed into M032
and enumerated on Linux. Replacing MCU firmware is a separate programming step.
It does not require replacing the NUC980 Linux image.

```sh
./m032_rgb_usb vendor check
echo $?
```

Expected: the exact 84-byte vendor descriptor matched, exit 0, no LED command.
Then run one static test for stripe 1 (PA.0):

```sh
./m032_rgb_usb vendor static 6 grb 255 0 0 32
echo $?
```

Expected: an eight-byte SET_STRIPE report ID 2, then an eight-byte SET_MODE
report ID 3; six red LEDs, exit 0. Vendor firmware has 64-byte USB endpoints but
these numbered HID Output reports are eight bytes including the Report ID.

**The vendor handlers call `WriteNewSetting()`: configuration, effect and off
commands persist MCU Flash settings.** Each CLI call sends one sequence; do not
place these commands in a high-rate loop. A transfer error is not retried.

After static output is confirmed, these individual commands select breathing
and off:

```sh
./m032_rgb_usb vendor effect 6 grb 2 255 0 0 128 32 0
./m032_rgb_usb vendor off
```

Vendor mode values differ from the custom protocol:

| Mode | Value | Mode | Value |
|---|---|---|---|
| Off | 0 | Music | 6 |
| Static | 1 | Wave | 7 |
| Breathing | 2 | Spring | 8 |
| Strobe | 3 | Water | 9 |
| Cycling | 4 | Rainbow | 10 |

- In this vendor firmware, larger Speed values slow the main timed animations;
  custom firmware uses larger values for faster animation. Values are not milliseconds.
- Music mode requires separate SET_VOLUME data. This CLI selects the mode but
  does not stream audio levels.
- Vendor FUNC_Wave does not apply the Brightness field to its output.
- Vendor Wave is whole-strip color blending; it is not the custom single-color
  spatial Gradient effect. Vendor Rainbow is the corresponding multicolor motion mode.
| Random | 5 | | |

The CLI configures stripe 1 and disables AP Sync before static/effect output.
Music depends on the vendor music inputs. Host-streamed frames and the vendor
Feature Report/AP Sync path are outside this basic-control test entry.

## Results and recovery

| Result | Meaning / next check |
|---|---|
| Exit 0 from `check` | Selected descriptors matched; driver cleanup succeeded |
| Exit 0 from control | USB OUT completed; confirm MCU/LED behavior separately |
| Exit 1 | Device selection, contract, access, transfer or cleanup failed; preserve output |
| Exit 2 | Invalid CLI arguments; no USB session is opened |
| No matching device | Check connection, flashed application and USB enumeration |
| Descriptor mismatch | Verify custom/vendor selection and actual firmware version |
| OUT timeout / short transfer | Execution may be partial or unknown; stop and inspect, no automatic replay |
| LEDs unchanged after successful OUT | Check MCU UART, PA.0 routing, LED power/ground and wire order |

Normal completion and API-error paths release the claimed interface and attempt
to reattach only the kernel driver detached by this process. Unplugging or forced
termination can prevent restoration. There is no per-command application ACK for
these setting commands. Static/effect output continues after the CLI exits.

## Protocol sources

- Custom: `SampleCode/Template/descriptors.c`, `hid_transfer.c` and
  [USB_HID_PROTOCOL.md](../USB_HID_PROTOCOL.md).
- Vendor: EC_M032_SPI_WS2812B_LED_Strip_V1.00 `descriptors.c`,
  `hid_transfer.c`, `Global_Variable.h` and `Tool/NuLEDDongle/DialogLEDSetting.cpp`.
- [libusb synchronous transfers](https://libusb.sourceforge.io/api-1.0/group__libusb__syncio.html).

Host build/mock tests and target LED acceptance are distinct. Basic CLI support
does not establish that either firmware has been exercised on a physical host.
