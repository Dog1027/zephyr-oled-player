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

# Make esptool use the USB-Serial-JTAG reset sequence (see esptool.cfg); without it,
# entering download mode from the dev container fails with "Write timeout".
export ESPTOOL_CFGFILE := justfile_directory() / "esptool.cfg"

# Open serial monitor
monitor:
    {{west}} espressif monitor -p {{port}}

# src: a frames.bin file, or a folder containing frames.bin (and optionally meta.json, which
# is checked). Run on the host if src is outside this repo: the dev container only sees this repo.
# Copy an animation (frames.bin or its folder) into app/assets/anim.bin
anim src: (_import src "anim")

# Easter eggs replace part of the animation, in order: egg 1 when reversing from frame 0,
# egg 2 playing forward from CONFIG_APP_EASTER_EGG2_FRAME, egg 3 reversing from
# CONFIG_APP_EASTER_EGG3_FRAME (see README). Make them in forward order.
# `just egg none` (egg2 none, egg3 none) removes one.
# Copy easter egg 1 (frames.bin or its folder) into app/assets/egg.bin
egg src: (_import src "egg")

# Copy easter egg 2 (frames.bin or its folder) into app/assets/egg2.bin
egg2 src: (_import src "egg2")

# Copy easter egg 3 (frames.bin or its folder) into app/assets/egg3.bin
egg3 src: (_import src "egg3")

_import $src $kind:
    #!/usr/bin/env python3
    import filecmp, json, os, shutil, sys
    from pathlib import Path

    FRAME_SIZE = 1024
    FPS = 30                  # the player runs at a fixed 30 FPS

    def fail(msg):
        sys.exit(f"錯誤：{msg}")

    kind = os.environ["kind"]
    name = {"anim": "動畫", "egg": "彩蛋1", "egg2": "彩蛋2", "egg3": "彩蛋3"}[kind]
    dest = Path("{{app_dir}}") / "assets" / f"{kind}.bin"

    if kind != "anim" and os.environ["src"] == "none":
        if dest.is_file():
            dest.unlink()
            print(f"已移除 {dest}")
        else:
            print(f"目前沒有{name}")
        print("下一步：在容器內執行 just flash-anim")
        sys.exit()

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

    meta_path = src.with_name("meta.json")
    if meta_path.is_file():
        meta = json.loads(meta_path.read_text())
        if (meta.get("width"), meta.get("height")) != (128, 64):
            fail(f"meta.json 尺寸 {meta.get('width')}x{meta.get('height')}，須為 128x64")
        if meta.get("fps", FPS) != FPS:
            fail(f"meta.json fps={meta['fps']}，播放器固定 {FPS} FPS")
        if meta.get("frames", frames) != frames:
            fail(f"meta.json frames={meta['frames']}，但檔案是 {frames} 幀")

    if dest.is_file() and filecmp.cmp(src, dest, shallow=False):
        print(f"{dest} 已經是這個{name}（{frames} 幀）")
    else:
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dest)
        print(f"已放入{name} {src} → {dest}")
        print(f"  {frames} 幀，{size // 1024} KB，{frames / FPS:g} 秒")
    print("下一步：在容器內執行 just flash-anim")

# Needs a build (for the partition address); the firmware itself is not rebuilt or reflashed.
# Write app/assets/anim.bin (and egg.bin, if any) to the board's anim flash partition
flash-anim: check-env
    #!/usr/bin/env python3
    import re, struct, subprocess, sys, zlib
    from pathlib import Path

    FRAME_SIZE = 1024
    # Header layout must match app/include/anim_frames.h: magic, version, header size,
    # frames, width, height, fps, CRC32 of all frame data, easter egg 1..3 frames, zero padding
    # to 32 bytes.
    HDR = struct.Struct("<4sHHHHHHIHHH6x")

    def fail(msg):
        sys.exit(f"錯誤：{msg}")

    def load(path):
        data = path.read_bytes()
        if not data or len(data) % FRAME_SIZE:
            fail(f"{path} 大小 {len(data)} bytes，不是 {FRAME_SIZE} 的整數倍")
        return data

    assets = Path("{{app_dir}}") / "assets"
    if not (assets / "anim.bin").is_file():
        fail(f"找不到 {assets / 'anim.bin'}，先用 just anim <位置> 放入動畫")
    anim = load(assets / "anim.bin")
    eggs = [load(f) if f.is_file() else b"" for f in
            (assets / "egg.bin", assets / "egg2.bin", assets / "egg3.bin")]
    frames = len(anim) // FRAME_SIZE
    egg_frames = [len(d) // FRAME_SIZE for d in eggs]

    dts = Path("{{build_dir}}") / "zephyr" / "zephyr.dts"
    if not dts.is_file():
        fail("找不到建置結果，先執行 just build（用來取得分區位址）")
    m = re.search(r"anim_partition: partition@\w+ \{.*?reg = < (0x[0-9a-f]+) (0x[0-9a-f]+) >",
                  dts.read_text(), re.S)
    if not m:
        fail(f"{dts} 裡沒有 anim_partition，請重新 just build")
    offset, part_size = int(m[1], 16), int(m[2], 16)

    data = anim + b"".join(eggs)
    image = HDR.pack(b"OANI", 1, HDR.size, frames, 128, 64, 30, zlib.crc32(data),
                     *egg_frames) + data
    if len(image) > part_size:
        fail(f"動畫加彩蛋共 {frames + sum(egg_frames)} 幀，超過分區上限 {(part_size - HDR.size) // FRAME_SIZE} 幀")

    out = Path("{{build_dir}}") / "anim_partition.bin"
    out.write_bytes(image)
    print(f"寫入動畫 {frames} 幀、彩蛋 {' / '.join(map(str, egg_frames))} 幀（{len(image) // 1024} KB）到 0x{offset:x}",
          flush=True)
    ret = subprocess.run(["esptool", "--port", "{{port}}", "--baud", "{{baud}}",
                          "write-flash", hex(offset), str(out)])
    if ret.returncode:
        fail("esptool 寫入失敗，檢查 port 設定和 USB 連線")
