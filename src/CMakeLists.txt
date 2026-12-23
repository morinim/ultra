cmake_minimum_required(VERSION 3.21)

project(ULTRA VERSION 0.9.4 LANGUAGES CXX)

# Instructs CMake to generate a `compile_commands.json` file in the build
# directory during project configuration.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if (NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# See https://stackoverflow.com/q/31355692/3235496
# include(CheckIPOSupported)
#if (CMAKE_BUILD_TYPE MATCHES "Release")
#check_ipo_supported(RESULT supported_ipo OUTPUT error_ipo)
#if (supported_ipo)
#  message(STATUS "IPO / LTO supported: <${supported_ipo}>")
#  set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)
#else ()
#  message(STATUS "IPO / LTO not supported: <${error_ipo}>")
#endif()
#endif()

# The general idea is to use the default values and overwrite them only for
# specific, well experimented environments.
if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  set(NO_WARN_FLAGS "-w")
  if (NOT DEFINED WARN_FLAGS)
    set(WARN_FLAGS "-Wall;-Wextra")
  endif()
elseif (CMAKE_CXX_COMPILER_ID MATCHES "MSVC")
  set(NO_WARN_FLAGS "/w")
  add_compile_options(/bigobj)
  if (NOT DEFINED WARN_FLAGS)
    set(WARN_FLAGS "/W3")
  endif()
endif()

add_compile_options(${OTHER_FLAGS} ${WARN_FLAGS})

# Compiler must support the C++23 standard.
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ULTRA_BUILD_EXAMPLES "Build ULTRA examples" ON)
option(ULTRA_BUILD_TESTS "Build ULTRA test suite" ON)

# Recurse into the following subdirectories (this does not actually cause
# another cmake executable to run. The same process will walk through the
# project's entire directory structure).
add_subdirectory(third_party/tinyxml2)
add_subdirectory(third_party/echarts)
add_subdirectory(kernel)
if (ULTRA_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()

add_subdirectory(wopr)

if (ULTRA_BUILD_TESTS)
  add_subdirectory(test)
endif()

# Packaging
set(CPACK_GENERATOR "TXZ")
set(CPACK_PACKAGE_VENDOR "ULTRA Project")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "ULTRA Evolutionary Computation Framework")
include(CPack)
