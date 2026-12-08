# ESP32-C3 SuperMini 單色逐格動畫播放器（SH1106 + RC 觸控）

本專案以 **Zephyr RTOS** 在 **ESP32-C3 SuperMini** 上驅動 **SH1106（128x64 單色 OLED，SPI）**，搭配兩組**電阻 RC 充放電 + 銅箔觸控按鍵**（隔 1mm 塑膠），以輕量逐格播放器（不使用 LVGL）實現約 **30 秒（30 FPS，共 900 幀）** 的播放控制：**按住 A 鍵順播、按住 B 鍵逆播，放開即停**。

**目前進度**：board 設定、SH1106 顯示、播放狀態機、圖格存放（含測試圖樣）、RC 觸控已完成並可編譯，單元測試通過，尚未上機驗證。目前動畫為 `teapot`（900 幀）。

---

## 1. 系統架構與設計決策

* **不導入 LVGL**：需求只有逐格播放與順播／逆播，自建輕量播放狀態機（`frame_idx` + `dir`）即可，框架開銷小，邊界與幀率也容易精準控制。
* **使用 Zephyr 內建 SH1106 驅動**：Zephyr 的 `ssd1306` 驅動支援 `sinowealth,sh1106` compatible（含 Column 偏移設定），透過標準 display API（`display_write()`）輸出，不需自寫 SPI 驅動。腳位與面板參數都在 devicetree overlay 中設定。
* **動畫存放位置**：128x64 單色（1-bit）每幀 `1024 Bytes`，30 FPS × 30 秒 = 900 幀 ≈ `900 KB`。圖格放在 Flash（`const` 陣列，跟韌體一起燒錄），不佔用 SRAM（ESP32-C3 共 400 KB）。
  * 容量：SuperMini 為 4 MB Flash，Zephyr 預設分區表的 app 分區（`slot0_partition`）為 `1792 KB`；目前韌體約 `137 KB`，加上 900 KB 圖格仍有餘裕。
  * 傳輸：ESP32-C3 的 SPI DMA 只能存取內部 RAM，每幀先 `memcpy` 到 1 KB 的 RAM 緩衝區，再呼叫 `display_write()`。
* **SH1106 顯示特性**：
  * 內部顯存為 132x64，面板取中間 128x64，起始 Column 需 `+2` 偏移（overlay 中的 `segment-offset = <2>`）。
  * 只支援 Page Addressing：共 8 個 Page，每頁 128 欄 × 8 像素（128 Bytes/頁）；每個 Byte 代表垂直 8 點，Bit 0（LSB）在頁頂、Bit 7（MSB）在頁底。Zephyr 中對應 `SCREEN_INFO_MONO_VTILED`，預設像素格式 `PIXEL_FORMAT_MONO01`（`1` = 亮）。
* **RC 電容式觸控**：ESP32-C3 沒有觸控周邊，因此**每顆鍵**用兩個 GPIO 加一顆 `1MΩ` 電阻，量測電極的充放電時間；手指靠近時電容變大、充放電變慢。電極為 `2cm × 2cm` 銅箔，貼於 1mm 塑膠內側，用薄雙面膠平整貼合，避免空氣層，並遠離金屬與 GND 走線。

---

## 2. 硬體腳位配置（ESP32-C3 SuperMini）

SuperMini 兩側腳位（USB 端起算）：一側依序為 `5V`、`GND`、`3V3`、`GPIO4`、`GPIO3`、`GPIO2`、`GPIO1`、`GPIO0`；另一側依序為 `GPIO5`、`GPIO6`、`GPIO7`、`GPIO8`、`GPIO9`、`GPIO10`、`GPIO20`、`GPIO21`。螢幕用一側的 `GPIO0 ~ GPIO4`；觸控 A 鍵用另一側最上面的 `GPIO5`/`GPIO6`，B 鍵用最下面的 `GPIO20`/`GPIO21`。

