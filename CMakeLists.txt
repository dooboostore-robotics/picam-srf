cmake_minimum_required(VERSION 3.25)
project(picam_srf VERSION 0.0.1 LANGUAGES CXX)

# srf_engine::srf_engine comes from the parent project, a srf-engine checkout (default: next to this repo),
# or — when neither is there — GitHub, fetched once on the first configure (SRF_ENGINE_GIT_TAG).
if(NOT TARGET srf_engine::srf_engine)
  set(SRF_ENGINE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../srf-engine" CACHE PATH "srf-engine checkout (fetched from GitHub when missing)")
  set(SRF_ENGINE_GIT_TAG "main" CACHE STRING "srf-engine branch or tag to fetch when there is no checkout")
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_CXX_EXTENSIONS OFF)
  set(SRF_BUILD_TESTS OFF)
  set(SRF_BUILD_BENCH OFF)
  if(EXISTS "${SRF_ENGINE_DIR}/CMakeLists.txt")
    add_subdirectory(${SRF_ENGINE_DIR} srf_engine_build)
  else()
    include(FetchContent)
    FetchContent_Declare(srf_engine GIT_REPOSITORY https://github.com/dooboostore-robotics/srf-engine.git GIT_TAG ${SRF_ENGINE_GIT_TAG} GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(srf_engine)
  endif()
endif()

option(PICAM_SRF_BUILD_TESTS "Build picam_srf tests" ${PROJECT_IS_TOP_LEVEL})

# Camera interface, node and frame helpers. Needs no libcamera, so a simulator can implement PicamBaseHardware and reuse the node.
find_package(JPEG REQUIRED)
add_library(picam_srf STATIC
  src/capture_math.cpp
  src/frame_encode.cpp
  src/devices/sensor/picam_sensor.cpp
  src/nodes/picam_node.cpp)
add_library(picam_srf::picam_srf ALIAS picam_srf)
target_include_directories(picam_srf PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(picam_srf PUBLIC srf_engine::srf_engine JPEG::JPEG)

# The real camera (libcamera). Built only when libcamera is found; check with if(TARGET picam_srf::hardware).
# Point PKG_CONFIG_PATH at a non-standard install.
option(PICAM_SRF_BUILD_HARDWARE "Build the libcamera device" ON)
if(PICAM_SRF_BUILD_HARDWARE)
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(PICAM_SRF_LIBCAMERA QUIET IMPORTED_TARGET libcamera>=0.2)
  endif()
  if(TARGET PkgConfig::PICAM_SRF_LIBCAMERA)
    add_library(picam_srf_hardware STATIC src/hardware/picam_hardware.cpp)
    add_library(picam_srf::hardware ALIAS picam_srf_hardware)
    target_link_libraries(picam_srf_hardware PUBLIC picam_srf PRIVATE PkgConfig::PICAM_SRF_LIBCAMERA)
    message(STATUS "picam_srf: device enabled (libcamera ${PICAM_SRF_LIBCAMERA_VERSION})")
  else()
    message(STATUS "picam_srf: libcamera not found — device disabled (interface and node still build)")
  endif()
endif()

if(PICAM_SRF_BUILD_TESTS)
  get_target_property(SRF_ENGINE_SOURCE_DIR srf_engine SOURCE_DIR)  # the engine's test framework (srf-engine/tests)
  enable_testing()
  add_executable(picam_srf_tests
    tests/test_capture_math.cpp
    tests/test_frame_encode.cpp
    tests/test_picam_node.cpp
    tests/test_picam_lifecycle.cpp
    ${SRF_ENGINE_SOURCE_DIR}/tests/test_main.cpp)
  target_include_directories(picam_srf_tests PRIVATE ${SRF_ENGINE_SOURCE_DIR}/tests)
  target_link_libraries(picam_srf_tests PRIVATE picam_srf::picam_srf)
  target_compile_options(picam_srf_tests PRIVATE -Wall -Wextra -Wpedantic)
  add_test(NAME picam_srf_tests COMMAND picam_srf_tests)
endif()

# Viewer plugins (optional): built only when the srf-viz targets exist (srf-viz added before this driver).
# App viewers built elsewhere add viz/ themselves — see README "Viewer plugins".
add_subdirectory(viz)
