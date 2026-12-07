set allow-duplicate-variables
set allow-duplicate-recipes

import "zephyr.just"

# --- Board-specific settings (edit per project) ---
board := "esp32c3_supermini"
baud  := "921600"
# Serial port. The host's /dev is mounted at /host/dev in the dev container, so use
# /host/dev/... here; a /host/dev/serial/by-id/... path is stable across re-plugs.
# USB-UART bridge boards (CP210x/CH340, e.g. ESP32-DevKitC) show up as ttyUSB*;
# chips with native USB-Serial-JTAG (ESP32-C3/S3/C6, ...) show up as ttyACM*.
# One-off override: just port=/host/dev/ttyACM0 flash
port  := "/host/dev/ttyACM0"

flash_args := "--esp-device " + port + " --esp-baud-rate " + baud

# Open serial monitor
monitor:
    {{west}} espressif monitor -p {{port}}

# src: a frames.bin file, or a folder containing frames.bin (and optionally meta.json, which
# is checked). Run on the host if src is outside this repo: the dev container only sees this repo.
# Copy an animation (frames.bin or its folder) into app/assets/anim.bin
anim $src:
    #!/usr/bin/env python3
    import filecmp, json, os, shutil, sys
    from pathlib import Path

    FRAME_SIZE = 1024
    FPS = 30                  # the player runs at a fixed 30 FPS
    MAX_KB = 1600             # app partition is 1792 KB, firmware itself ~140 KB

    def fail(msg):
        sys.exit(f"錯誤：{msg}")

    src = Path(os.environ["src"]).expanduser()
    if src.is_dir():
        src = src / "frames.bin"
    if not src.is_file():
        hint = "（dev container 只看得到本 repo，請在主機上執行）" if Path("/workdir").is_dir() else ""
        fail(f"找不到 {src}{hint}")

    size = src.stat().st_size
    if size == 0 or size % FRAME_SIZE:
        fail(f"{src} 大小 {size} bytes，不是 {FRAME_SIZE} 的整數倍")
    frames = size // FRAME_SIZE
    if frames > 0xFFFF:
        fail(f"{frames} 幀超過上限 65535")

    meta_path = src.with_name("meta.json")
    if meta_path.is_file():
        meta = json.loads(meta_path.read_text())
        if (meta.get("width"), meta.get("height")) != (128, 64):
            fail(f"meta.json 尺寸 {meta.get('width')}x{meta.get('height')}，須為 128x64")
        if meta.get("fps", FPS) != FPS:
            fail(f"meta.json fps={meta['fps']}，播放器固定 {FPS} FPS")
        if meta.get("frames", frames) != frames:
            fail(f"meta.json frames={meta['frames']}，但檔案是 {frames} 幀")

    if size > MAX_KB * 1024:
        print(f"警告：{size // 1024} KB 可能放不進 1792 KB 的 app 分區（韌體本身約 140 KB）")

    dest = Path("{{app_dir}}") / "assets" / "anim.bin"
    existed = dest.is_file()
    if existed and filecmp.cmp(src, dest, shallow=False):
        print(f"{dest} 已經是這個動畫（{frames} 幀），不用更新")
        sys.exit()

    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src, dest)
    print(f"已放入 {src} → {dest}")
    print(f"  {frames} 幀，{size // 1024} KB，{frames / FPS:g} 秒")
    print("下一步：" + ("just build" if existed else "just rebuild（第一次加入 anim.bin 需要重新設定）"))
