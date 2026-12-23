cmake_minimum_required(VERSION 3.20)
project(fish-viewer VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(BUILD_TESTS "Build tests"                          ON)
option(USE_CCACHE  "Enable ccache or sccache if available" ON)
option(ENABLE_PCH  "Enable target_precompile_headers"     ON)

if(WIN32)
  add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS)
endif()

if(USE_CCACHE)
  find_program(SCCACHE_PROGRAM sccache)
  if(SCCACHE_PROGRAM)
    set(CMAKE_C_COMPILER_LAUNCHER   ${SCCACHE_PROGRAM})
    set(CMAKE_CXX_COMPILER_LAUNCHER ${SCCACHE_PROGRAM})
  else()
    find_program(CCACHE_PROGRAM ccache)
    if(CCACHE_PROGRAM)
      set(CMAKE_C_COMPILER_LAUNCHER   ${CCACHE_PROGRAM})
      set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
    endif()
  endif()
endif()

find_package(Crow CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(falcon-core CONFIG REQUIRED)
find_package(HDF5 CONFIG REQUIRED COMPONENTS C CXX)

# ── Main shared library ───────────────────────────────────────────────────────
add_library(fish-viewer-backend STATIC
    src/Server.cpp
    src/HDF5Adapter.cpp
)

set_target_properties(fish-viewer-backend PROPERTIES
  VERSION   ${PROJECT_VERSION}
  SOVERSION 1
)

target_include_directories(fish-viewer-backend
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_link_libraries(fish-viewer-backend
    PUBLIC
        Crow::Crow
        nlohmann_json::nlohmann_json
        falcon-core::falcon-core

    PRIVATE
        hdf5::hdf5_cpp-shared
        hdf5::hdf5-shared
)

add_executable(fish-backend
    src/main.cpp
)

target_link_libraries(fish-backend
    PRIVATE
        fish-viewer-backend
        hdf5::hdf5_cpp-shared
)

if(MSVC)
  target_compile_options(fish-viewer-backend PRIVATE /W4)
else()
  target_compile_options(fish-viewer-backend PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(ENABLE_PCH)
  target_precompile_headers(fish-viewer-backend
    PRIVATE
      <string> <vector> <memory> <variant> <optional> <map>
  )
endif()

# ── Tests ─────────────────────────────────────────────────────────────────────
if(BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

# ── Install ───────────────────────────────────────────────────────────────────
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS
  fish-viewer-backend
  fish-backend
  EXPORT fish-backend-targets
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(DIRECTORY include/fish_viewer
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
  FILES_MATCHING
    PATTERN "*.hpp"
    PATTERN "*.h"
)

write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/fish-backend-config-version.cmake"
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY AnyNewerVersion
)

install(EXPORT fish-backend-targets
  FILE      fish-backend-targets.cmake
  NAMESPACE falcon::
  DESTINATION ${CMAKE_INSTALL_DATADIR}/fish-backend
)
configure_package_config_file(
  cmake/fish-backend-config.cmake.in
  "${CMAKE_CURRENT_BINARY_DIR}/fish-backend-config.cmake"
  INSTALL_DESTINATION ${CMAKE_INSTALL_DATADIR}/fish-backend
)
install(FILES
  "${CMAKE_CURRENT_BINARY_DIR}/fish-backend-config.cmake"
  "${CMAKE_CURRENT_BINARY_DIR}/fish-backend-config-version.cmake"
  DESTINATION ${CMAKE_INSTALL_DATADIR}/fish-backend
)
