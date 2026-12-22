# Simulator plugin (optional): a simulated Raspberry Pi camera that plugs into srf-simulator and exposes the same PicamCamera
# interface as the real device. Built only where the srf-simulator renderer exists, so add this folder after srf-simulator:
#   add_subdirectory(<picam-srf>/sim ${CMAKE_CURRENT_BINARY_DIR}/picam_srf_sim)
# Adding it twice is safe.
if(TARGET srf_simulator::render AND TARGET picam_srf::picam_srf AND NOT TARGET picam_srf_sim)
  add_library(picam_srf_sim STATIC src/simulated_picam.cpp)
  add_library(picam_srf::sim ALIAS picam_srf_sim)
  target_include_directories(picam_srf_sim PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
  target_link_libraries(picam_srf_sim PUBLIC picam_srf::picam_srf srf_simulator::srf_simulator srf_simulator::render)
  target_compile_features(picam_srf_sim PUBLIC cxx_std_20)
endif()

if(PICAM_SRF_BUILD_TESTS AND TARGET picam_srf_sim AND TARGET srf_simulator::assets AND NOT TARGET picam_srf_sim_tests)
  get_target_property(SRF_ENGINE_SOURCE_DIR srf_engine SOURCE_DIR)
  add_executable(picam_srf_sim_tests tests/test_simulated_picam.cpp ${SRF_ENGINE_SOURCE_DIR}/tests/test_main.cpp)
  target_include_directories(picam_srf_sim_tests PRIVATE ${SRF_ENGINE_SOURCE_DIR}/tests)
  target_link_libraries(picam_srf_sim_tests PRIVATE picam_srf::sim srf_simulator::assets)
  target_compile_options(picam_srf_sim_tests PRIVATE -Wall -Wextra -Wpedantic)
  add_test(NAME picam_srf_sim_tests COMMAND picam_srf_sim_tests)
endif()
