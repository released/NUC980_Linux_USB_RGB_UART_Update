# Linux USB RGB 控制與 UART 應用程式更新

[English](README.en.md) · [完整安裝與測試](docs/INSTALLATION.md) · [UART 協定](docs/UART_PROTOCOL.md)

[自製 RGB 命令、換色與效果](docs/INSTALLATION.md#rgb-command-list) · [官方命令](docs/INSTALLATION.md#vendor-command-list) · [Linux 端原始碼](docs/INSTALLATION.md#linux-source)

[USB 逐 byte 格式、RGB 與亮度](docs/USB_RGB_PROTOCOL.md)

[Web 教學：NUC980 Chili Linux 6.6](https://released.github.io/slide_NUC980_Chili_Linux_6_6/)

Linux host 經 USB 控制 M032 RGB LED，PC 經另一條 UART 更新 Linux 應用程式。
NUC980 Chili 是參考平台；USB 控制程式使用 libusb-1.0，可由客戶 Linux SoC 的
toolchain 重新編譯。相同原始碼可移植，各 CPU／ABI 需要相符的執行檔與函式庫。

| 元件 | 位置 | 工作 |
|---|---|---|
| Linux USB 控制程式 | `LinuxHost` | 官方／自製 M032 協定、靜態色、亮度、內建效果與熄燈 |
| Linux 更新接收服務 | `linux/updater` | UART 接收、CRC32／SHA256／ELF 核對、版本切換與回復 |
| Windows 更新 GUI | `src` | COM 選擇、裝置查詢、選檔、傳輸進度、取消及選回前一版 |
| Chili 整合 | `board/chili` | UART4 啟動服務、持久儲存、應用程式入口及 Flash layout |
| 建置與打包 | `scripts` | PC GUI 建置、VM 完整映像建置、NuWriter 檔案核對與交付 |

## 兩個使用流程

1. **空白 SPI Flash 安裝**：在 Ubuntu VM 執行完整產品建置，產生 U-Boot、environment、
   uImage、Chili DTB、JFFS2 初始映像及位址表，再用 NuWriter Program／Verify。
2. **後續應用程式測試**：每次建置保留完整 NuWriter 檔案組；日常測試只在 GUI 選取
   `m032_rgb_usb` ELF，經 UART4 更新。M032 的 USB 線可持續連接 Linux host。

更新先寫入暫存檔，通過完整性與 ELF 架構核對後才切換版本。現有執行中的程序
繼續使用原程式；下一次執行 `m032_rgb_usb` 時使用選定版本。GUI 的「Select previous
version」可選回上一版，亦於下一次執行生效。

## 參考板接線

| Chili | USB-UART adapter |
|---|---|
| J2 pin10／PC.9／UART4 TX | RX |
| J2 pin11／PC.10／UART4 RX | TX |
| J2 pin12／GND | GND |

- 使用 **3.3V TTL、115200、8N1、無流控**；J2 pin1／pin2 電源腳不接 USB-UART adapter。
- UART0 保留作開機與除錯 console；UART4 專用於更新服務，不作登入 console。
- USB Host 依 Chili 板設定保留 J4 SHORT，連接 M032 的 application USB port。
- 首次安裝須包含接收服務的新完整映像；只有既有 Linux shell，無法直接接收本 UART 協定。

## 建置入口

### 直接執行 Windows 工具

1. [下載完整專案 ZIP（含 EXE）](https://github.com/released/NUC980_Linux_USB_RGB_UART_Update/archive/refs/heads/main.zip)，並解壓縮到可寫入的資料夾。
2. 執行 `build/NUC980AppUpdater.exe`。Windows 10／11 x64 可直接使用，不需要先安裝 Visual Studio 或自行編譯。
3. 初次開啟會建立 `build/INI/user_config.ini`。完成 Chili 接收服務安裝及 UART4 接線後，選擇 COM 埠並按 **Query device**。

只需要程式時，可[直接下載 NUC980AppUpdater.exe](https://github.com/released/NUC980_Linux_USB_RGB_UART_Update/raw/refs/heads/main/build/NUC980AppUpdater.exe)。
版本、檔案大小與 SHA256 記錄於 [GUI 交付資訊](scripts/gui_delivery.json)。

### 從原始碼建置

原始碼：[NUC980_Linux_USB_RGB_UART_Update](https://github.com/released/NUC980_Linux_USB_RGB_UART_Update)。

```sh
git clone https://github.com/released/NUC980_Linux_USB_RGB_UART_Update.git
cd NUC980_Linux_USB_RGB_UART_Update
```

Windows，Visual Studio 2022 C++／MFC：

```bat
scripts\build_release_mfc.bat
```

輸出為 `build/NUC980AppUpdater.exe`，偏好儲存在 `build/INI/user_config.ini`。
開啟 GUI 不會自動連接 COM 或重送更新。

Ubuntu VM，已完成 Chili Buildroot 設定與 toolchain 建置：

```sh
sh scripts/build_product.sh "$HOME/workspace/NUC980/buildroot_2024"
```

每次產品建置都產生完整 NuWriter 檔案組與供 UART 更新的 ELF。檔案組位於
`build/nuwriter-時間戳/`；VM 共享資料夾可用時也會複製一份並核對 SHA256。
此腳本建置與打包，不會連線或寫入板卡。

Windows 將 shared folder 的整組輸出匯入專用資料夾：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/import_release.ps1 -SourceDirectory (Read-Host 'Shared release folder')
```

輸入本次 `nuwriter-時間戳` 資料夾完整路徑。核對全部 SHA256 後，存入
`build/releases/nuwriter-時間戳/`；NuWriter 與 UART GUI 均從此資料夾選檔。

舊有 `.rgbpat` 即時播放入口保留於 [hidraw pattern player](docs/HIDRAW_PLAYER.md)。

## 使用範圍

- 官方與自製 M032 firmware 使用不同 USB 協定；CLI 明確選擇 `vendor` 或 `custom`，
  比對 descriptor 後才送出 LED 命令。
- 此 UART 入口更新單一 `m032_rgb_usb` ELF，不更新 Kernel、DTB、bootloader、函式庫或接收服務。
- UART 提供傳輸校驗，沒有簽章驗證或加密；此維護介面使用受信任的主機與程式檔案。
- CLI 的基本效果與檔案 pattern 播放是不同入口；現有檔案播放工具仍使用 hidraw。
- 本範例採 16 MiB Kernel 分區，需使用同次產生的 environment／DTB／映像組。
  容量計算、DTS 與開機參數對應見[分區教學](docs/INSTALLATION.md#flash-partition-tutorial)。
- ARM 編譯、PC 端檢查、實際 UART 更新與 LED 驗證分別判定；新產品映像與 UART 路徑需實機確認。

依據 [NUC980 BSP](https://github.com/OpenNuvoton/buildroot_2024)、
[NuWriter](https://github.com/OpenNuvoton/NUC980_NuWriter) 及 Chili 板電路圖整合。
詳細步驟、預期結果與錯誤出口見 [安裝指南](docs/INSTALLATION.md)。