> **注意**
> * **Strapping Pin**：`GPIO2`、`GPIO8`（板載藍色 LED）、`GPIO9`（BOOT 鍵）。`GPIO8`、`GPIO9` 不使用；`GPIO2` 用作螢幕 `RST`，因為 RST 閒置為高電位（低電位有效），正好符合 `GPIO2` 開機時須為高電位的要求。**`GPIO2` 須外加 `10kΩ` 上拉到 `3V3`**，確保開機與重置期間維持高電位，也讓螢幕在韌體初始化前不被誤重置。
> * **`UART0`**（`GPIO20`、`GPIO21`）不當序列埠用（本板 console 走原生 USB-Serial-JTAG），改給 B 鍵使用，見下方說明。
> * `GPIO4 ~ GPIO7` 也是外部 JTAG 腳位，當 GPIO 使用後無法接外部 JTAG 除錯器；USB 內建 JTAG 不受影響。
> * board 預設把 SPI2 放在 `GPIO4 ~ GPIO7`，會和觸控鍵衝突；`app/boards/esp32c3_supermini.overlay` 已改寫 SPI2 腳位。

### SPI SH1106 螢幕（`GPIO0 ~ GPIO4` 側）

常見 7 腳模組的腳位順序是 `GND`、`VCC`、`D0`、`D1`、`RES`、`DC`、`CS`，正好依序對上板子的 `GND`、`3V3`、`GPIO4` ~ `GPIO0`，可以平行接線。

| 訊號 / 功能 | ESP32-C3 腳位 | 說明 |
| :--- | :--- | :--- |
| **SPI `SCK` (`SCL`/`D0`)** | `GPIO4` | SPI 時脈（8 MHz） |
| **SPI `MOSI` (`SDA`/`D1`)** | `GPIO3` | SPI 資料輸出 |
| **`RST` (`RES`)** | `GPIO2` | 硬體重置（低電位有效），**外加 10kΩ 上拉至 3V3** |
| **`DC` (`RS`)** | `GPIO1` | 指令／資料切換 |
| **SPI `CS`** | `GPIO0` | 片選（模組沒有 `CS` 腳位時可不接） |
| **電源 / 地線** | `3V3` / `GND` | 建議在模組端並聯 `10µF` + `100nF` 電容 |

### RC 觸控按鍵（每鍵 2 個相鄰 GPIO + 1 顆 1MΩ 電阻 + 2cm × 2cm 銅箔電極）

| 按鍵 | `SEND` | `SENSE` | devicetree 屬性（`zephyr,user`） |
| :--- | :--- | :--- | :--- |
| **A 鍵（順播）** | `GPIO5` | `GPIO6` | `touch-fwd-send-gpios` / `touch-fwd-sense-gpios` |
| **B 鍵（逆播）** | `GPIO21` | `GPIO20` | `touch-rev-send-gpios` / `touch-rev-sense-gpios` |

接線（兩鍵相同，電極接在 `SENSE` 端）：

```text
SEND  ──【1MΩ】──┬── 銅箔電極 2cm × 2cm（1mm 塑膠內側）
SENSE ───────────┘
```

> **B 鍵使用 `UART0` 腳位（`GPIO20` RX / `GPIO21` TX）**：本板 console 走 USB-Serial-JTAG，board 設定已停用 `UART0`，兩腳可當一般 GPIO，且不是 Strapping Pin、沒有接板載元件。唯一影響是晶片 ROM 開機時一定會從 `GPIO21` 輸出幾毫秒的開機訊息，因此讓 `GPIO21` 當 `SEND`（本來就是輸出）、`GPIO20` 當 `SENSE`；有 1MΩ 限流，不會損壞，且韌體開始量測時 ROM 早已印完。代價是不能再從 `UART0` 外接 USB 轉序列埠看 log。

---

## 3. 軟體模組與播放邏輯

