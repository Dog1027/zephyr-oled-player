cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(player_test LANGUAGES C)

target_include_directories(app PRIVATE ../../app/include)
target_sources(app PRIVATE
  src/main.c
  ../../app/src/player.c
)
