# 驗證入口

## Linux native／Ubuntu VM

在專案根目錄執行：

```sh
python3 tests/test_build_scripts.py
python3 tests/test_source_package.py
python3 tests/test_vm_sources.py
python3 tests/test_updater_linux.py
```

- Common test：Linux integration test 先在自有暫存目錄編譯並執行 SHA256 公開向量、
  CRC32 check value、0..1024-byte frame 與損壞封包。
- Build script test：分區邊界、environment 一致性、既有 hook／原檔備份、重複執行與失敗前置檢查。
- Chili 分區測試涵蓋 SPI NOR／NAND 同名標籤隔離、註解保留，以及 compiled DTB 的 NOR 分區選取。
- Source package test：核對 tar／ZIP 的必要建置檔案，從解壓後的來源重跑配置測試；
  必要檔案缺失時停止封裝，額外文字檔不會因此納入交付。
- VM source test：舊來源備份、重複進入、已修改來源的停止處理，以及 archive 路徑檢查。
- Linux integration test：編譯實際 daemon，以隔離 PTY、暫存 filesystem、`/bin/true`／`/bin/false`
  測試接收、取消、錯誤 offset／CRC／SHA／ELF、提交、回復與中斷後重新啟動。

PTY 測試不開啟板卡 UART、不寫真實 Flash，也不執行傳入的應用程式。Native 測試不能
代替 ARM 編譯、Chili UART 傳輸、JFFS2 掉電條件或實際 USB LED 的驗證。

## Windows

以 Visual Studio 2022 建置 Release 或 Debug：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build_mfc.ps1 -Configuration Both
```

確認啟動、COM 選擇、下拉清單、缺失檔案、更新期間取消／關閉、結果與 SHA256 查詢。
實際 UART 更新須以已包含接收服務的 Linux 映像進行；一般 GUI 啟動不自動連接。

## 交付

```sh
python3 scripts/package_sources.py
```

產生 source tar.gz 與含正式 GUI 的 ZIP，排除 `docs/internal`、完整 Flash 備份、原始 log、
生成映像與使用者 INI。`scripts/build_product.sh` 的完整 NuWriter 檔案組另外產生並核對。