```text
app/
├── boards/
│   └── esp32c3_supermini.overlay  # SPI2 腳位、SH1106 節點、觸控 GPIO
├── include/
│   ├── anim_frames.h               # 圖格格式常數與存取介面
│   ├── touch_filter.h              # 觸控讀值濾波（與硬體無關）
│   ├── player.h                    # 播放狀態機（與硬體無關）
│   └── touch_rc.h                  # 觸控介面
├── src/
│   ├── main.c                      # 顯示初始化、30 FPS 節拍、串接觸控 → 狀態機 → 顯示
│   ├── player.c                    # 按住才播的狀態機
│   ├── anim_frames.c               # 嵌入 anim.bin，或產生測試圖樣
│   ├── touch_filter.c              # 基準線、門檻、遲滯、去抖動
│   └── touch_rc.c                  # GPIO 量測、校正、背景掃描 thread
├── assets/
│   └── anim.bin                    # 動畫（用 `just anim` 放入），N × 1024 Bytes
├── CMakeLists.txt                  # 新增的 .c 須加入 target_sources()
├── Kconfig                         # CONFIG_APP_* 選項
└── prj.conf
tests/
├── player/                         # 播放狀態機單元測試（native_sim，`just test`）
└── touch_filter/                   # 觸控濾波單元測試
```

### 圖格存放（`anim_frames.c`）

* 對外只有兩個函式：`anim_frame_count()` 和 `anim_frame_get(idx, buf)`（把一幀複製到 RAM 緩衝區）。`main.c` 不需要知道資料來源。
* **有 `app/assets/anim.bin`**：CMake 在建置時用 `generate_inc_file_for_target()` 把它轉成 include 檔，嵌入 `anim_frames.c` 內唯一的 `static const` 陣列，放在 Flash。不把 900 KB 資料寫成 C 原始碼（約 5 MB 文字），也不會因多處 include 而重複定義。
  * 檔案大小必須是 1024 的整數倍且不為 0，否則設定階段就報錯。
  * 新增或刪除 `anim.bin` 後要執行 `just rebuild`（CMake 只在設定階段檢查檔案是否存在）；只改內容則 `just build` 即可。
  * `.gitignore` 忽略 `*.bin`，但已排除 `app/assets/anim.bin`，可以 commit。
  * 實測 900 幀時 Flash 用量約 1034 KB，在 `slot0_partition`（1792 KB）以內。
* **沒有 `anim.bin`，或設定 `CONFIG_APP_TEST_PATTERN=y`**：改用程式產生的 900 幀測試圖樣，包括外框、**左上角實心方塊**（檢查鏡像／方向）、左右掃動的直線、底部進度條。

### 觸控（`touch_rc.c` + `touch_filter.c`）

**量測（`touch_rc.c`）**：一筆讀值是電極「跟著 SEND 充上去再放下來」的時間，以 16 MHz 計數器計時：

1. 把 `SENSE` 短暫設為輸出，強制拉到起始電位（每次都從完整擺幅開始），再改回輸入讓它浮接在 RC 節點上。
2. 鎖中斷，`SEND` 切到另一個電位並開始計時，輪詢直到 `SENSE` 跟上，記錄時間。只有單一邊緣期間鎖中斷，每段約數十 µs。
3. 上升和下降各量一次（抵銷輸入門檻高低不對稱），重複 `CONFIG_APP_TOUCH_SAMPLES` 次相加，就是一筆讀值。
4. 任一邊緣超過 1 ms 沒跟上，就判定接線有問題，log 錯誤並停用該鍵，另一鍵照常運作。

**估算**：2cm × 2cm 銅箔加走線與腳位的電容約 10 ~ 20 pF，搭配 1MΩ，時間常數約 10 ~ 20 µs。隔 1mm 塑膠，手指約增加數 pF ~ 10 pF，讀值約上升 15% ~ 60%。實際數值以校正為準。

**開機校正**：每鍵連讀 32 筆取平均當基準線，**開機時手不能放在電極上**。

