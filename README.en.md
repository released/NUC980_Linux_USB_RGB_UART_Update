# Linux USB RGB control and UART application updates

[繁體中文](README.md) · [Installation](docs/INSTALLATION.md) · [UART protocol](docs/UART_PROTOCOL.md)

[Custom RGB commands (繁體中文)](docs/INSTALLATION.md#rgb-command-list) · [Vendor commands](docs/INSTALLATION.md#vendor-command-list) · [Linux source](docs/INSTALLATION.md#linux-source)

[USB byte layouts, RGB and brightness (繁體中文)](docs/USB_RGB_PROTOCOL.md)

[Web guide: NUC980 Chili Linux 6.6 (繁體中文)](https://released.github.io/slide_NUC980_Chili_Linux_6_6/)

Source repository: [NUC980_Linux_USB_RGB_UART_Update](https://github.com/released/NUC980_Linux_USB_RGB_UART_Update).

```sh
git clone https://github.com/released/NUC980_Linux_USB_RGB_UART_Update.git
cd NUC980_Linux_USB_RGB_UART_Update
```

The Linux application controls either the custom M032 RGB firmware or the vendor
LED strip firmware through libusb-1.0. NUC980 Chili is the reference Linux host;
other SoCs rebuild the same application using their own toolchain, ABI and libraries.

The Windows MFC GUI updates `m032_rgb_usb` over UART4 without disconnecting M032
from the USB Host. Initial blank-NOR provisioning uses the complete NuWriter image
set, including the Linux update receiver. Subsequent UART updates replace only
the application; Kernel, DTB, bootloader, receiver and libraries remain outside
this update protocol.

For direct use, [download the complete project ZIP including the EXE](https://github.com/released/NUC980_Linux_USB_RGB_UART_Update/archive/refs/heads/main.zip),
extract it to a writable directory and run `build/NUC980AppUpdater.exe` on Windows 10/11 x64.
Visual Studio is not required for the prebuilt GUI. A [standalone EXE download](https://github.com/released/NUC980_Linux_USB_RGB_UART_Update/raw/refs/heads/main/build/NUC980AppUpdater.exe)
and [version/SHA256 manifest](scripts/gui_delivery.json) are also available.
Install the Chili receiver and connect UART4 before selecting a COM port and using **Query device**.

Build the GUI from source with `scripts\build_release_mfc.bat`. Run it from
`build/NUC980AppUpdater.exe`; preferences use `build/INI/user_config.ini`.
Startup never opens a port or repeats an update automatically.

On the Ubuntu build host, run:

```sh
sh scripts/build_product.sh "$HOME/workspace/NUC980/buildroot_2024"
```

Every product build produces both the application ELF and all five blank-Flash
NuWriter inputs under `build/nuwriter-TIMESTAMP/`. The build never programs hardware.
On Windows, `scripts/import_release.ps1 -SourceDirectory <shared-release-folder>`
verifies the complete checksum set and copies it into a new dedicated
`build/releases/nuwriter-TIMESTAMP/` directory. Both tools select files there.
The product uses a 16 MiB Kernel partition; use its matching environment, DTB and
images together. The [partition tutorial (繁體中文)](docs/INSTALLATION.md#flash-partition-tutorial)
explains capacity, boundaries, DTS and boot parameters.

Chili UART4 wiring is J2 pin10/PC9 TX to adapter RX, pin11/PC10 RX to adapter TX,
and pin12 GND. Use 3.3V TTL, 115200 8N1, no flow control. Do not connect adapter
power to J2 power pins. UART0 stays the boot/debug console; J4 remains SHORT for
the M032 USB Host connection.

Transfers use CRC32 and SHA256 with ELF architecture validation. The receiver
stages the file before atomically selecting a version, and keeps the previous
application available. The next application launch uses the selected version;
already-running processes are not restarted. After an uncertain commit, query
the active SHA256 before retrying. The maintenance protocol has no signature
verification or encryption and assumes trusted local hosts/files.

The custom backend uses the published [M032 firmware](https://github.com/released/M031BSP_RGBLED_SPI_PDMA_USB)
without a protocol extension. Descriptor checks do not require `GET_INFO`.
Static colors, brightness, built-in effects and off are supported with explicit
`custom`/`vendor` selection and exact descriptor checks. File-pattern playback
remains in the separate existing hidraw CLI. Actual UART/board/image acceptance
is distinct from PC builds, protocol tests and ARM compilation.
