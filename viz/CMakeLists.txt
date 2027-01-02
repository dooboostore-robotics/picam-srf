# Viewer plugins (core · Qt · web · terminal). Each library is built only where its srf-viz target exists, so this folder
# can be added from the driver's own CMakeLists (after srf-viz) or straight from an app viewer:
#   add_subdirectory(<picam-srf>/viz ${CMAKE_CURRENT_BINARY_DIR}/picam_srf_viz)
# Adding it twice is safe (the targets are defined once). See README "Viewer plugins".
#
# core/  — Qt · 터미널이 같이 쓰는 화면과 상관없는 모델 · 글 규칙 (picam_srf::viz_core)
# qt/    — Qt 패널 (picam_srf::viz_qt)   web/ — 웹 패널 (picam_srf::viz_web)   tui/ — 터미널 화면 (picam_srf::viz_tui)   tests/ — 시험
add_compile_definitions(PICAM_SRF_LANG="${CMAKE_CURRENT_SOURCE_DIR}/../configs/lang")  # the texts: a plugin gives this folder to host.add_lang

if(TARGET srf_viz::core AND NOT TARGET picam_srf_viz_core)
  add_library(picam_srf_viz_core STATIC core/picam_report.cpp)
  add_library(picam_srf::viz_core ALIAS picam_srf_viz_core)
  target_include_directories(picam_srf_viz_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(picam_srf_viz_core PUBLIC srf_viz::core)
  target_compile_options(picam_srf_viz_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(TARGET srf_viz::qt AND NOT TARGET picam_srf_viz_qt)
  add_library(picam_srf_viz_qt STATIC qt/picam_srf_qt_plugin.cpp)
  add_library(picam_srf::viz_qt ALIAS picam_srf_viz_qt)
  set_target_properties(picam_srf_viz_qt PROPERTIES AUTOMOC ON)
  target_include_directories(picam_srf_viz_qt PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/qt)
  target_link_libraries(picam_srf_viz_qt PUBLIC picam_srf::viz_core srf_viz::qt)
endif()

if(TARGET srf_viz::web AND NOT TARGET picam_srf_viz_web)
  add_library(picam_srf_viz_web STATIC web/picam_srf_web_plugin.cpp)
  add_library(picam_srf::viz_web ALIAS picam_srf_viz_web)
  target_include_directories(picam_srf_viz_web PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/web)
  target_link_libraries(picam_srf_viz_web PUBLIC srf_viz::web)
  target_compile_definitions(picam_srf_viz_web PRIVATE PICAM_SRF_VIZ_WEB_WWW="${CMAKE_CURRENT_SOURCE_DIR}/../artifacts/viz/web")
  srf_viz_web_library(picam_srf_viz_web)  # web/front/*.ts → ../artifacts/viz/web/picam_srf.js
endif()

if(TARGET srf_viz::tui AND TARGET picam_srf_viz_core AND NOT TARGET picam_srf_viz_tui)
  add_library(picam_srf_viz_tui STATIC tui/picam_page.cpp tui/picam_plugin.cpp)
  add_library(picam_srf::viz_tui ALIAS picam_srf_viz_tui)
  target_link_libraries(picam_srf_viz_tui PUBLIC picam_srf::viz_core srf_viz::tui)
  target_compile_options(picam_srf_viz_tui PRIVATE -Wall -Wextra -Wpedantic)
  if(PICAM_SRF_VIZ_BUILD_TESTS)
    get_target_property(_picam_srf_viz_engine_dir srf_engine SOURCE_DIR)  # 엔진 시험 틀 (srf-engine/tests)
    add_executable(picam_srf_viz_tests tests/test_picam.cpp ${_picam_srf_viz_engine_dir}/tests/test_main.cpp)
    target_include_directories(picam_srf_viz_tests PRIVATE ${_picam_srf_viz_engine_dir}/tests)
    target_link_libraries(picam_srf_viz_tests PRIVATE picam_srf::viz_tui)
    target_compile_options(picam_srf_viz_tests PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME picam_srf_viz_tests COMMAND picam_srf_viz_tests)
  endif()
endif()
