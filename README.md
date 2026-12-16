# ESP32-C3 SuperMini OLED Frame Player

A Zephyr RTOS app that plays a 1-bit animation on an **SH1106 128x64 OLED** (SPI), driven by an **ESP32-C3 SuperMini**. Two RC touch keys (copper foil behind 1 mm plastic) control playback:

* **Hold A**: play forward.
* **Hold B**: play in reverse.
* **Release, or hold both**: pause.

Playback runs at a fixed 30 FPS and loops along a timeline that starts at power-on:

* Playing forward past the last frame continues at frame 0.
* Reversing rewinds through the rounds already played.

In every mode, playback never reverses past frame 0 at power-on. With `CONFIG_APP_LOOP=n`, playback stops at the first and last frame.

### Easter eggs

Up to three clips, played in order (egg 1, then 2, then 3). They all work the same way:

* **Start**: the egg in line starts when playback moves one frame from its start frame in its direction (`CONFIG_APP_EASTER_EGGn_FRAME`, `_REVERSE`). Nothing starts before the first round has been played forward, and each egg waits until the previous one has been played through.
* **While it plays** the animation waits at the start frame. The key in the egg's direction advances it, releasing the keys freezes it, and the other key steps it back; back at the start it hides and can start again.
* **Played through**, the animation continues at the egg's resume frame (`CONFIG_APP_EASTER_EGGn_RESUME_FRAME`), the nearest one in the egg's direction. With `-1` it continues as if the clip had replaced the frames it covers.
* After egg 3, the sequence starts over from egg 1 once another round has been played forward. A missing egg is skipped.