**背景掃描**：獨立 thread（優先權低於 main，不影響幀率），每 `CONFIG_APP_TOUCH_SCAN_PERIOD_MS` 掃描兩鍵，讀值交給 `touch_filter`，結果存在 atomic 位元中，供 `touch_rc_is_pressed()` 讀取。

**濾波（`touch_filter.c`，有單元測試）**：

* 按下：讀值 > 基準線 × (100 + `PRESS_PCT`)%，連續 `DEBOUNCE` 筆。
* 放開：讀值 < 基準線 × (100 + `RELEASE_PCT`)%，連續 `DEBOUNCE` 筆。兩個門檻之間是遲滯區，避免在門檻附近反覆跳動。
* 基準線只在放開、且讀值未超過按下門檻時更新：往上追得慢（約 5 秒，手指慢慢靠近不會被吸收），往下追得快。按住時基準線凍結。
* 按住超過 `CONFIG_APP_TOUCH_STUCK_MS`（預設 60 秒，遠超過 30 秒的動畫）就視為漂移，以當下讀值重新校正。

**Kconfig 選項**（`app/Kconfig`，可用 `just config` 或 `-D` 覆寫）：

| 選項 | 預設 | 說明 |
| :--- | :--- | :--- |
| `CONFIG_APP_TOUCH_SAMPLES` | `8` | 每筆讀值累加的充放電次數 |
| `CONFIG_APP_TOUCH_SCAN_PERIOD_MS` | `10` | 掃描週期 |
| `CONFIG_APP_TOUCH_DEBOUNCE` | `3` | 改變狀態需連續的筆數；延遲約為「筆數 × 掃描週期」（預設 30 ms，約 1 幀） |
| `CONFIG_APP_TOUCH_PRESS_PCT` | `15` | 按下門檻（高於基準線 %） |
| `CONFIG_APP_TOUCH_RELEASE_PCT` | `8` | 放開門檻（須小於按下門檻） |
| `CONFIG_APP_TOUCH_STUCK_MS` | `60000` | 按住過久就重新校正，`0` 為停用 |
| `CONFIG_APP_TOUCH_LOG_RAW` | `n` | 每 200 ms 印出兩鍵讀值、基準線、百分比與狀態，校正用 |

**校正步驟**：

1. `just build -p -- -DCONFIG_APP_TOUCH_LOG_RAW=y`、`just flash`、`just monitor`。
2. 不碰電極，觀察兩鍵的 `%` 雜訊範圍（例如 ±2%）。
3. 手指隔著塑膠按住電極，觀察 `%` 上升到多少（例如 +40%）。
4. 把 `PRESS_PCT` 設在兩者中間偏低（例如 15 ~ 20），`RELEASE_PCT` 約為它的一半，寫進 `app/prj.conf`：

   ```text
   CONFIG_APP_TOUCH_PRESS_PCT=18
   CONFIG_APP_TOUCH_RELEASE_PCT=9
   ```

5. 若 `%` 變化太小（< 10%），可提高 `SAMPLES` 以降低雜訊，或檢查電極是否貼平、走線是否太長。

### 播放狀態機

採「**按住才播**」：A 鍵按住順播、B 鍵按住逆播，放開即停在目前幀。

* **狀態變數**：
  * `uint16_t frame_idx`：目前幀索引（`0` ~ `frame_count - 1`）。
  * `int8_t dir`：`+1` 順播、`-1` 逆播、`0` 暫停；每個幀週期依按鍵狀態重新決定。
* **開機**：顯示第 `0` 幀，`dir = 0`。
* **每個幀週期依兩鍵目前狀態決定 `dir`**：

  | A 鍵（順播） | B 鍵（逆播） | `dir` | 行為 |
  | :--- | :--- | :--- | :--- |
  | 按住 | 放開 | `+1` | 往後播放 |
  | 放開 | 按住 | `-1` | 往前倒轉 |
  | 放開 | 放開 | `0` | 停在目前幀 |
  | 按住 | 按住 | `0` | 停在目前幀（避免來回抖動） |

