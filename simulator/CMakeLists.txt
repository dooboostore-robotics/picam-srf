# Simulator plugin (optional): a simulated Raspberry Pi camera that plugs into srf-simulator and exposes the same PicamBaseHardware
# interface as the real device. Built only where the srf-simulator renderer exists, so add this folder after srf-simulator:
#   add_subdirectory(<picam-srf>/simulator ${CMAKE_CURRENT_BINARY_DIR}/picam_srf_simulator)
# Adding it twice is safe.
if(TARGET srf_simulator::render AND TARGET picam_srf::picam_srf AND NOT TARGET picam_srf_simulator)
  add_library(picam_srf_simulator STATIC src/hardware/simulated_picam_hardware.cpp)
  add_library(picam_srf::simulator ALIAS picam_srf_simulator)
  target_include_directories(picam_srf_simulator PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
  target_link_libraries(picam_srf_simulator PUBLIC picam_srf::picam_srf srf_simulator::srf_simulator srf_simulator::render)
  target_compile_features(picam_srf_simulator PUBLIC cxx_std_20)
endif()

if(PICAM_SRF_BUILD_TESTS AND TARGET picam_srf_simulator AND TARGET srf_simulator::assets AND NOT TARGET picam_srf_simulator_tests)
  get_target_property(SRF_ENGINE_SOURCE_DIR srf_engine SOURCE_DIR)
  add_executable(picam_srf_simulator_tests tests/test_simulated_picam_hardware.cpp ${SRF_ENGINE_SOURCE_DIR}/tests/test_main.cpp)
  target_include_directories(picam_srf_simulator_tests PRIVATE ${SRF_ENGINE_SOURCE_DIR}/tests)
  target_link_libraries(picam_srf_simulator_tests PRIVATE picam_srf::simulator srf_simulator::assets)
  target_compile_options(picam_srf_simulator_tests PRIVATE -Wall -Wextra -Wpedantic)
  add_test(NAME picam_srf_simulator_tests COMMAND picam_srf_simulator_tests)
endif()
