cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(app LANGUAGES C)

zephyr_include_directories(include)

target_sources(app PRIVATE
  src/main.c
  src/player.c
  src/anim_frames.c
  src/touch_rc.c
  src/touch_filter.c
)

# Animation frames are not part of the firmware: `just flash-anim` writes them to
# anim_partition (see boards/esp32c3_supermini.overlay and src/anim_frames.c).