* **頭尾邊界**：按住 A 播到最後一幀、或按住 B 倒轉到第 `0` 幀時，停在該幀不循環；持續按住也不會再動，改按另一鍵即可往回播。
* **幀更新（30 FPS ≈ 33.3 ms）**：`main.c` 以絕對時間排程，第 n 幀在「起點 + n / 30 秒」執行（`k_sleep(K_TIMEOUT_ABS_TICKS())`）。系統 tick 為 1 ms，用固定週期計時器只能取 33 或 34 ms；絕對排程可讓長期平均剛好 30 FPS。若落後超過一幀，就重設起點，不會連續補播。
  * 每週期讀兩鍵狀態決定 `dir`，交給 `player_step()`；只有幀改變時才複製該幀到 RAM 緩衝區並 `display_write()`。8 MHz SPI 送一幀約 1.1 ms，遠低於 33 ms 的幀間隔。
* **狀態機與硬體分離**：`player.c` 不碰 GPIO 或顯示，可以在 `native_sim` 上跑單元測試（`tests/player`）。
* **自動播放測試模式**：`just build -- -DCONFIG_APP_AUTOPLAY=y` 會忽略觸控，從頭播到尾再倒回來不斷循環。適合在觸控接好之前先檢查顯示與幀率。
* **反應延遲**：觸控去抖動（連續 N 次判定）會讓按下和放開各延遲幾個量測週期；N 要在「不誤觸」和「放開後不多播幾幀」之間取捨。

---

## 4. 動畫素材

### 格式（`app/assets/anim.bin`）

* 每幀 1024 Bytes，依序輸出 Page 0 ~ 7、每頁 Column 0 ~ 127；每個 Byte 的 Bit `b` = 像素 `(x, 8 × page + b)`（Bit 0 在上），`1` = 亮。
* 所有幀直接串接，沒有檔頭；幀數 = 檔案大小 ÷ 1024。
* 固定以 30 FPS 播放。

### 放入動畫：`just anim <位置>`

```sh
just anim ../letter/out/teapot              # 資料夾：取其中的 frames.bin，並檢查 meta.json
just anim ../letter/out/teapot/frames.bin   # 或直接指定 .bin 檔
just rebuild                                # 第一次加入要 rebuild；之後換動畫用 just build 即可
```

* 指令會檢查：檔案大小是 1024 的整數倍；若旁邊有 `meta.json`，檢查尺寸為 128x64、`fps` 為 30、`frames` 與檔案大小一致；大小超過約 1600 KB 時提出警告（app 分區 1792 KB，韌體本身約 140 KB）。
* 通過後**複製**到 `app/assets/anim.bin`（不用 symlink：dev container 只看得到本 repo）。內容相同時不會重複複製。
* **來源在 repo 以外時請在主機上執行**，因為容器內看不到其他路徑。主機需要 `just` 和 `python3`。
* 素材目前由 `letter` 專案（`main.py`）產生，它的 `out/<名稱>/frames.bin` 就是上述格式。不要 include 它的 `frames.h`：那是在 header 中定義非 static 陣列，且是 4.7 MB 的文字；`frames.bin` 內容完全相同。
* `anim.bin` 可以 commit，之後換電腦或重建容器都能直接建置。

### 自行從影片轉檔（參考）

若要從一般影片製作，可用 ffmpeg 轉成 30 fps、128x64 灰階，再二值化並依上述格式打包：

```sh
ffmpeg -i input.mp4 \
  -vf "fps=30,scale=128:64:force_original_aspect_ratio=increase,crop=128:64,format=gray" \
  -frames:v 900 -f rawvideo frames.gray
```

## 5. 開發環境與建置

使用 Podman dev container 提供工具鏈（Zephyr SDK、west、just），並採 west T2（star）拓撲：本 repo 即 manifest repository，Zephyr 版本固定在 `west.yml`。

### 需求

