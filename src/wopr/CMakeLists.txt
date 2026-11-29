# Creates the WOPR executable and static library target.

set(WOPR_ASSETS
  assets/dashboard.css
  assets/dashboard.js
  assets/terminal.js
  assets/charts.js
  assets/monitor.js
  assets/results.js
)
set(WOPR_ASSETS_CC "${CMAKE_CURRENT_BINARY_DIR}/html_assets.cc")

add_custom_command(
  OUTPUT "${WOPR_ASSETS_CC}"
  COMMAND "${CMAKE_COMMAND}"
    "-DASSET_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
    "-DASSETS=${WOPR_ASSETS}"
    "-DOUTPUT=${WOPR_ASSETS_CC}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/generate_assets.cmake"
  DEPENDS ${WOPR_ASSETS} generate_assets.cmake
  COMMENT "Embedding WOPR dashboard assets"
  VERBATIM
)

set(WOPR_LIB_SRC
  "${WOPR_ASSETS_CC}"
  command_line.cc
  html_monitor.cc
  html_report.cc
  html_shell.cc
  monitor.cc
  monitor_data.cc
  results.cc
  run.cc
)

add_library(wopr_core STATIC ${WOPR_LIB_SRC})
target_include_directories(wopr_core PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(wopr_core PUBLIC ultra PRIVATE echarts_bundle)

add_executable(wopr wopr.cc)
target_link_libraries(wopr PRIVATE wopr_core)

install(TARGETS wopr RUNTIME DESTINATION bin)