By default egg 1 reverses from frame 0, and eggs 2 and 3 play forward. Every clip plays in its file order, whichever way it was started. They need `CONFIG_APP_LOOP=y` (see [Animation](#animation)); turn them off with `CONFIG_APP_EASTER_EGG=n`.

The bundled animation is `teapot` (900 frames, 30 s).

## Wiring

SuperMini pins, counted from the USB end:

| Side | Pin order |
| :--- | :--- |
| Left | `5V` `GND` `3V3` `GPIO4` `GPIO3` `GPIO2` `GPIO1` `GPIO0` |
| Right | `GPIO5` `GPIO6` `GPIO7` `GPIO8` `GPIO9` `GPIO10` `GPIO20` `GPIO21` |

### OLED (SH1106, SPI)

The common 7-pin module order (`GND VCC D0 D1 RES DC CS`) lines up one-to-one with `GND 3V3 GPIO4 … GPIO0`.

| Module | SuperMini | Notes |
| :--- | :--- | :--- |
| `GND` / `VCC` | `GND` / `3V3` | Use 3V3, not 5V. A 10 µF + 100 nF cap at the module is recommended. |
| `D0` (SCK) | `GPIO4` | 8 MHz |
| `D1` (MOSI) | `GPIO3` | |
| `RES` | `GPIO2` | **Add a 10 kΩ pull-up to 3V3.** GPIO2 is a strapping pin and must be high at boot. |
| `DC` | `GPIO1` | |
| `CS` | `GPIO0` | |

### Touch keys

Each key uses one 1 MΩ resistor and a 2 cm × 2 cm copper foil electrode:

```text
SEND  ──[1MΩ]──┬── copper foil
SENSE ─────────┘
```

| Key | SEND | SENSE |
| :--- | :--- | :--- |
| A (forward) | `GPIO5` | `GPIO6` |
| B (reverse) | `GPIO21` | `GPIO20` |

* B's pin order is the reverse of A's: the bottom pin (`GPIO21`) goes to the resistor.
* `GPIO20`/`GPIO21` are the UART0 pins. They are free because the console runs over USB-Serial-JTAG. The ROM prints a few ms of boot text on `GPIO21`, which is why it is used as SEND.
* Keep SENSE wires short, and stick the foil flat against the plastic.
* **Don't touch the keys during boot**: the baseline is calibrated then.

Pin assignments live in `app/boards/esp32c3_supermini.overlay`.

## Build and flash

The toolchain runs in a Podman dev container. Open the repo in VS Code and choose **Reopen in Container**. The first start runs `west init/update` and fetches blobs, which takes a while.

```sh
just build        # build into ./build (extra args go to west build)
just rebuild      # pristine build
just flash        # flash the firmware (port set in justfile, default /host/dev/ttyACM0)
just flash-anim   # write app/assets/anim.bin (+ egg*.bin) to the animation partition
just monitor      # serial monitor
just run          # build + flash + monitor
just test         # unit tests on native_sim
just config       # menuconfig
just clean
```

Use another port for one command with `just port=/host/dev/ttyACM1 flash`. For a stable name, look under `/host/dev/serial/by-id/`.

## Animation

Each frame is 1024 bytes in SH1106 page layout:

* 8 pages, each 128 columns × 8 pixels.
* In each byte, bit 0 is the top pixel; `1` = lit.

`app/assets/anim.bin` holds the frames back to back, with no header, so frames = file size / 1024. The clips in `app/assets/` are not in git: put them there with `just anim`.

The animation is not part of the firmware. It lives in its own 3328 KB flash partition (`anim_partition`, made from the unused MCUboot slot1 plus part of slot0, max 3327 frames ≈ 110 s, animation and easter eggs together). Changing it needs no rebuild and takes a few seconds:

```sh
just anim ../letter/out/teapot        # on the host: copy frames.bin (or a folder with it) into app/assets/anim.bin
just anim ../letter/out/cup egg1      # optional, on the host: easter egg 1 → app/assets/egg1.bin
just anim ../letter/out/cup2 egg2     # optional: easter egg 2 → app/assets/egg2.bin
just anim ../letter/out/cup3 egg3     # optional: easter egg 3 → app/assets/egg3.bin
just flash-anim                  # in the container: write them all to the board over USB
```

* `just anim <src> [anim|egg1|egg2|egg3]` checks the size and, if present, `meta.json` (128x64, 30 FPS). `just anim none egg2` removes an easter egg. Run it on the host when the source is outside the repo, because the container can't see other paths.
* `just flash-anim` writes the animation followed by easter eggs 1 to 3, behind a 32-byte header (frame counts and CRC32), with esptool. Together they must fit in 3327 frames. It reads the partition address from the last build, so run `just build` once first.
* At boot the firmware checks the header and CRC (about 0.25 s). If nothing valid is in flash, it shows a built-in test pattern.
* `just flash` only writes the firmware, so the animation survives firmware updates. On a new board, run both `just flash` and `just flash-anim`.

## Configuration

Options in `app/Kconfig` can be set in `app/prj.conf` or with `-D` (e.g. `just build -p -- -DCONFIG_APP_AUTOPLAY=y`).

| Option | Default | Description |
| :--- | :--- | :--- |
| `CONFIG_APP_LOOP` | `y` | Loop along the timeline; `n` stops at the first and last frame |
| `CONFIG_APP_EASTER_EGG` | `y` | Easter eggs (see above) |
| `CONFIG_APP_EASTER_EGGn_FRAME` | `0` | Start frame of egg n (1–3) |
| `CONFIG_APP_EASTER_EGGn_REVERSE` | `y` / `n` / `n` | Egg n starts when reversing (`y`) or playing forward (`n`) from it |
| `CONFIG_APP_EASTER_EGGn_RESUME_FRAME` | `-1` | Frame to continue at after egg n (`-1`: right after the frames it covers) |
| `CONFIG_APP_START_HINT` | `y` | `>`, `>>`, `>>>` in the top-right corner on the power-on frame 0 |
| `CONFIG_APP_START_HINT_STEP_MS` | `300` | How long each step of the hint is shown |
| `CONFIG_APP_AUTOPLAY` | `n` | Ignore touch and ping-pong through the animation |
| `CONFIG_APP_TEST_PATTERN` | `n` | Use the test pattern even if an animation is in flash |
| `CONFIG_APP_TOUCH_PRESS_PCT` | `15` | Press threshold, % above baseline |
| `CONFIG_APP_TOUCH_RELEASE_PCT` | `8` | Release threshold (must be below press) |
| `CONFIG_APP_TOUCH_DEBOUNCE` | `3` | Consecutive scans needed to change state |
| `CONFIG_APP_TOUCH_SAMPLES` | `8` | Charge/discharge cycles per reading |
| `CONFIG_APP_TOUCH_SCAN_PERIOD_MS` | `10` | Scan period |
| `CONFIG_APP_TOUCH_STUCK_MS` | `60000` | Recalibrate a key held this long (`0` = never) |
| `CONFIG_APP_TOUCH_LOG_RAW` | `n` | Log raw readings every 200 ms |

### Tuning touch

1. Build with raw logging:

   ```sh
   just build -p -- -DCONFIG_APP_TOUCH_LOG_RAW=y
   just flash
   just monitor
   ```

   Each log line shows, for each key, the raw reading, the baseline, the percentage above baseline, and `up`/`DOWN`.
2. Note the % while not touching (the noise) and while touching through the plastic.
3. Set `PRESS_PCT` to roughly half the touched value and `RELEASE_PCT` to about half of `PRESS_PCT`, in `app/prj.conf`.

**Troubleshooting:**

* `faulty` or "check the wiring" in the log: SENSE isn't following SEND. Check the wiring.
* The % barely moves: make sure the foil is on the SENSE node, or try a 2–4.7 MΩ resistor.
* Readings are noisy: try with the laptop on its charger.

## Layout

```text
app/
├── boards/esp32c3_supermini.overlay  # pins, SPI, SH1106 node, anim partition
├── src/main.c                        # display setup, 30 FPS loop
├── src/player.c                      # hold-to-play state machine, looping, easter eggs
├── src/anim_frames.c                 # reads frames and the easter eggs from flash, or the test pattern
├── src/touch_rc.c                    # RC measurement, calibration, scan thread
├── src/touch_filter.c                # baseline, thresholds, hysteresis, debounce
└── assets/                          # anim.bin, egg1-3.bin (not in git)
tests/                                # player and touch_filter unit tests
```

To upgrade Zephyr, change `revision` in `west.yml`, then run `west update && west blobs fetch` and `just rebuild`.