* Podman（rootless）。容器使用 `--group-add=keep-groups` 存取序列埠，Docker 不支援；改用 Docker 時，把 `.devcontainer/devcontainer.json` 中的這個參數換成 `--group-add=dialout`（或發行版對應的序列埠群組）。
* VS Code + Dev Containers 擴充（或 `devcontainer` CLI），並設定使用 Podman（`"dev.containers.dockerPath": "podman"`）。

### 開始使用

1. 在 VS Code 開啟 repo，選 **Reopen in Container**。
2. 第一次建立容器時，`setup-west.sh` 會執行 `west init -l`、`west update`、`west blobs fetch`，需要一段時間。
3. 確認 `justfile` 的 `port`。ESP32-C3 使用原生 USB-Serial-JTAG，會出現成 `ttyACM*`，預設為 `/host/dev/ttyACM0`。主機的 `/dev` 掛載在容器內的 `/host/dev`，建議改用穩定的 `/host/dev/serial/by-id/...`（用 `ls /host/dev/serial/by-id/` 查看）。臨時指定：`just port=/host/dev/ttyACM1 flash`。

> `/dev` 是即時掛載，所以容器啟動後才插板子也可以，USB 原生序列埠在重置後重新列舉也不影響。這會讓容器看到主機所有裝置節點，但存取權限仍受主機使用者限制。

### 常用指令（在容器內執行）

```sh
just build        # 建置（輸出在 ./build）
just rebuild      # 完整重建（pristine）
just config       # menuconfig
just flash        # 燒錄
just monitor      # 序列埠監看
just upload       # build + flash
just run          # build + flash + monitor
just test         # 單元測試（tests/，native_sim）
just anim <位置>  # 放入動畫（在主機上執行，見第 4 節）
just clean        # 刪除 ./build 與 twister 輸出
```

額外參數會傳給 `west build`，例如 `just build -- -DEXTRA_CONF_FILE=debug.conf`。

### West workspace

容器內的 `/workdir` 是本專案專屬的 west workspace，存在具名 volume（`<repo 資料夾名稱>-west`）中，重建容器也會保留：

```text
/workdir/                  # named volume: <repo>-west
├── .west/                 # manifest = <repo>/west.yml
├── zephyr/
├── modules/hal/espressif/
└── <repo>/                # 本 repo（bind mount）
```

* **升級 Zephyr**：修改 `west.yml` 的 `revision`，執行 `west update && west blobs fetch`，再 `just rebuild`。若新版的 `zephyr/SDK_VERSION` 有變，也要同步更新 `.devcontainer/Dockerfile` 的 `zephyr-build` 映像版本並重建容器。
* **版本號**：`app/VERSION` 會產生 `<zephyr/app_version.h>`（`APP_VERSION_STRING` 等巨集）。

---

## 6. 分階段驗證清單

* [ ] **供電與開機**：接線（含 `GPIO2` 上拉）後能正常開機，`just monitor` 看得到開機 log。
* [ ] **SH1106 顯示校正**：執行 `just build -p -- -DCONFIG_APP_AUTOPLAY=y -DCONFIG_APP_TEST_PATTERN=y` 顯示測試圖樣。左上角實心方塊應在左上，直線左右平順掃動。確認沒有左右偏移（`segment-offset`）、沒有上下或左右鏡像（`segment-remap` / `com-invdir`），亮暗正確。
* [ ] **RC 觸控校正**：開啟 `CONFIG_APP_TOUCH_LOG_RAW`，依第 3 節的校正步驟設定門檻。確認開機 log 有兩鍵的基準線且沒有「check the wiring」錯誤，不會誤觸，也不會卡在按下。
* [ ] **按住播放**：先用少量幀驗證按住 A 順播、按住 B 逆播、放開即停、兩鍵同按停住，以及頭尾邊界停住不循環（見第 3 節的狀態表）。
* [ ] **30 秒容量**：擴充到 900 幀，確認 `just build` 的 Memory region 報告中 Flash 用量在 `slot0_partition`（1792 KB）以內，並實測維持 30 FPS。
