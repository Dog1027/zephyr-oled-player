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

# Animation frames: embed assets/anim.bin when present (put it there with `just anim`),
# otherwise, or with CONFIG_APP_TEST_PATTERN, use the generated test pattern.
# Adding or removing the file needs a reconfigure (`just rebuild`).
set(ANIM_BIN ${CMAKE_CURRENT_SOURCE_DIR}/assets/anim.bin)
if(CONFIG_APP_TEST_PATTERN)
  message(STATUS "Animation: CONFIG_APP_TEST_PATTERN=y, using the test pattern")
elseif(EXISTS ${ANIM_BIN})
  file(SIZE ${ANIM_BIN} anim_bin_size)
  math(EXPR anim_bin_rem "${anim_bin_size} % 1024")
  if(anim_bin_size EQUAL 0 OR NOT anim_bin_rem EQUAL 0)
    message(FATAL_ERROR "${ANIM_BIN}: size ${anim_bin_size} is not a non-zero multiple of 1024")
  endif()
  math(EXPR anim_frames "${anim_bin_size} / 1024")
  message(STATUS "Animation: ${ANIM_BIN} (${anim_frames} frames)")

  generate_inc_file_for_target(app ${ANIM_BIN}
    ${ZEPHYR_BINARY_DIR}/include/generated/anim.bin.inc)
  target_compile_definitions(app PRIVATE ANIM_HAS_ASSET)
else()
  message(STATUS "Animation: assets/anim.bin not found, using the test pattern")
endif()
