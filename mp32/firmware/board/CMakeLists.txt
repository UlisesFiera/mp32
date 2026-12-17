# MP32 A2DP Source firmware.
# Based on: esp-adf/examples/player/pipeline_a2dp_source_stream (release/v2.x)
cmake_minimum_required(VERSION 3.5)

#set(EXCLUDE_COMPONENTS "album_register")

include($ENV{ADF_PATH}/CMakeLists.txt)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(mp32)